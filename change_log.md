# Terra — Latest Change Log

_Last updated: 2026-12-06 (M3: life ripple — drive drift, household sharing, inheritance & succession)_
_BRANCH: `tinsel_alpha` · Save schema: **v36** · Tests: **2,814 deterministic checks passed, ctest 1/1, game launches**_

## Life ripple for NPC deaths & aging

- **Death ripple (natural/exhaustion deaths):** living kin grieve (−30 mental fatigue, "bereaved" relationship record); the spouse inherits half the coin plus up to three household stacks and is unlinked; children split a quarter of the coin. Player kills are unchanged (full-inventory loot pile instead).
- **Service succession:** when a shop/clinic keeper dies, town reconciliation promotes an eligible resident into the role (persisted keeper overrides consulted by service availability and keeper production), so towns don't permanently lose services.
- **Drive drift:** yearly, seeded — personalities evolve with age (young → cultivation/survival, mid-life → family/wealth, elder → duty), so long-lived worlds don't freeze their casts.
- **Household pooling:** a hungry NPC with no food or gold eats a ration shared by their spouse (family drives buy for the household, per Phase F links).

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2814 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs

## Notes
- Save schema v36 persists service keeper overrides.
- Remaining in this workstream: M4 distant-town summarized mind polish and anti-spiral guardrails (purchase caps, evaluation budgeting).
