# World Immersion and Travel — Test Plan

Scope: walkable regional world map, generated local wilderness for every walkable
region cell, fantasy biome/layer generation, per-cell Qi/element fields, NPC
visitors, and environment-aware cultivation methods. Save schema v45.

## 1. Region grid

- [ ] The current town defines a bounded region: every world cell whose nearest
      town is the current town belongs to it; cells nearest another town do not.
- [ ] The town cell and all of the town's nearby-ground nodes are inside the
      region.
- [ ] Region boundaries block world walking with a clear message.
- [ ] World cells are deterministic: rebuilding the region with the same seed,
      town, and day returns the same biome, Qi, element, and walkability.
- [ ] Water/cliff/lava rules mark cells walkable or impassable correctly.
- [ ] BFS pathing returns a contiguous 4-direction path and rejects blocked or
      out-of-region targets.
- [ ] Walking a path advances the clock by the sum of cell costs, drains needs,
      stops at region boundaries, and can trigger a travel encounter.
- [ ] The player's world-grid position persists across save/load.

## 2. Fantasy biomes

- [ ] Every biome definition loads with a unique id, display name, family, layer,
      Qi range, element weights, walkability rules, resources, hazards, and
      attunement.
- [ ] Surface palettes cover all four current towns and include fantasy biomes
      beyond fields/forest/river.
- [ ] Cave and peak palettes generate only on appropriate cells/layers.
- [ ] Authored location cells use their authored biome and override the
      procedural result.
- [ ] Rare biomes (moonwell, meteor scar, dream mist, crystal flats, demon forge)
      appear only through their configured rarity/region rules.
- [ ] Lava cells are high-fire and hazardous; lake cells are water-heavy and
      require shoreline movement.

## 3. Local wilderness for every walkable cell

- [ ] Entering any walkable region cell without an authored location creates a
      generated local area instead of failing.
- [ ] Generated local areas are deterministic from town + cell + layer + seed.
- [ ] Local areas have walkable connectivity from the entrance to exits/props.
- [ ] Surface, cave, and peak layers are distinct maps with distinct terrain.
- [ ] Cave entrances/peak trails appear only from valid parent biomes.
- [ ] Layer transitions (descend/climb/return to surface) work and preserve the
      world cell.
- [ ] Camping, meditation, training, and foraging/mining are available in a
      generated local area where appropriate.
- [ ] Returning from a local area restores the region map at the same cell.
- [ ] Authored locations continue to use their existing map, workers, hunts, and
      sites.

## 4. Qi, elements, and hazards

- [ ] Each world cell and local cell exposes Qi density, primary element, and
      elemental weight.
- [ ] Local cell Qi is derived from its biome/location base with deterministic
      variation and stays inside configured bounds.
- [ ] Current ambient Qi reflects the local cell while in a local area.
- [ ] Current elemental factor reflects the local cell's infusion and the active
      method's elements/tags.
- [ ] Lava/heat, spore, darkness, thin-air, and curse hazards are reported and
      can apply their configured effects or warnings.
- [ ] Night changes lunar/light Qi in the appropriate biomes; underground has no
      moonlight.

## 5. Environment-aware methods and attunements

- [ ] Method definitions load `environment` profiles with biome, layer, time,
      moonlight, Qi-sensitivity, and elemental-sensitivity fields.
- [ ] Meditation gains increase in a matching biome/layer/time and decrease in
      opposed ones.
- [ ] Moonlit Script is strong at night on the surface/peak under clear weather
      and weak underground or in daylight.
- [ ] Moon phase modifies the lunar bonus deterministically.
- [ ] Attunements are stored per character, grow through practice in matching
      biomes, cap correctly, and persist.
- [ ] Higher attunement increases the matching method environment factor and
      grants the configured hazard resistance.
- [ ] Environment breakdown is exposed for the cultivation UI/tests.
- [ ] New fantasy methods load and resolve their environment profiles.

## 6. NPCs

- [ ] Town-map markers continue to work and NPCs away in the wilds are not drawn
      as if they were at home.
- [ ] Some off-duty outdoor-role NPCs actually relocate to nearby local areas by
      day/hour hash.
- [ ] Local maps show those NPCs, their names/occupations, and a Speak action
      when adjacent.
- [ ] World map cells show NPC counts/markers for towns and local areas.
- [ ] NPC local-area locations persist across save/load.

## 7. UI

- [ ] Realm map no longer draws town-road or nearby-ground lines.
- [ ] Realm map supports click/WASD region walking, path preview, hover details,
      Qi overlay, and local-entry actions.
- [ ] The scene toolbar exposes World / Local / Routes; Local is context-sensitive
      (town, wilderness, cave, peak, interior).
- [ ] Local maps use the shared camera/path/NPC presentation and show biome, Qi,
      element, layer, and exits.
- [ ] UI smoke renders all screens at all text scales and exits 0.

## 8. Save and regression

- [ ] Save v45 persists world-grid position, region town, local-area identity,
      local layer, attunements, and NPC local-area locations.
- [ ] v44 saves migrate with a position derived from the current town/location
      and zero attunements.
- [ ] Existing domain checks continue to pass.
- [ ] ctest passes 1/1 and the UI smoke exits 0.

## 9. Sunlight, Yang, and Yin

- [x] Environment exposes sunlight (time x weather x canopy, zero underground),
      Yang (day-leaning), and Yin (night-leaning, moonlight bonus).
- [x] Biomes derive a Yang/Yin lean from their elemental mix; caves and peaks
      adjust it for the layer.
- [x] Methods carry sunlight/Yang/Yin affinities and the factor responds to them.
- [x] Combat techniques may carry terrain/layer/time/Sun/Yang/Yin profiles.
- [x] combatSkill() applies the technique's environment factor to damage and
      defence, and sparring previews the multiplier.
- [x] Domain checks cover noon/night conditions, cave darkness, volcanic vs lake
      Flame Palm, and Shadow-Cut's night scaling.
