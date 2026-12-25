# Terra â€” Session Change Log

This file records the changes made during the current implementation session so they can be reviewed and tracked. It covers the Milestone A foundation work, the combat sandbox / two-phase combat work, Master Mode character setup, and the cultivation realm/talent/cost/difficulty overhaul.

## 0. Environment, dangerous terrain, 60-biome coverage, and Routes quotes (latest)

- Added `src/systems/CellEnvironment.h` (per-cell Qi/elements/hazard lists), `src/systems/MethodAlignment.h` (deduped alignment, max-weight saturation, active-hazard affinity), `src/systems/TerrainHazardEngine.{h,cpp}`, and `InjuryEngine::applyEnvironmentalBurn` (environmental_burn injuries with Critical treatment gate and no new Ailment kinds).
- Added `data/terrain_hazards.json` (34 hazards) and expanded `data/biomes.json` to 60 biomes (34 surface / 22 cave / 4 peak) with fixed `underground_river` and `aurora_ridge` links. Added `tools/method_profiles.py` and generated profiles for all 141 methods; loader validation now enforces hazard/biome references, coverage invariants, access links, and blood option-B shape.
- Reworked `WorldRegionEngine`, `WildernessEngine`, `LocalAreaEngine`, and `GameSession` for deterministic palette coverage, guaranteed cave/peak access, hazard clusters/exclusions, hidden rewards in hazard pockets, 10-minute hazard ticks, suppressed abstract/transit exposure, deferred single-death traversal aggregate clock semantics, sleep/activity interruption, hazard-aware Dijkstra pathing with `avoidHazards`, cave/peak standing-marker contract, and shared Routes `TravelQuote` execution/UI (including `LeaveLocation` transit/rope/DS fallback).
- UI: `LocalAreaPanel` and `RealmMapPanel` now show hazard overlays/estimates/affinity/resistance, path-preview warnings and hazard-cell highlights, and default-on avoidance checkboxes; `WorldScreen` Routes buttons/hover/inspector/return-to-town use effective quotes.
- Tests: World suite expanded with coverage, alignment, hazard runtime, injury thresholds, sleep interruption, save round-trip, auto-path, marker/cave contract, and Routes quote checks; Core suite adds loader rejection for broken access links. Final counts: Core 25,770 / Combat 1,299 / Cultivation 840 / World 8,310 (36,219 checks). Save schema unchanged (v56).

## 1. Build, project structure, and tooling

- Split the build into three CMake targets:
  - `TerraDomain` â€” data/registry, core, systems. No SDL/ImGui dependency.
  - `TerraRPG` â€” SDL3/Dear ImGui presentation layer.
  - `TerraTests` â€” domain smoke tests run through CTest.
- Added `TERRA_DATA_DIR` as a public compile definition for the domain target.
- Added a post-build data copy into the executable directory.
- Added/save-directory compile definition for JSON saves.
- Added the new UI source files to the `TerraRPG` target.
- Updated `.vscode/launch.json` and `.vscode/tasks.json`.
- Added `/saves/` to `.gitignore`.

## 2. Data and configuration

- Added `data/balance.json` and `src/config/BalanceConfig.{h,cpp}` for tunable character, cultivation, combat, and derived-stat coefficients.
- Added/expanded JSON registries:
  - `data/anatomy.json`
  - `data/elements.json`
  - `data/races.json`
  - `data/backgrounds.json`
  - `data/methods.json`
  - `data/techniques.json`
  - `data/utility_skills.json`
  - `data/organizations.json`
  - `data/activities.json`
  - `data/recipes.json`
  - `data/buildings.json`
  - `data/world_templates.json`
  - `data/balance.json`
- Added `src/registry/Definitions.h` so registry structs match the JSON payloads.
- Expanded `GameDataRegistry` to load and validate 15 registries plus the item bank.
- Added schema/version checks, required-entry checks, unique-ID checks, range checks, internal cross-references, and cross-registry item reference validation for starting gear, recipes, and technique manuals.
- Grade ordering now follows `gradeOrder` in `attributes.json` rather than alphabetical map order.
- Renamed `Basic Offense` to `Basic Punch` and made it Qi-free.
- Renamed `Basic Defensive` to `Basic Defense`.

## 3. Core model

- Added:
  - `src/core/Anatomy.h`
  - `src/core/Ancestry.h`
  - `src/core/DomainEvent.h`
  - `src/core/Command.h`
  - `src/core/GameState.h`
- Expanded `Character.h` with ancestry, anatomy, society, lifespan, movement, and history state.
- Expanded `Combat.h` with combatant resource/status fields, technique skills, results, AI tiers, and anatomy/health state.
- Expanded cultivation state in `Cultivation.h`.

## 4. Systems

- Added `AncestryEngine` for grade inheritance, parent compatibility, dominant ancestry, and outlier rolls.
- Added `DerivedStatsEngine` for Physical/Soul HP, defenses, speed, Qi power, soul power, stamina, and combat Qi recovery.
- Added `SaveManager` with a versioned JSON save format and round-trip load.
- Rewrote `CharacterGenerator` for race/subrace generation and parent-lineage generation.
- Rewrote `CultivationEngine` to use `BalanceConfig` and registered realms/methods.
- Expanded `CombatEngine` with damage, reactions, speed/evade/parry rules, stagger, momentum, anatomy damage, and flee.
- Added `CombatEngine::canAfford` / `spendSkillCost` debug helpers.
- Kept/extended `CombatAIEngine` with Novice random affordable-skill selection.
- Added combat sandbox / sparring helpers in the UI layer.

## 5. App and UI

- Added `src/app/GameSession.{h,cpp}`:
  - command execution
  - domain event log
  - save/load
  - world/day advancement
- Added a state-machine screen router in `ImGuiSDLApp`.
- Split the UI into:
  - `MainMenuScreen`
  - `CharacterCreationScreen`
  - `CharacterSheetScreen`
  - `InventoryScreen`
  - `CultivationScreen`
  - `SparringScreen`
  - `WorldScreen`
  - `DebugCombatScreen`
- Added a shared jade/gold `Theme`.
- Added a Main Menu **Debug Tools** panel.
- Added the Combat Sandbox:
  - editable stats/resources for both fighters
  - manual/AI action selection
  - Phase 1 / Phase 2 flow
  - Attack Through, Endure, Evade, Parry, Quick Defense, Flee reactions
  - compact three-line combat log
  - log cleared every two exchanges

## 6. Tests and documentation

- Added `tests/Tests.cpp` covering:
  - registry loading and validation
  - all-subrace generation
  - lineage generation
  - incompatible pairings
  - meditation
  - derived stats
  - save/load round trips
- `ctest` passes.
- Updated:
  - `README.md`
  - `Xianxia_RPG_Architecture_and_Mechanics_Specification.txt`
  - `Xianxia_RPG_Master_Functionality_Tracker.txt`

## 7. Combat conflict-resolution changes (this pass)

- Removed the separate `basic_attack` technique and the Basic Attack action from both combat UIs; Basic Punch is the free basic strike.
- Renamed `basicAttackDamage` to `unarmedDamage` and removed the unused `performBasicAttack` helper. Unarmed damage remains only as a fallback when a fighter has no learned offensive technique.
- Split Phase 1 into an Attack/Defend/Flee intent with separate attack-technique and defense-technique selectors.
- Renamed Basic Defensive to Basic Defense.
- Added the basic natural defense path (Basic Defense is a Phase 1 technique, not a Phase 2 reaction name).
- Remapped Parry success:
  - 20% at 80% Dexterity / 70% Strength
  - 40% at 100% Dexterity / 100% Strength
  - 60% at 200% Dexterity / 200% Strength
  - interpolated using the lower of the Dexterity and Strength ratios
- Changed momentum handling:
  - landed attacks reduce attacker momentum by 1.0 and return 0.5, for a net loss of 0.5 (floored at zero)
  - failed defense/evade/parry reduces defender momentum and grants the attacker 0.5
  - successful defense/evade/parry/Quick Defense increases defender momentum
- Added flee pursuit:
  - pursuer chooses whether to chase
  - escapees at least 50% faster than the pursuer are uncatchable
  - a caught escapee takes a critical hit and the fight resumes on a new round if alive
  - a failed catch lets the escapee get away
- Added an optional toggle for the raw post-mitigation damage readout.
- Ported the two-phase flow, compact three-line log, two-round log clearing, flee pursuit, and raw-damage toggle to the full-game Sparring screen.
- Updated the specification, README, and functionality tracker for the new combat rules.

## 8. Stamina recovery

- Added `CombatEngine::restoreStaminaAfterRound`, restoring a configurable fraction of maximum Physical Stamina after each exchange.
- Baseline recovery is 5% of maximum per exchange (`staminaRecoveryFraction`).
- Defense-versus-defense exchanges recover 5% more (`defenseVsDefenseStaminaBonus`), i.e. 5.25% of maximum.
- Applied the recovery in both the full-game Sparring screen and the Debug Combat Sandbox.

## 9. Master Mode

- Added **Debug Tools â†’ Master Mode** to the main menu. It uses the same character-creation flow as New Game.
- Master Mode starts a fresh draft and exposes editable setup controls before the journey begins:
  - core attribute numeric values, potential grades, and experience
  - age, maximum lifespan, and movement multiplier
  - Spiritual Root grade, value, and neutrality
  - elemental affinity grades, values, learning speed, resistance, and comprehension
- Added setup-time grants:
  - learn every configured cultivation method, or individual methods
  - learn every configured combat technique, or individual techniques
  - add every configured item, or individual items
- Master Mode raises the draft's carry capacity enough to hold the full item catalog, so all grants can be taken before play.
- Added `CharacterCreationScreen::startFresh(bool masterMode)` so New Game and Master Mode both reset stale creation state.
- Beginning a Master Mode journey starts the normal game with the edited character while retaining the Master Mode flag for in-game sandbox controls.
- Master Mode is recorded on `GameState::masterMode` and persisted in saves, so the flag survives the journey and is restored on load.
- Added a **Master Mode â€” Qi Sandbox** section to the Cultivation screen: an arbitrary-amount field plus a button that issues `MasterAdjustQi` to add the entered value to both current Qi and maximum Qi. The command rejects non-positive amounts and is unavailable outside Master Mode.
- Extended the save/load round-trip test to cover the persisted Master Mode flag.
- Updated `README.md`, the mechanics specification, and the functionality tracker for Master Mode.

## 10. Meditation and maximum-Qi scaling

- Meditation Qi intake now multiplies the configured ambient rate by Spiritual Root grade (registry growth multiplier) and value, Qi Control, Spiritual Essence, Divine Sense, and the active method's Qi Recovery multiplier.
- Maximum-Qi growth is now a visible per-hour gain (`maximumQiGrowthBasePerHour`, default 0.004) scaled by Spiritual Root grade/value, Spiritual Essence, Constitution, Insight, and the active method's Qi Capacity multiplier. Previously it was roughly 0.00005 per 8-hour session and did not depend on root, body stats, or the method.
- Capacity growth is applied before Qi intake, so meditating at full capacity still increases both maximum and current Qi.
- The meditation event log now reports maximum Qi gained alongside current Qi gained.
- Added tunables to `BalanceConfig` and `data/balance.json`: `meditationEssenceBaseline/Divisor`, `meditationInsightBaseline/Divisor`, `meditationDivineSenseBaseline/Divisor`, `maximumQiGrowthBasePerHour`, and `maximumQiGrowthConstitutionBaseline/Divisor`.
- Added regression checks for root/attribute scaling, active-method scaling, and full-capacity meditation growth.

## 11. Cultivation realm display, method talent, cost scaling, and breakthrough difficulty

- Realm display now shows the parent realm name plus the stage in both the Character Sheet and the Cultivation screen (for example, `Foundation Establishment - Middle`), with the realm group shown alongside it.
- Added a permanent per-character talent roll to every learned cultivation method. A method's talent is drawn once from its grade range and stored on `CultivationMethodState::talentMultiplier`; it is rolled during background starting-method creation, Master Mode grants, and manual learning.
- Added grade talent ranges to `BalanceConfig` / `data/balance.json`: D `0.05-0.25`, C `0.80-1.20`, B `1.50-2.50`, A `3.00-5.00`, S `8.00-12.00`. C averages 1.0, so S averages 10x C.
- Cultivating without an active method now uses `noActiveMethodCultivationMultiplier` (default `0.05`), making it 5% as effective as baseline C-grade cultivation for both Qi intake and maximum-Qi growth.
- Meditation applies `rolled talent x method specialization` separately to current-Qi intake (Qi Recovery) and maximum-Qi growth (Qi Capacity). Passive Qi recovery and the derived-stat recovery estimate use the same method contribution.
- Breakthrough Qi costs now scale from the cost of the last successful transition. Minor stages within a realm use `minorBreakthroughCostMultiplier` (default 2x); entering another realm uses that realm's `majorBreakthroughCostMultiplier` (default 10x; later immortal realms use 100x). Costs are capped by `maximumBreakthroughQiCost` and displayed before an attempt.
- A failed attempt no longer advances cost scaling, so retrying the same stage costs the same amount until a success.
- Added persistent `breakthroughDifficulty` (0-100), configured per realm/stage in `data/realms.json` with `breakthroughDifficultyBase` and `breakthroughDifficultyStep`. Failed attempts add `failedBreakthroughDifficultyIncrease`; successful attempts reset it.
- Success chance uses `(1 - difficulty / 100) ^ breakthroughDifficultyExponent` before Insight, Spiritual Root, and method modifiers. Difficulty 0 is a guaranteed success; difficulty 100 is impossible until reduced.
- Added typed item field `breakthroughDifficultyReduction` and three aids in `data/items.json`: Breakthrough Pill (-10), Spirit-Condensation Pill (-20), and Heavenly Breakthrough Talisman (-35). Reductions accumulate in `pendingBreakthroughReduction` up to `maximumPendingBreakthroughReduction` (default 200) and are spent by the next attempt.
- Added `UseBreakthroughItem` to the command model and the Cultivation screen, along with previews of pending reductions, effective difficulty, success chance, and the actual Qi cost.
- Saves now persist method talent rolls, the last successful breakthrough cost anchor, persistent breakthrough difficulty, and pending item reduction. Older saves receive a deterministic grade-midpoint talent fallback and a zero failure penalty.
- Added regression tests for realm-grade talent ratios (no method/C/S), cost multipliers (2x/10x/100x), the exponential difficulty curve, item reductions, difficulty clamps, typed item data, and save round trips for the new fields.

## 12. Realm progression multipliers

- Extended destination-realm config in `data/realms.json` with `qiGrowthMultiplier` and `coreAttributeMultiplier`; cost, Qi-growth, and core-attribute multipliers stay separate and data-driven. `GameDataRegistry` parses them and rejects negative values.
- Set the 100x breakthrough-cost tier from Body Integration onward: Body Integration, Grand Ascension, True Immortal, Golden Immortal, Taiyi Jade Immortal, and Dao Ancestor. Earlier destination realms use the standard 10x tier.
- Standard 10x major realms use `qiGrowthMultiplier` 7x and `coreAttributeMultiplier` 3x. Body Integration and later 100x realms use 50x and 10x respectively.
- The current major realm's Qi growth multiplier now scales meditation current-Qi intake, meditation maximum-Qi growth, and passive Qi recovery. It does not multiply stored current Qi, maximum Qi, realm thresholds, or breakthrough costs. Minor-stage breakthroughs retain the current realm multiplier.
- Successful major-realm entry permanently multiplies both the base numeric value and all method-tied numeric values of every core attribute by the destination's `coreAttributeMultiplier`. The configured breakthrough attribute gain is applied afterward, preserving the existing base-versus-method-tied split. Minor breakthroughs apply no realm-wide attribute multiplication.
- `CultivationEngine` now exposes current/next Qi growth and next core-attribute multiplier previews. The Cultivation screen shows the current realm multiplier plus the after-success Qi growth and core-attribute multipliers alongside the actual cost, difficulty, and success chance.
- Successful-breakthrough feedback reports the applied or retained Qi growth multiplier and the core-attribute multiplier.
- Passive Qi recovery is recalculated immediately after a successful breakthrough so the UI reflects the new realm multiplier.
- Added regression coverage for loaded realm multipliers, 50x meditation/passive-recovery scaling, minor-versus-major previews, base and method-tied attribute multiplication before gain, no multiplication on minor stages, and multiplier feedback text.

## 13. Technique attribute XP and deliberate training

- Added `attributeXpPerHour` to `TechniqueDefinition` and `data/techniques.json`, keyed by registered core attribute ID. Rates are non-negative and validated against the attribute registry. Manual items still only grant the technique; XP rates live on the technique.
- Added rates to every existing offensive and defensive technique, plus a non-damaging `push_ups` training technique with Strength and Physical Stamina rates. Push-Ups is in the default known-technique set, and a training manual is available in the item bank.
- Added `AttributeProgressionEngine`:
  - deliberate training awards `attributeXpPerHour x hours` through the existing `CultivationEngine::trainAttribute` level-up rules
  - potential-grade growth multipliers are preserved
  - training projections show attributed XP and expected value gains before starting
  - combat credit is tracked separately for every attribute and reset by `beginCombatEncounter`
- Combat technique credits one hour per successful use, capped at 10 credited hours per attribute per encounter. The cap values are data-driven in `balance.json` (`combatTechniqueXpHoursPerUse`, `combatTechniqueXpAttributeHourCap`).
- Extended `CombatResult` with `attackConnected` and `defenseApplied` flags:
  - an offensive technique connects even when the target's defense reduces damage to zero
  - a defensive technique counts when it actually meets an incoming attack, even if chip damage gets through
  - evaded or interrupted attacks, failed Quick Defenses, unaffordable actions, and defenses chosen without an incoming attack do not award XP
  - each executed technique is awarded once, including Phase 2 and Attack Through resolutions
- Added `TrainTechnique` to the command model. Training advances the in-game clock through `GameSession::advanceHours`, which accumulates whole hours and rolls complete days through the normal day/age/passive-recovery path. `GameState::hoursIntoDay` is saved and loaded.
- Character Sheet now has a Techniques tab that lists training rates, shows projected training XP for a chosen whole-hour duration, and reports actual gains. A started session can be advanced one hour at a time, completed in one step, or stopped mid-session with earned gains kept. Sparring and Debug Combat technique details also show training rates and the combat cap rule.
- Combat XP messages report gains per attribute and mark awards limited by the encounter cap.
- Added regression coverage for technique rate data, Push-Ups safety, training XP and potential-grade scaling, level-ups feeding effective attributes, combat-hour caps, per-attribute independence, encounter resets, and the new combat result flags.

## 14. Save schema migrations

- Bumped the save schema to version 2 and added an explicit migration chain instead of accepting only the current version.
- Added a v1-to-v2 migration that supplies the clock (`hoursIntoDay`), Master Mode flag, world containers, character containers, learned/remembered lists, and cultivation defaults when older files omit them.
- Saves from a newer unsupported schema are rejected with a clear error; older supported saves are transformed before parsing.
- Added regression coverage that loads a minimal schema-v1 save, verifies migrated defaults and character data, and rejects a future schema version.

## 15. Technique mastery and rank progression

- Added per-character `TechniqueMasteryState` with technique ID, rank, mastery level, and mastery XP. Learned techniques start at mastery level 0 and their definition's base rank.
- Added `TechniqueProgressionEngine`:
  - successful combat uses award mastery XP
  - deliberate training awards mastery XP per hour
  - mastery levels use configurable increasing thresholds
  - a technique at maximum mastery evolves from rank 1 to rank 2 through use
  - higher ranks remain reserved for manual/authored content
- Effective technique combat stats are now computed from base data, mastery level, and rank. Both combat resolution and UI previews use the same effective values.
- Character Sheet, Sparring, and Debug Combat show mastery level, mastery XP, rank, and effective technique stats.
- Technique mastery is persisted in saves and defaulted for older saves.
- Added mastery tunables to `data/balance.json` and `BalanceConfig`.
- Added regression coverage for initial state, combat/training mastery XP, maximum-level rank evolution, effective stat growth, and save/load round trips.

## 16. Elemental affinity progression

- Added `AffinityProgressionEngine` for affinity XP, numeric value growth, and grade-based ceilings.
- Successful use of an elemental technique awards affinity XP; deliberate study awards XP per hour. Both apply the affinity grade's growth multiplier.
- Affinity XP thresholds use the current numeric value, so later points cost more. Grade maximum multipliers raise the usual ceiling.
- Current elemental affinity now scales matching technique output and reduces matching technique Qi cost through the shared effective-technique calculation.
- Character Sheet's Spiritual Root tab shows affinity XP toward the next value and provides projected/awarded deliberate study controls.
- Added affinity progression tunables to `data/balance.json` and `BalanceConfig`.
- Added regression coverage for study projections, level thresholds, grade-scaled XP, elemental combat XP, and affinity effects on technique damage and Qi cost.

## 17. Shared world clock, activities, jobs, and training execution

- Added a shared `ActivityState` and `ActivityEngine` for meditation, technique training, affinity study, generic activities/jobs, and explicit waits.
- Activities are applied one hour at a time, so advancing, completing, stopping, or interrupting keeps already-earned gains and cannot replay a completed hour.
- Added `BeginActivity`, `AdvanceActivity`, and `StopActivity` commands. The active activity and its progress are persisted in saves and resume after load.
- Every activity hour flows through `GameSession::advanceHours`, which advances the clock, character age, passive Qi recovery, world day, and NPC simulation through the same path.
- Added a `GameSession::interruptActivity` hook and an `activity.interruptionChancePerHour` balance setting for future world-event interruptions.
- Meditation, Character Sheet training, affinity study, and World activities now use the shared activity controls instead of screen-local timers.
- Added activity `attributeXpPerHour`, spirit-stone rewards, optional organization credit, and validation to `data/activities.json` and the registry.
- Added `Character::spiritStones`, persisted it, and displayed it in the World screen.
- Added regression coverage for one-hour activity gains, stopping with gains kept, job rewards, completion, unknown activities, and save/load of activity progress and spirit stones.

## 18. Equipment, armor, and weapons

- Added typed equipment fields to item definitions: equipment slots, attribute requirements, magical flag, element, typed weapon damage, physical/soul reduction percentages, absorption cap, and maximum durability.
- Added `EquipmentEngine` for slot resolution, requirement evaluation, equip/unequip, weapon damage, armor mitigation, and durability loss.
- Physical items work at full value when requirements are met, at one-third value when every required attribute is at least half, and are unusable below half. Magical items require every listed attribute.
- Equipped weapons add typed damage to effective techniques. Equipped armor adds flat defense plus configured percentage mitigation and an absorption cap.
- Combat damage now applies armor after defenses. Hits above the absorption cap remove one durability; hits at least twice the cap destroy the armor after protecting against that hit. Durability is persisted through inventory stacks.
- Inventory now shows weapon/armor durability, requirement tooltips, equip/unequip actions, and the equipped loadout.
- Updated the starter weapon/armor data with typed requirements, reductions, absorption caps, and durability values.
- Added regression coverage for requirement effectiveness, magical requirements, weapon damage, armor HP mitigation, and durability loss.

## 19. Persistent injuries and recovery

- Added persistent `Injury` state with type, anatomy node, severity, remaining/total healing hours, treatment requirement, treated state, and description.
- Combat anatomy damage now writes back to the character after each exchange and creates persistent injuries below configured integrity thresholds.
- Injury state reduces anatomy integrity, which already feeds derived-stat efficiency.
- Added `InjuryEngine` for combat writeback, shared-clock healing, natural recovery, treatment, and injury removal.
- Critical injuries require treatment; Minor/Severe injuries heal naturally. Treatment consumes a Minor Healing Pill and reduces remaining recovery time.
- Character Sheet's Anatomy tab lists active injuries, recovery progress, treatment requirements, and a Treat action.
- Added injury rates/thresholds to `data/balance.json` and `BalanceConfig`.
- Injuries are saved and loaded; migration supplies an empty list for older saves.
- Added regression coverage for combat injury creation, anatomy efficiency loss, treatment-gated recovery, healing, integrity restoration, and save/load.

## 20. Needs and fatigue

- Added persistent needs state: hunger, sleep need, physical fatigue, and mental fatigue. Fatigue values are remaining capacity; the lower value is the limiting display.
- Added `NeedsEngine` for shared-clock need growth, activity fatigue, passive recovery, eating, sleeping, realm need suppression, and the fatigue debuff multiplier.
- Activities now consume fatigue through the shared clock; meditation drains mental fatigue; sleep restores sleep and both fatigue pools.
- Hunger and sleep growth fall to 5% at Foundation Establishment and zero at Core Formation and higher. Fatigue accumulation continues at much smaller realm-scaled rates.
- Added fatigue debuffs to derived defenses, attack speed, movement, and stamina below the configured threshold.
- Added a Travel Ration food item and `Eat` command; `Sleep` is a shared activity with per-hour/complete/wake controls.
- Added a Character Sheet Condition tab showing needs, limiting fatigue, the current debuff multiplier, warnings, eating, and sleep controls.
- Needs are saved, loaded, and migrated with safe defaults.
- Added regression coverage for need growth, activity fatigue, fatigue debuffs, eating, sleeping, high-realm suppression, and save/load.

## 21. Starter towns, services, and persistent NPCs

- Added `data/towns.json` with Green River Town and Cloudstep Market. Each has a general store, armorer, weaponsmith, library, and tavern.
- Added `TownDefinition`, town building/service data, schedules, NPC identities/dialogue, fixed stock, meal, and lodging configuration. Registry parsing validates service types, references, stock items, and schedules.
- Added `TownEngine` for service availability by local hour, stock initialization and depletion, buying at listed value, selling at half value, tavern meals, and paid lodging.
- Added the Towns tab to the World screen with shop stock, buy/sell panels, tavern meal/lodging, and a town roster.
- Buying respects spirit stones and inventory capacity. Selling rejects equipped items. Buying a manual only adds the item; study remains the existing learning path.
- Added 14 persistent service/resident NPCs generated once through the character generator and stored in the world. Schedules use the shared clock; service NPCs become unavailable outside work hours with a next-return notice.
- Extended NPC persistence with workplace, home, schedule, dialogue, and current location. Location updates on clock advances.
- Added town stock persistence and save/load support for NPC schedules and dialogue.
- Added regression coverage for town data, service schedules, purchases, sales, new-game NPC generation, stock initialization, and save/load of town/NPC state.

## 22. Global clock, new-run reset, anatomy targeting, and limb-dependent equipment

- Added a global Day/HH:MM clock overlay plus active-activity progress. It reflects shared-clock time advancing only through timed activities and explicit waits.
- Added `GameSession::resetForNewGame()` and call it from New Game and Master Mode so a new run cannot inherit the previous run's world, NPCs, town stock, clock, activity, or events.
- Added data-driven `critical` anatomy flags. Critical physical nodes are Head, Heart, Lungs, and Lower Dantian; Soul Sea and Third Eye remain soul-only.
- Reworked global Physical HP to `Maximum Physical HP x vitalFactor x bodyFactor`, where `vitalFactor` is the product of critical-node conditions and `bodyFactor` is the weighted average condition of non-critical physical nodes. Destroying a critical organ reduces Physical HP to zero.
- Sparring now has a body-part dropdown populated from actual physical opponent anatomy nodes, with readable names and stable IDs. Invalid and soul-only targets are rejected with a clear message; the old unordered-map fallback is removed.
- `AnatomyState::effect` now derives penalties from current integrity, so persistent injuries affect derived stats immediately.
- Added data-driven required anatomy to weapons and techniques. Weapon contribution scales with the weakest required limb; two-handed weapons use both arms; a required limb below 10% blocks the weapon/technique with explicit feedback. Healing restores effectiveness automatically.
- Added technique/weapon anatomy gate fields to `CombatSkill`, with Sparring and Debug Combat falling back to natural defense or rejecting the action when a required limb is too injured.
- Added visual feedback for invalid targets and disabled techniques/weapons, plus tests for critical-organ HP capping, additional critical/non-critical damage, destruction, deterministic target validation, one-handed and two-handed limb scaling, the 10% block threshold, and healing recovery.
- Updated the architecture specification and master functionality tracker for the new anatomy/equipment decisions.

## 23. Anatomy/equipment limitation follow-up

- Internal damage paths now receive a `DamageApplication` result and append an explicit message when a requested node such as `torso` is absent and a deterministic fallback was used.
- Armor durability is tracked per equipped slot through `CombatArmorLayer` and pending per-slot loss maps. The armor layer that absorbs the relevant physical/soul damage takes durability loss, and all equipped armor slots persist independently.
- Added a head armor item so non-body durability is exercised in play and tests.
- Separated technique learning prerequisites (`requirements.anatomy`) from combat limb dependencies (`combatAnatomy`). `TechniqueProgressionEngine` now scales/blocks only from `combatAnatomy`.
- Added data-driven `targetingFactor` and `targetingDamageMultiplier` to anatomy definitions. Derived combatants carry these values; Sparring has an Auto Target button and the shared damage path applies per-node outgoing damage modifiers.
- Added `CombatEngine::recommendedAnatomyTarget` and surfaced internal fallback messages through combat results.
- Added regression coverage for internal fallback reporting, auto-target scoring, per-node damage modifiers, non-body armor durability, and the split between learning and combat anatomy data.
- Updated the architecture specification and tracker for per-slot durability, auto-targeting, per-node modifiers, and separated anatomy lists.

## 24. Targeted attack speed, Head/Torso hit rolls, and flat-armor cleanup

- Added a baseline non-critical Torso node to anatomy data and every race baseline. Older saves receive a Torso node on load if it is missing.
- Added data-driven anatomy targeting fields:
  - `targetingHitChance`
  - `targetingSpeedMultiplier`
- Head and Torso have low base hit chances. The chance increases or decreases with attacker Dexterity relative to the defender using the configured `targetedDexterityChanceScale`.
- Failed Head/Torso strikes are redirected to the right arm, then the left arm, then a deterministic physical node. Combat feedback names both the intended and actual target.
- Target selection now multiplies effective attack speed during both-attack initiative ordering. The Sparring target panel shows hit chance and speed multiplier; Debug Combat exposes the same information.
- Recomputed flat armor defense from surviving armor layers after durability loss. Destroyed armor no longer keeps contributing flat defense for the rest of the encounter.
- Internal non-player damage paths continue to use deterministic fallback, now with explicit feedback in combat messages.
- Added tests for equal-Dexterity Head/Torso base chance, higher-Dexterity chance scaling, target speed multipliers, Head failure redirection to an arm, Torso generation on new characters, and destroyed-armor flat-defense removal.
- Updated the architecture specification and functionality tracker for the new targeting and armor rules.

## 25. Equipment lifecycle and inventory UX

- Added equipment repair with spirit-stone costs scaled by missing durability and item value. Repaired gear returns to maximum durability.
- Broken gear can no longer be equipped until repaired.
- Occupied equipment slots now require an explicit swap in the inventory UI instead of silently replacing the existing item.
- Inventory tooltips show requirement failures, magical restrictions, effective weapon damage, and effective soul damage.
- Weapon damage now scales with configured item elemental affinity in addition to requirements, limb condition, mastery, and technique affinity.
- Added repair controls in both the item table and the equipped-slot list.
- Added tests for repair cost, repair restoration, broken-item equip rejection, repaired re-equip, and explicit slot-swap enforcement.

## 26. Injury severity and recovery feedback

- Active injuries now apply severity-based global penalties to body/soul defense, attack speed, movement speed, and physical stamina. Critical injuries are stronger than severe and minor injuries.
- Added injury penalty tunables to `data/balance.json` and `BalanceConfig`.
- Character Sheet injuries now show the affected anatomy's current condition percentage, available healing pills, and a disabled treatment button when no pill is available.
- Healing completion records a world event instead of silently removing the injury.
- Added regression coverage for minor versus critical injury severity penalties.

## 27. Activity interruption, clock phases, and resume feedback

- Consumed the configured `activity.interruptionChancePerHour` in the activity loop. A world-event roll stops before awarding the next hour.
- Inactive/stopped activity hours are never awarded twice.
- Loading an active activity now reports a clearly worded resume message and records it in the event log.
- The global clock now shows Night/Dawn/Day/Dusk alongside Day and HH:MM.
- Added tests for configured interruption (zero progress when interrupted) and save/load activity resume.

## 28. Town travel, restocking, and service feedback

- Added direct town travel. Traveling costs four shared-clock hours, updates `currentTownId`, persists it, and refreshes NPC schedule locations.
- Added configured town restocking at an interval of days. Stock is restored to the configured quantity when due, with a world event.
- Town stock and last restock day are saved and migrated with defaults.
- Unavailable service NPCs now include their authored dialogue line alongside the next return time.
- The Towns panel tracks the current town, allows browsing another town, and exposes a Travel here action.
- Added regression coverage for travel state/time, restock timing, and existing town purchase behavior.

## 29. Perception-gated combat foresight and follow-up mechanics

- Added `PerceptionEngine` and configurable thresholds. Insight gates enemy HP, external anatomy, and technique analysis; Divine Sense contributes to Qi/magic detail and combines with Insight for internal anatomy. Much stronger opponents remain fully concealed.
- Sparring now hides enemy HP bars at low perception, conceals internal anatomy, hides Qi costs without magical perception, and gates hit/speed/damage/critical forecasts behind Insight.
- Injured external anatomy is displayed as condition bars even at low perception; internal nodes stay hidden until the threshold is met.
- Implemented Trained, Tactical, and Genius combat AI behavior over affordable skills.
- Arm and leg conditions now scale parry, evade, pursuit, and flee checks.
- Equipped items can contribute attached offensive/defensive techniques to Sparring.
- Town buy/sell prices now respond to organization reputation, with configured discounts and caps.
- Added a compact condition summary to the Character Sheet overview.
- Added tests for perception thresholds, power concealment, internal anatomy flags, AI tier selection, and leg-injury escape behavior.

## 30. Elemental resistance, attached skills, repeat activity, and reputation pricing

- Elemental techniques now use the defender's matching affinity resistance to reduce physical and soul damage, with a configured minimum multiplier.
- Items can define an attached combat technique; equipped attached skills appear in Sparring without requiring manual learning.
- The global clock offers a Repeat last activity action after a completed activity.
- Town buy/sell prices use the character's best organization reputation, with configured per-point discount and cap.
- Added tests for elemental resistance, perception thresholds, AI tiers, and leg-injury escape behavior.
- Updated the specification and functionality tracker.

## 31. Remaining-gap completion

- Added rune sockets to equipment stacks with socket/unsocket support, rune damage/defense bonuses, persistence, inventory UI, and tests.
- Added attribute-based weapon scaling with configured scaling attribute and per-point coefficient.
- Added supply/demand pricing: low stock raises buy prices and abundant stock lowers sale value.
- NPC needs now advance through the shared clock, and exhausted service NPCs refuse customers.
- Extreme player fatigue forces sleep; starvation progressively erodes maximum Qi and reports a world event.
- Perception now also conceals targets that are ahead by a configured realm gap, in addition to the power-rating gap.
- Added tests for runes, weapon attribute scaling, scarcity pricing, NPC needs, forced sleep, starvation, and higher-realm concealment.

## 32. Layout, merchant, sorting, torso, and real-time clock polish

- Torso targeting is now reliable: base torso hit chance 60% versus 15% for the head.
- Increased the initial window to 1600x1000 and moved playable screens to full-viewport layouts with an internal scroll pane. Long content no longer requires scrolling the main game window.
- Inventory now shows a fixed RPG-style equipment slot table for head, body, main hand, off hand, accessory, and trinket.
- Town trading now requires selecting a merchant/service first. Sell lists only appear for the selected non-tavern merchant and are tied to that selection.
- Added sortable inventory, merchant stock, and sell lists.
- Added real-time world progression: one in-game hour per configured real interval while in playable screens, with active activities advanced through the same clock.
- Updated the specification and functionality tracker.

## 33. Torso targeting reaction-path fix

- Restored Torso base hit chance to 20% (Head remains 15%).
- Fixed the actual bug: basic defensive reactions (Endure/Defend/Evade/Parry) and Quick Defense were applying damage directly to `torso`, bypassing the target roll entirely.
- All defensive resolution paths now use the attacker's selected target, perform the Dexterity-scaled hit roll, and redirect failed Head/Torso strikes to an arm with explicit feedback.
- Added regression coverage proving failed torso attacks during reactions land on an arm while successful rolls damage the torso.

## 34. Combat feedback, anatomy protection, UI filters, and sandbox polish

- Fixed Phase 1 defense feedback so selected defense techniques report â€œdefendedâ€ rather than â€œfailedâ€ when some damage gets through; only Quick Defense can fail.
- Added player anatomy condition bars with a distinct gold presentation in Sparring.
- Damaged arms now increase the chance to hit the head/torso.
- Heart, lungs, and dantians are protected by the torso: 1% base hit chance at full torso condition, rising as torso condition falls. Techniques can add per-node targeting bonuses.
- Restarting a bout resets the sparring partner's anatomy to full.
- Added real-time clock speed control (default 0.5Ã—, so 120 seconds per game hour) and world time display.
- Armor now loses durability whenever it absorbs any damage, even if the player takes none; perfect evasion still avoids armor damage.
- Added Master Mode verbose combat-log toggle and detailed attack/armor calculation output.
- Added category filters to inventory, merchant stock, and sell lists, plus a sell-amount input.
- Fixed duplicate stack-row IDs with per-stack ImGui IDs; durability gear no longer stacks while stackable items merge.
- Added the default â€œDo Nothingâ€ defense technique and exposed verbose logging in the combat sandbox.
- Added tests for arm exposure, torso-protected organs, armor durability on fully absorbed hits, and stack behavior.

## 35. Fixed global clock HUD placement

- Replaced the floating top-right clock with a dedicated fixed top HUD bar.
- Playable screens now start below the HUD, so the clock, phase, speed control, and activity status cannot be hidden behind the main panel.
- Kept the adjustable time-speed slider and Repeat Last Activity control in the HUD.
- World screen also shows Day, HH:MM, and phase in its header.

## 36. Armor durability, verbose details, and sandbox parity

- Armor durability now decrements on every absorbed hit, including hits fully absorbed with no player damage. Perfect zero-damage evasion still causes no armor loss.
- Expanded verbose combat details to include skill base physical/soul, Strength, physical/soul defense, momentum/action scale, element multiplier, target damage multiplier, pre-armor damage, armor absorbed, final applied damage, and armor durability loss with affected slot.
- Sandbox fighter panels now show anatomy condition bars.
- Sandbox now uses physical anatomy target dropdowns for both fighters instead of relying only on free-text target entry.
- Sandbox verbose-log toggle uses the same detailed combat results as Sparring.
- Added tests for absorbed-hit durability loss.

## 37. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 38. Dynamic materials, alchemy, forging, and crafting

- Added a separate crafting registry and data files for materials, traits, trait interactions, processes, output families, schematics, and minigame balance.
- Added the three-layer material model: physical composition, behavioural traits, and quality/condition, plus absolute potency, spiritual density, and mass budgets.
- Added a deterministic batch evaluator with sorted/material-merged inputs, condition weighting, composition normalization, process order history, losses, byproducts, defects, conservation caps, and deterministic fingerprints.
- Added trait-pair interactions for reinforcement, elemental opposition, catalysis, binding, instability, neutralization, resonance amplification, purification, overcorruption, and overwork.
- Added schematic fit scoring with category weights, dangerous overshoot handling, high/medium/low outcome bands, and generated output-family instances.
- Added generated item stats for pills/tonics, weapons, armor, and material outputs, with instance identity, quality, traits, properties, defects, process history, creator, fingerprint, and durability.
- Added headless alchemy focus scoring and forging smelt/hammer/rune/quench evaluators with explicit thresholds, phase replay protection, and deterministic results.
- Added crafting knowledge with schematic discovery, material observation, experiment records, hidden-trait revelation through Divine Sense, preview confidence/range narrowing through Insight, auto-craft progress, and checkpoint save/restore.
- Added crafting state to saves with schema version 3 migration. Paused batches, generated instances, knowledge, experiment history, and auto-craft progress round-trip.
- Added generated-instance equipment resolution so crafted gear uses its stored stats and instance durability instead of the template.
- Added a Crafting screen with domain and schematic selection, material quantities, ordered process planning, execution scores, preview, craft, result details, knowledge status, and checkpoint controls.
- Added starter material items and crafting metadata on existing pills, weapons, and armor templates.
- Added sanity tests for deterministic evaluation, mass conservation, fit bounds, process history, generated instances, and save/load round-trip.

## 39. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 40. Inventory instance identity for duplicate non-stackable items

- Every non-stackable or durability-bearing inventory object now receives a unique `instanceId`, including authored weapons, armor, tools, manuals, and generated crafted items.
- Stackable items keep item-level identity and continue to merge; durability gear and non-stackable objects never merge.
- Equipment slots now store the equipped object's `instanceId`. Equipping one of three identical spears no longer marks all three as equipped.
- Unequip, repair, durability loss, rune socketing, rune removal, selling, dropping, effective weapon calculation, and armor-layer creation resolve the exact instance.
- Generated crafted gear continues to resolve generated stats through the instance path.
- Saving stores `nextInstanceSerial`, per-stack instance IDs, and equipped instance IDs.
- Loading backfills missing instance IDs for legacy non-stackable stacks and converts legacy `slot -> itemId` equipment references to the first deterministic matching instance.
- Inventory and merchant-row ImGui IDs use the instance identity.
- Added tests for three identical spears, independent equip state, independent durability and runes, instance-only repair, instance-only selling, save/load of the exact equipped instance, and legacy instance migration.

## 41. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 42. Process amounts and recipe proximity

- Added per-process amount/intensity ranges to process data: grind 1-10, boil 1-10, Qi infusion 1-1000, smelt 1-10000, hammering 1-10, quench 1-100, and channel Qi 1-1000. Other operations use configured defaults.
- Added schematic target-amount ranges for each MVP recipe. For example, Qi Gathering Pill targets grind 2-4, boil 1-3, and Qi infusion 300-700.
- Process amounts now scale operation effects and losses, not just fit: higher intensity applies stronger composition/trait changes, higher volatile loss, and higher material/potency losses.
- Added amount fit to evaluation. Amounts inside the schematic target score full fit; amounts outside the range reduce final fit and product quality. The result reports both schematic fit and amount fit.
- Process amounts are part of the deterministic fingerprint and are persisted in process plans.
- Crafting screen now shows each selected operation's editable amount, its allowed range, and the schematic's target range.
- Added regression tests for full amount fit, out-of-target fit reduction, amount-sensitive fingerprints, and invalid amount rejection.

## 43. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 44. Crafting minigames, Free Craft, unknown items, and recipe evolution

- Removed the execution-score sliders. Crafting control now comes from real-time minigames.
- Alchemy minigame: a moving focus circle must be followed for six seconds. The time inside the circle becomes accuracy, timing, stability, precision, and Qi-binding control. Below 50% focus fails the minigame and disables crafting until retried.
- Forging minigame: a smelt marker must stop inside the heat band, five hammer attempts must hit the impurity band, and the quench marker must stop inside the cooling band. The results become control, timing, precision, overwork, and Qi-binding scores. Overall control below 50% fails and disables crafting until retried.
- Added Free Craft for both alchemy and forging. It accepts any materials and process plan, then compares the finished batch against known recipes.
- Free Craft uses composition and trait proximity for recognition, with process-amount fit as a secondary modifier. Absolute property totals then shape the generated item rather than deciding whether the recipe was recognized.
- A close Free Craft match produces the matched recipe's item family and attributes but is presented as `Unknown Pill`, `Unknown Weapon`, and so on.
- Unknown results are unique item instances and do not stack. They can be renamed in the inventory.
- Added appraisal. Appraising an unknown item reveals its canonical name and records the identity, but does not grant the recipe.
- Once an item identity is appraised, later Free Crafts that match it use the known name instead of the unknown name.
- Added recipe detail levels and practice-based evolution. Sparse recipes reveal less; partial recipes reveal some process detail; full recipes reveal ingredient hints, order, and target amounts.
- Recipe practice increments per successful recipe craft. Every configured number of crafts raises the effective detail level, revealing more target information.
- Added Insight/Divine Sense process diagnosis after recipe crafts. With enough Insight (mostly) and Divine Sense, the result reports each operation amount relative to its target range.
- Batch mode remains gated behind the configured successful-craft count; the UI now only exposes it for known recipes and after the minigame has been completed.
- Starter recipes remain usable without being written into discovered-recipe state, preserving the preview-discovery contract.

## 45. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.


## 46. NPC appraisal, attribute-scaled minigames, and crafting panel controls

- Moved appraisal out of the inventory action list and into crafting NPC services. Alchemists appraise alchemy results; armorers and weaponsmiths appraise forging results.
- Added an Alchemy Pavilion building and an Alchemist NPC to each starter town, plus persisted crafting-domain metadata on NPCs.
- Appraisal requires a living crafting NPC in the current town, at their workshop during working hours, with the matching crafting domain. It charges a configured fee and reveals the item name without granting the recipe.
- Added recipe attribute requirements. Each schematic now specifies the attributes needed for comfortable control.
- Minigame difficulty uses the worst actual-to-required attribute ratio: neutral at the requirement, very easy at 30% above, nearly impossible at 20% below, and harsher below that. Recipe difficulty also scales the result independently, with difficulty 20 as neutral. The scaled difficulty changes alchemy focus-circle radius and movement and forging marker speed and target-band width.
- Added material filters to the crafting panel: category, text/tag search, and owned-only.
- Added Clear materials and Reset selection controls; process plans retain their own Clear control.
- Failing an alchemy or forging minigame now consumes the selected materials immediately. The failure message persists and the minigame can be retried only after selecting fresh materials.
- Replaced the HUD time-speed slider with fixed 0.25x, 0.5x, 1x, 2x, and 4x choices.

## 47. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all 1589 checks passed.
- `build\Debug\TerraRPG.exe` launches and remains running.

## 48. Recipe process highlighting and panel-local scrolling

- The crafting process planner now highlights operations required by the selected recipe: available process buttons use a gold treatment and carry a `*`, and selected plan entries are marked with `*`. Free Craft does not highlight a recipe's operations because no recipe is selected.
- Removed whole-window scrolling from the main gameplay screens. Each screen now uses fixed panel regions with independent scrollbars.
- Crafting is split into materials, process plan, and work/result panels; the materials and process panels scroll independently.
- Inventory is split into equipment, item-list, and details/services panels.
- Character Sheet and World put the scroll region inside each tab, so the tab bar and screen headers stay fixed.
- Cultivation is split into an overview/meditation panel and a breakthrough/progression panel.
- Sparring and the debug combat sandbox are split into an action panel and a combat-log panel.
- Character creation remains a single scrollable pre-game form; the restriction applies to in-game screens.

## 49. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 50. Material tiers, knowledge lists, and realm-scaled item power

- Added major-realm material tiers 0-12 in `data/material_tiers.json`. Requirements use the expected realm attribute benchmark; item power uses the realm-matched 3x curve, then 10x at the Spirit World break, with tiers after Grand Ascension divided by three.
- Added reusable material knowledge lists in `data/knowledge_lists.json`: basic, intermediate, advanced, and immortal lists for plants, ores, beasts, and crystals. Basic lists cover tiers 0-3; later bands cover three realms each.
- Materials now carry tier, rarity, and knowledge-list metadata. Existing materials default to tier 0 so existing balance remains stable. Added tier-4 Nascent materials and three tier-4 schematics as the first scaled content.
- Material identity and properties are hidden until the player has learned the matching knowledge list and encountered the material. Unknown materials display as `Unknown Herb`, `Unknown Ore`, and so on.
- Books are reusable codex items. Study is a timed `MaterialStudy` activity. Basic study is 480 base hours at average comprehension; later bands are 2,400, 14,400, and 100,800 hours. Effective time depends on Insight versus the list benchmark and on realm gap.
- Formal teachers can teach whole lists; NPC alchemists, armorers, weaponsmiths, and librarians carry teaching-list metadata. Individual samples can be studied directly from the crafting material picker.
- Added the `Show known properties` crafting toggle. Composition and traits show only for known materials, unknown facts are masked, and hidden traits require the list's Divine Sense threshold.
- Crafted items now carry tier, rarity, scaled attribute requirements, and scaled value. Item power scales generated stats and durability; requirements scale with the realm attribute curve.
- Added realm pressure: using or crafting materials above the character's realm is possible but sharply inefficient and dangerous.
- Crafted value uses the tier price curve and rarity multiplier.

## 51. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all 1611 checks passed.
- `build\Debug\TerraRPG.exe` launches and remains running.

## 52. Combat anatomy bars, currency display, and text scaling

- Reduced combat anatomy health bars to compact inline bars beside each body-part label instead of full-width bars. Applied to both Sparring and the debug combat sandbox.
- Added a persistent gold-coin field to characters and save migration.
- Inventory and World now display both gold coins and spirit stones.
- Added global UI text-scale choices in the HUD: 0.85x, 1.0x, 1.15x, 1.30x, and 1.50x.

## 53. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 54. World panel redesign, arena sparring, and combat styles

- Reworked the World screen into Town, Travel, Organizations, and Events tabs. The old Activities, Buildings, Crafting, and People tabs were removed; the dedicated Crafting screen remains in the top navigation.
- The Town tab now uses three independently scrolling columns: buildings, selected-building services, and people present. Activities are offered by the relevant building or NPC instead of a global activity picker.
- Added training-arena buildings, fighting-group trainers, farm plots, mission halls, and cultivation chambers to both towns. Every configured generic activity now has a building or NPC home.
- Added `data/combat_styles.json` with Bare Fist, Sword, Spear, Dagger, Fire, Water, and Lightning styles. Styles carry rank thresholds, per-level passive bonuses, training attribute rates, and technique unlock tables.
- Added combat-style state to characters with save schema version 4 migration. Style training is a timed activity; trainers cap progress at their own rank. Sparring awards style XP for matching-style use plus a completion bonus.
- Added style-gated techniques and an NPC trainer lesson command. Reaching a style rank and meeting attribute requirements allows learning the technique for spirit stones.
- Sparring is now entered only from an arena trainer. The sparring screen shows the trainer, fighting group, style, and rank; the trainer uses their own character, style techniques, and AI tier as the opponent. The top-level Sparring navigation buttons were removed.
- Added weapon `combatStyleId` metadata, an Iron Dagger, and style tags on existing sword, spear, dagger, fire, water, and lightning techniques.
- Added a Styles tab to the character sheet showing style ranks, XP, passives, and technique unlocks.
- HUD Repeat Last Activity now preserves the activity's origin building or NPC so location-bound work cannot restart from anywhere.

## 55. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all 1676 checks passed.
- `build\Debug\TerraRPG.exe` launches and remains running.

## 56. Divine Sense training restriction

- Removed Divine Sense XP from generic activities and everyday jobs: Study and Guard Duty now train only Insight and Strength respectively.
- Removed Divine Sense XP from combat-style training rates and from all combat-technique training credit, including Basic Defense.
- Divine Sense growth is now reserved for explicitly special sources such as special jobs/items, cultivation methods, realm effects, and other configured exceptions.
- Added data and runtime checks that generic activities, combat techniques, and combat-style training do not award Divine Sense XP.

## 57. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all 1731 checks passed.
- `build\Debug\TerraRPG.exe` launches and remains running.

## 58. Three-town economy, exchange, tools, and Town Hall jobs

- Added explicit `Currency` handling for gold and spirit stones. Items now declare currency; buying, selling, meals, lodging, repairs, trainer lessons, and job rewards use the correct purse.
- Added a configurable gold-to-spirit-stone exchange centered on 1 spirit stone = 10,000 gold, with per-town buy premiums, sell discounts, finite stone stock, finite gold reserves, transaction caps, and save persistence.
- Added `data/town_tiers.json` with mortal village, mortal city, and cultivator city rules for spirit-stone access, market tier caps, allowed services, allowed style categories, trainer rank caps, private cultivator vendor exceptions, and exchange policy.
- Rebuilt Green River as a mortal village, Cloudstep as a large mortal city with two cultivators and scarce spirit stones, and added Azure Cloud City as a cultivator trade city.
- Removed alchemy, cultivation chambers, elemental trainers, codices, spirit materials, and magical stock from mortal towns. Public mortal shops now trade gold only.
- Added Cloudstep's private cultivator vendor and personal cultivator patron job as explicit tier exceptions while keeping the public market mortal-only.
- Added a Town Hall tab and building board for civic and personal jobs. Mortal jobs pay gold only; cultivator jobs can award completion spirit stones.
- Added hourly gold payouts, completion rewards, interruption/stop behavior, and completion-paid guards so final-hour rewards cannot be duplicated by retries or save/load.
- Repriced mundane weapons, armor, tools, and services upward; retained the existing meal-price feel as gold prices.
- Added crude tools with poor stats and durability, typed tool-belt slots, tool pay bonuses, wear per completed job hour, and gold tool repair.
- Added explicit currency to output families, schematics, and crafted item instances. Generated items inherit and persist their schematic currency.
- Added NPC/town reconciliation on load: obsolete NPC definitions are removed, existing NPCs are updated to current town roles/schedules, and new town content is added.
- Added save schema version 5 with migration for exchange reserves, activity payout state, crafted-item currency, and NPC realm metadata.

## 59. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all 1952 checks passed.
- `build\Debug\TerraRPG.exe` launches and remains running.

## 60. Sleep debt, stronger condition debuffs, and attribute-scaled jobs

- Reworked sleep need into literal hours awake. `NeedsEngine` derives the 0-100 display meter from the character's realm/stage sleep-debt threshold instead of using a cosmetic accumulation rate.
- Added per-stage sleep-debt thresholds: 30 h for mortals, 200 h for Qi Condensation layer 3, 1000 h for layer 10, rising through layer 13, and effectively irrelevant from Foundation Establishment onward.
- Added a sleep-debt attribute penalty that starts after the threshold and grows toward the configured cap. It stacks multiplicatively with the fatigue attribute penalty and is folded into `effectiveAttributeValue`, so combat, crafting, perception, equipment requirements, cultivation, training, and jobs all see the weakened attributes.
- Strengthened the fatigue debuff: it now penalizes core attributes on a configurable accelerating curve, reaching a 60% attribute penalty at zero fatigue instead of the old 20% derived-stat penalty.
- Removed the old direct derived-stat fatigue multiplier to avoid double-counting now that fatigue flows through attributes.
- Converted jobs to work-based completion. Each job uses its relevant governing attribute (explicit `governingAttribute` or the first configured attribute), scaled against an average-human baseline and clamped between configured efficiency bounds. Pay, XP, spirit-stone rewards, and organization credit scale with work completed, so a faster worker finishes sooner without changing the job's total value.
- Updated job UI to show governing attribute, speed multiplier, estimated duration, and work progress. The arbitrary shift-length input is hidden for jobs.
- Split sleep recovery by quality: inn lodging and NPC home sleep use full recovery; free sleep anywhere and forced collapse use one third recovery for both fatigue and sleep debt.
- Fixed the Advance Day quirk by stepping the day hour by hour through the activity engine, so active jobs, training, and forced sleep record their completed hours correctly instead of passing 24 hours in one lump.
- Added save schema version 6 with migration for hours awake, work-based job progress, sleep quality, and spirit-stone payout accumulators. Old saves begin with no banked sleep debt.
- Added tests for realm/stage sleep thresholds, sleep-debt attribute penalties, outdoor sleep recovery, fatigue-reduced job efficiency, work-based job completion, full-workload pay, and forced sleep completing during Advance Day.

## 61. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all 2013 checks passed.
- `build\Debug\TerraRPG.exe` launches and remains running.


## 62. Consecutive-sleep reset, hidden sleep fields, and involuntary naps

- A block of 6 or more consecutive sleep hours now resets hoursAwake to zero. Shorter sleep only subtracts the hours actually slept (scaled by sleep quality), so interrupted naps no longer wipe the debt clock.
- Sleep quality still applies to short-rest debt recovery and fatigue recovery; outdoor sleep remains one third of sheltered recovery.
- The generic clock now advances in one-hour steps (with a fractional final step for crafting times), so the reset and nap checks see individual hours even when a command requests a multi-hour block.
- Added configurable sleep-deprivation naps: while past the realm/stage sleep-debt threshold, every 5 awake hours has a 10% chance to force a one-hour involuntary nap. The nap interrupts the current activity and uses rough (outdoor) recovery.
- Removed the hours-awake and sleep-debt-threshold lines from the Character Sheet Condition tab and the awake value from the overview condition summary.
- Persisted the consecutive-sleep streak in saves, with a default for older saves.
- Added tests for short-rest subtraction, the six-hour reset, interrupted sleep, the cleared sleep-need meter, streak persistence, and deterministic involuntary naps.

## 63. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all domain checks passed (the randomized crafting cases make the exact check count vary).
- `build\Debug\TerraRPG.exe` launches and remains running.


## 64. Daily town pulse: stock sales, rotating boards, town events

- Added `TownPulseEngine`, a lightweight daily simulation step that runs from `GameSession::advanceDay` after NPC aging and before scheduled restocking. Rolls are seeded from the world day and town id, making each day reproducible and testable.
- Town shelves now sell down daily (chance scales with town population); sold-out items are reported as rumors for the current town. Scheduled restocking still tops shelves up on its configured interval.
- Civic job boards rotate every few days: each town posts a subset of its job board with a per-job pay multiplier in the configured range. Starting a posted job captures its multiplier for the whole shift (`ActivityState::payMultiplier`), so pay terms do not change mid-job when the board rotates. Personal NPC postings keep their configured pay.
- Organization task boards rotate on the same cadence; the Organizations tab marks which tasks are posted today.
- Towns roll short-lived events (shortage, bandits, merchant caravan, beast sighting, epidemic, market festival) with severity and expiry. Effects are mechanical: shortages cap restocked shelves after restocking, merchant caravans add stock, epidemics drain NPC fatigue (which can close services), festivals pause daily sales, and guard/supply/market jobs pay more while matching trouble is active. Events for the current town appear as rumors in the log and as a banner on the Town Hall tab.
- NPC daily cultivation now pauses while exhausted or badly hurt, and service availability now also closes for keepers with severe/critical injuries. The service fatigue cutoff moved to `serviceFatigueThreshold` in balance data.
- All pulse tuning lives in the `town` section of `data/balance.json` (`pulseJobBoardSize`, `pulseEventChancePerTownPerDay`, multipliers, and related values).
- Save schema moved to version 7 with a v6->v7 migration that creates empty pulse boards for old saves; pulse state, task postings, and job pay multipliers persist through save/load.
- Added tests for board posting/rotation, pay multiplier ranges and payout scaling, stock consumption, shortage caps, event rolling/expiry, epidemic fatigue drain, injury-closed services, and pulse save round trips.

## 65. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all domain checks passed (the randomized crafting cases make the exact check count vary).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 66. Event-driven prices, visible town conditions, and a readable Overview

- Town events now move shop prices by item category through configurable demand multipliers (`pulseEventDemandMultipliers` in `data/balance.json`): bandit activity makes pills, weapons, and armor dearer; epidemics raise healing-item prices most; merchant caravans cheapen goods; shortages lift broad prices; festivals lift food slightly. Exact categories fall back to a wildcard multiplier.
- The numeric price breakdown (base value, scarcity, town demand, reputation) is shown only in Master Mode shop tooltips. Normal play shows the resulting price only, preserving immersion.
- The World header now carries a persistent town-conditions line for the current town: active event, severity, days remaining, and a qualitative summary of its effects.
- The Events tab is split into World events and Your actions, and the tab shows an unread count for world events recorded since it was last opened (`GameSession::unreadWorldEvents`).
- Restyled the Character Sheet Overview tab for both Master Mode and normal play: headed story and ancestry panels, side-by-side vitality/combat stat tables, and hunger/fatigue progress bars with an injury count instead of pipe-separated text lines.
- Added a tracker line to make town events causal in a later pass (derived from NPC/player actions and world state rather than independent rolls).
- Added tests for bandit demand raising healing-item prices and for the unread world-event counter.

## 67. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all domain checks passed (the randomized crafting cases make the exact check count vary).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 68. Hunger now weakens core attributes above 10/100

- Hunger previously only eroded maximum Qi at 100. It now joins fatigue and sleep debt in the shared condition multiplier: above the configured threshold (10/100 by default) hunger weakens every core attribute through `effectiveAttributeValue`, with the penalty accelerating toward a 50% cap at hunger 100 (`hungerDebuffThreshold`/`hungerDebuffScale`/`hungerDebuffExponent` in `data/balance.json`).
- The cached hunger component is stored on `NeedsState` and refreshed with the other condition values; eating refreshes the condition immediately so meals restore attribute strength without waiting for the next clock tick.
- The Character Sheet Condition tab now shows the hunger percentage alongside fatigue and sleep debt in the attribute-condition line, with a warning while hunger is actively weakening attributes.
- Added tests for the threshold, monotonic growth to the cap, effective-attribute application, and relief from eating.

## 69. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all domain checks passed (the randomized crafting cases make the exact check count vary).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 70. Learning/cultivation foundations: Insight scaling, ceilings, method XP, passive growth (plan phases 0-1)

- Added a shared Insight learning factor (bonus only above the configured threshold) applied consistently to attribute XP, technique mastery XP, and affinity XP in both estimate and apply paths.
- Attribute training now respects grade usual maxima: beyond the ceiling, level-ups cost XP at the configured reduced factor instead of progressing at full speed.
- Methods award XP from meditating with them active and from successful technique uses in fights, with permanent Novice/Initiate/Master ranks that scale method effects alongside talent, flaws, and compatibility.
- Added a passive cultivation tick over world time (small maximum-Qi and Qi-experience growth, suppressed by severe hunger/exhaustion) for both the player and NPCs.
- Meditation now uses the current town's ambient Qi instead of a hardcoded 1.0.
- Save schema v8 stores method/technique flaw state, method XP, creation meters, custom techniques, NPC favor, outdoor location, discovery cooldowns, and breakthrough encounter state, with a v7->v8 migration.

## 71. Methods: acquisition, requirements, compatibility, and flawed sources (plan phase 2)

- Rewrote method data with enforced requirements (attributes, elements, anatomy, race tags, minimum Spiritual Root grade/value, minimum realm), compatibility preferences/oppositions and complementary pairs, affinity-training/comprehension effects, and flaw text. `lifespanMultiplier` is now stored on learned method state.
- Added method manuals (`grantedMethodId` + `sourceQuality` on items): Poor/Common manuals in Cloudstep's library, Good manuals in Azure Cloud's library, and a new Azure method shop selling Excellent/Profound manuals and a root elixir. Green River remains mortal-only.
- Cultivator NPCs can teach methods for favor and payment (Old Master Shen, Keeper Sui). Favor is earned from personal jobs for that NPC and paid lessons, and gates method offers.
- Learning a method rolls its permanent talent, applies source-quality learning/flaw chances, computes a compatibility tier, and can produce flawed methods that weaken it until a better source corrects them. Incompatible methods debuff cultivation and can backlash during meditation; straining methods tire the mind.
- The Cultivation screen shows mastery rank/XP, compatibility, revealed flaws, and hides method multipliers until revealed or in Master Mode. Debug executables reserve a larger stack now that registry loading has grown.

## 72. Technique ranks, creation, and derivatives (plan phase 3)

- Manual study now ranks up mastered techniques up to the manual cap (and corrects flawed forms), on top of the existing use/training evolution to rank 2.
- Characters accumulate creation XP per attribute and affinity from training, combat use, and study. The Techniques tab shows creation level/budget and a creation panel (name, role, element, stat allocation) constrained by that budget, with over-spending flagged as flaw-prone.
- Created and derived techniques are stored on the character and resolve everywhere registry techniques do (training, combat skills, activities). Derivation requires maximum mastery at rank 2+ and inherits/reallocates the source form.
- Created techniques can be written to manuals that embed the full definition snapshot, so manuals can be traded and studied by another character.

## 73. Locations, ambient Qi, environments, and root mutation (plan phase 4)

- Added a locations registry (`data/locations.json`): forests, fields, riverbanks, cliffside, bamboo forest, spirit spring, and Starwatch Peak around the three towns, each with ambient Qi, elemental lean, travel time, and allowed activities.
- Meditation uses the current location's ambient Qi and gains an elemental bonus when the location leans toward the active method's elements. The Travel tab lists nearby places, traveling/camping there (rough sleep), and the World header shows the current spot.
- Training at an elemental location awards environment affinity XP for its dominant element. Affinity learning speed and comprehension now grow with use, resistance grows from elemental hits (engine API), and severe injuries suppress effective affinity value until healed.
- Spiritual Root composition now grants specialization bonuses (neutral generalist, single leaning strongest). Root mutation items (elixir, essence pearl, leaning elixir) can raise value/grade or add a leaning, with backlash risk that grows with mutation count.

## 74. Breakthrough depth: dynamic thresholds, lifespan, tribulations, regression (plan phase 5)

- Breakthrough Qi thresholds are now dynamic: stage thresholds are scaled by Spiritual Root grade, active method talent, and average affinity comprehension.
- Successful breakthroughs grant lifespan years (minor/major balance values, scaled by the active method's lifespan multiplier).
- Breakthrough chance gains a law-comprehension factor from Insight, Divine Sense, and affinity comprehension.
- Major realm entries with remaining difficulty now begin a three-phase tribulation (Dantian stability, soul baptism, heart demon) faced with cautious/push/withdraw choices on the Cultivation screen; pushing risks more but grants bonus capacity on success.
- Maximum-Qi losses that drop below the current stage's effective threshold now regress the realm and lock actions for two turns.

## 75. Discovery, intent reading, and appraisal (plan phase 6)

- Added a Discover action scoring Insight + Divine Sense against target difficulty (people, items, locations, methods, techniques) with broad/partial/no clue tiers, per-target daily cooldowns, and target alerting when their own senses rival yours. Sufficient discovery reveals method/technique flaws.
- Added appraisal (self or paid NPC service) that reveals hidden properties, flaws, and facts by kind; learned methods stay hidden until studied, discovered, or appraised (Master Mode always shows them).
- Perception profiles now report whether intent can be read from combined Insight + Divine Sense.
- Observation-based learning and method creation remain deferred per the plan, with schema hooks reserved (`sourceRank`, generic method effects).

## 76. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraTests.exe` reports all domain checks passed (the randomized crafting cases make the exact check count vary).
- `build\Debug\TerraRPG.exe` launches and remains running.

## 77. Gathering, resource nodes, and sell-to-restock

- Locations now define gatherable resource nodes (timber, fish, herbs, ore, honey, spirit materials) with governing attributes, tools, danger, and hive flags. Herb gardens are in-town gather spots at farm/clinic buildings.
- New Gather activity yields items into the pack scaled by attribute, tool, hive level, and same-day depletion; ambient Qi caps material tier so mortal areas only yield mundane resources while cultivator-city spots yield spirit materials.
- Beehives can be tended once per day to raise honey yield.
- Selling goods a shop stocks now restocks its shelves (capped), closing the gather -> sell -> supply loop with the town pulse.

## 78. Travel distances, festivals, market days, and tournaments

- Inter-town travel now uses configured per-route hours (Green River <-> Cloudstep 4h, Cloudstep <-> Azure 10h, Green River <-> Azure 14h), shown on the Travel tab.
- The town pulse follows a festival calendar (Green River Harvest Festival, Cloudstep Lantern Festival, Azure Founding Day) and a weekly market day that tops up shelves.
- Training arenas host a monthly tournament: pay entry, auto-resolved bout against the arena trainer, prize and trainer favor on victory, a minor injury on defeat, and a monthly cooldown.

## 79. Travel, town life, and slice-of-life production

- Locations define gatherable resource nodes (timber, fish, herbs, ore, honey, spirit materials) with governing attributes, tools, danger, depletion, and beehives that can be tended daily. Herb gardens are in-town gather spots. Ambient Qi caps gatherable material tier, so mortal areas stay mundane while cultivator-city spots yield spirit materials. Selling stocked goods restocks shop shelves.
- Inter-town travel uses configured route hours (4h/10h/14h), with outdoor locations as rest stops (rough camping at one-third recovery).
- The town pulse follows a festival calendar (Harvest Festival, Lantern Festival, Founding Day) and a weekly market day that tops up shelves. Arenas host monthly tournaments with entry fees, auto-resolved bouts, prizes, favor, and injury on defeat.
- Farm buildings gained plots: plant wheat/rice/spirit rice from seeds, tend daily to hasten growth (season-scaled, ambient-gated for spirit rice), and harvest into the pack. The World header shows the current season.

## 80. Combat repairs: attached skills, actuation, torso spillover (plan phase A)

- Fixed attached weapon/armor skills never appearing: Sparring resolved equipment slots as catalog ids instead of instance ids. Action lists now resolve slot -> stack -> item -> attached skill, include custom techniques, and use a shared availability service.
- Techniques gained an actuation body-part field (`actuationNode`, `requiresFreeHand` with data defaults). `skillAvailability` blocks skills whose actuation node is too injured, unarmed skills while a weapon is equipped ("Needs a free hand"), and weapon-style skills without the matching weapon; Sparring shows blocked skills greyed with the reason. Regression action locks are now enforced in sparring rounds.
- Torso hits spill damage into the heart/lungs behind them: chance-based above 40% torso health (rarer the healthier the torso), guaranteed below it with a fraction rising from 15% to 60% as the torso fails. New `torsoSpillover*` balance fields; spillover appears in combat messages.

## 81. Town Hall becomes the Civic Office; jobs live at their source (plan phase B)

- Jobs are no longer listed in a global town-hall board. Each job is taken at its source building (farm, forge, library, arena, market, mission hall) or at an outdoor location listing it (woodcutting in forests, mining at cliffs/peaks, fishing at riverbanks/springs), or directly from the employer NPC. Session validation enforces the source.
- The Town Hall tab is now the Civic Office: town notices (market day countdown, festival windows), your organization registrations, and the property registry placeholder for the housing phase. Town-pulse job postings still rotate pay multipliers for jobs taken at their source.

## 82. Quests, contracts, and journal (plan phase C)

- Added a quests registry and `QuestEngine`: data-driven quests with giver prerequisites (prior quest, organization membership, realm tier, favor), typed objectives (activity work, gather/deliver items, travel, tournament wins, realm attainment), repeatable contracts, and rewards in currency, items, organization ledgers, and NPC favor.
- GameSession hooks record progress from job completions, town travel, tournament victories, and breakthroughs; item objectives are evaluated at turn-in (deliveries consume the goods).
- New Journal tab in the World screen lists active quests with objective progress, locally available quests with acceptance, and completed work. Organization-flavored quests (sect herb run, harvest guard) double as repeatable contracts.
- Save schema v9 stores quest journal state with migration.

## 83. Houses, land, and buildable facilities (plan phase D)

- Added a properties registry: houses and land plots per town, plus facilities (storage warehouse, forge workshop, alchemy lab, garden expansion, guest rooms) with costs and build times.
- The Civic Office property registry sells properties in the current town; building a facility takes days and is tracked per property. Owned property storage accepts deposits/withdrawals, sleeping at home restores fully, and monthly upkeep is charged by property value.
- Save schema v10 stores owned properties and their storage.

## 84. Save slots, checkpoints, death, and legacy (plan phase E)

- Three save slots are selectable from the Main Menu; each slot is an independent save file.
- Arriving in a town (and starting a game) records a settlement checkpoint of the character and possessions. Ordinary lethal defeat restores that checkpoint while the world clock, towns, and journal keep moving.
- Hardcore mode (chosen at creation) disables manual saves and makes death permanent. Old-age death is permanent in normal play too. Every death writes a legacy artifact JSON (name, cause, realm, wealth, property, quests) beside the save before the slot is deleted.
- Save schema v11 stores the hardcore flag and checkpoint snapshot, with migration.

## 85. Causal town events and travel/gather encounters (plan phase F)

- Town events now have causes: low shelves make shortages likelier, completed guard shifts deter bandits (militia towns still suffer more), and worn-down townsfolk invite epidemics. Guard shifts are recorded from completed guard work and consumed each pulse day.
- Traveling between towns, traveling to outdoor locations, and starting to gather can now trigger road encounters scaled by the destination town's active bandit/beast event, resolved with the shared auto-bout helper: victory pays loot, defeat costs gold and leaves an injury.

## 86. Combat deck and grimoire ordering (plan phase G)

- Characters carry a six-technique quick-select deck (toggle from the Techniques tab, persisted in save v12). Sparring lists deck techniques first, then the rest of the learned grimoire, with unavailable skills greyed and explained.
- Predictive/counter AI upgrades are deliberately deferred until the combat system is final; encounters and tournaments keep using the existing heuristic tiers.

## 87. Economy depth: NPC production, denominations, property income (plan phase H)

- Keeper NPCs now produce stock for their own shelves on some days (scaled by their fatigue), so town supply comes from people, not only weekly restocks.
- Spirit stones gained denominations (Low/Mid/High/Supreme items) convertible at exchange towns in the exchange panel, breaking or fusing by tens.
- Ready forge/alchemy/guest-room facilities on owned property earn daily income scaled by price and town ambient Qi.

## 88. Crafting finish: rune channeling and stored-focus auto-craft (plan phase I)

- Forging plans that engrave runes or channel Qi now add a fourth minigame phase: stop the marker inside the channel band to set Qi binding, included in the overall control score.
- Batch crafting now executes with the stored auto-craft focus/quality averages for the schematic instead of reusing the last manual scores, so unlocked batch mode is a true one-click repeat.
- Keeper NPC production from the economy phase covers crafting buildings, so alchemy/forge shelves are also supplied by their NPCs over time.

## 89. Observation learning and method creation (plan phase J)

- Techniques can now be observed in two steps (2h each): first recognize the form, then piece it together as an observed form at reduced rank with the source rank recorded. Observing learned techniques reveals flawed forms.
- Cultivators can create their own methods once they have enough creation insight and a strong affinity, with multipliers derived from that affinity and a permanent talent roll. The Cultivation screen gained a create-method panel.

## 90. NPC life: migration, births, and deaths (plan phase K)

- Townsfolk now die at their lifespan end, adults migrate between towns monthly, and children are born periodically while a town is below its population cap. All three are seeded by day/town for determinism and reported when they touch the current town.
- This completes the execution plan: combat repairs, Town Hall/job-source rework, quests, property, checkpoints/death, causal events and encounters, combat interface, economy depth, crafting finish, observation/method creation, and NPC life. The isometric map remains deferred by design.

## 91. Loot for real fights + loot screen (loot/items plan phase L)

- New data/enemies.json (bandit, beast, rogue cultivator, cave/ruin guardians, bandit chief) and data/loot_tables.json (item/category+tier rolls and currency, seeded deterministically per table/day/salt).
- Winning travel/gather ambushes now builds an enemy from its profile and leaves a pending loot pile instead of granting items directly. Sparring, training, and tournaments never produce piles (tournament purse money stays automatic).
- Loot is managed on a World-screen loot panel: take all / take 1 / partial takes, currency takes, pack pane with drop-to-pile weight swapping, take-all and leave-rest actions. Piles expire after two days and are abandoned on travel.
- New commands TakeLoot/TakeAllLoot/LeaveLoot/MoveToLoot; save schema v13 persists the pending pile.

## 92. Item split + template generation (loot/items plan phase M)

- data/items.json split into data/items/*.json by class (weapons, armor, tools, pills, manuals, materials, treasures, food, misc) with ids/stats preserved; ItemRegistry::loadCatalog loads the sorted directory.
- New data/item_templates.json expands deterministically at load into 150+ generated tiered items (weapons/armor/tools/pills/talismans/food x tiers 0-4, elemental themes, stable gen_<template>_t<tier>_<theme>_<n> ids, authored ids win collisions). The generated catalog is regenerated at load and is not stored in saves; catalogVersion is carried for validation.
- Hand-authored uniques added (Starfall Blade, Moonvein Pendant: unique, not shop-eligible), five cauldron tiers, and treasure maps. ItemDefinition gains generated/templateId/unique/shopEligible flags.

## 93. Shared item filters + merchant relevance (loot/items plan phase N)

- New shared ItemFilter (search, category, rarity, element, authored/generated, tier range, sort) wired into Inventory, shop buy (now including dynamically stocked goods), shop sell, both loot-screen panes, and the Master Mode character editor (with showing-X-of-Y and filtered add-all).
- Merchants gained buyCategories + sellPriceModifier data (derived by service type when unset): specialists refuse irrelevant goods, general stores buy almost everything at ~0.45x and refuse manuals/uniques, nobody buys unique artifacts. Enforced in TownEngine::sell with reasons; accepted sales restock the shelf (persisted townStock) and bought-back player goods become buyable again.

## 94. Caves, ruins and bandit camps (loot/items plan phase O)

- Hidden sites from data/hidden_sites.json (wild cave, old ruin, bandit camp) generate seeded room runs: enemy/chest/shrine/lore rooms with a guardian finale guarding the good table. ~15% of cave/ruin instances are ancient and completely empty (lore + undisturbed chests).
- Discovery three ways, all persisted: treasure maps (consumed on use), a 2h search at a wild location, and travel/gather luck scaled by divine sense. Cleared sites re-seed after their respawn window.
- Runs are room-by-room with fight/open/read/rest actions, guardian victories award loot piles and set cleared state (quest hook), retreat keeps taken loot. Travel-tab UI lists discovered sites and the active run. Save schema v14.

## 95. Crafting stations, cauldrons, rentals and amenities (loot/items plan phase P)

- Crafting now requires a station: best of house fixture (included cauldron/forge tiers, alchemy lab / forge workshop facilities), public building (alchemist, spirit forge, weaponsmith by town tier), or a carried cauldron item (alchemy only, five authored tiers stocked by shops). Under-tiered stations refuse high-tier schematics.
- Station quality caps output grade (tier+1 on the D..S scale), a better station eases minigame scores, and a seeded luck roll can bump a result one grade without ever crossing the cap.
- Houses can be rented (30 days, expiry releases the property but stored items stay), buying credits half the rent paid. Amenities: bed quality multiplies home-sleep fatigue recovery, storage capacity is enforced, gardens yield herbs daily. Save schema v15.

## 96. Weather, specialties, fame, exploration quests (loot/items plan phase Q)

- Daily seeded weather per town (clear/rain/storm/snow by season): slows travel, boosts river fishing in rain, thins ingredient gathering under snow, and makes beasts bolder on snowy roads. Shown qualitatively in the town header.
- Regional specialties (balance.json): permanent town x category demand multipliers affecting buy and sell prices (Cloudstep pays premiums for food/ingredients; Green River food is cheap).
- Fame/notoriety: tournament wins, bandit/guardian victories, and quest turn-ins raise fame; being robbed by bandits raises notoriety. Both nudge sale prices and show on the Character Sheet overview. Repair costs now scale with item tier.
- New quest objectives clear_site and recover_artifact (artifact kept on turn-in) with three authored quests; category+tier loot rolls now pull from the generated catalog, Starfall Blade drops from ruin guardians, maps are stocked (Cloudstep curiosity shop, Azure spirit market) and found in camps/chests.

## 97. UI redo foundation: theme + HUD (newUI phase U1-U2)

- New branch tinsel_alpha_newUI. Theme overhaul: deeper palette with gold accents, larger rounding/spacing/scrollbars, gold tab overline, shared sectionHeading and rarityColor helpers.
- Global HUD grew to two rows: town/location, currency, pack weight, condition and hunger words, weather, loot-waiting indicator, and Master/Hardcore badges beside the clock controls.

## 98. UI redo: main menu + rarity colors (newUI phase U3-U4)

- Main menu rebuilt as a centered column with a large gold title, full-width menu buttons, and a save-slot selector showing the active slot and occupancy.
- Item names are now rarity-colored everywhere they matter (inventory, shop stock, loot pile) via the shared rarity palette; inventory equipment heading uses the shared section style.

## 99. UI redo: shared screen navigation (newUI phase U5-U6)

- One shared drawScreenNav row (Character/Inventory/Crafting/Cultivation/World/Main Menu) with the current screen highlighted and disabled, now used by Inventory, Cultivation and Crafting; Character Sheet keeps its Save/Load row alongside.
- Sparring intentionally stays arena-entered only. Domain tests and launch sanity remain green after the UI passes.

## 100. Equipped weapons are real attacks (addendum phase W1)

- Every equipped weapon now generates a basic attack in addition to learned techniques and its innate skill: "<Name> attack (main hand/off hand)", or just "<Name> (main hand)" for two-handed weapons (which suppress the off-hand entry). Innate skills are labeled "(innate · <weapon>)".
- Shared weaponBasicTechniques builder feeds sparring, debug combat and auto-bouts; auto-bouts now apply weapon damage via GameSession::combatSkill, consider attached skills, and fall back to basic/unarmed attacks instead of idling. Profile enemies receive tier-appropriate equipped weapons.

## 101. Ten-minute clock ticks and minute travel (addendum phase T1)

- World clock now steps in 10-minute quanta: needs, passive cultivation, nap cadence (rolls accumulate per interval) and day rollover evaluate per quantum at unchanged hourly rates.
- Activities accept fractional advancement (AdvanceActivity in 10m steps; whole-hour engine ticks fire on hour boundaries), with fractional progress persisted in saves. Real-time clock advances in 10m ticks at the same real-time rate.
- Locations gained travelMinutes (nearby spots are 10-60m instead of flat 1h); intercity travel converts to minutes with weather multipliers. Travel/activity UI shows durations like "20m" / "1h 20m" and a +10m advance button.

## 102. Look-for hunting and bandit suppression (addendum phase W2)

- Wild locations (forest, fields/clearing, cliffside, peak) gained Look for bandits/beasts/deer (2h): seeded chances by location, town pulse events and divine sense, diminishing per location/day. Victories award loot piles (bandits also raise fame and set suppression); hunting a deer yields venison/hide/antlers from a new prey profile and loot table.
- Bandit suppression: defeating bandits near a town suppresses bandit encounters there for balance-tuned days (travel ambushes and look-fors share the timer). TownPulseState persists the timer; save schema v16.

## 103. Roads: wait, ambush, return to town (addendum phase W3)

- Each town gained a road location (~15m out) with a Travel-tab road panel: wait 1h/4h with per-hour bandit/beast encounter rolls scaled by pulse severity, weather and suppression; ambush lone travelers, merchant caravans, or road patrols (with flee chances, notoriety/fame consequences, patrol crackdowns raising local bandit severity, and rich loot tables); and a generic Return to town action for any outdoor location.
- Bandit victories on the road set the town suppression timer (shared with travel ambushes and look-fors); the header notes quiet roads while suppressed. Save schema v16.

## 104. Bounties, hunting contracts, ecology, escorts, wanted level, mounts (addendum phase W4)

- Civic Office bounty board: bandit/beast victories bank pending bounties, claimable for gold at rates that scale with active events and suspend while a town is suppressed.
- Hunting contracts (venison/antler/hide deliveries) join the quest journal; deer populations locally thin out for days after kills, mirroring bandit suppression.
- Roads gained caravan escort offers while waiting (fee on safe passage or a defended ambush), patrol confrontations at high notoriety, shop refusals for wanted robbers (notoriety >= 150), and purchasable horses that cut travel times and help flee pursuits. Save schema v17.

## 105. Determinism: seeded session RNG (next-run phase P0, save v18)

- All random_device engines replaced with a splitmix64 SeededRng whose state lives in GameState and persists in the save; GameSession binds it into Combat, Activity, Cultivation and TechniqueProgression engines. Combat rolls continue the same sequence across save/load.
- NPC location updates now run on hour boundaries only (10-minute ticks no longer re-evaluate every NPC six times an hour).
- Test suite is now fully deterministic: three consecutive runs produce identical results (2384 checks), and former retry-hacks (forge income) are strict single-day assertions again.

## 106. UI completion pass (next-run phase P1)

- Character Sheet now uses the shared screen navigation (current screen highlighted) with Save/Load on their own row.
- Crafting: recipe list shows schematic tiers, warns when the resolved station tier is too low, and the material picker uses the shared item filter (search/category/tier/rarity/element/source) alongside owned-only and known-properties toggles.
- Sparring attack list is annotated with its grouping (weapon attacks, learned deck techniques, innate skills). The global HUD collapses secondary details (pack/condition/weather) below 900px width.
- Master tracker refreshed to current state (save v18, deterministic suite, deferred items restated).

## 107. Item spectrum fill (next-run phase C0)

- Appended tier 3-4 tools, tier-3 trail food, and tier-4 pills/talismans to item_templates.json (catalogVersion 2; 199 generated items, +26). Existing generated ids are unchanged (golden test locks a sample of ids and stat bands).
- Loot audit test: mortal-area tables (bandit road, low cave chest, wild beast) never yield items above tier 1.

## 108. Road depth: waystations, guard staffing, escort quests (next-run phase P3)

- Waystation locations mid-route (Midway, Cloudpass) with paid inn rest; intercity travel through a waystation records a road segment (from/to town + traveled minutes, persisted in save v19) so the second leg only covers the remaining distance. Direct long trips roll one encounter per 4-hour segment.
- Guard staffing is causal: completed guard shifts (reset daily) scale bandit encounter odds down to a 0.3 floor, stacking with suppression.
- Escort contracts are now a quest objective type completed by paid RoadWait escorts; ambient road events (traveler food/rumors revealing hidden sites, cart rides) occur while waiting.

## 109. Animal roster and generalized hunting (next-run phase X1)

- New data/animals.json drives species by habitat and ambient-Qi tier: mundane boar/hare/wolf packs/fox, Qi beasts (thunder hare, ironhide boar, jade pheasant, mist fox), and high-Qi spirit stag/stormwolf, plus farm-only chicken/goat/pig/ox. Look-for menus are generated from the roster with flee chances, aggression scaling, and pack encounters.
- Spirit meats are tiered food items and crafting materials (composition/traits for alchemy); pelts, feathers and spirit antlers join the material catalog. Deer behavior (including ecology suppression) is unchanged under the generalized path.

## 110. Cooking system and timed buffs (next-run phase X2)

- Recipes now cook at campfires (outdoors) or a buildable Kitchen facility, gated by a cooking skill level gained per dish (bonus yield at higher levels). A dozen dishes cover mundane meats through Qi-infused spirit meats.
- Eating a dish can apply a timed buff (persisted, save v20): cultivation-speed, sleep-recovery, and hunger-rate effects tick down with the world clock and show in the HUD. Spirit dishes feed passive cultivation; alchemy remains the stronger, riskier path.

## 111. Farm animal husbandry (next-run phase X3)

- Animal Pen facility for houses/plots with a 20-unit capacity. Livestock (chicken/goat/pig/ox) are bought at the pen, eat grain from your pack when tended (10-minute action), grow only on fed days, produce eggs/milk as adults, breed pairs up to capacity, and can be culled for their meat — all persisted in save v21 and managed from the property panel.

## 112. Qi meats in alchemy (next-run phase X4)

- Spirit meats (ironhide boar, thunder hare, spirit stag, stormwolf) are tiered crafting materials with spirit-bearing compositions; two new schematics (Spirit Vitality Pill, Storm Core Elixir) consume them and beast cores, which high-Qi beasts now drop. Seeded tests confirm the spirit pill matches or beats the mundane pill at equal scores while cooking remains the safer, gentler path.

## 113. Schematic travel map (next-run phase P5)

- The Travel tab gained an interactive node-graph map: towns (tinted by bandit suppression/activity), locations and waystations, and pins for discovered hidden sites only. Locations start fogged ("?") until first visited; clicking a node travels there (towns via segmented waystation routes, sites via entering when in their town).
- Map model lives in GameSession::travelMapNodes with visited-location fog persisted in save v22, hover tooltips showing travel durations and road state.

## 114. Travel tab split panels + grid travel map

- The Travel tab now separates Distant Cities and Nearby Ground into side-by-side dropdown panels (each independently scrollable; stacking vertically under 900px). City travel buttons show effective durations including weather and mount bonuses.
- The travel map moved from free-floating points to a 13x10 flat grid: towns sit on data grid cells, locations ring-pack distinct nearby cells, discovered sites pin on free neighbouring cells, and roads render as orthogonal (Manhattan) polylines over a faint lattice instead of crossing diagonals. Node uniqueness/bounds are covered by tests; no save-schema change.

## 115. Heir mode succession (next-run item 2, save v23)

- Deaths (old age or violent) with an eligible heir now suspend the run in a pending-death state instead of auto-restoring or ending it: an adult child NPC of the same family inherits by name, or a generated successor steps in after old-age deaths.
- The Character Sheet shows the succession panel; continuing as heir transfers properties/storage, half the coin and fame, and full notoriety, then takes a fresh checkpoint. Hardcore permadeath is unchanged. The world clock halts while succession is pending.

## 116. Waystation shop, stable, and guard visibility (next-run item 3)

- Waystations now sell travel_rations, healing pills, and qi pills for gold, and stable horses: feeding (8 gold) applies a 12h well-fed buff that improves the mount travel factor from 0.6 to 0.5.
- Town header now reports the watch qualitatively (thin/normal/strong) from the day's completed guard shifts alongside road suppression status.

## 117. Prey ecology, seasons, and farm cooking (next-run item 4)

- Hunted prey species now thin out locally for days after kills (per-species suppression timers in the town pulse, save v24), generalizing the deer rule to boars, hares, pheasants and spirit herbivores.
- Species carry seasonal abundance multipliers (winter deer herds, autumn pheasants, …) applied to look-for chances.
- Farm produce cooks: omelettes from eggs, goat cheese from milk, and a cheese skillet granting the hearty-meal buff.

## 118. Persisted presentation settings (next-run item 5)

- Text scale and world-clock speed now persist to settings.json in the save directory and are restored at launch (clamped to valid ranges; corrupt files fall back to defaults).

## 119. Bench-required crafting stations (field-gear run R1)

- Carried cauldrons no longer enable alchemy anywhere: a bench is required (public alchemist/forge buildings, property fixtures, or ready labs/workshops in the current town). At a bench, your best carried cauldron governs quality and schematic tier; without one, the bench's own vessel sets the tier. No portable stations were added for either domain.

## 120. Field tools: fishing, lanterns, butchery (field-gear run G1)

- New tool slots (fishing/light/butchery) with generated template families (catalogVersion 3, 231 generated items) plus a unique Spirit Lantern in deep-ruin chests and purchasable Spyglasses.
- Fishing gathers are penalized without a rod and scale with rod tier; dark site depths (room 3+) penalize fighting and chest coin without a working lantern, while the Spirit Lantern deepens shrine rests. Butchery knives add bonus meat yields on hunts and culls; the compass now cuts travel encounters and aids site discovery, and the spyglass aids searching.

## 121. Field gear: tinderboxes, traps, weather gear, backpacks (field-gear run G2)

- Campfire cooking now requires a tinderbox (kitchens unaffected) — no portable stations of any kind were added.
- Snare traps (two tiers) can be placed at forests/clearings/riverbanks (max three, persisted in save v25) and catch small game daily until they break.
- Whetstones and sewing kits enable field repairs outdoors (25 durability per 10-minute use); rain cloaks and winter boots negate their weather travel penalties, climbing ropes speed cliff/peak routes and aid hunting there, backpacks add real carry capacity in a new back slot, and saddles/horsesh\\oe sets plus feed bags stack into the mount travel factor and stabling.

## 122. Beast-part materials chain (field-gear run G3)

- River turtles, vipers, and wild ducks join the huntable roster (riverbank look-fors now work), and clams at riverbank/spring nodes yield freshwater and spirit pearls.
- Turtle shells, venom glands, pearls, and duck feathers are tiered crafting materials feeding three new schematics: Antidote Pill, Pearl Qi Pill, and the Shellplate Vest.

## 123. Preserves & spice cooking (field-gear run G4)

- Salted venison and smoked fish preserve catches with hearty buffs; spiced boar stew and mushroom omelettes extend the cooking tree, with mushrooms forageable in forests. Completes the hunt → cook → buff loop alongside husbandry produce.

## 124. Decisions & balance foundations (remaining-tracker run phase A)

- Life-stage boundaries (cultivation 6, work 12, marriage 16, adult 18, elder 60) moved into balance data (`character` section) for later society phases.
- Discovery broad-clue ratio (0.80) formalized in balance data and wired into `PerceptionEngine` (previously a hardcoded tier threshold); alert ratio 0.30 unchanged.
- Added a seeded statistical harness: 4,000 generated humans asserting root leaning/grade distributions stay in sane bounds deterministically.

## 125. Recovery resources: Qi Recovery profile & Divine Sense pool (remaining-tracker run phase B)

- Characters now roll a Qi Recovery affinity profile (grade/value/XP) at generation; it scales passive/combat Qi recovery and grows slowly through passive cultivation ticks.
- Divine Sense is a spendable pool derived from the effective divine_sense attribute and cached realm rank; it regenerates over world time (faster sleeping/meditating, slower when sleeping rough) and is spent by Discover (a dulled pool reveals nothing). The HUD shows the pool.
- Physical Stamina is now a persistent character pool used to seed combatants, regenerated out of combat by the clock and fully on sleep; auto-bouts write the remainder back.
- Debug Combat now restores Qi after every exchange type (parity with Sparring; defend-vs-defend no longer double-restores).
- Save schema v26 persists the recovery profile, realm rank, Divine Sense pool, and stamina with deterministic defaults for older saves. Realm rank is recomputed on load.

## 126. Movement skills (remaining-tracker run phase M)

- Techniques gained a `movement` role plus `travelSpeedFactor`, `combatSpeedBonus`, and `divineSenseCost` fields (registry-validated; movement arts cannot deal damage). Cloud Stride, Gale Rush, and Phantom Trail join Wind Step/Thunder Step (now travel-annotated), each with a study manual.
- In combat, movement arts appear as Move actions: they add effective speed for initiative and spend Divine Sense from the shooter's pool through the shared `sharedDivineSense` combatant pointer (canAfford/spendSkillCost and attack-vs-defense paths). Sparring and the debug sandbox (sandbox-local pools) include them; auto-bouts add the best movement bonus to initiative speed.
- Out of combat, the best usable learned movement art (mastery-scaled, leg-injury gated) multiplies travel minutes alongside mount/weather/rope factors at both location and inter-city travel, draining Divine Sense per hour of sustained use (falling back to base speed when the pool is dry). Traveling with an art trains it.
- Availability grey-outs movement arts on injured legs or an exhausted Divine Sense pool.

## 127. Ailments: soul injuries, toxins, sickness, curses (remaining-tracker run phase C)

- Added `Ailment` state (soul/sickness/toxin/curse) ticked by `InjuryEngine` on the shared clock: timed kinds expire, curses are permanent until cured and drain maximum Qi daily; toxin/sickness sap fatigue, soul/curse ailments halve Divine Sense regeneration, and all ailments apply the shared severity stat penalty.
- Sources: deep soul-node combat damage (syncFromCombat), viper bites in auto-bouts, epidemic town-event days, and failing the heart-demon tribulation phase (curse). Duplicate kind+source inflictions do not stack.
- Cures: Detoxification Pill (tagged onto the existing pill, now gold-stocked at mortal general stores), Soul-Nourish Elixir and Soul-Nourishing Pill (soul_elixir), Heavenly Medicine treasure (curses only, Azure spirit market), and clinic treatment via the existing town clinics/healers (new `TreatAilment` command; sickness/toxin cured, soul eased, curses refused). The Character Sheet Anatomy tab lists ailments with clinic treatment.
- Save schema v27 persists ailments.

## 128. Source-quality ladder & NPC creation (remaining-tracker run phase D)

- All combat-skill manuals now carry ladder source qualities (assigned by value tier). First-time manual study rolls flaws from the Poor→Heavenly ladder and grants starting mastery scaled by the source's learning multiplier (`TechniqueProgressionEngine::applyManualSourceQuality`); methods already used the same ladder, so quality now applies uniformly per subject.
- Important NPCs (combat-style trainers and realm-tier ≥2 cultivators) author a signature technique at town generation using the player custom-technique machinery — deterministic id/stats from style level and realm tier, learned with matching mastery. They resolve everywhere player creations do (auto-bouts included).

## 129. Law comprehension for transcendent realms (remaining-tracker run phase E)

- Characters carry explicit Law/Edict comprehension tracks (0–100 per element), grown by cultivating aligned methods and by enduring tribulation phases/major breakthroughs; the tracks feed the existing law-comprehension breakthrough factor.
- Realms from Deity Transformation onward declare per-law comprehension requirements in `realms.json` (validated at load); `attemptBreakthrough` blocks entry with a named-law message until met. Spatial Tempering additionally requires five-element harmonization (earth/water/fire/metal/wood affinities at or above the balance floor).
- Save schema v28 persists law comprehension tracks.

## 130. Society: families, marriage, wills (remaining-tracker run phase F)

- NPCs carry spouse/parent links and an optional bounded daily goal; the player character carries spouse, child ids, and will allocations (save v29).
- The town pulse now marries unpaired adults monthly (seeded), assigns hybrid goals to named NPCs by occupation (teach/serve/guard/cultivate/work — cultivators with the goal progress faster in daily simulation), and births prefer real couples: married pairs and the player's own family produce children via parent-profile inheritance with recorded mother/father ids and shared family id.
- New `MarryNpc` and `WriteWill` commands; the Society sheet tab shows spouse/children and will controls. Heir succession honors the will: the highest-allocation eligible heir is chosen and inherits that percentage (default half).

## 131. NPC interaction & death loot (remaining-tracker run phase N)

- Named townsfolk are interactable from the World people panel: Talk topics (greeting/dialogue, rumors from the live town pulse, directions with road times, person summary, teleport-token holdings), item gifts that earn favor, marriage, buying held items (including teleport tokens ahead of Phase I), and lethal attack.
- New `AttackNpc` command resolves through the shared auto-bout machinery. Killing a heavily simulated named NPC leaves their **full inventory** (stacks with instance ids/durability, equipped gear, gold and spirit stones) as a loot pile and raises notoriety; background NPCs drop standard deterministic role-table loot (traveler/patrol/caravan/rogue tables) with a rare surprise item. Defeat leaves an injury and gold loss. Dead NPCs now stay dead across town reconciliation and save/loads (the unconditional `alive = true` reset was removed).
- New `BuyNpcItem` command transfers one held item at a favor-discounted markup. Save schema unchanged (28-era fields reused; schema remains 29 from Phase F).

## 132. Organizations depth (remaining-tracker run phase G)

- Membership ranks now advance from contribution thresholds (`SocietyEngine::refreshRanks`, invoked on quest turn-in alongside the existing split service/reputation/contribution/loyalty ledger updates).
- Organization relations (-100 rival .. 100 allied, symmetric) drift monthly in the town pulse and persist in save schema v30.
- Affiliations can be concealed (`ToggleAffiliationConcealment`); detection now uses a threshold model — witnesses/records always reveal, overwhelming perception (Discover score vs loyalty-scaled concealment, doubled when concealed) sees through. Sharp-eyed NPCs remark on it when talked to (`person` topic).
- The Organizations tab shows ledger values, concealment state with a toggle button, and relation standings per organization.

## 133. Utility arts & infiltration-lite (remaining-tracker run phase H)

- New `UtilitySkillEngine`: per-skill proficiency XP on the character (grows through use: gifts/calm beasts train Charm, completed activities train Scheduling, silent locks train Lock Breaking/Stealth).
- Charm discounts buy prices and improves sell prices in `TownEngine` (both quote paths). Stealth+Illusion concealment softens wanted shop refusals (effective notoriety reduced per level).
- Beast pacification joins look-for hunts: calm creatures may settle instead of fighting (no loot, Charm grows).
- Scheduling proficiency reduces the configured per-hour activity interruption chance.
- Hidden-site chests gained lock levels: plain open is refused while locked; Force (Strength), Blast (Qi, singes contents), and Silent (Dexterity + lock/stealth proficiency, spends Divine Sense) open them, with panel buttons. Save schema v31 persists proficiency and lock levels.

## 134. Geography hierarchy & teleport formations (remaining-tracker run phase I)

- Jurisdiction ladder: Green River (village) → Cloudstep (reclassed small-town seat, new tier) → **Stonebridge City** (new large mortal city with full building/NPC rosters and its own locations) → Azure Cloud City. Roads are 7 days, 30 days, and ~1 year respectively (complete-graph routes chain through the seats).
- Long roads gain generated waystation stops at load (both directions, ~1 day legs on the week road and 5 day legs beyond), placed along the road line on an expanded 25×19 grid travel map. Journeys hop stop-to-stop using cumulative segment accounting; direct walks longer than the longest leg (5 days) are refused with a stop-to-stop/formation message. No new save fields (existing road-segment state; schema remains 31).
- Teleport formations at Stonebridge and Azure: `UseTeleportFormation` with three access routes — held teleport tokens (attuned per destination, consumed; seeded with formation-keeper NPCs and sold at Azure's spirit market), organization member slots (half price from the second rank up), or the premium public pad (double). Arrival sets a checkpoint like road travel.
- Cloudstep's tier change keeps its exchange/private-vendor character under the new small-town tier definition; public station tiers now key off tier index ≥3 for the top grade.

## 135. Combat completion (remaining-tracker run phase J)

- Momentum flip streaks: sign-flipping momentum deltas build a streak that adds damage (both resolution paths); consecutive successful defenses build poise that adds to body/soul defense until a hit lands.
- Unique anatomy special functions are data-driven: wings/tail grant condition-scaled evade bonuses, horns a parry bonus, and the third eye soul defense, accumulated into combatants at creation.
- Predictive-lite AI: Tactical/Genius now read the rival's last technique (Sparring passes it) and weight guards/interrupts accordingly; Novice/Trained unchanged.
- The two-turn regression action lock is now consumed by auto-bouts as well as Sparring. Technique data with a `cooldown` field is rejected at load — balance stays speed/cost/stagger only.

## 136. Crafting & economy completion (remaining-tracker run phase K)

- Ingredient timeline placement: material lots carry a 1–10000 placement (validated, quantity-weighted on merge, included in the batch fingerprint, ordered accumulation in the evaluator). The crafting panel gained a per-material placement slider; default placements preserve prior results.
- Advanced runes: Swift and Focus runes add typed `runeSpeedBonus`/`runeQiCostReduction` effects aggregated across equipped gear into combat skills (socket capacity display already existed).
- Farm plots roll soil quality at planting (ambient-scaled), which divides growth time and shows in the farm panel.
- Remembered-information catalog enforced: checkpoints now snapshot crafting state, and ordinary-death rollback restores it — recipes learned after the checkpoint are lost, while world knowledge (discovered sites, visited ground) persists. Save schema v32.

## 137. Presentation completion (remaining-tracker run phase L)

- Character Sheet: Attributes tab now reads effective (base) values, explains birth-fixed potential grades, and surfaces the Divine Sense pool and Qi Recovery profile; the Spiritual Root tab labels birth-fixed traits and lists law comprehension tracks; the Techniques tab distinctly calls out observed-form rank penalties and flawed forms (revealed or not).
- The grid travel map highlights the active journey road: waystations on the current segment route render gold, and the segment's town edge is drawn gold.
- Main menu gained a view-only Legacy artifacts browser listing past-life records beside the saves.

## 138. Travel survival: endurance, exponential sleep-debt fatigue, exhaustion death, road events (Phase O)

- Travel commands now advance under an internal `Travel` activity kind: walking drains fatigue at 100/endurance-hours per hour instead of recovering it as `Wait`.
- Endurance model: `(12 + physicalStamina×0.9 + constitution×0.4) × realm multiplier` (QC stages ×1.5→×6.3, Foundation ×15, Core ×60, up the curve after). Average mortal ≈18h, strong mortal ≈30h, weak cultivators walk weeks with camp sleeps. Pools stay 0–100; drain rate carries the scaling.
- Sleep deprivation past the debt threshold multiplies fatigue drain by `1 + 2×(excess/threshold)²` (balance-tunable), stacking with existing attribute penalties and nap rolls.
- Exhaustion strikes: collapsing into forced sleep while hunger is 100 and sleep debt exceeds 3× threshold adds a strike (warnings shown); three strikes kill via the existing death flows. Fed + rested clears strikes; checkpoint restore clears them. Save schema v33.
- Ambient per-segment travel events (forage, shrines, travelers to help or rob, weather delays, getting lost mitigated by compass), scaled by remoteness. Condition tab shows endurance/strikes; travel panel projects road fatigue per town.

## 139. Sortable inventory picker for NPC gifting (plan workstream U1)

- Replaced the per-NPC gift dropdown (which rebuilt the full pack label list for every NPC every frame) with a single modal picker opened by the Gift button: shared `ItemFilter` bar plus Name/Category/Tier/Value/Weight/Quantity sorting with direction toggle, built once per open.
- `ItemFilter` sort modes extended to Weight (4) and Quantity (5) for reuse across inventory surfaces.

## 140. Scrollable travel map + visibility rules (plan workstream U2)

- Map nodes gained a model-level `visible` flag: towns and waystations always visible, regular locations only while in their town (or standing there), sites discovered-only as before.
- The map now renders into a pannable scrollable viewport at fixed cell size (25×19 grid no longer squished to the window), camera-centering on the current node when the Travel tab opens; invisible nodes are skipped in drawing/hover.

## 141. Wilderness transit, travel pace, camp tiers (plan workstream U3)

- Long legs (>3 game-hours; shorter hops stay instant) now start a persisted transit journey instead of advancing the clock lump-sum: progress accrues only while walking (Travel/Wait kinds), camping/foraging/sleeping pauses it, waystation stops interrupt town journeys (segment state preserved), and TurnBack/Camp/Forage commands manage the wilderness state. Encounters roll per 4h traveled; arrival reuses existing town/location effects (checkpoint, fog, segments, quest hooks). Save schema v34.
- Real-time pace while walking: leg seconds = clamp(gameMinutes × 0.15, 3, 90), stacked with clock speed and floored per tick; pace pauses when not walking. Travel tab shows progress/ETAs and camp/forage/turn-back actions; the map draws a Wilderness marker along the route.
- Camp quality tiers: rough camp ⅓ recovery, proper camp ⅔ with the new bedroll item (general-store stocked), waystation beds full — multi-day legs stay sustainable with preparation.

## 142. NPC mind core: drives, need-driven actions, relaxed starvation (plan workstream M1)

- NPCs gained a stable personality `drive` (cultivation/wealth/family/duty/survival), derived at town generation from occupation/realm/workplace with a `towns.json` override field; children inherit a parent's drive with mutation chance. The people panel shows drive + current intent.
- New `NpcMindEngine` utility-scores actions hourly for detailed NPCs (current town + named) from drive weights (balance `mind.drives`) and needs pressures, with seeded per-NPC jitter for determinism. Actions execute through existing systems: buy/eat rations from real stock at quoted prices, sleep intent overriding schedule kind, clinic treatment, socialize/family visits.
- Distant towns get a daily summarized pass (abstract eating/resting). NPC exhaustion uses relaxed rules vs. the player: 6 strikes to die, clears at hunger <70 and below the debt threshold. Save schema v35.

## 143. NPC memory, hire/favor levers, intent visibility (plan workstream M2)

- Mind decisions read favor: gratitude (≥20) boosts socialize, grudges (≤−20) suppress it and boost work. Killing an NPC writes grudges into kin (favor −20 + hostile relationship record); grudging NPCs refuse gifts.
- New `HireNpc` (drive-priced: cultivation 200 / wealth 30 / family 80 / duty 50 / survival 40 gold; heal effects, trainer drills, or chore-cover fatigue relief; +5 favor) and `AskFavor` (spend 20 favor: held teleport token transfer, healing, pointers, or a shared ration) commands, with people-panel buttons showing the hire price.
- New Talk topic "What are you up to?" reporting current intent and drive.

## 144. Life ripple: drive drift, household sharing, inheritance & succession (plan workstream M3)

- Natural/exhaustion deaths now ripple: kin grieve (mental fatigue −30, bereaved relationship records), spouses inherit half the coin plus up to three stacks and are unlinked, children split a quarter of the coin. Player kills still route the full inventory to the loot pile instead.
- Service succession: dead keepers are replaced by eligible residents via persisted `serviceKeeperOverrides`, consulted by service availability and keeper production. Save schema v36.
- Yearly seeded drive drift follows life stage (young cultivation/survival, mid-life family/wealth, elder duty); household pooling lets a hungry spouse eat a ration shared by their partner when shops/gold fail.

## 145. Distant summarized minds & anti-spiral guardrails (plan workstream M4)

- Distant-town daily summary now also buys rations abstractly (same daily purchase cap as detailed minds) and pays for clinic treatment of injuries, so faraway townsfolk visibly eat and heal between visits.
- Purchase caps persisted per NPC (`purchasesToday`/`purchasesDay`, save v37, `mind.maxDailyPurchases` default 2) stop shelf-clearing spirals; wealth satiation de-weights work for drive-wealth NPCs holding 500+ gold; background (unnamed) mind evaluations are staggered to every other hour by identity hash as an evaluation budget.
- Town pulse keeper production doubles its chance when a stocked shelf is empty, refilling towns faster.
- Fixed a lost 10-minute quantum when an activity interruption (or similar early exit) ended an AdvanceDay hour early: the interrupted quantum now elapses, and AdvanceDay guarantees a full 24 hours of clock time.

## 146. UI overhaul: ink-wash shell and redesigned screens

- Reworked the whole presentation layer toward an illustrated ink-wash xianxia look: warm paper background, ink clouds, seal-red and gold accents, and a left rail navigation with a top bar, settings modal, and toast notifications.
- Added shared design tokens (spacing, rounding, type scale, palette) and a vector icon set so screens use one visual language instead of ad-hoc colors and glyphs.
- Added the SDL3_image asset pipeline and generated `paper_grain.png` and `ink_clouds.png` for the paper and cloud textures.
- Bundled OFL-licensed fonts: Cormorant Garamond for display text, Source Sans 3 for body text, and Font Awesome 6 Free for icons.
- Migrated the Main Menu, Character Sheet (Overview, Attributes, Condition, Society), Inventory (three-pane), and Cultivation dashboard to the new shell.
- Rebuilt the Travel map as an illustrated map with an inspector overlay, Ctrl+wheel zoom, middle-drag pan, and an expanded mode.
- Rebuilt Character Creation as a step flow and added a Master Mode quick build. Latin seal labels are used for ornament, and no quick-travel shortcut was added.

## 147. Multi-facility properties, body speed, carry weight, storage, and layout fixes

- Properties can hold multiple facilities: `OwnedPropertyState::facilities` is a list of `{facilityId, readyDay}` with `hasFacility`/`hasReadyFacility`. Build, income, kitchen, alchemy/forge bench, and animal-pen checks use the list, and old single-facility saves are migrated on load.
- Added a hidden body-speed factor (`BodySpeed`) weighted from Dexterity 0.5, Strength 0.3, and Constitution 0.2, with diminishing returns and configurable floor/ceiling in `data/balance.json`. It scales travel time and work-based task completion.
- Carry weight now scales with Strength (`character.carryWeightPerStrength`, default 5 per point). The Strength bonus is tracked as `Inventory::strengthCarryBonus`, re-applied when attributes change, and persisted so it is not double-counted on load.
- Added four graded back-slot storage items: Storage Pouch (Mortal, 400), Storage Satchel (Earth, 2,500), Storage Ring (Profound, 15,000), and Storage Seal (Heaven, 100,000). The Master quick build grants the Heaven seal.
- Rebalanced the Crafting layout so materials and the process plan sit side by side and the minigame has room, and made the loot/pack table scrollable so Take all / Leave stay visible.

## 148. Realm-based speed for travel, gathering jobs, and farming

- Added `realmSpeedMultiplier`, which is the cumulative product of `coreAttributeMultiplier` up to the character's current realm (3x for standard realms, 10x from Body Integration onward). It is deliberately uncapped: 9x at Foundation, 27x at Golden Core, 7,290x at Body Integration, and 729,000,000x at Dao Ancestor.
- Travel time divides by realm speed alongside weather, mount, movement, and body speed. Whole-minute rounding keeps a minimum one-minute leg, so city travel becomes negligible at high realms while long interplanetary roads still take real time.
- `ActivityDefinition` gained a `gathering` flag. Gathering jobs - farming, plant tending, woodcutting, mining, herb gathering, fishing, beast culling, and spirit-beast material retrieval - multiply their work speed by realm speed. Time-consuming jobs (guarding, hauling, clerking, and so on) keep their ordinary duration and only keep the existing body-speed effect.
- Gathering shifts are floored at one hour: when the effective work is below an hour the hour still passes and the full workload is completed, so rewards are paid once for the job rather than multiplied.
- Node gathering multiplies the hourly haul by realm speed instead of shortening the hour. The per-hour yield is clamped to an int-safe maximum (1,000,000,000).
- Gathering, garden, and farm harvests are delivered to the pending loot pile instead of straight into the pack, so huge hauls can be taken selectively through the existing loot screen and nothing overflows or is silently lost.
- Farming reduces growth time (floored at one day) and multiplies harvest yield, clamped int-safe. Garden yields and hive honey gathering follow the same gather rules; hive tending itself is unchanged.
- No save-schema change: realm speed is derived from the persisted realm id.

## 149. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, 2,836 checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 150. Crafting panel: strict 1x2 top row

- Materials and the process plan now sit in a two-column table (one row, two equal columns) so their headers and panels align side by side at every window width. The previous `SameLine` approach could leave the process panel below the materials panel because each panel draws its header before its child.
- The Workbench panel spans the full width below both columns.
- Debug build succeeds and the UI smoke run exits 0.

## 151. Living Towns: NPC interaction and a world that shows its life

- The people panel is now a compact roster (name, occupation, presence, mood, favor tier, active errand) with Speak and Gift buttons. The old wall of inline micro-buttons is gone.
- Speaking opens a conversation window with identity, presence, mood, drive, favor bar and tier, 24-hour schedule blocks, relationship memory, and grouped actions: Gift, Read mood, Charm, Hire, Marry, Buy token, and Attack behind a confirmation popup.
- Conversation is a transcript with topic buttons (Greet, Rumors, Town news, Directions, About them, About you, What are you doing?, Work, Family, Teleport token, Advice) plus "Ask about them" for another townsfolk.
- Dialogue is state-driven: rumors fall back to the chronicle, town news uses the digest, about-you reacts to fame/notoriety/favor, family reports spouse and children, and asking about someone reflects their relationship and remembered events.
- Added a persisted world chronicle (`ChronicleEntry`: day, hour, town, category, text, importance), mirrored from world events and seeded with a deterministic daily town vignette. It is bounded by `social.chronicleCap` (150).
- The Town tab now opens with a "Today in town" digest drawn from the active event, weather, and recent chronicle lines.
- Added derived NPC presence ("at the forge", "walking home", "away in Cloudstep") and mood ("Starving", "Exhausted", "Hurt", "Hostile", "Warm", "Calm") with a reason.
- Favor now has data-driven tiers (Stranger/Acquaintance/Friendly/Trusted/Kin) in `balance.json`. Gifts earn extra favor when they match the NPC's drive, record a relationship memory, and say so. Charm is a once-per-day check that trains the Charm utility skill; Insight reads mood clearly above a threshold.
- Named NPCs can post small errands (deliver rations or herbs, or spend an hour helping), rolled daily. They can be accepted, declined (small favor cost), or turned in for favor and coin.
- Save schema v38 persists the chronicle, NPC errand state, last Charm day, and the fight preference, with a v37->v38 migration.

## 152. Combat choice: fights are manual by default

- Encounters no longer auto-resolve by default. `GameState::autoResolveFights` defaults to false; when an encounter happens, the World header shows "A fight is upon you" with **Fight yourself** and **Auto-fight** buttons, plus a checkbox to auto-resolve all fights.
- Fight yourself hands the encounter to the Sparring screen as a duel: the real opponent's stats, Qi, armor, and techniques are used (no trainer normalization), and the bout's outcome is returned to the world when it ends.
- Added a pending-battle handoff (`queuePendingBattle`, `beginPendingBattleDuel`, `autoResolvePendingBattle`, `resolvePendingBattle`) with shared post-fight consequences, and blocked saving while a fight is pending so an encounter cannot be lost.
- Wired to road waiting (bandits, beasts, patrols), look-for hunting (bandits, beasts, deer), road ambushes, travel encounters, and attacks on townsfolk. Arena sparring was already manual. Specialized scripted bouts (hidden-site rooms, animal pack hunts, tournaments) still auto-resolve in this pass.
- Added tests for the pending-battle handoff and reward application, and opted existing auto-outcome tests into auto mode.

## 153. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 154. Combat intent reading

- Added `IntentReadEngine`: the observer's Insight, Divine Sense, Dexterity, Qi Control, and Spiritual Essence are weighted against the target's Dexterity, speed, and power rating to produce a hint tier 0-4 (hidden, stance, category, shape, exact).
- Context matters: wounded opponents are easier to read, fleeing ones much easier, and darkness without a light halves the read.
- Weights, context scales, and tier thresholds live in the `combat` section of `data/balance.json`.
- Sparring shows a "Read:" line for the opponent before the player commits, using the same AI helper that will resolve the enemy's action (cached once per round). A checkbox toggles intent hints, persisted as `GameState::showIntentHints`.
- Added tests for the even-match tier, attribute monotonicity, exact reads at high Insight, power-gap concealment, wounded/fleeing/dark modifiers, and hint text.

## 155. Technique Workshop

- The Character Sheet Techniques tab is now a workshop with sub-tabs: Grimoire, Observation, Training, and Creation, so deck, manual, training, and creation controls are no longer mixed into one wall of text.
- Observation no longer offers the whole technique registry. Only techniques the character has encountered appear, with the source recorded (seen in sparring, seen in combat, or observed).
- `GameState::encounteredTechniques` stores technique id -> provenance and is saved with the character's other technique state. Sparring opponents and auto-bout enemies mark their learned techniques as encountered.
- Observation keeps the two-step flow (recognize, then reconstruct at a rank penalty), now shown as a per-technique progress bar with requirements and provenance.
- Creation shows a live budget bar for the allocated physical/soul/defense points, warns above 75% of budget (raised flaw chance) and blocks over-budget or unnamed creations.
- Added tests that unseen techniques cannot be observed while encountered ones can.

## 156. Manual-fight handoff for hidden sites and tournaments

- Hidden-site room fights and tournament bouts now honor the fight choice: with auto-resolve off they queue a pending battle with their context (site/room/darkness or prize tier) and resolve after the manual duel, applying the cleared room, guardian loot and quest hook, or the tournament prize/injury.
- Existing tests for these contexts opt into auto mode.

## 157. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 158. Witnesses, faction talk, method combinations, item comparison, codex

- Killing a townsperson now turns every living witness in town against you: each loses 10 favor and records a "witnessed" relationship memory, and the killing adds extra notoriety (capped at +30) plus a chronicle line.
- Added a Factions conversation topic: it lists your memberships, ranks, reputation, and concealment, then calls out organizations with strong alliances or bad blood.
- Method combination: meditating with an active method while a learned complementary method is also known applies a configurable meditation multiplier (default 1.10) to both Qi intake and capacity growth, in the cultivation section of `data/balance.json`.
- Inventory tooltips now compare the hovered item against the item equipped in the same slot, showing weapon physical/soul changes, value, and weight.
- Added a Codex tab to the Character Sheet: in-game reference for attributes, realms, combat and intent reading, crafting, society and favor, and time and travel.

## 159. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 160. Witness pursuit and capture orders

- A witnessed killing now records every witness in `WitnessPursuitState` instead of resolving instantly. The World header shows how many witnesses are scattering with **Pursue witnesses** and **Let them go**.
- Pursuit compares the player's derived combat speed with each witness's speed to set a catch chance (clamped 5-95%). Caught witnesses are intimidated into silence (favor loss, "terrified" memory); escapees become hostile and raise the alarm.
- Escaped witnesses post a **city-wide capture order** (`TownPulseState::playerBounty`, 50 gold each, 30 days) and add notoriety. Letting them go does the same. The order can be paid off at the Civic Office, and it lapses when it expires.
- The attack confirmation now reports how many people are in town and may witness the act, and the World header warns when an order is posted against you.
- Witness pursuit, bounty amount, and expiry day are saved (schema v38 fields).

## 161. Courtship, marriage gate, and letters

- NPCs track courtship (0-5) and the last courtship day. Courting spends an hour, once per day, raises courtship and favor.
- Marriage now requires Friendly favor and courtship 3, with the exact shortfall reported. The NPC panel shows courtship progress and disables Marry with a reason.
- Added a letters system: write to any living NPC (greeting, news, favor, or business) from the Journal. Replies arrive the next day and are generated from the NPC's relationship, favor tone, and current town digest.
- Letter state is persisted in save v38.

## 162. Autosave and day-phase presentation

- Added an optional once-per-day autosave in the app shell, enabled by default and toggled in Settings. It skips hardcore saves, pending fights, and unwritable paths, and never writes immediately on load.
- The World header now shows the current phase (Night/Dawn/Day/Dusk) with a line about shop hours and street activity.

## 163. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 164. Playable festival contests

- Added the `JoinFestival` command. During a town festival (and only then) the Civic Office offers a contest for a 5 gold entry once per festival day.
- The contest uses the best of Dexterity, Strength, and Insight against a day-seeded difficulty; a win pays 40 gold and local fame, a loss returns a 5 gold consolation.
- The daily participation key is kept in `nodeHarvests` (no new save field), and the outcome is recorded in the event log and chronicle.
- Added a test that a festival contest can be played once per day.

## 165. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 166. Technique refinement past rank 2

- Added the `RefineTechnique` command: at maximum mastery a form can be refined one rank further for spirit stones (cost scales with the current rank), capped by `maxRankFromRefinement` (default 3) in the technique balance data.
- The Grimoire shows a Refine button when a technique is eligible, alongside Derive.
- Added a test that a mastered rank-2 technique refines to rank 3 and pays the cost.

## 167. Pack-hunt manual handoff

- Animal pack hunts now honor the fight choice. With auto-resolve off, the first pack member becomes a pending battle; after a won duel the next member is queued (with its remaining count), and a loss leaves the usual injury.
- Pack context (remaining animals and enemy profile) rides on the pending battle; existing pack tests opt into auto mode.

## 168. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 169. Property customization effects

- Ready facilities now improve the property they sit on: a storage warehouse adds 120 units of storage, and guest rooms add 0.3 bed quality for home sleep.
- Both are centralized in `propertyStorageCapacity` and `propertyBedQuality`, used by item deposit and sleep recovery, so the effects apply everywhere the base values did.
- Added a test that ready facilities raise storage and rest quality above the base property.

## 170. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 171. More road life events

- Road waiting ambient events now also include a wandering peddler who hands over a travel ration (or just passes by when the pack is full) and a roadside shrine that restores some physical fatigue, alongside the existing food sharing, hidden-site rumor, and cart lift.

## 172. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 173. Dungeon variety: trap and puzzle chambers

- Hidden-site room generation now includes trapped chambers and sealed caches alongside enemies, chests, shrines, and lore rooms.
- A trap is disarmed with a Dexterity + stealth check; failure still clears the room but leaves a minor injury. A puzzle opens only with enough combined Insight and Divine Sense, rewarding a cache from the site's chest table.
- Both have room descriptions and action buttons in the Travel tab.

## 174. Deeper NPC memory

- Added a bounded, day-stamped memory list per NPC (`rememberedEvents`, 12 entries) recorded on gifts, courtship, completed errands, and witnessed killings.
- The conversation panel shows these memories newest-first, and the "About you" topic quotes the most recent one.

## 175. Crafting commissions

- NPC errands can now be commissions: a wealth- or cultivation-driven NPC may ask for a crafted item from a starter schematic, paying extra gold.
- Turning in a commission finds the matching crafted instance in the pack (by matched schematic), removes that exact instance, prunes the crafted-item record, and pays the reward. Missing items are reported clearly.

## 176. Player-run market stall

- Added a persisted `PlayerShopState` with stock, asking prices, and lifetime sales.
- New commands `OpenShop` (10 gold license at a market town), `StockShop` (move goods in, or take them back with a negative amount), and `SetShopPrice`.
- Daily customer traffic runs on day advance: sale chance scales with town population and how fair the price is, selling one or two units and paying gold into the purse and the stall ledger, with a chronicle line per sale.
- The Civic Office has stall controls: open, stock/take back, price editing, and sales total. The stall state is saved.
- Added a test that a stall opens, stocks, prices, and eventually sells.

## 177. Ascension legacy cycle

- Added the `Ascend` command at the final realm: it increments the character's permanent `legacyCount`, resets cultivation to the first realm and stage, clears active methods and breakthrough progress, and grants spirit stones.
- Each completed ascension adds a permanent cultivation-gain multiplier (`legacyCultivationBonusPerAscension`, default 10%) that survives the reset, applied to meditation Qi intake and capacity growth.
- The Cultivation screen shows "The summit" section with the Ascend action when at the final realm.
- `legacyCount` is saved with the character. Added a test that ascending increments the legacy and returns the character to the first realm.

## 178. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 179. Conversation topic buttons wrap inside the panel

- The conversation topic row now measures each button and only calls `SameLine` while the next button fits the panel's available width, so topics wrap onto additional lines instead of spilling out of the window.

## 180. Property prices reflect years of mortal wages

- An average mortal job pays 2 gold/hour; full time at 8h/day over 360-day years is 5,760 gold/year, so five years is about 28,800.
- Riverside Cottage is now 30,000 gold (rent 3,000); the Riverside Land Plot is 24,000 (rent 2,400); the Cloudstep city properties scale to 60,000 and 48,000 (rent 6,000 / 4,800). Azure's spirit-stone properties are unchanged because they price in a separate cultivator economy.
- Property-rent and purchase tests were given realistic purses, and the rent-credit assertion now reads the price from the registry instead of hard-coded numbers.

## 181. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 182. Global button wrapping and documentation refresh

- Button wrapping is now global: `Widgets.h` routes every `ImGui::Button` / `ImGui::SmallButton` call through `TerraWrappedButton` / `TerraWrappedSmallButton`, which move the button to the next line when it would overflow the current panel. `actionButton` uses the same path. No call sites had to change.
- Updated the architecture specification with an implementation update covering entries 146-181, corrected the stale 13x10 grid references to 25x19, and noted that the v32 schema addendum is historical (now v38).
- Updated the master functionality tracker with a v38 status section and checkbox ledger for the milestone, corrected the grid size, and restated the deferred items.
- Reported doc conflicts: grid size (13x10 vs the implemented 25x19) and save schema (v32 text vs v38 now); both were stale statements, not design disagreements.

## 183. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 184. Physical towns: schematic map, interiors, doors, and infiltration

Part 1 of the Physical Towns + Autonomous Society plan (save v39).

- Town data now carries a schematic in-town grid. `TownDefinition` gains `mapWidth`, `mapHeight`, and `mapCells`; `TownBuildingDefinition` gains a grid footprint, exterior kind, access hours, an interior id, and a list of `TownDoorDefinition`s. New registry types: `TownMapCellDefinition`, `TownDoorDefinition`, `InteriorRoomDefinition`, `InteriorContainerDefinition`, and `TownInteriorDefinition`.
- `data/town_maps.json` authors Green River's layout (22x15, building placements, a pond, gardens, plaza, gates). Towns without an authored map are laid out deterministically from their building list and validated the same way.
- `data/town_interiors.json` provides templated interiors by service type (shop, tavern, clinic, arena, mission hall, town hall, farmhouse, archive, cultivation chamber, forge) with rooms, doors, NPC slots, and containers. Interiors are loaded into `GameDataRegistry::townInteriors()`.
- `TownMapEngine` (domain) answers cell/building queries, BFS walking time over open streets, door approach cells, and per-town space state. Walking costs one in-game minute per cell.
- `InfiltrationEngine` (domain) owns door/container state keys, public-hours access, trespass checks, door opening by key/force/blast/silent/knock, and concealment vs. observer perception.
- New commands: `WalkInTown`, `EnterBuilding`, `LeaveBuilding`, `MoveToRoom`, `OpenDoor`, `PickContainer`, `HideInRoom`, `SurrenderToGuards`. `GameSession` runs them through the existing command switch, advancing the clock and updating detection.
- Infiltration uses the existing world state: entering restricted space sets trespass, NPC observers raise suspicion through unaware/suspicious/investigating/confronted, loud methods raise the town alarm and post a capture bounty, and surrendering pays a fine or jails the player (`jailedUntilDay`) when they cannot pay. Alarm decays over days.
- UI: the Town tab gains a Map/List toggle with a drawn town map (streets, buildings, gates, water, player and NPC markers, building selection, walk/enter) and an interior view (room grid, containers, doors, hide/leave/surrender). The existing list view is unchanged.
- Save schema v39: per-town `townSpace` (door and container state, discovered rooms, alarm, trespass, player grid position, current building/room, awareness, suspicion, hidden) plus `jailedUntilDay` and `jailTownId`, with a v38->v39 migration.
- `townSpace` balance data (walking minutes, door requirements, detection thresholds, concealment/perception weights, fines, and jail days) is parsed from `data/balance.json`.
- Tests: registry town-map validation (complete unique grids, building street access, interiors exist, gate-to-gate walkability), and save round-trip coverage for town space and jail state.

## 185. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 186. Autonomous NPC society: plans, agent-to-agent actions, and information spread

Part 2 of the Physical Towns + Autonomous Society plan (save v40).

- `core::Npc` gains a persisted `NpcPlanState` (goal, steps with due day/hour, current step, created day, reason) and a bounded `knownFacts` list of `KnownFact` (subject, text, learned day, confidence, sentiment, sources).
- `NpcMindEngine` now builds 2-5 step plans from an intent and advances them hour by hour (`buildPlan`, `nextPlanAction`). Survival intents (eat/treat/sleep) override a stale or unrelated plan, and exhaustion clears it so the NPC re-plans.
- NPC-to-NPC socializing picks a partner (spouse first, otherwise another living adult in the same settlement), records symmetric relationship events in both characters' Society profiles, restores mental fatigue, and gossips a fact.
- New `InformationEngine` (domain) creates facts, learns or merges them without duplication, bounds each NPC's list by dropping the weakest/oldest, decays confidence, prunes expired facts, and picks the most shareable one.
- `GameSession::spreadInformation` runs daily: facts travel along spouse/relationship edges with deterministic RNG. Towns the player is in spread daily; distant towns aggregate weekly, so news travels the whole jurisdiction. Notable chronicle entries seed facts into up to six detailed locals so crimes and events become gossip.
- `data/balance.json` gains a `society` section (plan length, fact cap, spread chance, decay, minimum confidence, detailed budget, social evaluations) parsed into `SocietyBalance`.
- Save schema v40 stores each NPC's plan and known facts; the v39->v40 migration seeds empty plans and fact lists.
- UI: the conversation window shows the NPC's current plan and the top facts they have heard.
- Tests: known facts are bounded, re-learning does not duplicate, decay prunes; plans are bounded and stamp due times; relationship events are recorded; and the save round-trip covers NPC plans and facts.

## 187. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 188. Society economy, organization agency, stolen goods, and a performance budget

Completes the remaining Part 2 items of the Physical Towns + Autonomous Society plan (save v40).

- `SocietyEngine::advanceEconomy` runs daily: each town has a treasury (`GameState::townTreasury`) backed from its population; employed NPCs draw a daily wage from it, living costs flow back, and workers probabilistically restock their workplace shelves from the building's stock list (capped). Purses are clamped so NPC gold never goes negative. Wages also fill a household larder (`Npc::larder`), which NPCs eat from before touching shop shelves, so townsfolk no longer clear the player's stock.
- `SocietyEngine::advanceOrganizations` runs weekly: unaffiliated adults may join an organization (preferring one whose id shares the town's name root), members accrue contribution/reputation and can be promoted through `refreshRanks`, and inter-organization relations drift within -100..100.
- Stolen goods are now tracked: `InventoryStack`, `LootEntry`, and `PendingLoot` carry a `stolen` flag (persisted). Loot from a trespassed or locked container is marked stolen when taken, merchants refuse to buy it, and market fences still will.
- `data/balance.json` society section gains wages, living costs, treasury backing, production chance/cap, and organization recruit/drift rates, validated in `BalanceConfig`.
- A society performance benchmark in `tests/Tests.cpp` runs 30 simulated days over 60 agents (facts, plans, economy, weekly organizations) and asserts it finishes inside a 5-second Debug budget, that plans are created, and that purses never go negative.

## 189. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 190. Stolen-goods heat and society LOD budgets

- Stolen marks now carry the world day they were applied (`InventoryStack::stolenDay`, persisted). A daily pass clears the mark after `stolenDecayDays` for ordinary goods; items at or above `stolenHighValueThreshold` value or `stolenHighValueTier` keep it.
- Society LOD budgets are now enforced: detailed NPC evaluation is capped by `detailedNpcBudget`, NPC-to-NPC social evaluations per hour by `socialEvaluationsPerHour`, and daily gossip spreads by `factSpreadsPerDay`.
- `data/balance.json` gained `stolenDecayDays`, `stolenHighValueThreshold`, `stolenHighValueTier`, and `factSpreadsPerDay`.
- Tests: low-value stolen marks fade while high-value marks persist, and stolen inventory marks round-trip through save/load.

## 191. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 192. Town map usability fixes

- The town map canvas now draws at a readable tile size inside a scrollable child window with a horizontal scrollbar, so every building is reachable even in larger towns.
- The List view shows the walking time to each building's door (`N min`) and repeats it in the hover tooltip, using the existing BFS over the town grid.
- The map shows every living townsperson as a marker at their current building's door cell (or the plaza for outdoor/unknown spots), fanned out deterministically when several share a cell. Named NPCs are blue, background residents grey, and the player is gold, with a legend.

## 193. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, all domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0.

## 194. Walkable town map: real-time movement, camera, and route preview

- `TownMapEngine::walkingPath` now returns the full BFS cell chain (including the start cell); `walkingMinutes` delegates to it so the advertised ETA and the actual walk can never diverge.
- New transient `TownWalkController` advances a route from real seconds and a seconds-per-cell value; it commits whole cells, carries sub-cell progress for tweening, and reports a one-shot arrival.
- `GameSession::updateTownWalk` runs from the real-time world clock. Walking no longer teleports or advances the clock itself: the global clock is the only source of time, so time passes whether the player moves or stands still. Walking speed follows `townMinutesPerCell`, `realSecondsPerGameHour`, and the world-clock speed multiplier.
- `WalkInTown` starts a real-time route; a new click or keyboard step reroutes from the last committed cell. Incompatible commands cancel the walk. `EnterBuilding` from a distance now walks to the door and queues the entry; arrival enters once if the door is open and stops outside with the normal message otherwise.
- Saving keeps an in-progress walk and snapshots the last committed cell; loading clears the transient controller. Save schema remains v40.
- New `TownMapPanel` owns the map, camera, and input: wheel zoom anchored under the cursor, right/middle-drag pan, fit/center, follow, hover route with ETA, click-to-walk, WASD/arrow stepping, Esc/Stop, a tweened gold player marker, and a selected-building action footer. NPC markers now fall back to home doors when their current location is an outdoor id and fan out more legibly.
- The route guide is drawn over the building columns so it stays readable; NPC and player depth sorting still follows the isometric scene.
- UI smoke mode starts one deterministic long walk so the route and tween are covered by the screenshot pass.

## 195. Isometric town exterior

- New header-only `TownProjection` provides flat and 2:1 isometric cell centres, quads, inverse click mapping, canvas bounds, and point-in-quad hit testing; tests cover round trips in both views.
- The town panel has a `Flat | Isometric` toggle, with isometric as the default. The iso renderer draws diamond floor tiles, per-cell extruded building columns with only their visible outer walls and roof edges, depth-sorted by `x + y`, and hit-tests roofs/walls front-to-back so every building remains selectable.
- Selection, hover routes, ETA chips, doors, NPC markers, and the player marker share the same projection. Flat remains the fallback/debug view.
- Interiors remain the existing flat room view.

## 196. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`, 5,454 domain checks).
- `TERRA_UI_SMOKE=1 build\Debug\TerraRPG.exe` exits 0; the World screenshot shows the isometric map, a 33-minute route, the tweened player marker, and the selected-building actions.

## 197. Farm grids, physical labor speed, and World scene host

- Farm buildings now own a per-bed grid instead of one plot: 6x4 for Green River/Cloudstep and 8x5 for Stonebridge. Each bed tracks stage, crop, growth, fertility, moisture, weeds, pests, tend count, and neglect.
- Added data/farm_crops.json and systems::FarmSystem for deterministic daily growth, plow/plant/water/fertilize/tend/harvest/clear actions, batch timing, projected yield, and seed returns.
- Farm commands now use a single FarmAction command with linear cell indices. Old PlantCrop/TendPlot/HarvestPlot commands are retired.
- Added systems::physicalLaborSpeed = realmSpeedMultiplier / bodySpeedFactor; physical activities and manual commands use it, while crop growth and harvest yield do not. Town walking uses the same stack capped at 2x.
- Added physical to ActivityDefinition and updated data/activities.json; ActivityEngine now shares one work-efficiency calculation across start, remaining-hours, and hourly progress.
- Added the floating ui::FarmPanel overlay, opened from the farm building inspector. It supports per-bed selection, batch actions, seed/fertilizer pickers, time/overextension previews, and confirmation.
- Added compost, ash fertilizer, and spirit soil; seeded shops stock seeds and fertilizer; seed stack limits raised to 50.
- Save schema v41 migrates the old single farm plot into cell (0,0), preserving the crop and soil quality; ensureFarm resizes old grids to the building's configured size.
- World screen now has a scene host (Realm/Town/Wilds/Interior/Transit), a compact HUD, a Ledger/Routes dock, and modal loot. The old tab bodies are reused through the Ledger drawer.
- Added an isometric RealmMapPanel based on the 25x19 travel graph. It shows all terrain, marks unvisited ground as Unknown, keeps hidden sites hidden, and preserves the existing travel commands.
- Added systems::WildsMapEngine and ui::WildsMapPanel: deterministic 14x10-20x14 walkable wilds scenes with resource props, hives, entrances, click/WASD movement, and the existing gather/hive/return commands. All other road/waystation/cooking/trap/look-for actions stay available in the Routes drawer.
- Tests cover physical labor speed, town-walk cap, batch overextension, deterministic farm growth, wilds connectivity, and the v40->v41 farm migration.
- Active hidden-site exploration now renders under the wilds scene instead of only inside the Routes drawer's hidden-site list; entering a site keeps its room actions in reach.
- Realm atlas terrain colors resolve from the underlying location kind (forest, fields, riverbank, cliff, spring, road) instead of the generic node type, and selected scenes are highlighted in the toolbar.
- Projected farm yield is exposed through `GameSession::projectedFarmYield` so the farm overlay and the farm rules share one formula.
- Tests also check that unvisited atlas nodes are labelled Unknown.

## 198. Building jobs, shops, NPC employment, and map visibility

- Restored work and trade inside building interiors. Entering a store now shows its buy/sell counters; entering any workplace shows its posted jobs. The town list view is a preview that directs the player to enter.
- Jobs are split into daily labor (one speed-scaled shift per job per day) and open-ended contract positions with fixed shift hours, a salary, and prorated early-leave pay. Contract shift duration ignores the physical labor speed multiplier.
- Added player employment state and AcceptJob/BeginShift/QuitJob commands. Missed shifts and low standing lead to dismissal; completed shifts pay from the town treasury and raise standing.
- Added an NPC employment market. Jobless adults apply deterministically, fill contract slots, earn job-specific wages, and can quit and be replaced. Some postings reserve a player slot; others can be filled by NPCs.
- The Civic Office lists the town's hiring board; actual work is still taken at the source building or location.
- Town map NPC markers now show names at readable zoom, hover tooltips, and a People Here list. The realm atlas town tooltip reports townsfolk counts.
- Shop buy/sell panels and tavern/exchange services are available from inside the relevant building.
- Loot rows now accept a quantity before taking; Take all and Take 1 shortcuts remain.
- Inventory rows use unique row keys and append an item/instance identifier when display names collide; the inspector shows item and instance IDs.
- Save schema v42 adds player employment, daily-work markers, and NPC job fields, preserving NPC jobs across load.
- Tests cover contract shifts and fixed duration, one-shift daily limits, deterministic NPC hiring, wages, and v42 employment round-trips.

## 199. Organization progression, social web, and tavern life (save v43)

- Added `OrganizationSystem`: open/invitation-only applications, task validation and cooldowns, contribution/service/reputation/loyalty rewards, promotion thresholds and trial tasks, daily rank stipends, training discounts, rival scrutiny/exposure, weekly projects, town influence, public standing, functional roles, patrons, and internal rivals.
- Extended `OrganizationDefinition`/`RankDefinition`/`OrganizationTaskDefinition` with headquarters, invite contact, rivals, promotion tasks, perks, task kinds/hours/cooldowns, and project catalogs. Data now defines rank perks and projects for the Azure Cloud Sect, Ember Forge Guild, and Green River Clan.
- Added `OrganizationWorldState` to `GameState` for active projects, influence by town, roles, patron/rival, and standing. Save schema is now v43.
- Added `NpcSocialEngine`: venue-aware off-duty leisure schedules, affinity/familiarity partner selection, structured social encounters, gossip-driven opinion changes, mentor/apprenticeship formation, and affinity-driven NPC courtship (with a small arranged-match fallback).
- Replaced the old "first adult in town" socialize branch. Off-duty NPCs now visit taverns, markets, libraries, and training grounds; the map and People list show the resulting crowds.
- Town-map NPC markers now tween between home, work, and leisure destinations when schedules change instead of teleporting.
- Added relationship affinity/familiarity and separated last event text from tie state so gifts and quarrels no longer overwrite the relationship label.
- Added tavern life: a deterministic daily rumor board with one free listen and a paid round, shared meals with present NPCs, and a town-crier digest. Interiors list current occupants with a Speak shortcut.
- NPC detail now shows the three strongest ties, mentor/apprentice links, and organization social context.
- Sparring layout is compact: thin physical/soul bars, one-line resource/armor summaries, collapsible anatomy grids, and a bordered scrollable combat log. Actions remain visible on smaller windows.
- Tests cover open vs invitation-only application, task cooldowns, promotion trials, stipends, project completion, v43 save/load, affinity transitions, socializing, courtship, tavern rumors, and shared meals.
- Current verification: 5,550 domain checks, ctest 1/1, UI smoke exit 0.

## 200. Combat feedback, rank shops, family life, and world-life follow-through

- Extended `CombatResult` with actual anatomy node, target multiplier, critical/miss/block/evade/redirected flags, pre-armor damage, and absorbed damage. Combat math is unchanged; the metadata feeds the UI and tests.
- Sparring now draws floating damage, soul damage, MISS/BLOCK/GLANCING, and CRITICAL text over fighter cards, with short card flashes. The feedback layer is UI-only and resets with the bout.
- Added organization rank-shop purchases: current-rank stock can be bought with the rank's shop discount. Training costs already apply the rank training discount.
- Added family dinners at owned homes (spouse/children in town, once per day, mental-fatigue recovery and tie gains) and a coin-lending action that creates debtor relationship links.
- Added organization poaching/expulsion to the weekly society pass: hostile rivals can pull low-loyalty members, and neglected members can leave.
- Organization task tabs now filter to the rotating posted board plus promotion trial tasks.
- Wilds inspectors now list habitat- and ambient-appropriate hunt targets and expose the existing LookForTarget action directly.
- Tests cover combat feedback metadata, family dinner, lending, and the existing organization/social flows. Current verification: 5,555 domain checks, ctest 1/1, UI smoke exit 0.

## 201. Society view, mediation, tavern games, and festival stalls

- Added a Ledger Society tab covering local courtships/marriages, feuds/rivalries, mentorships, and active organization projects/roles.
- Added a "Their ties" conversation topic that reports an NPC's strongest relationships and mentorship links.
- Tavern tables now offer dice and arm-wrestling games, once per NPC/game/day, with small wagers, favor, and relationship changes.
- Festival stalls add riddle, strength, and dice booths with a once-per-day 3-gold entry and a small gold/fame prize.
- NPC requests can now be a mediation: helping an NPC make peace with a rival improves both sides' relationship and records the event.
- Invitation-only organizations send a written invitation once their contact's favor meets the threshold.
- Sparring shows the last-hit anatomy node for a short window and resets it with the bout.
- Organization role holders now contribute slightly more to weekly projects.
- Tests cover tavern games, festival stalls, mediation, and written invitations. Current verification: 5,561 domain checks, ctest 1/1, UI smoke exit 0.

## 202. Public bouts and letter enclosures

- Added weekly public exhibition bouts between capable NPCs in the current town. The winner gains a little fame, both sides form a rival/respect tie, and the bout enters the chronicle.
- Extended letters with optional enclosures from close correspondents (favor/business topics at 30+ favor). The Letters panel shows the enclosed item and a Take enclosure action; enclosures are persisted and claimed once.
- Tests cover the public bout pass and letter enclosure claim. Current verification: 5,565 domain checks, ctest 1/1, UI smoke exit 0.

## 203. Diplomacy pulse and wilds danger warnings

- Every 28 days, allied organizations announce a joint venture and gain public standing; hostile organizations trade accusations and shave each other's home-town influence.
- Wilds inspectors show bandit/beast danger warnings from the current town pulse.
- Tests cover the allied joint-venture chronicle. Current verification: 5,566 domain checks, ctest 1/1, UI smoke exit 0.

## 204. Interface layout fixes: conversation close, world dock, compact sparring

- Conversation modal gets an always-visible top-right Close button plus a bottom Close button, and is sized to fit the viewport.
- The World scene renders inside a scrolling body that reserves space for the bottom dock, so dock buttons stay visible. The town map footer reserves enough height for its hint lines, separator, selection line, action row, and door status.
- Sparring now sizes its split workspace to the remaining window height, scrolls the action list and log internally, pins the Resolve exchange button for Phase 1, and inlines HP/soul bars. A page-level scroll fallback handles very short windows and large text scales.
- Verification: 5,566 domain checks, ctest 1/1, UI smoke exit 0.

## 205. Facility training fees, home gym grades, and town/wilds consistency

- Physical training is now a paid facility service. Town training halls charge a town-tier-scaled hourly fee and grant a tier-scaled XP bonus; wilderness practice is free at baseline.
- Added a gradeable home **Training Room** facility (grades 1-3). Grade raises practice XP, each hour charges upkeep, and upgrades cost 90 gold times the current grade. Grade and the active training multiplier persist in save v44.
- Town training and home training display venue, fee, and XP multiplier, and projected gains include the bonus. The wilds location panel adds Train body (2h) and Meditate (2h); camping records the wilds location instead of the town id.
- Enforced town/wilds exclusivity: no entering buildings or walking streets in the wilds, no leaving for the wilds from inside a building, the Town scene tab is disabled in the wilds, and home actions require being in town.
- Building interiors now show a Services section with the description, keeper, trade/tavern/exchange/farm/clinic/civic services, the training hall's style training and sparring, and the activity/work list.
- Save schema v44 migrates v43 files with facility grade 1 and training multiplier 1.0. Verification: 5,593 domain checks, ctest 1/1, UI smoke exit 0.

## 206. World immersion: walkable regions, fantasy biomes, generated local wilderness

- Replaced the atlas road/nearby links with a Voronoi walkable region around the current town. Cells carry biome, Qi, elements, hazards, travel cost, and cave/peak access; the atlas has a Qi overlay and a cell inspector.
- Regional walking uses BFS pathing, charges per-cell travel time with weather/mount factors, and can trigger travel encounters. Cross-region cells stay blocked and distant towns remain Routes travel.
- Added 24 data-driven fantasy biomes in `data/biomes.json`: lakes, marshes, volcanic calderas, magma chambers, mines, crystal caverns, bone catacombs, peaks, floating isles, dream valleys, meteor scars, worldroot hollows, and more.
- Every in-region cell opens deterministic generated wilderness with surface, cave, and peak layers. Local maps expose resource props, gathering, per-cell Qi/element, layer changes, and visitor markers.
- Added environment profiles to cultivation methods (terrain, layer, time, hazards, moonlight, Qi/element sensitivity). Added Crimson Caldera Scripture, Tidal Mirror Scripture, Storm Sutra, and Bone Lotus Art; Moonlit Script now requires moonlight.
- Characters gain environment attunements from practising in matching biomes, and the HUD/cultivation previews report the current environment factor.
- Off-duty NPCs sometimes visit real nearby region cells; those simulated locations drive visitor markers on both generated and authored wilds maps.
- Consolidated the Town and Wilds scene tabs into one context-sensitive Local tab.
- Save schema v45 persists world-grid position, region town, local area/layer/player cell, and environment attunements with a v44 migration.
- Verification: 5,629 domain checks, ctest 1/1, UI smoke exit 0.

## 207. Sunlight, Yang/Yin modifiers, and environment-aware combat skills

- Added Sunlight, Yang, and Yin to the environment model. Sunlight depends on time of day, weather, verdant canopy, and layer (caves and underground have none). Yang rises by day, Yin by night, and biomes derive a cosmological lean from their element mix; moonlit nights add extra Yin.
- Methods now carry Sun/Yang/Yin affinities. Ember Cycle, Crimson Caldera, Tidal Mirror, Storm Sutra, Astral Light, and Bone Lotus respond to the new conditions; Moonlit Script is strongly Yin-aligned and drained by daylight.
- Combat techniques can carry the same environment profile. Thirteen skills (Flame Palm, Fire Serpent Palm, Blazing Soul, Shadow-Cut, Shadow Execution, Soul Lantern, Water Veil, Flowing Water Guard, Tidal Redirection, Thunder Lance, Heavenly Lance, Mirror Aegis, and Stone Guard) scale damage or defence with terrain, layer, time, Sun, Yang, and Yin.
- GameSession::environmentConditions() and skillEnvironmentFactor() expose the state; combatSkill() applies it to effective damage/defence, and sparring shows the environment multiplier.
- Environment summaries now report Sun/Yang/Yin alongside biome, layer, time, and Qi.
- Verification: 5,638 domain checks, ctest 1/1, UI smoke exit 0.

## 208. Textured ink-wash world visuals

- `ui::Assets` now loads an optional `assets/ui/visuals.json` manifest (name, file, atlas columns/rows/frames/fps) on top of the legacy fixed texture list, and exposes `has()`, `texture()`, and `VisualFrame frame(name, index, timeSeconds)` with atlas UVs. Missing files or malformed manifests fall back silently to vector drawing.
- Generated nine tintable world textures (ground grass/street/stone/water, roof tiles, plaster, wood, farm soil) with `tools/generate_textures.ps1`; they are high-luminance and low-contrast so palette colors drive the final look.
- Added shared `ui::visuals` drawing helpers: deterministic hashing, textured quads, animated flame, smoke, layered trees, robed figures, staged crop art, water shimmer, and flickering lanterns. Animation uses real time so it keeps running while the world clock is paused.
- Town exterior: terrain textures, animated water, garden tufts, textured roofs/walls with tile courses and ridges, night-lit windows, doors with lanterns, and chimney smoke/fire for forge, tavern, and farm buildings.
- Farms: soil texture with moisture shading plus procedural crop art per stage for wheat, rice, and spirit rice (ripe grain heads and spirit glow), behind the existing labels and bars.
- People: player and NPC markers are robed figures with facing, walk bob, role colors, and a pulsing player aura while keeping names, tooltips, and the People Here list.
- Inventory rows show a thin rarity accent underline for notable items.
- `Assets` is threaded from `ImGuiSDLApp` through `WorldScreen` into `TownMapPanel` and `FarmPanel`. No save-schema change (v45).
- Verification: ctest 1/1, UI smoke exit 0.

## 209. NPC homes, organization chapters, and richer tile textures

- Added a `residence` service type to the building catalog, registry whitelist, town tiers, and interior/exterior mapping, with 4-5 residence buildings per town. Organization halls were added alongside them: Green River Clan Hall and Azure Cloud Shrine (Green River), Azure Cloud Outpost and Ember Forge Branch (Cloudstep), Ember Forge Outpost and Azure Cloud Chapter (Stonebridge). Existing city buildings remain the headquarters.
- `TownBuildingDefinition` gained an optional `organizationId`, parsed from town data and reported as Headquarters/Chapter in the building detail panel.
- `GameSession::assignNpcHomes` assigns households after town content loads: spouses share a home, children follow parents, and the rest are spread by a stable hash over the town's residences. Newborns in the town pulse inherit a parent's home.
- The town map now spreads an NPC whose location cannot be resolved across walkable street cells instead of the plaza centre, and the People Here/"at home" paths keep working.
- Regenerated the texture set at 128 px with multiple variants (grass a/b/c, pavement a/b, rock a/b, dirt, water, roof tiles, plaster, wood, farm soil). Rendering now draws a palette fill followed by a lightly tinted texture overlay, with deterministic per-cell variant and mirrored-UV selection; roofs, walls, and farm beds use the same overlay approach.
- Added a regression check that every town NPC has a resolvable home.
- Verification: build succeeds, ctest 1/1 (6,302 checks), UI smoke exit 0.

## 210. Living biomes texture pass

- Wired `Assets` into `RealmMapPanel`, `LocalAreaPanel`, and `WildsMapPanel` through `WorldScreen`, so the wilderness draws ground textures instead of flat color (falling back to color when a texture is missing).
- Realm atlas cells use their per-cell biome id, local wilderness uses the area biome id, and authored wilds map cell kinds to grass/water/stone/dirt texture families.
- Reworked `tools/generate_textures.ps1` to read `data/biomes.json` and derive a palette and motif per biome, with 16 motif painters (grass, leaves, bamboo, blossom, fungus, rock, sand, water, marsh, ash, bone, crystal, magma, dream, snow, void). It generates 3 variants per biome (38 x 3 = 114), 24 terrain overlays, extra town grounds, and a second farm soil: 157 textures.
- The script now rewrites `assets/ui/visuals.json` from the generated files so the manifest stays in sync.
- Added `ui::visuals::biomeTextureName`, `groundTextureName`, and `overlayTextureName` for deterministic variant picking, with mirrored UVs per cell to reduce visible repetition.
- Verification: build succeeds, ctest 1/1, UI smoke exit 0.

## 211. Loot and inventory amounts, stronger wilderness textures

- Loot panel: the take-amount field now appears for every entry with quantity > 1, including currency (TakeLoot already supported partial currency takes); the pack side gained a per-row drop-amount field wired to MoveToLoot, which already honored amounts.
- Inventory: the detail panel gained a drop-amount field and a Drop all shortcut for stackable items. Drop still deletes the item for now (RemoveItem), by request.
- RemoveItem now reports the number of units removed.
- Regenerated the 157 textures with stronger accent/shadow contrast and raised overlay opacity across the realm atlas, local wilderness, wilds, town map, farm beds, roofs, and walls.
- The realm atlas gained a Textures toggle and an inspector line reporting how many world textures loaded.
- Verification: build succeeds, ctest 1/1, UI smoke exit 0.

## 212. Shared amount control for inventory and loot

- Added `ui::amountInput`: a writable quantity field with -/+ steps, a visible "value / maximum" readout, and optional 1 / Half / All shortcuts, clamped to [1, maximum].
- Inventory drop, loot take, and loot pack drop now all use it, so the total amount is visible and editable instead of only showing step buttons.
- Verification: build succeeds, ctest 1/1, UI smoke exit 0.

## 213. Per-kind wilderness terrain tiles and object sprites

- Wilderness cells no longer reuse the biome ground for every kind. `generate_textures.ps1` gained terrain painters (trail with footprints/pebbles, forest floor leaf litter, cave gravel with shards, mushroom floor with moss and caps, lava floor with glowing cracks, flower/field/garden/resource/hive/camp/waystation grounds, flagstone ruins, cloud puffs, stone-step peak trails, cave-mouth threshold) and now generates 24 terrain kinds x 3 variants = 72 `terrain_<kind>_a/b/c.png` tiles.
- Added transparent sprite painters and a sprite canvas: pine/broadleaf/dead trees, rock cluster, crystal cluster, mushroom cluster, cave mouth arch, and peak marker (21 files). Sprite transparency was verified after generation (corner alpha 0, object alpha 255).
- `ui::visuals` gained `terrainTextureName(terrainId, biomeId, salt)` and `spriteTextureName(spriteId, salt)` deterministic pickers.
- `LocalAreaPanel` maps each `LocalCellKind` to its terrain tile (grass keeps the biome tile), falling back terrain -> overlay -> biome -> flat color, draws object sprites foot-anchored for tree/rock/crystal/mushroom/cave-mouth/peak-trail cells (vector shapes kept as fallback), and uses animated water shimmer and flame for water and lava cells.
- `WildsMapPanel` maps each `WildsCellKind` to its terrain tile (grass keeps the grass variants, with the old bases as fallback) and draws tree/rock sprites.
- `RealmMapPanel` hazard cells now overlay the matching generated overlay texture through a hazard->overlay mapping (previously `overlayTextureName` was unused).
- Texture set: 157 -> 250 generated tiles; manifest regenerated by the script. No domain or save-schema change.
- Verification: generator run (250 textures, 72 terrain, 21 sprites), build succeeds, ctest 1/1, UI smoke exit 0, generated tiles/sprites visually inspected.

## 214. PNG support fixed in SDL3_image; diagnostic marks on grass/forest tiles

- Bug hunt (user-edited grass sprites showed no change in game): traced loading from `ImGuiSDLApp` -> `Assets::load` -> `visuals.json` manifest -> panels. The exe embeds the correct source assets path and the manifest resolves, but a standalone probe linked against the project's SDL3_image proved every PNG fails with "Unsupported image format": the vcpkg `sdl3-image` build had no libpng, so no texture had ever loaded and all panels silently used vector/flat fallbacks (previously misread vector roof lines as texture).
- `vcpkg.json` now enables the `sdl3-image` `png` feature (adds `libpng`); re-running `cmake --preset windows-msvc` rebuilt SDL3_image with PNG support. The probe then loads PNGs successfully and the game logs `[assets] loaded 252 textures` (250 manifest + paper grain + ink clouds) with no failures.
- `Assets` now logs per-file load failures with the SDL error and prints the resolved asset root + loaded count at startup.
- With textures loading for the first time, town ground/roof/wall and farm-soil drawing switched from white-alpha overlay to palette-multiplication tinting (their textures are near-white by design), restoring the intended dark palette with texture modulation. Authored-wilds fallback grounds (`ground_grass` etc.) use the same multiplication via a tint parameter on `drawWildGroundQuad`.
- Added temporary diagnostic marks (magenta dashes, cyan dots) to all grass/forest tiles (34 files) via `tools/add_test_marks.ps1` at user request, and confirmed end-to-end in the UI smoke town screenshot (marks visible on garden cells; streets/roofs/walls now textured). Marks are removed by re-running `tools/generate_textures.ps1`.
- Verification: probe before (all PNGs unsupported) and after (loads), build succeeds, ctest 1/1, UI smoke exit 0 with 252 textures loaded, screenshot crop inspected.

## 215. Town map performance: vsync, grouped texture draws, cached static data

- Diagnosis (user-reported town lag after textures started rendering): the loop had no FPS cap and no vsync (`SDL_CreateWindowAndRenderer` without PRESENTVSYNC, SDL_PollEvent busy loop, uncapped present), spinning a core; the SDL_Renderer3 ImGui backend issues an SDL_RenderTexture per texture chunk, and the town ground alternated street/street_b per cell (~330 binds/frame) with building roof/wall textures interleaved per cell. The F3/`TERRA_FPS=1` performance overlay measured ~1,055 draw commands and ~24k vertices on the town screen (GPU-trivial, CPU-bound); renderer is Direct3D11 accelerated, not software.
- Enabled vsync via SDL_SetRenderVSync at startup and log the renderer driver + vsync state. Added the F3/TERRA_FPS performance overlay (FPS, frame ms, previous-frame draw commands/vertices/indices, texture count).
- TownMapPanel gained a static cache built once per town/view/assets: per-cell texture name/ID/phase/mirror/tuft values, ground cell order grouped by texture, pre-sorted building cells (draw ascending, hover descending), door approaches per building, and walkable cells. Per-frame scratch vectors (NPC markers, depth items, occupancy) are reused members; building roof colors/phases and roof/wall texture IDs are precomputed. Hover hit-testing and door markers no longer allocate or scan per frame.
- LocalAreaPanel, WildsMapPanel, and RealmMapPanel gained equivalent per-cell caches (ground/sprite texture IDs, phases, palette bases, hazard overlays), removing per-cell string building, registry lookups, and texture-map finds from their frame loops.
- Verification: build succeeds (serial build used; parallel MSBuild under the OneDrive path intermittently hits transient missing-header errors), ctest 1/1, UI smoke exit 0 with driver=direct3d11, vsync enabled, 252 textures loaded; FPS overlay screenshot inspected.

## 216. Unified local view and atlas navigation from anywhere

- Unified the Local scene chrome: WorldScreen draws a shared local header (place name, layer/kind, World map and Routes buttons) above town streets, generated wilderness, and authored wilds alike. The World map button only switches the scene (no state change). The generated-wilderness "Leave to atlas" button is renamed "Exit wilderness" (explicit exit; navigation no longer requires it).
- GameSession::WalkWorld: removed the "Return to the regional map first" rejection for both wilderness kinds. Walking to another regional cell now implicitly leaves the local map (authored locations first sync the regional cursor to their region cell). TravelToLocation now clears stale inLocalArea state and syncs the regional cursor to the destination cell on arrival (previously it could leave inLocalArea set while standing in an authored location).
- RealmMapPanel inspector: Walk here is enabled for any other cell (including from inside a local map); Enter/Return states are explicit (In town / Enter local wilderness / Return to town / You are inside this place) and usable from inside either wilderness kind.
- WorldScreen tracks entry into a local context (inLocalArea or currentLocationId becoming set) and snaps the scene to Local, so entering a place from the atlas lands in the unified Local view; leaving via atlas walking stays on the atlas.
- Added domain checks for implicit atlas-leave from generated wilderness and from an authored wilds location. Verification: build succeeds, ctest 1/1 (6,305 checks), UI smoke exit 0; town screenshot shows the unified header.

## 217. Town FPS: draw-command cuts, viewport culling, tick cap; mechanical file splits

- Diagnosis follow-up (user reports <4 FPS in town, ~20 FPS in wilderness after textures started rendering): renderer is Direct3D11 accelerated, so the cost is CPU/driver draw calls, not software rasterization or GPU fill. The F3 overlay measured 1,055 draw commands on the town screen. Root cause beyond the earlier grouping: every textured quad also drew a redundant untextured fill first, alternating null/texture per cell and defeating ImGui batching (the fill is only needed when the texture is missing, since town textures are opaque multiply-tinted). Applied to town ground (iso + flat, outlines moved to a second pass), walls, roofs, and farm soil; wall windows/door details now draw after both textured faces and the roof.
- Viewport culling added to TownMapPanel (ground cells, building columns, NPC markers), LocalAreaPanel, WildsMapPanel, and RealmMapPanel: geometry fully outside the canvas (with a margin for tall sprites) builds no vertices or commands.
- World-clock catch-up in the app loop capped at 2 ticks per frame with backlog beyond one tick dropped, preventing hitch spirals through hourly/daily simulation bursts. Simulation and rendering intentionally remain on the single main thread: GameSession is one mutable state read directly by panels, UI commands expect synchronous results, and the persisted seeded RNG sequence must stay deterministic. Revisit a sim worker thread only if profiling (F3 overlay) shows simulation regularly dominating frame time; that would require a command queue plus render snapshots.
- Mechanical splits (verified by assertions on function boundaries, no behavior change): GameSession.cpp 10,793 -> 9,388 lines via GameSessionWorld.cpp (ambient/worldRegion/cells/localArea/visitors/biome/environment accessors + travelMapNodes), GameSessionDaily.cpp (updateNpcLocations, advanceNpcEmployment+advanceDay, applyNpcMinds+summarizeDistantNpcs+spreadInformation+decayStolenGoods, deliverLetters+rollNpcRequests), and GameSessionInternal.h/.cpp (defaultSavePath/formatDurationMinutes/realmIdForTier). WorldScreen.cpp 4,590 -> 4,214 lines via WorldScreenNpc.cpp (appendConversation/drawNpcDetail/drawGiftPicker) and WorldScreenInternal.h/.cpp (findTownBuilding/findBuildingDefinition/findNpc/findActivity/topicLabel). CMake updated for both app and test targets. Tests.cpp split deferred: blocks share locals in main() scope, needing a context refactor rather than a mechanical move.
- Verification: build succeeds (serial; OneDrive parallel-build header flakes recur), ctest 1/1 (6,305 checks), UI smoke exit 0; overlay draw commands on town screen dropped 1,055 -> 296.

## 218. Wilderness two-pass grouped ground; unified gliding movement; save v46

- LocalAreaPanel, WildsMapPanel, and RealmMapPanel ground rendering restructured into two passes matching the town optimization: pass 1 draws terrain/biome quads grouped by cached texture order (opaque final-color textures; flat fill only when the texture is missing), pass 2 draws outlines, sprites, water shimmer, lava flames, hazard tints/overlays, diagonals, and layer marks in painter order. Unwalkable darkening (local/wilds) and Qi-overlay brightness plus unwalkable shading (realm) moved into the quad tint as grey multiplies. Cell texture caches gained tint and grouped-order data built in ensureTextureCache.
- Unified movement on the transient TownWalkController: generated wilderness clicks now start a real-time glide (path via LocalAreaEngine::path) instead of executing a synchronous full WalkLocal; each committed cell is written back through a one-step WalkLocal command, preserving per-step clock minutes (2.0/2.5/3.0 by layer), encounter rolls, and attunement awards. The player marker interpolates between cells; walking cancels on area change. Authored-wilds glide speed floored at 0.12 s/cell (was 0.65/multiplier, near-instant at high multipliers).
- Authored-wilds committed cell persisted: GameState wildsPlayerX/Y/LocationId (schema v46, v45->v46 migration defaults), GameSession::setWildsPlayerCell writes on each commit, and WildsMapPanel::resetFor resumes at the saved cell for that location when walkable. Town movement already used this controller model.
- Verification: build succeeds, ctest 1/1 (6,305 checks; schema assertion updated to v46), UI smoke exit 0 (252 textures, town 296 draw commands unchanged). Wilderness draw-command counts are verified in-game via the F3 overlay (smoke screenshots cover town only).

## 219. Generated wilderness walking: authored-wilds model

- LocalAreaPanel now copies WildsMapPanel walking exactly: panel-local TownWalkController as source of truth, seeded in draw() from the persisted localPlayer cell (entrance fallback via setLocalPlayerCell) whenever the area key changes (area.id includes the layer, so cave/peak switches reseed); advance + commit moved from drawMap into draw() with the 0.12 s/cell speed floor; committed changes are detected against lastCommittedWalk_ with no active/arrival gating (the final-cell commit no longer depends on consumeArrival, and the per-frame overwrite of lastCommittedWalk_ from the session cell is gone).
- Clicks: authored screenToCell + walkable -> startWalkTo(session, target) (pathing from playerCell(), i.e. walk_.state().committed, so mid-glide re-clicks retarget correctly); the nearest-centre hoveredCell gate (18*zoom) and its per-cell hypot in pass 2 are removed, and the tooltip uses screenToCell like authored. WASD/arrows added (single-cell taps while not gliding, hovered and no text input), footer text updated. startWalkTo refuses new walks during a timed activity or a pending battle.
- Marker: authored interpolation from walk state (visualFrom/visualTo/stepProgress) through cellCenterWorld -> worldToScreen. The old generated marker used cellCenterWorld without worldToScreen (no origin/pan/zoom) and fell back to the session cell when idle — both removed; seeded single-cell walks keep the marker anchored at the player cell.
- Domain hook: GameSession::commitLocalWalkCell(x, y) (GameSessionWorld.cpp, declared next to setLocalPlayerCell) no-ops outside generated wilderness, rejects unwalkable cells with "That ground cannot be crossed.", otherwise sets localPlayerX/Y directly (no path recomputation, no dual-source divergence) and rolls the pre-existing per-cell encounter (0.012 cave / 0.008 else -> resolveTravelEncounter(currentTownId, 0.5): bandit/beast pulse combat incl. pending-battle queueing, or the five ambient events). The panel stops the glide at any cell returning a message (reseeding the controller to that cell, since cancel() would clear committed to {-1,-1}) and sets it as status. No per-step minutes or attunement anymore (authored parity); WalkLocal remains in the domain unused by the UI. Save schema unchanged (v46): localPlayerX/Y already persisted.
- Removed TEMP debug walk logging (TERRA_DEBUG_WALK prints and the arrival fix they accompanied are superseded by the authored structure).
- Tests: +4 checks in Tests.cpp (commit moves to a walkable cell with no clock advance when no encounter fires; impassable rejected unchanged; outside-area no-op). Build clean (serial preset), ctest 1/1 with 6,309 checks, UI smoke exit 0. In-game click/WASD glide and the rare encounter stop still need a manual pass (encounters remain ~0.016%/step ambient at base tier).

## 220. Pixel-art packs standardized (branch isometric-v3)

- tools/standardize_sprites.py: census/contact/import modes (Pillow). Slice packs in assets/sprites were identified tile-by-tile from numbered contact sheets (build/audit): Forest Tileset slices 53-72 are flat sand diamonds and 73-88 flat water (the rest are cubes/slopes, not ground); Cave TileSet is mostly cubes/waterfalls/stairs with flat slices 1-2, 93, 94, 100; isometric tileset tile_090-103 are dark cave flats, tile_104-114 light crystal flats, tile_086-089 deep crystal, tile_019-020 dirt-with-sprouts, tile_063 grey slab; Cave Decorations include gold/purple crystal clusters, rock piles, and mine entrances (Slice 36). Import normalizes: flat tiles alpha-cropped and resized to 64x32 NEAREST; sprites alpha-trimmed and padded to bottom-aligned squares (critters fitted to 64x64); icons alpha-trimmed into centered 64x64 (LANCZOS). Outputs land in assets/ui under the exact names pickers already request; visuals.json gains optional diamond/nearest flags (371 entries: 200 diamond, 222 nearest, 118 icons). Raw packs are git-ignored (/assets/sprites/); licensing/attribution in assets/ui/ATTRIBUTIONS.txt.
- Coverage: all 38 biome ids (data/biomes.json), 24 terrain kinds, and town grounds (grass x4, street/stone x3, dirt, water, plaza, wood) replaced. Direct sources where packs match (sand, water, cave dark, crystal, brown dirt, grey stone); exotic biomes/kinds (lava, snow, bone, cloud, ash, mushroom, blossom, magma, aurora...) are palette tints of neutral flats generated by the script's BIOME_TILES/TERRAIN_TILES tables, so a future biome without a table entry keeps its generated texture through the existing fallback chain. Sprites replaced: tree_pine (Forest Tree_1-3), tree_dead (death_Tree_2-3), tree_broadleaf (oak a/b), rock_cluster (rock-pile a-c), crystal_cluster (blue/purple + Cave Slice 17 gold), mushroom_cluster (brown/red), cave_mouth (Cave Slice 36 mine entrance + stone archway), peak_marker_a (stone pedestal; _b stays generated). BiomeLook spriteTextureName variant count for tree_broadleaf is now 2.
- Runtime diamond mode: Assets parses diamond/nearest, applies SDL_SCALEMODE_NEAREST for nearest entries, exposes diamond(name). Ground caches in LocalAreaPanel/WildsMapPanel/RealmMapPanel/TownMapPanel store the flag; diamond tiles draw with edge-midpoint UVs (top/right/bottom/left corners), respecting existing mirror flips. Town diamond tiles draw at white tint (final colors) instead of the near-white palette multiply; flat view keeps the palette fill under transparent corners. Unmapped textures (walls, roofs, farm soil, overlays, paper, peak_marker_b) keep generated art and full-rect UVs.
- Icons: visuals::itemIconName (exact matches: iron/wooden sword, storage ring, anvil for smith_hammer, ores, healing/qi pills; then category pools for weapon/bow/armor/pill/manuals/cauldron/treasure/ore-materials; "" otherwise) used in InventoryScreen pack rows (24px, assets plumbed through ImGuiSDLApp) and WorldScreen loot panel pile+pack columns (20px; currency uses icon_coin_pouch). Animated-pack sheets (512x256) are not imported; only 128x128 statics, trimmed to 64x64.
- Critters: boar SE idle frame, wolf idle sheet top-left 64px frame, stag SE idle strip first 64px frame standardized to sprite_critter_* (64x64) and drawn as 2 deterministic ambient wildlife per generated area (visitorCell hash) and authored location (freeCells hash), footed like props.
- Verification: script import idempotent after slug fixes (340 textures; stale _128x128 slug entries pruned in update_manifest); build clean (one transient OneDrive header retry), ctest 1/1 (6,309 checks, domain unchanged), UI smoke exit 0 with '[assets] loaded 373 textures'; town smoke screenshot shows tessellated pixel ground diamonds with no gaps and generated roofs/walls intact. Wilderness/atlas/inventory visuals need a manual in-game pass (smoke covers town only). Warning: tools/generate_textures.ps1 regenerates the painted set over the same filenames; re-run the import after any generator run.

## 221. Place layout engine phase 1: generated towns, NPC anchors, click-to-talk (isometric-v3)

- Implemented terra-place-layout-engine-plan-v2.md phase 1 (towns only; forest/ruins/cave strategies are later phases). New systems: PlaceLayout (GridPoint moved from TownMapEngine.h and re-exported; LayoutGrid/flags, stableSeed FNV+splitmix, shuffleIndices, rectCellGap/rectInside, distanceField, bestRectPosition exhaustive argmin, minimumSpanningTree Prim with (weight,parent,index) ties, carvePath heading-state A* with road20/filler30/bend5 integer costs and E,S,W,N expansion, valueNoiseField lattice-4 smoothstep, reachableMask) and PlacePopulation (NpcAnchor/NpcSlot, bindNpcSlots: sorted unique ids, preferred anchor, seeded hash walk over free capacity, spiral fan-out over anchor-reachable walkable cells avoiding the player cell).
- TownLayoutEngine::generate per plan section 2.4: classification (shrine-by-id special, farm, residence, else major), per-building seeded footprints (halls/arena 4-5x3, majors 3x2, residences 2x2-3x2, farm 4x2, shrine 3x2), tier size ladders (village 22x15.., small 26x18.., cities 30x22..34x24) chosen by inflated target area, plaza (3x2/3x3/5x3 jittered center) + baseline E/W gates at plaza row plus up to 2 sector-deduped travel-neighbor gates (max 4, neighbors sorted by id for determinism), primary A* roads plaza->gates, specials then majors (area-desc placement order, shuffled within equal area) placed by exhaustive scoring (plaza band [2..7] penalty x25, road frontage x1, seeded jitter, gap>=2 and margin>=2 first, relax ladder), MST connector roads over plaza mouths+gates+one canonical door node per major, loop edges (budget by tier, >=2 fresh cells, scratch-grid trials), residences fronting roads (frontage x6, outer bias, border pull), farm edge placement + garden row away from plaza, value-noise filler (verdant garden>0.55 else dirt; arid >0.78; profile from optional layoutBiome family earth/volcanic/blight), then validate-and-repair: street-adjacent orthogonal door per building and plaza reachability of gates+doors via bounded A* repair loops. Any attempt failure advances size/gap ladder; final failure applies the exact legacy grid-lot layout and logs [town-layout] fallback to stderr. No shipped town falls back (test-asserted).
- Registry integration: layoutBiome parsed from towns.json (unknown id throws via fillerProfileFor validation); layout block builds TownLayoutContext from the local towns/biomes vectors + townTiers_ member (no half-loaded registry access); explicit-map path retained but town_maps.json is now an empty maps list (Green River per-building open/close hours migrated into towns.json, parser gained openHour/closeHour/exteriorKind fields); shared gates/plaza stamping runs only for explicit/fallback towns; footprint stamping + canonical doorApproach safety checks retained for all towns.
- Doors/spawn/clamp: TownMapEngine::buildingDoorCells (south midpoint outward within footprint x-range, east/west mids, north mids, remaining orthogonal perimeter; never diagonal corners), isDoorCell, townSpawnCell (plaza-adjacent street south-first), nearestWalkableCell (expanding Chebyshev rings). GameSession::beginNewGame spawns the current town at the spawn cell; EnterBuilding adjacency uses isDoorCell; load() and enterTownRegion() call clampTownPlayerPosition (skips indoor, no-op when walkable, otherwise nearest walkable) - SaveManager untouched so the raw round-trip test still passes. updateNpcLocations wander roll uses stableSeed instead of std::hash.
- NPC population + click-to-talk: TownLayoutEngine::buildNpcAnchors (door cap2 per building via canonical approach, plaza cells, plaza-adjacent street overflow, gates). TownMapPanel builds a LayoutGrid from map kinds, binds alive settlement NPCs (preferred = door of currentLocationId building, else home door, else hash) with the player cell avoided, keeps tween/fan-out drawing, and records screen-space hit candidates. New header-only NpcMarkerHit.h (nearest center within radius, frontmost wins ties) shared by town/wilds/local panels: hover ring + hand cursor + 'Click to talk' tooltip, click consumes and sets an openNpcId out-param (wilds/local transfer via pendingOpenNpcId_ member set by both map clicks and new SmallButton visitor rows in their inspectors). WorldScreen::openNpcConversation is the single modal entry (validates alive, resets transcript/confirm on switch); the three duplicated modal-open blocks now call it; panels write only the out-param and WorldScreen opens in the same frame. TownMapPanel dirt kind: ground_dirt texture pick + kDirt tint. Footer hints updated on all three panels.
- Tuning after first ASCII review: size ladders +2, target area uses (w+2)(h+2) inflation, margin 2 on first placement tier, majors band weight 25, house frontage weight 6 + border pull - layouts went from border-sprawled dense blocks to central clusters with visible road spines; Green River smoke screenshot confirms tessellated pixel ground, plaza-centered majors, spawn near plaza.
- Tests: gate contract rewritten (actual gate cells, 2-4, boundary, plaza exists, dirt present, known kinds, spawn walkable, door approach orthogonal-not-diagonal), per-town generated-layout determinism (generate twice on copies) + no-fallback + filler-profile resolution, ASCII dumps of all four towns in the test log, PlacePopulation slot checks (preferred door honored, walkable, off-player, deterministic), walk-test spawn walkable check, load-clamp test with a deliberately stranded save position (position restored on the shared session afterwards). 10,159 checks pass (growth mostly per-cell checks on larger maps), UI smoke exit 0, no [town-layout] fallback lines in the test output.

## 222. Town polish: flat tiles, spacing, speed, populace, beasts (isometric-v3)

- Flat tiles: tools/standardize_sprites.py make_tile_flat paints every ground-class texture (200: ground_*, terrain_* x24, biome_* x38) as a flat 64x32 diamond - tinted solid base, seeded speckle, keyword motifs (grass blades, water ripples, pebbles, wood seams, crystal sparkles), no rims/side faces; manifest unchanged in shape (diamond+nearest). Root cause was make_tile squeezing cliff/pool slice bboxes (with side faces) into 64x32 and panel UV mirroring flipping the edges. Also fixed sprite_critter_stag crop (32px frames, was two frames in 64px) and added sprite_critter_badger (42px frames) plus tinted variants ironhide_boar/stormwolf/spirit_stag/crag_badger via tint support in make_sprite. ATTRIBUTIONS.txt updated (packs now supply sprites/icons only). Loader: 378 textures.
- Spacing: TownLayoutEngine gap tiers redefined - attempts are (size ladder x gap3) then (gap2), never touching; tryPlace no longer relaxes per-building (removed the {gapTier,1} loop); margin 3 at gap3 / 2 at gap2; majors band widened to [3..10]; ladders enlarged (village ..34x24 with extra rungs added after gap-3 packing still failed at 30x22 for Green/Cloudstep, small ..36x26, cities ..40x28); targetArea uses (w+3)(h+3). Shipped layouts all succeed at gap3 (two empty cells between any footprints - test-asserted pairwise). Verdant garden threshold lowered 0.55->0.45 after screenshot review (dirt-heavy).
- Speed: BalanceConfig townSpace.minutesPerCell int->double (read() parse, >0.0 validation); balance.json 0.5 and maxWalkSpeedMultiplier 2.5 -> 0.5 s/cell base (was 1.0). TownMapPanel ETAs use max(0.1, minutesPerCell). Walk test steps by computed secondsPerCell instead of hardcoded 1.0s.
- Residences: +4 per town in data/towns.json (Green 8, Cloudstep 7, Stonebridge 7, Azure 9; ids/names per existing patterns, inserted textually to preserve file formatting).
- Populace: data/populace.json (name pools, 8 roles with workplaces/hours/leisure/wealth/loot/org policy/combat template/dialogue, tier count defaults, per-town count/org overrides) parsed + validated in GameDataRegistry (unique roles, known orgs/loot/services, sane numbers; required file). systems::PopulaceEngine generates deterministic rosters (unique names vs authored roster, homes round-robin over shuffled residences, workplaces by service preference seeded pick, org auto-resolution over HQ/branch orgs in town) and pure hour schedules (work->workplace, 18-22 leisure venue/plaza, else home) with preferredAnchorId for bindNpcSlots. GameSession::backgroundNpcs/findBackgroundNpc (bg:<town>:<n>, tombstone-filtered at 7 days) in GameSessionWorld; materializeBackgroundOpponent (seeded CharacterGenerator + tier scale + style experience) and applyBackgroundNpcAttackOutcome (win: tombstone, +12 notoriety, loot table pile or wealth purse, -5 favor to alive org members, chronicle; lose: injury + 10% gold) in GameSession.cpp; AttackNpc routes bg: ids with activity/pending guards; resolvePendingBattle gains background_npc branch. PendingBattle gained transient actorId/placeId.
- Beasts: animals gained optional sprite/tint/description parsing; new species badger + crag_badger across animals/enemies/loot_tables (valid items/techniques), sprite assignments for deer/boar/wolf/ironhide_boar/spirit_stag/stormwolf. systems::WildlifeEngine::generate (pure, LayoutGrid-based): weighted species picks, 1-2 packs, 1-4 entities, leader+pack-nearby placement on reachable cells >=3 from entrance avoiding Prop/Anchor cells. GameSession::generateWildBeasts/wildBeastsAt/findWildBeast (GameSessionWorld): authored eligibility by location kind+ambientQi, generated by biome family->habitat map (caves spawn none), tombstone filter at 3 days. Panels replace decorative critter loops with real entities (hover tooltip kind/tier, gold ring, hand cursor, click consumes), inspector Wildlife sections list beasts as buttons. Beast modal (drawBeastDetail) + attack via AttackNpc beast: routing (aggression-scaled profile enemy, wild_beast pending kind) with win loot/fame/bounty/tombstone and lose injury in applyWildBeastAttackOutcome.
- Actor dispatch: panels' openNpcId out-param now carries prefixed actor ids (bg:/beast:/real); WorldScreen::openActor dispatches to openNpcConversation / drawBackgroundNpcDetail / drawBeastDetail (single modal at a time, same-frame opening after panel draw). Background NPCs render in town markers (muted blue-grey, cached slots per town/hour/player via TownMapPanel::ensurePopulationCache, visually::figure) and in People panel + interior People-here lists (schedule-filtered, Speak buttons). TownMapPanel dirt kind texture/tint landed in the previous round.
- Save v47: GameState backgroundNpcDead + wildBeastKills nested tombstone maps; SaveManager SchemaVersion 47 with migrateV46ToV47 (empty defaults), nested serialization both ways; round-trip test extended with tombstone entries. Schema assert updated 46->47.
- Tests: pairwise gap>=3 + residences>=7 + ladder sizes per town, minutesPerCell==0.5, populace roster determinism/uniqueness/homes/workplaces for all towns, actor attack tests (bg + beast auto-resolved, outcome-vs-tombstone consistency either way), spawn-walkable, ASCII dumps refreshed in log. 14,833 checks pass, UI smoke exit 0, town screenshot shows flat tiles, airy spacing (34x24 Green River), plaza spawn. Manual QA still needed for click-to-talk/attack modals and wilds/local beast rendering (smoke covers town only) and F3 draw-command check.

## 223. Fix: final-round duel damage and auto-bout damage now persist

- Bug: fighting a wild beast (manual duel) left the player at full health afterwards. SparringScreen::finishExchange returned on bout end without calling restoreAfterRound, so the final round'\''s injury/anatomy sync (InjuryEngine::syncFromCombat) and armor durability never reached the persistent character; wounds from earlier rounds had synced but the killing-round damage vanished. Fixed by calling restoreAfterRound before awardStyleXp/resolvePendingBattle on bout end (also fixes practice sparring).
- Same class of bug in GameSession::runAutoBout: it persisted stamina/action-locks but never synced injuries/integrity, so every auto-resolved fight (travel encounters, hunts, beast/background attacks) was injury-free on a win. Now syncs from the player combatant after the bout loop (light scratches still heal fully per syncFromCombat thresholds; deep wounds create persistent injuries).
- Regression test: brute-force auto-bout (8x attributes) must leave injuries or anatomy integrity loss on the persistent character. All 14,827 checks pass, UI smoke exit 0.

## 224. Anatomy physical health v4 (isometric-v3)

- Anatomy core: AnatomyNodeState gained vitality/strengthOutput/dexterityOutput/healthTraining/dismembered (core/Anatomy.h vitality table: heart 2.0, head/lungs/lower 1.0, torso 0.5, central/meridians 0.25, arms 0.1, legs 0.15, tail 0.05, wings/horns 0.1, soul 0). Generation seeds outputs from rolled globals at max integrity 50/part. AnatomyState::physicalHealthFraction = clamp(1 - sum(loss_i*vitality_i)) over physical nodes; presentationAttribute gives presentation means (strength/dex = mean outputs, constitution = mean max/5, stamina = mean (str+dex)/2) and core::effectiveAttributeValue returns them for physical ids. New systems/AnatomyOutput: condition curve, weightedOutput (Character + Combatant overloads, empty-anatomy and zero-output fallbacks to stored globals, needs-fatigue factor), meanCombatantOutput, combatantPhysicalFraction, recomputePartMaxima (50*(1+healthTraining*0.004), condition-preserving, dismembered flags), awardPhysicalXp (explicit shares normalized over present parts else even split, method global+part multipliers, constitution/stamina XP to healthTraining, refresh presentation), awardPhysicalValue (constitution points via health pool; stamina points direct to outputs to avoid breakthrough double-dip), default profiles lockpickDexterityWeights (arms-dominant), carryStrengthWeights, stealthDexterityWeights.
- Combat: CombatEngine physical HP recomputed from the additive vitality formula (old critical-product x body-average removed); 0-HP parts marked dismembered and excluded from valid targets, destroyed requested targets redirect deterministically, torso spillover skips destroyed organs; flat +attacker.strength removed from incomingPhysical/resolveAttack/attack-vs-defense (skill damage now carries weighted output), evade/parry/targeted-hit/stagger ratios use mean part outputs. TechniqueProgressionEngine::combatSkill applies additive weighted output (shares normalized/5) to physical damage/defense only (soul untouched), keeps usability gates (combatAnatomyNodes + weighted-node gate), no anatomyCondition multiplier. EquipmentEngine: effectiveWeaponPhysical applies the weapon-profile weighted factor (sword/spear/bow/dagger/heavy by style+name), soul weapon removes condition+scaling duplication, applyWeapon no longer mins anatomyCondition. Live sync: auto-bout syncs owner anatomy from combatants each round; sparring syncs duel opponent owner on reset and per round (practice trainers untouched).
- DerivedStats: maximumPhysicalHp no longer scaled by anatomy efficiency or physicalHp node effects (adapter scale for physical%); bodyDefense uses torso/arms/legs condition instead of efficiency fold; movementSpeed gains a legs-condition factor; makeCombatant fills vitality/output/dismembered maps (incl. synthetic fallback anatomy). anatomy.json physicalHp effect keys stripped; balance injury threshold 0.5 -> 0.95 so sub-95% damage persists as injury (syncFromCombat marks/clears dismemberment; healing clears it).
- XP/methods/consumers: CultivationEngine::trainAttribute gained a shares overload routing physical channels to awardPhysicalXp; AttributeProgressionEngine passes technique bodyXpShares (train + combat credit) and activity shares (trainRates new param; ActivityEngine passes activity shares); breakthrough major scaling scales part outputs/health once and gains distribute via awardPhysicalValue. MethodDefinition gained gainMultipliers (globalAttributes/bodyParts/soulParts validated vs attributes/anatomy nodes, finite positive) parsed from data/methods.json (stone_body torso, azure_breath lungs, moonlit_script central_dantian+soul_sea, void_step legs, etc.) and applied inside awardPhysicalXp. Consumers migrated: InfiltrationEngine door force (carry profile), silent lock (lockpick dex), concealment (stealth dex); BodySpeed (legs-led dex + carry strength); ActivityEngine jobEfficiency (weighted by governing physical attribute); IntentReadEngine (stealth dex + mean target output); NeedsEngine endurance gains a physical-fraction factor. Unmigrated readers still get presentation means via effectiveAttributeValue.
- Data: techniques.json gained strength/dexterity weights+shares+bodyXpShares for all 31 techniques (style-based profiles; push_ups torso-dominant xp shares) plus new running (0.8) and flying (0.45) movement techniques; activities.json gained bodyXpShares on 23 physical activities; methods.json gained gainMultipliers.
- Travel: Character.selectedTravelSkillId + TransitState.travelSkillId persisted; ensureTravelSkills auto-learns running (and flying with healthy wings) at new game/load and defaults selection to running; setSelectedTravelSkill validates learned/capable/wing-health; movementTravelFactor honors the selection first (legs condition taxes running, wings condition gates/taxes flight, mastery boost as before), falls back to best movement art, and returns 1.0 under a mount (mount override, no leg bypass); movementTravelDivineSenseCost honors the selection; startTransit records the skill. Character sheet shows anatomy-derived Physical HP, a travel-mode selector with live factor, and an anatomy tab with outputs/dismembered status. Sparring log lines now report raw applied physical/soul damage from CombatResults instead of HP-pool deltas.
- Save v48: SchemaVersion 47->48; anatomy node fields + selectedTravelSkillId + transit travelSkillId serialized; migrateV47ToV48 defaults only (old saves load with zero outputs falling back to stored globals) - practical reading of the plan'\''s "new save scheme" decision given the existing version-chain tests.
- Tests updated to the part model: breakthrough major/minor gains land on parts (method-tied ledger no longer receives physical gains), training/combat/activity XP asserted on part outputs/health training, equipment requirements via part outputs, weapon scaling via weighted output inequalities, torso spillover at 30% of 50hp, critical-organ lethality at 50% (vitality 2.0), arm-condition weapon/technique scaling as inequalities with healthy baselines, endurance via healthTraining, travel expectations via session factors, movement-art test selects cloud_stride explicitly. 14,819 checks pass. Deferred per plan: multiplicative S*D legendary skills (noted in change_log and architecture spec addendum), soul-node phase.

## 225. Bugfixes: permanent dismemberment, momentum reset, indoor atlas trap

- Dismembered parts are now permanently lost: InjuryEngine::syncFromCombat skips already-dismembered nodes (integrity pinned at 0, no resurrecting resets) and advanceHours healing no longer restores integrity or clears the flag for dismembered nodes (the wound record still expires). Dismembered parts produce zero output everywhere: partStrengthOutput/partDexterityOutput return 0, presentation means count them as zero (not skipped), weightedOutput contributions are 0 (condition already 0, now explicit), meanCombatantOutput zeroes them in the numerator, and awardPhysicalXp excludes dismembered parts from share normalization so XP no longer feeds dead limbs. Recompute maxima preserves their 0 condition.
- Combat momentum: onAttackLanded now resets the attacker'\''s momentum to zero instead of decay-minus-gain (defender loss and defense gains unchanged). Existing momentum test updated (2.0 -> 0.0 after a landed hit).
- Indoor atlas trap fixed two ways: (1) WalkWorld and EnterWorldCell now implicitly leave the current building via the shared GameSession::leaveBuildingInternal() helper (same confronted-alarm handling and street-step outcome as LeaveBuilding, which now delegates to it) instead of rejecting with "Leave the building first" - atlas navigation from indoors steps out and proceeds, preserving the wilderness implicit-leave pattern. (2) The scene toolbar shows a Building button whenever indoors, so the interior view (and its Leave button/shop services) is always reachable again even after switching to the atlas. Regression test: WalkWorld from indoors in the town-walk test session clears currentBuildingId and succeeds.
- Verification: 14,825 checks pass (new dismemberment permanence/output checks + implicit-leave check), UI smoke exit 0.

## 226. Unified living wilderness, anatomy senses/Soul Sea, and Parry/Evade (save v49)

- **Unified procedural wilderness:** `systems::WildernessEngine` now generates both authored wilds locations and town-attached regional cells (surface/cave/peak) from one deterministic area-identity seed. Surface maps are 64x48, cave/peak maps 48x32, with reachable entrances, deterministic resource/lair placement, stable resource IDs `hash(areaId, cell, itemId)`, and cached terrain by area/layer identity so frames do not regenerate maps. `WildsMapEngine` and `LocalAreaEngine` are adapters over the shared generator, so authored wilds and generated local wilderness share population and interaction rules.
- **Wilderness director:** `systems::WildernessDirector` computes bandit/beast/traveller/resource populations from seed/day/time, ambient Qi, town events (festivals/beast sightings/shortages), suppression, and sparse persisted state (`GameState.wildernessDirectors`). Kills and lair clears change future populations monotonically; pressures relax toward baseline over days; cleared lairs and harvest timestamps persist. Actors are transient deterministic placements and are never saved. Local/wilds random per-step encounter rolls were replaced by hostile actor proximity encounters (`wild_bandit`, `wild_lair` pending-battle routes).
- **Hidden resources and Divine Sense:** hidden resource nodes are absent from draw/hit/click interaction until revealed by the new exploration technique `divine_sense_scan`, which spends the existing Divine Sense pool using radius/power/difficulty falloff and rejects insufficient pool. Reveal state is runtime-only and clears on leaving/re-entering; future `soul` reveal channel is reserved. Harvests use stable IDs with persisted timestamps/regrowth; lair clears notify the posting town's bandit bounty board without forging beast bounties.
- **Senses and Soul Sea anatomy:** anatomy definitions parse data-driven `baseHealth`, `healthGrowthRate`, `secondary`, `dismemberable`, `protectedBy`, and spill metadata. Head is a 40-health skull; Eyes/Ears are 5-health secondary protected children with slower growth and reduced health-training gains. Head carries `visualOutput`/`auditoryOutput`; Soul Sea carries `soulOutput` trained through the shared XP router and method `soulParts` multipliers. Effective visual/auditory perception gates by Head plus matching Eyes/Ears condition; destroyed sensory parts zero only their channel. Major breakthroughs scale sensory/Soul Sea outputs once. Secondary nodes are excluded from physical HP and presentation means.
- **Targeting/spill fixes:** regions (`torso`, `head`) remain aimable at zero health and use a generic post-hit spill helper (`torso -> heart/lungs` 15%-60%; `head -> eyes/ears` 5%-40%), guaranteed below a configured threshold and interpolated from post-hit parent condition. Destroyed/dismembered children are skipped. Dismemberment is limb/appendage-only; non-limb zero-health parts use `destroyed`. Zero-health torso Do Nothing/defense no longer early-rejects with `Invalid target`. Protected-child exposure is generalized through `protectedBy`.
- **Parry/Evade contests:** added `physicalParry`, `soulParry`, `physicalEvade`, `soulEvade`, explicit `defenseKind` (`guard`/`parry`/`evade`), reaction channel shares, and `soulWeights`. Physical Evade uses attacker speed pressure; physical Parry blends speed and impact; soul reactions use attacker Soul Sea output pressure rather than derived `soulDefense`. One logistic rating-vs-pressure contest drives all four channels with configured floors/caps/k. Hybrid attacks resolve physical/soul components independently with a single momentum settle. Untrained fallback is a weak fixed pseudo-rating; soul components have no untrained fallback. Guard techniques cannot be used as Parry/Evade and vice versa; targeted hit chance and damage/defense formulas are unchanged.
- **Content, AI, and UI:** added `basic_parry`, `basic_evade`, `soul_ward`, `spirit_step`, and exploration `divine_sense_scan`. Basic Parry/Evade are learnable from village experts/manuals (not auto-granted) and added to enemy templates. Auto-bout AI selects learned matching Parry/Evade techniques (else weak fallback) by comparing component pressures; guest guard selection excludes reaction-only techniques. Sparring/Debug Phase 2 show selected reaction name, rating vs pressure, and chance per component; learned reaction use credits the existing `awardCombatTechnique` XP hook once per exchange via `defenseApplied`.
- **Save schema v49:** persists `wildernessDirectors` (pressures, cleared lairs, sparse harvest timestamps) plus anatomy/sensory/soul/reaction fields. v48 migration moves Head condition fraction onto the 40-health pool, adds alive 5-health Eyes/Ears, converts old non-limb dismembered marks to `destroyed`, keeps limb dismemberment, defaults sensory/Soul Sea outputs to baseline, and starts with empty director state. Runtime reveals and transient actors are never saved. `GameSession::load` clamps out-of-bounds saved wilds/local positions to reachable walkable cells.
- **Ground seam fix:** removed all-cell dark outline passes from wilds/local ground; Town/Wilds/Local diamond tiles share opaque-region UV insets via `src/ui/GroundTileUv.h` with mirror-safe swapping and nearest filtering. Hover/selection/path/boundary outlines, texture grouping, and panel caches remain.
- **Tests and golden parity:** added `tests/technique_golden.json` literal parity fixture for all pre-existing techniques (combatSkill fields identical; new reaction fields zero), plus anatomy senses/perception, Soul Sea/method multipliers, spill/head/torso/dismemberment, Parry/Evade ratings/contests/fallback/AI/hybrid/XP gating, unified wilderness determinism/population monotonicity/stable nodes/regrowth/Divine Sense/reveal reset/bandit/lair/bounty/activity cutover, and v49 persistence/clamping/v48 migration checks. `tests/Tests.cpp` builds with `/bigobj`.

## 227. Campfire processing, Qi food, and living wilderness interactions (save v50)

- **Wilderness motion and camera:** new runtime-only `systems::WildernessMotion` gives visitors, beasts, bandits, and travellers deterministic seeded roaming on reachable walkable cells with no per-frame pathfinding or terrain regeneration; defeated actors drop out. Local/wilds panels advance the layer, draw movers at interpolated positions, and follow the interpolated player at a playable zoom. Middle-drag enters free-look; starting a walk or using WASD re-centres follow mode. Motion state is never serialized.
- **Sparring navigation lock:** an unresolved sparring bout locks navigation/exit paths (left-rail screen buttons, Save/Main Menu, Sparring Return to World/Main Menu, local/wilds exits, layer changes, building exits, travel, teleport formations, fire/camp actions) until the bout resolves and the lock clears.
- **Mushrooms, flowers, and shoreline fishing:** Flower terrain maps to local/wilds Flower cells using `terrain_flower_a/b/c`; Mushroom terrain maps to real Mushroom cells using `terrain_mushroom_a/b/c`/`mushroom_cluster` sprites. Every reachable walkable Mushroom cell gets a gatherable `mushroom` node with stable `resourceNodeId(areaId,x,y,"mushroom")`; prop sprites skip terrain-owned cells to avoid double drawing. Shoreline fishing is available beside any orthogonally adjacent water tile; `fishAtWater` reuses the shared gather yield pipeline (weather, depletion, tool, attunement, loot pile, 2-hour clock). Removed the town-map yellow hover/walk route line while keeping pathfinding ETA tooltips.
- **Fire processing:** every item carries a fire profile (material, Qi flag, safe `[lower, upper]` minutes, result item). Below lower returns the raw item, the inclusive safe window transforms it, above upper destroys it into one of four stackable scraps (`organic_scraps`, `metallic_scraps`, `qi_organic_scraps`, `qi_metallic_scraps`). `systems::FireSystem` resolves batches deterministically in absolute world minutes: automatic pull at chosen time classifies with planned duration, while manual early removal classifies actual elapsed time. A **Tend <fire>** toolbar button appears near any lit campfire or fixed building hearth and opens `FirePanel` on demand; `Make camp` requires a tinderbox and lights a persistent campfire. Fires, active batches, and ready results survive area changes, saves, loads, and world time.
- **Qi food and meat balance:** retired simple one-ingredient cooking recipes in favor of fire profiles; composite recipes remain and require a nearby lit fire or ready kitchen. Raw meats roast into normal or Qi-infused cooked results (including Roasted Chicken/Goat/Pork/Beef/Turtle/Snake/Duck, Qi-Roasted Spirit Stag/Spirit Carp, and refined iron/copper/starforged ingots); over-burning Qi goods yields Qi-tainted scraps. Normal cooked meat grants a small physical XP pool. Qi cooked meat restores a capped percentage of maximum Qi and grants larger strength/dexterity/constitution XP through the existing physical progression path with empty shares, spread evenly across present primary physical nodes (secondary/soul/incapacitated excluded). Higher-tier beast meat gives stronger benefits. Special food effects require meaningful hunger reduction (`food.nourishingHungerThreshold`); `food` balance validation caps cooked-meat benefit at 25% of the same-tier pill reference. Inventory shows food/fire details and an Eat action for carried food.
- **Save schema v50:** persists `fires` (id, area key, kind, coordinates, lit flag, batches with absolute placement time, duration, resolved flag, result id, quantity). v49->v50 migration adds an empty fire list. Loaded sessions resolve due batches immediately against absolute world time.
- **Tests:** fire profile thresholds, scraps, Qi refinement, retired/composite recipes, pill benefit caps, automatic/early/overburn resolution, v50 persistence and v49 migration, hunger-gated Qi/XP food effects with even primary-node distribution, sparring navigation locks, deterministic wilderness roaming, Flower/Mushroom mapping and gatherable mushroom nodes, and shoreline fishing availability/yield/time.

## 228. Attack proximity, offensive momentum, and River Meadows rivers

- **Attack range and walk-to-attack:** every attackable actor now requires Manhattan distance 1 before a blow/battle starts: named town NPCs, background town NPCs, wild/local beasts and animals, and wilderness bandits/actors through direct combat entry points. Town marker positions and attack checks share cached `GameSession::townNpcSlots`; wilderness checks use the actor live grid cell (motion cell when present, generated cell otherwise). Pressing Attack out of range starts a normal walk to the nearest reachable walkable adjacent cell (town `TownWalkController`, or local/wilds panel walk controller via transient session approach queue), starting the fight only on arrival. Manual movement/WASD/ground clicks, rerouting, entering buildings, area changes, activities, and other commands cancel queued approaches; if the target moves/disappears before arrival, the session re-checks range and re-approaches or reports the target gone.
- **Offensive momentum:** misses and fully defended/negated blows now grant the attacker `momentumAttackerGain` (0.5) and grant the defender no momentum; defender still gains poise (`consecutiveDefenses`). Applies across basic attacks, technique-vs-defense, defensive skills, Quick Defense, and Parry/Evade/basic reactions whenever zero damage gets through. Defender momentum on misses unchanged; landed hits still reset attacker momentum to zero and subtract `momentumDefenseLoss` from defender; partial defense with chip damage keeps defender momentum reward. Messages and tests reflect attacker momentum building on misses/full defenses.
- **River Meadows rivers:** `BiomeDefinition` supports optional `river` flag (enabled for `river_meadow` in `data/biomes.json`). Unified `WildernessEngine` deterministically carves a continuous meandering 3-4-cell-wide `Water` corridor from top to bottom of River Meadows surface maps before trails, then adds a mid-map cross-map causeway so both banks remain reachable. Applies to authored River Meadows locations and generated regional/local River Meadows cells; `LocalAreaEngine` converts water to `LocalCellKind::Water` for shoreline fishing.
- **Tests:** shared town NPC cells, distance checks and no-mutation-before-arrival, town/background/local-beast/wilds-beast walk-to-attack and cancellation, bandit proximity gating, attacker momentum across all failed-defense paths plus defender poise/preservation, and River Meadows river generation/edge-to-edge water/reachable banks/local water conversion/riverbank fishing.

## 229. Gold coin inventory item, Master Mode gold grant, and building popup dismissal

- **Gold coins as an item:** added authored `gold_coin` (`Gold Coin`, category `currency`, stack limit 1,000,000,000, weight 0, value 1 gold, not merchant stock). `core::credit`/`core::pay`/`setGoldCoins` plus new `syncGoldCoinsToInventory`/`syncGoldCoinsFromInventory` keep `Character::goldCoins` and the stackable item in lockstep. `GameSession::execute` reconciles before/after commands; direct gold mutations route through economy helpers; `SaveManager::load` materializes the stack for legacy saves without a schema bump. Dropping coins creates currency loot, taking restores the stack, gifts/storage/AddItem/RemoveItem update both, and fire/stall/merchant-sale paths reject coins as trade or fuel; NPC loot piles and inheritance skip coin stacks so gold never duplicates.
- **Master Mode gold grant:** Master editor has a **Gold coins** section with current gold/carried coin count, amount input, **Grant gold**, quick **Grant 1,000 gold** / **Grant 100,000 gold**, **Set 1,000,000 gold**, and **Clear gold**. Generic item-list `Add xN`/`Add N of each filtered` grant editable amounts without carry-weight limits and route `gold_coin` through economy helpers; the fully realized cultivator preset creates a 100,000,000-coin stack.
- **Building action popup:** pressing **Walk to door** or **Enter** in the town building action popup calls `ImGui::CloseCurrentPopup()` so the popup dismisses immediately.
- **Tests:** catalog, credit/pay synchronization, Master-grant stack, AddItem/RemoveItem/drop/take loot, merchant rejection, save/load, and legacy-save materialization.

## 230. Attack Through incoming hit and stagger normalization fixes

- **Attack Through:** choosing Attack Through in Phase 2 no longer passes synthetic `Endure` to the faster fighter's pending strike. Incoming hit resolves as a normal unanswered attack (`resolveAttack`), preserving attacker momentum/element scaling while passive body/soul defense and armor apply; removes extra basic-defense mitigation and the `mitigated` zero-damage readout.
- **Sparring trainer normalization:** `SparringScreen::reset` normalizes trainer anatomy strength/dexterity output maps along with scalar stats through new `setCombatantMeanOutput` / `ensureCombatantMeanOutputAtLeast` helpers in `AnatomyOutput`, because stagger, parry, evade, and Quick Defense ratios use `meanCombatantOutput`. Debug Combat Sandbox strength/dexterity edits rescale the same maps so previews match visible stats.
- **Tests:** full stagger on unnormalized outputs, normalized mean output avoiding full stagger with scaled damage, Debug stat edits resyncing anatomy outputs, and unanswered Attack Through hits retaining normal momentum scaling.

## 231. Sparring exit crash and verbose combat log improvements

- **Return to World crash fixed:** `SparringScreen::draw` drew Return to World/Main Menu inside `BeginDisabled(session.sparringBoutActive())` with click branches calling `ImGui::End()` and returning before `EndDisabled()`. At bout end buttons became clickable and selecting either left the disabled stack unbalanced (`Missing EndDisabled()` assertion in `Sparring Grounds`). Draw path now captures clicks/hover flags, always calls `EndDisabled()` before navigation return, then clears setup and changes screens.
- **Verbose combat log toggle:** the **Verbose combat log** checkbox is available in normal mode too, shown in Sparring for every character alongside global Settings and Debug Combat Sandbox toggles; the World pending-battle prompt now exposes it next to **Auto-resolve all fights**. `GameState::verboseCombatLog` was already persisted/loaded (schema remains compatible).
- **Structured verbose detail:** `CombatEngine` emits multi-line section blocks instead of a single `VERBOSE ...` line. Attack/attack-vs-defense show attacker outputs, base damage, action scale, momentum multiplier, momentum/flip streak, elemental resistance, defense source breakdown (body, armor, poise, technique), target resolution, pre-armor damage, armor reduction/caps/absorbed/durability, applied damage, remaining node condition, spillover, and momentum/poise before/after. Coverage spans Parry/Evade contests (rating, pressure, chance, component rolls, damage fraction), Endure/Defend basic defense, failed defensive/Quick Defense fallbacks, Quick Defense Dexterity checks/effectiveness, defensive skills, and flee catch speed/critical math.
- **Log formatting:** verbose blocks are buffered during an exchange and emitted after the normal three-line summary, followed by a compact **State After Exchange** block (HP, stamina, Qi, momentum, poise, armor durability). Verbose headings/indented body lines share a `CombatWidgets` renderer used by Sparring (live and ended bout logs) and Debug Combat; flee prompts/catches log verbose blocks too; log trimming widened.
- **Tests:** deterministic checks for multi-line attack, attack-vs-defense, Parry, Endure, Quick Defense success/failure, and flee catch/uncatchable detail blocks including key calculation fields and fallback explanations.

## 232. Per-node defense, live Meridian channel, armor coverage, and save v51

- **Per-node defense:** combat defense now resolves against the targeted anatomy node instead of a whole-body scalar. Each node pool uses node health-derived Constitution (`maximumIntegrity / 5`), node Strength output/fallback, persisted `defenseAllocation` (independent fractions not required to sum to 100%; defaults include torso 75%, legs 60%, arms 50%, head 20%, plus node-specific values), and live node condition. Race/subrace definitions override weak spots in `data/races.json` (beastfolk, foxkin, ash demon, cloud crane). Wounds lower node defense immediately and healing restores it. Global `DerivedStats.bodyDefense`/`soulDefense` remain summary averages for sheets/perception; old global weighted-condition and limb `bodyDefense` effect multipliers no longer drive combat.
- **Constitution/health XP spillover:** `awardPhysicalXp` spills Constitution/physical-stamina health training to every `protectedBy` child with health, not only legacy `secondary` Eyes/Ears. Primary protected children (Heart, Lungs, Lower/Central Dantian) keep their direct share and receive spillover; Meridian receives no health-training pool.
- **Live Meridian channel:** Meridian is a physical cultivation channel (`soul=false`, `meridianChannel=true`) with no health pool and `targetable=false`; excluded from targeting, health maps, presentation Constitution, and physical training pools. Its condition is the weighted average condition of physical health nodes, so injuries reduce it until healed. Quality starts near `0.95-1.05` (generated from a local copy of generator state so later character-generation rolls are unchanged) and grows from active methods, technique training/use, explicit `bodyXpShares["meridians"]`, and rare medicines/plants (`spirit_ginseng`, `moon_lotus`, `nascent_soul_lotus`, `root_elixir`, `heavenly_medicine`, `nascent_qi_pill`; consumed via `Eat`/`UseBreakthroughItem`).
- **Base vs effective maximum Qi:** `CultivationState` stores `baseMaximumQi` separately from live `maximumQi = base x Meridian quality x condition`, with `maximumQiSyncValue`/`meridianMultiplier` compatibility metadata accepting external `maximumQi` edits. Meridian multiplies effective maximum Qi, cultivation Qi gain, and combat/passive Qi recovery. Lowering the cap clamps current Qi; raising it never auto-refills current Qi. Injury/heal, curses, starvation, failed breakthroughs, meditation, passive ticks, and breakthrough caps update the separated values.
- **Per-node armor coverage:** armor layers store per-anatomy coverage weights (`armorCoverage` in item data; slot defaults otherwise). Coverage scales physical/soul flat defense, reduction contribution, and absorption cap. Protected children inherit parent coverage unless explicitly overridden (explicit 0 opts out). Durability loss only touches layers covering the struck node; broken layers stop contributing live; poise remains a global additive defense. Synthetic/legacy combatants without node maps/layers fall back to scalar defenses and aggregate armor fields.
- **Save schema v51:** persists node allocations/pools/targetability/Meridian quality and base/effective max Qi. v50->v51 migration initializes new node/cultivation fields, converts Meridian to no-health/non-targetable state, derives base max Qi, and preserves effective max Qi under migrated body condition. v51 roundtrip and v50 migration regression tests cover the transition.
- **UI:** Character Sheet and Cultivation screens show Meridian quality/multiplier and base vs effective max Qi (Character Sheet labels summary Body Defense as average); Inventory exposes **Use** for Meridian-quality items and shows quality gain.
- **Tests:** per-node defense and allocation scaling, race/subrace weak-spot overrides, live wound/healing defense, training growth without separate defense XP, `protectedBy` spillover to all children, Meridian no-health/non-targetable behavior and quality growth (passive, active method, technique, plant), base/effective Qi clamping/no-refill, armor coverage flat/reduction/cap scaling, protected-child inheritance and explicit overrides, covering-layer-only durability loss, broken-layer removal, global poise, synthetic fallback, and v50->v51 migration plus v51 roundtrip.
- **Current verification (2026-12-22):** Debug and Release builds succeed; Debug and Release `TerraTests` both pass 15,566 deterministic checks; Debug CTest passes 1/1; UI smoke passes 10/10 screens in Debug and Release.

## 233. Parallel four-suite domain test split and shared harness

- **Four suites:** `tests/Tests.cpp` (one `main()` with 2,520 check call sites) was split into `TerraCoreTests` (registries/data, generation, ancestry, attributes, affinities, methods, items, crafting/alchemy, save/load/migrations), `TerraCombatTests` (combat, reactions/AI, anatomy, per-node defense/Meridian/armor, equipment, derived stats, encounter/travel paths), `TerraCultivationTests` (cultivation/breakthroughs, techniques, farming, needs/injury/perception, living-world lifecycle), and `TerraWorldTests` (GameSession integration for towns, society, organizations, quests, wilderness/director, jobs, economy, fire/food). All source check call sites and test blocks were preserved; suites were rebalanced by measured runtime.
- **Shared harness:** added `tests/TestHarness.h` for `Fixture`, `check`/`checkNear`, counters, `TempDir`/`TempFile`, `uniqueTempPath`, crafting-data copy/mutation helpers, and the shared GameSession helper lambdas. Each suite defines its own `main()` and small setup prologue, linking `TerraDomain` plus the GameSession sources.
- **CMake/CTest:** `terra_add_test_suite()` registers four executables/tests with the `domain` label; `TerraTests` remains a build-only umbrella target. `CMakePresets.json` adds `windows-msvc-release` build preset and `windows-msvc-debug`/`windows-msvc-release` test presets (`-j 4`). Commands: `ctest --test-dir build -C Debug -j 4 --output-on-failure` or `ctest --preset windows-msvc-debug`.
- **Determinism and isolation:** temp names include process id and a counter; checkpoint slot tests write into a per-test `TempDir` instead of `saves/`; the golden technique fixture was regenerated from a normalized snapshot (fixed root/affinities/needs/anatomy outputs, cleared mastery/injuries) so `combatSkill` parity is independent of prior RNG consumption in a suite. Small helper preserves the tournament loot check locally where it no longer shares a scope.
- **Verification (2026-12-22):** Debug and Release build all four suites; Debug and Release ctest pass 4/4 in parallel (Debug `Total Test time (real) = 74.20 s` under current machine load; Release `7.52 s`). Per-suite checks in both configs: Core 13,211, Combat 927, Cultivation 839, World 595 — 15,572 executed checks total (the small delta from 15,566 comes from randomized crafting conditional branches under per-suite RNG streams; all check sites are preserved). UI smoke passes 10/10 in Debug and Release.

## 234. Core-loop plan implementation (partial): clinics, well-being display, organic food, home kitchen presence, pen gating, unified training, collapsible services

- Implemented `NeedsState::satiationPercent()`/`restedPercent()` and flipped only hunger/sleep in Character Sheet (fatigue pools remain good-high). Added five data-driven doctor tiers in balance, clinic `doctorTier` data, `currentTownClinics()`, `ClinicTreat` with in-clinic presence + node threshold + fee + real time-skip pinning hunger/sleep to raw 30, and Character Sheet disabled/eligible reasons.
- Added organic raw-food profiles in `GameSession` (composition/category/tag classification, capped raw Qi, tonic fatigue recovery, toxin risk), extended existing `Eat`, and exposed inspection/eat in Inventory. Added transient property presence (`EnterProperty`/`LeaveProperty`), manual `HomeMeal` using carried/property-stored organic ingredients, presence-gated `CookRecipe`, and presence+ready gating for pen commands while passive daily pen processing only requires readiness.
- Training now allows every learned technique, applies a configurable Insight soft cap to mastery/attribute practice, and multiplies by place/teacher context (0.75x solo; home room grade bonus; arena tier quality; +25% on-duty teacher). Character Sheet Training lists all learned techniques and shows the Insight factor.
- Building-service panels now use collapsible sections for tavern/training/exchange/clinic/activities/trade.
- Verified Debug: all four CTest suites pass (4/4; Core rose to 13,233 checks with new needs/organic/training checks); TerraRPG builds; UI smoke reports 10/10 and exits 0.
- Still deferred: townLotIndex/map property locations, dedicated property site view/land sizes/residence construction/farm/pond, staff restocking, Qi arrays/fuel + save migration, shared inventory-style shop list extraction/instance-aware selection refactor, pantry spoilage.

## 235. Realm-relative item power bands, dynamic shops, budgeted loot, and deferred catalog expansions (isometric-v3)

- **Item power classification and catalogs:** added `systems::ItemPowerClassifier` with `data/item_power_scale.json` (fixed per-class/tier reference baselines and log-ratio `bad/common/rare/legendary` bands; computed power cached in `ItemCatalog`, never serialized), explicit authored tiers for techniques/items, and `systems::ItemCatalog` with tier/band/currency/value/style/eligibility filters and deterministic weighted selection. Basis values reuse `material_tiers.json`, not live catalog averages.
- **Dynamic shops and budgets:** added `data/item_budgets.json`, `data/shop_profiles.json`, and `data/container_profiles.json`. `TownEngine` generates deterministic per-`(town, building, restockEpoch)` assortments persisted in `GameState::townAssortments` (save v52 with v51->v52 migration); sold dynamic keys are never rerolled before the restock epoch, and author-defined `stockItemIds` remain guaranteed overrides. `NpcLoadoutGenerator` enforces tier/band budgets and pinned signatures for named/background NPCs, and `LootEngine`/containers route budgeted picks through the catalog while explicit item rolls stay pinned.
- **Deferred catalog expansions:** `systems::GatheringResolver` consumes `data/gathering_pools.json` for deterministic biome/location/tier/band-gated resource picks; `systems::IngredientPool` supports tag/category-based recipe and cooking ingredients while explicit item IDs remain pinned; `systems::KitSystem` grants deterministic background/rank/quest starting and stock kits through `data/item_kits.json`. Taverns expose their pantry assortment and the shared filter bar gains a Power Band filter. Existing saves keep gear/stock state unchanged.
- **Tests:** power classifier invariants and catalog coverage, dynamic shop determinism/persistence/migration, loadout budget/eligibility/determinism, budgeted loot/chest rolls, gathering pool gating and consumption parity, kit resolution and gameplay wiring, tavern pantry stock, and pool recipe/cooking behavior.

## 236. Living economy, quest boards, ecology, NPC investigation, and encounter depth (isometric-v3, v53)

- **Market and trade:** `systems::MarketEngine` applies bounded pressure-based category/item multipliers to town prices, records capped price history, and decays daily; town shops and player stalls write trades into market flow. Deterministic caravans, automated buy orders, and auction NPC bidding use budget-limited escrow/refund settlement and exchange reserves adapt to market activity. World UI exposes ledgers/trends, caravan dispatch, buy-order fulfilment, and auctions.
- **Quest boards and organization progression:** `data/quest_boards.json` rotates deterministic template offers per town; accepted offers create persisted `dynamicQuests` with objective hooks, expiry consequences, chains, and authored gold/favor/kit rewards. Rank milestones merge with authored and budget-generated promotion kits granted at most once through persisted receipts; named trainer lessons verify actual learned skills/styles.
- **Gathering ecology and persistence:** `GatheringResolver` applies weather/season abundance, over-harvest pressure with daily decay, tool category/tier gates, and hidden Divine-Sense-only rare pools without leaking unrevealed identities; wilderness/local generation passes live weather/season/Divine-Sense context and harvested pressure persists. Equipped-actor drops retain instance/durability and avoid duplicate table rolls.
- **NPC investigation and loadouts:** named NPC loadout snapshots (budget, seed, revisions, pinned/signature IDs, uniform profile) persist; promotion/breakthrough upgrades replace budget-derived slots while retaining pinned/signature gear and marking observations stale. Structured facts use the existing `Discover` command/perception path (Insight/Divine Sense, outclassing, daily lock, alerting) and only the persisted observation ledger renders in NPC/background panels with stale-band warnings. No unrestricted live NPC gear inspector exists.
- **EncounterEngine:** multi-unit `systems::EncounterEngine` supports front/backline formations, allies, terrain/weather modifiers, deterministic seeds, elite/boss phase triggers with reinforcement adds, morale/flee/surrender, nonlethal sparring/guard yield, and signature-item drops. `GameSession::resolveGroupEncounter` exposes the layer and Sparring adds condition/formation previews plus a nonlethal group drill.
- **Save v53 and tests:** additive `v52->v53` migration persists market ledgers, caravans, buy orders, auctions, quest boards/dynamic quests, promotion-kit receipts, NPC loadout snapshots, observation ledgers, bounded gathering pressure, and per-screen UI filters; optimizations/rank-power caches remain unpersisted. Added economy/auction/order/caravan/filter roundtrip checks, quest board determinism/expiry/chain, Discover ledger/stale/lock, loadout persistence, ecology gating, and encounter/formation/boss/signature/sparring checks.

## 237. Farm panel foreground and owned-land farm mechanics (isometric-v3, v54)

- **Farm panel foreground:** `WorldScreen` draws `FarmPanel` in the top-level world pass after scene children, and `FarmPanel::open` requests next-window focus. Opening **Farm** inside a town farm building or from a property's Home panel displays the per-bed panel in front of the town/interior view, and the interior path keeps it visible without leaving the building.
- **Owned-land farm grids:** owned or rented properties with a ready `farm_plot` store a per-bed `FarmState` grid in `GameState::farms` keyed by property id and use the shared `FarmPanel`/`FarmSystem` preview/actions/growth/hoe/seed/fertilizer costs/moisture/fertility/weeds/pests/batch timing rules. Grid sizes follow parcel class (small 4x3, medium 6x4, large 8x5); `FarmAction` accepts property id or actor fallback while present at the parcel; leaving closes the panel, work away from the parcel is rejected, and rental expiry clears the grid. Legacy `PlantHomeCrop`/`HarvestHomeCrop` remain compatibility shims.
- **Save v54 and tests:** additive `v53->v54` migration converts legacy owned-property single-crop fields into bed (0,0) preserving growth, resizes to parcel land size on first access, and clears legacy fields; town farm grids/gear/stock/crafting load unchanged. Added owned-land plow/plant/tend/harvest, presence gating, farm save/load roundtrip, and v53 legacy crop migration checks.

## 238. Isometric v4: farm polish, world group encounters, business economy, traversal, social/NPC life, and crafting UI (isometric-v4, v55)

- **Farm and homestead:** ready owned-property ponds irrigate every existing bed by +15 moisture before the daily growth tick; owned-land harvest deposits directly into that property's storage (capacity-aware, overflow/pending-loot fallback only when full, town farms unchanged). `FarmPanel` tooltips estimate days to harvest via the shared growth rules and batch selection gains a "Needs care" preset for dry crops, heavy weeds, or pests. Home shows storage usage/capacity, pond irrigation status, and facility operation details.
- **Real-world group encounters:** `PendingBattle` persists in-memory group setup (`configurePendingGroup`, `pendingBattleIsGroup`): enemy units, enemy formation, archetype, terrain/weather, boss phases, and manual lead flag. Hunts field real packs; dangerous travel and lair assaults can field adds through `EncounterEngine`. Auto-resolve runs the full group; manual group fights resolve the lead duel then remainder through the group engine. Shared victory/defeat loot, bounties, suppression, site clears, injuries, and signature drops stay intact; group fights consume the regression action lock one turn per round. World pending-battle banner shows unit count/formation and group log results.
- **Property/business economy:** `DepositItem`/`WithdrawItem` honour quantities; Storage tab adds quantity entry, Store/All, Take/All, and capacity readout. `SetStallSupply` links a stall to an owned property in the same town; with a hired steward, daily auto-supply moves stored goods into the stall up to a configurable per-item target. Facility income records last/lifetime payouts, applies a +25% steward automation bonus, and exposes per-day estimates and business ledger in Home; market UI adds supplier/target/toggle controls.
- **Traversal and isometric UI:** `WorldRegionEngine::pathAcross` permits unrestricted regional paths over generated foreign cells; `WalkWorld` crosses borders and switches active region/town/visited state in place while transit remains for long roads/waystations. Realm atlas and local/wilds maps zoom around the cursor; interiors render isometric extruded room slabs with isometric hit-testing, wheel zoom, right/middle drag pan, and fit.
- **Wills, family, and organizations:** Character Sheet Family exposes editable percentage bequests (100% cap) for spouse/children/family; `continueAsHeir` pays explicit kin/sibling bequests, names highest-share heir, and records favor/relationships/log reactions for omitted or under-benefited siblings. Births require warm spouse favor/affinity and a weekly relationship-driven family pulse adds household events. Organization world state tracks patron/rival influence, stability, last power shift, and last event; weekly politics computes influence/challenges/stability effects and `OrganizationIntrigue` lets members spend 10 gold to back patron or rival with favor/influence/stability consequences.
- **Autonomous NPCs and crafting UI:** `NpcMindEngine` adds `organize`, `care`, and `trade` intents with `applyNpcMinds` applying organization contribution, family bond/mood care, or modest side income and persisted plans. Forging adds rune essence/resonance and quench medium/timing controls through `evaluateRune`/`evaluateQuench`; auto-craft/auto-forge offers quantity input and explicit execution under the existing focus/efficiency model stopping on failure/materials; batch timeline lists lots in placement order with per-lot sliders/numeric placement, smelt/quench markers, and "Space evenly".
- **Save v55 and tests:** `migrateV54ToV55` and additive load/save persist property business ledgers, stall auto-supply settings, and organization politics fields with neutral defaults; no player gear/crafting fields are added and computed power bands are never serialized. Added World checks for pond irrigation, property-storage harvest, quantity storage, stall supply, facility ledger, group battles, will sibling consequences, org intrigue, autonomous plans, `pathAcross`, isometric projection roundtrip, v54->v55 migration, and v55 field roundtrip. Verification: Core 13,888, Combat 924, Cultivation 841, World 719; all four CTest suites pass and 11/11 UI smoke stages pass.

## 239. Tier 0-4 content and combat expansion (isometric-v4, save v55)

- **Content and catalogs:** deterministic `tools/generate_tier0_4_content.py` generates 250 weapons (50/tier), 250 techniques (50/tier), 120 methods (24/tier), 370 manuals, and 8 item templates in split `data/*_tier_0..4.json` files merged with the base catalogs before validation (`GameDataRegistry` optional missing-file tolerance, duplicate rejection, cross-reference validation). Adds eight styles (Saber, Staff, Halberd, Fan, Whip, Claw, Hammer, Twin Blades), style unlocks/levels, 11 weapon profiles, trainer offers, Azure stock/auction wiring, curated loot tables `exp_vault_t3_relics`/`exp_vault_t4_showcase`, hidden sites `exp_azureseal_vault`/`exp_ascendant_armory`, and library/manual coverage.
- **Profiles and round speed:** `CombatSpeedRules` shared by `DerivedStatsEngine`, `SparringScreen`, `GameSession::runAutoBout`, `EncounterEngine`, and `DebugCombatScreen`. Round speed = base attack speed x weapon profile speed factor (effectiveness-scaled, neutral for legacy/broken/unusable) x bounded non-stacking movement/travel-art factor; momentum and per-skill speed excluded; `combatSpeedBonus` remains additive to skill speed only. Fan profile uses exact `damageFactor = 0.9525` (`0.55` physical + `1.15 x 0.35` soul). New weapons/techniques enforce `requirementsFactor == 1.0`; methods stay within tier expected attributes 5/15/45/135/405.
- **Extra-attack chains:** `extraTurns = clamp(floor(faster/slower + epsilon) - 1, 0, maxExtraTurns)` (default 5, 0 uncapped). Two-phase combat now resolves each faster-chain attack with its own Phase 2 reaction; Attack Through is offered/resolved only on the final attack. Manual/Sparring and Debug screens gate Attack Through and AI chains; auto-bout and EncounterEngine group battles resolve per-unit chains, re-check resources/end conditions, and retarget on death. HUD/verbose output shows speeds, ratio, and pending extras.
- **Mortal drill names:** the twelve tier-0 training drills now use plain conditioning names from the body-part table (Grip & Curls, Wrist & Arm Weaving, Squats, Footwork Steps, Planks, Spine & Dantian Twists, Neck Bridges, Balance & Head-Turn Drills, Deep-Breath, Quick-Breath Coordination, Tail, Wing & Horn Drive, Tail Balance & Wing Gliding); IDs, XP rates, and body shares are unchanged, and generated manuals inherit the new names. Refined tier 1-4 drills keep their cultivator names.
- **Direct technique lessons:** trainer `techniqueOffers` are style-less only (loader rejects style-gated offers). `LearnCombatTechnique` verifies payment, minimum favor, requirements, grants mastery with no style XP/rank; World trainer panel lists direct offers with cost/favor/known state. Style-gated techniques remain on style offers/unlocks/manuals.
- **Legacy preservation and classification:** original 9 weapons, 38 technique goldens, 11 methods, towns, loot/templates, style fields/unlocks, and power scale keys remain intact. `nascent_star_blade`/`starfall_blade` receive whitelisted author-rarity `powerBandOverride` labels (`rare`/`legendary`) only. Legacy movement/training classification uses `powerMetricVersion` default 1 baselines; expansion uses version 2 with `technique:movement:v2`/`technique:training:v2`. No save schema bump (v55); computed bands never serialized; old saves/stock/farm/crafting not rerolled.
- **Verification:** Debug build of all targets succeeds; Core 23,605, Combat 1,237, Cultivation 841, World 719 (26,402 executed checks total) all pass; 11/11 UI smoke stages pass (direct3d11, 378 textures). New audits cover catalog counts/bands/style/element/anatomy/method coverage, requirements, legacy preservation, acquisition/source coverage, split-loader behavior, extra-turn boundaries, weapon/movement factors, auto-bout/group chains and retargeting, direct lesson gating, fan/style matchup, tier-0 drill name pinning, and v1/v2 metric freeze.


## 239. Crafting minigame popup (workbench space reclaimed)

- `CraftingScreen` minigames now run in a modal popup instead of the fixed 210px inline `craft-minigame` child, so the Workbench result/diagnostics area reclaims that height.
- Split `drawMinigame` into `drawMinigameControls` (compact Workbench status/Start button/required attributes/always-visible outcome), `startMinigame` (challenge computation moved verbatim, now also opens the popup), `drawMinigamePopup` (shared `beginModal` helper, ~720x500 scaled/clamped), and the original `drawMinigame` body (alchemy canvas + forging phases) rendered inside the popup.
- Dismissal: closing the popup during an active attempt reopens it (attempt is never stranded behind disabled Craft/Preview buttons); completion leaves the result visible with a Return to workbench button. `resetMinigame()` closes the popup so signature changes (materials/plan/domain) cancel cleanly. Failure material loss still fires exactly once at the existing transitions.
- No engine/command/save changes. Verification: build clean, 4/4 CTest suites pass, UI smoke 11/11 exit 0.

## 240. Larger crafting top panels and fixed-size minigame popup

- Materials/Process top row height: 24% of available (130-220px caps) -> 42% (180-420px caps), since the minigame no longer reserves inline space; the Workbench keeps the remainder.
- Minigame popup: fixed at 1040x700 (uiScale-scaled, shrunk only by smaller displays) via SetNextWindowSize Always, instead of the previous 720x500 Appearing size.
- Verification: build clean, 4/4 CTest suites pass, UI smoke 11/11 exit 0.

## 241. Crafting layout: tall Materials column, halved right Workbench, wider/shorter minigame popup

- Minigame popup fixed size 1040x700 -> 1280x540 (wider, shorter; still display-clamped).
- Crafting layout is now two columns: Materials runs the full height of the left half (extending into the space below the old top row), while Process plan (42% of height) and the Workbench (remainder, right half) stack on the right. The Workbench is therefore half its former width.
- Verification: build clean, 4/4 CTest suites pass, UI smoke 11/11 exit 0.

## 242. Blood, toxins, aging, and alchemy (save v56)

- Aging physical degradation from 50% lifespan via a single needs x aging x blood modifier pipeline (core CharacterModifierParams + systems CharacterModifiers); raw presentation storage untouched.
- Blood anatomy node (explicit vitality 0, bloodNode flag) excluded from physical HP/presentation/meridian/targeting/default XP; localized bleed + typed toxin loads (plant/venom/rot/mineral/demonic) with Constitution-scaled damage, per-part clotting/clearance, world-clock fractional ticks and per-round combat ticks (auto-bout, group, Sparring/Debug with practice floors).
- Pre-hit <80% bleed procs blocked by pre-hit covering armor per node (breaking hit blocked; synthetic aggregate fallback); live combatant blood delta applied once and synced per round.
- ConsumableEngine + per-character medicine ledger caps for pills/Eat/breakthrough-item permanent gains (training uncapped); 125 tier 0-4 pills/antidotes, typed toxins pinned on all organic items (tools/generate_blood_content.py).
- Blood combat style (unarmed or blood weapons), 15 blood weapons, 23 blood techniques, 10 blood methods, blood_harvesting utility proficiency + HarvestBlood command yielding blood_tier_0..4.
- Save v56: migrateV55ToV56 + load normalization (full blood pool, empty ledger/maps for player and NPCs); v56 round-trips blood/toxin/ledger state.
- Verification: build clean, 4/4 CTest suites pass (Core 24,099 / Combat 1,299 / Cultivation 841 / World 756 = 26,995 checks), UI smoke 11/11 exit 0.

## 243. Pill crafting and material codex expansion (no save bump)

- `tools/generate_material_codex.py` (idempotent; `tools/generate_blood_content.py` patched to not re-add stale blood-recovery schematic clones): expands `data/materials.json` 33 -> 345 entries (69/tier: 12 signature + 22 plants + 16 minerals/metals + 17 primary + blood + demonic blood), matching items in `data/items/codex_materials.json` (baseline-scaled common-band values, gold currency, explicit toxins), `blood_tier_0..4` registry promotions, and new `demonic_blood_tier_0..4` (rot+demonic).
- Knowledge lists extended by category (`fungus`/`blood`, `metal`/`mineral`, beast-part categories) with explicit per-material `knowledgeListId`; Cloudstep/Stonebridge librarians teach all basic lists; Green River unchanged.
- All 125 tier pills get recipes (tier-scaled ingredient counts, themed ingredients) and schematics with dense windows centred on the simulated recipe batch (operations + trait interactions replicated in the generator). `MaterialProfile.signatureLineage` + `SchematicDefinition.requiredSignatureLineages` hard-gate the 60 attribute-pill schematics in selected and free-craft paths; successful free crafts discover their schematic; four tier-0 pill schematics are starters. Pill schematics precede legacy schematics in file order so free-craft ties resolve to the intended pill.
- Acquisition: 60 farm crops (8 plant-typed signature lineages + 4 shared plants per tier) with seed items and tier-gated fixed stock (Green River general t0; Cloudstep/Stonebridge exchanges t1-2; Azure alchemy t3-4), dedicated `codex_*` gathering pools (spirit-spring `spirit_pearl` featured pin protects the pinned gather), FarmPanel owned-seeds default filter with "Show all seeds" toggle.
- Appraisal: `AppraiseItem` material branch + `CraftingKnowledgeEngine::observeMaterialFull` fully identifies held samples (all traits incl. hidden) for a tier-scaled fee from `minigame_balance.json` appraisal material fields; domain by material category (alchemy/forging); Inventory Appraisal tab lists unknown materials. Study-sample path unchanged (DS-gated hidden traits).
- Demonic blood: `demonicBlood` flags on town NPC/enemy definitions (Azure `demonic_cultivator` NPC; `demonic_shrine` hidden-site guardian) and `blood.demonicHarvestToxinThreshold` toxin-load routing in `HarvestBlood`; tier demonic antidotes consume `demonic_blood_tier_N`.
- Save schema stays v56: data-only content plus existing persisted crafting-knowledge fields (`knownMaterials`, `observedMaterialTraits`, `discoveredSchematics`).
- Verification: build clean; 4/4 CTest suites pass (Core 25,766 / Combat 1,299 / Cultivation 841 / World 775 = 28,681 checks), UI smoke 11/11 exit 0; generator reruns (codex + blood) are byte-idempotent. New coverage includes the 345-entry budget/per-tier counts, knowledge-list and explicit-toxin audits, signature-lineage uniqueness, crop/seed wiring, recipe tier-scaling, end-to-end selected+free craft for all 125 pills, the signature gate, material-appraisal refusals/full identification, demonic harvest by flag and by toxin load, and free-craft schematic discovery.
