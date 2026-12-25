#pragma once

#include "registry/CraftingRegistry.h"
#include "registry/Definitions.h"
#include "registry/ItemCatalogData.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::config {
struct BalanceConfig;
}

namespace terra::registry {

class ItemRegistry;

class GameDataRegistry {
public:
    bool load(const std::string& dataDirectory, std::string& error);

    // Validates cross-registry references that need the item catalog (recipes,
    // manuals, starting equipment). Call after both registries have loaded.
    bool validateItemReferences(const ItemRegistry& items, std::string& error,
                                const config::BalanceConfig* balance = nullptr) const;

    const std::vector<AttributeDefinition>& attributes() const { return attributes_; }
    const std::vector<GradeDefinition>& grades() const { return grades_; }
    const std::vector<RaceDefinition>& races() const { return races_; }
    const std::vector<BackgroundDefinition>& backgrounds() const { return backgrounds_; }
    const std::vector<ElementDefinition>& elements() const { return elements_; }
    const std::vector<AnatomyNodeDefinition>& anatomyNodes() const { return anatomyNodes_; }
    const std::vector<MethodDefinition>& methods() const { return methods_; }
    const std::vector<TechniqueDefinition>& techniques() const { return techniques_; }
    const std::vector<CombatStyleDefinition>& combatStyles() const { return combatStyles_; }
    const std::vector<WeaponProfileDefinition>& weaponProfiles() const { return weaponProfiles_; }
    const std::vector<ToxinTypeDefinition>& toxinTypes() const { return toxinTypes_; }
    const ToxinTypeDefinition* toxinType(const std::string& id) const;
    const WeaponProfileDefinition* weaponProfile(const std::string& id) const;
    const std::vector<UtilitySkillDefinition>& utilitySkills() const { return utilitySkills_; }
    const std::vector<OrganizationDefinition>& organizations() const { return organizations_; }
    const std::vector<RelationshipStateDefinition>& relationshipStates() const { return relationshipStates_; }
    const std::vector<ActivityDefinition>& activities() const { return activities_; }
    const std::vector<FarmCropDefinition>& farmCrops() const { return farmCrops_; }
    const FarmCropDefinition* farmCrop(const std::string& id) const;
    const std::vector<RecipeDefinition>& recipes() const { return recipes_; }
    const std::vector<BuildingDefinition>& buildings() const { return buildings_; }
    const std::vector<WorldTemplateDefinition>& worldTemplates() const { return worldTemplates_; }
    const std::vector<TownDefinition>& towns() const { return towns_; }
    const std::vector<TownTierDefinition>& townTiers() const { return townTiers_; }
    const std::vector<TownInteriorDefinition>& townInteriors() const { return townInteriors_; }
    const TownInteriorDefinition* interior(const std::string& id) const;
    const std::vector<LocationDefinition>& locations() const { return locations_; }
    const LocationDefinition* location(const std::string& id) const;
    const std::vector<BiomeDefinition>& biomes() const { return biomes_; }
    const BiomeDefinition* biome(const std::string& id) const;
    const std::vector<HazardDefinition>& hazards() const { return hazards_; }
    const HazardDefinition* hazard(const std::string& id) const;
    const std::vector<QuestDefinition>& quests() const { return quests_; }
    const QuestDefinition* quest(const std::string& id) const;
    const std::vector<PropertyDefinition>& properties() const { return properties_; }
    const PropertyDefinition* property(const std::string& id) const;
    const std::vector<FacilityDefinition>& facilities() const { return facilities_; }
    const FacilityDefinition* facility(const std::string& id) const;
    const std::vector<EnemyProfileDefinition>& enemies() const { return enemies_; }
    const EnemyProfileDefinition* enemy(const std::string& id) const;
    const std::vector<LootTableDefinition>& lootTables() const { return lootTables_; }
    const LootTableDefinition* lootTable(const std::string& id) const;
    const std::vector<HiddenSiteTemplateDefinition>& hiddenSites() const { return hiddenSites_; }
    const HiddenSiteTemplateDefinition* hiddenSite(const std::string& id) const;
    const std::vector<AnimalDefinition>& animals() const { return animals_; }
    const AnimalDefinition* animal(const std::string& id) const;
    const std::vector<CookingRecipeDefinition>& cookingRecipes() const { return cookingRecipes_; }
    const CookingRecipeDefinition* cookingRecipe(const std::string& id) const;
    const SpiritualRootRules& spiritualRootRules() const { return spiritualRootRules_; }
    const std::vector<RealmDefinition>& realms() const { return realms_; }
    const CraftingRegistry& crafting() const { return crafting_; }
    const ItemPowerScaleData& powerScale() const { return powerScale_; }
    const std::vector<ItemBudgetDefinition>& itemBudgets() const { return itemBudgets_; }
    const ItemBudgetDefinition* itemBudget(const std::string& id) const;
    const std::vector<ShopProfileDefinition>& shopProfiles() const { return shopProfiles_; }
    const ShopProfileDefinition* shopProfile(const std::string& id) const;
    const ContainerProfileDefinition* containerProfile(const std::string& id) const;
    const std::vector<GatheringPoolDefinition>& gatheringPools() const { return gatheringPools_; }
    const GatheringPoolDefinition* gatheringPool(const std::string& id) const;
    const std::vector<KitDefinition>& itemKits() const { return itemKits_; }
    const KitDefinition* itemKit(const std::string& id) const;
    const std::vector<QuestTemplateDefinition>& questTemplates() const { return questTemplates_; }
    const QuestTemplateDefinition* questTemplate(const std::string& id) const;
    const std::vector<UniformProfileDefinition>& uniformProfiles() const { return uniformProfiles_; }
    const UniformProfileDefinition* uniformProfile(const std::string& id) const;
    double averageHumanNumericValue() const { return averageHumanNumericValue_; }

    const AnatomyNodeDefinition* anatomyNode(const std::string& id) const;
    const MethodDefinition* method(const std::string& id) const;
    const TechniqueDefinition* technique(const std::string& id) const;
    const CombatStyleDefinition* combatStyle(const std::string& id) const;
    const TownTierDefinition* townTier(const std::string& id) const;
    const PopulaceDefinition& populace() const { return populace_; }
    const GradeDefinition* grade(const std::string& id) const;
    const RaceDefinition* race(const std::string& id) const;
    const ElementDefinition* element(const std::string& id) const;
    int gradeRank(const std::string& id) const;

private:
    std::vector<AttributeDefinition> attributes_;
    std::vector<GradeDefinition> grades_;
    std::vector<RaceDefinition> races_;
    std::vector<BackgroundDefinition> backgrounds_;
    std::vector<ElementDefinition> elements_;
    std::vector<AnatomyNodeDefinition> anatomyNodes_;
    std::vector<MethodDefinition> methods_;
    std::vector<TechniqueDefinition> techniques_;
    std::vector<CombatStyleDefinition> combatStyles_;
    std::vector<WeaponProfileDefinition> weaponProfiles_;
    std::vector<ToxinTypeDefinition> toxinTypes_;
    std::vector<UtilitySkillDefinition> utilitySkills_;
    std::vector<OrganizationDefinition> organizations_;
    std::vector<RelationshipStateDefinition> relationshipStates_;
    std::vector<ActivityDefinition> activities_;
    std::vector<FarmCropDefinition> farmCrops_;
    std::vector<RecipeDefinition> recipes_;
    std::vector<BuildingDefinition> buildings_;
    std::vector<WorldTemplateDefinition> worldTemplates_;
    std::vector<TownTierDefinition> townTiers_;
    std::vector<TownDefinition> towns_;
    std::vector<TownInteriorDefinition> townInteriors_;
    std::vector<LocationDefinition> locations_;
    std::vector<BiomeDefinition> biomes_;
    std::vector<HazardDefinition> hazards_;
    std::vector<QuestDefinition> quests_;
    std::vector<PropertyDefinition> properties_;
    std::vector<FacilityDefinition> facilities_;
    std::vector<EnemyProfileDefinition> enemies_;
    std::vector<LootTableDefinition> lootTables_;
    std::vector<HiddenSiteTemplateDefinition> hiddenSites_;
    std::vector<AnimalDefinition> animals_;
    std::vector<CookingRecipeDefinition> cookingRecipes_;
    SpiritualRootRules spiritualRootRules_;
    double averageHumanNumericValue_{5.0};
    std::vector<RealmDefinition> realms_;
    PopulaceDefinition populace_;
    CraftingRegistry crafting_;
    ItemPowerScaleData powerScale_;
    std::vector<ItemBudgetDefinition> itemBudgets_;
    std::vector<ShopProfileDefinition> shopProfiles_;
    std::vector<ContainerProfileDefinition> containerProfiles_;
    std::vector<GatheringPoolDefinition> gatheringPools_;
    std::vector<KitDefinition> itemKits_;
    std::vector<QuestTemplateDefinition> questTemplates_;
    std::vector<UniformProfileDefinition> uniformProfiles_;
};

} // namespace terra::registry
