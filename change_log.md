# Terra — Latest Change Log

_Last updated: 2026-12-06 (U3: wilderness transit + travel pace + camp tiers)_
_BRANCH: `tinsel_alpha` · Save schema: **v34** · Tests: **2,787 deterministic checks passed, ctest 1/1, game launches**_

## Wilderness transit: travel is no longer instant

- Long legs (over the 3h instant threshold; nearby hops still complete instantly) now **begin a journey** instead of teleporting through time:
  - Clicking a far town/location sets out on foot: *"Setting out for X (Y on foot)"*. The clock keeps running — real-time ticks, activities, and waits advance progress only while *walking* (Travel/Wait kinds).
  - **Camping, foraging, meditating, and sleeping pause progress** — you're stopped in the wilderness. Exhaustion collapse naturally camps you.
  - **Waystation stops interrupt town journeys**: reaching a stop midway sets you down there (segment recorded); press Travel again to continue the remaining leg.
  - **Turn back** reverses the journey toward the origin with traveled distance as the new total.
  - **Forage** starts a gather activity from the route town's resource nodes at the roadside.
  - **Camp quality tiers:** collapse/rough camp ⅓ recovery → proper camp with a new **bedroll** item ⅔ → waystation beds full. Multi-day legs are sustainable with preparation instead of a fatigue death spiral.
- Encounters accumulate per 4h *traveled* (pulse ambushes + ambient road events) and interrupt walking; arrival reuses the existing effects (town checkpoint, location fog/visited, road segments, quest travel hooks, movement-art training). Teleport formations remain instant.
- Transit state persists (save v34) — journeys survive save/load mid-road.

## Travel real-time pace

- While consciously walking, the real-time clock accelerates: real seconds per leg = `clamp(gameMinutes × 0.15, 3s, 90s)`, stacked with the player's clock-speed setting. Examples: 10-min hop ~2s, 1h ~9s, **5h ~40s**, 12h+ ~90s per uninterrupted stretch.
- Pace pauses while camping/fighting/foraging (normal clock), so stops read as decisions, not loading bars. Game-time costs (hunger/fatigue/sleep debt) accrue by in-game hours regardless.
- Travel tab shows a live wilderness panel: destination, progress bar, game-time and real-time ETAs, Camp / Forage / Turn back buttons. The map shows a gold **Wilderness** marker sliding along your route; transit destinations stay visible on the map.

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2787 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs
