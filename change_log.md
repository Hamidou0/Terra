# Terra — Latest Change Log

_Last updated: 2026-12-06 (U2: scrollable travel map + visibility rules)_
_BRANCH: `tinsel_alpha` · Save schema: **v33** · Tests: **2,770 deterministic checks passed, ctest 1/1, game launches**_

## Travel map: scrollable canvas + visibility rules

- The grid map is now a **scrollable viewport**: the 25×19 grid renders at fixed cell size into a pannable child (scrollbars/drag), camera auto-centers on your current node when the Travel tab opens — the map is no longer squished to fit the window.
- **Visibility rules** (model-level `visible` flag on map nodes, unit-tested):
  - Towns: always shown.
  - Waystations: always shown (the road backbone, including generated route stops).
  - Regular locations: only shown while you're in their town (or standing there) — foreign ground stays blank.
  - Hidden sites: discovered only (unchanged).
- Journey highlighting from Phase L (gold active-road waystations/edges) carries over; the Nearby Ground panel remains the authoritative travel action list.
- Invisible nodes are skipped in drawing and hover/click handling.

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2770 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs
