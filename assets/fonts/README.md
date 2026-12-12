# UI fonts

Drop the following OFL font files here. Missing files fall back to ImGui's
default font, so the game still runs without them.

| File | Role | License |
|---|---|---|
| `CormorantGaramond-SemiBold.ttf` | page titles, section headers | SIL OFL |
| `SourceSans3-Regular.ttf` | body, tables, controls | SIL OFL |
| `SourceSans3-Semibold.ttf` | emphasis, buttons | SIL OFL |
| `fa-solid-900.ttf` | icons merged into the body atlas | Font under SIL OFL; icon designs CC BY 4.0 |

Keep each font's license text beside it (for example
`CormorantGaramond-OFL.txt`). Loaded by `src/ui/theme/Fonts.cpp`.
