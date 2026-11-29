param([Parameter(Mandatory=$true)][string]$Output)
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$roots=@('Content','Config','Source','Localization' | ForEach-Object {Join-Path $projectRoot $_})
$descriptors=@(Get-ChildItem -LiteralPath (Join-Path $projectRoot 'Plugins') -Recurse -File -Filter '*.uplugin' |
    Where-Object {$_.FullName -notmatch '[/\\](Intermediate|Binaries)[/\\]'})
foreach($descriptor in $descriptors) {
    foreach($folder in @('Content','Config','Source','Shaders')) {
        $candidate=Join-Path $descriptor.DirectoryName $folder
        if(Test-Path -LiteralPath $candidate -PathType Container){$roots+=$candidate}
    }
}
$files=@(foreach($inputRoot in $roots){Get-ChildItem -LiteralPath $inputRoot -Recurse -File})
$files+=Get-Item -LiteralPath (Join-Path $projectRoot 'Vertigo.uproject'),(Join-Path $projectRoot 'Build/Windows/Application.ico')
$files+=$descriptors
$files | Sort-Object FullName -Unique | ForEach-Object {
    [pscustomobject]@{Path=$_.FullName.Substring($projectRoot.Length+1);Bytes=$_.Length;ModifiedUtcTicks=$_.LastWriteTimeUtc.Ticks}
} | Export-Csv -LiteralPath $Output -NoTypeInformation -Encoding utf8
