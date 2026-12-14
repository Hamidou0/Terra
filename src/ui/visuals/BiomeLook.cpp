#include "BiomeLook.h"

#include "Visuals.h"

namespace terra::ui::visuals {
namespace {

const char* const kVariants[] = {"a", "b", "c"};

bool hasTextureId(const std::string& id) {
    if (id.empty()) return false;
    for (const char ch : id)
        if (!((ch >= 'a' && ch <= 'z') || ch == '_')) return false;
    return true;
}

} // namespace

std::string biomeTextureName(const std::string& biomeId, unsigned salt) {
    if (!hasTextureId(biomeId) || biomeId == "town")
        return groundTextureName("ground_grass", salt, 3);
    const int variant = static_cast<int>(hash01(biomeId, salt) * 3.0f) % 3;
    return "biome_" + biomeId + "_" + kVariants[variant];
}

std::string groundTextureName(const std::string& base, unsigned salt,
                              int variantCount) {
    // The first variant is the bare base name; later ones use _b, _c, _d.
    const int count = variantCount < 1 ? 1 : variantCount;
    const int variant = static_cast<int>(hash01(base, salt) * static_cast<float>(count)) %
        count;
    if (variant == 0) return base;
    return base + "_" + static_cast<char>('a' + variant);
}

std::string overlayTextureName(const std::string& feature, unsigned salt) {
    if (!hasTextureId(feature)) return {};
    const int variant = static_cast<int>(hash01(feature, salt) * 2.0f) % 2;
    return "overlay_" + feature + (variant == 0 ? "_a" : "_b");
}

} // namespace terra::ui::visuals
