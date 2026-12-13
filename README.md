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

- Loads and validates 18 registries plus the item bank: attributes/grades, elements, anatomy, races/subraces, backgrounds, Spiritual Root rules, realms, methods, combat styles, techniques, utility skills, organizations/ranks/tasks/relationship states, activities, farm crops, recipes, buildings, town tiers, and world templates.
- Uses a four-town economy: Green River Village is mortal-only, Cloudstep City has scarce spirit stones and a private cultivator vendor, Azure Cloud City has an abundant cultivator market, and Stonebridge City is a large mortal trade city. Mortal jobs and goods use gold; cultivator goods, services, and completion jobs use spirit stones. The exchange baseline is configurable at 1 spirit stone = 10,000 gold.
- Tracks hunger, literal hours awake, sleep debt, and separate physical/mental fatigue. Sleep debt thresholds scale by realm and stage (30 h for mortals, 200 h at Qi Condensation layer 3, 1000 h at layer 10, irrelevant from Foundation onward). A single block of 6 or more consecutive sleep hours resets the awake clock; shorter rest only subtracts the hours slept. While sleep deprived, every 5 awake hours can force a 1-hour involuntary nap. Fatigue and sleep debt weaken core attributes through the shared effective-attribute path; daily jobs use work-based completion whose clock time scales with the governing attribute, while contract shifts keep fixed hours.
- Runs a lightweight daily town pulse: shelves sell down with population-scaled demand, civic job boards rotate with per-job pay multipliers, organization task boards rotate, and towns roll short-lived events (shortages, bandits, merchant caravans, beast sightings, sickness, festivals) with mechanical effects on stock, NPC fatigue, service availability, related job pay, and category-based shop price demand. The world HUD shows current town conditions, and Master Mode shop tooltips break down the price factors.
- Organization progression now runs on top of the task ledger: open or invitation-only application, rank requirements and trial task chains, daily stipends, rank-shop perks, training discounts, rival scrutiny, weekly projects, town influence, functional roles, patrons, and internal promotion rivals. NPCs join organizations through the social web and can be promoted, poached, or exposed.
- NPC society now carries relationship affinity/familiarity and venue-aware routines. Off-duty NPCs visit taverns, markets, libraries, and training grounds; social encounters change opinions, gossip carries consequences, mentors take apprentices, and courtship can become marriage. Taverns offer a daily rumor board, shared meals, and a town-crier digest.
- Deep learning/cultivation progression: Insight-scaled XP with grade ceilings, method XP and mastery ranks from meditation and fights, method manuals/library and NPC-favor acquisition with compatibility tiers and flawed sources, technique creation/derivation with written manuals, outdoor locations with ambient and elemental Qi, root specialization and mutation, passive cultivation, dynamic breakthrough thresholds with lifespan gains and major-breakthrough tribulations, and discovery/appraisal/intent reading.
- Travel and slice-of-life loops: per-route inter-town travel hours, outdoor locations with gatherable resource nodes (timber, fish, herbs, ore, honey, spirit materials) capped by ambient Qi tier, beehives and herb gardens, festival calendar and weekly market days, monthly arena tournaments, and per-bed farm grids with plow/plant/water/fertilize/tend/harvest/clear actions, seasonal growth from wheat/rice/spirit-rice seeds, and physical labor speed. Selling stocked goods restocks shop shelves. Work is taken inside its source building or wilds location: daily labor uses speed-scaled shifts, while contract positions keep fixed hours and salaries, employ NPCs, and can dismiss the player for missed shifts.
- Validates schema versions, required entries, unique IDs, ranges, internal cross-references, and item references for starting gear, recipes, and technique manuals.
- Generates all nine core attributes with numeric values and D/C/B/A/S potential grades, every registered elemental affinity (grade/value/XP/learning/resistance/comprehension), and a Spiritual Root with grade, value, and fixed neutral/leaning composition.
- Supports single-origin and parent-lineage generation. Lineage mode resolves dominant ancestry, per-trait parent influence, grade inheritance, skipped-generation traits, race-pair compatibility, outlier tiers, lifespan, senses, movement, and species-specific anatomy.
- Builds a shared Character model with ancestry, society memberships, inventory, learned techniques, anatomy node state, cultivation methods, realm state, and history. NPC state reuses the same Character type.
- Implements data-driven meditation, Qi recovery, cultivation-method switching, and breakthroughs across the configured Mortal/Body Tempering through Immortal realms. Meditation Qi intake and maximum-Qi growth scale with Spiritual Root grade/value, Qi Control, Spiritual Essence, Constitution, Insight, Divine Sense, and the active method's recovery/capacity multipliers, so a full-capacity meditation still deepens the Dantian. Each learned method receives a permanent grade-range talent roll (D 0.05-0.25x through S 8-12x, with C as the 1.0x baseline); cultivating with no active method is 5% effective. Breakthrough Qi costs scale 2x per minor stage, 10x when entering a standard major realm, and 100x from Body Integration onward. Realm entry also applies data-driven Qi growth (7x standard, 50x advanced) and permanent core-attribute multipliers (3x standard, 10x advanced) while preserving separate base and method-tied values. A persistent 0-100 breakthrough difficulty uses an exponential success curve, rises after failures, and can be reduced by typed breakthrough pills and treasures. Breakthroughs spend current Qi without refilling it and split attribute gains between permanent base values and active-method-tied values.
- Derives Physical HP, Soul HP, Body Defense, Soul Defense, attack speed, movement speed, Qi power, soul power, stamina, and combat Qi recovery from attributes, grades, method state, and anatomy efficiency.
- Implements the pure combat rules prototype: separate Physical/Soul HP, two-phase speed-ordered exchanges with a pending faster strike, defensive reactions, evade/parry/Quick Defense, flee pursuit, stagger, momentum transfer, per-exchange Qi/Stamina recovery, weighted anatomy damage, and immediate defeat checks.
- Provides a screen router with Main Menu, Character Creation, Character Sheet, Inventory, Crafting, Cultivation, Sparring, and World screens, plus a shared jade/gold theme. The World screen is a scene host for an isometric realm atlas, the walkable town, walkable wilds, interiors, and road transit. A compact HUD, Ledger/Routes drawers, and a bottom dock keep Civic, Journal, Organizations, Events, Directory, loot, and active work reachable; the scene scrolls above the dock so its buttons never fall off-screen, and the town-map footer always shows its Walk to door / Enter actions. Building interiors expose their shops, taverns, exchanges, and hiring boards; NPCs are labelled on the town map with hover details and a People Here list; the Conversation modal has visible Close buttons; loot supports partial quantities; and inventory rows disambiguate same-name items by item or instance id.
- Adds a Main Menu **Debug Tools → Combat Sandbox** for isolated combat testing: both fighters' stats/resources are editable, each side's Phase 1 intent and attack/defense techniques can be selected manually or delegated to the AI, and exchanges resolve as Phase 1 followed by a Phase 2 reaction prompt for the slower fighter when both sides attack. Flee uses a pursuer choice with an uncatchable-speed threshold and a caught-escapee critical hit. The sandbox log is a compact three-line report per exchange and clears every two exchanges; raw post-mitigation damage can be toggled on.
- Adds **Debug Tools → Master Mode**, which reuses the New Game character-creation flow but exposes the draft before play. Attributes, potential grades, age/lifespan, Spiritual Root, and elemental affinities are editable, and the player can grant any configured items, combat techniques, and cultivation methods (including one-click "all" buttons) before beginning the journey. The mode is persisted with the save and adds a Cultivation-screen Qi Sandbox that increases current and maximum Qi by any entered amount.
- Sparring is entered through a specific training-arena trainer rather than the main navigation. The trainer uses their own character, combat style, technique list, and AI tier; the screen shows the fighting group, style rank, and end-of-bout style XP. The workspace fits the remaining window height, the action list and log scroll independently, Phase 1's Resolve exchange button is pinned, and HP/soul bars are inline so fighter cards stay compact. Seven data-driven combat styles (Bare Fist, Sword, Spear, Dagger, Fire, Water, Lightning) provide matching-weapon/element bonuses, trainer-capped rank progression, and rank-gated techniques.
- Persists a versioned JSON save slot (`saves/slot1.json` by default, or `TERRA_SAVE_DIR` when provided) with character, inventory, ancestry, anatomy, society, combat-style progress, activity origin, method talent rolls, breakthrough cost/difficulty/aid state, and world state. The main menu Continue button loads it.
- Adds domain smoke tests covering registry loading, cross-registry validation, all-subrace generation, lineage generation, incompatible pairings, meditation and realm multiplier scaling, method talent/cost/difficulty rules, realm attribute multiplication, derived stats, and save/load round trips.

Numeric ranges, grade odds/multipliers, and Spiritual Root composition odds in the starter JSON are provisional tuning values. The broader architecture and mechanics decisions are in `Xianxia_RPG_Architecture_and_Mechanics_Specification.txt`; remaining implementation work is in `Xianxia_RPG_Master_Functionality_Tracker.txt`.
