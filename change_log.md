# Terra — Latest Change Log

_Last updated: 2026-12-06 (Phase O: travel survival, endurance & exhaustion)_
_BRANCH: `tinsel_alpha` · Save schema: **v33** · Tests: **2,769 deterministic checks passed, ctest 1/1, game launches**_

## Travel survival: fatigue, hunger, sleep deprivation, road events

### Travel now costs fatigue
- Travel commands (`TravelToTown`, `TravelToLocation`, return-to-town) advance the clock under a new internal `Travel` activity kind instead of `Wait`, so walking drains fatigue instead of recovering it.
- Travel drain per hour = 100 ÷ endurance hours, amplified by sleep deprivation (below). Mounts and movement arts already shorten legs, so they proportionally cut drain too.

### Endurance scales with power
- New endurance model in `NeedsEngine`: `endurance = (12 + physicalStamina×0.9 + constitution×0.4) × realm multiplier`.
  - Average mortal ≈ **18h** of exertion before exhaustion; strong mortal (15/12) ≈ **30h**.
  - Qi Condensation layers scale ×1.5 → ×6.3, so even a weak cultivator endures ~40–55h of exertion and — with 200h+ sleep-debt thresholds — can walk for weeks with camp sleeps.
  - Foundation ×15, Core ×60, and up the curve by realm (data-driven `realmEnduranceMultipliers` in `balance.json`).
- Fatigue pools stay 0–100; the drain rate carries the scaling, so all existing debuffs/UI keep working.

### Sleep deprivation hits fatigue exponentially
- Past the realm sleep-debt threshold, fatigue drain (travel and activities) multiplies by `1 + 2 × (excess/threshold)²` (balance-tunable): ×1.5 at 1.5× threshold, ×3 at 2×, ×9 at 3× — collapse comes fast instead of indefinitely.
- Existing attribute penalties, nap rolls, and the 6h-sleep reset are unchanged.

### Exhaustion can now kill
- Collapsing into forced sleep while starved (hunger 100) and deeply sleep-deprived (>3× threshold) earns an **exhaustion strike** with an in-world warning; strikes clear once fed (hunger <50) and rested below threshold.
- **Three strikes = death** via the existing `handleLethalDeath` (checkpoint rollback / heir succession / hardcore permadeath + legacy artifact). Restoring a checkpoint clears strikes.
- Prepared travelers (eat at stops, sleep properly) never accumulate strikes; unfed mortals walking weeks will.
- Save schema v33 persists exhaustion strikes.

### Random events on long roads
- Per-segment ambient travel events now roll alongside pulse bandit/beast encounters, scaled by remoteness (town tier): forage rations, rest shrines (Divine Sense + fatigue restored), stranded travelers (help for fame or rob for gold/notoriety), foul-weather delays, and getting lost (compass mitigates).
- A 5-day leg (~30 segments) typically produces 1–2 events.

### UI
- Condition tab: estimated endurance hours, current sleep-deprivation drain multiplier, and a red exhaustion-strike warning.
- Travel panel: per-town projected road-fatigue percentage (or “walk it in stages” guidance for legs over 5 days).

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2769 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs

## Notes
- Hunger remains 1.0× for mortals and Qi Condensation (food logistics matter below Foundation; inedia from Foundation onward, as before).
- Existing travel tests updated for the new geography/fatigue rules (hop-based week road, formation resets).
