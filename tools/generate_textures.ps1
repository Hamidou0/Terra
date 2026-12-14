# Generates the optional ink-wash world textures in assets/ui.
# Textures are deliberately high-luminance and low-contrast so the game can
# tint them with palette colors at draw time. Run from the repository root:
#   powershell -ExecutionPolicy Bypass -File tools/generate_textures.ps1
Add-Type -AssemblyName System.Drawing

$root = Join-Path $PSScriptRoot "..\assets\ui"
New-Item -ItemType Directory -Force -Path $root | Out-Null
$rng = [System.Random]::new(20261213)

function New-Canvas([int]$r, [int]$g, [int]$b) {
    $bmp = [System.Drawing.Bitmap]::new(64, 64)
    $gfx = [System.Drawing.Graphics]::FromImage($bmp)
    $gfx.Clear([System.Drawing.Color]::FromArgb(255, $r, $g, $b))
    return @($bmp, $gfx)
}

function Save-Canvas($canvas, [string]$name) {
    $canvas[0].Save((Join-Path $root $name), [System.Drawing.Imaging.ImageFormat]::Png)
    $canvas[1].Dispose()
    $canvas[0].Dispose()
}

function Invoke-Wrapped([int]$x, [int]$y, [scriptblock]$draw) {
    $xs = @(0); if ($x -lt 6) { $xs += 64 }; if ($x -gt 57) { $xs += -64 }
    $ys = @(0); if ($y -lt 6) { $ys += 64 }; if ($y -gt 57) { $ys += -64 }
    foreach ($dx in $xs) { foreach ($dy in $ys) { & $draw ($x + $dx) ($y + $dy) } }
}

# --- ground_grass: soft mottling with short blades -------------------------
$canvas = New-Canvas 240 240 232
$gfx = $canvas[1]
for ($i = 0; $i -lt 260; $i++) {
    $x = $rng.Next(0, 64); $y = $rng.Next(0, 64)
    $tone = 214 + $rng.Next(0, 26)
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, $tone - 10, $tone, $tone - 24), 1)
    Invoke-Wrapped $x $y { param($px, $py)
        $gfx.DrawLine($pen, $px, $py, $px + $rng.Next(-1, 2), $py - $rng.Next(1, 4)) }
    $pen.Dispose()
}
Save-Canvas $canvas "ground_grass.png"

# --- ground_street: worn cobbles ------------------------------------------
$canvas = New-Canvas 238 236 230
$gfx = $canvas[1]
for ($row = 0; $row -lt 8; $row++) {
    for ($col = 0; $col -lt 8; $col++) {
        $x = $col * 8 + ($(if ($row % 2 -eq 0) { 0 } else { 4 }))
        $y = $row * 8
        $tone = 216 + $rng.Next(0, 22)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 2, $tone - 8))
        $gfx.FillRectangle($brush, $x + 1, $y + 1, 6, 6)
        $brush.Dispose()
    }
}
Save-Canvas $canvas "ground_street.png"

# --- ground_stone: larger flagstones --------------------------------------
$canvas = New-Canvas 240 238 232
$gfx = $canvas[1]
for ($row = 0; $row -lt 4; $row++) {
    for ($col = 0; $col -lt 4; $col++) {
        $x = $col * 16 + ($(if ($row % 2 -eq 0) { 0 } else { 8 }))
        $y = $row * 16
        $tone = 222 + $rng.Next(0, 16)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone, $tone - 4))
        $gfx.FillRectangle($brush, $x + 1, $y + 1, 14, 14)
        $brush.Dispose()
    }
}
Save-Canvas $canvas "ground_stone.png"

# --- ground_water: horizontal ripples -------------------------------------
$canvas = New-Canvas 236 240 244
$gfx = $canvas[1]
for ($i = 0; $i -lt 40; $i++) {
    $y = $rng.Next(0, 64)
    $x = $rng.Next(0, 64)
    $length = $rng.Next(6, 22)
    $tone = 200 + $rng.Next(0, 30)
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, $tone - 12, $tone - 4, $tone + 8), 1)
    Invoke-Wrapped $x $y { param($px, $py) $gfx.DrawLine($pen, $px, $py, $px + $length, $py) }
    $pen.Dispose()
}
Save-Canvas $canvas "ground_water.png"

# --- roof_tiles: overlapping rows -----------------------------------------
$canvas = New-Canvas 236 232 226
$gfx = $canvas[1]
for ($row = 0; $row -lt 8; $row++) {
    $y = $row * 8
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 190, 186, 180), 1)
    $gfx.DrawLine($pen, 0, $y + 7, 64, $y + 7)
    $pen.Dispose()
    for ($col = 0; $col -lt 8; $col++) {
        $x = $col * 8 + ($(if ($row % 2 -eq 0) { 0 } else { 4 }))
        $tone = 226 + $rng.Next(0, 14)
        $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 4, $tone - 8))
        $gfx.FillEllipse($brush, $x, $y + 2, 8, 7)
        $brush.Dispose()
    }
}
Save-Canvas $canvas "roof_tiles.png"

# --- wall_plaster: mottled stucco -----------------------------------------
$canvas = New-Canvas 242 238 230
$gfx = $canvas[1]
for ($i = 0; $i -lt 420; $i++) {
    $x = $rng.Next(0, 64); $y = $rng.Next(0, 64)
    $tone = 222 + $rng.Next(0, 20)
    $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 3, $tone - 8))
    $gfx.FillRectangle($brush, $x, $y, 1, 1)
    $brush.Dispose()
}
Save-Canvas $canvas "wall_plaster.png"

# --- wall_wood: vertical planks -------------------------------------------
$canvas = New-Canvas 238 232 222
$gfx = $canvas[1]
for ($col = 0; $col -lt 8; $col++) {
    $x = $col * 8
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 196, 186, 170), 1)
    $gfx.DrawLine($pen, $x, 0, $x, 64)
    $pen.Dispose()
    for ($i = 0; $i -lt 12; $i++) {
        $gx = $x + $rng.Next(1, 7)
        $gy = $rng.Next(0, 64)
        $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 214, 204, 188), 1)
        $gfx.DrawLine($pen, $gx, $gy, $gx, [Math]::Min(63, $gy + $rng.Next(2, 8)))
        $pen.Dispose()
    }
}
Save-Canvas $canvas "wall_wood.png"

# --- farm_soil: furrowed earth --------------------------------------------
$canvas = New-Canvas 232 220 202
$gfx = $canvas[1]
for ($i = 0; $i -lt 260; $i++) {
    $x = $rng.Next(0, 64); $y = $rng.Next(0, 64)
    $tone = 196 + $rng.Next(0, 30)
    $brush = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, $tone, $tone - 12, $tone - 26))
    $gfx.FillRectangle($brush, $x, $y, 1, 1)
    $brush.Dispose()
}
for ($row = 0; $row -lt 8; $row++) {
    $y = $row * 8 + 3
    $pen = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 186, 170, 146), 1)
    $gfx.DrawLine($pen, 0, $y, 64, $y)
    $pen.Dispose()
}
Save-Canvas $canvas "farm_soil.png"

Write-Host "Generated world textures in $root"
