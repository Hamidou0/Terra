# TEMPORARY DIAGNOSTIC: stamps high-contrast magenta/cyan dashes onto every
# grass and forest tile so it is obvious whether the wilderness views are
# actually drawing the texture files. Run from the repository root:
#   powershell -ExecutionPolicy Bypass -File tools/add_test_marks.ps1
# Remove the marks by regenerating the textures:
#   powershell -ExecutionPolicy Bypass -File tools/generate_textures.ps1
Add-Type -AssemblyName System.Drawing

$root = Join-Path $PSScriptRoot "..\assets\ui"
$rng = [System.Random]::new(20261214)

$patterns = @(
    "ground_grass*.png",
    "terrain_forest_*.png",
    "biome_river_meadow_*.png",
    "biome_old_forest_*.png",
    "biome_spirit_bamboo_*.png",
    "biome_blossom_grove_*.png",
    "biome_moonwell_glade_*.png",
    "biome_fungal_hollow_*.png",
    "biome_worldroot_hollow_*.png",
    "biome_petrified_forest_*.png",
    "biome_cinder_forest_*.png"
)

$files = foreach ($pattern in $patterns) {
    Get-ChildItem (Join-Path $root $pattern) -File
}
$files = $files | Sort-Object Name -Unique

foreach ($file in $files) {
    $source = [System.Drawing.Bitmap]::new($file.FullName)
    $output = [System.Drawing.Bitmap]::new($source.Width, $source.Height)
    $gfx = [System.Drawing.Graphics]::FromImage($output)
    $gfx.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $gfx.DrawImage($source, 0, 0)
    $source.Dispose()

    $magenta = [System.Drawing.Pen]::new([System.Drawing.Color]::FromArgb(255, 255, 0, 180), 5)
    for ($i = 0; $i -lt 16; $i++) {
        $x = $rng.Next(18, 100)
        $y = $rng.Next(18, 104)
        $len = $rng.Next(12, 24)
        $gfx.DrawLine($magenta, $x, $y, $x + $len, $y + $len / 2)
    }
    $magenta.Dispose()

    $cyan = [System.Drawing.SolidBrush]::new([System.Drawing.Color]::FromArgb(255, 0, 230, 255))
    for ($i = 0; $i -lt 10; $i++) {
        $x = $rng.Next(10, 118)
        $y = $rng.Next(10, 118)
        $gfx.FillEllipse($cyan, $x, $y, 6, 6)
    }
    $cyan.Dispose()

    $gfx.Dispose()
    $output.Save($file.FullName, [System.Drawing.Imaging.ImageFormat]::Png)
    $output.Dispose()
}

Write-Host ("Stamped test marks on {0} grass/forest tiles" -f $files.Count)
