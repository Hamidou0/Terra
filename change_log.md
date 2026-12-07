# Terra — Latest Change Log

_Last updated: 2026-12-06 (M1: NPC mind core — drives, need-driven actions, relaxed starvation)_
_BRANCH: `tinsel_alpha` · Save schema: **v35** · Tests: **2,792 deterministic checks passed, ctest 1/1, game launches**_

## NPC minds: drives + need-driven decisions

- Every NPC now has a stable **personality drive** — Cultivation, Wealth, Family, Duty, or Survival — derived from occupation/realm/workplace at town generation (overridable per-NPC in `towns.json`), inherited by children with a mutation chance. The people panel shows `Drive: … · now: <intent>`.
- New `NpcMindEngine` scores actions hourly for detailed NPCs (current town + all named NPCs; distant towns summarized daily):
  - **Eat:** buys a travel ration from town stock when hungry (stock decrements, NPC gold pays the real quoted price) or eats from their own pack.
  - **Sleep:** intent overrides the schedule kind, so exhaustion sends them to bed instead of blindly working.
  - **Treat:** visits the clinic when injured/sick — sickness/toxins cured, soul injuries eased, injuries treated (healer availability respected).
  - **Work / Teach / Serve / Guard / Cultivate / Socialize:** intent labels from drive + role, feeding existing systems (keeper production, cultivation progress, relationship events, family visits).
- Drive weight tables (eat thresholds, action weights) live in `balance.json` (`mind.drives`), with per-NPC seeded preference jitter. Decisions are fully deterministic (same seed → same intents across runs).
- **Relaxed NPC starvation/exhaustion death:** collapse strikes while starved/sleep-deprived accumulate daily up to **6** (player: 3), clear when fed (hunger <70) and rested below threshold. Deaths are announced in the world feed. Distant towns get a daily summarized pass (abstract eating/resting) so needs stay sane without per-tick cost.
- The existing occupation `goal` field now carries the mind's current intent.

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2792 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs

## Notes
- Save schema v35 persists drive, strikes, and last-strike day per NPC.
- Follow-ups in this workstream: memory of the player (favor/grudge weighting), hire/favor levers, drive drift, household pooling, death inheritance/succession.
