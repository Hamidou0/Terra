#include "TestHarness.h"

namespace terra::tests {
namespace {
int runCultivationSuite() {
    resetCounters();
    Fixture fixture;
    if (!fixture.load()) return 1;

    const auto& data = fixture.data;
    terra::systems::CraftingEngine craftingEngine(data.crafting());
    terra::systems::CraftingKnowledgeEngine craftingKnowledgeEngine(data.crafting());
    const auto addItemToCharacter = makeAddItemToCharacterHelper(fixture);
    const auto placeTownPlayerAdjacentTo = makePlaceTownPlayerAdjacentToHelper();
    const auto placeWildernessPlayerAdjacentTo = makePlaceWildernessPlayerAdjacentToHelper();
    const auto placeLocalPlayerAdjacentToCell = makePlaceLocalPlayerAdjacentToCellHelper();
    const auto finishTransit = makeFinishTransitHelper();
    terra::systems::CharacterGenerator generator(data, fixture.items, fixture.balance);
    (void)craftingEngine;
    (void)craftingKnowledgeEngine;
    (void)addItemToCharacter;
    (void)placeTownPlayerAdjacentTo;
    (void)placeWildernessPlayerAdjacentTo;
    (void)placeLocalPlayerAdjacentToCell;
    (void)finishTransit;
    (void)generator;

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
        majorCharacter.lawComprehension["space"] = 100.0;
        majorCharacter.lawComprehension["time"] = 100.0;
        majorCharacter.cultivation.methods.clear();
        terra::core::CultivationMethodState majorMethod;
        majorMethod.id = "major_method";
        majorMethod.activelyCultivated = true;
        majorMethod.talentMultiplier = 1.0;
        majorCharacter.cultivation.methods.push_back(majorMethod);
        check(majorCharacter.attributes.contains("constitution"), "constitution attribute exists");
        majorCharacter.attributes["constitution"].value = 10.0;
        double majorConstitutionMean = 0.0;
        int majorConstitutionParts = 0;
        int majorProtectedPrimary = 0;
        for (const auto& [nodeId, node] : majorCharacter.anatomy.nodes) {
            (void)nodeId;
            if (node.soulNode || node.secondary || !node.healthPool) continue;
            majorConstitutionMean += node.maximumIntegrity;
            ++majorConstitutionParts;
            if (!node.protectedBy.empty()) ++majorProtectedPrimary;
        }
        majorConstitutionMean = majorConstitutionParts > 0
            ? (majorConstitutionMean / static_cast<double>(majorConstitutionParts)) / 5.0
            : 10.0;
        const double majorDirectConstitutionGain = 0.25 * (majorConstitutionMean / 10.0);
        const double majorSpilloverGain = majorConstitutionParts > 0
            ? 0.25 * static_cast<double>(majorProtectedPrimary) /
                static_cast<double>(majorConstitutionParts) * 0.2
            : 0.0;
        majorCharacter.cultivationMethodAttributeValues["major_method"]["constitution"] = 4.0;
        const terra::registry::RealmStageDefinition* destinationStage = nullptr;
        for (const auto& realm : data.realms())
            if (realm.id == "body_integration") destinationStage = &realm.stages.front();
        const double expectedMajorMax = destinationStage
            ? std::max(6000.0, cultivation.effectiveQiThreshold(majorCharacter, *destinationStage))
            : 6000.0;
        const auto majorAttempt = cultivation.attemptBreakthrough(majorCharacter, majorCharacter.cultivation);
        check(majorAttempt.success, "guaranteed major breakthrough succeeds");
        check(majorCharacter.cultivation.realmId == "body_integration",
            "major breakthrough enters the destination realm");
        checkNear(majorCharacter.cultivation.maximumQi, expectedMajorMax, 1.0e-9,
            "major entry uses the effective realm threshold without multiplying stored max Qi");
        checkNear(majorCharacter.cultivation.lastBreakthroughQiCost, 6000.0, 1.0e-9,
            "major entry cost uses the 100x tier and stage floor");
        checkNear(majorCharacter.attributes["constitution"].value,
            majorConstitutionMean * 10.0 + majorDirectConstitutionGain + majorSpilloverGain,
            1.0e-9, "major entry multiplies base attributes before adding gain");
        checkNear(majorCharacter.cultivationMethodAttributeValues["major_method"]["constitution"],
            40.0, 1.0e-9, "major entry multiplies method-tied attributes (gain goes to parts)");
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
        double minorConstitutionMean = 0.0;
        int minorConstitutionParts = 0;
        int minorProtectedPrimary = 0;
        for (const auto& [nodeId, node] : minorCharacter.anatomy.nodes) {
            (void)nodeId;
            if (node.soulNode || node.secondary || !node.healthPool) continue;
            minorConstitutionMean += node.maximumIntegrity;
            ++minorConstitutionParts;
            if (!node.protectedBy.empty()) ++minorProtectedPrimary;
        }
        minorConstitutionMean = minorConstitutionParts > 0
            ? (minorConstitutionMean / static_cast<double>(minorConstitutionParts)) / 5.0
            : 10.0;
        const double minorDirectConstitutionGain = 0.025 * (minorConstitutionMean / 10.0);
        const double minorSpilloverGain = minorConstitutionParts > 0
            ? 0.025 * static_cast<double>(minorProtectedPrimary) /
                static_cast<double>(minorConstitutionParts) * 0.2
            : 0.0;
        minorCharacter.cultivationMethodAttributeValues["minor_method"]["constitution"] = 4.0;
        const auto minorAttempt = cultivation.attemptBreakthrough(minorCharacter, minorCharacter.cultivation);
        check(minorAttempt.success, "guaranteed minor breakthrough succeeds");
        checkNear(minorCharacter.attributes["constitution"].value,
            minorConstitutionMean + minorDirectConstitutionGain + minorSpilloverGain,
            1.0e-9, "minor stage does not multiply base attributes");
        checkNear(minorCharacter.cultivationMethodAttributeValues["minor_method"]["constitution"],
            4.0, 1.0e-9, "minor stage does not multiply method-tied attributes");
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
        const double lawFactor = std::clamp(
            0.75 + cultivation.lawComprehensionScore(chanceCharacter), 0.5, 2.0);
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation),
            std::min(1.0, std::pow(0.7, 3.0) * lawFactor), 1.0e-9,
            "difficulty 30 follows the exponential curve");

        chanceCharacter.cultivation.pendingBreakthroughReduction = 20.0;
        checkNear(cultivation.effectiveBreakthroughDifficulty(chanceCharacter.cultivation), 10.0, 1.0e-9,
            "pills and treasures reduce breakthrough difficulty");
        checkNear(cultivation.breakthroughChance(chanceCharacter, chanceCharacter.cultivation),
            std::min(1.0, std::pow(0.9, 3.0) * lawFactor), 1.0e-9,
            "reduced difficulty raises success chance");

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

            // Dismemberment is permanent: zero output, never heals back.
            {
                auto& arm = injured.anatomy.nodes["right_arm"];
                terra::core::Combatant armCombatant =
                    injuryDerived.makeCombatant(injured, "ArmCheck");
                armCombatant.anatomyHealth["right_arm"] = 0.0;
                injuries.syncFromCombat(injured, armCombatant);
                check(arm.dismembered && arm.integrity == 0.0,
                    "zero-integrity part becomes dismembered");
                check(terra::systems::partStrengthOutput(injured, arm) == 0.0 &&
                          terra::systems::partDexterityOutput(injured, arm) == 0.0,
                    "dismembered part output is zero");
                for (const auto& injury : injured.injuries)
                    if (injury.anatomyNode == "right_arm")
                        injuries.treat(injured, injury.id);
                injuries.advanceHours(injured, 10000.0);
                check(arm.dismembered && arm.integrity == 0.0,
                    "dismembered parts do not heal");
                const auto weighted = terra::systems::weightedOutput(
                    injured, {{"right_arm", 1.0}}, {{"right_arm", 1.0}});
                check(weighted.strength == 0.0 && weighted.dexterity == 0.0,
                    "dismembered arm contributes no weighted output");
            }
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
        needs.refreshCondition(exhausted);
        const auto fatiguedStats = needsDerived.compute(exhausted);
        check(fatiguedStats.physicalStamina < freshStats.physicalStamina,
            "low fatigue applies a derived-stat debuff");
        check(exhausted.needs.conditionAttributeMultiplier < 0.5,
            "exhaustion strongly weakens core attributes");

        const double hungerBefore = resting.needs.hunger;
        needs.eat(resting, 30.0);
        check(resting.needs.hunger < hungerBefore, "eating reduces hunger");

        auto sleeper = resting;
        sleeper.needs.hoursAwake = 24.0;
        needs.refreshCondition(sleeper);
        sleeper.needs.physicalFatigue = 20.0;
        sleeper.needs.mentalFatigue = 30.0;
        needs.advanceHours(sleeper, 8.0, terra::core::ActivityKind::Sleep);
        check(sleeper.needs.hoursAwake < 24.0, "sleep reduces sleep debt");
        check(sleeper.needs.physicalFatigue > 20.0, "sleep restores physical fatigue");
        check(sleeper.needs.mentalFatigue > 30.0, "sleep restores mental fatigue");

        auto advanced = resting;
        advanced.cultivation.realmId = "core_formation";
        const double hungerBeforeAdvanced = advanced.needs.hunger;
        needs.advanceHours(advanced, 24.0, terra::core::ActivityKind::None);
        checkNear(advanced.needs.hunger, hungerBeforeAdvanced, 1.0e-9,
            "Golden Core and later realms do not accumulate hunger");
    }

    // Sleep debt thresholds, attribute debuffs, recovery quality, and job speed.
    {
        auto sleeper = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7001);
        terra::systems::NeedsEngine needs(fixture.balance);
        checkNear(needs.sleepDebtThresholdHours(sleeper), 30.0, 1.0e-9,
            "mortal sleep debt starts after 30 hours awake");
        sleeper.cultivation.realmId = "qi_condensation";
        sleeper.cultivation.realmStage = 2;
        checkNear(needs.sleepDebtThresholdHours(sleeper), 200.0, 1.0e-9,
            "Qi Condensation layer 3 sleep debt starts after 200 hours");
        sleeper.cultivation.realmStage = 9;
        checkNear(needs.sleepDebtThresholdHours(sleeper), 1000.0, 1.0e-9,
            "Qi Condensation layer 10 sleep debt starts after 1000 hours");
        sleeper.cultivation.realmId = "foundation_establishment";
        sleeper.cultivation.realmStage = 0;
        check(needs.sleepDebtThresholdHours(sleeper) > 1.0e7,
            "Foundation Establishment makes sleep debt irrelevant");

        sleeper.cultivation.realmId = "mortal_body_tempering";
        sleeper.cultivation.realmStage = 0;
        sleeper.needs.hoursAwake = 30.0;
        needs.refreshCondition(sleeper);
        checkNear(sleeper.needs.conditionAttributeMultiplier, 1.0, 1.0e-9,
            "sleep debt starts without a penalty at the threshold");
        sleeper.needs.hoursAwake = 45.0;
        needs.refreshCondition(sleeper);
        check(sleeper.needs.sleepAttributeMultiplier < 1.0,
            "sleep debt weakens attributes after the threshold");
        check(sleeper.needs.sleepAttributeMultiplier >=
            1.0 - fixture.balance.needs.sleepDebtDebuffScale - 1.0e-9,
            "sleep debt penalty is bounded");

        // Hunger weakens core attributes above its threshold, increasingly so.
        sleeper.needs.hoursAwake = 0.0;
        sleeper.needs.physicalFatigue = 100.0;
        sleeper.needs.mentalFatigue = 100.0;
        sleeper.attributes["strength"].value = 10.0;
        sleeper.needs.hunger = fixture.balance.needs.hungerDebuffThreshold;
        needs.refreshCondition(sleeper);
        checkNear(sleeper.needs.hungerAttributeMultiplier, 1.0, 1.0e-9,
            "hunger has no penalty at the threshold");
        const double fedStrength =
            terra::core::effectiveAttributeValue(sleeper, "strength");
        sleeper.needs.hunger = 30.0;
        needs.refreshCondition(sleeper);
        const double hungryStrength =
            terra::core::effectiveAttributeValue(sleeper, "strength");
        check(hungryStrength < fedStrength,
            "hunger above the threshold weakens core attributes");
        sleeper.needs.hunger = 100.0;
        needs.refreshCondition(sleeper);
        checkNear(sleeper.needs.hungerAttributeMultiplier,
            1.0 - fixture.balance.needs.hungerDebuffScale, 1.0e-9,
            "maximum hunger reaches the configured penalty cap");
        checkNear(terra::core::effectiveAttributeValue(sleeper, "strength"),
            fedStrength * sleeper.needs.hungerAttributeMultiplier, 1.0e-9,
            "effective attributes include the hunger penalty");
        const double starvingMultiplier = sleeper.needs.hungerAttributeMultiplier;
        needs.eat(sleeper, 30.0);
        check(sleeper.needs.hungerAttributeMultiplier > starvingMultiplier,
            "eating relieves the hunger attribute penalty");

        auto indoors = sleeper;
        indoors.needs.hoursAwake = 20.0;
        indoors.needs.consecutiveSleepHours = 0.0;
        indoors.needs.physicalFatigue = 20.0;
        indoors.needs.mentalFatigue = 20.0;
        auto outdoors = indoors;
        needs.advanceHours(indoors, 4.0, terra::core::ActivityKind::Sleep, 1.0);
        needs.advanceHours(outdoors, 4.0, terra::core::ActivityKind::Sleep,
            fixture.balance.needs.outdoorSleepRecoveryMultiplier);
        checkNear(indoors.needs.physicalFatigue - 20.0, 32.0, 1.0e-6,
            "sheltered sleep restores full fatigue");
        checkNear(outdoors.needs.physicalFatigue - 20.0, 32.0 / 3.0, 1.0e-5,
            "outdoor sleep restores one third of fatigue");
        check(indoors.needs.hoursAwake < outdoors.needs.hoursAwake,
            "outdoor sleep clears less sleep debt");

        auto shortRest = sleeper;
        shortRest.needs.hoursAwake = 20.0;
        shortRest.needs.consecutiveSleepHours = 0.0;
        needs.advanceHours(shortRest, 5.0, terra::core::ActivityKind::Sleep, 1.0);
        checkNear(shortRest.needs.hoursAwake, 15.0, 1.0e-9,
            "short sleep subtracts only the hours slept");
        checkNear(shortRest.needs.consecutiveSleepHours, 5.0, 1.0e-9,
            "short sleep tracks the consecutive streak");
        needs.advanceHours(shortRest, 1.0, terra::core::ActivityKind::Sleep, 1.0);
        checkNear(shortRest.needs.hoursAwake, 0.0, 1.0e-9,
            "six consecutive sleep hours reset the awake clock");
        checkNear(shortRest.needs.sleepNeed, 0.0, 1.0e-9,
            "resetting the awake clock clears the sleep need meter");

        auto interrupted = sleeper;
        interrupted.needs.hoursAwake = 20.0;
        interrupted.needs.consecutiveSleepHours = 0.0;
        needs.advanceHours(interrupted, 3.0, terra::core::ActivityKind::Sleep, 1.0);
        needs.advanceHours(interrupted, 1.0, terra::core::ActivityKind::Wait, 1.0);
        needs.advanceHours(interrupted, 3.0, terra::core::ActivityKind::Sleep, 1.0);
        check(interrupted.needs.hoursAwake > 0.0,
            "interrupted sleep does not reset the awake clock");
        checkNear(interrupted.needs.consecutiveSleepHours, 3.0, 1.0e-9,
            "waking clears the consecutive sleep streak");

        const auto hauling = std::find_if(data.activities().begin(), data.activities().end(),
            [](const auto& activity) { return activity.id == "hauling"; });
        check(hauling != data.activities().end(), "hauling activity is registered");
        terra::systems::ActivityEngine jobs(data, fixture.items, fixture.balance);
        if (hauling != data.activities().end()) {
            auto strong = generator.generate("human", "common_human",
                data.backgrounds().front().id, 7002);
            strong.attributes["strength"].value = 10.0;
            for (auto& [nodeId, node] : strong.anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 10.0;
            needs.refreshCondition(strong);
            auto tired = strong;
            tired.needs.physicalFatigue = 0.0;
            tired.needs.mentalFatigue = 0.0;
            needs.refreshCondition(tired);
            const double strongEfficiency = jobs.jobEfficiency(strong, *hauling);
            const double tiredEfficiency = jobs.jobEfficiency(tired, *hauling);
            check(strongEfficiency > tiredEfficiency,
                "fatigue lowers job efficiency through core attributes");
            check(strongEfficiency > 1.0,
                "high strength finishes work faster than the baseline");
        }
    }

    {
        // Locations, ambient Qi, environment XP, suppression, root mutation.
        check(data.location("azure_spirit_spring") != nullptr &&
                data.location("azure_spirit_spring")->ambientQi > 2.0,
            "spirit spring location is registered with rich ambient Qi");
        terra::systems::CultivationEngine locationCultivation(data, fixture.balance);
        auto meditator = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7307);
        const auto poorAmbient = locationCultivation.estimateMeditation(meditator,
            meditator.cultivation, 2.0, 0.2, 1.0);
        const auto richAmbient = locationCultivation.estimateMeditation(meditator,
            meditator.cultivation, 2.0, 3.0, 1.5);
        check(richAmbient.qiPotential > poorAmbient.qiPotential * 1.5,
            "rich ambient Qi and elemental lean boost meditation");
        terra::systems::AffinityProgressionEngine affinityEngine(data, fixture.balance);
        auto& water = meditator.affinities["water"];
        water.currentValue = 0.0;
        water.experience = 0.0;
        water.learningSpeed = 1.0;
        water.comprehension = 1.0;
        meditator.spiritualRoot.neutral = true;
        meditator.spiritualRoot.elementalLeanings.clear();
        const auto environmentGain = affinityEngine.awardEnvironment(meditator, "water", 2.0);
        check(environmentGain.success && water.experience > 0.0,
            "elemental environments award affinity XP");
        terra::core::Injury severe;
        severe.severity = terra::core::InjurySeverity::Severe;
        severe.healingHoursRemaining = 10.0;
        meditator.injuries.push_back(severe);
        checkNear(affinityEngine.effectiveValue(meditator, water),
            water.currentValue * fixture.balance.affinity.injurySuppressionFactor, 1.0e-9,
            "severe injury suppresses effective affinity");
        meditator.injuries.clear();

        terra::app::GameSession rootSession(data, fixture.items, fixture.balance);
        rootSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7308));
        rootSession.character().spiritualRoot.currentValue = 3.0;
        check(addItemToCharacter(rootSession.character(), "root_elixir", 1),
            "root elixir can be carried");
        terra::core::Command useElixir;
        useElixir.type = terra::core::CommandType::UseBreakthroughItem;
        useElixir.targetId = "root_elixir";
        const auto elixirResult = rootSession.execute(useElixir);
        check(elixirResult.success &&
                rootSession.character().spiritualRoot.currentValue > 3.0,
            "root elixir mutates the Spiritual Root upward");
        check(rootSession.character().rootMutationCount == 1,
            "root mutation is counted");

    }

    {
        // Breakthrough depth: lifespan gains, tribulation encounters, regression.
        terra::systems::CultivationEngine breakthroughEngine(data, fixture.balance);
        auto regressor = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7309);
        regressor.cultivation.realmId = "qi_condensation";
        regressor.cultivation.realmStage = 5;
        regressor.cultivation.maximumQi = 1.0;
        regressor.cultivation.currentQi = 1.0;
        check(breakthroughEngine.checkRealmRegression(regressor),
            "max Qi below the stage threshold regresses the realm");
        check(regressor.cultivation.pendingActionLockTurns == 2,
            "regression locks actions for two turns");

        auto tribulation = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7310);
        tribulation.cultivation.realmId = "spatial_tempering";
        tribulation.cultivation.realmStage = 3;
        tribulation.cultivation.currentQi = 100000.0;
        tribulation.cultivation.maximumQi = 100000.0;
        tribulation.cultivation.lastBreakthroughQiCost = 1.0;
        tribulation.cultivation.breakthroughDifficulty = 10.0;
        tribulation.lawComprehension["space"] = 100.0;
        tribulation.lawComprehension["time"] = 100.0;
        const auto started = breakthroughEngine.attemptBreakthrough(tribulation,
            tribulation.cultivation);
        check(tribulation.cultivation.breakthroughEncounterPhase == 1,
            "major breakthrough starts a tribulation encounter");
        check(!started.success, "tribulation start is not an instant success");
        const auto withdrawn = breakthroughEngine.advanceBreakthroughEncounter(tribulation,
            tribulation.cultivation, "withdraw");
        check(tribulation.cultivation.breakthroughEncounterPhase == 0,
            "withdrawing ends the tribulation");

        auto lifespanCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7311);
        lifespanCharacter.cultivation.realmId = "qi_condensation";
        lifespanCharacter.cultivation.realmStage = 0;
        lifespanCharacter.cultivation.currentQi = 100000.0;
        lifespanCharacter.cultivation.maximumQi = 100000.0;
        lifespanCharacter.cultivation.lastBreakthroughQiCost = 1.0;
        lifespanCharacter.cultivation.pendingBreakthroughReduction = 1000.0;
        const int lifespanBefore = lifespanCharacter.lifespanYears;
        const auto minorAttempt = breakthroughEngine.attemptBreakthrough(lifespanCharacter,
            lifespanCharacter.cultivation);
        check(minorAttempt.success, "guaranteed minor breakthrough succeeds");
        check(lifespanCharacter.lifespanYears >
                lifespanBefore,
            "breakthrough grants lifespan years");

        // Discovery, intent reading, and appraisal.
        terra::systems::PerceptionEngine perception(data, fixture.balance);
        auto sleuth = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7312);
        sleuth.attributes["insight"].value = 30.0;
        sleuth.attributes["divine_sense"].value = 30.0;
        const auto broad = perception.discover(sleuth, 20.0, "the vault",
            {"dust", "a false floor", "warm air"});
        check(broad.tier == 2 && broad.clues.size() == 3,
            "strong discovery score yields broad clues");
        sleuth.attributes["insight"].value = 0.0;
        sleuth.attributes["divine_sense"].value = 0.0;
        const auto blind = perception.discover(sleuth, 10000.0, "the vault", {"dust"});
        check(blind.tier == 0 && blind.clues.empty(),
            "weak discovery score finds nothing");
        check(perception.canReadIntent(sleuth, 0.0) == false,
            "weak senses cannot read intent");
        sleuth.attributes["insight"].value = 30.0;
        sleuth.attributes["divine_sense"].value = 30.0;
        check(perception.canReadIntent(sleuth, 0.0),
            "strong senses read intent");

        terra::app::GameSession discoverSession(data, fixture.items, fixture.balance);
        discoverSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7313));
        terra::core::Command discoverNpc;
        discoverNpc.type = terra::core::CommandType::Discover;
        discoverNpc.discoverTargetKind = "npc";
        discoverNpc.targetId = "green_river_merchant";
        discoverSession.execute(discoverNpc);
        const auto secondSearch = discoverSession.execute(discoverNpc);
        check(!secondSearch.success &&
                secondSearch.message.find("already searched") != std::string::npos,
            "discovery cooldown blocks same-day repeat searches");

        auto appraisalScholar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7314);
        appraisalScholar.attributes["qi_control"].value = 10.0;
        appraisalScholar.attributes["insight"].value = 50.0;
        appraisalScholar.attributes["divine_sense"].value = 50.0;
        appraisalScholar.affinities["fire"].currentValue = 10.0;
        const bool forcedFlaw2 = true;
        std::string appraisalMessage;
        const auto* emberDef = data.method("ember_cycle");
        check(emberDef != nullptr &&
                breakthroughEngine.learnMethod(appraisalScholar, *emberDef, "Poor",
                    appraisalMessage, &forcedFlaw2),
            "flawed method learned for appraisal test");
        auto& learnedEmber = appraisalScholar.cultivation.methods.back();
        learnedEmber.revealed = false;
        learnedEmber.flawRevealed = false;
        terra::app::GameSession appraisalSession(data, fixture.items, fixture.balance);
        appraisalSession.beginNewGame(appraisalScholar);
        terra::core::Command appraise;
        appraise.type = terra::core::CommandType::AppraiseTarget;
        appraise.discoverTargetKind = "method";
        appraise.targetId = "ember_cycle";
        const auto appraised = appraisalSession.execute(appraise);
        check(appraised.success, "appraisal succeeds with strong senses");
        const auto& stored = appraisalSession.character().cultivation.methods.back();
        check(stored.revealed && stored.flawRevealed,
            "appraisal reveals method properties and flaws");

    }

    {
        // Farming: per-bed plow/plant/tend/harvest and ambient gating.
        terra::app::GameSession farmSession(data, fixture.items, fixture.balance);
        farmSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7320));
        check(addItemToCharacter(farmSession.character(), "wheat_seeds", 2),
            "wheat seeds carried");
        check(addItemToCharacter(farmSession.character(), "spirit_rice_seeds", 1),
            "spirit rice seeds carried");
        check(addItemToCharacter(farmSession.character(), "crude_hoe", 1),
            "farming hoe carried");
        check(farmSession.farmForBuilding("green_river_farm") != nullptr,
            "farm grid exists for the farm building");
        check(farmSession.state().farms.at("green_river_farm").cells.size() == 24,
            "farm grid has 6x4 beds");
        terra::core::Command plow;
        plow.type = terra::core::CommandType::FarmAction;
        plow.farmAction = terra::core::FarmActionType::Plow;
        plow.buildingId = "green_river_farm";
        plow.farmCellIndices = {0};
        check(farmSession.execute(plow).success, "bed can be plowed with a hoe");
        terra::core::Command plantSpirit;
        plantSpirit.type = terra::core::CommandType::FarmAction;
        plantSpirit.farmAction = terra::core::FarmActionType::Plant;
        plantSpirit.targetId = "spirit_rice";
        plantSpirit.buildingId = "green_river_farm";
        plantSpirit.farmCellIndices = {0};
        check(!farmSession.execute(plantSpirit).success,
            "spirit rice refuses thin mortal ambient Qi");
        terra::core::Command plant;
        plant.type = terra::core::CommandType::FarmAction;
        plant.farmAction = terra::core::FarmActionType::Plant;
        plant.targetId = "wheat_grain";
        plant.buildingId = "green_river_farm";
        plant.farmCellIndices = {0};
        check(farmSession.execute(plant).success, "wheat planted in the bed");
        terra::core::Command tendBed;
        tendBed.type = terra::core::CommandType::FarmAction;
        tendBed.farmAction = terra::core::FarmActionType::Tend;
        tendBed.buildingId = "green_river_farm";
        tendBed.farmCellIndices = {0};
        check(farmSession.execute(tendBed).success, "bed can be tended");
        check(!farmSession.execute(tendBed).success,
            "bed cannot be tended twice in a day");
        auto& farmState = farmSession.state().farms.at("green_river_farm");
        farmState.cells[0].growth = 1.0;
        farmState.cells[0].stage = terra::core::FarmStage::Ready;
        terra::core::Command harvest;
        harvest.type = terra::core::CommandType::FarmAction;
        harvest.farmAction = terra::core::FarmActionType::Harvest;
        harvest.buildingId = "green_river_farm";
        harvest.farmCellIndices = {0};
        check(farmSession.execute(harvest).success, "ripe crop harvests");
        int wheatHarvest = 0;
        for (const auto& entry : farmSession.state().pendingLoot.entries)
            if (entry.itemId == "wheat_grain") wheatHarvest += entry.quantity;
        check(wheatHarvest >= 1, "harvest yields wheat into the loot pile");
        check(farmSession.state().farms.at("green_river_farm").cells[0].stage ==
                terra::core::FarmStage::Stubble,
            "bed becomes stubble after harvest");

        // Physical labor speed, batch farm timing, deterministic growth.
        {
            const double mortalSpeed = farmSession.physicalLaborSpeed();
            check(mortalSpeed > 0.0, "physical labor speed is positive");
            check(farmSession.townWalkSpeedMultiplier() <=
                    fixture.balance.townSpace.maxWalkSpeedMultiplier + 1.0e-9,
                "town walk speed is capped");
            terra::core::Command batchPlow;
            batchPlow.type = terra::core::CommandType::FarmAction;
            batchPlow.farmAction = terra::core::FarmActionType::Plow;
            batchPlow.buildingId = "green_river_farm";
            batchPlow.farmCellIndices = {1, 2, 3, 4};
            const auto batchPreview = farmSession.previewFarmAction(batchPlow);
            check(batchPreview.valid && batchPreview.validCells.size() == 4,
                "batch farm preview accepts four beds");
            check(batchPreview.perBedSpeed < 1.0 && batchPreview.hours > 8.0,
                "baseline batch work is overextended");
            farmSession.character().cultivation.realmId = data.realms().back().id;
            check(farmSession.physicalLaborSpeed() > mortalSpeed,
                "higher realm increases physical labor speed");
            check(farmSession.townWalkSpeedMultiplier() <=
                    fixture.balance.townSpace.maxWalkSpeedMultiplier + 1.0e-9,
                "town walk cap holds at high realm");

            terra::systems::FarmSystem rules(data, fixture.items, fixture.balance);
            auto first = rules.makeFarm("test_farm", "green_river_town", 6, 4, 0.2);
            auto second = first;
            first.cells[0].stage = terra::core::FarmStage::Seeded;
            first.cells[0].cropItemId = "wheat_grain";
            first.cells[0].seedItemId = "wheat_seeds";
            first.cells[0].growth = 0.1;
            first.cells[0].moisture = 60.0;
            first.cells[0].fertility = 60.0;
            second = first;
            for (int day = 1; day <= 5; ++day) {
                rules.advanceDay(first, "green_river_farm", day, "rain");
                rules.advanceDay(second, "green_river_farm", day, "rain");
            }
            check(first.cells[0].growth > 0.1, "farm growth advances over days");
            checkNear(first.cells[0].growth, second.cells[0].growth, 1.0e-12,
                "farm growth is deterministic without consuming global rng");
        }

        // Wilds generation is deterministic and connected.
        {
            const auto* forest = data.location("green_river_forest");
            check(forest != nullptr, "forest location exists for wilds generation");
            if (forest != nullptr) {
                const auto first = terra::systems::WildsMapEngine::generate(*forest, data);
                const auto second = terra::systems::WildsMapEngine::generate(*forest, data);
                check(first.width > 0 && first.height > 0 &&
                        first.cells.size() == static_cast<std::size_t>(first.width) *
                            static_cast<std::size_t>(first.height),
                    "wilds map has a full grid");
                check(first.walkable(first.entrance.x, first.entrance.y),
                    "wilds entrance is walkable");
                check(first.cells.size() == second.cells.size() &&
                        first.entrance.x == second.entrance.x &&
                        first.entrance.y == second.entrance.y,
                    "wilds generation is deterministic");
                check(!first.props.empty(), "wilds map places resource props");
                for (const auto& prop : first.props) {
                    std::vector<terra::systems::GridPoint> route;
                    check(terra::systems::WildsMapEngine::path(first,
                            first.entrance, {prop.x, prop.y}, route),
                        "wilds prop is reachable from the entrance");
                }
            }
        }

        // Save schema v41 migrates the old single plot into cell (0,0).
        {
            json legacy;
            legacy["schemaVersion"] = 40;
            legacy["hasCharacter"] = true;
            legacy["character"] = {{"name", "Legacy Farmer"},
                {"attributes", json::object()}, {"cultivation", json::object()}};
            legacy["world"] = {{"day", 6}};
            legacy["farmPlots"] = {{"green_river_farm", {
                {"cropItemId", "wheat_grain"},
                {"seedItemId", "wheat_seeds"},
                {"plantedDay", 2},
                {"readyDay", 14},
                {"wateredDay", 3},
                {"tendCount", 2},
                {"soilQuality", 1.2}}}};
            const auto path = uniqueTempPath("terra_v40_farm_migration.json");
            {
                std::ofstream output(path);
                output << legacy.dump(2);
            }
            terra::core::GameState migrated;
            std::string error;
            check(terra::systems::SaveManager::load(migrated, path, error),
                "v40 farm save migrates and loads: " + error);
            check(terra::systems::SaveManager::SchemaVersion >= 41,
                "save schema covers farm grids");
            check(migrated.farms.contains("green_river_farm"),
                "migration creates the farm grid");
            const auto& migratedFarm = migrated.farms.at("green_river_farm");
            check(migratedFarm.cells.size() == 24,
                "migration creates a 6x4 grid");
            check(migratedFarm.cells[0].cropItemId == "wheat_grain" &&
                    migratedFarm.cells[0].stage != terra::core::FarmStage::Untilled,
                "migration preserves the old crop in cell 0");
            check(migratedFarm.cells[1].stage == terra::core::FarmStage::Untilled,
                "migration leaves other cells untilled");
            std::filesystem::remove(path);
        }

        // v41 farm grid round-trips through save/load.
        {
            const auto path = uniqueTempPath("terra_v41_farm_roundtrip.json");
            std::string error;
            check(terra::systems::SaveManager::save(farmSession.state(), path, error),
                "v41 farm save writes: " + error);
            terra::core::GameState loaded;
            check(terra::systems::SaveManager::load(loaded, path, error),
                "v41 farm save loads: " + error);
            check(loaded.farms.contains("green_river_farm") &&
                    loaded.farms.at("green_river_farm").cells.size() == 24,
                "v41 round-trip preserves the farm grid");
            std::filesystem::remove(path);
        }

    }

    {
        // NPC life: migration, births, and deaths over world time.
        terra::app::GameSession lifeSession(data, fixture.items, fixture.balance);
        lifeSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7334));
        const std::size_t npcCountBefore = lifeSession.state().world.npcs.size();
        std::unordered_map<std::string, std::string> settlementsBefore;
        for (const auto& npc : lifeSession.state().world.npcs)
            settlementsBefore[npc.persistentId] = npc.settlementId;
        lifeSession.state().world.npcs.front().character.age =
            lifeSession.state().world.npcs.front().character.maximumLifespan;
        const std::string dyingId = lifeSession.state().world.npcs.front().persistentId;
        for (int day = 0; day < 45; ++day) {
            terra::core::Command passLifeDay;
            passLifeDay.type = terra::core::CommandType::AdvanceDay;
            lifeSession.execute(passLifeDay);
        }
        check(lifeSession.state().world.npcs.size() > npcCountBefore,
            "children are born over time");
        bool anyMigrated = false;
        for (const auto& npc : lifeSession.state().world.npcs) {
            const auto before = settlementsBefore.find(npc.persistentId);
            if (before != settlementsBefore.end() && before->second != npc.settlementId)
                anyMigrated = true;
        }
        check(anyMigrated, "NPCs migrate between towns over time");
        const auto deceased = std::find_if(lifeSession.state().world.npcs.begin(),
            lifeSession.state().world.npcs.end(),
            [&dyingId](const terra::core::Npc& npc) { return npc.persistentId == dyingId; });
        check(deceased != lifeSession.state().world.npcs.end() && !deceased->alive,
            "NPCs die at their lifespan end");

    }

    {
        // Crafting stations: gate, tier refusal, quality cap; rentals, garden,
        // storage capacity, and bed quality.
        {
            terra::app::GameSession stationSession(data, fixture.items, fixture.balance);
            stationSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9401));
            check(addItemToCharacter(stationSession.character(), "spirit_ginseng", 4),
                "station test ginseng packed");
            check(addItemToCharacter(stationSession.character(), "spirit_stone_shard", 4),
                "station test shards packed");
            terra::core::CraftRequest stationRequest;
            stationRequest.domain = "alchemy";
            stationRequest.schematicId = "qi_gathering_pill";
            stationRequest.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
            stationRequest.plan.operations = {"grind", "boil", "infuse_qi"};
            stationRequest.plan.scores = {0.95, 0.95, 0.95, 0.95, 0.95, 0.0};
            stationRequest.creatorId = stationSession.character().name;
            stationRequest.skillLevel = 5.0;
            const auto refused = stationSession.craft(stationRequest);
            check(!refused.valid, "alchemy without a bench or cauldron is refused");
            check(addItemToCharacter(stationSession.character(), "crude_cauldron", 1),
                "crude cauldron packed");
            check(!stationSession.craft(stationRequest).valid,
                "a carried cauldron alone still refuses without a bench");
            stationSession.state().currentTownId = "azure_cloud_city";
            const auto capped = stationSession.craft(stationRequest);
            check(capped.valid, "crude cauldron allows tier-0 alchemy");
            check(capped.item.qualityGrade == "C" || capped.item.qualityGrade == "D",
                "crude cauldron caps pill quality at C");
            terra::core::CraftRequest nascentRequest = stationRequest;
            nascentRequest.schematicId = "nascent_qi_pill";
            nascentRequest.lots = {{"nascent_soul_lotus", 1.0}};
            const auto tierRefused = stationSession.craft(nascentRequest);
            check(!tierRefused.valid, "crude cauldron refuses tier-4 schematics");

            // Rentals: rent, expiry, garden, storage capacity.
            terra::app::GameSession rentSession(data, fixture.items, fixture.balance);
            rentSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9402));
            rentSession.character().goldCoins = 100000;
            terra::core::Command rent;
            rent.type = terra::core::CommandType::RentProperty;
            rent.targetId = "green_river_cottage";
            check(rentSession.execute(rent).success, "cottage can be rented");
            check(rentSession.state().ownedProperties.contains("green_river_cottage") &&
                    rentSession.state().ownedProperties.at("green_river_cottage").rented,
                "rental recorded");
            check(!rentSession.execute(rent).success, "double rental refused");
            terra::core::Command buyRented;
            buyRented.type = terra::core::CommandType::BuyProperty;
            buyRented.targetId = "green_river_cottage";
            const int goldBeforeBuy = rentSession.character().goldCoins;
            check(rentSession.execute(buyRented).success, "rented cottage can be bought");
            check(!rentSession.state().ownedProperties.at("green_river_cottage").rented,
                "purchase converts rental to ownership");
            const auto* cottage = data.property("green_river_cottage");
            check(cottage != nullptr && rentSession.character().goldCoins ==
                    goldBeforeBuy - (cottage->price - cottage->rentPrice / 2),
                "buying credits half the rent paid");

            terra::app::GameSession gardenSession(data, fixture.items, fixture.balance);
            gardenSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9403));
            gardenSession.character().goldCoins = 5000;
            terra::core::Command rentPlot;
            rentPlot.type = terra::core::CommandType::RentProperty;
            rentPlot.targetId = "green_river_plot";
            check(gardenSession.execute(rentPlot).success, "garden plot rented");
            terra::core::Command tend;
            tend.type = terra::core::CommandType::TendGarden;
            tend.targetId = "green_river_plot";
            check(gardenSession.execute(tend).success, "garden tends successfully");
            check(!gardenSession.execute(tend).success, "garden yields once per day");
            const long long expiry = gardenSession.state().ownedProperties
                .at("green_river_plot").rentExpiryDay;
            gardenSession.state().world.day = expiry + 1;
            terra::core::Command passDay;
            passDay.type = terra::core::CommandType::AdvanceDay;
            gardenSession.execute(passDay);
            check(!gardenSession.state().ownedProperties.contains("green_river_plot"),
                "expired rental is released on the next day advance");
        }

    }

    {
        // Animals: habitat/Qi gating, fleeing prey, pack wolves.
        {
            terra::app::GameSession animalSession(data, fixture.items, fixture.balance);
            animalSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9981));
            animalSession.state().autoResolveFights = true;
            animalSession.state().currentLocationId = "green_river_forest";
            terra::core::Command huntStag;
            huntStag.type = terra::core::CommandType::LookForTarget;
            huntStag.targetId = "spirit_stag";
            const auto stagRefused = animalSession.execute(huntStag);
            check(!stagRefused.success,
                "high-Qi animals are absent from mortal forests");
            check(animalSession.data().animal("thunder_hare") != nullptr &&
                    animalSession.data().animal("thunder_hare")->minAmbient >= 0.8,
                "spirit animals carry ambient thresholds");
            animalSession.character().cultivation.realmId = data.realms().back().id;
            animalSession.character().cultivation.currentQi = 100000.0;
            animalSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : animalSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = animalSession.character().attributes.find("strength");
                strengthIt != animalSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(animalSession.character(), "nascent_star_blade", 1),
                "animal hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : animalSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                animalSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = animalSession.equipment().equip(
                    animalSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "animal hunter equips blade: " + equipError);
            }
            bool sawFlee = false;
            bool sawKill = false;
            for (long long day = 0; day < 60 && !(sawFlee && sawKill); ++day) {
                animalSession.state().world.day = day;
                animalSession.state().currentLocationId = "green_river_forest";
                animalSession.state().nodeHarvests.clear();
                animalSession.state().pendingLoot = {};
                animalSession.character().injuries.clear();
                terra::core::Command huntHare;
                huntHare.type = terra::core::CommandType::LookForTarget;
                huntHare.targetId = "hare";
                const auto result = animalSession.execute(huntHare);
                sawFlee = sawFlee ||
                    result.message.find("bolts") != std::string::npos;
                sawKill = sawKill || animalSession.state().pendingLoot.active;
            }
            check(sawFlee, "hare can bolt before the strike");
            check(sawKill, "hare can be brought down for its loot pile");
            bool packLoot = false;
            for (long long day = 100; day < 180 && !packLoot; ++day) {
                animalSession.state().world.day = day;
                animalSession.state().currentLocationId = "green_river_forest";
                animalSession.state().nodeHarvests.clear();
                animalSession.state().pendingLoot = {};
                animalSession.character().injuries.clear();
                terra::core::Command huntWolf;
                huntWolf.type = terra::core::CommandType::LookForTarget;
                huntWolf.targetId = "wolf";
                animalSession.execute(huntWolf);
                packLoot = animalSession.state().pendingLoot.active &&
                    animalSession.state().pendingLoot.entries.size() >= 2;
            }
            check(packLoot, "wolf packs yield loot from multiple kills");
            bool stagSeen = false;
            for (long long day = 200; day < 260 && !stagSeen; ++day) {
                animalSession.state().world.day = day;
                animalSession.state().currentLocationId = "azure_spirit_spring";
                animalSession.state().nodeHarvests.clear();
                animalSession.state().pendingLoot = {};
                animalSession.character().injuries.clear();
                const auto result = animalSession.execute(huntStag);
                stagSeen = result.message.find("No Spirit Stag signs") == std::string::npos &&
                    (result.message.find("bolts") != std::string::npos ||
                     result.message.find("bring down") != std::string::npos ||
                     result.message.find("signs but lose the trail") != std::string::npos);
            }
            check(stagSeen, "spirit stags appear at high-Qi springs");
        }

    }

    {
        // Cooking: station gating, level gating, dish buffs, expiry, saves.
        {
            terra::app::GameSession cookSession(data, fixture.items, fixture.balance);
            cookSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9991));
            check(addItemToCharacter(cookSession.character(), "venison", 2),
                "cook test venison packed");
            check(addItemToCharacter(cookSession.character(), "salt", 1),
                "cook test salt packed");
            terra::core::Command cookSaltedTest;
            cookSaltedTest.type = terra::core::CommandType::CookRecipe;
            cookSaltedTest.targetId = "cook_salted_venison";
            check(!cookSession.execute(cookSaltedTest).success,
                "cooking needs a lit campfire or kitchen");
            check(addItemToCharacter(cookSession.character(), "tinderbox", 1),
                "tinderbox packed");
            cookSession.state().currentLocationId = "green_river_forest";
            check(!cookSession.execute(cookSaltedTest).success,
                "a tinderbox alone does not provide a lit cooking fire");
            std::string cookCampMessage;
            check(cookSession.makeCamp(cookCampMessage),
                "tinderbox lights a campfire in the wilds");
            cookSession.character().cookingExperience = 60.0;
            const auto* saltedTestRecipe = data.cookingRecipe("cook_salted_venison");
            check(saltedTestRecipe != nullptr, "composite campfire recipe exists");
            const double hoursBeforeCook = cookSession.state().hoursIntoDay;
            check(cookSession.execute(cookSaltedTest).success, "campfire cooking succeeds");
            check(saltedTestRecipe != nullptr, "composite campfire recipe resolved");
            if (saltedTestRecipe != nullptr)
                checkNear(cookSession.state().hoursIntoDay - hoursBeforeCook,
                    (static_cast<double>(saltedTestRecipe->minutes) / 60.0) /
                        cookSession.physicalLaborSpeed(),
                    1.0e-9, "cooking scales its recipe minutes by physical labor speed");
            check(cookSession.character().inventory.stackFor("salted_venison") != nullptr &&
                    cookSession.character().inventory.stackFor("venison") != nullptr,
                "cooked dish produced, one venison consumed");
            check(cookSession.character().cookingExperience > 60.0,
                "cooking grants experience");

            // Kitchen-gated spirit hotpot: level gate, then buff lifecycle.
            check(addItemToCharacter(cookSession.character(), "spirit_stag_meat", 1),
                "stag meat packed");
            check(addItemToCharacter(cookSession.character(), "ember_herb", 1),
                "herb packed");
            terra::core::OwnedPropertyState kitchenPlot;
            kitchenPlot.propertyId = "green_river_plot";
            kitchenPlot.facilities.push_back({"kitchen", 0});
            cookSession.state().ownedProperties["green_river_plot"] = kitchenPlot;
            cookSession.state().currentLocationId.clear();
            {
                terra::core::Command enterKitchen;
                enterKitchen.type = terra::core::CommandType::EnterProperty;
                enterKitchen.targetId = "green_river_plot";
                check(cookSession.execute(enterKitchen).success,
                    "player can enter the owned property");
            }
            terra::core::Command cookHotpot;
            cookHotpot.type = terra::core::CommandType::CookRecipe;
            cookHotpot.targetId = "cook_stag_hotpot";
            check(!cookSession.execute(cookHotpot).success,
                "hotpot refuses below cooking level 3");
            cookSession.character().cookingExperience = 200.0;
            check(cookSession.execute(cookHotpot).success,
                "hotpot cooks in the kitchen at level 3");
            terra::core::Command eatHotpot;
            eatHotpot.type = terra::core::CommandType::Eat;
            eatHotpot.targetId = "spirit_stag_hotpot";
            check(cookSession.execute(eatHotpot).success, "hotpot can be eaten");
            check(cookSession.character().activeBuffs.size() == 1 &&
                    cookSession.character().activeBuffs.front().id == "qi_feast",
                "spirit dish applies its timed buff");
            const double qiBefore = cookSession.character().cultivation.maximumQi;
            cookSession.advanceHours(1.0);
            check(!cookSession.character().activeBuffs.empty() &&
                    cookSession.character().cultivation.maximumQi > qiBefore,
                "buff boosts passive cultivation and persists an hour");
            TempDir buffDir("terra_buffs");
            cookSession.setSavePath((buffDir.path / "save.json").string());
            std::string buffSaveMessage;
            check(cookSession.save(buffSaveMessage), "buff state saves");
            terra::app::GameSession buffLoaded(data, fixture.items, fixture.balance);
            buffLoaded.setSavePath((buffDir.path / "save.json").string());
            std::string buffLoadMessage;
            check(buffLoaded.load(buffLoadMessage) &&
                    buffLoaded.character().activeBuffs.size() == 1,
                "buffs persist across save/load");
            buffLoaded.advanceHours(3.0);
            check(buffLoaded.character().activeBuffs.empty(),
                "buff expires after its duration");
        }

    }

    {
        // Husbandry: pen lifecycle (buy, feed, grow, produce, breed, cull).
        {
            terra::app::GameSession penSession(data, fixture.items, fixture.balance);
            penSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9995));
            penSession.character().goldCoins = 5000;
            check(addItemToCharacter(penSession.character(), "wheat_grain", 20),
                "pen feed packed");
            terra::core::OwnedPropertyState plot;
            plot.propertyId = "green_river_plot";
            plot.facilities.push_back({"animal_pen", 0});
            penSession.state().ownedProperties["green_river_plot"] = plot;
            {
                terra::core::Command enterPlot;
                enterPlot.type = terra::core::CommandType::EnterProperty;
                enterPlot.targetId = "green_river_plot";
                check(penSession.execute(enterPlot).success, "pen owner enters the property");
            }
            terra::core::Command buyChicken;
            buyChicken.type = terra::core::CommandType::BuyLivestock;
            buyChicken.targetId = "chicken";
            buyChicken.actorId = "green_river_plot";
            check(penSession.execute(buyChicken).success, "chicken bought into the pen");
            check(penSession.execute(buyChicken).success, "second chicken bought");
            check(penSession.state().ownedProperties["green_river_plot"]
                      .animals.size() == 2,
                "pen holds both chickens");
            // Feed and grow over six days via tend + day advance.
            for (int day = 0; day < 6; ++day) {
                terra::core::Command tend;
                tend.type = terra::core::CommandType::TendPen;
                tend.targetId = "green_river_plot";
                penSession.execute(tend);
                terra::core::Command pass;
                pass.type = terra::core::CommandType::AdvanceDay;
                penSession.execute(pass);
                penSession.character().injuries.clear();
            }
            const auto& grownAnimals =
                penSession.state().ownedProperties["green_river_plot"].animals;
            check(grownAnimals.size() >= 2 && grownAnimals.front().growthDays >= 6,
                "fed chickens grow to adulthood");
            terra::core::Command tendEggs;
            tendEggs.type = terra::core::CommandType::TendPen;
            tendEggs.targetId = "green_river_plot";
            penSession.execute(tendEggs);
            check(penSession.character().inventory.stackFor("egg") != nullptr,
                "adult hens lay eggs collected by tending");
            // Breeding: adult pair produces offspring on the next pulse.
            const std::size_t animalsBefore =
                penSession.state().ownedProperties["green_river_plot"].animals.size();
            penSession.state().ownedProperties["green_river_plot"]
                .animals.front().nextBreedDay = 0;
            penSession.state().ownedProperties["green_river_plot"]
                .animals[1].nextBreedDay = 0;
            penSession.state().ownedProperties["green_river_plot"]
                .animals.front().fedThroughDay = penSession.state().world.day + 1;
            {
                terra::core::Command pass;
                pass.type = terra::core::CommandType::AdvanceDay;
                penSession.execute(pass);
            }
            check(penSession.state().ownedProperties["green_river_plot"]
                      .animals.size() > animalsBefore,
                "adult pair breeds in the pen");
            // Capacity: oxen cost 5 units each; pen cap is 20.
            terra::core::Command buyOx;
            buyOx.type = terra::core::CommandType::BuyLivestock;
            buyOx.targetId = "ox";
            buyOx.actorId = "green_river_plot";
            penSession.execute(buyOx);
            penSession.execute(buyOx);
            penSession.execute(buyOx);
            check(!penSession.execute(buyOx).success,
                "pen capacity refuses over-capacity livestock");
            // Cull yields meat and shrinks the pen.
            terra::core::Command cull;
            cull.type = terra::core::CommandType::CullAnimal;
            cull.targetId = "ox";
            cull.actorId = "green_river_plot";
            const std::size_t beforeCull =
                penSession.state().ownedProperties["green_river_plot"].animals.size();
            check(penSession.execute(cull).success &&
                    penSession.character().inventory.stackFor("beef") != nullptr &&
                    penSession.state().ownedProperties["green_river_plot"]
                        .animals.size() == beforeCull - 1,
                "culling yields meat and shrinks the pen");
            // Persistence.
            TempDir penDir("terra_pen");
            penSession.setSavePath((penDir.path / "save.json").string());
            std::string penSaveMessage;
            check(penSession.save(penSaveMessage), "pen state saves");
            terra::app::GameSession penLoaded(data, fixture.items, fixture.balance);
            penLoaded.setSavePath((penDir.path / "save.json").string());
            std::string penLoadMessage;
            check(penLoaded.load(penLoadMessage) &&
                    !penLoaded.state().ownedProperties["green_river_plot"]
                        .animals.empty(),
                "pen animals persist across save/load");
        }

    }

    {
        // Qi meats in alchemy: spirit schematic crafts and outperforms mundane.
        {
            check(data.lootTable("stormwolf") != nullptr &&
                    std::any_of(data.lootTable("stormwolf")->rolls.begin(),
                        data.lootTable("stormwolf")->rolls.end(),
                        [](const terra::registry::LootRollDefinition& roll) {
                            return roll.itemId == "beast_core";
                        }),
                "stormwolves drop beast cores");
            const auto craftPill = [&data, &fixture, &generator, &addItemToCharacter](
                    const std::string& schematicId,
                    const std::vector<terra::core::MaterialLot>& lots,
                    const std::vector<double>& amounts) {
                terra::app::GameSession session(data, fixture.items, fixture.balance);
                session.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9996));
                session.state().currentTownId = "azure_cloud_city";
                session.craftingKnowledge().discoverSchematic(
                    session.state().crafting.knowledge, schematicId);
                for (const auto& lot : lots)
                    addItemToCharacter(session.character(), lot.materialId,
                        static_cast<int>(lot.quantity));
                terra::core::CraftRequest request;
                request.domain = "alchemy";
                request.schematicId = schematicId;
                request.lots = lots;
                request.plan.operations = {"grind", "boil", "infuse_qi"};
                request.plan.operationAmounts = amounts;
                request.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
                request.creatorId = session.character().name;
                request.skillLevel = 5.0;
                request.insight = 20.0;
                request.divineSense = 20.0;
                request.qiControl = 20.0;
                request.fireAffinity = 1.0;
                request.realmTier = 3;
                return session.craft(request);
            };
            const auto spiritPill = craftPill("spirit_vitality_pill",
                {{"spirit_stag_meat", 1.0}, {"ember_herb", 1.0}}, {3.0, 3.0, 600.0});
            check(spiritPill.valid, "spirit vitality schematic evaluates");
            const auto mundanePill = craftPill("qi_gathering_pill",
                {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}}, {3.0, 2.0, 500.0});
            check(mundanePill.valid, "mundane pill schematic evaluates");
            const double spiritHealing = spiritPill.item.stats.contains("healing")
                ? spiritPill.item.stats.at("healing") : 0.0;
            const double mundaneHealing = mundanePill.item.stats.contains("healing")
                ? mundanePill.item.stats.at("healing") : 0.0;
            check(spiritHealing >= mundaneHealing,
                "spirit-meat pill matches or beats the mundane pill");
            const auto coreElixir = craftPill("storm_core_elixir",
                {{"beast_core", 1.0}, {"spirit_stag_meat", 1.0}}, {4.0, 3.0, 900.0});
            check(coreElixir.valid, "beast-core elixir schematic evaluates");
        }

    }

    {
        // Ecology: prey suppression timers, seasonal multipliers, farm dishes.
        {
            check(data.animal("deer") != nullptr && data.animal("deer")->seasonWinter > 1.2,
                "deer herds thin down-hill in winter");
            terra::app::GameSession ecoSession(data, fixture.items, fixture.balance);
            ecoSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10021));
            ecoSession.state().autoResolveFights = true;
            ecoSession.character().cultivation.realmId = data.realms().back().id;
            ecoSession.character().cultivation.currentQi = 100000.0;
            ecoSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : ecoSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = ecoSession.character().attributes.find("strength");
                strengthIt != ecoSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(ecoSession.character(), "nascent_star_blade", 1),
                "ecology hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : ecoSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                ecoSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = ecoSession.equipment().equip(
                    ecoSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "ecology hunter equips blade: " + equipError);
            }
            bool deerDown = false;
            long long killDay = -1;
            for (long long day = 0; day < 60 && !deerDown; ++day) {
                ecoSession.state().world.day = day;
                ecoSession.state().currentLocationId = "green_river_forest";
                ecoSession.state().nodeHarvests.clear();
                ecoSession.state().pendingLoot = {};
                ecoSession.character().injuries.clear();
                terra::core::Command huntDeer;
                huntDeer.type = terra::core::CommandType::LookForTarget;
                huntDeer.targetId = "deer";
                const auto result = ecoSession.execute(huntDeer);
                deerDown = result.message.find("bring down a deer") != std::string::npos;
                if (deerDown) killDay = day;
            }
            check(deerDown, "deer can be taken for the ecology check");
            const auto& ecoPulse = ecoSession.state().townPulse["green_river_town"];
            const auto preyIt = ecoPulse.preySuppressedUntilDay.find("deer");
            check(preyIt != ecoPulse.preySuppressedUntilDay.end() &&
                    killDay >= 0 && preyIt->second > killDay,
                "killing prey starts its local suppression timer");

            // Farm-produce cooking chain.
            ecoSession.state().currentLocationId = "green_river_forest";
            check(addItemToCharacter(ecoSession.character(), "tinderbox", 1),
                "ecology tinderbox packed");
            {
                std::string ecoCampMessage;
                check(ecoSession.makeCamp(ecoCampMessage),
                    "ecology campfire is lit for composite cooking");
            }
            check(addItemToCharacter(ecoSession.character(), "egg", 3),
                "eggs packed");
            check(addItemToCharacter(ecoSession.character(), "goat_milk", 2),
                "goat milk packed");
            terra::core::Command cookOmelette;
            cookOmelette.type = terra::core::CommandType::CookRecipe;
            cookOmelette.targetId = "cook_omelette";
            check(ecoSession.execute(cookOmelette).success &&
                    ecoSession.character().inventory.stackFor("omelette") != nullptr,
                "omelette cooks from farm eggs");
            ecoSession.character().cookingExperience = 120.0;
            terra::core::Command makeCheese;
            makeCheese.type = terra::core::CommandType::CookRecipe;
            makeCheese.targetId = "make_goat_cheese";
            check(ecoSession.execute(makeCheese).success &&
                    ecoSession.character().inventory.stackFor("goat_cheese") != nullptr,
                "goat cheese is made from milk");
            terra::core::Command cookSkillet;
            cookSkillet.type = terra::core::CommandType::CookRecipe;
            cookSkillet.targetId = "cook_cheese_skillet";
            check(ecoSession.execute(cookSkillet).success &&
                    ecoSession.character().inventory.stackFor("cheese_skillet") != nullptr,
                "cheese skillet cooks from cheese and egg");
            terra::core::Command eatSkillet;
            eatSkillet.type = terra::core::CommandType::Eat;
            eatSkillet.targetId = "cheese_skillet";
            check(ecoSession.execute(eatSkillet).success &&
                    std::any_of(ecoSession.character().activeBuffs.begin(),
                        ecoSession.character().activeBuffs.end(),
                        [](const terra::core::BuffState& buff) {
                            return buff.id == "hearty_meal";
                        }),
                "cheese skillet grants the hearty meal buff");
        }

    }

    {
        // Beast parts: duck/turtle/snake hunts, clam pearls, new schematics.
        {
            terra::app::GameSession partSession(data, fixture.items, fixture.balance);
            partSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10051));
            partSession.state().autoResolveFights = true;
            partSession.character().cultivation.realmId = data.realms().back().id;
            partSession.character().cultivation.currentQi = 100000.0;
            partSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : partSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = partSession.character().attributes.find("strength");
                strengthIt != partSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(partSession.character(), "nascent_star_blade", 1),
                "parts hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : partSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                partSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = partSession.equipment().equip(
                    partSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "parts hunter equips blade: " + equipError);
            }
            bool duckDown = false;
            for (long long day = 0; day < 60 && !duckDown; ++day) {
                partSession.state().world.day = day;
                partSession.state().currentLocationId = "green_river_riverbank";
                partSession.state().nodeHarvests.clear();
                partSession.state().pendingLoot = {};
                partSession.character().injuries.clear();
                terra::core::Command huntDuck;
                huntDuck.type = terra::core::CommandType::LookForTarget;
                huntDuck.targetId = "duck";
                partSession.execute(huntDuck);
                duckDown = partSession.state().pendingLoot.active;
            }
            check(duckDown, "riverbank ducks can be hunted");
            // Clam pearls at the azure spring via gathering.
            partSession.state().currentTownId = "azure_cloud_city";
            bool pearlFound = false;
            for (int attempt = 0; attempt < 12 && !pearlFound; ++attempt) {
                std::string error;
                if (!partSession.activities().start(partSession.state().activity,
                        partSession.character(), terra::core::ActivityKind::Gather,
                        "azure_spirit_spring|spirit_pearl", 2, error))
                    break;
                for (int hour = 0; hour < 2; ++hour) {
                    const auto step = partSession.activities().advanceHour(
                        partSession.character(), partSession.state().activity, 3.0, 1.0);
                    for (const auto& yield : step.gathered)
                        if (yield.itemId == "spirit_pearl" && yield.quantity > 0)
                            pearlFound = true;
                }
                partSession.state().activity = {};
            }
            check(pearlFound, "spirit pearls can be dug at the spring");
            // Schematics: antidote (alchemy) and shellplate (forging).
            const auto craftWith = [&data, &fixture, &addItemToCharacter](
                    terra::app::GameSession& session, const std::string& schematicId,
                    const std::string& domain,
                    const std::vector<terra::core::MaterialLot>& lots,
                    const std::vector<std::string>& operations,
                    const std::vector<double>& amounts) {
                session.craftingKnowledge().discoverSchematic(
                    session.state().crafting.knowledge, schematicId);
                for (const auto& lot : lots)
                    addItemToCharacter(session.character(), lot.materialId,
                        static_cast<int>(lot.quantity));
                terra::core::CraftRequest request;
                request.domain = domain;
                request.schematicId = schematicId;
                request.lots = lots;
                request.plan.operations = operations;
                request.plan.operationAmounts = amounts;
                request.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
                request.creatorId = session.character().name;
                request.skillLevel = 6.0;
                request.insight = 20.0;
                request.divineSense = 20.0;
                request.qiControl = 20.0;
                request.fireAffinity = 1.0;
                request.realmTier = 3;
                return session.craft(request);
            };
            const auto antidote = craftWith(partSession, "antidote_pill", "alchemy",
                {{"venom_gland", 1.0}, {"ember_herb", 1.0}},
                {"grind", "boil", "infuse_qi"}, {3.0, 3.0, 500.0});
            check(antidote.valid, "antidote pill schematic evaluates with venom gland");
            const auto shellplate = craftWith(partSession, "shellplate_vest", "forging",
                {{"turtle_shell", 1.0}, {"beast_hide", 1.0}},
                {"smelt", "hammer_impurities", "quench"}, {6000.0, 5.0, 40.0});
            check(shellplate.valid, "shellplate vest schematic evaluates with turtle shell");
        }

    }

    {
        // Preserves & spice: salted venison buff, mushroom foraging, spiced stew.
        {
            terra::app::GameSession preserveSession(data, fixture.items, fixture.balance);
            preserveSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10061));
            preserveSession.state().currentLocationId = "green_river_forest";
            preserveSession.character().cookingExperience = 120.0;
            check(addItemToCharacter(preserveSession.character(), "tinderbox", 1),
                "preserve test tinderbox packed");
            {
                std::string preserveCampMessage;
                check(preserveSession.makeCamp(preserveCampMessage),
                    "preserve test campfire lit");
            }
            check(addItemToCharacter(preserveSession.character(), "venison", 1),
                "venison packed");
            check(addItemToCharacter(preserveSession.character(), "salt", 1),
                "salt packed");
            terra::core::Command cookSalted;
            cookSalted.type = terra::core::CommandType::CookRecipe;
            cookSalted.targetId = "cook_salted_venison";
            check(preserveSession.execute(cookSalted).success &&
                    preserveSession.character().inventory.stackFor("salted_venison") != nullptr,
                "salted venison cooks at the campfire");
            terra::core::Command eatSalted;
            eatSalted.type = terra::core::CommandType::Eat;
            eatSalted.targetId = "salted_venison";
            check(preserveSession.execute(eatSalted).success &&
                    std::any_of(preserveSession.character().activeBuffs.begin(),
                        preserveSession.character().activeBuffs.end(),
                        [](const terra::core::BuffState& buff) {
                            return buff.id == "hearty_meal" &&
                                buff.sleepRecoveryBonus > 0.25;
                        }),
                "salted venison grants a sleep-recovery buff");
            bool mushroomFound = false;
            {
                std::string error;
                if (preserveSession.activities().start(preserveSession.state().activity,
                        preserveSession.character(), terra::core::ActivityKind::Gather,
                        "green_river_forest|mushroom", 24, error)) {
                    for (int hour = 0; hour < 24 && !mushroomFound; ++hour) {
                        const auto step = preserveSession.activities().advanceHour(
                            preserveSession.character(), preserveSession.state().activity,
                            0.35, 1.0);
                        for (const auto& yield : step.gathered)
                            if (yield.itemId == "mushroom" && yield.quantity > 0)
                                mushroomFound = true;
                    }
                }
                preserveSession.state().activity = {};
            }
            check(mushroomFound, "mushrooms can be foraged in the forest");
            check(addItemToCharacter(preserveSession.character(), "boar_meat", 1),
                "boar meat packed");
            check(addItemToCharacter(preserveSession.character(), "spice_blend", 1),
                "spice blend packed");
            terra::core::Command cookStew;
            cookStew.type = terra::core::CommandType::CookRecipe;
            cookStew.targetId = "cook_spiced_stew";
            check(preserveSession.execute(cookStew).success &&
                    preserveSession.character().inventory
                        .stackFor("spiced_boar_stew") != nullptr,
                "spiced boar stew cooks");
            terra::core::Command eatStew;
            eatStew.type = terra::core::CommandType::Eat;
            eatStew.targetId = "spiced_boar_stew";
            check(preserveSession.execute(eatStew).success &&
                    std::any_of(preserveSession.character().activeBuffs.begin(),
                        preserveSession.character().activeBuffs.end(),
                        [](const terra::core::BuffState& buff) {
                            return buff.id == "hearty_stew";
                        }),
                "spiced stew grants the hearty stew buff");
        }

    }

    {
        // Recovery resources (phase B): Qi Recovery profile, Divine Sense
        // spendable pool, out-of-combat stamina regeneration, schema v26.
        {
            terra::systems::NeedsEngine poolNeeds(fixture.balance);
            terra::systems::CultivationEngine poolCultivation(data, fixture.balance);
            auto subject = generator.generate("human", "common_human",
                data.backgrounds().front().id, 11001);
            check(!subject.cultivation.qiRecoveryGrade.empty() &&
                    subject.cultivation.qiRecoveryValue >= 0.0 &&
                    subject.cultivation.qiRecoveryValue <= 10.0,
                "qi recovery profile generated at birth");
            poolNeeds.refreshDivineSense(subject);
            check(subject.divineSense.maximum >= 10.0 &&
                    subject.divineSense.current <= subject.divineSense.maximum,
                "divine sense pool maximum derived from attribute");
            subject.divineSense.current = 1.0;
            check(!poolNeeds.spendDivineSense(subject, 5.0),
                "divine sense spend rejected when pool is short");
            check(poolNeeds.spendDivineSense(subject, 1.0) &&
                    std::abs(subject.divineSense.current) < 1.0e-9,
                "divine sense spend succeeds and drains the pool");
            poolNeeds.advanceHours(subject, 4.0, terra::core::ActivityKind::Wait);
            check(std::abs(subject.divineSense.current - 2.0) < 1.0e-9,
                "divine sense regenerates per hour while waiting");
            subject.divineSense.current = 0.0;
            poolNeeds.advanceHours(subject, 1.0, terra::core::ActivityKind::Meditation);
            check(std::abs(subject.divineSense.current - 1.0) < 1.0e-9,
                "meditation regenerates divine sense faster");
            subject.currentPhysicalStamina = 0.0;
            poolNeeds.advanceHours(subject, 2.0, terra::core::ActivityKind::Wait);
            check(subject.currentPhysicalStamina > 0.0,
                "physical stamina regenerates out of combat");
            auto lowProfile = subject;
            lowProfile.cultivation.qiRecoveryValue = 0.0;
            auto highProfile = subject;
            highProfile.cultivation.qiRecoveryValue = 10.0;
            check(poolCultivation.calculateQiRecoveryPerDay(highProfile) >
                    poolCultivation.calculateQiRecoveryPerDay(lowProfile),
                "qi recovery profile value scales passive recovery");
            auto growing = subject;
            growing.cultivation.qiRecoveryValue = 5.0;
            growing.cultivation.qiRecoveryExperience = 59.0;
            poolCultivation.passiveTick(growing, 48.0, 1.0);
            check(growing.cultivation.qiRecoveryValue > 5.0,
                "qi recovery profile grows through passive ticks");
            terra::app::GameSession poolSession(data, fixture.items, fixture.balance);
            poolSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 11002));
            poolSession.character().divineSense.current = 0.0;
            terra::core::Command dulledDiscover;
            dulledDiscover.type = terra::core::CommandType::Discover;
            dulledDiscover.discoverTargetKind = "npc";
            dulledDiscover.targetId = "green_river_merchant";
            const auto dulled = poolSession.execute(dulledDiscover);
            check(!dulled.success &&
                    dulled.message.find("Divine Sense exhausted") != std::string::npos,
                "discovery fails on an exhausted divine sense pool");
            check(terra::systems::SaveManager::SchemaVersion >= 26,
                "save schema covers recovery pools");
        }

    }

    {
        // Movement skills (phase M): travel factor, leg gating, DS costs,
        // and combat speed bonus through the shared skill resolution.
        {
            terra::app::GameSession moveSession(data, fixture.items, fixture.balance);
            auto mover = generator.generate("human", "common_human",
                data.backgrounds().front().id, 11003);
            mover.learnedCombatSkills.push_back("cloud_stride");
            moveSession.beginNewGame(mover);
            {
                std::string travelMsg;
                check(moveSession.setSelectedTravelSkill("cloud_stride", travelMsg),
                    "cloud stride selects as the travel skill");
            }
            check(std::abs(moveSession.movementTravelFactor() - 0.8) < 1.0e-9,
                "cloud stride quickens travel by its factor");
            check(std::abs(moveSession.movementTravelDivineSenseCost(120.0) - 1.0) < 1.0e-9,
                "sustained movement arts draw divine sense per hour");
            auto& leftLeg = moveSession.character().anatomy.nodes["left_leg"];
            const double legMax = leftLeg.maximumIntegrity;
            leftLeg.integrity = legMax * 0.05;
            check(std::abs(moveSession.movementTravelFactor() - 1.0) < 1.0e-9,
                "injured legs negate the movement travel bonus");
            leftLeg.integrity = legMax;
            const auto* strideDef = data.technique("cloud_stride");
            check(strideDef != nullptr && strideDef->role == "movement" &&
                    strideDef->travelSpeedFactor > 0.0 &&
                    strideDef->travelSpeedFactor < 1.0,
                "cloud stride registered as a movement technique");
            const auto strideSkill = moveSession.combatSkill(
                moveSession.character(), *strideDef);
            check(std::abs(strideSkill.divineSenseCost - 0.5) < 1.0e-9 &&
                    strideSkill.speed > strideDef->speed,
                "movement skill carries divine sense cost and speed bonus into combat");
            terra::systems::CombatEngine moveCombat(fixture.balance);
            terra::core::Combatant moverCombatant;
            moverCombatant.sharedCurrentQi = &moveSession.character().cultivation.currentQi;
            moveSession.character().cultivation.currentQi = 100.0;
            moverCombatant.physicalStamina = 100.0;
            moverCombatant.sharedDivineSense = &moveSession.character().divineSense.current;
            moveSession.character().divineSense.current = 10.0;
            check(moveCombat.spendSkillCost(moverCombatant, strideSkill) &&
                    std::abs(moveSession.character().divineSense.current - 9.5) < 1.0e-9,
                "combat movement arts spend divine sense from the pool");
            check(data.technique("gale_rush") != nullptr &&
                    data.technique("phantom_trail") != nullptr &&
                    data.technique("phantom_trail")->divineSenseCost == 3.0,
                "gale rush and phantom trail registered with pool costs");
        }

    }

    {
        // Ailments (phase C): soul injuries, toxins, sickness, curses, cures.
        {
            terra::systems::InjuryEngine ailmentEngine(data, fixture.balance);
            auto afflicted = generator.generate("human", "common_human",
                data.backgrounds().front().id, 12001);
            check(ailmentEngine.inflictAilment(afflicted, "toxin",
                    terra::core::InjurySeverity::Severe, "viper_bite",
                    "Viper venom burns."),
                "venom inflicts a toxin ailment");
            check(!ailmentEngine.inflictAilment(afflicted, "toxin",
                    terra::core::InjurySeverity::Severe, "viper_bite", "Again."),
                "duplicate ailment sources do not stack");
            afflicted.cultivation.maximumQi = 100.0;
            afflicted.cultivation.currentQi = 100.0;
            const double maxQiBeforeCurse = afflicted.cultivation.maximumQi;
            check(ailmentEngine.inflictAilment(afflicted, "curse",
                    terra::core::InjurySeverity::Severe, "heart_demon",
                    "A heart-demon curse."),
                "heart-demon failure can inflict a curse");
            ailmentEngine.advanceHours(afflicted, 48.0);
            check(std::none_of(afflicted.ailments.begin(), afflicted.ailments.end(),
                    [](const terra::core::Ailment& a) { return a.kind == "toxin"; }) &&
                    std::any_of(afflicted.ailments.begin(), afflicted.ailments.end(),
                        [](const terra::core::Ailment& a) { return a.kind == "curse"; }),
                "toxins expire on the clock while curses persist");
            check(afflicted.cultivation.maximumQi < maxQiBeforeCurse,
                "curses drain maximum qi over time");
            check(ailmentEngine.cureAilment(afflicted, "heavenly_medicine") &&
                    afflicted.ailments.empty(),
                "heavenly medicine cleanses a curse");
            // Soul damage in combat writes back a soul ailment.
            terra::systems::DerivedStatsEngine ailmentDerived(data, fixture.balance);
            auto soulVictim = generator.generate("human", "common_human",
                data.backgrounds().front().id, 12002);
            std::string soulNodeId;
            for (const auto& [id, node] : soulVictim.anatomy.nodes)
                if (node.soulNode) { soulNodeId = id; break; }
            check(!soulNodeId.empty(), "generated anatomy has a soul node");
            auto soulCombatant = ailmentDerived.makeCombatant(soulVictim, "victim");
            soulCombatant.anatomyHealth[soulNodeId] =
                soulCombatant.anatomyMaximumHealth[soulNodeId] * 0.2;
            ailmentEngine.syncFromCombat(soulVictim, soulCombatant);
            check(std::any_of(soulVictim.ailments.begin(), soulVictim.ailments.end(),
                    [](const terra::core::Ailment& a) { return a.kind == "soul"; }),
                "deep soul-node damage inflicts a soul ailment");
            // Detox pill cures toxins through Eat; clinic cures sickness.
            terra::app::GameSession ailmentSession(data, fixture.items, fixture.balance);
            ailmentSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 12003));
            ailmentEngine.inflictAilment(ailmentSession.character(), "toxin",
                terra::core::InjurySeverity::Minor, "test_toxin", "Test toxin.");
            check(addItemToCharacter(ailmentSession.character(), "detox_pill", 1),
                "detox pill packed");
            terra::core::Command eatDetox;
            eatDetox.type = terra::core::CommandType::Eat;
            eatDetox.targetId = "detox_pill";
            check(ailmentSession.execute(eatDetox).success &&
                    ailmentSession.character().ailments.empty(),
                "detox pill purges toxin ailment when eaten");
            ailmentEngine.inflictAilment(ailmentSession.character(), "sickness",
                terra::core::InjurySeverity::Minor, "test_sickness", "Test fever.");
            ailmentSession.character().goldCoins = 1000;
            ailmentSession.state().hoursIntoDay = 10.0;
            const std::string sicknessId =
                ailmentSession.character().ailments.front().id;
            terra::core::Command clinicTreat;
            clinicTreat.type = terra::core::CommandType::TreatAilment;
            clinicTreat.targetId = sicknessId;
            check(ailmentSession.execute(clinicTreat).success &&
                    ailmentSession.character().ailments.empty(),
                "clinic healer cures sickness for a fee");
            ailmentEngine.inflictAilment(ailmentSession.character(), "curse",
                terra::core::InjurySeverity::Severe, "test_curse", "Test curse.");
            terra::core::Command curseTreat;
            curseTreat.type = terra::core::CommandType::TreatAilment;
            curseTreat.targetId = ailmentSession.character().ailments.front().id;
            const auto curseResult = ailmentSession.execute(curseTreat);
            check(!curseResult.success &&
                    curseResult.message.find("Heavenly Medicine") != std::string::npos,
                "clinics refuse curses");
            check(terra::systems::SaveManager::SchemaVersion >= 27,
                "save schema covers ailments");
        }

    }

    {
        // Source quality & NPC creation (phase D): ladder-tagged manuals,
        // flaw rolls by quality, and trainer-authored signature techniques.
        {
            bool allTagged = true;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.category == "combat_skill" &&
                    !fixture.balance.cultivation.sourceQualities.contains(def.sourceQuality))
                    allTagged = false;
                if (!def.grantedMethodId.empty() &&
                    !fixture.balance.cultivation.sourceQualities.contains(def.sourceQuality))
                    allTagged = false;
            }
            check(allTagged, "every manual carries a ladder source quality");
            bool heavenlyFlawed = false;
            int poorFlawed = 0;
            for (int seed = 0; seed < 30; ++seed) {
                terra::core::SeededRng rng(static_cast<std::uint64_t>(seed * 7919 + 13));
                terra::systems::TechniqueProgressionEngine qualityEngine(data, fixture.items,
                    fixture.balance);
                qualityEngine.bindRng(&rng);
                auto poorStudent = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 13001 + seed);
                poorStudent.learnedCombatSkills.push_back("iron_strike");
                qualityEngine.applyManualSourceQuality(poorStudent, "iron_strike", "Poor");
                if (poorStudent.techniqueMastery["iron_strike"].flawed) ++poorFlawed;
                auto heavenStudent = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 13001 + seed);
                heavenStudent.learnedCombatSkills.push_back("iron_strike");
                qualityEngine.applyManualSourceQuality(heavenStudent, "iron_strike",
                    "Heavenly");
                if (heavenStudent.techniqueMastery["iron_strike"].flawed)
                    heavenlyFlawed = true;
            }
            check(poorFlawed >= 1 && poorFlawed < 30,
                "poor sources sometimes teach flawed forms");
            check(!heavenlyFlawed, "heavenly sources never teach flawed forms");
            terra::app::GameSession npcSession(data, fixture.items, fixture.balance);
            npcSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 13002));
            bool anySignature = false;
            bool signatureResolves = false;
            for (const auto& npc : npcSession.state().world.npcs) {
                if (npc.character.customTechniques.empty()) continue;
                anySignature = true;
                const auto& signature = npc.character.customTechniques.front();
                if (npcSession.techniques().resolveTechnique(npc.character, signature.id))
                    signatureResolves = true;
                check(std::find(npc.character.learnedCombatSkills.begin(),
                        npc.character.learnedCombatSkills.end(), signature.id) !=
                        npc.character.learnedCombatSkills.end(),
                    "npc signature technique is learned by its author");
            }
            check(anySignature, "important npcs author signature techniques");
            check(signatureResolves, "npc signature techniques resolve like player creations");
        }

    }

    {
        // Law comprehension (phase E): transcendent realm gates, five-element
        // harmonization, and passive/tribulation comprehension growth.
        {
            terra::systems::CultivationEngine lawEngine(data, fixture.balance);
            const terra::registry::RealmDefinition* spatial = nullptr;
            for (const auto& realm : data.realms())
                if (realm.id == "spatial_tempering") spatial = &realm;
            check(spatial != nullptr &&
                    spatial->lawRequirements.contains("space") &&
                    std::abs(spatial->lawRequirements.at("space") - 20.0) < 1.0e-9,
                "spatial tempering requires space law comprehension");
            auto aspirant = generator.generate("human", "common_human",
                data.backgrounds().front().id, 14001);
            aspirant.cultivation.realmId = "deity_transformation";
            aspirant.cultivation.realmStage = 3;
            aspirant.cultivation.maximumQi = 1.0e9;
            aspirant.cultivation.currentQi = 1.0e9;
            aspirant.spiritualRoot.currentValue = std::max(1.0,
                aspirant.spiritualRoot.currentValue);
            const auto blocked = lawEngine.attemptBreakthrough(aspirant,
                aspirant.cultivation);
            check(!blocked.success &&
                    blocked.message.find("comprehension") != std::string::npos,
                "missing space comprehension gates spatial tempering");
            aspirant.lawComprehension["space"] = 20.0;
            for (const char* elementId : {"earth", "water", "fire", "metal", "wood"})
                aspirant.affinities[elementId].currentValue = 0.0;
            const auto unharmonized = lawEngine.attemptBreakthrough(aspirant,
                aspirant.cultivation);
            check(!unharmonized.success &&
                    unharmonized.message.find("harmonized") != std::string::npos,
                "weak elements fail five-element harmonization");
            for (const char* elementId : {"earth", "water", "fire", "metal", "wood"})
                aspirant.affinities[elementId].currentValue = 5.0;
            const auto admitted = lawEngine.attemptBreakthrough(aspirant,
                aspirant.cultivation);
            check(admitted.success || admitted.message.find("tribulation") !=
                    std::string::npos,
                "satisfied law and harmonization gates admit the breakthrough");
            // Passive growth along a method's preferred law.
            const terra::registry::MethodDefinition* lawMethod = nullptr;
            for (const auto& method : data.methods()) {
                bool aligned = false;
                for (const auto& elementId : method.preferredElements)
                    if (const auto* element = data.element(elementId);
                        element && element->category == "elemental_law")
                        aligned = true;
                if (aligned) { lawMethod = &method; break; }
            }
            check(lawMethod != nullptr, "a law-aligned method exists for growth test");
            auto student = generator.generate("human", "common_human",
                data.backgrounds().front().id, 14002);
            bool learnedAligned = false;
            for (const auto& candidate : data.methods()) {
                bool aligned = false;
                for (const auto& elementId : candidate.preferredElements)
                    if (const auto* element = data.element(elementId);
                        element && element->category == "elemental_law")
                        aligned = true;
                if (!aligned) continue;
                for (int attempt = 0; attempt < 25 && !learnedAligned; ++attempt) {
                    student = generator.generate("human", "common_human",
                        data.backgrounds().front().id, 14002 + attempt);
                    std::string learnMessage;
                    learnedAligned =
                        lawEngine.learnMethod(student, candidate, "Heavenly", learnMessage) &&
                        lawEngine.switchActiveMethod(student, candidate.id);
                    if (learnedAligned) lawMethod = &candidate;
                }
                if (learnedAligned) break;
            }
            check(learnedAligned, "law-aligned method learned and activated");
            lawEngine.passiveTick(student, 100.0, 1.0);
            bool anyLawGrew = false;
            for (const auto& [lawId, value] : student.lawComprehension)
                if (value > 0.0) anyLawGrew = true;
            check(anyLawGrew, "passive cultivation grows preferred law comprehension");
            check(terra::systems::SaveManager::SchemaVersion >= 28,
                "save schema covers law comprehension");
        }

    }

    {
        // Travel survival (phase O): endurance scaling, exponential
        // sleep-debt fatigue, exhaustion death, and road events.
        {
            terra::systems::NeedsEngine travelNeeds(fixture.balance);
            auto walker = generator.generate("human", "common_human",
                data.backgrounds().front().id, 23001);
            const double mortalEndurance = travelNeeds.enduranceHours(walker);
            check(mortalEndurance >= 14.0 && mortalEndurance <= 24.0,
                "average mortal endures roughly eighteen hours");
            walker.attributes["physical_stamina"].value = 15.0;
            walker.attributes["constitution"].value = 12.0;
            for (auto& [nodeId, node] : walker.anatomy.nodes) {
                if (node.soulNode) continue;
                node.strengthOutput = 15.0;
                node.dexterityOutput = 15.0;
                node.healthTraining = 50.0;
            }
            terra::systems::recomputePartMaxima(walker);
            check(travelNeeds.enduranceHours(walker) >= 27.0,
                "strong mortal endures roughly thirty hours");
            walker.attributes["physical_stamina"].value = 5.0;
            walker.attributes["constitution"].value = 5.0;
            walker.cultivation.realmId = "qi_condensation";
            walker.cultivation.realmStage = 2;
            check(travelNeeds.enduranceHours(walker) > mortalEndurance * 2.0,
                "weak cultivators out-walk mortals by weeks");
            walker.cultivation.realmId = "mortal_body_tempering";
            walker.cultivation.realmStage = 0;
            for (auto& [nodeId, node] : walker.anatomy.nodes) {
                if (node.soulNode) continue;
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
            terra::systems::recomputePartMaxima(walker);
            walker.needs.physicalFatigue = 100.0;
            walker.needs.mentalFatigue = 100.0;
            walker.needs.hoursAwake = 0.0;
            travelNeeds.advanceHours(walker, 18.0, terra::core::ActivityKind::Travel);
            check(walker.needs.physicalFatigue < 25.0,
                "walking drains the average mortal dry in a day");
            auto rested = walker;
            rested.needs.physicalFatigue = 100.0;
            rested.needs.mentalFatigue = 100.0;
            rested.needs.hoursAwake = 10.0;
            travelNeeds.advanceHours(rested, 2.0, terra::core::ActivityKind::Travel);
            const double restedDrain = 100.0 - rested.needs.physicalFatigue;
            auto deprived = walker;
            deprived.needs.physicalFatigue = 100.0;
            deprived.needs.mentalFatigue = 100.0;
            deprived.needs.hoursAwake = 90.0;
            travelNeeds.advanceHours(deprived, 2.0, terra::core::ActivityKind::Travel);
            const double deprivedDrain = 100.0 - deprived.needs.physicalFatigue;
            check(deprivedDrain > restedDrain * 2.5,
                "sleep deprivation amplifies fatigue drain exponentially");
            // Exhaustion strikes kill after three collapses starved and sleepless.
            terra::app::GameSession strikeSession(data, fixture.items, fixture.balance);
            strikeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 23002));
            strikeSession.setSavePath(
                uniqueTempPath("terra_strikes_save.json"));
            strikeSession.character().goldCoins = 777;
            for (int collapse = 0; collapse < 3; ++collapse) {
                strikeSession.state().activity = {};
                strikeSession.character().needs.hunger = 100.0;
                strikeSession.character().needs.hoursAwake = 200.0;
                strikeSession.character().needs.physicalFatigue = 0.0;
                strikeSession.character().needs.mentalFatigue = 0.0;
                strikeSession.advanceHours(0.25);
            }
            check(strikeSession.hasCharacter() &&
                    strikeSession.character().goldCoins != 777 &&
                    strikeSession.state().exhaustionStrikes == 0,
                "third starved collapse kills and the checkpoint restores");
            // Recovery clears strikes.
            strikeSession.state().exhaustionStrikes = 2;
            strikeSession.character().needs.hunger = 10.0;
            strikeSession.character().needs.hoursAwake = 0.0;
            strikeSession.advanceHours(1.0);
            check(strikeSession.state().exhaustionStrikes == 0,
                "eating and resting clears exhaustion strikes");
            // Road events occur over many short hops.
            terra::app::GameSession roadSession(data, fixture.items, fixture.balance);
            roadSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 23003));
            roadSession.state().autoResolveFights = true;
            roadSession.character().cultivation.realmId = data.realms().back().id;
            roadSession.character().cultivation.currentQi = 100000.0;
            roadSession.character().cultivation.maximumQi = 100000.0;
            bool sawRoadEvent = false;
            for (int hop = 0; hop < 150 && !sawRoadEvent; ++hop) {
                roadSession.state().world.day = 1000 + hop;
                roadSession.character().needs.hunger = 0.0;
                roadSession.character().needs.physicalFatigue = 100.0;
                roadSession.character().needs.mentalFatigue = 100.0;
                roadSession.character().needs.hoursAwake = 0.0;
                roadSession.state().townPulse["green_river_town"].activeEventKind.clear();
                terra::core::Command hopCmd;
                hopCmd.type = terra::core::CommandType::TravelToLocation;
                hopCmd.targetId = hop % 2 == 0 ? "green_river_fields" : "green_river_garden";
                const auto hopResult = roadSession.execute(hopCmd);
                for (const char* keyword : {"forage", "shrine", "traveler", "purse",
                                            "Weather turns", "compass", "trail forks"})
                    if (hopResult.message.find(keyword) != std::string::npos)
                        sawRoadEvent = true;
            }
            check(sawRoadEvent, "the road itself answers with random travel events");
            check(terra::systems::SaveManager::SchemaVersion >= 33,
                "save schema covers exhaustion strikes");
        }

    }


    return finishSuite("cultivation");
}
} // namespace
} // namespace terra::tests

int main() {
    return terra::tests::runCultivationSuite();
}
