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

} // namespace terra::ui::visuals
