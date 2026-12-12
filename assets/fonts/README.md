# UI fonts

Present in this directory:

| File | Role | Source | License |
|---|---|---|---|
| `CormorantGaramond-SemiBold.ttf` | page titles, section headers | Google Fonts (variable `[wght]` file) | SIL OFL — see `CormorantGaramond-OFL.txt` |
| `SourceSans3-Regular.ttf` | body, tables, controls | Adobe Source Sans | SIL OFL — see `SourceSans-LICENSE.md` |
| `SourceSans3-Semibold.ttf` | emphasis, buttons | Adobe Source Sans | SIL OFL — see `SourceSans-LICENSE.md` |
| `fa-solid-900.ttf` | icon glyphs merged into the body atlas | Font Awesome 6 Free | Font under SIL OFL; icon designs CC BY 4.0 — see `FontAwesome-LICENSE.txt` |

Loaded by `src/ui/theme/Fonts.cpp`. Missing files fall back to ImGui's default
font, so the game still runs without them.
