# Terra Xianxia RPG — Milestone A prototype

This repository is a data-driven xianxia sandbox prototype. It currently ships the C++20/CMake project, vcpkg manifest, validated JSON registries, an ancestry-aware character model, a pure domain/systems layer, a JSON save format, and an SDL3/Dear ImGui screen router for the first playable slice.

## Toolchain

- Visual Studio Build Tools with **Desktop development with C++** (the current preset targets the installed Visual Studio 18 2026 tools; adjust `CMakePresets.json` if you build with VS 2022)
- Git for Windows
- CMake 3.25+
- VS Code extensions: Microsoft C/C++ and CMake Tools
- vcpkg available through Visual Studio or a standalone installation

The CMake preset reads `VCPKG_ROOT` and uses its `scripts/buildsystems/vcpkg.cmake` toolchain file. Set `VCPKG_ROOT` to the vcpkg checkout used by your Visual Studio installation if it is not already set in the VS Code process environment. Restart VS Code after changing Windows environment variables.

## Configure, build, and test (PowerShell)

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
ctest --test-dir build -C Debug --output-on-failure
```

The vcpkg manifest installs SDL3, Dear ImGui with SDL3/SDL_Renderer3 bindings, and nlohmann/json. First configure may take several minutes while dependencies are built.

Run the app with `build\Debug\TerraRPG.exe`.

## Architecture

The build enforces the architecture in three CMake targets:

- `TerraDomain` — data/registry, pure core, and systems code. It links only nlohmann/json and contains no SDL or ImGui dependency.
- `TerraRPG` — presentation layer: SDL3/ImGui shell, theme, and individual screens.
- `TerraTests` — domain smoke tests run through CTest.

All tunable balance values live in `data/balance.json` and are loaded into `config::BalanceConfig`; rules code is not allowed to grow new hardcoded balance constants. Domain events and commands give the UI a single boundary into `app::GameSession`.

## Current prototype scope

- Loads and validates 15 registries plus the item bank: attributes/grades, elements, anatomy, races/subraces, backgrounds, Spiritual Root rules, realms, methods, techniques, utility skills, organizations/ranks/tasks/relationship states, activities, recipes, buildings, and world templates.
- Validates schema versions, required entries, unique IDs, ranges, internal cross-references, and item references for starting gear, recipes, and technique manuals.
- Generates all nine core attributes with numeric values and D/C/B/A/S potential grades, every registered elemental affinity (grade/value/XP/learning/resistance/comprehension), and a Spiritual Root with grade, value, and fixed neutral/leaning composition.
- Supports single-origin and parent-lineage generation. Lineage mode resolves dominant ancestry, per-trait parent influence, grade inheritance, skipped-generation traits, race-pair compatibility, outlier tiers, lifespan, senses, movement, and species-specific anatomy.
- Builds a shared Character model with ancestry, society memberships, inventory, learned techniques, anatomy node state, cultivation methods, realm state, and history. NPC state reuses the same Character type.
- Implements data-driven meditation, Qi recovery, cultivation-method switching, and breakthroughs across the configured Mortal/Body Tempering through Immortal realms. Breakthroughs spend current Qi without refilling it and split attribute gains between permanent base values and active-method-tied values.
- Derives Physical HP, Soul HP, Body Defense, Soul Defense, attack speed, movement speed, Qi power, soul power, stamina, and combat Qi recovery from attributes, grades, method state, and anatomy efficiency.
- Implements the pure combat rules prototype: separate Physical/Soul HP, two-phase speed-ordered exchanges with a pending faster strike, defensive reactions, evade/parry/Quick Defense, flee pursuit, stagger, momentum transfer, per-exchange Qi/Stamina recovery, weighted anatomy damage, and immediate defeat checks.
- Provides a screen router with Main Menu, Character Creation, Character Sheet, Inventory, Cultivation, Sparring, and World screens, plus a shared jade/gold theme. Character creation, rerolling, manual study, item management, meditation, breakthroughs, day advancement, event log, registry browsing, and practice sparring are usable.
- Adds a Main Menu **Debug Tools → Combat Sandbox** for isolated combat testing: both fighters' stats/resources are editable, each side's Phase 1 intent and attack/defense techniques can be selected manually or delegated to the AI, and exchanges resolve as Phase 1 followed by a Phase 2 reaction prompt for the slower fighter when both sides attack. Flee uses a pursuer choice with an uncatchable-speed threshold and a caught-escapee critical hit. The sandbox log is a compact three-line report per exchange and clears every two exchanges; raw post-mitigation damage can be toggled on.
- The Sparring screen now uses the same two-phase exchange, separate attack/defense selection, flee pursuit, compact three-line log, two-round log clearing, and optional raw-damage readout as the sandbox.
- Persists a versioned JSON save slot (`saves/slot1.json` by default, or `TERRA_SAVE_DIR` when provided) with character, inventory, ancestry, anatomy, society, methods, and world state. The main menu Continue button loads it.
- Adds domain smoke tests covering registry loading, cross-registry validation, all-subrace generation, lineage generation, incompatible pairings, meditation, derived stats, and save/load round trips.

Numeric ranges, grade odds/multipliers, and Spiritual Root composition odds in the starter JSON are provisional tuning values. The broader architecture and mechanics decisions are in `Xianxia_RPG_Architecture_and_Mechanics_Specification.txt`; remaining implementation work is in `Xianxia_RPG_Master_Functionality_Tracker.txt`.
