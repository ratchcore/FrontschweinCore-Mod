# Makes the English versions of the pictures that have German words in them: powershell -File english.ps1
# The word is painted over with the background next to it (each row blended from the pixel left of the box to the one
# right of it), then the English word is drawn into the same place.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$assets = Join-Path (Split-Path $PSScriptRoot) 'assets'
$fonts = New-Object System.Drawing.Text.PrivateFontCollection
$fonts.AddFontFile((Join-Path $assets 'ChakraPetch-Bold.ttf'))
$family = $fonts.Families[0]

function Color($hex, $alpha = 255) {
    $c = [System.Drawing.ColorTranslator]::FromHtml($hex)
    [System.Drawing.Color]::FromArgb($alpha, $c.R, $c.G, $c.B)
}
function Open-Picture($name) {
    $file = [System.Drawing.Image]::FromFile((Join-Path $assets $name))
    $copy = New-Object System.Drawing.Bitmap $file.Width, $file.Height, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($copy)
    $g.DrawImage($file, 0, 0, $file.Width, $file.Height)
    $g.Dispose(); $file.Dispose()
    $copy
}
function Clear-Word($b, $left, $top, $right, $bottom) {
    for ($y = $top; $y -le $bottom; $y++) {
        $a = $b.GetPixel($left - 1, $y); $z = $b.GetPixel($right + 1, $y)
        for ($x = $left; $x -le $right; $x++) {
            $t = ($x - $left + 1) / ($right - $left + 2)
            $b.SetPixel($x, $y, [System.Drawing.Color]::FromArgb(
                [int]($a.A + ($z.A - $a.A) * $t), [int]($a.R + ($z.R - $a.R) * $t),
                [int]($a.G + ($z.G - $a.G) * $t), [int]($a.B + ($z.B - $a.B) * $t)))
        }
    }
}
# The word with capitals of the given height, centred on (x, y) unless $from gives its left edge, at most $most wide
function Write-Word($b, $word, $x, $y, $height, $most, $colour, $glow = $null, [switch]$from) {
    $g = [System.Drawing.Graphics]::FromImage($b)
    $g.SmoothingMode = 'AntiAlias'; $g.PixelOffsetMode = 'HighQuality'
    $path = New-Object System.Drawing.Drawing2D.GraphicsPath
    $path.AddString($word, $family, [int][System.Drawing.FontStyle]::Bold, 100, (New-Object System.Drawing.PointF 0, 0), [System.Drawing.StringFormat]::GenericTypographic)
    $capital = New-Object System.Drawing.Drawing2D.GraphicsPath
    $capital.AddString('E', $family, [int][System.Drawing.FontStyle]::Bold, 100, (New-Object System.Drawing.PointF 0, 0), [System.Drawing.StringFormat]::GenericTypographic)
    $cap = $capital.GetBounds(); $box = $path.GetBounds()
    $sy = $height / $cap.Height
    $sx = [Math]::Min($sy, $most / $box.Width)
    $left = if ($from) { $x } else { $x - $box.Width * $sx / 2 }
    $m = New-Object System.Drawing.Drawing2D.Matrix $sx, 0, 0, $sy, ($left - $box.X * $sx), ($y - $height / 2 - $cap.Y * $sy)
    $path.Transform($m)
    if ($glow) {
        foreach ($width in 6, 4, 2) {
            $pen = New-Object System.Drawing.Pen (Color $glow 30), $width
            $pen.LineJoin = 'Round'; $g.DrawPath($pen, $path); $pen.Dispose()
        }
    }
    $brush = New-Object System.Drawing.SolidBrush (Color $colour)
    $g.FillPath($brush, $path)
    $brush.Dispose(); $path.Dispose(); $capital.Dispose(); $g.Dispose()
}
function Save-Picture($b, $name) {
    $to = Join-Path $assets $name
    if ($name -like '*.jpg') {
        $codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object MimeType -eq 'image/jpeg'
        $p = New-Object System.Drawing.Imaging.EncoderParameters 1
        $p.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter ([System.Drawing.Imaging.Encoder]::Quality), ([long]92)
        $b.Save($to, $codec, $p)
    } else { $b.Save($to, [System.Drawing.Imaging.ImageFormat]::Png) }
    $b.Dispose()
}

$b = Open-Picture 'menu.jpg'
Clear-Word $b 290 99 527 142
Write-Word $b 'INVENTORY' 294 121 35 260 '#f9739f' -from
Save-Picture $b 'menu-en.jpg'

$b = Open-Picture 'skip-selected.png'
Clear-Word $b 129 227 285 246
Write-Word $b 'SKIP TURN' 207 236 13 150 '#e47ba8'
Save-Picture $b 'skip-selected-en.png'

$b = Open-Picture 'gauge-power.png'
Clear-Word $b 410 49 485 72
Write-Word $b 'POWER' 447 61 19 72 '#2c2f1b'
Save-Picture $b 'gauge-power-en.png'

$b = Open-Picture 'gauge-time.png'
Clear-Word $b 191 153 278 168
Write-Word $b 'TURN TIMER' 234 161 9 84 '#e98ab4' '#ff2e93'
Clear-Word $b 209 290 259 311
Write-Word $b 'SEC' 234 301 15 44 '#ffd6ea' '#ff2e93'
Save-Picture $b 'gauge-time-en.png'

$b = Open-Picture 'gauge-weapon.png'
Clear-Word $b 257 149 304 160
Write-Word $b 'AIM ANGLE' 259 155 8 44 '#ab6279' -from
Save-Picture $b 'gauge-weapon-en.png'

$b = Open-Picture 'gauge-charging.png'
$g = [System.Drawing.Graphics]::FromImage($b); $g.Clear([System.Drawing.Color]::Transparent); $g.Dispose()
Write-Word $b '[ CHARGING... ]' ($b.Width / 2) ($b.Height / 2) ($b.Height * 0.4) ($b.Width - 4) '#ff5fa0' '#ff2e93'
Save-Picture $b 'gauge-charging-en.png'
