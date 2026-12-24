# Isometric v4 implementation plan

This branch (`isometric-v4`) builds on the v54 owned-land farm work and advances the
three requested priority items together with the world-traversal, social/NPC-life,
and crafting-UI additions. Persistence stays additive: save schema v55 adds defaulted
fields/migration without rerolling pre-existing gear, shop stock, farm grids, crafting
knowledge, or instance state.

## Priority items

### 1. Farm and homestead polish

- **Pond irrigation:** when an owned property has a ready pond, the daily farm tick
  adds pond moisture to every existing bed before crop growth is evaluated. The Home
  farm panel and pond summary describe the irrigation bonus.
- **Owned-land harvest storage:** harvest yield from an owned-property farm grid goes
  directly into that property's storage (respecting parcel capacity, with pending-loot
  fallback only when storage is full). Town farm buildings keep the existing loot pile.
- **Farm tooltips and batch care:** the farm grid tooltip shows estimated days to
  maturity using the existing `FarmSystem::estimatedDaysRemaining` rules. Batch
  selection gains a "Needs care" preset (dry crops, heavy weeds, or pests) alongside
  ready/dry/empty selections.
- **Legacy cleanup and Home polish:** legacy home-crop commands remain compatibility
  shims, while the active path is the per-bed farm grid. The Home overview shows
  storage use/capacity, pond irrigation status, and clearer facility operation status.

### 2. Real-world group encounters

- `PendingBattle` gains a persisted-in-memory group setup (enemy units, enemy
  formation, archetype, terrain/weather, boss phases, loot contexts).
- World hunts can field a true pack instead of chaining one duel per animal. Bandit
  lairs and dangerous road/travel encounters can field guards/adds through the same
  encounter layer.
- Auto-resolve uses `EncounterEngine::resolve` for group battles. Manual group fights
  use the primary duel and then resolve the remaining squad through the group engine;
  the World encounter banner shows unit count/formation and the group log/result.
- Reward/defeat branches stay shared with existing 1v1 outcomes so bounties, loot,
  suppression, site/clear flags, and injuries remain consistent. Signature drops are
  preserved.

### 3. Property and business economy

- **Site/Home flow and storage UX:** deposit/withdraw commands honour a quantity;
  the Home Storage tab gains per-row quantity entry and quick "all" actions plus a
  visible capacity/usage readout. Property overview keeps access to farm, pond, staff,
  and facility operations from the entered Home.
- **Stall supply chain:** a stall can be tied to an owned property in the same town.
  With a steward hired, daily auto-supply moves stored goods into the stall up to a
  configurable per-item target. The market panel selects the supply property/target
  and exposes the toggle.
- **Staff automation:** stewards continue buying food to the property; maid/steward
  wages and stall auto-supply remain automatic daily ticks. Home shows the current
  automation settings and latest receipts.
- **Facility economy:** income facilities record last/lifetime payouts, show per-day
  estimates in Home, and include a steward automation bonus. Ledgers remain additive
  save fields (defaults apply to old saves).

## Added features

### World traversal

- **Free-roam intercity wilderness:** `WalkWorld` can cross into neighbouring regional
  terrain (using an unrestricted regional path over generated cells) and switch the
  active region/wilderness context when crossing the border, instead of forcing a
  transit-only handoff. Transit remains available for long-distance roads/waystations.
- **Seamless zoom:** the realm atlas uses cursor-anchored multiplicative zoom; local
  and wilds maps zoom around the cursor; interiors gain wheel zoom and drag panning.
- **Isometric interiors:** the interior view renders rooms as isometric diamond floors
  with low walls/extrusion, click hit-testing transformed through the same projection,
  and maintains room labels/current-room highlighting.

### Social / NPC life

- **Editable wills with sibling consequences:** Character Sheet Family lists every
  eligible spouse/child/family heir with an editable percentage, enforces a 100% total,
  and succession distributes explicit sibling/kin bequests. Siblings left out or given
  less than the named heir react (favor/relationships/events).
- **Relationship-driven family events:** family births/family pulse events key off
  spouse/family bonds and favor; periodic household events reward warm relationships
  and reflect estrangement.
- **Organization politics:** organization world state tracks patron/rival influence,
  political stability, last power shift, and last political event. Weekly ticks compute
  influence, allow rival challenges/power shifts, and let stability affect project
  contributions/public standing. Members can spend coin/favor to back the patron or
  rival from Organizations > Projects, changing influence/favor/stability.
- **Autonomous NPC decisions:** mind scoring adds `organize`, `care`, and `trade`
  intents alongside survival/work/socialize. Application updates organization
  contribution, family bonds/mood, or modest side income, with persisted plans.

### Crafting UI

- **Rune-channel and quench controls:** forging minigames expose rune essence/resonance
  controls for rune plans and quench medium/timing controls, evaluated through the
  shared `CraftingMinigames` rune/quench functions instead of only a raw marker.
- **Auto-craft / auto-forge execution:** unlocked recipes get a quantity selector and
  explicit Auto-craft/Auto-forge action that executes up to the requested count with
  the existing focus/efficiency model and stops on failure/materials.
- **Full timeline placement:** a batch timeline lists selected lots in placement order
  with per-lot sliders/numeric placement, smelt/quench target markers, and an evenly
  space helper, making the 1..10000 placement order fully visible and editable.

## Persistence and verification

- Bump `SaveManager::SchemaVersion` to 55 with `migrateV54ToV55` adding defaulted
  fields for owned-property income ledgers, stall auto-supply settings, and
  organization politics. Parsers accept absent fields so older saves keep existing
  state untouched.
- Add focused CTest coverage in TerraCore/TerraCultivation/TerraWorld for pond
  irrigation + storage harvest, group world battles, stall supply/facility ledgers,
  border crossing/zoom projection helpers, will sibling consequences, org politics,
  autonomous intents, rune/quench evaluation, and v54->v55 migration.
- Build `TerraRPG` plus all four test targets, run CTest and the 11-stage UI smoke,
  update `change_log.md`, then commit and push `isometric-v4`.

## Status (completed 2026-12-23)

- All planned items above are implemented on branch `isometric-v4` with save schema **v55**.
- Verification: Release build of `TerraRPG` and all four test targets succeeded; `TerraCoreTests` 13,888, `TerraCombatTests` 924, `TerraCultivationTests` 841, `TerraWorldTests` 719 checks; all four CTest suites pass; 11/11 UI smoke stages pass.
- Documentation updated: `README.md`, `change_log.md`, `SESSION_CHANGES.md`, `Xianxia_RPG_Architecture_and_Mechanics_Specification.txt`, and `Xianxia_RPG_Master_Functionality_Tracker.txt`.

## Tier 0-4 content and combat expansion (completed 2026-12-24)

- **Catalogs/content:** split flat catalogs `data/items/expansion_tier_0..4.json`, `data/techniques_tier_0..4.json`, and `data/methods_tier_0..4.json` merged before validation; 250 weapons (50/tier), 250 techniques (50/tier), 120 methods (24/tier), 370 manuals, 8 new styles (Saber, Staff, Halberd, Fan, Whip, Claw, Hammer, Twin Blades), 8 new item templates, and `data/weapon_profiles.json` (11 profiles). New weapons/techniques enforce `requirementsFactor == 1.0`; method requirements stay within tier expected attributes (5/15/45/135/405); all styles cover all four bands and have tier-4 legendary showcase weapons.
- **Speed/chain combat:** round speed = base attack speed x weapon profile speed factor (effectiveness-scaled) x bounded non-stacking movement/travel-art factor; momentum and skill speed excluded; `combatSpeedBonus` stays skill-speed only. Faster side gets `clamp(floor(fast/slow + epsilon) - 1, 0, maxExtraTurns)` extra attacks (default 5, 0 uncapped). Every faster-chain attack triggers its own Phase 2 reaction; Attack Through only on the final attack. Manual/auto/group/debug paths share `CombatSpeedRules`; auto-bout and group encounters resolve chains with resource/end checks and retargeting on death; HUD/verbose output shows speeds, ratio, and extras.
- **Profiles/acquisition/legacy:** fan damage factor exact `0.9525` (0.55 physical + 1.15 x 0.35 soul); profiles sword 1.00/1.00, spear 1.08/0.92, dagger 0.72/1.35, saber 1.22/0.85, staff 0.88/0.88, halberd 1.38/0.72, fan 0.9525/1.15, whip 0.82/1.22, claw 0.93/1.12, hammer 1.55/0.65, twin_blades 0.78/1.30. Trainer `techniqueOffers` are style-less only (loader rejects style-gated offers); direct lessons require payment/favor/requirements and grant no style XP/rank. New content is wired through Azure stock/auction, libraries, trainers, loot (`exp_vault_t3_relics`, `exp_vault_t4_showcase`), and hidden sites (`exp_azureseal_vault`, `exp_ascendant_armory`). Legacy weapon stats/technique goldens/methods/towns/loot/templates stay intact; `nascent_star_blade`/`starfall_blade` keep stats with whitelisted `powerBandOverride` labels. Legacy movement/training classification stays on `powerMetricVersion` v1; expansion uses v2 (`technique:movement:v2`, `technique:training:v2`). No save schema bump (v55); computed bands never serialized; old saves/gear/stock/farm/crafting not rerolled.
- **Mortal drill names:** the twelve tier-0 training drills use plain conditioning names from the body-part table (Grip & Curls, Squats, Planks, Deep-Breath, Neck Bridges, etc.); IDs/shares/rates are unchanged, manuals inherit the names, and refined tier 1-4 drills keep their cultivator names. A core audit pins all twelve names.
- **Verification:** all targets build; Core 23,605, Combat 1,237, Cultivation 841, World 719 (26,402 executed checks total), all four CTest suites pass; UI smoke 11/11 stages (direct3d11, 378 textures). Documentation updated (`README.md`, `change_log.md`, `SESSION_CHANGES.md`, `ISOMETRIC_V4_PLAN.md`, architecture specification, functionality tracker).

