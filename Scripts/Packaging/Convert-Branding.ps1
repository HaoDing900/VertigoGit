$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
$exportRoot = Join-Path $projectRoot 'Saved/PackagingBranding'
$iconDirectory = Join-Path $projectRoot 'Build/Windows'
$splashDirectory = Join-Path $projectRoot 'Content/Splash'
New-Item -ItemType Directory -Force $iconDirectory, $splashDirectory | Out-Null

$sourceIcon = [System.Drawing.Bitmap]::FromFile((Join-Path $exportRoot 'Icon1.png'))
$frames = @()
foreach ($size in @(16, 24, 32, 48, 64, 128, 256)) {
    $bitmap = [System.Drawing.Bitmap]::new($size, $size)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.DrawImage($sourceIcon, 0, 0, $size, $size)
    $stream = [System.IO.MemoryStream]::new()
    $bitmap.Save($stream, [System.Drawing.Imaging.ImageFormat]::Png)
    $frames += @{ Size = $size; Bytes = $stream.ToArray() }
    $stream.Dispose()
    $graphics.Dispose()
    $bitmap.Dispose()
}
$sourceIcon.Dispose()
$iconPath = Join-Path $iconDirectory 'Application.ico'
$writer = [System.IO.BinaryWriter]::new([System.IO.File]::Create($iconPath))
try {
    $writer.Write([uint16]0)
    $writer.Write([uint16]1)
    $writer.Write([uint16]$frames.Count)
    $offset = 6 + 16 * $frames.Count
    foreach ($frame in $frames) {
        $dimension = if ($frame.Size -eq 256) { 0 } else { $frame.Size }
        $writer.Write([byte]$dimension)
        $writer.Write([byte]$dimension)
        $writer.Write([byte]0)
        $writer.Write([byte]0)
        $writer.Write([uint16]1)
        $writer.Write([uint16]32)
        $writer.Write([uint32]$frame.Bytes.Length)
        $writer.Write([uint32]$offset)
        $offset += $frame.Bytes.Length
    }
    foreach ($frame in $frames) { $writer.Write([byte[]]$frame.Bytes) }
} finally { $writer.Dispose() }

# Windows startup splash uses an opaque BMP. Preserve the complete logo's aspect ratio.
$sourceSplash = [System.Drawing.Bitmap]::FromFile((Join-Path $exportRoot 'VTG_Logo_v1_copy5.png'))
$width = 1000
$height = [int][Math]::Round($sourceSplash.Height * $width / $sourceSplash.Width)
$splash = [System.Drawing.Bitmap]::new($width, $height, [System.Drawing.Imaging.PixelFormat]::Format24bppRgb)
$graphics = [System.Drawing.Graphics]::FromImage($splash)
try {
    $graphics.Clear([System.Drawing.Color]::Black)
    $graphics.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.DrawImage($sourceSplash, 0, 0, $width, $height)
    $splash.Save((Join-Path $splashDirectory 'Splash.bmp'), [System.Drawing.Imaging.ImageFormat]::Bmp)
} finally {
    $graphics.Dispose()
    $splash.Dispose()
    $sourceSplash.Dispose()
}
Write-Output "Created $iconPath (7 sizes) and Content/Splash/Splash.bmp (${width}x${height})."
