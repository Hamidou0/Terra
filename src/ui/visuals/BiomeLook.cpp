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

std::string terrainTextureName(const std::string& terrainId,
                               const std::string& biomeId, unsigned salt) {
    if (!hasTextureId(terrainId)) return {};
    const std::string key = terrainId + "|" + biomeId;
    const int variant = static_cast<int>(hash01(key, salt) * 3.0f) % 3;
    return "terrain_" + terrainId + "_" + kVariants[variant];
}

std::string spriteTextureName(const std::string& spriteId, unsigned salt) {
    if (!hasTextureId(spriteId)) return {};
    const int count = (spriteId == "cave_mouth" || spriteId == "peak_marker" ||
                       spriteId == "tree_dead" || spriteId == "tree_broadleaf")
        ? 2 : 3;
    const int variant = static_cast<int>(
        hash01("sprite_" + spriteId, salt) * static_cast<float>(count)) % count;
    return "sprite_" + spriteId + "_" + kVariants[variant];
}

namespace {

const char* pickFromPool(const std::string& itemId, const char* const* pool,
                         int count) {
    if (count <= 0) return "";
    const int pick = static_cast<int>(hash01(itemId, 31u) * 100000.0f) % count;
    return pool[pick];
}

} // namespace

std::string itemIconName(const std::string& itemId, const std::string& category) {
    // Exact, semantically unambiguous matches first.
    if (itemId == "iron_sword") return "icon_iron_sword";
    if (itemId == "wooden_sword") return "icon_wooden_sword";
    if (itemId == "storage_ring_profound") return "icon_storage_ring";
    if (itemId == "smith_hammer") return "icon_anvil";
    if (itemId == "iron_ore") return "icon_iron_ore";
    if (itemId == "starforged_ore") return "icon_meteorite_ore";
    if (itemId == "healing_pill") return "icon_health_potion";
    if (itemId == "qi_pill" || itemId == "nascent_qi_pill") return "icon_mana_potion";

    static const char* const kSwords[] = {
        "icon_sword_adamantite", "icon_sword_astral", "icon_sword_blood",
        "icon_sword_chrono", "icon_sword_dragon", "icon_sword_eventide",
        "icon_sword_flesh", "icon_sword_ice", "icon_sword_kraken",
        "icon_sword_lightning", "icon_sword_lunaris", "icon_sword_mithril",
        "icon_sword_nature", "icon_sword_nature_2", "icon_sword_nebula",
        "icon_sword_orichalcum", "icon_sword_phase", "icon_sword_prism",
        "icon_sword_solarion", "icon_sword_spider", "icon_sword_storm",
    };
    static const char* const kBows[] = {
        "icon_bow_alchemy", "icon_bow_autumn", "icon_bow_compound",
        "icon_bow_dwarven", "icon_bow_elven", "icon_bow_hand",
        "icon_bow_kraken", "icon_bow_orc", "icon_bow_phoenix",
        "icon_bow_repeater", "icon_bow_split", "icon_bow_starlight",
        "icon_bow_storm", "icon_bow_wisp",
    };
    static const char* const kArmor[] = {
        "icon_armor_cryo_plate", "icon_armor_crystal_robes",
        "icon_armor_dragon_scale", "icon_armor_electro_suit",
        "icon_armor_griffin_plate", "icon_armor_hero_plate",
        "icon_armor_jaguar_knight", "icon_armor_khan_horde",
        "icon_armor_kraken_shell", "icon_armor_plague_coat",
        "icon_armor_pyro_robe", "icon_armor_shadow_suit",
        "icon_armor_shogun_daimyo", "icon_armor_solar_plate",
        "icon_armor_void_robes",
    };
    static const char* const kPotions[] = {
        "icon_fire_potion", "icon_health_potion", "icon_ice_potion",
        "icon_mana_potion", "icon_poison_potion", "icon_stamina_potion",
        "icon_potion_red", "icon_potion_green", "icon_potion_purple",
        "icon_potion_yellow", "icon_potion_brown",
    };
    static const char* const kSpellbooks[] = {
        "icon_spellbook_blue", "icon_spellbook_purple", "icon_spellbook_red",
    };
    static const char* const kResources[] = {
        "icon_dark_steel_ingot", "icon_dimeritium_ingot", "icon_gold_ore",
        "icon_iron_ore", "icon_meteorite_ore", "icon_silver_ore",
    };
    static const char* const kTreasure[] = {
        "icon_gem_sack_green", "icon_gem_sack_red", "icon_coin_pouch",
        "icon_gold_coins", "icon_storage_ring",
    };

    if (itemId.find("bow") != std::string::npos)
        return pickFromPool(itemId, kBows, static_cast<int>(sizeof(kBows) / sizeof(kBows[0])));
    if (category == "weapon")
        return pickFromPool(itemId, kSwords, static_cast<int>(sizeof(kSwords) / sizeof(kSwords[0])));
    if (category == "armor")
        return pickFromPool(itemId, kArmor, static_cast<int>(sizeof(kArmor) / sizeof(kArmor[0])));
    if (category == "pill")
        return pickFromPool(itemId, kPotions, static_cast<int>(sizeof(kPotions) / sizeof(kPotions[0])));
    if (category == "manual" || category == "training_manual" ||
        category == "combat_skill" || category == "material_codex")
        return pickFromPool(itemId, kSpellbooks, static_cast<int>(sizeof(kSpellbooks) / sizeof(kSpellbooks[0])));
    if (category == "cauldron") return "icon_cauldron";
    if (category == "treasure")
        return pickFromPool(itemId, kTreasure, static_cast<int>(sizeof(kTreasure) / sizeof(kTreasure[0])));
    if (category == "material" &&
        (itemId.find("ore") != std::string::npos ||
         itemId.find("ingot") != std::string::npos ||
         itemId.find("spirit_stone") != std::string::npos))
        return pickFromPool(itemId, kResources, static_cast<int>(sizeof(kResources) / sizeof(kResources[0])));
    return {};
}

} // namespace terra::ui::visuals
