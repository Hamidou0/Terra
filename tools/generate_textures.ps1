# Generates the optional ink-wash world textures in assets/ui.
# Textures are high-luminance and mid-contrast so the game can tint them with
# palette colors at draw time. Run from the repository root:
#   powershell -ExecutionPolicy Bypass -File tools/generate_textures.ps1
Add-Type -AssemblyName System.Drawing

$root = Join-Path $PSScriptRoot "..\assets\ui"
New-Item -ItemType Directory -Force -Path $root | Out-Null
$rng = [System.Random]::new(20261213)
$size = 128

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
}

# Draws once, wrapping across the tile edges so the texture stays seamless.
function Invoke-Wrapped([int]$x, [int]$y, [scriptblock]$draw) {
    $xs = @(0); if ($x -lt 12) { $xs += $size }; if ($x -gt ($size - 13)) { $xs += -$size }
    $ys = @(0); if ($y -lt 12) { $ys += $size }; if ($y -gt ($size - 13)) { $ys += -$size }
    foreach ($dx in $xs) { foreach ($dy in $ys) { & $draw ($x + $dx) ($y + $dy) } }
}

function Add-Speckle($gfx, [int]$count, [int]$minTone, [int]$maxTone, [int]$dr, [int]$dg, [int]$db) {
    for ($i = 0; $i -lt $count; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $tone = $rng.Next($minTone, $maxTone)
        $brush = [System.Drawing.SolidBrush]::new(
            [System.Drawing.Color]::FromArgb(255, [Math]::Max(0, $tone + $dr),
                [Math]::Max(0, $tone + $dg), [Math]::Max(0, $tone + $db)))
        Invoke-Wrapped $x $y { param($px, $py) $gfx.FillRectangle($brush, $px, $py, 2, 2) }
        $brush.Dispose()
    }
}

function New-Grass([string]$name, [int]$variant) {
    $canvas = New-Canvas 226 230 220
    $gfx = $canvas[1]
    Add-Speckle $gfx 500 150 215 -18 6 -26
    for ($i = 0; $i -lt 190; $i++) {
        $x = $rng.Next(0, $size); $y = $rng.Next(0, $size)
        $tone = $rng.Next(120, 205)
        $pen = [System.Drawing.Pen]::new(
            [System.Drawing.Color]::FromArgb(255, $tone - 14, $tone, [Math]::Max(0, $tone - 30)), 1)
        $height = $rng.Next(3, 9)
        $bend = $rng.Next(-2, 3)
        Invoke-Wrapped $x $y { param($px, $py)
            $gfx.DrawLine($pen, $px, $py, $px + $bend, $py - $height) }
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

function New-Water() {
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
    Save-Canvas $canvas "ground_water.png"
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
            $gx = $x + $rng.Next(1, 15)
            $gy = $rng.Next(0, $size)
            $tone = $rng.Next(180, 220)
            $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 8, $tone - 22), 1)
            $gfx.DrawLine($pen, $gx, $gy, $gx, [Math]::Min($size - 1, $gy + $rng.Next(4, 14)))
            $pen.Dispose()
        }
    }
    Save-Canvas $canvas "wall_wood.png"
}

function New-Soil() {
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
    Save-Canvas $canvas "farm_soil.png"
}

function New-Dirt() {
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
    Save-Canvas $canvas "ground_dirt.png"
}

New-Grass "ground_grass.png" 0
New-Grass "ground_grass_b.png" 1
New-Grass "ground_grass_c.png" 2
New-Pavement "ground_street.png" 12
New-Pavement "ground_street_b.png" 9
New-Rock "ground_stone.png"
New-Rock "ground_stone_b.png"
New-Dirt
New-Water
New-Roof
New-Plaster
New-Wood
New-Soil

Write-Host "Generated world textures in $root"
