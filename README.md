# Terra Xianxia RPG — first coding slice

This repository starts with a data-driven character creation prototype. It currently includes the C++20/CMake project skeleton, vcpkg manifest, JSON registries, startup data validation, character generation, and an SDL3/Dear ImGui character creation screen.

## Toolchain

- Visual Studio 2022 Build Tools with **Desktop development with C++**
- Git for Windows
- CMake
- VS Code extensions: Microsoft C/C++ and CMake Tools
- vcpkg available through Visual Studio or a standalone installation

The CMake preset reads `VCPKG_ROOT` and uses its `scripts/buildsystems/vcpkg.cmake` toolchain file. Set `VCPKG_ROOT` to the vcpkg checkout used by your Visual Studio installation if it is not already set in the VS Code process environment. Restart VS Code after changing Windows environment variables.

## Configure and build (PowerShell)

```powershell
cmake --preset windows-msvc
cmake --build --preset windows-msvc-debug
```

The vcpkg manifest installs SDL3, Dear ImGui with SDL3/SDL_Renderer3 bindings, and nlohmann/json. First configure may take several minutes while dependencies are built.

## Current prototype scope

- Loads `attributes.json`, `elements.json`, `races.json`, `backgrounds.json`, and `spiritual_root.json`.
- Validates schema versions, required entries, unique IDs, ranges, and selected cross-references at startup.
- Generates the nine initial core attributes, elemental affinities, and a Spiritual Root.
- Lets the player select race, subrace, and background, view a generated profile, and reroll up to three times.
- Adds an initial cultivation panel with meditation-based Qi growth and a probabilistic breakthrough action. The domain engine is separate from the UI; formulas are starter values and still need data-driven balance configuration.
- Adds a pure combat rules prototype with separate Physical/Soul HP, defensive reactions, immediate defeat checks, speed-based escape, and the guaranteed critical hit when caught fleeing. Exact combat tuning and the interactive turn HUD remain future work.
- Adds persistent NPC state, annual aging from daily world ticks, life-stage assignment, and a detail-range selector for nearby/known NPCs. Settlement generation, migration, family dynamics, and richer distant-agent simulation remain future work.
- Adds a society data model for named relationships/event memories and multiple organization memberships. Task outcomes independently adjust service, reputation, contribution, and loyalty; witness/record/Discover checks can expose concealed affiliations. Clan/sect content and rank promotion remain future work.
- Adds a JSON item bank with five starter armors, tools, weapons, pills, ingredients, and materials, plus stack splitting, capacity checks, removal, and equip validation. The character screen lets you browse/add/remove items; equipment effects and slot-specific rules remain future work.
- Combat manuals connect inventory to learned skills: owning and studying a manual unlocks its action in a sparring panel with a practice dummy. Five offensive and five defensive manuals are included. String item IDs are stable content keys in hashed lookup maps; this is practical for a 10,000-item catalog, with UI search/pagination planned as needed.

Numeric ranges, grade odds/multipliers, and Spiritual Root composition odds in the starter JSON are provisional tuning values. The broader architecture and mechanics decisions are in `Xianxia_RPG_Architecture_and_Mechanics_Specification.txt`; remaining implementation work is in `Xianxia_RPG_Master_Functionality_Tracker.txt`.
