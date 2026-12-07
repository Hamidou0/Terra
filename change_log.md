# Terra — Latest Change Log

_Last updated: 2026-12-06 (M2: NPC memory, hire/favor levers, intent visibility)_
_BRANCH: `tinsel_alpha` · Save schema: **v35** · Tests: **2,809 deterministic checks passed, ctest 1/1, game launches**_

## NPC memory & player levers

- **Memory of the player:** mind decisions now read favor. Gratitude (favor ≥20) boosts socializing; grudges (≤−20) suppress it and push NPCs to keep to work. Killing an NPC writes grudges into their kin (spouse/parents: favor −20 + a hostile relationship record), and grudging NPCs **refuse your gifts**.
- **Hire NPCs** (people panel, price shown by drive): Wealth-driven help is cheap (30g), Cultivation-driven experts charge 200g and refuse underpayment. Hired effects: healers treat your ailment/injury, trainers drill their style, others cover your chores (+20 fatigue restored). Hiring earns +5 favor.
- **Ask a favor** (spend 20 favor): token holders part with a teleport token, healers treat you, trainers share pointers, otherwise a shared ration.
- **Intent visibility:** a new Talk topic — *"What are you up to?"* — answers with the NPC's current intent and drive; the people panel already shows `Drive: … · now: <intent>`.
- Drive hire prices are balance data (`mind.drives.*.hirePrice`: cultivation 200 / wealth 30 / family 80 / duty 50 / survival 40).

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2809 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs
