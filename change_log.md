# Terra — Latest Change Log

_Last updated: 2026-12-06 (M4: distant summarized minds & anti-spiral guardrails — completes NPC mind engine M1–M4)_
_BRANCH: `tinsel_alpha` · Save schema: **v37** · Tests: **2,827 deterministic checks passed, ctest 1/1, game launches**_

## Distant NPCs live fuller lives, with spiral guardrails

- **Summarized distant minds completed:** townsfolk in faraway towns now also buy rations abstractly in the daily summary (under the same daily purchase cap as detailed minds) and pay for clinic treatment of injuries — distant towns visibly eat and heal between visits instead of only sleeping/working.
- **Daily purchase caps:** each NPC may buy at most `mind.maxDailyPurchases` (default 2) shelf items per day, applied in both detailed and summarized minds, so a hungry crowd can't clear a shop in a spiral. Counters are persisted (save v37).
- **Wealth satiation:** drive-wealth NPCs holding 500+ gold de-weight grinding work (0.4×) in favor of cultivation/socializing (1.3×).
- **Evaluation budget:** background (unnamed) NPC minds evaluate every other hour, staggered by identity hash; named NPCs and the current town still evaluate hourly.
- **Keeper production boost:** shopkeepers are twice as likely to produce stock on days when a shelf is empty, so depleted towns refill faster.
- **Clock fix:** an interrupted activity no longer swallows a 10-minute quantum, and AdvanceDay always passes a full 24 hours of clock time (this surfaced via the forge-workshop income check).

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2827 Terra domain checks passed** (twice, deterministic)
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs

## Notes
- Save schema v37 persists per-NPC daily purchase counters; older saves default them.
- With M4, the NPC mind workstream (M1–M4) and the travel/NPC plan sections are complete.
