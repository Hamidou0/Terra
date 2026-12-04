# Terra — Session Change Log

This file records the changes made during the current implementation session so they can be reviewed and tracked. It covers the Milestone A foundation work plus the combat sandbox / two-phase combat work.

## 1. Build, project structure, and tooling

- Split the build into three CMake targets:
  - `TerraDomain` — data/registry, core, systems. No SDL/ImGui dependency.
  - `TerraRPG` — SDL3/Dear ImGui presentation layer.
  - `TerraTests` — domain smoke tests run through CTest.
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

## 9. Verification

- `cmake --build --preset windows-msvc-debug` succeeds.
- `ctest --test-dir build -C Debug --output-on-failure` passes (`1/1`).
- `build\Debug\TerraRPG.exe` launches and remains running.

