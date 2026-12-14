# Draws the installer's wizard panel, header badge and icon, and the plugin's assets\icon.png, in Zoetrope's palette.
# Run it after changing the look; its PNG and ICO output is committed next to it.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$here = $PSScriptRoot
$fontFile = Join-Path (Split-Path -Parent $here) 'assets\fonts\BricolageGrotesque-ExtraBold.ttf'

$fonts = New-Object System.Drawing.Text.PrivateFontCollection
$fonts.AddFontFile($fontFile)
$family = $fonts.Families[0]

function Get-Colour([string]$hex, [int]$alpha = 255) {
    $c = [System.Drawing.ColorTranslator]::FromHtml($hex)
    [System.Drawing.Color]::FromArgb($alpha, $c.R, $c.G, $c.B)
}

$drum = Get-Colour '#241F3A'
$ink = Get-Colour '#1A1626'
$text = Get-Colour '#EDE6F7'
$muted = Get-Colour '#9B93B5'
$papers = '#F2B84B', '#F08A6B', '#6FB8A8', '#E0566B', '#9C8CE0', '#B9C95A', '#7DA9E8', '#D89BC9'

function New-Canvas([int]$w, [int]$h) {
    $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = 'AntiAlias'
    $g.TextRenderingHint = 'AntiAliasGridFit'
    $g.PixelOffsetMode = 'HighQuality'
    @($bmp, $g)
}

function New-RoundRect([single]$x, [single]$y, [single]$w, [single]$h, [single]$r) {
    $p = New-Object System.Drawing.Drawing2D.GraphicsPath
    $d = 2 * $r
    $p.AddArc($x, $y, $d, $d, 180, 90)
    $p.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $p.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $p.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $p.CloseFigure()
    $p
}

# One ink curve per strip, in the spirit of each lane's factory shape. u runs 0..1 across, result 0..1 up.
function Get-CurveValue([int]$lane, [double]$u) {
    switch ($lane) {
        0 { if (($u * 8) % 1 -lt 0.5) { 0.85 } else { 0.2 } }                 # stutter: gate
        1 { 1 - $u * $u }                                                      # time: tape stop
        2 { 0.5 + 0.38 * [Math]::Sin($u * 2 * [Math]::PI) }                    # filter: sweep
        3 { [Math]::Floor($u * 5) / 4 * 0.75 + 0.1 }                           # drive: steps
        4 { 0.15 + 0.7 * (($u * 3) % 1) }                                      # crush: saws
        5 { 0.15 + 0.7 * [Math]::Pow([Math]::Sin($u * 2 * [Math]::PI) * 0.5 + 0.5, 3) } # volume: pump
        6 { 0.5 + 0.38 * [Math]::Sin($u * 4 * [Math]::PI) }                    # pan: wobble
        default { 0.2 + 0.65 * [Math]::Exp(-4 * (($u * 2) % 1)) }              # space: echoes
    }
}

# Strips of paper with ink curves, and a slit of light crossing them.
function Draw-Reel($g, [single]$x, [single]$y, [single]$w, [single]$h, [single]$s) {
    $gap = 4 * $s
    $stripH = ($h - 7 * $gap) / 8
    $inkPen = New-Object System.Drawing.Pen $ink, ([single](1.6 * $s))
    $inkPen.LineJoin = 'Round'
    for ($i = 0; $i -lt 8; $i++) {
        $top = $y + $i * ($stripH + $gap)
        $paper = New-Object System.Drawing.SolidBrush (Get-Colour $papers[$i])
        $path = New-RoundRect $x $top $w $stripH (3 * $s)
        $g.FillPath($paper, $path)
        $points = New-Object 'System.Collections.Generic.List[System.Drawing.PointF]'
        $pad = 5 * $s
        $steps = 96
        for ($k = 0; $k -le $steps; $k++) {
            $u = $k / $steps
            $v = Get-CurveValue $i $u
            $points.Add((New-Object System.Drawing.PointF ([single]($x + $pad + $u * ($w - 2 * $pad))), ([single]($top + $stripH - $pad - $v * ($stripH - 2 * $pad)))))
        }
        $g.DrawLines($inkPen, $points.ToArray())
    }
    $slitX = $x + $w * 0.62
    $slitW = 7 * $s
    $glow = New-Object System.Drawing.Drawing2D.LinearGradientBrush ((New-Object System.Drawing.PointF ([single]($slitX - 3 * $slitW)), 0)), ((New-Object System.Drawing.PointF ([single]($slitX + 3 * $slitW)), 0)), (Get-Colour '#FFF6D8' 0), (Get-Colour '#FFF6D8' 0)
    $blend = New-Object System.Drawing.Drawing2D.ColorBlend 3
    $blend.Colors = @((Get-Colour '#FFF6D8' 0), (Get-Colour '#FFF6D8' 120), (Get-Colour '#FFF6D8' 0))
    $blend.Positions = @([single]0, [single]0.5, [single]1)
    $glow.InterpolationColors = $blend
    $g.FillRectangle($glow, [single]($slitX - 3 * $slitW), [single]($y - 4 * $s), [single](6 * $slitW), [single]($h + 8 * $s))
    $g.FillRectangle((New-Object System.Drawing.SolidBrush (Get-Colour '#FFF6D8' 235)), [single]($slitX - $slitW / 2), [single]($y - 4 * $s), $slitW, [single]($h + 8 * $s))
}

# The drum seen from above: eight paper wedges, slits between them, a dark hub.
function Draw-Drum($g, [single]$size) {
    $c = $size / 2
    $r = $size * 0.48
    for ($i = 0; $i -lt 8; $i++) {
        $brush = New-Object System.Drawing.SolidBrush (Get-Colour $papers[$i])
        $g.FillPie($brush, [single]($c - $r), [single]($c - $r), [single](2 * $r), [single](2 * $r), [single](-90 + $i * 45), [single]45)
    }
    $slitPen = New-Object System.Drawing.Pen $drum, ([single][Math]::Max(1, $size * 0.045))
    for ($i = 0; $i -lt 8; $i++) {
        $a = (-90 + $i * 45) * [Math]::PI / 180
        $g.DrawLine($slitPen, [single]$c, [single]$c, [single]($c + $r * [Math]::Cos($a)), [single]($c + $r * [Math]::Sin($a)))
    }
    $hub = $r * 0.46
    $g.FillEllipse((New-Object System.Drawing.SolidBrush $drum), [single]($c - $hub), [single]($c - $hub), [single](2 * $hub), [single](2 * $hub))
    $light = $hub * 0.34
    $g.FillEllipse((New-Object System.Drawing.SolidBrush (Get-Colour '#FFF6D8')), [single]($c - $light), [single]($c - $light), [single](2 * $light), [single](2 * $light))
}

# Wizard panel, 164x314 at 100%, in the sizes Windows asks for at 100..200% scale.
$panels = @()
foreach ($scale in 1.0, 1.25, 1.5, 1.75, 2.0) {
    $w = [int][Math]::Round(164 * $scale); $h = [int][Math]::Round(314 * $scale)
    $bmp, $g = New-Canvas $w $h
    $g.Clear($drum)
    Draw-Reel $g (14 * $scale) (18 * $scale) ($w - 28 * $scale) (200 * $scale) $scale
    $title = New-Object System.Drawing.Font $family, ([single](25 * $scale)), ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
    $small = New-Object System.Drawing.Font $family, ([single](10.5 * $scale)), ([System.Drawing.FontStyle]::Regular), ([System.Drawing.GraphicsUnit]::Pixel)
    $g.DrawString('Zoetrope', $title, (New-Object System.Drawing.SolidBrush $text), [single](11 * $scale), [single](236 * $scale))
    $g.DrawString("curves, scenes, keys", $small, (New-Object System.Drawing.SolidBrush $muted), [single](14 * $scale), [single](270 * $scale))
    $name = "wizard-$([int]($scale * 100)).png"
    $bmp.Save((Join-Path $here $name), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    $panels += $name
}

# Header badge, 55x55 at 100%.
foreach ($scale in 1.0, 1.25, 1.5, 1.75, 2.0) {
    $size = [int][Math]::Round(55 * $scale)
    $bmp, $g = New-Canvas $size $size
    $g.Clear([System.Drawing.Color]::Transparent)
    Draw-Drum $g $size
    $bmp.Save((Join-Path $here "badge-$([int]($scale * 100)).png"), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
}

# The plugin's own icon, which JUCE turns into the standalone app's and the VST3 bundle's icon.
$bmp, $g = New-Canvas 1024 1024
$g.Clear([System.Drawing.Color]::Transparent)
Draw-Drum $g 1024
$bmp.Save((Join-Path (Split-Path -Parent $here) 'assets\icon.png'), [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()

# Icon with PNG frames, which Windows reads from Vista on.
$frames = foreach ($size in 256, 64, 48, 32, 16) {
    $bmp, $g = New-Canvas $size $size
    $g.Clear([System.Drawing.Color]::Transparent)
    Draw-Drum $g $size
    $ms = New-Object System.IO.MemoryStream
    $bmp.Save($ms, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
    [pscustomobject]@{ Size = $size; Bytes = $ms.ToArray() }
}
$out = New-Object System.IO.MemoryStream
$wr = New-Object System.IO.BinaryWriter $out
$wr.Write([uint16]0); $wr.Write([uint16]1); $wr.Write([uint16]$frames.Count)
$offset = 6 + 16 * $frames.Count
foreach ($f in $frames) {
    $dim = if ($f.Size -ge 256) { 0 } else { $f.Size }
    $wr.Write([byte]$dim); $wr.Write([byte]$dim); $wr.Write([byte]0); $wr.Write([byte]0)
    $wr.Write([uint16]1); $wr.Write([uint16]32)
    $wr.Write([uint32]$f.Bytes.Length); $wr.Write([uint32]$offset)
    $offset += $f.Bytes.Length
}
foreach ($f in $frames) { $wr.Write($f.Bytes) }
$wr.Flush()
[System.IO.File]::WriteAllBytes((Join-Path $here 'zoetrope.ico'), $out.ToArray())
Write-Host "Drew $($panels -join ', '), badges and zoetrope.ico in $here"
