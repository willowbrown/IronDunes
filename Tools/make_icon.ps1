# Draws the Iron Dunes icon and writes it where the Windows, Android and installer builds look for it.
Add-Type -AssemblyName System.Drawing
$root = Split-Path $PSScriptRoot

function C($hex) { [Drawing.ColorTranslator]::FromHtml($hex) }
function Brush($hex) { New-Object Drawing.SolidBrush (C $hex) }
function Pts([double[]]$v) { , [Drawing.PointF[]]$(for ($i = 0; $i -lt $v.Count; $i += 2) { New-Object Drawing.PointF $v[$i], $v[$i + 1] }) }
function Poly($hex, [double[]]$v) { $g.FillPolygon((Brush $hex), (Pts $v)) }
function Oval($hex, $x, $y, $r) { $g.FillEllipse((Brush $hex), [single]($x - $r), [single]($y - $r), [single](2 * $r), [single](2 * $r)) }
function Round($x, $y, $w, $h, $r) {
    $p = New-Object Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90); $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90); $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure(); $p
}

$big = New-Object Drawing.Bitmap 1024, 1024
$g = [Drawing.Graphics]::FromImage($big)
$g.SmoothingMode = 'AntiAlias'
$g.SetClip((Round 0 0 1024 1024 180))

# Evening sky and sun
$sky = New-Object Drawing.Drawing2D.LinearGradientBrush (New-Object Drawing.Point 0, 0), (New-Object Drawing.Point 0, 760), (C '#2b2d5c'), (C '#f7a23b')
$g.FillRectangle($sky, 0, 0, 1024, 760)
Oval '#ffe08a' 512 560 270

# Dunes
$g.FillClosedCurve((Brush '#c9772f'), (Pts @(-100,640, 200,560, 480,660, 760,590, 1130,660, 1130,1100, -100,1100)), 'Alternate', 0.4)
$g.FillClosedCurve((Brush '#8f4a20'), (Pts @(-100,830, 260,790, 620,850, 900,800, 1130,830, 1130,1100, -100,1100)), 'Alternate', 0.4)

# Tank, side on: barrel, turret, hull, then tracks and wheels
$dark = '#171a14'; $body = '#414a2c'; $light = '#5d6840'
Poly $dark @(600,452, 952,436, 952,482, 600,500)
Poly $dark @(930,424, 1000,424, 1000,494, 930,494)
Poly $body @(300,540, 340,420, 420,392, 610,400, 690,470, 680,548)
Poly $light @(340,420, 420,392, 610,400, 640,427, 338,440)
Poly $dark @(400,350, 500,350, 512,398, 388,398)
$g.DrawLine((New-Object Drawing.Pen (C $dark), 9), 345, 420, 268, 190)
Poly $body @(110,600, 170,536, 800,540, 930,626, 900,668, 130,668)
Poly $light @(110,600, 170,536, 800,540, 862,576, 140,580)
$g.FillPath((Brush $dark), (Round 100 642 830 190 95))
foreach ($x in 195, 325, 455, 585, 715, 835) { Oval $body $x 737 62; Oval $dark $x 737 30; Oval $light $x 737 14 }
Poly $body @(120,640, 905,640, 888,684, 140,684)

function Sized($n) {
    $b = New-Object Drawing.Bitmap $n, $n
    $d = [Drawing.Graphics]::FromImage($b)
    $d.InterpolationMode = 'HighQualityBicubic'; $d.PixelOffsetMode = 'HighQuality'
    $d.DrawImage($big, 0, 0, $n, $n); $d.Dispose()
    $m = New-Object IO.MemoryStream
    $b.Save($m, [Drawing.Imaging.ImageFormat]::Png); $b.Dispose()
    , $m.ToArray()
}
function Save($path, [byte[]]$bytes) {
    New-Item -ItemType Directory -Force (Split-Path $path) | Out-Null
    [IO.File]::WriteAllBytes($path, $bytes)
}

Save "$root\SourceArt\icon.png" (Sized 1024)

foreach ($a in @{ '' = 48; '-ldpi' = 36; '-mdpi' = 48; '-hdpi' = 72; '-xhdpi' = 96; '-xxhdpi' = 144; '-xxxhdpi' = 192 }.GetEnumerator()) {
    Save "$root\Build\Android\res\drawable$($a.Key)\icon.png" (Sized $a.Value)
}

# A Windows .ico is a small index followed by one PNG per size.
$sizes = 16, 24, 32, 48, 64, 128, 256
$images = foreach ($n in $sizes) { , (Sized $n) }
$ico = New-Object IO.MemoryStream
$w = New-Object IO.BinaryWriter $ico
$w.Write([uint16]0); $w.Write([uint16]1); $w.Write([uint16]$sizes.Count)
$offset = 6 + 16 * $sizes.Count
for ($i = 0; $i -lt $sizes.Count; $i++) {
    $w.Write([byte]($sizes[$i] % 256)); $w.Write([byte]($sizes[$i] % 256)); $w.Write([byte]0); $w.Write([byte]0)
    $w.Write([uint16]1); $w.Write([uint16]32); $w.Write([uint32]$images[$i].Length); $w.Write([uint32]$offset)
    $offset += $images[$i].Length
}
foreach ($img in $images) { $w.Write([byte[]]$img) }
$w.Flush()
Save "$root\Build\Windows\Application.ico" ($ico.ToArray())
Write-Host 'Icon written.'
