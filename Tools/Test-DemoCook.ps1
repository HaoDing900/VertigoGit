param(
    [string]$ProjectRoot = (Split-Path -Parent $PSScriptRoot),
    [string]$CookedContent = ''
)

$ErrorActionPreference = 'Stop'
if (-not $CookedContent) {
    $CookedContent = Join-Path $ProjectRoot 'Saved/Cooked/Windows/Vertigo/Content'
}
if (-not (Test-Path -LiteralPath $CookedContent -PathType Container)) {
    throw "Cooked Content directory does not exist: $CookedContent"
}
$CookedContent = (Resolve-Path -LiteralPath $CookedContent).Path
$maps = @(Get-Content -LiteralPath (Join-Path $ProjectRoot 'Config/DemoReleaseMaps.txt') |
    ForEach-Object { $_.Trim() } | Where-Object { $_ -and -not $_.StartsWith('#') })
$problems = [System.Collections.Generic.List[string]]::new()
if ($maps.Count -ne 15 -or @($maps | Sort-Object -Unique).Count -ne 15) {
    $problems.Add('Release manifest must contain exactly 15 unique maps.')
}
foreach ($map in $maps) {
    $file = Join-Path $CookedContent ($map.Substring('/Game/'.Length) + '.umap')
    if (-not (Test-Path -LiteralPath $file -PathType Leaf)) {
        $problems.Add("Missing cooked release map: $map")
    }
}
$cookedMaps = @(Get-ChildItem -LiteralPath $CookedContent -Recurse -File -Filter '*.umap' |
    ForEach-Object { '/Game/' + $_.FullName.Substring($CookedContent.Length + 1).Replace('\', '/').Replace('.umap', '') })
$extra = @($cookedMaps | Where-Object { $_ -notin $maps })
foreach ($map in $extra) { $problems.Add("Additional cooked map requires review: $map") }
$pluginRoot = Join-Path (Split-Path -Parent $CookedContent) 'Plugins'
if (Test-Path -LiteralPath $pluginRoot -PathType Container) {
    Get-ChildItem -LiteralPath $pluginRoot -Recurse -File -Filter '*.umap' |
        ForEach-Object { $problems.Add("Cooked plugin map requires review: $($_.FullName)") }
}

# These are runtime-loaded UI assets and configured data tables. Unlike a
# directory size check, this verifies the packages produced by the cooker.
$required = @(
    'Widget/InfoPage/WBP_InfoInGame',
    'Widget/InfoPage/DT_InfoPages',
    'Widget/InfoPage/DT_InfoPageLines',
    'Widget/SaveLoad/DT_SaveLocationNames',
    'Widget/SaveLoad/DT_SaveStageNames',
    'Widget/Loading/WBP_VTGLoadingScreen',
    'Widget/Loading/DA_LevelLoadingInfo',
    'Widget/Subtitles/WBP_SequenceSubtitles',
    'SFX/BGM/DT_CombatMusic',
    'Fonts/Noto_Sans_SC/static/NotoSansSC-Light_Font',
    'Fonts/Noto_Sans_SC/static/NotoSansSC-Regular_Font',
    'Fonts/Noto_Sans_SC/static/NotoSansSC-Medium_Font',
    'Fonts/Noto_Sans_SC/static/NotoSansSC-SemiBold_Font'
)
foreach ($asset in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $CookedContent ($asset + '.uasset')) -PathType Leaf)) {
        $problems.Add("Missing cooked runtime resource: /Game/$asset")
    }
}
Write-Output "Release maps: $($maps.Count); cooked maps: $($cookedMaps.Count); required runtime assets: $($required.Count)"
if ($problems.Count) {
    $problems | ForEach-Object { Write-Output "FAIL $_" }
    exit 1
}
Write-Output 'PASS: release maps and required runtime resources are present in cooked output.'
