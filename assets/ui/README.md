# UI textures

Optional PNG textures loaded by `src/ui/theme/Assets.cpp` through SDL3_image.
Missing files are fine: panels fall back to vector-drawn ornamentation.

Base textures:

| File | Use |
|---|---|
| `paper_grain.png` | subtle paper grain over ink surfaces |
| `ink_clouds.png` | soft fog / cloud washes |
| `seal_frame.png` | optional seal frame for headers |

World textures are declared in `visuals.json` (name, file, optional frame
atlas fields `columns`, `rows`, `frames`, `fps`):

| Name | File | Use |
|---|---|---|
| `ground_grass` | `ground_grass.png` | gardens and wild ground |
| `ground_street` | `ground_street.png` | town streets |
| `ground_stone` | `ground_stone.png` | plazas and gates |
| `ground_water` | `ground_water.png` | ponds and rivers |
| `roof_tiles` | `roof_tiles.png` | building roofs (tinted per kind) |
| `wall_plaster` | `wall_plaster.png` | building walls |
| `wall_wood` | `wall_wood.png` | timber accents |
| `farm_soil` | `farm_soil.png` | farm beds |

Textures are drawn with a palette tint, so they should stay high-luminance and
low-contrast. Regenerate the world set with `tools/generate_textures.ps1`.
