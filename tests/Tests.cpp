#include "app/GameSession.h"
#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/ActivityEngine.h"
#include "systems/AffinityProgressionEngine.h"
#include "systems/AttributeProgressionEngine.h"
#include "systems/CharacterGenerator.h"
#include "systems/CombatEngine.h"
#include "systems/CraftingEngine.h"
#include "systems/CraftingMinigames.h"
#include "systems/CultivationEngine.h"
#include "systems/DerivedStatsEngine.h"
#include "systems/EquipmentEngine.h"
#include "systems/InjuryEngine.h"
#include "systems/CombatAIEngine.h"
#include "systems/NeedsEngine.h"
#include "systems/PerceptionEngine.h"
#include "systems/SaveManager.h"
#include "systems/TechniqueProgressionEngine.h"
#include "systems/TownEngine.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>

namespace {
int failures = 0;

void check(bool condition, const std::string& label) {
    if (condition) return;
    ++failures;
    std::cerr << "FAIL: " << label << '\n';
}

void checkNear(double actual, double expected, double tolerance, const std::string& label) {
    check(std::abs(actual - expected) <= tolerance, label);
}

struct Fixture {
    terra::registry::GameDataRegistry data;
    terra::registry::ItemRegistry items;
    terra::config::BalanceConfig balance;
    std::string error;

    bool load() {
        if (!data.load(TERRA_DATA_DIR, error)) {
            std::cerr << "Data load failed: " << error << '\n';
            return false;
        }
        if (!items.load(std::string(TERRA_DATA_DIR) + "/items.json", error)) {
            std::cerr << "Item load failed: " << error << '\n';
            return false;
        }
        if (!data.validateItemReferences(items, error)) {
            std::cerr << "Item references failed: " << error << '\n';
            return false;
        }
        if (!balance.load(std::string(TERRA_DATA_DIR) + "/balance.json", error)) {
            std::cerr << "Balance load failed: " << error << '\n';
            return false;
        }
        return true;
    }
};
}

int main() {
    Fixture fixture;
    if (!fixture.load()) return 1;

    const auto& data = fixture.data;
    check(data.grades().size() == 5, "five grades are loaded");
    check(data.grades().front().id == "D", "grade order starts at D");
    check(data.grades().back().id == "S", "grade order ends at S");
    check(data.gradeRank("C") == 1, "C grade rank is 1");
    check(data.anatomyNodes().size() >= 10, "expanded anatomy registry");

    terra::systems::CharacterGenerator generator(data, fixture.items, fixture.balance);
    check(!data.races().empty(), "races are loaded");
    int generated = 0;
    for (const auto& race : data.races()) {
        for (const auto& subrace : race.subraces) {
            try {
                const auto character = generator.generate(race.id, subrace.id,
                    data.backgrounds().front().id, 3);
                check(!character.attributes.empty(), "attributes generated for " + subrace.id);
                check(character.attributes.size() == data.attributes().size(),
                    "every attribute generated for " + subrace.id);
                check(!character.anatomy.nodes.empty(), "anatomy generated for " + subrace.id);
                check(character.anatomy.nodes.contains("torso"),
                    "baseline torso anatomy generated for " + subrace.id);
                check(!character.spiritualRoot.grade.empty(), "spiritual root grade for " + subrace.id);
                check(!character.affinities.empty(), "affinities generated for " + subrace.id);
                check(character.cultivation.maximumQi > 0.0, "starting maximum Qi for " + subrace.id);
                check(character.inventory.stacks.size() >= 1, "starting items for " + subrace.id);
                ++generated;
            } catch (const std::exception& exception) {
                check(false, "generation threw for " + subrace.id + ": " + exception.what());
            }
        }
    }
    check(generated >= 7, "all configured subraces generated");

    // Lineage mode: two compatible human subraces.
    try {
        const auto mother = generator.makeParent("Mother", "human", "common_human");
        const auto father = generator.makeParent("Father", "human", "mixed_heritage_human");
        const auto child = generator.generateFromParents(mother, father,
            data.backgrounds().front().id, 3);
        check(child.ancestry.parentRoll, "lineage mode records parents");
        check(!child.ancestry.mother.name.empty(), "mother recorded");
        check(!child.ancestry.father.name.empty(), "father recorded");
        check(!child.ancestry.summary.empty(), "ancestry summary recorded");
    } catch (const std::exception& exception) {
        check(false, std::string("lineage generation threw: ") + exception.what());
    }

    // Incompatible lineages must be rejected.
    try {
        const auto mother = generator.makeParent("Mother", "spirit", "starlight_centor");
        const auto father = generator.makeParent("Father", "demon", "ash_demon");
        generator.generateFromParents(mother, father, data.backgrounds().front().id, 0);
        check(false, "incompatible lineages were accepted");
    } catch (const std::exception&) {
        check(true, "incompatible lineages are rejected");
    }

    // Meditation and derived stats.
    auto character = generator.generate("human", "common_human", data.backgrounds().front().id, 3);
    terra::systems::DerivedStatsEngine derived(data, fixture.balance);
    const auto stats = derived.compute(character);
    check(stats.maximumPhysicalHp >= 1.0, "derived physical HP");
    check(stats.maximumSoulHp >= 1.0, "derived soul HP");
    check(stats.attackSpeed > 0.0, "derived attack speed");

    character.cultivation.currentQi = 0.0;
    terra::systems::CultivationEngine cultivation(data, fixture.balance);
    const auto meditation = cultivation.meditate(character, character.cultivation, 24.0, 1.0);
    check(meditation.success, "meditation succeeds with valid input");
    check(character.cultivation.currentQi > 0.0, "meditation restores Qi");
    const auto badMeditation = cultivation.meditate(character, character.cultivation, -1.0, 1.0);
    check(!badMeditation.success, "negative meditation hours rejected");

    // Meditation must respond to root quality, attributes, constitution, and method choice.
    {
        auto low = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        auto high = low;
        low.cultivation.currentQi = 0.0;
        high.cultivation.currentQi = 0.0;
        low.cultivation.maximumQi = 100.0;
        high.cultivation.maximumQi = 100.0;
        low.cultivation.methods.clear();
        high.cultivation.methods.clear();
        low.spiritualRoot.grade = "D";
        high.spiritualRoot.grade = "S";
        low.spiritualRoot.currentValue = 0.0;
        high.spiritualRoot.currentValue = 10.0;
        for (const char* id : {"constitution", "spiritual_essence", "qi_control", "insight", "divine_sense"}) {
            if (low.attributes.contains(id)) low.attributes[id].value = 1.0;
            if (high.attributes.contains(id)) high.attributes[id].value = 10.0;
        }
        const auto lowMeditation = cultivation.meditate(low, low.cultivation, 24.0, 1.0);
        const auto highMeditation = cultivation.meditate(high, high.cultivation, 24.0, 1.0);
        check(highMeditation.qiGained > lowMeditation.qiGained * 2.0,
            "meditation Qi gain scales with root and attributes");
        check(highMeditation.maximumQiGained > lowMeditation.maximumQiGained * 2.0,
            "meditation max Qi growth scales with root, essence, and constitution");

        auto methodUser = high;
        methodUser.cultivation = low.cultivation;
        methodUser.cultivation.currentQi = 0.0;
        methodUser.cultivation.maximumQi = 100.0;
        terra::core::CultivationMethodState method;
        method.id = "test_method";
        method.activelyCultivated = true;
        method.qiCapacityMultiplier = 2.0;
        method.qiRecoveryMultiplier = 2.0;
        methodUser.cultivation.methods.push_back(method);
        const auto methodMeditation = cultivation.meditate(methodUser, methodUser.cultivation, 24.0, 1.0);
        check(methodMeditation.qiGained > highMeditation.qiGained * 1.5,
            "active method recovery multiplier raises meditation Qi gain");
        check(methodMeditation.maximumQiGained > highMeditation.maximumQiGained * 1.5,
            "active method capacity multiplier raises max Qi growth");
    }

    // Meditating at full capacity must still deepen the Dantian visibly.
    {
        auto full = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        full.cultivation.currentQi = full.cultivation.maximumQi;
        const double beforeMaximumQi = full.cultivation.maximumQi;
        const auto fullMeditation = cultivation.meditate(full, full.cultivation, 8.0, 1.0);
        check(fullMeditation.maximumQiGained > 0.0, "full-capacity meditation grows max Qi");
        check(full.cultivation.maximumQi > beforeMaximumQi, "max Qi increased from full-capacity meditation");
        check(fullMeditation.qiGained > 0.0, "full-capacity meditation fills the new capacity room");
    }

    // Method grade talent: S is ten times C, and no method is 5% of C.
    {
        auto baseline = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        baseline.cultivation.currentQi = 0.0;
        baseline.cultivation.maximumQi = 1.0e9;
        baseline.cultivation.methods.clear();
        baseline.spiritualRoot.currentValue = 5.0;
        for (const char* id : {"constitution", "spiritual_essence", "qi_control", "insight", "divine_sense"}) {
            if (baseline.attributes.contains(id)) baseline.attributes[id].value = 5.0;
        }
        auto withTalent = [&](double talent) {
            auto user = baseline;
            terra::core::CultivationMethodState method;
            method.id = "talent_test_method";
            method.activelyCultivated = true;
            method.talentMultiplier = talent;
            method.qiCapacityMultiplier = 1.0;
            method.qiRecoveryMultiplier = 1.0;
            user.cultivation.methods.push_back(method);
            return cultivation.estimateMeditation(user, user.cultivation, 24.0, 1.0);
        };
        const auto cGrade = withTalent(1.0);
        const auto sGrade = withTalent(10.0);
        const auto noMethod = cultivation.estimateMeditation(baseline, baseline.cultivation, 24.0, 1.0);
        checkNear(sGrade.qiPotential / cGrade.qiPotential, 10.0, 1.0e-6,
            "S-grade method talent is 10x C-grade Qi intake");
        checkNear(sGrade.maximumQiGained / cGrade.maximumQiGained, 10.0, 1.0e-6,
            "S-grade method talent is 10x C-grade max-Qi growth");
        checkNear(noMethod.qiPotential / cGrade.qiPotential,
            fixture.balance.cultivation.noActiveMethodCultivationMultiplier, 1.0e-6,
            "no active method cultivates at 5% of baseline");
        checkNear(noMethod.maximumQiGained / cGrade.maximumQiGained,
            fixture.balance.cultivation.noActiveMethodCultivationMultiplier, 1.0e-6,
            "no active method grows max Qi at 5% of baseline");

        for (const auto& [grade, range] : fixture.balance.cultivation.methodTalentRanges) {
            for (int roll = 0; roll < 64; ++roll) {
                const double talent = terra::systems::rollMethodTalent(fixture.balance, grade);
                check(talent >= range.first && talent <= range.second,
                    "method talent roll stays inside grade range " + grade);
            }
        }
    }

    // Breakthrough costs scale 2x for minor stages and 10x/100x for major entries.
    {
        auto costState = generator.generate("human", "common_human", data.backgrounds().front().id, 0).cultivation;
        costState.realmId = "mortal_body_tempering";
        costState.realmStage = 0;
        costState.lastBreakthroughQiCost = 1.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 10.0, 1.0e-9,
            "entering the first major realm costs 10x the starting anchor");
        costState.realmId = "qi_condensation";
        costState.realmStage = 0;
        costState.lastBreakthroughQiCost = 10.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 20.0, 1.0e-9,
            "minor stage breakthrough costs 2x the previous cost");
        costState.realmStage = 12;
        costState.lastBreakthroughQiCost = 40960.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 409600.0, 1.0e-3,
            "entering a new realm costs 10x the previous cost");
        costState.realmId = "grand_ascension";
        costState.realmStage = 3;
        costState.lastBreakthroughQiCost = 2000.0;
        checkNear(cultivation.nextBreakthroughCost(costState), 200000.0, 1.0e-3,
            "later realms can use a 100x major breakthrough multiplier");
    }

    // Realm Qi-growth and core-attribute multipliers are loaded from data.
    {
        const auto* standard = cultivation.realmFor("spatial_tempering");
        const auto* advanced = cultivation.realmFor("body_integration");
        check(standard != nullptr, "standard realm is registered");
        check(advanced != nullptr, "advanced realm is registered");
        if (standard) {
            checkNear(standard->majorBreakthroughCostMultiplier, 10.0, 1.0e-9,
                "standard realm uses the 10x breakthrough-cost tier");
            checkNear(standard->qiGrowthMultiplier, 7.0, 1.0e-9,
                "standard realm has a 7x Qi growth multiplier");
            checkNear(standard->coreAttributeMultiplier, 3.0, 1.0e-9,
                "standard realm has a 3x core-attribute multiplier");
        }
        if (advanced) {
            checkNear(advanced->majorBreakthroughCostMultiplier, 100.0, 1.0e-9,
                "Body Integration uses the 100x breakthrough-cost tier");
            checkNear(advanced->qiGrowthMultiplier, 50.0, 1.0e-9,
                "Body Integration has a 50x Qi growth multiplier");
            checkNear(advanced->coreAttributeMultiplier, 10.0, 1.0e-9,
                "Body Integration has a 10x core-attribute multiplier");
        }
        for (const auto& realm : data.realms()) {
            check(realm.qiGrowthMultiplier >= 0.0 && realm.coreAttributeMultiplier >= 0.0,
                "realm progression multipliers are non-negative: " + realm.id);
        }
    }

    // The current realm's Qi growth multiplier scales meditation and passive recovery.
    {
        auto lowRealm = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        lowRealm.cultivation.realmId = "mortal_body_tempering";
        lowRealm.cultivation.realmStage = 0;
        lowRealm.cultivation.methods.clear();
        lowRealm.cultivation.currentQi = 0.0;
        lowRealm.cultivation.maximumQi = 1.0e9;
        lowRealm.spiritualRoot.currentValue = 5.0;
        for (const char* id : {"constitution", "spiritual_essence", "qi_control", "insight", "divine_sense"}) {
            if (lowRealm.attributes.contains(id)) lowRealm.attributes[id].value = 5.0;
        }
        auto advancedRealm = lowRealm;
        advancedRealm.cultivation.realmId = "body_integration";
        advancedRealm.cultivation.realmStage = 0;
        const auto lowMeditation = cultivation.estimateMeditation(lowRealm, lowRealm.cultivation, 24.0, 1.0);
        const auto advancedMeditation = cultivation.estimateMeditation(
            advancedRealm, advancedRealm.cultivation, 24.0, 1.0);
        checkNear(advancedMeditation.qiPotential / lowMeditation.qiPotential, 50.0, 1.0e-6,
            "realm multiplier scales meditation Qi intake");
        checkNear(advancedMeditation.maximumQiGained / lowMeditation.maximumQiGained, 50.0, 1.0e-6,
            "realm multiplier scales meditation max-Qi growth");
        checkNear(cultivation.calculateQiRecoveryPerDay(advancedRealm) /
            cultivation.calculateQiRecoveryPerDay(lowRealm), 50.0, 1.0e-6,
            "realm multiplier scales passive Qi recovery");
    }

    // Preview helpers retain the current realm on minor stages and report the
    // destination's multipliers on major entries.
    {
        auto preview = generator.generate("human", "common_human", data.backgrounds().front().id, 0).cultivation;
        preview.realmId = "spatial_tempering";
        preview.realmStage = 0;
        checkNear(cultivation.currentQiGrowthMultiplier(preview), 7.0, 1.0e-9,
            "current realm Qi growth multiplier is reported");
        checkNear(cultivation.nextQiGrowthMultiplier(preview), 7.0, 1.0e-9,
            "minor stage retains the current Qi growth multiplier");
        checkNear(cultivation.nextCoreAttributeMultiplier(preview), 1.0, 1.0e-9,
            "minor stage has no core-attribute multiplier");
        preview.realmStage = 3;
        checkNear(cultivation.nextQiGrowthMultiplier(preview), 50.0, 1.0e-9,
            "major entry previews the destination Qi growth multiplier");
        checkNear(cultivation.nextCoreAttributeMultiplier(preview), 10.0, 1.0e-9,
            "major entry previews the destination core-attribute multiplier");
    }

    // Major entry multiplies stored base and method-tied attributes before gain.
    {
        auto majorCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        majorCharacter.cultivation.realmId = "spatial_tempering";
        majorCharacter.cultivation.realmStage = 3;
        majorCharacter.cultivation.currentQi = 6000.0;
        majorCharacter.cultivation.maximumQi = 6000.0;
        majorCharacter.cultivation.lastBreakthroughQiCost = 1.0;
        majorCharacter.cultivation.pendingBreakthroughReduction = 1000.0;
        majorCharacter.cultivation.methods.clear();
        terra::core::CultivationMethodState majorMethod;
        majorMethod.id = "major_method";
        majorMethod.activelyCultivated = true;
        majorMethod.talentMultiplier = 1.0;
        majorCharacter.cultivation.methods.push_back(majorMethod);
        check(majorCharacter.attributes.contains("constitution"), "constitution attribute exists");
        majorCharacter.attributes["constitution"].value = 10.0;
        majorCharacter.cultivationMethodAttributeValues["major_method"]["constitution"] = 4.0;
        const auto majorAttempt = cultivation.attemptBreakthrough(majorCharacter, majorCharacter.cultivation);
        check(majorAttempt.success, "guaranteed major breakthrough succeeds");
        check(majorCharacter.cultivation.realmId == "body_integration",
            "major breakthrough enters the destination realm");
        checkNear(majorCharacter.cultivation.maximumQi, 40000.0, 1.0e-9,
            "major entry uses the realm threshold without multiplying stored max Qi");
        checkNear(majorCharacter.cultivation.lastBreakthroughQiCost, 6000.0, 1.0e-9,
            "major entry cost uses the 100x tier and stage floor");
        checkNear(majorCharacter.attributes["constitution"].value, 100.25, 1.0e-9,
            "major entry multiplies base attributes before adding gain");
        checkNear(majorCharacter.cultivationMethodAttributeValues["major_method"]["constitution"],
            40.75, 1.0e-9, "major entry multiplies method-tied attributes before adding gain");
        check(majorAttempt.message.find("x50.00") != std::string::npos &&
            majorAttempt.message.find("x10.00") != std::string::npos,
            "major breakthrough feedback reports applied multipliers");
    }

    // Minor stages add the configured gain without realm-wide multiplication.
    {
        auto minorCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        minorCharacter.cultivation.realmId = "qi_condensation";
        minorCharacter.cultivation.realmStage = 0;
        minorCharacter.cultivation.currentQi = 1.0e6;
        minorCharacter.cultivation.maximumQi = 1.0e6;
        minorCharacter.cultivation.lastBreakthroughQiCost = 10.0;
        minorCharacter.cultivation.pendingBreakthroughReduction = 100.0;
        minorCharacter.cultivation.methods.clear();
        terra::core::CultivationMethodState minorMethod;
        minorMethod.id = "minor_method";
        minorMethod.activelyCultivated = true;
        minorMethod.talentMultiplier = 1.0;
        minorCharacter.cultivation.methods.push_back(minorMethod);
        check(minorCharacter.attributes.contains("constitution"), "constitution attribute exists");
        minorCharacter.attributes["constitution"].value = 10.0;
        minorCharacter.cultivationMethodAttributeValues["minor_method"]["constitution"] = 4.0;
        const auto minorAttempt = cultivation.attemptBreakthrough(minorCharacter, minorCharacter.cultivation);
        check(minorAttempt.success, "guaranteed minor breakthrough succeeds");
        checkNear(minorCharacter.attributes["constitution"].value, 10.025, 1.0e-9,
            "minor stage does not multiply base attributes");
        checkNear(minorCharacter.cultivationMethodAttributeValues["minor_method"]["constitution"],
            4.075, 1.0e-9, "minor stage does not multiply method-tied attributes");
        check(minorAttempt.message.find("retained") != std::string::npos,
            "minor breakthrough feedback reports retained Qi growth multiplier");
    }

    // Only a successful breakthrough advances the cost anchor and spends aids.
    {
        auto successCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        successCharacter.cultivation.realmId = "qi_condensation";
        successCharacter.cultivation.realmStage = 0;
        successCharacter.cultivation.lastBreakthroughQiCost = 10.0;
        successCharacter.cultivation.currentQi = 1000.0;
        successCharacter.cultivation.maximumQi = 1000.0;
        successCharacter.cultivation.pendingBreakthroughReduction = 200.0;
        successCharacter.cultivation.methods.clear();
        const auto successAttempt = cultivation.attemptBreakthrough(successCharacter, successCharacter.cultivation);
        check(successAttempt.success, "guaranteed breakthrough succeeds");
        check(successCharacter.cultivation.realmStage == 1, "successful breakthrough advances the stage");
        checkNear(successCharacter.cultivation.lastBreakthroughQiCost, 20.0, 1.0e-9,
            "successful breakthrough advances the cost anchor");
        checkNear(successCharacter.cultivation.pendingBreakthroughReduction, 0.0, 1.0e-9,
            "pending breakthrough aid is spent by the attempt");

        auto failureCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        failureCharacter.cultivation.realmId = "qi_condensation";
        failureCharacter.cultivation.realmStage = 0;
        failureCharacter.cultivation.lastBreakthroughQiCost = 10.0;
        failureCharacter.cultivation.currentQi = 1000.0;
        failureCharacter.cultivation.maximumQi = 1000.0;
        failureCharacter.cultivation.breakthroughDifficulty = 100.0;
        failureCharacter.cultivation.methods.clear();
        const auto failureAttempt = cultivation.attemptBreakthrough(failureCharacter, failureCharacter.cultivation);
        check(!failureAttempt.success, "impossible breakthrough fails");
        check(failureCharacter.cultivation.realmStage == 0, "failed breakthrough does not advance the stage");
        checkNear(failureCharacter.cultivation.lastBreakthroughQiCost, 10.0, 1.0e-9,
            "failed breakthrough does not advance the cost anchor");
    }

    // Breakthrough difficulty uses the exponential saturation curve and aids reduce it.
    {
        auto chanceCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        chanceCharacter.cultivation.realmId = "qi_condensation";
        chanceCharacter.cultivation.realmStage = 12; // next: Foundation Establishment, base difficulty 30
        chanceCharacter.cultivation.breakthroughDifficulty = 0.0;
        chanceCharacter.cultivation.pendingBreakthroughReduction = 0.0;
        chanceCharacter.cultivation.methods.clear();
        chanceCharacter.spiritualRoot.currentValue = 5.0;
        if (chanceCharacter.attributes.contains("insight")) chanceCharacter.attributes["insight"].value = 5.0;
        checkNear(cultivation.effectiveBreakthroughDifficulty(chanceCharacter.cultivation), 30.0, 1.0e-9,
            "destination stage supplies base breakthrough difficulty");
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation),
            std::pow(0.7, 3.0), 1.0e-9, "difficulty 30 follows the exponential curve");

        chanceCharacter.cultivation.pendingBreakthroughReduction = 20.0;
        checkNear(cultivation.effectiveBreakthroughDifficulty(chanceCharacter.cultivation), 10.0, 1.0e-9,
            "pills and treasures reduce breakthrough difficulty");
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation),
            std::pow(0.9, 3.0), 1.0e-9, "reduced difficulty raises success chance");

        chanceCharacter.cultivation.pendingBreakthroughReduction = 40.0;
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation), 1.0, 1.0e-9,
            "zero difficulty guarantees a breakthrough");

        chanceCharacter.cultivation.breakthroughDifficulty = 80.0;
        chanceCharacter.cultivation.pendingBreakthroughReduction = 10.0;
        checkNear(cultivation.effectiveBreakthroughDifficulty(chanceCharacter.cultivation), 100.0, 1.0e-9,
            "effective difficulty is clamped to 100");
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation), 0.0, 1.0e-9,
            "difficulty 100 makes the breakthrough impossible");
    }

    // Typed breakthrough aid definitions are loaded from data.
    {
        const auto found = fixture.items.items().find("breakthrough_pill");
        check(found != fixture.items.items().end(), "breakthrough pill is registered");
        if (found != fixture.items.items().end())
            checkNear(found->second.breakthroughDifficultyReduction, 10.0, 1.0e-9,
                "breakthrough pill has a typed difficulty reduction");
    }

    // Technique attribute XP rates are data-driven and validated.
    {
        const auto* pushUps = data.technique("push_ups");
        check(pushUps != nullptr, "Push-Ups training technique is registered");
        if (pushUps) {
            check(pushUps->role == "training", "Push-Ups has the training role");
            check(pushUps->physicalDamage == 0.0 && pushUps->soulDamage == 0.0,
                "Push-Ups deals no damage");
            check(pushUps->physicalDefense == 0.0 && pushUps->soulDefense == 0.0,
                "Push-Ups does not defend");
            checkNear(pushUps->attributeXpPerHour.at("strength"), 1.0, 1.0e-9,
                "Push-Ups trains Strength at 1.0 XP/hour");
            checkNear(pushUps->attributeXpPerHour.at("physical_stamina"), 0.5, 1.0e-9,
                "Push-Ups trains Physical Stamina at 0.5 XP/hour");
        }
        const auto* ironStrike = data.technique("iron_strike");
        check(ironStrike != nullptr && ironStrike->attributeXpPerHour.contains("strength"),
            "offensive techniques carry attribute XP rates");
        bool allTechniquesHaveRates = true;
        for (const auto& technique : data.techniques()) {
            if (technique.attributeXpPerHour.empty()) allTechniquesHaveRates = false;
            for (const auto& [attributeId, rate] : technique.attributeXpPerHour)
                check(rate >= 0.0, "technique XP rate is non-negative: " + technique.id + " / " + attributeId);
        }
        check(allTechniquesHaveRates, "every configured technique has attribute XP rates");
    }

    // Deliberate training uses the existing attribute XP and level-up rules,
    // including the potential-grade growth multiplier.
    {
        auto trainee = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        trainee.attributes["strength"].value = 1.0;
        trainee.attributes["strength"].experience = 0.0;
        trainee.attributes["strength"].potentialGrade = "C";
        trainee.attributes["physical_stamina"].value = 1.0;
        trainee.attributes["physical_stamina"].experience = 0.0;
        trainee.attributes["physical_stamina"].potentialGrade = "C";
        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        const auto projection = progression.estimateTechniqueTraining(trainee, "push_ups", 2.0);
        check(projection.success, "training projection succeeds");
        bool projectedStrength = false;
        for (const auto& gain : projection.gains) {
            if (gain.attributeId != "strength") continue;
            projectedStrength = true;
            checkNear(gain.experienceApplied, 2.0, 1.0e-9,
                "projection applies hours x rate for Strength");
        }
        check(projectedStrength, "training projection lists every configured attribute");
        const auto trained = progression.trainTechnique(trainee, "push_ups", 2.0);
        check(trained.success, "deliberate training succeeds");
        checkNear(trainee.attributes["strength"].experience, 2.0, 1.0e-9,
            "training awards Strength XP as rate x hours");
        checkNear(trainee.attributes["physical_stamina"].experience, 1.0, 1.0e-9,
            "training awards Physical Stamina XP as rate x hours");

        auto gifted = trainee;
        gifted.attributes["strength"].experience = 19.5;
        gifted.attributes["strength"].potentialGrade = "S";
        const auto levelUp = progression.trainTechnique(gifted, "push_ups", 1.0);
        check(levelUp.success, "training a potential-grade attribute succeeds");
        checkNear(gifted.attributes["strength"].experience, 3.5, 1.0e-9,
            "S-grade potential multiplies training XP and rolls over the level threshold");
        checkNear(gifted.attributes["strength"].value, 2.0, 1.0e-9,
            "training XP raises the normal attribute value");
        checkNear(terra::core::effectiveAttributeValue(gifted, "strength"), 2.0, 1.0e-9,
            "trained attributes feed the effective attribute value");
    }

    // Combat XP credits one hour per use, capped separately per attribute and
    // reset when a new encounter begins.
    {
        auto fighter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        fighter.attributes["strength"].value = 1.0;
        fighter.attributes["strength"].experience = 0.0;
        fighter.attributes["strength"].potentialGrade = "C";
        fighter.attributes["physical_stamina"].value = 1.0;
        fighter.attributes["physical_stamina"].experience = 0.0;
        fighter.attributes["physical_stamina"].potentialGrade = "C";
        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        progression.beginCombatEncounter();
        int cappedAwards = 0;
        for (int use = 0; use < 12; ++use) {
            const auto award = progression.awardCombatTechnique(fighter, "iron_strike");
            if (award.anyCapped) ++cappedAwards;
        }
        checkNear(progression.creditedCombatHours("strength"), 10.0, 1.0e-9,
            "Strength combat credit caps at 10 hours");
        checkNear(progression.creditedCombatHours("physical_stamina"), 10.0, 1.0e-9,
            "Physical Stamina combat credit caps independently at 10 hours");
        checkNear(fighter.attributes["strength"].experience, 10.0, 1.0e-9,
            "capped combat XP awards only ten hours of Strength XP");
        checkNear(fighter.attributes["physical_stamina"].experience, 5.0, 1.0e-9,
            "capped combat XP applies each attribute's own rate");
        check(cappedAwards >= 2, "combat feedback reports cap-limited awards");
        progression.beginCombatEncounter();
        checkNear(progression.creditedCombatHours("strength"), 0.0, 1.0e-9,
            "a new encounter resets combat XP caps");
    }

    // Technique mastery raises effective stats and evolves rank at max level.
    {
        auto pupil = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::TechniqueProgressionEngine techniques(data, fixture.balance);
        const auto* ironStrike = data.technique("iron_strike");
        check(ironStrike != nullptr, "Iron Strike is registered for mastery tests");
        if (ironStrike) {
            const auto initial = techniques.masteryFor(pupil, *ironStrike);
            check(initial.masteryLevel == 0 && initial.rank >= 1,
                "learned techniques start at mastery level 0");
            const auto baseSkill = techniques.combatSkill(pupil, *ironStrike);
            for (int use = 0; use < 400; ++use) techniques.awardUse(pupil, "iron_strike");
            const auto mastered = techniques.masteryFor(pupil, *ironStrike);
            check(mastered.masteryLevel == ironStrike->maxLevel,
                "combat use trains technique mastery to the maximum level");
            check(mastered.rank >= 2, "maximum mastery evolves a technique to rank 2");
            const auto masteredSkill = techniques.combatSkill(pupil, *ironStrike);
            check(masteredSkill.physicalDamage > baseSkill.physicalDamage,
                "technique mastery increases effective combat stats");

            auto trainee = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
            const auto beforeTraining = techniques.masteryFor(trainee, *ironStrike);
            const auto training = techniques.awardTraining(trainee, "iron_strike", 3.0);
            const auto afterTraining = techniques.masteryFor(trainee, *ironStrike);
            check(training.success, "deliberate training awards technique mastery");
            checkNear(afterTraining.masteryExperience - beforeTraining.masteryExperience, 3.0, 1.0e-9,
                "training mastery XP uses the configured hourly rate");
        }
    }

    // Elemental affinity study and matching-technique effects.
    {
        auto affinityCharacter = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        auto& fire = affinityCharacter.affinities["fire"];
        fire.grade = "C";
        fire.currentValue = 1.0;
        fire.experience = 19.5;
        terra::systems::AffinityProgressionEngine affinities(data, fixture.balance);
        const auto projection = affinities.estimateStudy(affinityCharacter, "fire", 1.0);
        check(projection.success, "affinity study projection succeeds");
        const auto study = affinities.study(affinityCharacter, "fire", 1.0);
        check(study.success, "affinity study succeeds");
        checkNear(fire.currentValue, 2.0, 1.0e-9, "affinity study raises numeric value at the threshold");
        checkNear(fire.experience, 0.5, 1.0e-9, "affinity study rolls over remaining XP");

        auto fast = affinityCharacter;
        fast.affinities["fire"].grade = "S";
        fast.affinities["fire"].currentValue = 1.0;
        fast.affinities["fire"].experience = 0.0;
        affinities.study(fast, "fire", 1.0);
        checkNear(fast.affinities["fire"].experience, 4.0, 1.0e-9,
            "higher affinity grade multiplies study XP");

        auto fighter = affinityCharacter;
        fighter.affinities["fire"].grade = "C";
        fighter.affinities["fire"].currentValue = 0.0;
        fighter.affinities["fire"].experience = 0.0;
        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        progression.beginCombatEncounter();
        progression.awardCombatTechnique(fighter, "flame_palm");
        checkNear(fighter.affinities["fire"].experience, 1.0, 1.0e-9,
            "successful elemental combat use awards affinity XP");

        terra::systems::TechniqueProgressionEngine techniques(data, fixture.balance);
        const auto* flamePalm = data.technique("flame_palm");
        check(flamePalm != nullptr, "Flame Palm is registered");
        if (flamePalm) {
            auto low = fighter;
            low.affinities["fire"].currentValue = 0.0;
            auto high = fighter;
            high.affinities["fire"].currentValue = 10.0;
            const auto lowSkill = techniques.combatSkill(low, *flamePalm);
            const auto highSkill = techniques.combatSkill(high, *flamePalm);
            check(highSkill.physicalDamage > lowSkill.physicalDamage,
                "affinity value increases matching technique output");
            check(highSkill.qiCost < lowSkill.qiCost,
                "affinity value reduces matching technique Qi cost");
        }
    }

    // Shared one-hour activity steps, stopping, and generic job rewards.
    {
        auto worker = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        worker.attributes["strength"].value = 1.0;
        worker.attributes["strength"].experience = 0.0;
        worker.attributes["strength"].potentialGrade = "C";
        terra::systems::ActivityEngine activities(data, fixture.balance);
        terra::core::ActivityState training;
        std::string error;
        check(activities.start(training, worker, terra::core::ActivityKind::TechniqueTraining,
            "push_ups", 2, error), "shared activity starts technique training: " + error);
        check(activities.advanceHour(worker, training).success, "training activity advances one hour");
        checkNear(worker.attributes["strength"].experience, 1.0, 1.0e-9,
            "one activity hour awards one hour of technique XP");
        check(training.completedHours == 1 && training.active,
            "activity records completed hours and remains active");
        training.active = false;
        const auto keptExperience = worker.attributes["strength"].experience;
        checkNear(keptExperience, 1.0, 1.0e-9, "stopping an activity keeps earned gains");

        terra::core::ActivityState hauling;
        check(activities.start(hauling, worker, terra::core::ActivityKind::Activity,
            "hauling", 2, error), "shared activity starts a job: " + error);
        const int stonesBefore = worker.spiritStones;
        check(activities.advanceHour(worker, hauling).success, "job activity advances one hour");
        check(activities.advanceHour(worker, hauling).success, "job activity advances a second hour");
        checkNear(worker.spiritStones, stonesBefore + 4.0, 1.0e-9,
            "job activity awards configured spirit stones per hour");
        check(!hauling.active, "activity deactivates when its duration completes");

        terra::core::ActivityState invalid;
        check(!activities.start(invalid, worker, terra::core::ActivityKind::Activity,
            "missing_activity", 1, error), "unknown activities are rejected");
    }

    // Equipment requirements, weapon damage, armor mitigation, and durability.
    {
        auto equippedCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        const auto& catalog = fixture.items.items();
        const auto sword = catalog.find("iron_sword");
        const auto vest = catalog.find("cloth_vest");
        const auto robe = catalog.find("jade_robe");
        const auto coat = catalog.find("scale_coat");
        const auto spear = catalog.find("spear");
        check(sword != catalog.end() && vest != catalog.end() && robe != catalog.end() &&
            coat != catalog.end() && spear != catalog.end(),
            "equipment items are registered");
        if (sword != catalog.end() && vest != catalog.end() && robe != catalog.end() && coat != catalog.end()) {
            check(equippedCharacter.inventory.add(sword->second, 1), "sword can be added");
            check(equippedCharacter.inventory.add(vest->second, 1), "vest can be added");
            check(equippedCharacter.inventory.add(spear->second, 1), "spear can be added");
            terra::systems::EquipmentEngine equipment(data, fixture.items, fixture.balance);

            equippedCharacter.attributes["strength"].value = 5.0;
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Full, "met physical requirements are full strength");
            equippedCharacter.attributes["strength"].value = 2.0;
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Reduced,
                "physical equipment at half requirement is reduced to one third");
            equippedCharacter.attributes["strength"].value = 1.0;
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Unusable,
                "physical equipment below half requirement is unusable");
            equippedCharacter.attributes["spiritual_essence"].value = 1.0;
            check(equipment.evaluate(equippedCharacter, robe->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Unusable,
                "magical equipment requires every listed attribute");

            equippedCharacter.attributes["strength"].value = 10.0;
            std::string equipError;
            check(equipment.equip(equippedCharacter, "main_hand", "iron_sword", equipError),
                "weapon can be equipped: " + equipError);
            check(equipment.equip(equippedCharacter, "body", "cloth_vest", equipError),
                "armor can be equipped: " + equipError);
            terra::core::CombatSkill bare;
            bare.physicalDamage = 10.0;
            const auto armed = equipment.applyWeapon(equippedCharacter, bare);
            check(armed.physicalDamage > bare.physicalDamage,
                "equipped weapon adds attack damage");
            terra::core::Combatant armored;
            armored.maximumPhysicalHp = armored.physicalHp = 1000.0;
            equipment.applyArmor(equippedCharacter, armored);
            check(armored.armorPhysicalReductionPercent > 0.0,
                "equipped armor supplies physical reduction");
            check(armored.armorDurability > 0, "equipped armor supplies durability");
            check(armored.armorFlatPhysicalDefense > 0.0,
                "equipped armor supplies flat defense through the armor layer");

            terra::systems::CombatEngine equipmentCombat(fixture.balance);
            terra::core::Combatant attacker;
            attacker.strength = 5.0;
            attacker.momentum = 0.0;
            auto unarmored = armored;
            unarmored.armorPhysicalReductionPercent = 0.0;
            unarmored.armorPhysicalAbsorptionCap = 0.0;
            unarmored.armorLayers.clear();
            unarmored.armorDurability = 0;
            unarmored.armorFlatPhysicalDefense = 0.0;
            unarmored.armorFlatSoulDefense = 0.0;
            terra::core::Combatant armoredTarget = armored;
            equipmentCombat.resolveAttack(attacker, unarmored,
                terra::core::CombatAction::Attack, 20.0, 0.0, 1.0);
            equipmentCombat.resolveAttack(attacker, armoredTarget,
                terra::core::CombatAction::Attack, 20.0, 0.0, 1.0);
            check(armoredTarget.physicalHp > unarmored.physicalHp,
                "armor reduces physical HP loss");
            check(!armoredTarget.pendingArmorDurabilityLossBySlot.empty(),
                "heavy hits damage equipped armor durability");
            checkNear(armoredTarget.armorFlatPhysicalDefense, 0.0, 1.0e-9,
                "destroyed armor stops contributing flat defense");
            int durabilityBefore = 0;
            for (const auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "cloth_vest") { durabilityBefore = stack.durability; break; }
            equipment.applyDurabilityLoss(equippedCharacter,
                armoredTarget.pendingArmorDurabilityLossBySlot);
            int durabilityAfter = 0;
            for (const auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "cloth_vest") { durabilityAfter = stack.durability; break; }
            check(durabilityAfter < durabilityBefore,
                "armor durability loss is applied to the inventory");

            const auto hood = catalog.find("padded_hood");
            check(hood != catalog.end(), "head armor is registered");
            if (hood != catalog.end()) {
                equippedCharacter.inventory.add(hood->second, 1);
                check(equipment.equip(equippedCharacter, "head", "padded_hood", equipError),
                    "head armor equips: " + equipError);
                terra::core::Combatant headTarget;
                headTarget.maximumPhysicalHp = headTarget.physicalHp = 1000.0;
                equipment.applyArmor(equippedCharacter, headTarget);
                attacker.strength = 1.0;
                attacker.targetAnatomy = "head";
                equipmentCombat.resolveAttack(attacker, headTarget,
                    terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
                check(headTarget.pendingArmorDurabilityLossBySlot.contains("head"),
                    "damage is assigned to the non-body armor slot that absorbed it");
                checkNear(headTarget.armorFlatPhysicalDefense, 0.0, 1.0e-9,
                    "destroyed head armor stops contributing flat defense");
                int hoodBefore = 0;
                for (const auto& stack : equippedCharacter.inventory.stacks)
                    if (stack.itemId == "padded_hood") { hoodBefore = stack.durability; break; }
                equipment.applyDurabilityLoss(equippedCharacter,
                    headTarget.pendingArmorDurabilityLossBySlot);
                int hoodAfter = 0;
                for (const auto& stack : equippedCharacter.inventory.stacks)
                    if (stack.itemId == "padded_hood") { hoodAfter = stack.durability; break; }
                check(hoodAfter < hoodBefore, "head-armor durability loss is persisted");
            }

            equippedCharacter.spiritStones = 1000;
            for (auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "spear") stack.durability = 10;
            const int repairCost = equipment.repairCost(equippedCharacter, "spear");
            check(repairCost > 0, "damaged gear has a repair cost");
            const int stonesBeforeRepair = equippedCharacter.spiritStones;
            std::string repairMessage;
            check(equipment.repair(equippedCharacter, "spear", repairMessage),
                "damaged gear can be repaired: " + repairMessage);
            check(equippedCharacter.spiritStones < stonesBeforeRepair,
                "repair deducts spirit stones");
            for (const auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "spear")
                    check(stack.durability == spear->second.maximumDurability,
                        "repair restores maximum durability");

            check(equipment.unequip(equippedCharacter, "main_hand", equipError),
                "weapon can be unequipped: " + equipError);
            for (auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "spear") stack.durability = 0;
            check(!equipment.equip(equippedCharacter, "main_hand", "spear", equipError),
                "broken gear cannot be equipped");
            check(equipment.repair(equippedCharacter, "spear", repairMessage),
                "broken gear can be repaired");
            check(equipment.equip(equippedCharacter, "main_hand", "spear", equipError),
                "repaired gear can be equipped again: " + equipError);
            check(!equipment.equip(equippedCharacter, "main_hand", "iron_sword", equipError),
                "occupied slot requires an explicit swap");

            const auto rune = catalog.find("flame_rune");
            check(rune != catalog.end(), "rune item is registered");
            if (rune != catalog.end()) {
                equippedCharacter.inventory.add(rune->second, 1);
                const double beforeRune = equipment.effectiveWeaponPhysical(equippedCharacter,
                    spear->second);
                std::string runeMessage;
                check(equipment.socketRune(equippedCharacter, "spear", "flame_rune", runeMessage),
                    "rune sockets into a weapon: " + runeMessage);
                const double afterRune = equipment.effectiveWeaponPhysical(equippedCharacter,
                    spear->second);
                check(afterRune > beforeRune, "socketed rune increases weapon damage");
                check(equipment.unsocketRune(equippedCharacter, "spear", 0, runeMessage),
                    "rune can be unsocketed: " + runeMessage);
            }

            terra::core::ItemDefinition scaled = sword->second;
            scaled.scalingAttribute = "strength";
            scaled.scalingPerPoint = 0.05;
            auto weakArms = equippedCharacter;
            weakArms.attributes["strength"].value = 1.0;
            auto strongArms = equippedCharacter;
            strongArms.attributes["strength"].value = 10.0;
            check(equipment.effectiveWeaponPhysical(strongArms, scaled) >
                equipment.effectiveWeaponPhysical(weakArms, scaled),
                "weapon damage scales with its configured attribute");
        }
    }

    // Persistent injuries write back from combat, affect anatomy, and heal on
    // the shared clock.
    {
        auto injured = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::InjuryEngine injuries(data, fixture.balance);
        terra::systems::DerivedStatsEngine injuryDerived(data, fixture.balance);
        check(!injured.anatomy.nodes.empty(), "injury test character has anatomy");
        if (!injured.anatomy.nodes.empty()) {
            auto& node = injured.anatomy.nodes.begin()->second;
            const double baselineEfficiency = injured.anatomy.efficiency(node.soulNode);
            terra::core::Combatant combatant = injuryDerived.makeCombatant(injured, "Injured");
            combatant.anatomyHealth[node.id] = node.maximumIntegrity *
                fixture.balance.injury.injuryThresholdFraction * 0.5;
            injuries.syncFromCombat(injured, combatant);
            check(!injured.injuries.empty(), "combat damage creates a persistent injury");
            check(injured.anatomy.nodes[node.id].integrity < node.maximumIntegrity,
                "injury reduces anatomy integrity");
            check(injured.anatomy.efficiency(node.soulNode) < baselineEfficiency,
                "injury reduces anatomy efficiency used by derived stats");

            const auto serious = injured.injuries.front();
            if (serious.requiresTreatment) {
                injuries.advanceHours(injured, 24.0);
                check(!injured.injuries.empty(), "untreated serious injuries do not heal away");
                check(injuries.treat(injured, injured.injuries.front().id),
                    "serious injuries can be treated");
            }
            const int healed = injuries.advanceHours(injured, 10000.0);
            check(healed >= 1, "time heals persistent injuries");
            check(injured.injuries.empty(), "healed injuries are removed");
            checkNear(injured.anatomy.nodes[node.id].integrity, node.maximumIntegrity, 1.0e-9,
                "healing restores anatomy integrity");
        }

        auto injuryPenaltyCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        const auto healthyStats = injuryDerived.compute(injuryPenaltyCharacter);
        terra::core::Injury minor;
        minor.id = "minor_penalty";
        minor.anatomyNode = "torso";
        minor.severity = terra::core::InjurySeverity::Minor;
        minor.healingHoursRemaining = 10.0;
        injuryPenaltyCharacter.injuries.push_back(minor);
        const auto minorStats = injuryDerived.compute(injuryPenaltyCharacter);
        check(minorStats.physicalStamina < healthyStats.physicalStamina,
            "a minor active injury applies a severity penalty");
        minor.severity = terra::core::InjurySeverity::Critical;
        injuryPenaltyCharacter.injuries.front() = minor;
        const auto criticalStats = injuryDerived.compute(injuryPenaltyCharacter);
        check(criticalStats.physicalStamina < minorStats.physicalStamina,
            "critical injuries apply a stronger severity penalty");
    }

    // Needs, fatigue, eating, sleep, and realm suppression.
    {
        auto resting = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::NeedsEngine needs(fixture.balance);
        terra::systems::DerivedStatsEngine needsDerived(data, fixture.balance);
        const auto freshStats = needsDerived.compute(resting);
        needs.advanceHours(resting, 10.0, terra::core::ActivityKind::Activity);
        check(resting.needs.hunger > 0.0 && resting.needs.sleepNeed > 0.0,
            "time increases hunger and sleep need");
        check(resting.needs.physicalFatigue < 100.0,
            "mundane activity reduces remaining physical fatigue");
        check(resting.needs.mentalFatigue < 100.0,
            "activity reduces remaining mental fatigue");

        auto exhausted = resting;
        exhausted.needs.physicalFatigue = 0.0;
        exhausted.needs.mentalFatigue = 0.0;
        const auto fatiguedStats = needsDerived.compute(exhausted);
        check(fatiguedStats.physicalStamina < freshStats.physicalStamina,
            "low fatigue applies a derived-stat debuff");

        const double hungerBefore = resting.needs.hunger;
        needs.eat(resting, 30.0);
        check(resting.needs.hunger < hungerBefore, "eating reduces hunger");

        auto sleeper = resting;
        sleeper.needs.sleepNeed = 80.0;
        sleeper.needs.physicalFatigue = 20.0;
        sleeper.needs.mentalFatigue = 30.0;
        needs.advanceHours(sleeper, 8.0, terra::core::ActivityKind::Sleep);
        check(sleeper.needs.sleepNeed < 80.0, "sleep reduces sleep need");
        check(sleeper.needs.physicalFatigue > 20.0, "sleep restores physical fatigue");
        check(sleeper.needs.mentalFatigue > 30.0, "sleep restores mental fatigue");

        auto advanced = resting;
        advanced.cultivation.realmId = "core_formation";
        const double hungerBeforeAdvanced = advanced.needs.hunger;
        needs.advanceHours(advanced, 24.0, terra::core::ActivityKind::None);
        checkNear(advanced.needs.hunger, hungerBeforeAdvanced, 1.0e-9,
            "Golden Core and later realms do not accumulate hunger");
    }

    // Town data, service schedules, buying, selling, meals, and lodging.
    {
        check(data.towns().size() == 2, "two starter towns are loaded");
        if (!data.towns().empty()) {
            terra::core::GameState townState;
            townState.hasCharacter = true;
            townState.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 0);
            townState.character.spiritStones = 100;
            townState.hoursIntoDay = 12.0;
            const auto& town = data.towns().front();
            check(!town.buildings.empty() && !town.npcs.empty(),
                "town has buildings and persistent residents");
            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            terra::core::Npc merchant;
            merchant.persistentId = town.buildings.front().npcId;
            merchant.character.name = "Test Merchant";
            merchant.settlementId = town.id;
            merchant.workStartHour = 8;
            merchant.workEndHour = 18;
            townState.world.npcs.push_back(merchant);
            std::string reason;
            check(towns.serviceAvailable(townState, town, town.buildings.front().id, reason),
                "service is available during work hours: " + reason);
            townState.hoursIntoDay = 2.0;
            check(!towns.serviceAvailable(townState, town, town.buildings.front().id, reason),
                "service is unavailable outside work hours");
            townState.hoursIntoDay = 12.0;

            towns.ensureStock(townState);
            const auto itemId = town.buildings.front().stockItemIds.front();
            const auto item = fixture.items.items().find(itemId);
            check(item != fixture.items.items().end(), "town stock item is registered");
            if (item != fixture.items.items().end()) {
                const int beforeStones = townState.character.spiritStones;
                const int expectedPrice = towns.buyPrice(townState.character, item->second);
                std::string message;
                check(towns.buy(townState, town.id, town.buildings.front().id, itemId, message),
                    "town purchase succeeds: " + message);
                check(townState.character.spiritStones == beforeStones - expectedPrice,
                    "purchase deducts the reputation-adjusted price");
                check(towns.sell(townState.character, itemId, 1, message),
                    "town sale succeeds: " + message);
                check(townState.character.spiritStones > beforeStones - expectedPrice,
                    "sale grants adjusted value");
                check(towns.buyPrice(townState.character, item->second, 0,
                    fixture.balance.town.restockQuantity) >=
                    towns.buyPrice(townState.character, item->second,
                        fixture.balance.town.restockQuantity,
                        fixture.balance.town.restockQuantity),
                    "low stock raises the purchase price");
            }
        }
    }

    // Game session initializes towns, persistent NPCs, and town stock.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        auto hero = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        session.beginNewGame(hero);
        check(session.state().world.npcs.size() == 14,
            "new game spawns fourteen persistent town NPCs");
        check(session.state().townStock.size() == 2, "new game initializes both town stocks");
        session.state().hoursIntoDay = 12.0;
        session.character().spiritStones = 100;
        bool foundNpc = false;
        for (const auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_merchant") foundNpc = true;
        check(foundNpc, "town service NPC identity is persistent");
        double npcHungerBefore = 0.0;
        for (const auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_merchant")
                npcHungerBefore = npc.character.needs.hunger;
        session.advanceHours(24.0);
        double npcHungerAfter = 0.0;
        for (const auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_merchant")
                npcHungerAfter = npc.character.needs.hunger;
        check(npcHungerAfter > npcHungerBefore, "NPC needs advance with the shared clock");

        terra::app::GameSession collapseSession(data, fixture.items, fixture.balance);
        collapseSession.beginNewGame(hero);
        collapseSession.character().needs.physicalFatigue = 0.0;
        collapseSession.character().needs.mentalFatigue = 0.0;
        terra::core::Command restDay;
        restDay.type = terra::core::CommandType::AdvanceDay;
        collapseSession.execute(restDay);
        check(collapseSession.state().activity.kind == terra::core::ActivityKind::Sleep,
            "extreme fatigue forces sleep");

        terra::app::GameSession starvingSession(data, fixture.items, fixture.balance);
        starvingSession.beginNewGame(hero);
        starvingSession.character().cultivation.maximumQi = 100.0;
        starvingSession.character().cultivation.currentQi = 100.0;
        starvingSession.character().needs.hunger = 100.0;
        starvingSession.execute(restDay);
        check(starvingSession.character().cultivation.maximumQi < 100.0,
            "starvation erodes maximum Qi");
        terra::core::Command buy;
        buy.type = terra::core::CommandType::BuyItem;
        buy.locationId = "green_river_town";
        buy.buildingId = "green_river_general";
        buy.targetId = "travel_ration";
        const auto purchase = session.execute(buy);
        check(purchase.success, "session buy command completes a town purchase: " + purchase.message);

        terra::core::Command travel;
        travel.type = terra::core::CommandType::TravelToTown;
        travel.locationId = "cloudstep_market";
        const auto travelResult = session.execute(travel);
        check(travelResult.success, "town travel succeeds: " + travelResult.message);
        check(session.state().currentTownId == "cloudstep_market",
            "town travel updates the current town");
        session.state().townStock["green_river_town"]["green_river_general:travel_ration"] = 0;
        for (int day = 0; day < fixture.balance.town.restockIntervalDays; ++day) {
            terra::core::Command advanceDay;
            advanceDay.type = terra::core::CommandType::AdvanceDay;
            session.execute(advanceDay);
        }
        check(session.state().townStock["green_river_town"]["green_river_general:travel_ration"] >=
            fixture.balance.town.restockQuantity,
            "town stock restocks after the configured interval");

        terra::core::Command beginActivity;
        beginActivity.type = terra::core::CommandType::BeginActivity;
        beginActivity.activityKind = terra::core::ActivityKind::TechniqueTraining;
        beginActivity.targetId = "push_ups";
        beginActivity.amount = 2.0;
        check(session.execute(beginActivity).success, "session starts a timed activity");
        terra::core::Command advanceOne;
        advanceOne.type = terra::core::CommandType::AdvanceActivity;
        advanceOne.amount = 1.0;
        session.execute(advanceOne);
        const auto activitySavePath = (std::filesystem::temp_directory_path() /
            "terra_activity_resume.json").string();
        session.setSavePath(activitySavePath);
        std::string activitySaveMessage;
        check(session.save(activitySaveMessage), "activity state saves");
        terra::app::GameSession resumedSession(data, fixture.items, fixture.balance);
        resumedSession.setSavePath(activitySavePath);
        std::string activityLoadMessage;
        check(resumedSession.load(activityLoadMessage), "activity state loads");
        check(resumedSession.state().activity.active &&
            resumedSession.state().activity.completedHours == 1,
            "loaded activity resumes at its completed hour");
        check(activityLoadMessage.find("Resumed") != std::string::npos,
            "load feedback reports the resumed activity");
        std::error_code activityFileError;
        std::filesystem::remove(activitySavePath, activityFileError);

        auto interruptionBalance = fixture.balance;
        interruptionBalance.activity.interruptionChancePerHour = 1.0;
        terra::app::GameSession interruptionSession(data, fixture.items, interruptionBalance);
        interruptionSession.beginNewGame(hero);
        terra::core::Command interruptBegin = beginActivity;
        interruptionSession.execute(interruptBegin);
        const auto interrupted = interruptionSession.execute(advanceOne);
        check(interrupted.message.find("Interrupted") != std::string::npos,
            "configured world-event interruption stops an activity");
        check(interruptionSession.state().activity.completedHours == 0,
            "interrupted hour is not awarded");

        session.advanceHours(24.0);
        check(session.state().world.day > 0, "session clock advances world days");
        session.resetForNewGame();
        check(!session.hasCharacter(), "new-game reset clears the previous character");
        check(session.state().world.day == 0 && session.state().world.npcs.empty() &&
            session.state().hoursIntoDay == 0.0,
            "new-game reset clears previous world, NPCs, and clock state");
    }

    // Critical-organ global Physical HP and anatomy targeting.
    {
        terra::systems::CombatEngine anatomyCombat(fixture.balance);
        const auto makeTarget = []() {
            terra::core::Combatant target;
            target.name = "Anatomy Target";
            target.maximumPhysicalHp = target.physicalHp = 1000.0;
            target.maximumSoulHp = target.soulHp = 1000.0;
            target.bodyDefense = 0.0;
            target.soulDefense = 0.0;
            target.anatomyHealth = {{"head", 100.0}, {"heart", 100.0}, {"lungs", 100.0},
                {"lower_dantian", 100.0}, {"left_arm", 100.0}, {"right_arm", 100.0},
                {"left_leg", 100.0}, {"right_leg", 100.0}};
            target.anatomyMaximumHealth = target.anatomyHealth;
            target.anatomyWeights = {{"head", 2.0}, {"heart", 1.0}, {"lungs", 1.0},
                {"lower_dantian", 1.0}, {"left_arm", 0.5}, {"right_arm", 0.5},
                {"left_leg", 0.5}, {"right_leg", 0.5}};
            target.anatomySoulNodes = {{"head", false}, {"heart", false}, {"lungs", false},
                {"lower_dantian", false}, {"left_arm", false}, {"right_arm", false},
                {"left_leg", false}, {"right_leg", false}};
            target.anatomyCritical = {{"head", true}, {"heart", true}, {"lungs", true},
                {"lower_dantian", true}, {"left_arm", false}, {"right_arm", false},
                {"left_leg", false}, {"right_leg", false}};
            return target;
        };
        terra::core::Combatant attacker;
        attacker.name = "Attacker";
        attacker.strength = 0.0;

        auto target = makeTarget();
        attacker.targetAnatomy = "heart";
        anatomyCombat.resolveAttack(attacker, target, terra::core::CombatAction::Attack,
            50.0, 0.0, 1.0);
        checkNear(target.physicalHp / target.maximumPhysicalHp, 0.5, 1.0e-9,
            "a critical organ at 50 percent caps global Physical HP at 50 percent");

        const double afterHeart = target.physicalHp;
        attacker.targetAnatomy = "left_arm";
        anatomyCombat.resolveAttack(attacker, target, terra::core::CombatAction::Attack,
            25.0, 0.0, 1.0);
        check(target.physicalHp < afterHeart,
            "non-critical part damage lowers global Physical HP further");

        attacker.targetAnatomy = "lungs";
        anatomyCombat.resolveAttack(attacker, target, terra::core::CombatAction::Attack,
            50.0, 0.0, 1.0);
        check(target.physicalHp < afterHeart,
            "additional critical-organ damage lowers global Physical HP further");

        auto destroyed = makeTarget();
        attacker.targetAnatomy = "heart";
        anatomyCombat.resolveAttack(attacker, destroyed, terra::core::CombatAction::Attack,
            100.0, 0.0, 1.0);
        checkNear(destroyed.physicalHp, 0.0, 1.0e-9,
            "a destroyed critical organ reduces Physical HP to zero");
        check(!destroyed.alive, "critical-organ destruction ends combat");

        auto invalidTarget = makeTarget();
        attacker.targetAnatomy = "torso";
        const auto invalid = anatomyCombat.resolveAttack(attacker, invalidTarget,
            terra::core::CombatAction::Attack, 50.0, 0.0, 1.0);
        check(invalid.message.find("Invalid target") != std::string::npos,
            "invalid anatomy targets are rejected with a clear message");
        checkNear(invalidTarget.physicalHp, 1000.0, 1.0e-9,
            "invalid targeting does not damage the target");
        attacker.targetAnatomy = "heart";
        const auto valid = anatomyCombat.resolveAttack(attacker, invalidTarget,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        check(valid.message.find("Invalid target") == std::string::npos,
            "actual anatomy nodes are valid targets");

        auto fallbackTarget = makeTarget();
        const auto fallback = anatomyCombat.performBasicDefense(fallbackTarget, 5.0, 0.0);
        check(fallback.message.find("instead") != std::string::npos,
            "internal damage paths report deterministic target fallback");

        auto targeting = makeTarget();
        targeting.anatomyTargetingFactor = {{"head", 0.5}, {"heart", 0.4}, {"lungs", 0.5},
            {"lower_dantian", 0.6}, {"left_arm", 1.0}, {"right_arm", 1.0},
            {"left_leg", 0.9}, {"right_leg", 0.9}};
        check(anatomyCombat.recommendedAnatomyTarget(targeting) == "left_arm",
            "auto-target selects the highest-scoring physical node");
        auto normalHeart = targeting;
        normalHeart.anatomyTargetDamageMultiplier["heart"] = 1.0;
        auto vulnerableHeart = targeting;
        vulnerableHeart.anatomyTargetDamageMultiplier["heart"] = 2.0;
        attacker.targetAnatomy = "heart";
        anatomyCombat.resolveAttack(attacker, normalHeart, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0);
        anatomyCombat.resolveAttack(attacker, vulnerableHeart, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0);
        check(vulnerableHeart.physicalHp < normalHeart.physicalHp,
            "per-node targeting damage modifiers affect the hit");

        auto chanceTarget = makeTarget();
        chanceTarget.anatomyHealth["torso"] = 100.0;
        chanceTarget.anatomyMaximumHealth["torso"] = 100.0;
        chanceTarget.anatomyWeights["torso"] = 3.0;
        chanceTarget.anatomySoulNodes["torso"] = false;
        chanceTarget.anatomyCritical["torso"] = false;
        chanceTarget.anatomyTargetHitChance = {{"head", 0.15}, {"torso", 0.20},
            {"heart", 1.0}, {"lungs", 1.0}, {"lower_dantian", 1.0}, {"left_arm", 1.0},
            {"right_arm", 1.0}, {"left_leg", 1.0}, {"right_leg", 1.0}};
        chanceTarget.anatomyTargetSpeedMultiplier = {{"head", 0.65}, {"torso", 0.75},
            {"left_arm", 1.0}, {"right_arm", 1.0}};
        attacker.dexterity = 5.0;
        chanceTarget.dexterity = 5.0;
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "head"), 0.15, 1.0e-9,
            "head has a low base hit chance at equal Dexterity");
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "torso"), 0.20, 1.0e-9,
            "torso has a low base hit chance at equal Dexterity");
        chanceTarget.anatomyProtectedByTorso["heart"] = true;
        chanceTarget.anatomyHealth["torso"] = 100.0;
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "heart"), 0.01, 1.0e-9,
            "protected organs are nearly impossible to hit through a healthy torso");
        chanceTarget.anatomyHealth["torso"] = 50.0;
        check(anatomyCombat.targetedHitChance(attacker, chanceTarget, "heart") > 0.30,
            "damaged torso exposes protected organs");
        chanceTarget.anatomyHealth["left_arm"] = 0.0;
        chanceTarget.anatomyHealth["right_arm"] = 0.0;
        check(anatomyCombat.targetedHitChance(attacker, chanceTarget, "torso") > 0.60,
            "damaged arms expose the torso");
        chanceTarget.anatomyHealth["left_arm"] = 100.0;
        chanceTarget.anatomyHealth["right_arm"] = 100.0;
        attacker.dexterity = 10.0;
        checkNear(anatomyCombat.targetedHitChance(attacker, chanceTarget, "head"), 0.50, 1.0e-9,
            "higher attacker Dexterity raises head hit chance");
        checkNear(anatomyCombat.targetingSpeedMultiplier(chanceTarget, "head"), 0.65, 1.0e-9,
            "head targeting slows the attack speed multiplier");

        chanceTarget.anatomyTargetHitChance["head"] = 0.0;
        attacker.dexterity = 1.0;
        chanceTarget.dexterity = 100.0;
        attacker.targetAnatomy = "head";
        auto redirected = chanceTarget;
        const auto redirectResult = anatomyCombat.resolveAttack(attacker, redirected,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        check(redirectResult.message.find("right_arm") != std::string::npos,
            "failed head strike is redirected to an arm");
        check(redirected.anatomyHealth["right_arm"] < 100.0,
            "redirected blow damages the arm");
        checkNear(redirected.anatomyHealth["head"], 100.0, 1.0e-9,
            "failed head strike does not damage the head");

        auto leftArmTarget = chanceTarget;
        leftArmTarget.anatomyHealth.erase("right_arm");
        leftArmTarget.anatomyMaximumHealth.erase("right_arm");
        leftArmTarget.anatomyWeights.erase("right_arm");
        attacker.dexterity = 1.0;
        attacker.targetAnatomy = "head";
        const auto leftRedirect = anatomyCombat.resolveAttack(attacker, leftArmTarget,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        check(leftRedirect.message.find("left_arm") != std::string::npos,
            "failed head strike falls back to the left arm when the right arm is unavailable");

        auto reactionTarget = chanceTarget;
        reactionTarget.anatomyTargetHitChance["torso"] = 0.0;
        reactionTarget.anatomyHealth["torso"] = 100.0;
        reactionTarget.anatomyHealth["left_arm"] = 100.0;
        reactionTarget.anatomyHealth["right_arm"] = 100.0;
        attacker.dexterity = 1.0;
        reactionTarget.dexterity = 100.0;
        attacker.targetAnatomy = "torso";
        const auto reaction = anatomyCombat.resolveReaction(reactionTarget, attacker,
            terra::core::CombatAction::Endure, 20.0, 0.0);
        check(reaction.message.find("right_arm") != std::string::npos,
            "basic reactions use the selected torso target and redirect on failure");
        checkNear(reactionTarget.anatomyHealth["torso"], 100.0, 1.0e-9,
            "failed torso strike does not damage the torso during a reaction");
        check(reactionTarget.anatomyHealth["right_arm"] < 100.0,
            "failed torso strike damages the arm during a reaction");

        auto successfulTorso = chanceTarget;
        successfulTorso.anatomyTargetHitChance["torso"] = 1.0;
        attacker.targetAnatomy = "torso";
        const auto landedTorso = anatomyCombat.resolveReaction(successfulTorso, attacker,
            terra::core::CombatAction::Endure, 20.0, 0.0);
        check(landedTorso.message.find("instead") == std::string::npos,
            "successful torso strike does not redirect");
        check(successfulTorso.anatomyHealth["torso"] < 100.0,
            "successful torso strike damages the torso");
    }

    // Weapons and techniques scale with required-limb condition.
    {
        auto anatomyCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        anatomyCharacter.attributes["strength"].value = 10.0;
        anatomyCharacter.attributes["dexterity"].value = 10.0;
        const auto& catalog = fixture.items.items();
        const auto sword = catalog.find("iron_sword");
        const auto spear = catalog.find("spear");
        check(sword != catalog.end() && spear != catalog.end(), "anatomy weapons are registered");
        if (sword != catalog.end() && spear != catalog.end()) {
            terra::systems::EquipmentEngine equipment(data, fixture.items, fixture.balance);
            terra::systems::TechniqueProgressionEngine techniques(data, fixture.balance);
            anatomyCharacter.inventory.add(sword->second, 1);
            anatomyCharacter.inventory.add(spear->second, 1);
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
            anatomyCharacter.anatomy.nodes["left_arm"].integrity =
                anatomyCharacter.anatomy.nodes["left_arm"].maximumIntegrity;
            std::string equipError;
            check(equipment.equip(anatomyCharacter, "main_hand", "iron_sword", equipError),
                "one-handed weapon equips with a healthy arm: " + equipError);
            terra::core::CombatSkill baseSkill;
            const auto full = equipment.applyWeapon(anatomyCharacter, baseSkill);
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.5;
            const auto half = equipment.applyWeapon(anatomyCharacter, baseSkill);
            checkNear(half.physicalDamage, full.physicalDamage * 0.5, 1.0e-9,
                "one-handed weapon damage scales with required arm condition");
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.05;
            const auto blocked = equipment.applyWeapon(anatomyCharacter, baseSkill);
            check(!blocked.anatomyUsable,
                "a required arm below ten percent prevents wielding the weapon");
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
            const auto healedWeapon = equipment.applyWeapon(anatomyCharacter, baseSkill);
            checkNear(healedWeapon.physicalDamage, full.physicalDamage, 1.0e-9,
                "healing restores weapon effectiveness automatically");

            anatomyCharacter.inventory.equipmentSlots.erase("main_hand");
            check(equipment.equip(anatomyCharacter, "main_hand", "spear", equipError),
                "two-handed weapon equips with healthy arms: " + equipError);
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.6;
            const auto twoHanded = equipment.applyWeapon(anatomyCharacter, baseSkill);
            checkNear(twoHanded.physicalDamage, 6.0 * 0.6 * (1.0 + 10.0 * 0.03), 1.0e-9,
                "two-handed weapons use the weaker required arm and attribute scaling");

            const auto* ironStrike = data.technique("iron_strike");
            check(ironStrike != nullptr, "anatomy-dependent technique is registered");
            if (ironStrike) {
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.5;
                const auto halfTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                checkNear(halfTechnique.physicalDamage, ironStrike->physicalDamage * 0.5, 1.0e-9,
                    "technique damage scales with its required anatomy");
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.05;
                const auto blockedTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                check(!blockedTechnique.anatomyUsable,
                    "a required arm below ten percent blocks the technique");
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
                const auto healedTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                checkNear(healedTechnique.physicalDamage, ironStrike->physicalDamage, 1.0e-9,
                    "healing restores anatomy-dependent technique effectiveness");
            }
        }
    }

    // Insight/Divine Sense conceal enemy HP, anatomy, and magical detail.
    {
        auto observer = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::PerceptionEngine perception(data, fixture.balance);
        terra::systems::DerivedStatsEngine perceptionDerived(data, fixture.balance);
        auto target = perceptionDerived.makeCombatant(observer, "Target");
        observer.attributes["insight"].value = 0.0;
        observer.attributes["divine_sense"].value = 0.0;
        auto profile = perception.evaluate(observer, target.powerRating, target);
        check(!profile.seeEnemyHp, "low Insight hides enemy HP");
        check(!profile.seeInternalAnatomy, "low Insight hides internal anatomy");
        observer.attributes["insight"].value = 10.0;
        observer.attributes["divine_sense"].value = 10.0;
        profile = perception.evaluate(observer, target.powerRating, target);
        check(profile.seeEnemyHp, "high Insight reveals enemy HP");
        check(profile.seeInternalAnatomy, "high Insight and Divine Sense reveal internal anatomy");
        auto farStronger = target;
        farStronger.powerRating = target.powerRating * 3.0;
        profile = perception.evaluate(observer, target.powerRating, farStronger);
        check(!profile.seeEnemyHp && !profile.seeInternalAnatomy,
            "vastly stronger opponents remain concealed");
        auto higherRealm = target;
        higherRealm.realmRank = 3;
        profile = perception.evaluate(observer, target.powerRating, higherRealm);
        check(!profile.seeEnemyHp && !profile.seeInternalAnatomy,
            "higher-realm opponents remain concealed");
        check(target.anatomyInternal.contains("heart") && target.anatomyInternal.at("heart"),
            "heart is marked as internal anatomy");
    }

    // Higher combat-AI tiers choose sensible skills from the same input.
    {
        terra::core::CombatSkill lightDefense;
        lightDefense.name = "Light Defense";
        lightDefense.defensive = true;
        lightDefense.physicalDefense = 8.0;
        lightDefense.qiCost = 2.0;
        terra::core::CombatSkill heavyStrike;
        heavyStrike.name = "Heavy Strike";
        heavyStrike.physicalDamage = 20.0;
        heavyStrike.qiCost = 10.0;
        heavyStrike.staminaCost = 10.0;
        const std::vector<terra::core::CombatSkill> skills{lightDefense, heavyStrike};
        const auto trained = terra::systems::CombatAIEngine::chooseAction(skills,
            terra::core::CombatAITier::Trained, 100.0, 100.0);
        check(trained.valid, "Trained AI chooses an affordable skill");
        const auto tactical = terra::systems::CombatAIEngine::chooseAction(skills,
            terra::core::CombatAITier::Tactical, 5.0, 10.0);
        check(tactical.valid && tactical.skill.defensive,
            "Tactical AI favors defense under low resources");
        const auto genius = terra::systems::CombatAIEngine::chooseAction(skills,
            terra::core::CombatAITier::Genius, 100.0, 100.0);
        check(genius.valid, "Genius AI chooses an affordable skill");
    }

    // Leg condition affects escape ability.
    {
        terra::core::Combatant runner;
        terra::core::Combatant pursuer;
        runner.speed = 20.0;
        pursuer.speed = 10.0;
        runner.anatomyHealth = {{"left_leg", 100.0}, {"right_leg", 100.0}};
        runner.anatomyMaximumHealth = runner.anatomyHealth;
        pursuer.anatomyHealth = runner.anatomyHealth;
        pursuer.anatomyMaximumHealth = runner.anatomyMaximumHealth;
        terra::systems::CombatEngine fleeCombat(fixture.balance);
        check(!fleeCombat.canCatchFleeing(runner, pursuer),
            "healthy equal-speed runner is not caught");
        runner.anatomyHealth["left_leg"] = 0.0;
        runner.anatomyHealth["right_leg"] = 0.0;
        check(fleeCombat.canCatchFleeing(runner, pursuer),
            "injured legs prevent a clean escape");
    }

    // Armor loses durability even when it fully absorbs an incoming hit.
    {
        terra::systems::CombatEngine armorCombat(fixture.balance);
        terra::core::Combatant attacker;
        attacker.strength = 0.0;
        attacker.targetAnatomy = "torso";
        terra::core::Combatant defender;
        defender.maximumPhysicalHp = defender.physicalHp = 1000.0;
        defender.maximumSoulHp = defender.soulHp = 1000.0;
        defender.bodyDefense = 0.0;
        defender.soulDefense = 0.0;
        defender.anatomyHealth = {{"torso", 100.0}};
        defender.anatomyMaximumHealth = defender.anatomyHealth;
        defender.anatomyWeights = {{"torso", 1.0}};
        defender.anatomySoulNodes = {{"torso", false}};
        defender.anatomyCritical = {{"torso", false}};
        defender.anatomyTargetHitChance = {{"torso", 1.0}};
        terra::core::CombatArmorLayer layer;
        layer.slot = "body";
        layer.durability = 100;
        layer.maximumDurability = 100;
        layer.physicalReductionPercent = 0.50;
        layer.physicalAbsorptionCap = 10.0;
        defender.armorLayers.push_back(layer);
        armorCombat.resolveAttack(attacker, defender, terra::core::CombatAction::Attack,
            2.0, 0.0, 1.0);
        check(defender.pendingArmorDurabilityLossBySlot.contains("body"),
            "fully absorbed hit still damages armor durability");
    }

    // Stackable items merge; durability gear uses separate stacks.
    {
        auto stackCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        const auto ration = fixture.items.items().find("travel_ration");
        const auto sword = fixture.items.items().find("iron_sword");
        if (ration != fixture.items.items().end() && sword != fixture.items.items().end()) {
            stackCharacter.inventory.add(ration->second, 5);
            int rationStacks = 0;
            for (const auto& stack : stackCharacter.inventory.stacks)
                if (stack.itemId == "travel_ration") ++rationStacks;
            check(rationStacks == 1, "stackable items use one inventory line");
            stackCharacter.inventory.add(sword->second, 2);
            int swordStacks = 0;
            for (const auto& stack : stackCharacter.inventory.stacks)
                if (stack.itemId == "iron_sword") ++swordStacks;
            check(swordStacks == 2, "durability gear does not stack");
        }
    }

    // Elemental resistance reduces matching elemental damage.
    {
        terra::systems::CombatEngine elementalCombat(fixture.balance);
        terra::core::Combatant attacker;
        attacker.strength = 5.0;
        auto resistant = [](double resistance) {
            terra::core::Combatant target;
            target.maximumPhysicalHp = target.physicalHp = 1000.0;
            target.maximumSoulHp = target.soulHp = 1000.0;
            target.bodyDefense = 0.0;
            target.soulDefense = 0.0;
            if (resistance > 0.0) target.elementalResistance["fire"] = resistance;
            return target;
        };
        auto normal = resistant(0.0);
        auto warded = resistant(2.0);
        elementalCombat.resolveAttack(attacker, normal, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0, "fire");
        elementalCombat.resolveAttack(attacker, warded, terra::core::CombatAction::Attack,
            10.0, 0.0, 1.0, "fire");
        check(warded.physicalHp > normal.physicalHp,
            "elemental resistance reduces matching elemental damage");
    }

    // Combat momentum, mitigation, and flee-speed rules.
    terra::systems::CombatEngine combat(fixture.balance);
    terra::core::Combatant attacker;
    terra::core::Combatant defender;
    attacker.name = "Attacker";
    defender.name = "Defender";
    double attackerQi = 100.0;
    double defenderQi = 100.0;
    attacker.sharedCurrentQi = &attackerQi;
    defender.sharedCurrentQi = &defenderQi;
    attacker.strength = 10.0;
    defender.bodyDefense = 5.0;
    attacker.momentum = 2.0;
    defender.momentum = 2.0;
    const auto landed = combat.resolveAttack(attacker, defender, terra::core::CombatAction::Attack,
        10.0, 0.0, 1.0);
    check(landed.succeeded, "landed attack reports success");
    checkNear(attacker.momentum, 1.5, 1e-9, "landed attack nets -0.5 attacker momentum");
    checkNear(defender.momentum, 1.5, 1e-9, "failed defense loses 0.5 defender momentum");

    attacker.momentum = 0.0;
    defender.momentum = 0.0;
    defender.bodyDefense = 1.0e6;
    defender.soulDefense = 1.0e6;
    const auto blocked = combat.resolveAttack(attacker, defender, terra::core::CombatAction::Attack,
        0.0, 0.0, 1.0);
    check(!blocked.succeeded, "fully mitigated attack reports no success");
    check(blocked.attackConnected, "offensive technique still counts as a hit at zero damage");
    check(!blocked.defenseApplied, "natural defense is not a defensive technique use");
    checkNear(attacker.momentum, 0.0, 1e-9, "mitigated attack does not drain attacker momentum");
    checkNear(defender.momentum, fixture.balance.combat.momentumDefenseGain, 1e-9,
        "successful natural defense gains defender momentum");

    // Technique-versus-technique exchanges flag both participants exactly once.
    {
        terra::core::Combatant techniqueAttacker;
        terra::core::Combatant techniqueDefender;
        double attackQi = 100.0;
        double defenseQi = 100.0;
        techniqueAttacker.sharedCurrentQi = &attackQi;
        techniqueDefender.sharedCurrentQi = &defenseQi;
        techniqueAttacker.strength = 1.0;
        techniqueDefender.bodyDefense = 1.0e6;
        techniqueDefender.soulDefense = 1.0e6;
        terra::core::CombatSkill attackSkill;
        attackSkill.name = "Test Attack";
        attackSkill.physicalDamage = 1.0;
        attackSkill.qiCost = 1.0;
        terra::core::CombatSkill defenseSkill;
        defenseSkill.name = "Test Defense";
        defenseSkill.defensive = true;
        defenseSkill.physicalDefense = 10.0;
        defenseSkill.soulDefense = 10.0;
        defenseSkill.qiCost = 1.0;
        const auto exchange = combat.resolveAttackAgainstDefense(techniqueAttacker, techniqueDefender,
            attackSkill, defenseSkill, 1.0);
        check(exchange.attackConnected, "technique attack connects even when fully absorbed");
        check(exchange.defenseApplied, "defensive technique counts as applied even with zero damage");

        techniqueAttacker.dexterity = 100.0;
        techniqueDefender.dexterity = 1.0;
        defenseSkill.quickDefenseAttributeRequirement = 0.7;
        const auto quickFailure = combat.useQuickDefense(techniqueDefender, techniqueAttacker,
            defenseSkill, 1.0, 0.0);
        check(quickFailure.attackConnected, "quick-defense failure still records the incoming hit");
        check(!quickFailure.defenseApplied, "failed quick defense does not award defensive XP");

        defenseQi = 100.0;
        defenseSkill.quickDefenseAttributeRequirement = 0.0;
        const auto quickSuccess = combat.useQuickDefense(techniqueDefender, techniqueAttacker,
            defenseSkill, 1.0, 0.0);
        check(quickSuccess.defenseApplied, "successful quick defense awards defensive XP");
    }

    attacker.speed = 100.0;
    defender.speed = 10.0;
    attacker.momentum = 0.0;
    defender.momentum = 0.0;
    check(!combat.canCatchFleeing(attacker, defender), "much faster escapee is uncatchable");
    const auto escaped = combat.resolveFleeCatch(attacker, defender);
    check(escaped.playerEscaped, "uncatchable escapee gets away");
    attacker.speed = 10.0;
    defender.speed = 100.0;
    check(combat.canCatchFleeing(attacker, defender), "slower escapee can be chased");

    attacker.maximumPhysicalStamina = 100.0;
    attacker.physicalStamina = 40.0;
    const double normalRecovery = combat.restoreStaminaAfterRound(attacker, false);
    checkNear(normalRecovery, 5.0, 1e-9, "stamina recovers 5% of maximum per exchange");
    attacker.physicalStamina = 40.0;
    const double defenseRecovery = combat.restoreStaminaAfterRound(attacker, true);
    checkNear(defenseRecovery, 5.25, 1e-9, "defense vs defense restores 5% more stamina");

    // Save / load round trip.
    terra::core::GameState state;
    state.hasCharacter = true;
    state.masterMode = true;
    state.character = character;
    state.character.name = "Round Trip";
    state.character.cultivation.lastBreakthroughQiCost = 12345.0;
    state.character.cultivation.breakthroughDifficulty = 42.0;
    state.character.cultivation.pendingBreakthroughReduction = 12.5;
    terra::core::CultivationMethodState savedMethod;
    savedMethod.id = "round_trip_method";
    savedMethod.name = "Round Trip Method";
    savedMethod.activelyCultivated = true;
    savedMethod.talentMultiplier = 7.5;
    state.character.cultivation.methods.push_back(savedMethod);
    terra::core::TechniqueMasteryState savedMastery;
    savedMastery.techniqueId = "iron_strike";
    savedMastery.rank = 2;
    savedMastery.masteryLevel = 7;
    savedMastery.masteryExperience = 3.5;
    state.character.techniqueMastery["iron_strike"] = savedMastery;
    state.world.day = 42;
    state.hoursIntoDay = 7.25;
    state.character.spiritStones = 17;
    state.activity.active = true;
    state.activity.kind = terra::core::ActivityKind::Activity;
    state.activity.targetId = "study";
    state.activity.totalHours = 5;
    state.activity.completedHours = 2;
    terra::core::Injury savedInjury;
    savedInjury.id = "injury_round_trip";
    savedInjury.type = "combat_minor_wound";
    savedInjury.anatomyNode = "torso";
    savedInjury.severity = terra::core::InjurySeverity::Minor;
    savedInjury.healingHoursRemaining = 12.0;
    savedInjury.totalHealingHours = 24.0;
    state.character.injuries.push_back(savedInjury);
    state.character.needs.hunger = 37.0;
    state.character.needs.sleepNeed = 44.0;
    state.character.needs.physicalFatigue = 55.0;
    state.character.needs.mentalFatigue = 66.0;
    state.townStock["green_river_town"]["green_river_general:travel_ration"] = 2;
    terra::core::Npc savedNpc;
    savedNpc.persistentId = "round_trip_npc";
    savedNpc.settlementId = "green_river_town";
    savedNpc.occupation = "Test Keeper";
    savedNpc.workplaceId = "green_river_general";
    savedNpc.workStartHour = 9;
    savedNpc.workEndHour = 17;
    savedNpc.dialogue = "Round trip.";
    savedNpc.character.name = "Round Trip NPC";
    state.world.npcs.push_back(savedNpc);
    const auto savePath = (std::filesystem::temp_directory_path() / "terra_test_save.json").string();
    std::string saveError;
    check(terra::systems::SaveManager::save(state, savePath, saveError), "save succeeds: " + saveError);
    terra::core::GameState loaded;
    std::string loadError;
    check(terra::systems::SaveManager::load(loaded, savePath, loadError), "load succeeds: " + loadError);
    check(loaded.hasCharacter, "loaded has character");
    check(loaded.masterMode, "loaded Master Mode flag");
    check(loaded.character.name == "Round Trip", "loaded character name");
    check(loaded.character.attributes.size() == character.attributes.size(), "loaded attributes");
    check(loaded.character.anatomy.nodes.size() == character.anatomy.nodes.size(), "loaded anatomy");
    checkNear(loaded.character.cultivation.lastBreakthroughQiCost, 12345.0, 1.0e-9,
        "loaded breakthrough cost anchor");
    checkNear(loaded.character.cultivation.breakthroughDifficulty, 42.0, 1.0e-9,
        "loaded breakthrough difficulty");
    checkNear(loaded.character.cultivation.pendingBreakthroughReduction, 12.5, 1.0e-9,
        "loaded pending breakthrough reduction");
    check(loaded.character.cultivation.methods.size() == state.character.cultivation.methods.size(),
        "loaded cultivation methods");
    if (!loaded.character.cultivation.methods.empty())
        checkNear(loaded.character.cultivation.methods.back().talentMultiplier, 7.5, 1.0e-9,
            "loaded method talent roll");
    const auto loadedMastery = loaded.character.techniqueMastery.find("iron_strike");
    check(loadedMastery != loaded.character.techniqueMastery.end(), "loaded technique mastery state");
    if (loadedMastery != loaded.character.techniqueMastery.end()) {
        check(loadedMastery->second.rank == 2, "loaded technique rank");
        check(loadedMastery->second.masteryLevel == 7, "loaded technique mastery level");
        checkNear(loadedMastery->second.masteryExperience, 3.5, 1.0e-9,
            "loaded technique mastery experience");
    }
    check(loaded.world.day == 42, "loaded world day");
    checkNear(loaded.hoursIntoDay, 7.25, 1.0e-9, "loaded hours inside the current day");
    check(loaded.character.spiritStones == 17, "loaded spirit stones");
    check(loaded.activity.active && loaded.activity.targetId == "study",
        "loaded active activity identity");
    check(loaded.activity.completedHours == 2 && loaded.activity.totalHours == 5,
        "loaded activity progress");
    check(loaded.character.injuries.size() == 1 &&
        loaded.character.injuries.front().anatomyNode == "torso",
        "loaded persistent injuries");
    checkNear(loaded.character.needs.hunger, 37.0, 1.0e-9, "loaded hunger");
    checkNear(loaded.character.needs.sleepNeed, 44.0, 1.0e-9, "loaded sleep need");
    checkNear(loaded.character.needs.physicalFatigue, 55.0, 1.0e-9, "loaded physical fatigue");
    checkNear(loaded.character.needs.mentalFatigue, 66.0, 1.0e-9, "loaded mental fatigue");
    check(loaded.townStock["green_river_town"]["green_river_general:travel_ration"] == 2,
        "loaded town stock changes");
    check(loaded.world.npcs.size() == 1 && loaded.world.npcs.front().workStartHour == 9 &&
        loaded.world.npcs.front().dialogue == "Round trip.",
        "loaded NPC schedule and dialogue");
    std::error_code ignored;
    std::filesystem::remove(savePath, ignored);

    // Legacy schema-v1 saves migrate forward before parsing.
    {
        nlohmann::json legacy = {
            {"schemaVersion", 1},
            {"hasCharacter", true},
            {"character", {
                {"name", "Legacy Cultivator"},
                {"attributes", nlohmann::json::object()},
                {"cultivation", nlohmann::json::object()}
            }}
        };
        const auto migrationPath = (std::filesystem::temp_directory_path() /
            "terra_test_legacy_save.json").string();
        {
            std::ofstream output(migrationPath);
            output << legacy.dump(2);
        }
        terra::core::GameState migrated;
        std::string migrationError;
        check(terra::systems::SaveManager::load(migrated, migrationPath, migrationError),
            "schema-v1 save migrates and loads: " + migrationError);
        check(migrated.hasCharacter, "migration preserves character presence");
        check(migrated.character.name == "Legacy Cultivator", "migration preserves character data");
        checkNear(migrated.hoursIntoDay, 0.0, 1.0e-9, "migration supplies the hours-in-day field");
        check(migrated.character.cultivation.realmId == "mortal_body_tempering",
            "migration supplies the starting realm");
        checkNear(migrated.character.cultivation.maximumQi, 1.0, 1.0e-9,
            "migration supplies a safe maximum Qi default");

        legacy["schemaVersion"] = 999;
        {
            std::ofstream output(migrationPath);
            output << legacy.dump(2);
        }
        terra::core::GameState rejected;
        std::string rejectedError;
        check(!terra::systems::SaveManager::load(rejected, migrationPath, rejectedError),
            "saves from a newer unsupported schema are rejected");
        std::filesystem::remove(migrationPath, ignored);
    }

    {
        terra::systems::CraftingEngine engine(data.crafting());
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.domain = "alchemy";
        request.lots = {{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0},
                        {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto crafted = engine.evaluate(request);
        check(crafted.valid, "crafting evaluator accepts a valid batch");
        check(crafted.batch.mass <= crafted.batch.inputMass + 1.0e-9,
            "crafting conserves mass");
        check(crafted.fit >= 0.0 && crafted.fit <= 1.0, "crafting fit stays in 0..1");
        check(!crafted.item.instanceId.empty(), "crafting generates an item instance");
        check(crafted.item.family == "pill", "crafting uses the schematic output family");
        const auto repeated = engine.evaluate(request);
        check(crafted.fingerprint == repeated.fingerprint,
            "crafting fingerprint is deterministic");
        check(crafted.batch.processHistory == std::vector<std::string>{"grind", "boil", "infuse_qi"},
            "crafting records process order");

        terra::core::GameState craftingState;
        craftingState.hasCharacter = true;
        craftingState.character.name = "Craft Tester";
        craftingState.character.raceId = "human";
        craftingState.crafting.craftedItems.push_back(crafted.item);
        craftingState.crafting.knowledge.discoveredSchematics.push_back("qi_gathering_pill");
        const auto tempPath = std::filesystem::temp_directory_path() / "terra_crafting_roundtrip.json";
        std::string saveError;
        check(terra::systems::SaveManager::save(craftingState, tempPath.string(), saveError),
            "crafting save succeeds: " + saveError);
        terra::core::GameState loadedCrafting;
        std::string loadError;
        check(terra::systems::SaveManager::load(loadedCrafting, tempPath.string(), loadError),
            "crafting save loads: " + loadError);
        check(loadedCrafting.crafting.craftedItems.size() == 1,
            "crafting instances survive save/load");
        if (!loadedCrafting.crafting.craftedItems.empty()) {
            check(loadedCrafting.crafting.craftedItems.front().fingerprint == crafted.item.fingerprint,
                "crafted instance fingerprint survives save/load");
            check(loadedCrafting.crafting.craftedItems.front().stats == crafted.item.stats,
                "crafted instance stats are not rerolled on load");
        }
        std::error_code ignored;
        std::filesystem::remove(tempPath, ignored);
    }

    if (failures == 0) {
        std::cout << "All Terra domain tests passed.\n";
        return 0;
    }
    std::cerr << failures << " test(s) failed.\n";
    return 1;
}
