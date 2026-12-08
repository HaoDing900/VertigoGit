param(
    [Parameter(Mandatory=$true)][string]$PackageRoot,
    [string]$ReportPath=''
)
$ErrorActionPreference='Stop'
$projectRoot=(Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$packageRootPath=(Resolve-Path -LiteralPath $PackageRoot).Path
$gameRoot=Join-Path $packageRootPath 'Vertigo'
$manifest=Join-Path $projectRoot 'Config/DemoMediaSequences.txt'
$directories=@(Get-Content -LiteralPath $manifest | ForEach-Object {$_.Trim()} | Where-Object {$_ -and !$_.StartsWith('#')})
$results=@()
foreach($directory in $directories) {
    $sourceRoot=[IO.Path]::GetFullPath((Join-Path $projectRoot $directory))
    $targetRoot=[IO.Path]::GetFullPath((Join-Path $gameRoot $directory))
    if(!$sourceRoot.StartsWith((Join-Path $projectRoot 'Content')+'\',[StringComparison]::OrdinalIgnoreCase) -or
       !$targetRoot.StartsWith($gameRoot+'\',[StringComparison]::OrdinalIgnoreCase)){throw 'Media path outside expected roots'}
    $sourceFrames=@(Get-ChildItem -LiteralPath $sourceRoot -File -Filter '*.png')
    if(!$sourceFrames.Count){throw "No source frames: $directory"}
    if(!(Test-Path -LiteralPath $targetRoot -PathType Container)){throw "Missing packaged sequence directory: $directory"}
    $targetFrames=@(Get-ChildItem -LiteralPath $targetRoot -File)
    if(@(Compare-Object ($sourceFrames.Name | Sort-Object) ($targetFrames.Name | Sort-Object)).Count){throw "Frame file list mismatch: $directory"}
    foreach($frame in $sourceFrames) {
        $target=Join-Path $targetRoot $frame.Name
        if((Get-FileHash -LiteralPath $frame.FullName -Algorithm SHA256).Hash -ne
           (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash){throw "Frame content mismatch: $target"}
    }
    $results+=[pscustomobject]@{Directory=$directory;Frames=$sourceFrames.Count;Bytes=($sourceFrames | Measure-Object Length -Sum).Sum;AllHashesMatch=$true}
    Write-Output "PASS $directory : $($sourceFrames.Count) original PNG frames, all SHA256 hashes match."
}
if($ReportPath){$results | Export-Csv -LiteralPath $ReportPath -NoTypeInformation -Encoding utf8}
Write-Output "PASS: $($results.Count) media sequences; $(($results | Measure-Object Frames -Sum).Sum) original frames verified."
