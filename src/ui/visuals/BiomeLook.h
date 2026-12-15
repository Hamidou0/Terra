#pragma once

#include <string>

namespace terra::ui::visuals {

// Deterministic texture name for a biome's ground. Returns one of
// biome_<id>_a/b/c so repeated cells do not read as one stamp. Unknown or
// empty biome ids fall back to the town grass texture.
std::string biomeTextureName(const std::string& biomeId, unsigned salt);

// Picks between the town/terrain ground variants for a generic surface.
std::string groundTextureName(const std::string& base, unsigned salt,
                              int variantCount = 2);

// Names used by the realm overlay when a cell carries a special feature.
std::string overlayTextureName(const std::string& feature, unsigned salt);

// Deterministic texture name for a terrain kind (trail, mushroom floor, lava,
// ...). Returns terrain_<id>_a/b/c, mixing the biome id into the pick so the
// same kind varies between biomes. Empty or invalid ids return "".
std::string terrainTextureName(const std::string& terrainId,
                               const std::string& biomeId, unsigned salt);

// Deterministic texture name for an upright object sprite (tree, rock cluster,
// mushroom cluster, ...). Returns sprite_<id>_a/b/c (cave mouths, dead trees,
// peak markers, and broadleaf trees have two variants). Empty or invalid ids
// return "".
std::string spriteTextureName(const std::string& spriteId, unsigned salt);

// Item icon texture name for an inventory/loot row: exact matches first, then
// a category pool picked deterministically by item id. Returns "" when the
// item has no icon (callers fall back to text).
std::string itemIconName(const std::string& itemId, const std::string& category);

} // namespace terra::ui::visuals
