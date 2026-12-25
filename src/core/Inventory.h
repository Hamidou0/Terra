#pragma once

#include "core/Economy.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace terra::core {

struct ItemDefinition {
    std::string id;
    std::string name;
    std::string category;
    std::string description;
    int stackLimit{1};
    double weight{};
    int value{};
    Currency currency{Currency::Gold};
    int tier{0};
    std::string rarity{"common"};
    // Typed tool metadata. Tools use category-specific equipment slots.
    std::string toolCategory;
    double toolPower{1.0};
    int toolWearPerHour{1};
    // Reusable codex books identify a broad material knowledge list.
    std::vector<std::string> knowledgeListIds;
    double studyHours{0.0};
    std::unordered_map<std::string, double> stats;
    // Typed equipment data. Legacy stats remain supported for simple bonuses.
    std::vector<std::string> equipmentSlots;
    std::unordered_map<std::string, double> attributeRequirements;
    // Limb dependency for weapons and anatomy-gated gear.
    std::vector<std::string> requiredAnatomy;
    bool twoHanded{false};
    bool magical{false};
    // Per-anatomy armor coverage weights (empty uses slot defaults). Protected
    // children inherit their parent's coverage unless explicitly overridden.
    std::unordered_map<std::string, double> armorCoverage;
    // Rare medicine/plant Meridian quality gain consumed via Use/Eat.
    double meridianQualityGain{0.0};
    std::string elementId;
    // Combat style this weapon belongs to (sword, spear, dagger, ...).
    std::string combatStyleId;
    // Optional weapon style profile (damage/speed factors). Empty = legacy
    // neutral profile so pre-existing weapon stats and bands stay unchanged.
    std::string weaponProfileId;
    double physicalDamage{0.0};
    double soulDamage{0.0};
    double physicalReductionPercent{0.0};
    double soulReductionPercent{0.0};
    double absorptionCap{0.0};
    int maximumDurability{100};
    // Food reduces hunger by this amount.
    double hungerReduction{0.0};
    // Cooked-meat nourishment: restores this percentage of maximum Qi and
    // grants direct attribute/body XP pools (strength/dexterity route evenly
    // through every present primary physical anatomy node).
    double qiRecoveryPercent{0.0};
    std::unordered_map<std::string, double> foodXp;
    // Fire pit profile. Every item has one: below lower stays unchanged, the
    // inclusive [lower, upper] window produces fireResultItemId, and above
    // upper the item is destroyed into a scrap item chosen by material + Qi.
    std::string fireResultItemId;
    int fireLowerMinutes{0};
    int fireUpperMinutes{0};
    std::string fireMaterial{"organic"}; // organic or metallic
    bool qiInfused{false};
    // Typed breakthrough aid: reduces the next breakthrough's difficulty.
    double breakthroughDifficultyReduction{0.0};
    // Ailment cure tag consumed by Eat: soul_elixir, detox, heavenly_medicine.
    std::string ailmentCureTag;
    std::string grantedSkillId;
    // Method manual teaching this cultivation method, at this source quality.
    std::string grantedMethodId;
    std::string sourceQuality;
    // Spiritual Root mutation effect key: grade_up, value_up, add_leaning.
    std::string rootMutation;
    double rootMutationValue{0.0};
    // Weapon/armor skill available while the item is equipped.
    std::string attachedSkillId;
    std::string skillRole;
    int runeSlots{0};
    // Advanced rune effects (Phase K): fraction off technique Qi costs and
    // flat combat-speed bonus while socketed in equipped gear.
    double runeQiCostReduction{0.0};
    double runeSpeedBonus{0.0};
    std::string scalingAttribute;
    double scalingPerPoint{0.0};
    // Optional authored classification overrides. Computed power fields live
    // in the runtime classifier cache, never on the definition/save.
    std::string powerClassOverride;
    std::string powerBandOverride;
    // Optional crafting metadata on authored templates.
    std::string craftingFamily;
    std::string baseQualityGrade{"C"};
    bool craftable{false};
    std::vector<std::string> schematicIds;
    std::vector<std::string> effectTags;
    // Optional authored ingredient/gathering tags (e.g. fish, herb, meat).
    // Derived category/tool tags are computed by IngredientPool and are never
    // serialized.
    std::vector<std::string> ingredientTags;
    std::unordered_map<std::string, double> baseProperties;
    double durationHours{0.0};
    // Template-generated catalog entries and hand-authored uniques.
    bool generated{false};
    std::string templateId;
    bool unique{false};
    bool shopEligible{true};
    // Blood/toxin v56: typed toxin loads applied on consumption (torso for
    // ingestion), type-specific cures, and generic pill/consumable effects.
    std::unordered_map<std::string, double> toxins;
    std::unordered_map<std::string, double> toxinCures;
    bool organic{false};
    double qiRestorePercent{0.0};
    double qiRestoreFlat{0.0};
    double cultivationBuffMultiplier{1.0};
    double cultivationBuffHours{0.0};
    double baseMaximumQiGain{0.0};
    double bloodRestorePercent{0.0};
    double bloodRestoreFlat{0.0};
    double bodyTemperingGain{0.0};
    double bloodTemperingGain{0.0};
    std::unordered_map<std::string, double> attributeGain;
    double bleedChance{0.0};
    double bleedAmount{0.0};
    double bloodSpellPower{0.0};
};

// Character-local technique created or derived through the creation system.
// Mirrors the registry technique fields the engines need.
struct CustomTechniqueState {
    std::string id;
    std::string name;
    std::string role{"offense"};
    std::string description;
    std::string elementId;
    std::string combatStyleId;
    int requiredStyleLevel{0};
    double qiCost{0.0};
    double staminaCost{0.0};
    double speed{1.0};
    double physicalDamage{0.0};
    double soulDamage{0.0};
    double physicalDefense{0.0};
    double soulDefense{0.0};
    double physicalParry{0.0};
    double soulParry{0.0};
    double physicalEvade{0.0};
    double soulEvade{0.0};
    std::string defenseKind;
    double visualShare{0.0};
    double auditoryShare{0.0};
    std::unordered_map<std::string, double> soulWeights;
    int rank{1};
    int maxLevel{10};
    std::string actuationNode{"right_arm"};
    bool requiresFreeHand{false};
    std::unordered_map<std::string, double> attributeXpPerHour;
    std::vector<std::string> combatAnatomyNodes;
    std::string derivedFromId;
};

struct InventoryStack {
    std::string itemId;
    int quantity{};
    int durability{};
    std::vector<std::string> runes;
    // Non-empty for generated/non-stackable instances.
    std::string instanceId;
    // Custom technique taught by a written manual stack.
    std::string customTechniqueId;
    // Embedded definition snapshot so written manuals can be traded.
    std::optional<CustomTechniqueState> customTechnique;
    // Taken from a locked or trespassed container.
    bool stolen{false};
    // World day the mark was applied; low-value goods lose it after a while.
    long long stolenDay{0};
    // Property-pantry acquisition day for optional spoilage (-1 = untracked).
    long long storedDay{-1};
};

struct Inventory {
    double maximumWeight{100.0};
    // Portion of maximumWeight currently granted by effective Strength, kept
    // so the bonus can be re-applied when Strength changes.
    double strengthCarryBonus{0.0};
    double carriedWeight{0.0};
    std::vector<InventoryStack> stacks;
    std::unordered_map<std::string, std::string> equipmentSlots;
    // Serial used to mint stable per-object instance IDs for non-stackable and
    // durability-bearing objects.
    int nextInstanceSerial{1};

    std::string newInstanceId(const std::string& itemId);
    const InventoryStack* stackFor(const std::string& identifier) const;
    InventoryStack* stackFor(const std::string& identifier);

    double weight(const std::unordered_map<std::string, ItemDefinition>& catalog) const;
    bool add(const ItemDefinition& item, int quantity);
    // Adds a generated/non-stackable object with an explicit instance identity.
    bool addInstance(const ItemDefinition& item, const std::string& instanceId, int durability);
    bool remove(const std::string& itemId, int quantity, double unitWeight);
    bool removeInstance(const std::string& instanceId, const std::string& itemId,
                        double unitWeight);
    bool equip(const std::string& slot, const std::string& itemId,
               const std::unordered_map<std::string, ItemDefinition>& catalog);
};

} // namespace terra::core
