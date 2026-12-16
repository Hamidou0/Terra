# Terra — Latest Change Log

_Last updated: 2026-12-15 (anatomy physical health v4: part outputs, weighted combat, travel skills; branch isometric-v3)_
_BRANCH: `isometric-v3` - Save schema: **v48** - Tests: **14,819 deterministic checks passed, ctest 1/1, UI smoke passed**_

## Anatomy physical health v4 — part HP, weighted outputs, travel skills

- Physical health is now derived from anatomy: `physical% = clamp(1 − Σ lostFraction_i × vitality_i)` (heart 2.0 lethal at ≤50%, torso 0.5, arms 0.1, legs 0.15…), baseline part HP 50 growing with per-part health training. The old critical-product × body-average HP formula is gone; `DerivedStats` HP is now just an adapter scale. Injury threshold raised to 0.95 (sub-95% damage persists), 0-HP parts become **dismembered** and are skipped/redirected by targeting (healing restores them).
- Every body part carries `strengthOutput`/`dexterityOutput`; global Strength/Dexterity/Constitution/Stamina are **presentation-only means** of parts. Combat damage uses additive weighted part output per skill/weapon (`base × (strengthShare·S + dexterityShare·D)`, condition applied once per part) — flat `+strength`, min-anatomyCondition scaling, and weapon scaling-attribute duplication removed. Lockpicking/door-force/stealth/carry/body-speed/job checks read explicit weighted profiles. **Deferred:** multiplicative S×D for future legendary skills (note only, per plan).
- Physical XP routes to parts (explicit `bodyXpShares` on techniques/activities, even split otherwise); methods gained data-driven **gain multipliers** for global attributes, body parts, and (stored for later) soul parts. Breakthrough gains distribute to parts.
- Travel: persisted selectable travel skill with auto-learned **running** and wing-gated **flying** (legs/wings condition taxes speed), mounts override on-foot skills, transit records the chosen skill, character sheet has a travel-mode selector and an outputs/dismembered anatomy tab. Duel/auto-bout owners sync anatomy every exchange so wounds affect subsequent attacks; sparring logs now report raw applied damage.
- Save schema **v48** (anatomy output fields, travel selection; defaults-only migration from v47).

## Town polish: flat tiles, spacing, speed, background populace, wild beasts

- **Flat ground tiles**: `tools/standardize_sprites.py` now paints ground diamonds procedurally (solid tinted base + seeded speckle + tiny non-directional motifs — grass blades, ripples, pebbles, plank seams, crystal sparkles; no rims/side faces) instead of squeezing pack slices. All 200 ground-class textures (town grounds, 24 terrain kinds, 38 biomes) regenerated flat at 64×32 with the same palettes/tints and manifest flags. Also fixed the stag sprite crop (was two 32px frames; now one) and added badger + tinted spirit-beast critter sprites (ironhide boar, stormwolf, spirit stag, crag badger).
- **Spacing**: generated towns now keep **two empty cells** between footprints (Chebyshev gap ≥3) as the default attempt tier — no per-building relax-to-touching; attempts walk the size ladder first (villages up to 34×24, cities 40×28) and only then relax to one empty cell, then the legacy fallback. Border margin 3 at gap 3, majors ring widened to [3..10].
- **Speed**: `townSpace.minutesPerCell` is now a double, set to **0.5** in balance.json (max walk multiplier 2.5) — town walking is ~2× faster (0.5 s/cell at base) and ETA labels use the double value.
- **More houses**: +4 residences per town (Green River 8, Cloudstep 7, Stonebridge 7, Azure 9), all placed by the layout engine.
- **Background populace** (`data/populace.json` + `systems::PopulaceEngine`): deterministic lightweight townsfolk per town (tier counts + per-town overrides, xianxia name pools, 8 roles with workplaces/hours/org policies/dialogue). They are **not** full NPCs — no Character at rest, no tick AI — but they stand on shared `PlacePopulation` anchors (cached per town/hour/player cell in `TownMapPanel`), appear in People/interior lists, talk through a canned-topic modal (`drawBackgroundNpcDetail`), and are **attackable** through the existing pending-battle flow (`background_npc` kind): materialized deterministically, win = loot pile or wealth purse + 12 notoriety + org-member favor penalty + kill tombstone, lose = injury/gold loss.
- **Wild beasts** (`systems::WildlifeEngine`): authored wilds and generated wilderness (non-cave) spawn deterministic real actors — packs of boar/wolf/stag/deer/badger plus tinted spirit variants — on reachable cells away from entrances. New species `badger` and `crag_badger` added across animals/enemies/loot tables; animals gained optional `sprite`/`tint`/`description` fields. Beasts render in place of the old decorative critters, are hoverable/clickable (inspector "Wildlife" lists too), inspectable in a modal, and attackable (`wild_beast` pending battle): win = profile loot + fame/bounty + kill tombstone, lose = injury. Track-only species still hunt via LookForTarget.
- **Save v47**: `backgroundNpcDead` and `wildBeastKills` tombstone maps (migration defaults empty; respawn windows 7d/3d enforced at lookup). Actor ids are prefixed (`bg:`, `beast:`, real NPC ids) and `WorldScreen::openActor` dispatches to the right modal.

## Place layout engine — generated towns with roads, zones, and NPC anchors

- New shared primitives (`src/systems/PlaceLayout.*`): deterministic seeded grid, exhaustive candidate scoring, BFS distance fields, Prim MST, heading-state A* path carving, value-noise fields, reachability. `GridPoint` moved here (re-exported by `TownMapEngine.h`); `PlacePopulation` binds NPCs to layout anchors deterministically (preferred door → hash walk → spiral fan-out, never on the player cell, never two on one fan-out cell).
- `TownLayoutEngine` generates every town (Green River's explicit map retired; its per-building hours migrated into `data/towns.json`, `town_maps.json` now empty): classification by service (shrine/farm/residence/major), footprint hierarchy by kind, tier size ladder, plaza + E/W baseline gates plus up to two travel-neighbor gates (max 4), majors placed exhaustively in a plaza ring, MST connector roads with loop edges, residences fronting roads, farm garden rows, value-noise garden/dirt filler (arid profile via optional `layoutBiome`), then validate-and-repair (street-adjacent orthogonal doors, plaza reachability of doors+gates). Legacy grid-lot layout retained inside the engine as last-resort fallback (no shipped town uses it — asserted in tests).
- Canonical doors: `TownMapEngine::buildingDoorCells` is orthogonal-only, south midpoint first (matching the painted door); `doorApproach`, `EnterBuilding` adjacency, and registry validation all use it. New games spawn at `townSpawnCell` (plaza-adjacent street); `GameSession::load` and town entry clamp stranded positions to the nearest walkable cell (indoor saves untouched; `SaveManager` round-trip unchanged). Wander roll now uses `stableSeed` instead of `std::hash`.
- Click-to-talk: `WorldScreen::openNpcConversation` is the single modal entry point (Directory/People/interior Speak refactored onto it). Town, authored-wilds, and generated-wilderness markers are clickable via shared screen-space hit-testing (`NpcMarkerHit.h`: generous circles, nearest wins) with hover highlight, hand cursor, "Click to talk" tooltips, and click consumption (no walk/building bleed-through); visitor inspector rows are clickable buttons on wilds/local panels. Town NPC stand cells now come from `PlacePopulation` anchors (doors/plaza/gates) instead of per-panel hashing. Town filler gains a real `dirt` kind (texture + tint).
- Tests: gate/plaza/dirt/spawn/door invariants per town, generated-layout determinism + no-fallback proof, `PlacePopulation` slot checks, spawn walkable, load clamp with a stale-position save; ASCII layout dumps printed in the test log for review. 10,159 checks pass; town smoke screenshot shows the clustered generated Green River.

## Pixel-art resource replacement (Forest + Cave packs, all-biome coverage)

- New `tools/standardize_sprites.py` (census/contact/import modes) standardizes the packs in `assets/sprites/` (raw packs now git-ignored; only derivatives ship) into canonical names in `assets/ui/`: flat diamond tiles → 64×32 with inscribed-diamond UVs, upright sprites → alpha-trimmed bottom-aligned squares, item icons → 64×64. Slice packs were identified from numbered contact sheets (`build/audit/`): Forest flat sand/water slices, Cave flats/decorations/minerals, isometric-tileset dark-cave/crystal flats, Forest trees (pine + dead).
- Coverage: all 38 biomes and 24 terrain kinds plus town grounds now resolve to pixel-art diamond tiles — direct thematic sources where the packs have them, and palette-tinted neutral flats for exotic biomes (lava, snow, bone, cloud, ash…), so future biomes without a mapping simply keep their generated fallback. 200 manifest entries carry the new `diamond` flag; 222 carry `nearest` (pixel-art scale mode, set via `SDL_SetTextureScaleMode` in `Assets`).
- Rendering: ground passes in town/generated/authored/realm panels sample diamond tiles with edge-midpoint UVs (town diamond tiles draw at white tint instead of the near-white palette multiply, with the palette fill kept under transparent corners in flat view). World sprites replaced: pine/dead trees, broadleaf, rock/crystal/mushroom clusters, cave mouth (mine entrance/archway), peak marker; broadleaf picker variant count adjusted to 2. Critter idle frames (boar/wolf/stag) appear as ambient wildlife in generated/authored wilds. Item icons (118: animated-pack statics + explicit no-background matches) render in inventory and loot rows via `visuals::itemIconName` (exact matches, then category pools), falling back to text when absent. Walls/roofs/farm soil/overlays/paper keep their generated textures (no pack equivalents). Loader now reports 373 textures.
- Attribution/licensing recorded in `assets/ui/ATTRIBUTIONS.txt`; cubes from the packs are intentionally not used as flat ground. Note `tools/generate_textures.ps1` still regenerates the old painted set into the same filenames — do not re-run it without re-running the import afterwards.

## Generated wilderness walking: authored-wilds model

- Generated-wilderness movement is now a literal copy of the authored-wilds mechanics: the panel-local `TownWalkController` is the source of truth while walking, seeded from the persisted player cell on area/layer change (entrance fallback), advanced in `draw()` with the same 0.12 s/cell speed floor, and commits compare against `lastCommittedWalk_` with no active/arrival gating. Clicks use authored-style `screenToCell` hit-testing (the old nearest-centre `hoveredCell` gate is gone), WASD/arrows move one cell, and the marker interpolates from the controller through `worldToScreen` like authored panels (the generated marker previously skipped the projection transform).
- Each committed cell goes through the new `GameSession::commitLocalWalkCell`, which sets the player cell with no path recomputation and rolls the existing per-cell travel encounter (0.8% surface/peak, 1.2% cave → `resolveTravelEncounter(town, 0.5)`: bandit/beast pulse fights or the five ambient travel events). A non-empty encounter stops the glide at that cell and shows its message; walking is blocked while a pending battle or a timed activity is active. Per-step clock minutes and attunement from the old `WalkLocal` write-back are gone (authored parity); `WalkLocal` remains in the domain but is no longer used by the UI. No save-schema change: `localPlayerX/Y` already persisted.
- Tests: 4 new checks for `commitLocalWalkCell` (moves to a walkable cell free of time cost when no encounter fires, rejects impassable ground, no-op outside generated wilderness); 6,309 checks total, ctest 1/1, UI smoke passed.

## Wilderness rendering optimization + unified gliding movement

- The generated-wilderness, authored-wilds, and realm-atlas panels now use the same two-pass ground rendering as town: pass 1 draws only textured quads grouped by texture (cached order, fill only as missing-texture fallback; unwalkable darkening and atlas Qi brightness folded into the quad tint), pass 2 draws outlines, sprites, water shimmer, lava flames, hazard tints, and marks in painter's order. This removes the fill→texture→outline alternation that broke ImGui batching in the SDL_Renderer backend.
- Movement is unified on the transient real-time walk controller: generated wilderness now glides cell-to-cell like town/authored wilds (marker interpolated), with each committed cell written back through `WalkLocal` so clock minutes, encounter rolls, and attunement stay in the domain per step. Authored-wilds glide speed is floored at 0.12 s/cell so high walk multipliers no longer make it effectively teleport.
- Authored-wilds position now persists: each committed cell is recorded via `setWildsPlayerCell` (location-keyed) in save schema **v46** (v45→v46 migration defaults to no saved cell), and re-entering a location resumes there instead of at the entrance when the saved cell is walkable. `WalkLocal`'s per-step cost/encounter logic is unchanged.
- Verify in-game with **F3** in generated wilderness, authored wilds, and the atlas (draw commands should drop sharply vs. before); the smoke screenshots only cover the town view.

## Town FPS fixes + mechanical file splits

- Town draw commands measured with the F3 overlay dropped from **1,055 to 296 per frame**. Main causes fixed: every textured quad also drew a redundant untextured fill first, which alternated null→texture per cell and broke ImGui batching in the SDL_Renderer backend (town ground now draws only the tinted texture, grouped by texture; walls/roofs/farm soil likewise, with windows/door details moved after the textured faces). All map panels (town, generated wilderness, authored wilds, realm atlas) now cull cells/buildings fully outside the canvas instead of building vertices/commands for them.
- Simulation catch-up in the app loop is capped at 2 world-clock ticks per frame (backlog beyond one tick is dropped): after a hitch the game clock slips slightly instead of spiralling through accumulated hourly/daily burst work on the render thread. Simulation and rendering remain on the single main thread by design (deterministic seeded RNG and synchronous command results depend on it); the F3 overlay (renderer driver, FPS, frame ms, draw commands) is the tool for verifying steady-state frame cost.
- Mechanical file splits (no behavior change): `GameSession.cpp` 10,793 → 9,388 lines by extracting `GameSessionWorld.cpp` (region/local-area/environment accessors + travel map nodes), `GameSessionDaily.cpp` (NPC location updates, employment, day rollover, minds, distant summaries, gossip spread, letters/requests), and `GameSessionInternal.h/.cpp` (shared helpers). `WorldScreen.cpp` 4,590 → 4,214 lines by extracting `WorldScreenNpc.cpp` (conversation window, gift picker) and `WorldScreenInternal.h/.cpp` (building/NPC/activity lookup helpers). `Tests.cpp` was deliberately not split yet — its blocks share locals declared in `main()` scope, so splitting needs a context-struct refactor rather than a mechanical move.

## Unified local view; world navigation from anywhere

- Town streets, generated wilderness (town-attached regional cells), and authored wilds now render under one Local view with a shared header: place name + kind/layer, a **World map** button (opens the regional atlas without changing game state), and a **Routes** button. The generated-wilderness panel's old "Leave to atlas" state-changing button is now "Exit wilderness" (explicit exit only; no longer needed for navigation).
- `WalkWorld` no longer rejects while inside either wilderness kind ("Return to the regional map first" is gone): walking to another atlas cell implicitly leaves the local map, starting from the regional/authored cell underfoot (authored locations now sync the regional cursor on entry via `TravelToLocation`, which also clears stale local-area state — previously it could leave `inLocalArea` set).
- The atlas inspector's Walk/Enter buttons work from inside a local map: Walk targets any cell (implicit leave), Enter on the current town cell returns to town, Enter on the current wilderness cell reports you are inside it, and entering a place from the atlas now snaps the view to the Local scene instead of stranding the player on the atlas.
- Added domain checks: walking the regional map from inside generated wilderness and from an authored wilds location both leave implicitly and succeed.

## Town map performance (vsync, grouped texture draws, cached static data)

- The render loop had **no FPS cap and no vsync**: `SDL_CreateWindowAndRenderer` without `PRESENTVSYNC` plus a polling busy loop burned a CPU core and amplified every per-frame cost. Vsync is now enabled at startup; the renderer driver (`direct3d11`, accelerated) and vsync state are logged.
- Added a performance overlay toggled with **F3** (or `TERRA_FPS=1`): FPS, frame ms, draw commands, vertices/indices, and loaded texture count (previous frame's ImDrawData). Town screen measured ~1,055 draw commands/frame before grouping.
- `TownMapPanel` caches all static per-town data once per town/view/assets change: per-cell texture/phase/mirror/tuft values and resolved texture IDs, ground cells **grouped by texture** (330 per-cell texture switches → a handful of binds; ground diamonds don't overlap so reordering is safe), pre-sorted building cells for drawing and hover hit-testing, door approaches per building, and walkable cells. Per-frame scratch vectors (NPC markers, depth items, occupancy) are reused member buffers with no steady-state allocation; roof colors/phases are precomputed.
- `LocalAreaPanel`, `WildsMapPanel`, and `RealmMapPanel` gained the same per-cell texture/palette caches (ground + sprite texture IDs, phases, hazard overlays), removing per-cell string building, registry lookups, and texture-map finds from the frame loop.
- Note: builds under `C:\Users\hamid\OneDrive\...` intermittently fail with transient missing-header errors under parallel MSBuild (OneDrive file locking); `--parallel 1` is reliable.

## PNG loading fixed (textures now actually render) + diagnostic test marks

- Root cause of "wilderness/town textures don't show": the vcpkg `sdl3-image` build had **no PNG support** (no libpng), so every `IMG_LoadTexture` failed with "Unsupported image format" and `Assets` silently fell back to flat/vector drawing. Verified with a standalone probe against the DLL before and after the fix.
- `vcpkg.json` now requests the `png` feature of `sdl3-image` (pulls in `libpng`); reconfigure with `cmake --preset windows-msvc`. The loader now logs the resolved asset root, loaded count, and per-file failures (`[assets] loaded 252 textures from …` at startup).
- With textures actually loading, town ground/roof/wall and farm soil surfaces switched back to palette-multiplication tinting (their textures are near-white by design), restoring the dark ink palette with texture modulation instead of a washed-out white overlay. Authored-wilds fallback grounds use the same multiplication.
- Temporary diagnostic marks: magenta dashes + cyan dots stamped on all grass/forest tiles (34 files: `ground_grass*`, `terrain_forest_*`, and the verdant biome tiles) via `tools/add_test_marks.ps1`, so loading can be confirmed at a glance in town gardens, authored wilds, generated wilderness, and the atlas. Remove them with `tools/generate_textures.ps1` (note: that also regenerates any hand-edited tiles).

## Per-kind wilderness terrain tiles and object sprites

- Every local wilderness cell kind now has its own ground texture instead of reusing the biome tile: trail, water, forest floor, rock, lava, cave floor, mushroom, crystal, sand, snow, ash, bone, cloud, ruins, exit, cave mouth, and peak trail, plus flower, field, garden, resource, hive, camp, and waystation for authored wilds. The generator produced 72 terrain tiles (24 kinds x 3 variants) with dedicated painters (worn trail with footprints, mushroom floor with caps and moss, glowing lava cracks, cave gravel, flagstone ruins, stone-step peak trails, and more).
- Added 21 transparent object sprites (pine/broadleaf/dead trees, rock and crystal clusters, mushroom cluster, cave mouth arch, peak marker) drawn foot-anchored on tree, rock, crystal, mushroom, cave-mouth, and peak-trail cells, with the previous vector shapes kept as fallback. Water and lava cells now use the animated shimmer/flame helpers.
- `ui::visuals` gained `terrainTextureName` and `spriteTextureName` deterministic pickers. Local cells fall back terrain → overlay → biome → flat color; realm-atlas hazard cells now use the generated overlay textures (lava/mud/void/snow/water/crystal/ash) through a hazard mapping.
- Texture set grew from 157 to 250 generated tiles; `visuals.json` is regenerated by the script as before.

## Loot and inventory amounts, stronger wilderness textures

- The loot panel now shows a take-amount field for every entry with more than one unit, including currency, and keeps the remainder in the pile; the pack side gained a per-row drop-amount field wired to `MoveToLoot`.
- The inventory detail panel gained a drop-amount field plus Drop all for stackable items; dropping still deletes the item for now.
- Amount fields are now a shared `amountInput` control: a wider writable field with `-`/`+` steps, a visible `value / maximum` readout, and `1 / Half / All` shortcuts in the inventory (the loot rows keep the compact field and steps).
- `RemoveItem` reports how many units were removed.
- Biome textures were regenerated with stronger accent/shadow contrast, and the ground overlays in the realm atlas, local wilderness, wilds, town map, farm beds, roofs, and walls were raised in opacity so the detail is visible.
- The realm atlas gained a Textures toggle and shows how many world textures are loaded.

## Living biomes texture pass

- Textures are now wired into the wilderness: `RealmMapPanel`, `LocalAreaPanel`, and `WildsMapPanel` receive `Assets` and overlay ground textures per cell, with flat-color fallback when a texture is missing.
- The realm atlas and local wilderness use the cell's or area's biome id; authored wilds map cell kinds to grass/water/stone/dirt families.
- `generate_textures.ps1` now reads `data/biomes.json` and derives a palette and motif per biome, painting grass, leaves, bamboo, blossom, fungus, rock, sand, water, marsh, ash, bone, crystal, magma, dream, snow, or void. It generates three variants for each of the 38 biomes (114 tiles) plus 24 terrain overlays, extra town grounds, and a second farm soil, for 157 textures total.
- The script rewrites `assets/ui/visuals.json` from the generated files so the manifest cannot drift from the asset set.
- Added `ui::visuals::biomeTextureName`, `groundTextureName`, and `overlayTextureName` for deterministic variant selection, with mirrored UVs per cell to break repetition.

## NPC homes, organization chapters, and richer tile textures

- Added a `residence` service type with 4-5 homes per town (farmhouse-style interiors) and organization halls: the Green River Clan Hall and Azure Cloud Shrine in Green River, the Azure Cloud Outpost and Ember Forge Branch in Cloudstep, and the Ember Forge Outpost and Azure Cloud Chapter in Stonebridge. The existing city buildings remain the organizations' headquarters, and town buildings carry an optional `organizationId` shown in the building detail panel.
- Household assignment at town content load gives spouses a shared home, children their parents' home, and spreads everyone else deterministically across the town's residences. Newborn NPCs inherit a parent's home, and the town map spreads unresolved NPC locations across walkable streets instead of stacking them on the plaza.
- Regenerated the world textures at 128 px with multiple variants (grass a/b/c, pavement a/b, rock a/b, dirt, water, roof tiles, plaster, wood, farm soil). Ground, roofs, walls, and farm beds now draw a palette fill plus a lightly tinted texture overlay, and each map cell picks its variant and mirrored UVs deterministically, so the texture detail is actually visible instead of being crushed by the dark palette tint.
- Added a regression check that every town NPC's home resolves to a real building.

## Textured ink-wash world visuals

- `ui::Assets` now reads an optional `assets/ui/visuals.json` manifest (texture name, file, atlas columns/rows/frames/fps) and exposes frame UVs through `VisualFrame frame(name, index, timeSeconds)`. Every texture stays optional and falls back to the existing vector drawing.
- Added nine generated world textures (grass, street, stone, water, roof tiles, plaster, wood, farm soil) plus `tools/generate_textures.ps1` to regenerate them deterministically. Textures are high-luminance and low-contrast so the game tints them with the palette.
- New shared `ui::visuals` helpers: deterministic hashing, textured quads, animated flame, rising smoke, layered trees, robed figures, staged crop art, water shimmer, and flickering lanterns. Animation is driven by real time so it keeps moving while the world clock is paused.
- Town exterior (`TownMapPanel`): terrain textures with tint variation, animated water, garden tufts, textured roofs and walls with tile courses and ridges, night-lit windows, doors with lanterns, and chimney smoke/fire on forge, tavern, and farm buildings.
- Farms (`FarmPanel`): soil texture with moisture shading and procedural wheat/rice/spirit-rice crop art per growth stage, including ripe grain heads and spirit glow.
- People: the player and NPC markers are now small robed figures with facing, walk bob, and role colors; names, tooltips, and the People Here list are unchanged.
- Inventory rows gain a thin rarity accent underline for notable items.
- Assets are threaded through `WorldScreen` to the town map and farm overlay; no save-schema change.

## World immersion, fantasy biomes, and generated local wilderness

- The atlas no longer draws roads or nearby-ground links. It now renders the walkable Voronoi region around the current town, coloured by fantasy biome with an optional Qi overlay.
- Region cells carry a deterministic biome, Qi density, elemental lean, hazard, travel cost, and cave/peak access. Every in-region cell gets generated local wilderness; authored locations still override their cell's map.
- World walking is cell pathing through the region. It charges travel time per cell (weather/mount factors included) and can trigger travel encounters. Distant towns remain Routes/road travel, and the region border blocks cross-region walking.
- Local wilderness opens as a walkable generated map with surface, cave, and peak layers. Caves, mines, underground rivers, lava chambers, peaks, lakes, marshes, blight fields, dream valleys, and floating isles are data-driven in `data/biomes.json` (24 biomes).
- Local maps expose resource props (herbs, ore, fish, hives), prop-specific gathering costs, per-cell Qi/element, layer changes, and an environment inspector.
- New cultivation methods: Crimson Caldera Scripture, Tidal Mirror Scripture, Storm Sutra, and Bone Lotus Art. Moonlit Script now requires moonlight and is much stronger at night.
- Methods carry an `environment` profile: terrain, layer, time-of-day, hazard penalties, moonlight requirement, and Qi/element sensitivity. Cultivation previews, meditation gains, and the HUD read the local environment.
- Characters gain environment attunements (verdant, tidal, geomantic, cavern, volcanic, celestial, dream, umbral) that grow through practice in matching biomes and slightly improve method output.
- NPCs now simulate wilderness visits: some off-duty townsfolk head to real nearby region cells, and those simulated locations are drawn as visitor markers on generated and authored local maps.
- The World screen consolidates Town and Wilds into one context-sensitive **Local** tab (town streets, authored wilds, or generated wilderness) and keeps World / Routes.
- Sunlight, Yang, and Yin are now first-class environment conditions. Sunlight depends on time of day, weather, canopy, and layer (underground is always dark); Yang peaks by day, Yin by night, and biome element mixes give each place a cosmological lean. Moonlit nights add extra Yin.
- Methods carry Sun/Yang/Yin affinities. Ember Cycle, Crimson Caldera, and Astral Light favour Yang and sunlight; Moonlit Script and Bone Lotus favour Yin and are drained by daylight.
- Combat techniques can carry their own environment profiles (terrain, layer, time, Sun/Yang/Yin affinities). Flame Palm, Fire Serpent Palm, Blazing Soul, Shadow-Cut, Shadow Execution, Soul Lantern, Water Veil, Flowing Water Guard, Tidal Redirection, Thunder Lance, Heavenly Lance, Mirror Aegis, and Stone Guard scale their damage or defence with the local environment.
- Local maps, the cultivation screen, and sparring previews report the Sun/Yang/Yin state and the technique's environment multiplier.
- Save schema v45 persists world-grid position, region town, local area/layer/player cell, and environment attunements, with a v44 migration.
- Added `WORLD_IMMERSION_TEST_PLAN.md` and 36 new domain checks covering biomes, region walking, deterministic local generation, cave layers, gathering, visitors, environment methods, and save/load.

## Organization progression and social web

- Organizations now support open applications, invitation-only membership with a favor-gated contact, task cooldowns, promotion thresholds (service, reputation, loyalty, contribution), and promotion trial task chains.
- Rank perks include daily stipends paid from the headquarters town treasury, rank-shop stock/discounts, and a training-cost discount. Rank changes and exposure become chronicle events.
- Weekly organization projects (herb drives, patrols, trade routes, recruitment, fairs) are contributed to by NPC members and the player. Completion affects town stock, bandit pressure, festivals, public standing, and rival influence.
- Each organization tracks town influence, public standing, assigned functional roles (elder, steward, treasurer, enforcer), a patron, and an internal promotion rival.
- Visible service raises rival scrutiny; at maximum heat a concealed player is exposed and relations with rival organizations fall.
- NPC relationships now carry affinity, familiarity, derived tie state, and a separate last-event line. Gossip changes the listener's opinion of the subject rather than only adding a fact.
- NPC socializing is venue-aware: off-duty NPCs visit taverns, markets, libraries, or training grounds, and pair by affinity, shared organization, workplace, drive, and family. Affinity-driven courtship replaces purely random marriage; a small arranged-match fallback remains.
- Town-map NPC markers tween between home, work, and leisure destinations instead of teleporting when their schedule changes; hover details report the current place.
- NPCs can form mentor/apprentice ties; the town pulse reports courtships, apprenticeships, and organization changes. NPC details show the three strongest ties.
- Taverns now have a daily rumor board (one free listen, then a paid round), shared meals with present NPCs, and a town-crier digest.
- Interiors list the people currently inside with a Speak shortcut.
- Sparring uses compact physical/soul bars, one-line stamina/Qi/momentum and armor summaries, collapsible anatomy grids, and a bordered, scrollable combat log so actions stay visible.
- Combat exchanges now expose the actual anatomy node, target multiplier, critical/miss/block flags, pre-armor and absorbed damage. Sparring shows floating damage/soul/miss/block/critical text and card flashes.
- Rank shops sell the current rank's stock with the rank discount. Family dinners, lending coin/debt ties, and organization poaching/expulsion add more social and economic texture.
- Organization task tabs now respect the rotating posted board, with promotion-trial tasks always visible. Wilds inspectors expose habitat-appropriate hunt actions.
- The Ledger has a Society tab for courtships, feuds, mentorships, and organization projects/roles. NPCs now answer a "Their ties" conversation topic.
- Tavern tables offer dice and arm-wrestling games with once-per-day limits. Festival stalls add riddle, strength, and dice booths alongside the contest.
- NPCs can ask the player to mediate a feud; resolving it improves both sides' relationship. Invitation-only organizations now send written invitations once their contact trusts the player enough.
- Sparring shows the last-hit anatomy node for a short window, in addition to floating damage/critical text and card flashes.
- Weekly public exhibition bouts between capable NPCs now appear in the chronicle and leave rivalry/respect ties.
- Close correspondents can enclose a small gift in favor/business letters; the Letters panel exposes a Take enclosure action.
- Allied organizations now announce joint ventures and hostile ones trade influence accusations on a slow diplomacy pulse. Wilds inspectors show bandit/beast danger warnings from the town pulse.


## Interface layout fixes

- The Conversation modal is sized to the viewport and has an always-visible Close button at the top right and along the bottom, with a reminder that Escape also closes it.
- The World scene body now scrolls inside a region that reserves room for the bottom dock, so the Civic/Journal/Organizations/Society/Events/Directory/Loot/Routes buttons stay on screen. The town map footer (Walk to door, Enter, door status) reserves its full height so its last line cannot clip.
- Sparring sizes the combat workspace to the remaining window height, gives the action panel and combat log their own scrollbars, pins the Resolve exchange button, and draws physical/soul bars inline on one row each to shorten the fighter cards. Large text scales fall back to page scrolling instead of hiding actions.


## Training facilities and location consistency

- Physical training now charges an hourly facility fee. Town training halls cost `2 + town tier index` gold per hour and grant `x1.10 + 0.05 * tier` practice XP. Wilderness practice is free at x1.00.
- Homes can build a **Training Room** (grade 1-3). Each hour costs 1 gold in upkeep and grants `x(1 + 0.20 * grade)` practice XP; upgrades cost 90 gold times the current grade. Grades and the active training multiplier persist in save v44.
- Town and owned-property training show their venue, fee, and XP multiplier before starting, and projected gains include the multiplier.
- Training in the wilds is available from any outdoor location via **Train body (2h)** alongside **Meditate (2h)** and camping. Camping now records the wilds location instead of the town id.
- Town and wilds are now mutually exclusive: entering a building or walking town streets is blocked while in the wilds, leaving for the wilds is blocked while inside a building, the Town scene tab is disabled in the wilds, and home training/sleep/dinner/garden actions require being back in town.
- Building interiors now open with a **Services** section: building type/description, keeper, trade, tavern, exchange, farm, clinic/civic notes, the training hall's styles/sparring/techniques, and the activity/work list. Training arenas no longer lose their trainer services when entered.

## World scene host and maps

- The World screen is now a scene host for the isometric realm atlas, the walkable town, walkable wilds, building interiors, and road transit. A compact HUD, scene toolbar, bottom dock, and right-side Ledger/Routes drawers keep Civic, Journal, Organizations, Events, Directory, loot, and active work reachable.
- The realm atlas renders the 25x19 travel graph isometrically with terrain resolved from location kinds, roads, towns, waystations, unknown labels for unvisited ground, and hidden sites only after discovery. Town tooltips report townsfolk counts.
- Wilds are deterministic walkable isometric scenes generated per location kind, with BFS pathing, resource props, hives, entrances, sites, and the existing gather/hive/return verbs. Active hidden-site rooms render under the wilds scene.
- Town-map NPC markers now show names at readable zoom, hover tooltips with occupation/current place, and a People Here list.

## Jobs, shops, and NPC employment

- Jobs are taken inside their source building or wilds location. Entering a store exposes hauling, shopkeeping, and mill work; entering the town hall exposes civic work; entering a farm exposes farm work.
- Daily labor is limited to one speed-scaled shift per job per day.
- Contract positions use fixed shift hours and salaries, ignore the physical-labor speed multiplier, pay prorated on early leave, and dismiss the player after repeated missed shifts or low standing.
- Some contract postings reserve a player slot; others can be filled by NPCs.
- Jobless adult/youth NPCs apply deterministically for contract slots, earn job-specific wages from the town treasury, follow their workplace schedule, and can quit and be replaced.
- Building interiors now expose their trade, tavern, and exchange services, including buy/sell lists. The town list view is a preview that directs the player to enter.
- The Civic Office lists its own civic work plus a read-only who-is-hiring directory.

## Farming and physical labor

- Farm buildings own per-bed grids (6x4 for Green River/Cloudstep, 8x5 for Stonebridge) with plow/plant/water/fertilize/tend/harvest/clear actions, batch timing, seed and fertilizer pickers, and a floating farm overlay.
- Crop growth is environment-driven (wheat 12 days, rice 18, spirit rice 30) and independent of realm/body speed; harvest yield is also independent of labor speed.
- `physicalLaborSpeed = realmSpeedMultiplier / bodySpeedFactor` applies to manual/physical work and physical activities. Town walking uses the same stack capped at 2.0x and never below 1.0x.

## Quality of life

- Loot rows accept a quantity before taking, with Take all and Take 1 shortcuts retained.
- Inventory rows use unique row keys; same-name items append an item or instance identifier, and the inspector shows item and instance IDs.
- Save schema v42 persists player employment, daily-work markers, and NPC job fields. Older saves migrate with defaults; the v40 single farm plot migrates into bed (0,0).

## Verification

- `cmake --build --preset windows-msvc-debug` — SUCCESS
- `ctest --test-dir build -C Debug --output-on-failure` - 1/1 passed (5,593 checks)
- `TERRA_UI_SMOKE=1` — all 10 screen passes, exit 0
- Implementation commit `86b1d7d` on `origin/Isometric-Implementation-v1`.

## Notes

- The full free-roam intercity overworld, seamless zoom, isometric interiors, and sprite/tile art remain deferred by decision. The atlas and wilds are the implemented substitutes.
- `EXECUTE_PLAN.txt` and `EXECUTE_PLAN2.txt` changes in the working tree are pre-existing and were not part of this documentation/implementation commit.
