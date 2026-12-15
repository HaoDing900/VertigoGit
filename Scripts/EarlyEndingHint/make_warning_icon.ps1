# Draws the "!" warning triangle used by the EarlyEnding hint. Output: T_UI_Warning.png next to this file
# (import it with to_hint.py). 256x256, transparent, amber.
Add-Type -AssemblyName System.Drawing
$size = 256
$bmp = New-Object System.Drawing.Bitmap($size, $size, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
$g.Clear([System.Drawing.Color]::Transparent)
$amber = [System.Drawing.Color]::FromArgb(255, 255, 190, 60)

$pen = New-Object System.Drawing.Pen($amber, 18)
$pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
$triangle = @(
    (New-Object System.Drawing.PointF(128, 26)),
    (New-Object System.Drawing.PointF(236, 220)),
    (New-Object System.Drawing.PointF(20, 220)))
$g.DrawPolygon($pen, $triangle)

$brush = New-Object System.Drawing.SolidBrush($amber)
# the bar of the "!": a tapered stroke, wide at the top
$bar = @(
    (New-Object System.Drawing.PointF(114, 88)),
    (New-Object System.Drawing.PointF(142, 88)),
    (New-Object System.Drawing.PointF(136, 160)),
    (New-Object System.Drawing.PointF(120, 160)))
$g.FillPolygon($brush, $bar)
$g.FillEllipse($brush, 114, 74, 28, 28)
$g.FillEllipse($brush, 120, 152, 16, 16)
# the dot
$g.FillEllipse($brush, 114, 174, 28, 28)

$out = Join-Path $PSScriptRoot 'T_UI_Warning.png'
$bmp.Save($out, [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
Write-Output $out
