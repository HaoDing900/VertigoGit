# Stacks both references, two crops at reference zoom, and the real-size bar cut in pieces at 4x.
Add-Type -AssemblyName System.Drawing
$d=$PSScriptRoot; $o=New-Object Drawing.Bitmap 1320,800; $g=[Drawing.Graphics]::FromImage($o); $g.Clear([Drawing.Color]::Gray)
$g.InterpolationMode='NearestNeighbor'; $g.PixelOffsetMode='Half'
# exported render targets have alpha 0: force it to 1
$cm=New-Object Drawing.Imaging.ColorMatrix; $cm.Matrix33=0; $cm.Matrix43=1; $ia=New-Object Drawing.Imaging.ImageAttributes; $ia.SetColorMatrix($cm)
function Put($f,$sx,$sw,$sh,$x,$y,$z){$b=New-Object Drawing.Bitmap "$d\$f"; $g.DrawImage($b,(New-Object Drawing.Rectangle $x,$y,($sw*$z),($sh*$z)),$sx,0,$sw,$sh,[Drawing.GraphicsUnit]::Pixel,$ia); $b.Dispose()}
Put 'Reference\1.png' 0 632 90 10 10 1; Put 'Reference\2.png' 0 654 89 660 10 1
Put 'Shots\ref.png' 0 1300 90 10 115 1; Put 'Shots\ref.png' 3000 1300 90 10 215 1; Put 'Shots\ref.png' 6000 1300 90 10 315 1
Put 'Shots\ref_later.png' 3000 1300 90 10 415 1
Put 'Shots\real_150.png' 0 325 18 10 520 4; Put 'Shots\real_150.png' 600 325 18 10 605 4
Put 'Shots\real_150.png' 0 1300 18 10 700 1; Put 'Shots\real.png' 0 1098 12 10 740 1
$o.Save("$d\Shots\compare.png")
foreach($f in 'Reference\1.png','Reference\2.png','Shots\ref.png'){$b=New-Object Drawing.Bitmap "$d\$f";$l=New-Object Collections.ArrayList;$st=[Math]::Max(3,[int]($b.Width/400))
for($y=0;$y -lt $b.Height;$y+=3){for($x=0;$x -lt $b.Width;$x+=$st){[void]$l.Add($b.GetPixel($x,$y))}}
$s=$f;foreach($c in 'R','G','B'){$v=@($l|%{$_.$c}|sort);$s+=" $c="+(.05,.25,.5,.75,.95,.99|%{$v[[int]($v.Count*$_)]})};"$s red="+[Math]::Round(@($l|?{$_.R -gt $_.G+20}).Count/$l.Count,3)}
