# Generates the optional ink-wash world textures in assets/ui.
# Textures are mid-contrast so the game can tint them with palette colors at
# draw time. Biome tiles are derived from data/biomes.json, and the script
# rewrites assets/ui/visuals.json from what it generated. Run from the
# repository root:
#   powershell -ExecutionPolicy Bypass -File tools/generate_textures.ps1
Add-Type -AssemblyName System.Drawing

$root = Join-Path $PSScriptRoot "..\assets\ui"
$dataRoot = Join-Path $PSScriptRoot "..\data"
New-Item -ItemType Directory -Force -Path $root | Out-Null
$rng = [System.Random]::new(20261213)
$size = 128
$generated = [System.Collections.Generic.List[string]]::new()

function New-Canvas([int]$r, [int]$g, [int]$b) {
    $bmp = [System.Drawing.Bitmap]::new($size, $size)
    $gfx = [System.Drawing.Graphics]::FromImage($bmp)
    $gfx.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $gfx.Clear([System.Drawing.Color]::FromArgb(255, $r, $g, $b))
    return @($bmp, $gfx)
}

function Save-Canvas($canvas, [string]$name) {
    $canvas[0].Save((Join-Path $root $name), [System.Drawing.Imaging.ImageFormat]::Png)
    $canvas[1].Dispose()
    $canvas[0].Dispose()
    $script:generated.Add($name)
}

# Draws once, wrapping across the tile edges so the texture stays seamless.
function Invoke-Wrapped([int]$x, [int]$y, [scriptblock]$draw) {
    $xs = @(0); if ($x -lt 12) { $xs += $size }; if ($x -gt ($size - 13)) { $xs += -$size }
    $ys = @(0); if ($y -lt 12) { $ys += $size }; if ($y -gt ($size - 13)) { $ys += -$size }
    foreach ($dx in $xs) { foreach ($dy in $ys) { & $draw ($x + $dx) ($y + $dy) } }
}

function Clamp-Tone([int]$value) { return [Math]::Max(0, [Math]::Min(255, $value)) }

function Add-Speckle($gfx, [int]$count, [int]$minTone, [int]$maxTone, [int]$dr, [int]$dg, [int]$db) {
    for ($i = 0; $i -lt $count; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $tone = $rng.Next($minTone, $maxTone)
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(255, (Clamp-Tone ($tone + $dr)),
                (Clamp-Tone ($tone + $dg)), (Clamp-Tone ($tone + $db))))
        Invoke-Wrapped $x $y { param($px, $py) $gfx.FillRectangle($brush, $px, $py, 2, 2) }
        $brush.Dispose()
    }
}

# ---------------------------------------------------------------------------
# Biome motif painters. Each receives a graphics surface and three tones.
# ---------------------------------------------------------------------------

function Paint-Grass($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 260 40 120 -10 10 -14
    for ($i = 0; $i -lt 150; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $mix = $rng.Next(0, 2)
        $color = if ($mix -eq 0) { $accent } else { $shadow }
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(220, $color[0], $color[1], $color[2]), 1)
        $height = $rng.Next(3, 9); $bend = $rng.Next(-2, 3)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $bend, $py - $height) }
        $pen.Dispose()
    }
}

function Paint-Leaves($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 220 30 100 -8 12 -12
    for ($i = 0; $i -lt 90; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $color = if ($rng.Next(0, 2) -eq 0) { $accent } else { $shadow }
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(210, $color[0], $color[1], $color[2]))
        $w = $rng.Next(3, 8); $h = $rng.Next(2, 5)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.FillEllipse($brush, $px, $py, $w, $h) }
        $brush.Dispose()
    }
}

function Paint-Bamboo($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 160 40 110 -6 10 -10
    for ($stalk = 0; $stalk -lt 9; $stalk++) {
        $x = $rng.Next(4, $size - 4)
        $top = $rng.Next(0, 24); $bottom = $rng.Next($size - 30, $size)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(230, $accent[0], $accent[1], $accent[2]), $rng.Next(2, 4))
        $gfx.DrawLine($pen, $x, $top, $x, $bottom)
        $pen.Dispose()
        for ($node = $top; $node -lt $bottom; $node += 14) {
            $pen = [System.Drawing.Pen]::new(
                [System.Drawing.Color]::FromArgb(220, $shadow[0], $shadow[1], $shadow[2]), 1)
            $gfx.DrawLine($pen, $x - 3, $node, $x + 3, $node)
            $pen.Dispose()
        }
        for ($leaf = 0; $leaf -lt 4; $leaf++) {
            $ly = $rng.Next($top, $bottom)
            $brush = [System.Drawing.SolidBrush]::new(
                [System.Drawing.Color]::FromArgb(200, $accent[0], $accent[1], $accent[2]))
            $gfx.FillEllipse($brush, $x + $rng.Next(-10, 8), $ly, $rng.Next(5, 11), 2)
            $brush.Dispose()
        }
    }
}

function Paint-Blossom($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 180 40 110 -6 8 -6
    for ($branch = 0; $branch -lt 6; $branch++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(220, $shadow[0], $shadow[1], $shadow[2]), 2)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(-22, 23), $py + $rng.Next(-16, 17)) }
        $pen.Dispose()
    }
    for ($i = 0; $i -lt 110; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(215, $accent[0], $accent[1], $accent[2]))
        $petal = $rng.Next(2, 5)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.FillEllipse($brush, $px, $py, $petal, $petal) }
        $brush.Dispose()
    }
}

function Paint-Fungus($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 200 30 100 -4 6 -8
    for ($i = 0; $i -lt 26; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $cap = $rng.Next(4, 12)
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(220, $accent[0], $accent[1], $accent[2]))
        $stem = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(220, $shadow[0], $shadow[1], $shadow[2]))
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.FillRectangle($stem, $px, $py, 2, $cap)
            $gfx.FillEllipse($brush, $px - $cap / 2, $py - 3, $cap, [Math]::Max(3, $cap / 2)) }
        $brush.Dispose(); $stem.Dispose()
    }
    for ($i = 0; $i -lt 40; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(120, 230, 220, 250))
        $gfx.FillEllipse($brush, $x, $y, 2, 2)
        $brush.Dispose()
    }
}

function Paint-Rock($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 340 20 120 -8 -8 -8
    for ($i = 0; $i -lt 30; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $color = if ($rng.Next(0, 2) -eq 0) { $accent } else { $shadow }
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(210, $color[0], $color[1], $color[2]), 1)
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(-12, 13), $py + $rng.Next(-9, 10)) }
        $pen.Dispose()
    }
}

function Paint-Sand($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 320 40 130 0 0 0
    for ($i = 0; $i -lt 22; $i++) {
        $y = $rng.Next(0, $size); $x = $rng.Next(0, $size)
        $w = $rng.Next(20, 70)
        $color = if ($rng.Next(0, 2) -eq 0) { $accent } else { $shadow }
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(160, $color[0], $color[1], $color[2]), 1)
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.DrawArc($pen, $px, $py - 8, $w, 16, 190, 160) }
        $pen.Dispose()
    }
}

function Paint-Water($gfx, $base, $accent, $shadow) {
    for ($i = 0; $i -lt 80; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $length = $rng.Next(8, 32)
        $color = if ($rng.Next(0, 2) -eq 0) { $accent } else { $shadow }
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(190, $color[0], $color[1], $color[2]), 1)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $length, $py) }
        $pen.Dispose()
    }
}

function Paint-Marsh($gfx, $base, $accent, $shadow) {
    Paint-Water $gfx $base $accent $shadow
    for ($i = 0; $i -lt 60; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $h = $rng.Next(6, 18)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(220, $shadow[0], $shadow[1], $shadow[2]), 1)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(-2, 3), $py - $h) }
        $pen.Dispose()
    }
}

function Paint-Ash($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 520 10 110 -4 -4 -4
    for ($i = 0; $i -lt 18; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(220, $shadow[0], $shadow[1], $shadow[2]), 1)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(-8, 9), $py - $rng.Next(2, 9)) }
        $pen.Dispose()
    }
    for ($i = 0; $i -lt 14; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(200, 232, 132, 64))
        $gfx.FillEllipse($brush, $x, $y, 2, 2)
        $brush.Dispose()
    }
}

function Paint-Bone($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 260 20 110 -2 0 -8
    for ($i = 0; $i -lt 34; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $len = $rng.Next(5, 18); $angle = $rng.Next(0, 360)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(220, $accent[0], $accent[1], $accent[2]), $rng.Next(1, 3))
        Invoke-Wrapped $x $y { param($px, $py)
            $rad = $angle * [Math]::PI / 180.0
            $gfx.DrawLine($pen, $px, $py, $px + [Math]::Cos($rad) * $len, $py + [Math]::Sin($rad) * $len) }
        $pen.Dispose()
    }
}

function Paint-Crystal($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 160 20 90 -4 -2 6
    for ($i = 0; $i -lt 18; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $h = $rng.Next(8, 26); $w = $rng.Next(3, 8)
        $points = @(
            [System.Drawing.Point]::new($x, $y),
            [System.Drawing.Point]::new($x + $w, $y + [int]($h * 0.4)),
            [System.Drawing.Point]::new($x + [int]($w / 2), $y + $h),
            [System.Drawing.Point]::new($x - [int]($w / 2), $y + [int]($h * 0.4))
        )
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(200, $accent[0], $accent[1], $accent[2]))
        $gfx.FillPolygon($brush, $points)
        $brush.Dispose()
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(230, 240, 250, 255), 1)
        $gfx.DrawLine($pen, $x, $y, $x + [int]($w / 2), $y + $h)
        $pen.Dispose()
    }
}

function Paint-Magma($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 260 0 70 0 0 0
    for ($i = 0; $i -lt 34; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(230, $accent[0], $accent[1], $accent[2]), $rng.Next(1, 3))
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(-10, 11), $py + $rng.Next(-8, 9)) }
        $pen.Dispose()
    }
}

function Paint-Dream($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 160 40 120 -2 0 8
    for ($i = 0; $i -lt 22; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(160, $accent[0], $accent[1], $accent[2]), 2)
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.DrawArc($pen, $px - 12, $py - 6, 24, 12, $rng.Next(0, 360), 200) }
        $pen.Dispose()
    }
    for ($i = 0; $i -lt 60; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(200, 240, 230, 255))
        $gfx.FillEllipse($brush, $x, $y, 2, 2)
        $brush.Dispose()
    }
}

function Paint-Snow($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 300 60 160 -2 -1 4
    for ($i = 0; $i -lt 20; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $w = $rng.Next(24, 80)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(150, $accent[0], $accent[1], $accent[2]), 1)
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.DrawArc($pen, $px, $py, $w, 14, 180, 180) }
        $pen.Dispose()
    }
}

function Paint-Void($gfx, $base, $accent, $shadow) {
    Add-Speckle $gfx 120 0 60 0 0 0
    for ($i = 0; $i -lt 90; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $bright = $rng.Next(120, 240)
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(220, $bright, $bright, [Math]::Min(255, $bright + 10)))
        $gfx.FillEllipse($brush, $x, $y, 1, 1)
        $brush.Dispose()
    }
    for ($i = 0; $i -lt 10; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(120, $accent[0], $accent[1], $accent[2]), 1)
        $gfx.DrawArc($pen, $x - 14, $y - 10, 28, 20, $rng.Next(0, 360), 220)
        $pen.Dispose()
    }
}

# ---------------------------------------------------------------------------
# Biome derivation
# ---------------------------------------------------------------------------

$familyBase = @{
    verdant  = @(92, 126, 80)
    water    = @(76, 112, 138)
    earth    = @(128, 116, 92)
    sky      = @(146, 162, 180)
    volcanic = @(104, 58, 44)
    blight   = @(104, 94, 86)
    arcane   = @(100, 90, 132)
    cave     = @(70, 70, 74)
    peak     = @(160, 166, 176)
}

function Get-Motif([string]$id, [string]$family) {
    if ($id -match 'crystal') { return 'crystal' }
    if ($id -match 'magma|caldera|forge|geyser') { return 'magma' }
    if ($id -match 'fungal') { return 'fungus' }
    if ($id -match 'bone') { return 'bone' }
    if ($id -match 'marsh') { return 'marsh' }
    if ($id -match 'river|lake|water') { return 'water' }
    if ($id -match 'ashen|ash|cinder|battlefield|meteor') { return 'ash' }
    if ($id -match 'dunes|salt|flats') { return 'sand' }
    if ($id -match 'bamboo') { return 'bamboo' }
    if ($id -match 'blossom') { return 'blossom' }
    if ($id -match 'forest|petrified|root|hollow') { return 'leaves' }
    if ($id -match 'dream|mist') { return 'dream' }
    if ($id -match 'summit|aurora|sky|cloud|floating|thunder|moonlit|shrine') { return 'snow' }
    if ($id -match 'vault|ruins') { return 'void' }
    switch ($family) {
        'verdant' { return 'grass' }
        'water' { return 'water' }
        'earth' { return 'rock' }
        'volcanic' { return 'ash' }
        'blight' { return 'ash' }
        'sky' { return 'snow' }
        'arcane' { return 'crystal' }
        'cave' { return 'rock' }
        'peak' { return 'snow' }
    }
    return 'grass'
}

function Get-BiomeBase([string]$id, [string]$family) {
    $base = $familyBase[$family]
    if ($null -eq $base) { $base = @(96, 120, 96) }
    $tint = {
        param([int]$r, [int]$g, [int]$b)
        return @(
            (Clamp-Tone ((($base[0] + $r) / 2))),
            (Clamp-Tone ((($base[1] + $g) / 2))),
            (Clamp-Tone ((($base[2] + $b) / 2))))
    }
    if ($id -match 'marsh') { return & $tint 70 92 70 }
    if ($id -match 'blood') { return & $tint 128 52 56 }
    if ($id -match 'crystal') { return & $tint 96 176 190 }
    if ($id -match 'bone') { return & $tint 186 178 158 }
    if ($id -match 'magma|caldera|forge') { return & $tint 168 76 40 }
    if ($id -match 'dream') { return & $tint 130 112 168 }
    if ($id -match 'moon') { return & $tint 120 136 168 }
    if ($id -match 'salt|dunes|flats') { return & $tint 190 170 120 }
    if ($id -match 'summit|aurora|snow|cloud|sky') { return & $tint 180 190 205 }
    if ($id -match 'fungal') { return & $tint 128 96 140 }
    if ($id -match 'bamboo') { return & $tint 92 150 104 }
    if ($id -match 'blossom') { return & $tint 176 120 132 }
    if ($id -match 'ashen|ash|cinder') { return & $tint 96 92 90 }
    if ($id -match 'obsidian|vault') { return & $tint 54 52 62 }
    if ($id -match 'river|lake') { return & $tint 76 120 150 }
    return $base
}

# ---------------------------------------------------------------------------
# Town and shared textures (kept from the earlier pass)
# ---------------------------------------------------------------------------

function New-Grass([string]$name, [int]$variant) {
    $canvas = New-Canvas 226 230 220
    $gfx = $canvas[1]
    Add-Speckle $gfx 500 150 215 -18 6 -26
    for ($i = 0; $i -lt 190; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $tone = $rng.Next(120, 205)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(255, $tone - 14, $tone, [Math]::Max(0, $tone - 30)), 1)
        $height = $rng.Next(3, 9); $bend = $rng.Next(-2, 3)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $bend, $py - $height) }
        $pen.Dispose()
    }
    if ($variant -eq 1) {
        for ($i = 0; $i -lt 12; $i++) {
            $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
            $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 226, 206, 120))
            Invoke-Wrapped $x $y { param($px, $py) $gfx.FillEllipse($brush, $px, $py, 3, 3) }
            $brush.Dispose()
        }
    } elseif ($variant -eq 2) {
        for ($i = 0; $i -lt 26; $i++) {
            $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
            $tone = $rng.Next(110, 180)
            $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, $tone - 10, $tone, $tone - 26), 1)
            Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(4, 11), $py) }
            $pen.Dispose()
        }
    }
    Save-Canvas $canvas $name
}

function New-Pavement([string]$name, [int]$stoneSize) {
    $canvas = New-Canvas 214 210 200
    $gfx = $canvas[1]
    $row = 0
    for ($y = 0; $y -lt $size; $y += $stoneSize) {
        $offset = if ($row % 2 -eq 0) { 0 } else { [int]($stoneSize / 2) }
        for ($x = -$stoneSize; $x -lt $size + $stoneSize; $x += $stoneSize) {
            $tone = $rng.Next(170, 232)
            $brush = [System.Drawing.SolidBrush]::new(
                [System.Drawing.Color]::FromArgb(255, $tone, $tone - 3, $tone - 10))
            $gfx.FillRectangle($brush, $x + $offset + 1, $y + 1, $stoneSize - 3, $stoneSize - 3)
            $brush.Dispose()
        }
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 150, 146, 136), 1)
        $gfx.DrawLine($pen, 0, $y, $size, $y)
        $pen.Dispose()
        $row++
    }
    Add-Speckle $gfx 220 150 210 -8 -8 -12
    Save-Canvas $canvas $name
}

function New-Rock([string]$name) {
    $canvas = New-Canvas 206 206 202
    $gfx = $canvas[1]
    Add-Speckle $gfx 420 140 225 -12 -12 -14
    for ($i = 0; $i -lt 22; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $tone = $rng.Next(120, 170)
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone, $tone - 4), 1)
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(-8, 9), $py + $rng.Next(-6, 7)) }
        $pen.Dispose()
    }
    Save-Canvas $canvas $name
}

function New-Water([string]$name) {
    $canvas = New-Canvas 214 224 232
    $gfx = $canvas[1]
    for ($i = 0; $i -lt 70; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $length = $rng.Next(8, 30)
        $bright = $rng.Next(0, 2) -eq 0
        $tone = if ($bright) { $rng.Next(215, 245) } else { $rng.Next(150, 185) }
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(255, $tone - 14, $tone - 4, $tone + 8), 1)
        Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $length, $py) }
        $pen.Dispose()
    }
    Save-Canvas $canvas $name
}

function New-Roof() {
    $canvas = New-Canvas 220 216 210
    $gfx = $canvas[1]
    for ($row = 0; $row -lt 16; $row++) {
        $y = $row * 8
        for ($col = 0; $col -lt 16; $col++) {
            $x = $col * 8 + $(if ($row % 2 -eq 0) { 0 } else { 4 })
            $tone = $rng.Next(190, 238)
            $brush = [System.Drawing.SolidBrush]::new(
                [System.Drawing.Color]::FromArgb(255, $tone, $tone - 4, $tone - 9))
            $gfx.FillEllipse($brush, $x, $y + 1, 9, 8)
            $brush.Dispose()
        }
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 130, 126, 120), 1)
        $gfx.DrawLine($pen, 0, $y + 8, $size, $y + 8)
        $pen.Dispose()
    }
    Save-Canvas $canvas "roof_tiles.png"
}

function New-Plaster() {
    $canvas = New-Canvas 236 232 224
    $gfx = $canvas[1]
    Add-Speckle $gfx 700 190 240 -10 -12 -18
    for ($i = 0; $i -lt 8; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(60, 150, 140, 120))
        $gfx.FillEllipse($brush, $x, $y, $rng.Next(10, 28), $rng.Next(6, 16))
        $brush.Dispose()
    }
    Save-Canvas $canvas "wall_plaster.png"
}

function New-Wood() {
    $canvas = New-Canvas 232 224 210
    $gfx = $canvas[1]
    for ($col = 0; $col -lt 8; $col++) {
        $x = $col * 16
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 150, 138, 120), 1)
        $gfx.DrawLine($pen, $x, 0, $x, $size)
        $pen.Dispose()
        for ($i = 0; $i -lt 26; $i++) {
            $gx = $x + $rng.Next(1, 15); $gy = $rng.Next(0, $size)
            $tone = $rng.Next(180, 220)
            $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 8, $tone - 22), 1)
            $gfx.DrawLine($pen, $gx, $gy, $gx, [Math]::Min($size - 1, $gy + $rng.Next(4, 14)))
            $pen.Dispose()
        }
    }
    Save-Canvas $canvas "wall_wood.png"
}

function New-Soil([string]$name) {
    $canvas = New-Canvas 214 196 172
    $gfx = $canvas[1]
    Add-Speckle $gfx 520 150 215 -22 -30 -40
    for ($row = 0; $row -lt 16; $row++) {
        $y = $row * 8 + 3
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 154, 132, 104), 1)
        $gfx.DrawLine($pen, 0, $y, $size, $y)
        $pen.Dispose()
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 228, 212, 188), 1)
        $gfx.DrawLine($pen, 0, $y + 2, $size, $y + 2)
        $pen.Dispose()
    }
    Save-Canvas $canvas $name
}

function New-Dirt([string]$name) {
    $canvas = New-Canvas 196 182 162
    $gfx = $canvas[1]
    Add-Speckle $gfx 520 140 220 -20 -26 -34
    for ($i = 0; $i -lt 40; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $tone = $rng.Next(150, 200)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 12, $tone - 26))
        Invoke-Wrapped $x $y { param($px, $py) $gfx.FillEllipse($brush, $px, $py, 3, 2) }
        $brush.Dispose()
    }
    Save-Canvas $canvas $name
}

# ---------------------------------------------------------------------------
# Generation
# ---------------------------------------------------------------------------

# Town grounds.
New-Grass "ground_grass.png" 0
New-Grass "ground_grass_b.png" 1
New-Grass "ground_grass_c.png" 2
New-Grass "ground_grass_d.png" 1
New-Pavement "ground_street.png" 12
New-Pavement "ground_street_b.png" 9
New-Pavement "ground_street_c.png" 16
New-Rock "ground_stone.png"
New-Rock "ground_stone_b.png"
New-Rock "ground_stone_c.png"
New-Dirt "ground_dirt.png"
New-Water "ground_water.png"
New-Roof
New-Plaster
New-Wood
New-Soil "farm_soil.png"
New-Soil "farm_soil_b.png"

# Wooden and plaza floors reuse the town motifs with different bases.
$canvas = New-Canvas 180 150 118
$gfx = $canvas[1]
for ($y = 0; $y -lt $size; $y += 10) {
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 120, 98, 74), 1)
    $gfx.DrawLine($pen, 0, $y, $size, $y)
    $pen.Dispose()
    for ($i = 0; $i -lt 14; $i++) {
        $x = $rng.Next(0, $size)
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 156, 128, 96), 1)
        $gfx.DrawLine($pen, $x, $y + 2, $x + $rng.Next(4, 18), $y + 2)
        $pen.Dispose()
    }
}
Add-Speckle $gfx 200 110 170 -10 -14 -16
Save-Canvas $canvas "ground_wood.png"

$canvas = New-Canvas 210 196 170
$gfx = $canvas[1]
for ($y = 0; $y -lt $size; $y += 16) {
    for ($x = 0; $x -lt $size; $x += 16) {
        $tone = $rng.Next(180, 225)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 6, $tone - 16))
        $gfx.FillRectangle($brush, $x + 1, $y + 1, 14, 14)
        $brush.Dispose()
    }
}
Save-Canvas $canvas "ground_plaza.png"

# Biome grounds: 3 variants each.
$biomesJson = Get-Content (Join-Path $dataRoot "biomes.json") -Raw | ConvertFrom-Json
$motifs = @{
    grass = ${function:Paint-Grass}; leaves = ${function:Paint-Leaves}
    bamboo = ${function:Paint-Bamboo}; blossom = ${function:Paint-Blossom}
    fungus = ${function:Paint-Fungus}; rock = ${function:Paint-Rock}
    sand = ${function:Paint-Sand}; water = ${function:Paint-Water}
    marsh = ${function:Paint-Marsh}; ash = ${function:Paint-Ash}
    bone = ${function:Paint-Bone}; crystal = ${function:Paint-Crystal}
    magma = ${function:Paint-Magma}; dream = ${function:Paint-Dream}
    snow = ${function:Paint-Snow}; void = ${function:Paint-Void}
}
$variantNames = @("a", "b", "c")
foreach ($biome in $biomesJson.biomes) {
    $base = Get-BiomeBase $biome.id $biome.family
    $motifName = Get-Motif $biome.id $biome.family
    $painter = $motifs[$motifName]
    $accent = @((Clamp-Tone ($base[0] + 58)), (Clamp-Tone ($base[1] + 60)), (Clamp-Tone ($base[2] + 48)))
    $shadow = @((Clamp-Tone ($base[0] - 48)), (Clamp-Tone ($base[1] - 46)), (Clamp-Tone ($base[2] - 42)))
    foreach ($variant in $variantNames) {
        $canvas = New-Canvas $base[0] $base[1] $base[2]
        & $painter $canvas[1] $base $accent $shadow
        Save-Canvas $canvas ("biome_" + $biome.id + "_" + $variant + ".png")
    }
}

# Shared terrain overlays, two variants each.
$overlays = @(
    @{ id = 'water'; base = @(90, 130, 160); motif = 'water' },
    @{ id = 'lava'; base = @(150, 66, 40); motif = 'magma' },
    @{ id = 'snow'; base = @(190, 198, 208); motif = 'snow' },
    @{ id = 'sand'; base = @(190, 170, 126); motif = 'sand' },
    @{ id = 'marsh'; base = @(86, 104, 78); motif = 'marsh' },
    @{ id = 'crystal'; base = @(110, 176, 190); motif = 'crystal' },
    @{ id = 'ash'; base = @(110, 106, 102); motif = 'ash' },
    @{ id = 'bone'; base = @(176, 168, 148); motif = 'bone' },
    @{ id = 'void'; base = @(44, 44, 58); motif = 'void' },
    @{ id = 'dream'; base = @(120, 104, 156); motif = 'dream' },
    @{ id = 'ice'; base = @(150, 186, 200); motif = 'crystal' },
    @{ id = 'mud'; base = @(120, 102, 80); motif = 'marsh' }
)
foreach ($overlay in $overlays) {
    $painter = $motifs[$overlay.motif]
    $base = $overlay.base
    $accent = @((Clamp-Tone ($base[0] + 55)), (Clamp-Tone ($base[1] + 55)), (Clamp-Tone ($base[2] + 48)))
    $shadow = @((Clamp-Tone ($base[0] - 50)), (Clamp-Tone ($base[1] - 48)), (Clamp-Tone ($base[2] - 44)))
    foreach ($variant in @('a', 'b')) {
        $canvas = New-Canvas $base[0] $base[1] $base[2]
        & $painter $canvas[1] $base $accent $shadow
        Save-Canvas $canvas ("overlay_" + $overlay.id + "_" + $variant + ".png")
    }
}

# Rewrite the manifest from what was generated so it cannot drift.
$manifestEntries = foreach ($file in $generated) {
    if ($file -eq 'paper_grain.png' -or $file -eq 'ink_clouds.png' -or $file -eq 'seal_frame.png') { continue }
    $textureName = [System.IO.Path]::GetFileNameWithoutExtension($file)
    [pscustomobject][ordered]@{ name = $textureName; file = $file }
}
$manifest = [ordered]@{ schemaVersion = 1; textures = @($manifestEntries) }
$manifest | ConvertTo-Json -Depth 5 | Set-Content (Join-Path $root "visuals.json")

Write-Host ("Generated {0} world textures in {1}" -f $generated.Count, $root)
