# Terra — Latest Change Log

_Last updated: 2026-12-06 (remaining-tracker run, phases A–N complete)_
_BRANCH: `tinsel_alpha` · Save schema: **v32** · Tests: **2,760 deterministic checks passed, ctest 1/1, game launches**_

## Highlights

- **Movement skills:** Cloud Stride, Gale Rush, Phantom Trail (+ manuals; Wind/Thunder Step annotated). Movement arts add combat initiative speed and multiply travel time, drain Divine Sense per hour, train through use, and are blocked by injured legs or an exhausted pool.
- **Jurisdiction geography:** Green River (village) → Cloudstep (small-town seat, 7 days) → **Stonebridge City** (new large mortal city, 30 days) → Azure Cloud City (~1 year). Long roads have generated waystation stops; journeys hop stop-to-stop (direct walks over 5 days are refused), and teleport formations offer paid premium, org-member, and NPC-token routes.
- **Divine Sense pool:** spendable resource derived from the divine_sense attribute + realm rank; regenerates over time (faster sleeping/meditating), spent by Discover, movement arts, silent locks, and more. Shown in the HUD.
- **NPCs:** fully interactable (talk topics, gifts, marriage, buying held items incl. teleport tokens, attack). Killing a named NPC drops their **full inventory**; background NPCs drop deterministic table loot with rare surprises. Families, player marriage/children, editable wills, and hybrid bounded goals are in.

## Phase details

### A — Decisions & balance foundations
- Life-stage boundaries (cultivation 6, work 12, marriage 16, adult 18, elder 60) in balance data.
- Discovery broad-clue ratio (0.80) formalized and wired into `PerceptionEngine`.
- Seeded statistical harness: 4,000 generated characters assert root leaning/grade distributions.

### B — Recovery resources
- Qi Recovery affinity profile (grade/value/XP) rolled at generation; scales passive/combat Qi recovery and grows through passive ticks.
- Divine Sense spendable pool + persistent out-of-combat Physical Stamina regeneration (sleep restores fully).
- Debug Combat Qi-restore parity with Sparring (every exchange type, no double-restore).
- Save v26.

### M — Movement skills
- New `movement` technique role with `travelSpeedFactor`, `combatSpeedBonus`, `divineSenseCost` (registry-validated; movement arts cannot deal damage).
- Combat: Move actions add initiative speed and spend Divine Sense (shared combatant pool pointer); auto-bouts gain the best bonus.
- Travel: best usable learned art (mastery-scaled, leg-gated) multiplies travel minutes alongside mount/weather/rope; sustained use drains Divine Sense per hour and trains the art.
- Availability grey-outs exhausted pools / injured legs.

### C — Ailments
- Soul injuries, sickness, toxins/venom, curses ticked by `InjuryEngine`: timed kinds expire, curses persist and drain maximum Qi; toxin/sickness sap fatigue, soul/curse halve Divine Sense regen, shared severity stat penalty.
- Sources: deep soul-node combat damage, viper bites, epidemic days, failed heart-demon tribulations.
- Cures: Detoxification Pill, Soul-Nourish Elixir/Pill, Heavenly Medicine (curses), clinic treatment (`TreatAilment` at existing town clinics). Character Sheet Anatomy tab lists ailments.
- Save v27.

### D — Source quality & NPC creation
- All combat-skill manuals carry ladder source qualities; first study rolls flaws by quality and grants scaled starting mastery.
- Trainers and realm-tier ≥2 cultivators author signature techniques at town generation (same custom-technique machinery as players).

### E — Law comprehension
- Explicit Law/Edict comprehension tracks (0–100), grown by aligned passive cultivation and tribulation endurance; feed the breakthrough chance factor.
- Per-realm comprehension requirements from Deity Transformation up; five-element harmonization gate for Spatial Tempering.
- Save v28.

### F — Society (hybrid autonomy)
- NPC spouse/parent links and bounded daily goals for named NPCs (teach/serve/guard/cultivate/work, assigned deterministically by occupation); background population stays scripted.
- Monthly pulse marriages; births prefer real couples (parent-profile inheritance, recorded parentage) and the player's own family.
- `MarryNpc` / `WriteWill` commands; Society sheet tab shows family and will controls. Heir succession honors will allocations (default half otherwise).
- Save v29.

### N — NPC interaction & death loot
- People panel: Talk (greeting, rumors, directions, person, token), Gift (+favor, trains Charm), Marry, Buy held item (favor-discounted), Attack.
- `AttackNpc` resolves through shared auto-bout machinery. Named kills drop the full inventory (instances, gear, gold/stones) as a loot pile (+notoriety); background kills drop deterministic role-table loot (traveler/patrol/caravan/rogue) with a rare surprise item. Defeat: injury + gold loss.
- Dead NPCs stay dead across reconciliation/loads.

### G — Organizations
- Contribution-threshold rank promotion on quest turn-in (split service/reputation/contribution/loyalty ledgers already existed).
- Symmetric organization relations (−100…100) drifting monthly in the pulse.
- Affiliation concealment toggle; detection via witnesses/records or overwhelming perception (loyalty-scaled threshold, doubled when concealed); sharp-eyed NPCs remark on it.
- Organizations tab: ledgers, concealment toggle, relation standings. Save v30.

### H — Utility arts & infiltration-lite
- `UtilitySkillEngine`: per-skill proficiency XP grown through use.
- Charm discounts buys / improves sells; Stealth+Illusion concealment softens wanted shop refusals.
- Beast pacification in look-for hunts (calm outcome, no loot). Scheduling reduces activity interruption chance.
- Locked site chests: plain open refused; Force (Strength), Blast (Qi, singes contents), Silent (Dexterity + lock/stealth proficiency, spends Divine Sense).
- Save v31.

### I — Geography & teleport formations
- New `small_town` tier; Cloudstep reclassed as small-town seat; **Stonebridge City** authored (full buildings/NPCs/locations, mortal_city tier).
- Routes: 168h / 720h / 8760h between adjacent seats (complete-graph routes chain through seats).
- Generated waystation stops at load for adjacent-tier roads (both directions; 1-day legs on the week road, 5-day legs beyond), placed along the road line on an expanded 25×19 grid map.
- Inter-city walks longer than the longest leg (5 days) are refused — travel stop-to-stop via cumulative segment accounting.
- Teleport formations at Stonebridge/Azure: token (free, consumed), org-member slot (half price from rank 2), premium public pad (double). Tokens drop from/sell by keeper NPCs; Azure spirit market stocks them. Arrival sets a checkpoint.
- Public station tiers key off tier index ≥3 for the top grade.

### J — Combat completion
- Momentum flip streaks add damage; consecutive successful defenses build poise (extra body/soul defense until a hit lands).
- Data-driven anatomy specials: wings/tail evade, horns parry, third eye soul defense (condition-scaled, accumulated at combatant creation).
- Predictive-lite AI: Tactical/Genius read the rival's last technique and weight guards/interrupts (Sparring passes it).
- Regression action lock consumed by auto-bouts; technique `cooldown` fields rejected at load (no-cooldown model).

### K — Crafting & economy completion
- Ingredient timeline placement (1–10000 per lot): validated, quantity-weighted on merge, ordered accumulation, included in batch fingerprint; per-material slider in the crafting panel.
- Advanced runes: Swift (+speed, −Qi cost) and Focus (−Qi cost) runes; effects aggregated across equipped gear into combat skills.
- Farm plots roll soil quality at planting (ambient-scaled), dividing growth time; shown in the farm panel.
- Checkpoints snapshot crafting state; ordinary death rolls recipes back to the checkpoint while world knowledge (sites, visited ground) persists. Save v32.

### L — Presentation completion
- Character Sheet: effective (base) attribute values, birth-fixed potential labeling, Divine Sense pool + Qi Recovery profile readouts, law comprehension tracks, distinct observed-form/flawed-form technique lines.
- Grid map highlights the active journey road (gold waystations/edges).
- Main menu legacy-artifact browser (view-only list of past-life records).

## Verification
- `cmake --build --preset windows-msvc-debug -- /m:1` — SUCCESS
- `.\build\Debug\TerraTests.exe` — **All 2760 Terra domain checks passed**
- `ctest --test-dir build -C Debug --output-on-failure` — 1/1 passed
- `TerraRPG.exe` launch sanity — starts and runs

## Still deferred by decision
Full predictive/counter combat AI, isometric overworld with walkable towns, editable-will sibling consequences, full autonomous NPC society simulation, regional-capital (tier-4) city content beyond the formation gate.
