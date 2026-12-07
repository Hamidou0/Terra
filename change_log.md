# Terra — Latest Change Log

_Last updated: 2026-12-06 (U1: sortable inventory picker for NPC gifting)_
_BRANCH: `tinsel_alpha` · Save schema: **v33** · Tests: **2,769 deterministic checks passed, ctest 1/1, game launches**_

## Sortable inventory picker (gift redesign)

- The people panel no longer builds a gift dropdown (full pack labels) for every NPC every frame — that scaled with NPC count for no benefit.
- **Gift** now opens a single modal inventory picker, built once per open:
  - Shared `ItemFilter` bar (search, category, rarity, element, source, tier range) plus sort by Name / Category / Tier / Value / **Weight** / **Quantity** with ascending toggle; sort choice persists per screen.
  - Table rows (item, carried quantity, value, weight) with a Gift action per row; Cancel closes. Result flows through the existing `giftToNpc` API (favor unchanged).
- `ItemFilter` gained Weight and Quantity sort modes (now 0–5) for reuse by shop/loot/storage surfaces.

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2769 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs
