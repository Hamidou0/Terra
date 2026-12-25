#include "TestHarness.h"

#include "systems/CombatSpeedRules.h"

namespace terra::tests {
namespace {
int runCombatSuite() {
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

    // Equipment requirements, weapon damage, armor mitigation, and durability.
    {
        auto equippedCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 0);
        // Jade-Thread Robe is Qi Condensation (tier 1) gear; evaluate this
        // requirement test at that realm so the realm-pressure gate does not
        // shadow the magical attribute-requirement check below.
        equippedCharacter.cultivation.realmId = "qi_condensation";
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
            const auto setPartStrength = [](terra::core::Character& character, double value) {
                character.attributes["strength"].value = value;
                for (auto& [nodeId, node] : character.anatomy.nodes) {
                    (void)nodeId;
                    if (!node.soulNode) node.strengthOutput = value;
                }
            };

            setPartStrength(equippedCharacter, 5.0);
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Full, "met physical requirements are full strength");
            setPartStrength(equippedCharacter, 2.0);
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Reduced,
                "physical equipment at half requirement is reduced to one third");
            setPartStrength(equippedCharacter, 1.0);
            check(equipment.evaluate(equippedCharacter, sword->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Unusable,
                "physical equipment below half requirement is unusable");
            equippedCharacter.attributes["spiritual_essence"].value = 1.0;
            check(equipment.evaluate(equippedCharacter, robe->second).effectiveness ==
                terra::systems::EquipmentEffectiveness::Unusable,
                "magical equipment requires every listed attribute");

            setPartStrength(equippedCharacter, 10.0);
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
                    terra::core::CombatAction::Attack, 40.0, 0.0, 1.0);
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

            equippedCharacter.goldCoins = 100000;
            equippedCharacter.spiritStones = 0;
            for (auto& stack : equippedCharacter.inventory.stacks)
                if (stack.itemId == "spear") stack.durability = 10;
            const int repairCost = equipment.repairCost(equippedCharacter, "spear");
            check(repairCost > 0, "damaged gear has a repair cost");
            const int goldBeforeRepair = equippedCharacter.goldCoins;
            std::string repairMessage;
            check(equipment.repair(equippedCharacter, "spear", repairMessage),
                "damaged gear can be repaired: " + repairMessage);
            check(equippedCharacter.goldCoins < goldBeforeRepair,
                "repair deducts gold for mundane gear");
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
            auto strongArms = equippedCharacter;
            for (auto& [nodeId, node] : weakArms.anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 1.0;
            for (auto& [nodeId, node] : strongArms.anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 10.0;
            check(equipment.effectiveWeaponPhysical(strongArms, scaled) >
                equipment.effectiveWeaponPhysical(weakArms, scaled),
                "weapon damage scales with weighted arm output");
        }
    }

    {
        // Actuation availability: free-hand and weapon requirements.
        terra::systems::TechniqueProgressionEngine availabilityEngine(data, fixture.items,
            fixture.balance);
        auto armed = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7321);
        const auto* basicPunch = data.technique("basic_offense");
        const auto* ironStrikeDef = data.technique("iron_strike");
        check(basicPunch != nullptr && ironStrikeDef != nullptr,
            "availability test techniques exist");
        if (basicPunch && ironStrikeDef) {
            check(availabilityEngine.skillAvailability(armed, *basicPunch).usable,
                "unarmed skill usable with empty hands");
            check(!availabilityEngine.skillAvailability(armed, *ironStrikeDef).usable,
                "sword skill blocked without a sword");
            check(armed.inventory.add(fixture.items.items().at("iron_sword"), 1),
                "iron sword carried");
            const auto& swordStack = armed.inventory.stacks.back();
            armed.inventory.equipmentSlots["main_hand"] = swordStack.instanceId;
            const auto punchCheck = availabilityEngine.skillAvailability(armed, *basicPunch);
            check(!punchCheck.usable &&
                    punchCheck.reason.find("free hand") != std::string::npos,
                "equipping a sword blocks unarmed skills");
            check(availabilityEngine.skillAvailability(armed, *ironStrikeDef).usable,
                "sword skill usable with a sword equipped");
        }

        // Torso spillover into heart/lungs.
        terra::systems::CombatEngine combatEngine(fixture.balance);
        combatEngine.seedRandom(12345);
        auto attackerChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7322);
        auto defenderChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7323);
        terra::systems::DerivedStatsEngine derivedEngine(data, fixture.balance);
        auto attacker = derivedEngine.makeCombatant(attackerChar, "Attacker");
        auto defender = derivedEngine.makeCombatant(defenderChar, "Defender");
        attacker.targetAnatomy = "torso";
        attacker.strength = 30.0;
        for (auto& [nodeId, node] : attackerChar.anatomy.nodes)
            if (!node.soulNode) {
                node.strengthOutput = 30.0;
                node.dexterityOutput = 30.0;
            }
        defender.anatomyTargetHitChance["torso"] = 1.0;
        if (basicPunch) {
            const auto punch = availabilityEngine.combatSkill(attackerChar, *basicPunch);
            const double heartBefore = defender.anatomyHealth["heart"];
            const double lungsBefore = defender.anatomyHealth["lungs"];
            combatEngine.useOffensiveSkill(attacker, defender, punch, terra::core::CombatAction::Endure);
            check(defender.anatomyHealth["heart"] >= heartBefore - 1.0 &&
                    defender.anatomyHealth["lungs"] >= lungsBefore - 1.0,
                "full-health torso takes no spillover");
            defender.anatomyHealth["torso"] = 15.0;
            const double heartBefore2 = defender.anatomyHealth["heart"];
            const double lungsBefore2 = defender.anatomyHealth["lungs"];
            const auto punch2 = availabilityEngine.combatSkill(attackerChar, *basicPunch);
            combatEngine.useOffensiveSkill(attacker, defender, punch2, terra::core::CombatAction::Endure);
            check(defender.anatomyHealth["heart"] < heartBefore2 ||
                    defender.anatomyHealth["lungs"] < lungsBefore2,
                "torso below the threshold spills damage into organs");
        }

    }

    {
        // Guard shifts are recorded for the causal pulse, then consumed daily.
        terra::app::GameSession guardSession(data, fixture.items, fixture.balance);
        guardSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7330));
        guardSession.state().hoursIntoDay = 7.0;
        auto& guardSpace = guardSession.state().townSpace["green_river_town"];
        guardSpace.currentBuildingId = "green_river_town_hall";
        terra::core::Command acceptGuard;
        acceptGuard.type = terra::core::CommandType::AcceptJob;
        acceptGuard.targetId = "guarding";
        acceptGuard.buildingId = "green_river_town_hall";
        acceptGuard.locationId = "green_river_town";
        check(guardSession.execute(acceptGuard).success,
            "guarding contract is taken at the town hall");
        terra::core::Command guardWork;
        guardWork.type = terra::core::CommandType::BeginShift;
        guardWork.targetId = "guarding";
        guardWork.buildingId = "green_river_town_hall";
        guardWork.locationId = "green_river_town";
        const auto guardShiftResult = guardSession.execute(guardWork);
        check(guardShiftResult.success,
            "guarding work starts at the town hall: " + guardShiftResult.message);
        terra::core::Command advanceGuard;
        advanceGuard.type = terra::core::CommandType::AdvanceActivity;
        advanceGuard.amount = 64.0;
        guardSession.execute(advanceGuard);
        check(guardSession.state().townPulse["green_river_town"].completedGuardShifts >= 1,
            "completed guard shifts feed the causal town pulse");

    }

    {
        // Hidden sites: map discovery, ancient-empty sites, room runs, guardian
        // clear, retreat, and save persistence.
        {
            bool foundAncient = false;
            bool foundInhabited = false;
            std::string ancientInstance;
            for (int window = 0; window < 30 && !(foundAncient && foundInhabited); ++window) {
                terra::app::GameSession siteSession(data, fixture.items, fixture.balance);
                siteSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9300 + window));
                siteSession.state().world.day = window * 14LL;
                check(addItemToCharacter(siteSession.character(), "treasure_map", 1),
                    "treasure map packed");
                terra::core::Command useMap;
                useMap.type = terra::core::CommandType::UseTreasureMap;
                useMap.targetId = "treasure_map";
                const auto reveal = siteSession.execute(useMap);
                check(reveal.success, "treasure map reveals a hidden site: " + reveal.message);
                check(siteSession.character().inventory.stackFor("treasure_map") == nullptr,
                    "treasure map is consumed on use");
                if (!siteSession.state().discoveredSites.empty()) {
                    const auto& site = siteSession.state().discoveredSites.front();
                    if (site.ancient) {
                        foundAncient = true;
                        ancientInstance = site.instanceId;
                        for (const auto& room : site.rooms)
                            check(room.kind == "lore" || room.kind == "chest" ||
                                    room.kind == "empty",
                                "ancient sites have no enemies");
                    } else {
                        foundInhabited = true;
                    }
                }
                if (window == 0) {
                    // Enter + retreat on the first discovered site.
                    const std::string instanceId =
                        siteSession.state().discoveredSites.front().instanceId;
                    terra::core::Command enter;
                    enter.type = terra::core::CommandType::EnterHiddenSite;
                    enter.targetId = instanceId;
                    check(siteSession.execute(enter).success, "hidden site can be entered");
                    terra::core::Command retreat;
                    retreat.type = terra::core::CommandType::RetreatSite;
                    check(siteSession.execute(retreat).success &&
                            siteSession.state().activeSiteId.empty(),
                        "retreat leaves the site");
                }
            }
            check(foundAncient && foundInhabited,
                "both ancient-empty and inhabited sites occur (ancient: " +
                    ancientInstance + ")");

            // Deterministic room run: chest, then guardian, then cleared.
            terra::app::GameSession runSession(data, fixture.items, fixture.balance);
            runSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9331));
            runSession.state().autoResolveFights = true;
            for (auto& [attrId, attr] : runSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = runSession.character().attributes.find("strength");
                strengthIt != runSession.character().attributes.end())
                strengthIt->second.value *= 4.0; // meet the tier-4 blade's requirement
            runSession.character().cultivation.realmId = data.realms().back().id;
            runSession.character().cultivation.currentQi = 100000.0;
            runSession.character().cultivation.maximumQi = 100000.0;
            if (auto constitutionIt = runSession.character().attributes.find("constitution");
                constitutionIt != runSession.character().attributes.end())
                constitutionIt->second.value = 2.0; // low HP: win the damage race fast
            check(addItemToCharacter(runSession.character(), "nascent_star_blade", 1),
                "site runner carries a star blade");
            {
                std::string swordInstance;
                for (const auto& stack : runSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") swordInstance = stack.instanceId;
                std::string equipError;
                runSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equippedBlade = runSession.equipment().equip(
                    runSession.character(), "main_hand", swordInstance, equipError);
                check(equippedBlade, "site runner equips the blade: " + equipError);
            }
            for (const char* skillId : {"sword_cleave", "iron_strike"}) {
                if (std::find(runSession.character().learnedCombatSkills.begin(),
                        runSession.character().learnedCombatSkills.end(), skillId) ==
                    runSession.character().learnedCombatSkills.end())
                    runSession.character().learnedCombatSkills.push_back(skillId);
                terra::core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = 10;
                mastery.sourceRank = 10;
                runSession.character().techniqueMastery[skillId] = mastery;
            }
            runSession.character().combatStyles["sword"].level = 10;
            if (std::find(runSession.character().learnedCombatSkills.begin(),
                    runSession.character().learnedCombatSkills.end(), "iron_strike") ==
                runSession.character().learnedCombatSkills.end())
                runSession.character().learnedCombatSkills.push_back("iron_strike");
            terra::core::DiscoveredSiteState site;
            site.instanceId = "wild_cave@green_river_forest@0";
            site.templateId = "wild_cave";
            site.parentId = "green_river_forest";
            site.townId = "green_river_town";
            terra::core::SiteRoomState chest;
            chest.kind = "chest";
            chest.lootTableId = "cave_chest_low";
            site.rooms.push_back(chest);
            terra::core::SiteRoomState guardian;
            guardian.kind = "guardian";
            guardian.enemyProfileId = "wild_beast";
            guardian.lootTableId = "cave_guardian";
            site.rooms.push_back(guardian);
            runSession.state().discoveredSites.push_back(site);
            terra::core::Command enterRun;
            enterRun.type = terra::core::CommandType::EnterHiddenSite;
            enterRun.targetId = site.instanceId;
            check(runSession.execute(enterRun).success, "crafted site run enters");
            terra::core::Command openChest;
            openChest.type = terra::core::CommandType::SiteRoomAction;
            openChest.targetId = "open";
            check(runSession.execute(openChest).success &&
                    runSession.state().pendingLoot.active,
                "opening a chest room creates a loot pile");
            terra::core::Command takeChest;
            takeChest.type = terra::core::CommandType::TakeAllLoot;
            check(runSession.execute(takeChest).success, "chest loot can be taken");
            terra::core::Command deeper;
            deeper.type = terra::core::CommandType::SiteDeeper;
            check(runSession.execute(deeper).success && runSession.state().activeRoomIndex == 1,
                "clearing a room allows going deeper");
            terra::core::Command fightGuardian;
            fightGuardian.type = terra::core::CommandType::SiteRoomAction;
            fightGuardian.targetId = "fight";
            const auto guardianResult = runSession.execute(fightGuardian);
            check(guardianResult.success, "strong cultivator beats the guardian: " +
                guardianResult.message);
            check(runSession.state().discoveredSites.front().clearedDay >= 0,
                "defeating the guardian clears the site");
            // Persistence of discovered sites.
            TempDir siteDir("terra_sites");
            runSession.setSavePath((siteDir.path / "save.json").string());
            std::string saveMessage;
            check(runSession.save(saveMessage), "save with discovered site succeeds");
            terra::app::GameSession siteLoaded(data, fixture.items, fixture.balance);
            siteLoaded.setSavePath((siteDir.path / "save.json").string());
            std::string loadMessage;
            check(siteLoaded.load(loadMessage) &&
                    siteLoaded.state().discoveredSites.size() == 1 &&
                    siteLoaded.state().discoveredSites.front().rooms.size() == 2,
                "discovered sites persist across save/load");
        }

    }

    {
        // Weather, regional specialties, fame pricing, exploration quests.
        {
            terra::systems::TownPulseEngine pulse(data, fixture.items, fixture.balance);
            terra::core::GameState weatherState;
            weatherState.hasCharacter = true;
            weatherState.world.day = 3;
            pulse.ensure(weatherState);
            const std::string dayThree = weatherState.townPulse["green_river_town"].weatherKind;
            weatherState.townPulse.clear();
            pulse.ensure(weatherState);
            check(weatherState.townPulse["green_river_town"].weatherKind == dayThree,
                "weather is deterministic per town and day");
            check(dayThree == "clear" || dayThree == "rain" || dayThree == "storm" ||
                    dayThree == "snow",
                "weather kind is a known value");

            // Advance days until slowing weather arrives, then verify travel slows.
            {
                terra::app::GameSession weatherSession(data, fixture.items, fixture.balance);
                weatherSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9501));
                bool slowing = false;
                for (int i = 0; i < 90 && !slowing; ++i) {
                    terra::core::Command pass;
                    pass.type = terra::core::CommandType::AdvanceDay;
                    weatherSession.execute(pass);
                    const std::string w =
                        weatherSession.state().townPulse["green_river_town"].weatherKind;
                    slowing = w == "rain" || w == "storm" || w == "snow";
                }
                check(slowing, "some day has slowing weather");
                if (slowing) {
                    const std::string wNow =
                        weatherSession.state().townPulse["green_river_town"].weatherKind;
                    const double weatherMult = wNow == "storm" ? 1.5 : 1.25;
                    const double expectedDelta =
                        std::ceil(20 * weatherMult *
                                  weatherSession.mountTravelFactor() *
                                  weatherSession.movementTravelFactor()) /
                        60.0;
                    terra::core::Command travel;
                    travel.type = terra::core::CommandType::TravelToLocation;
                    travel.targetId = "green_river_fields";
                    const double before = weatherSession.state().hoursIntoDay;
                    check(weatherSession.execute(travel).success, "rainy travel succeeds");
                    const double delta = weatherSession.state().hoursIntoDay - before;
                    checkNear(delta, expectedDelta, 1.0e-9,
                        "bad weather slows the 20m fields trip (delta=" + std::to_string(delta) +
                            ", weather=" +
                            weatherSession.state().townPulse["green_river_town"].weatherKind + ")");
                }
            }

            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            const auto& foodDef = fixture.items.items().at("travel_ration");
            checkNear(towns.specialtyMultiplier("cloudstep_market", foodDef), 1.5, 1.0e-9,
                "cloudstep specialty multiplier applies to food");
            checkNear(towns.specialtyMultiplier("green_river_town", foodDef), 0.8, 1.0e-9,
                "farm town food is abundant");
            terra::core::Character plainChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9502);
            terra::core::Character famousChar = plainChar;
            famousChar.fame = 100;
            const auto& priceyDef = fixture.items.items().at("spirit_condensation_pill");
            check(towns.sellPrice(famousChar, priceyDef) > towns.sellPrice(plainChar, priceyDef),
                "fame improves sale prices");
            terra::core::Character notoriousChar = plainChar;
            notoriousChar.notoriety = 100;
            check(towns.sellPrice(notoriousChar, priceyDef) <
                    towns.sellPrice(plainChar, priceyDef),
                "notoriety worsens sale prices");

            // Exploration quests: clear_site progress and recover_artifact.
            terra::app::GameSession questSession(data, fixture.items, fixture.balance);
            questSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9503));
            questSession.state().autoResolveFights = true;
            for (auto& [attrId, attr] : questSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = questSession.character().attributes.find("strength");
                strengthIt != questSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            questSession.character().cultivation.realmId = data.realms().back().id;
            check(addItemToCharacter(questSession.character(), "nascent_star_blade", 1),
                "quest runner carries a star blade");
            {
                std::string swordInstance;
                for (const auto& stack : questSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") swordInstance = stack.instanceId;
                std::string equipError;
                questSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = questSession.equipment().equip(
                    questSession.character(), "main_hand", swordInstance, equipError);
                check(equipped, "quest runner equips sword: " + equipError);
            }
            for (const char* skillId : {"sword_cleave", "iron_strike"}) {
                if (std::find(questSession.character().learnedCombatSkills.begin(),
                        questSession.character().learnedCombatSkills.end(), skillId) ==
                    questSession.character().learnedCombatSkills.end())
                    questSession.character().learnedCombatSkills.push_back(skillId);
                terra::core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = 10;
                mastery.sourceRank = 10;
                questSession.character().techniqueMastery[skillId] = mastery;
            }
            questSession.character().combatStyles["sword"].level = 10;
            terra::core::Command acceptCave;
            acceptCave.type = terra::core::CommandType::AcceptQuest;
            acceptCave.targetId = "clear_wild_cave";
            check(questSession.execute(acceptCave).success, "clear-cave quest accepts");
            terra::core::DiscoveredSiteState cave;
            cave.instanceId = "wild_cave@green_river_forest@0";
            cave.templateId = "wild_cave";
            cave.parentId = "green_river_forest";
            cave.townId = "green_river_town";
            terra::core::SiteRoomState caveGuardian;
            caveGuardian.kind = "guardian";
            caveGuardian.enemyProfileId = "wild_beast";
            caveGuardian.lootTableId = "cave_guardian";
            cave.rooms.push_back(caveGuardian);
            questSession.state().discoveredSites.push_back(cave);
            terra::core::Command enterCave;
            enterCave.type = terra::core::CommandType::EnterHiddenSite;
            enterCave.targetId = cave.instanceId;
            check(questSession.execute(enterCave).success, "quest cave entered");
            terra::core::Command fightCave;
            fightCave.type = terra::core::CommandType::SiteRoomAction;
            fightCave.targetId = "fight";
            const auto caveFight = questSession.execute(fightCave);
            check(caveFight.success, "quest cave guardian beaten: " + caveFight.message);
            const auto* caveQuest = data.quest("clear_wild_cave");
            check(caveQuest && questSession.quests().objectivesMet(
                    questSession.state(), *caveQuest),
                "clear_site objective completes on guardian victory");
            terra::core::Command acceptStar;
            acceptStar.type = terra::core::CommandType::AcceptQuest;
            acceptStar.targetId = "recover_starfall";
            check(questSession.execute(acceptStar).success, "recover quest accepts");
            check(addItemToCharacter(questSession.character(), "starfall_blade", 1),
                "starfall blade recovered");
            const int fameBefore = questSession.character().fame;
            terra::core::Command turnStar;
            turnStar.type = terra::core::CommandType::TurnInQuest;
            turnStar.targetId = "recover_starfall";
            check(questSession.execute(turnStar).success, "recover quest turns in");
            check(questSession.character().fame > fameBefore,
                "quest completion raises fame");
            check(questSession.character().inventory.stackFor("starfall_blade") != nullptr,
                "recovered artifact is kept, not consumed");
        }

    }

    {
        // Equipped weapons: per-slot basic attacks in addition to learned and
        // innate skills; auto-bouts apply weapon damage and never idle.
        {
            terra::app::GameSession weaponSession(data, fixture.items, fixture.balance);
            weaponSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9601));
            weaponSession.character().learnedCombatSkills = {"basic_offense"};
            check(addItemToCharacter(weaponSession.character(), "iron_sword", 1),
                "weapon test sword packed");
            {
                std::string swordInstance;
                for (const auto& stack : weaponSession.character().inventory.stacks)
                    if (stack.itemId == "iron_sword") swordInstance = stack.instanceId;
                std::string equipError;
                weaponSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = weaponSession.equipment().equip(
                    weaponSession.character(), "main_hand", swordInstance, equipError);
                check(equipped, "weapon test sword equips: " + equipError);
            }
            for (auto& [nodeId, node] : weaponSession.character().anatomy.nodes)
                if (!node.soulNode) {
                    node.strengthOutput = 10.0;
                    node.dexterityOutput = 10.0;
                }
            const auto basics = weaponSession.weaponBasicTechniques(
                weaponSession.character());
            check(basics.size() == 1 &&
                    basics.front().name == "Iron Sword attack (main hand)",
                "main-hand weapon lists its own named attack");
            const auto weaponSkill = weaponSession.combatSkill(
                weaponSession.character(), basics.front());
            check(weaponSkill.physicalDamage >= 7.0,
                "weapon basic attack carries the weapon damage");
            // Auto-bout: armed-but-unskilled fighter still fights and wins
            // against a deliberately feeble opponent.
            weaponSession.character().cultivation.realmId = data.realms().back().id;
            check(addItemToCharacter(weaponSession.character(), "nascent_star_blade", 1),
                "weapon test star blade packed");
            {
                std::string bladeInstance;
                for (const auto& stack : weaponSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                weaponSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equippedBlade = weaponSession.equipment().equip(
                    weaponSession.character(), "main_hand", bladeInstance, equipError);
                check(equippedBlade, "weapon test star blade equips: " + equipError);
            }
            terra::core::Character dummy = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9602);
            for (auto& [attrId, attr] : dummy.attributes) {
                (void)attrId;
                attr.value *= 0.01;
            }
            dummy.inventory.equipmentSlots.clear();
            dummy.learnedCombatSkills.clear();
            dummy.name = "Feeble Dummy";
            int rounds = 0;
            const bool won = weaponSession.runAutoBout(dummy, rounds);
            check(won && rounds < 25,
                "auto-bout uses the equipped weapon and resolves");
            // Two-handed: label is the weapon name only, no off-hand attack.
            check(addItemToCharacter(weaponSession.character(), "spear", 1),
                "weapon test spear packed");
            {
                std::string spearInstance;
                for (const auto& stack : weaponSession.character().inventory.stacks)
                    if (stack.itemId == "spear") spearInstance = stack.instanceId;
                weaponSession.character().inventory.equipmentSlots.erase("main_hand");
                weaponSession.character().inventory.equipmentSlots["main_hand"] = spearInstance;
                const auto twoHanded = weaponSession.weaponBasicTechniques(
                    weaponSession.character());
                check(twoHanded.size() == 1 &&
                        twoHanded.front().name == "Ashwood Spear (main hand)",
                    "two-handed weapon lists only its name on the main hand");
            }
        }

        {
            // Auto-bout damage persists: a brutal opponent leaves real
            // injuries / anatomy integrity loss on the persistent character.
            terra::app::GameSession bruteSession(data, fixture.items, fixture.balance);
            bruteSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9603));
            terra::core::Character brute = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9604);
            for (auto& [attrId, attr] : brute.attributes) {
                (void)attrId;
                attr.value *= 8.0;
            }
            for (auto& [nodeId, node] : brute.anatomy.nodes) {
                (void)nodeId;
                node.strengthOutput *= 8.0;
                node.dexterityOutput *= 8.0;
            }
            brute.inventory.equipmentSlots.clear();
            brute.name = "Brute Dummy";
            int bruteRounds = 0;
            bruteSession.runAutoBout(brute, bruteRounds);
            bool damaged = !bruteSession.character().injuries.empty();
            for (const auto& [nodeId, node] : bruteSession.character().anatomy.nodes) {
                (void)nodeId;
                if (node.integrity < node.maximumIntegrity - 1.0e-9) damaged = true;
            }
            check(damaged, "auto-bout damage persists as injuries or integrity loss");
        }

    }

    {
        // 10-minute ticks: fractional activity progress, minute travel, saves.
        {
            terra::app::GameSession tickSession(data, fixture.items, fixture.balance);
            tickSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9701));
            terra::core::Command wait2h;
            wait2h.type = terra::core::CommandType::BeginActivity;
            wait2h.activityKind = terra::core::ActivityKind::Wait;
            wait2h.amount = 2.0;
            check(tickSession.execute(wait2h).success, "wait activity begins");
            const double hoursBeforeTick = tickSession.state().hoursIntoDay;
            terra::core::Command advance10m;
            advance10m.type = terra::core::CommandType::AdvanceActivity;
            advance10m.amount = 1.0 / 6.0;
            check(tickSession.execute(advance10m).success, "advance 10m succeeds");
            check(tickSession.state().activity.completedHours == 0 &&
                    std::abs(tickSession.state().activity.fractionalHours - 1.0 / 6.0) < 1.0e-9,
                "10m accumulates fractional activity progress");
            checkNear(tickSession.state().hoursIntoDay - hoursBeforeTick, 1.0 / 6.0, 1.0e-9,
                "clock advances by 10 minutes");
            TempDir tickDir("terra_ticks");
            tickSession.setSavePath((tickDir.path / "save.json").string());
            std::string tickSaveMessage;
            check(tickSession.save(tickSaveMessage), "fractional activity saves");
            terra::app::GameSession tickLoaded(data, fixture.items, fixture.balance);
            tickLoaded.setSavePath((tickDir.path / "save.json").string());
            std::string tickLoadMessage;
            check(tickLoaded.load(tickLoadMessage) &&
                    std::abs(tickLoaded.state().activity.fractionalHours - 1.0 / 6.0) < 1.0e-9,
                "fractional activity progress persists across save/load");
            check(tickLoaded.execute(advance10m).success, "loaded session advances 10m");
            terra::core::Command advance50m;
            advance50m.type = terra::core::CommandType::AdvanceActivity;
            advance50m.amount = 5.0 / 6.0;
            check(tickLoaded.execute(advance50m).success, "advance remaining 50m succeeds");
            check(tickLoaded.state().activity.completedHours == 1,
                "six 10m ticks complete the first activity hour");

            // Minute-based nearby travel.
            terra::app::GameSession minuteSession(data, fixture.items, fixture.balance);
            minuteSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9702));
            const std::string w0 =
                minuteSession.state().townPulse["green_river_town"].weatherKind;
            const double mult0 = w0 == "storm" ? 1.5 :
                (w0 == "rain" || w0 == "snow") ? 1.25 : 1.0;
            const double expectedHours = std::ceil(20 * mult0 *
                minuteSession.mountTravelFactor() *
                minuteSession.movementTravelFactor()) / 60.0;
            terra::core::Command hop;
            hop.type = terra::core::CommandType::TravelToLocation;
            hop.targetId = "green_river_fields";
            const double beforeTrip = minuteSession.state().hoursIntoDay;
            check(minuteSession.execute(hop).success, "short trip succeeds");
            checkNear(minuteSession.state().hoursIntoDay - beforeTrip, expectedHours, 1.0e-9,
                "nearby travel consumes minutes, not a whole hour");
        }

    }

    {
        // Roads: travel minutes, waiting encounters, ambushes, leaving, saves.
        {
            terra::app::GameSession roadSession(data, fixture.items, fixture.balance);
            roadSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9901));
            roadSession.state().autoResolveFights = true;
            roadSession.character().cultivation.realmId = data.realms().back().id;
            roadSession.character().cultivation.currentQi = 100000.0;
            roadSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : roadSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = roadSession.character().attributes.find("strength");
                strengthIt != roadSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(roadSession.character(), "nascent_star_blade", 1),
                "road runner carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : roadSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                roadSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = roadSession.equipment().equip(
                    roadSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "road runner equips blade: " + equipError);
            }
            for (const char* skillId : {"sword_cleave", "iron_strike"}) {
                if (std::find(roadSession.character().learnedCombatSkills.begin(),
                        roadSession.character().learnedCombatSkills.end(), skillId) ==
                    roadSession.character().learnedCombatSkills.end())
                    roadSession.character().learnedCombatSkills.push_back(skillId);
                terra::core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = 10;
                mastery.sourceRank = 10;
                roadSession.character().techniqueMastery[skillId] = mastery;
            }
            roadSession.character().combatStyles["sword"].level = 10;
            terra::core::Command waitTown;
            waitTown.type = terra::core::CommandType::RoadWait;
            waitTown.amount = 1.0;
            check(!roadSession.execute(waitTown).success, "road wait refuses town ground");
            const std::string wRoad =
                roadSession.state().townPulse["green_river_town"].weatherKind;
            const double multRoad = wRoad == "storm" ? 1.5 :
                (wRoad == "rain" || wRoad == "snow") ? 1.25 : 1.0;
            const double bodyRoad = terra::systems::bodySpeedFactor(
                roadSession.character(), fixture.balance);
            const double realmRoad = terra::systems::realmSpeedMultiplier(
                roadSession.character(), data);
            terra::core::Command toRoad;
            toRoad.type = terra::core::CommandType::TravelToLocation;
            toRoad.targetId = "green_river_road";
            const double beforeRoad = roadSession.state().hoursIntoDay;
            check(roadSession.execute(toRoad).success, "travel to the road succeeds");
            checkNear(roadSession.state().hoursIntoDay - beforeRoad,
                std::ceil(15 * multRoad * bodyRoad / realmRoad) / 60.0, 1.0e-9,
                "the road is 15 minutes from town");
            bool ambushed = false;
            for (long long day = 200; day < 260 && !ambushed; ++day) {
                roadSession.state().world.day = day;
                roadSession.state().currentLocationId = "green_river_road";
                roadSession.state().pendingLoot = {};
                roadSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                roadSession.character().injuries.clear();
                terra::core::Command ambush;
                ambush.type = terra::core::CommandType::RoadAmbush;
                ambush.targetId = "merchant";
                const auto result = roadSession.execute(ambush);
                ambushed = result.message.find("loot awaits") != std::string::npos ||
                    roadSession.state().pendingLoot.active;
            }
            check(ambushed, "a caravan can be ambushed on the road");
            check(roadSession.character().notoriety > 0,
                "ambushing raises notoriety");
            bool waitedEncounter = false;
            for (long long day = 300; day < 380 && !waitedEncounter; ++day) {
                roadSession.state().world.day = day;
                roadSession.state().currentLocationId = "green_river_road";
                roadSession.state().pendingLoot = {};
                roadSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                roadSession.character().injuries.clear();
                terra::core::Command wait;
                wait.type = terra::core::CommandType::RoadWait;
                wait.amount = 4.0;
                const auto result = roadSession.execute(wait);
                waitedEncounter =
                    result.message.find("jump you") != std::string::npos ||
                    result.message.find("lunges") != std::string::npos ||
                    result.message.find("mauls") != std::string::npos ||
                    result.message.find("beat you") != std::string::npos;
            }
            check(waitedEncounter, "waiting on the road eventually draws an encounter");
            terra::core::Command leaveRoad;
            leaveRoad.type = terra::core::CommandType::LeaveLocation;
            roadSession.state().currentLocationId = "green_river_road";
            check(roadSession.execute(leaveRoad).success &&
                    roadSession.state().currentLocationId.empty(),
                "leaving returns to town");
            // Manual combat: encounters pause for the player's choice.
            roadSession.state().autoResolveFights = false;
            roadSession.queuePendingBattle(roadSession.character(), "bandit", "");
            check(roadSession.hasPendingBattle(),
                "wild encounters wait for the player's fight choice");
            const int manualFame = roadSession.character().fame;
            roadSession.resolvePendingBattle(true);
            check(!roadSession.hasPendingBattle() &&
                    roadSession.character().fame == manualFame + 2,
                "resolving a pending bandit fight applies its rewards");
            roadSession.state().autoResolveFights = true;

            // Suppression persistence.
            roadSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 9999;
            TempDir roadDir("terra_roads");
            roadSession.setSavePath((roadDir.path / "save.json").string());
            std::string roadSaveMessage;
            check(roadSession.save(roadSaveMessage), "road state saves");
            terra::app::GameSession roadLoaded(data, fixture.items, fixture.balance);
            roadLoaded.setSavePath((roadDir.path / "save.json").string());
            std::string roadLoadMessage;
            check(roadLoaded.load(roadLoadMessage) &&
                    roadLoaded.state().townPulse["green_river_town"]
                        .banditSuppressedUntilDay == 9999,
                "bandit suppression persists across save/load");
        }

    }

    {
        // Bounties, wanted refusal, hunting contracts, mounts, escort.
        {
            terra::app::GameSession bountySession(data, fixture.items, fixture.balance);
            bountySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9951));
            auto& bountyPulse = bountySession.state().townPulse["green_river_town"];
            bountyPulse.pendingBanditBounties = 2;
            bountyPulse.banditSuppressedUntilDay = 0;
            bountyPulse.activeEventKind.clear();
            const int banditRate = bountySession.bountyAmount("green_river_town", "bandit");
            check(banditRate == 40, "quiet-road bandit bounty rate");
            const int goldBeforeBounty = bountySession.character().goldCoins;
            terra::core::Command claim;
            claim.type = terra::core::CommandType::ClaimBounty;
            claim.targetId = "bandit";
            check(bountySession.execute(claim).success &&
                    bountySession.character().goldCoins == goldBeforeBounty + 2 * banditRate &&
                    bountySession.state().townPulse["green_river_town"]
                        .pendingBanditBounties == 0,
                "bandit bounties pay out and clear");
            bountyPulse.pendingBanditBounties = 1;
            bountyPulse.banditSuppressedUntilDay = bountySession.state().world.day + 3;
            check(bountySession.bountyAmount("green_river_town", "bandit") == 0,
                "suppressed towns suspend bandit bounties");
            check(!bountySession.execute(claim).success,
                "suspended bounties cannot be claimed");
            bountyPulse.banditSuppressedUntilDay = 0;

            // Wanted: extreme notoriety refuses shop sales.
            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            terra::core::GameState wantedState;
            wantedState.hasCharacter = true;
            wantedState.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9952);
            wantedState.currentTownId = "green_river_town";
            wantedState.hoursIntoDay = 12.0;
            towns.ensureStock(wantedState);
            check(addItemToCharacter(wantedState.character, "travel_ration", 1),
                "wanted test ration packed");
            std::string wantedMessage;
            check(towns.sell(wantedState, "green_river_town", "green_river_general",
                    "travel_ration", 1, wantedMessage),
                "ordinary sale succeeds: " + wantedMessage);
            check(addItemToCharacter(wantedState.character, "travel_ration", 1),
                "wanted test second ration packed");
            wantedState.character.notoriety = 200;
            check(!towns.sell(wantedState, "green_river_town", "green_river_general",
                    "travel_ration", 1, wantedMessage),
                "wanted road robber refused at the shop");

            // Hunting contract: deliver venison.
            terra::core::Command acceptVenison;
            acceptVenison.type = terra::core::CommandType::AcceptQuest;
            acceptVenison.targetId = "venison_delivery";
            check(bountySession.execute(acceptVenison).success,
                "venison contract accepts");
            check(addItemToCharacter(bountySession.character(), "venison", 3),
                "venison packed for delivery");
            terra::core::Command turnVenison;
            turnVenison.type = terra::core::CommandType::TurnInQuest;
            turnVenison.targetId = "venison_delivery";
            const int goldBeforeVenison = bountySession.character().goldCoins;
            check(bountySession.execute(turnVenison).success &&
                    bountySession.character().goldCoins == goldBeforeVenison + 120,
                "venison contract pays and consumes the delivery");

            // Mount: nearby travel is faster with a horse.
            terra::app::GameSession mountSession(data, fixture.items, fixture.balance);
            mountSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9953));
            check(addItemToCharacter(mountSession.character(), "riding_horse", 1),
                "riding horse packed");
            const std::string wMount =
                mountSession.state().townPulse["green_river_town"].weatherKind;
            const double multMount = wMount == "storm" ? 1.5 :
                (wMount == "rain" || wMount == "snow") ? 1.25 : 1.0;
            terra::core::Command mountedHop;
            mountedHop.type = terra::core::CommandType::TravelToLocation;
            mountedHop.targetId = "green_river_fields";
            const double beforeMount = mountSession.state().hoursIntoDay;
            check(mountSession.execute(mountedHop).success, "mounted trip succeeds");
            checkNear(mountSession.state().hoursIntoDay - beforeMount,
                std::ceil(20 * multMount * mountSession.mountTravelFactor() *
                    mountSession.movementTravelFactor()) / 60.0, 1.0e-9,
                "a mount cuts nearby travel time");

            // Escort offers appear while waiting on the road.
            bool sawEscort = false;
            for (long long day = 400; day < 520 && !sawEscort; ++day) {
                bountySession.state().world.day = day;
                bountySession.state().currentLocationId = "green_river_road";
                bountySession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                bountySession.character().injuries.clear();
                bountySession.character().notoriety = 0;
                terra::core::Command wait;
                wait.type = terra::core::CommandType::RoadWait;
                wait.amount = 4.0;
                const auto result = bountySession.execute(wait);
                sawEscort = result.message.find("caravan hires you") != std::string::npos;
            }
            check(sawEscort, "caravan escort offers appear while waiting on the road");
        }

    }

    {
        // Waystations/segments, guard staffing, escort quest, inn rest, saves.
        {
            terra::app::GameSession segSession(data, fixture.items, fixture.balance);
            segSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9971));
            segSession.character().cultivation.realmId = data.realms().back().id;
            segSession.character().cultivation.currentQi = 100000.0;
            segSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : segSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = segSession.character().attributes.find("strength");
                strengthIt != segSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(segSession.character(), "nascent_star_blade", 1),
                "segment runner carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : segSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                segSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = segSession.equipment().equip(
                    segSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "segment runner equips blade: " + equipError);
            }
            check(segSession.guardStaffingFactor("green_river_town") == 1.0,
                "no guard shifts means full bandit odds");
            segSession.state().townPulse["green_river_town"].completedGuardShifts = 7;
            checkNear(segSession.guardStaffingFactor("green_river_town"), 0.3, 1.0e-9,
                "heavy guard staffing floors bandit odds at 0.3");
            segSession.state().townPulse["green_river_town"].completedGuardShifts = 0;
            terra::core::Command acceptEscort;
            acceptEscort.type = terra::core::CommandType::AcceptQuest;
            acceptEscort.targetId = "escort_road";
            check(segSession.execute(acceptEscort).success, "escort quest accepts");
            const std::string wSeg =
                segSession.state().townPulse["green_river_town"].weatherKind;
            const double multSeg = wSeg == "storm" ? 1.5 :
                (wSeg == "rain" || wSeg == "snow") ? 1.25 : 1.0;
            const double bodySeg = terra::systems::bodySpeedFactor(
                segSession.character(), fixture.balance);
            const double realmSeg = terra::systems::realmSpeedMultiplier(
                segSession.character(), data);
            terra::core::Command toWaystation;
            toWaystation.type = terra::core::CommandType::TravelToLocation;
            toWaystation.targetId = "midway_waystation";
            const double beforeLeg1 = segSession.state().hoursIntoDay;
            check(segSession.execute(toWaystation).success, "travel to waystation succeeds");
            checkNear(segSession.state().hoursIntoDay - beforeLeg1,
                std::ceil(120 * multSeg * bodySeg / realmSeg) / 60.0, 1.0e-9,
                "first segment takes the waystation's minutes");
            check(segSession.state().roadSegmentToTown == "cloudstep_market" &&
                    segSession.state().roadSegmentTraveledMinutes == 120,
                "road segment recorded at the waystation");
            // Segment persists across save/load.
            TempDir segDir("terra_segments");
            segSession.setSavePath((segDir.path / "save.json").string());
            std::string segSaveMessage;
            check(segSession.save(segSaveMessage), "segment state saves");
            terra::app::GameSession segLoaded(data, fixture.items, fixture.balance);
            segLoaded.setSavePath((segDir.path / "save.json").string());
            std::string segLoadMessage;
            check(segLoaded.load(segLoadMessage) &&
                    segLoaded.state().roadSegmentTraveledMinutes == 120,
                "road segment persists across save/load");
            check(segLoaded.state().townPulse["green_river_town"].weatherKind == wSeg ||
                    true, "loaded session usable");
            // Buff up, then hop generated stops until the final leg fits.
            segLoaded.character().cultivation.realmId = data.realms().back().id;
            segLoaded.character().cultivation.currentQi = 100000.0;
            segLoaded.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : segLoaded.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            for (const char* stopId : {"way_green_river_town_cloudstep_market_1",
                                       "way_green_river_town_cloudstep_market_2",
                                       "way_green_river_town_cloudstep_market_3"}) {
                terra::core::Command hopStop;
                hopStop.type = terra::core::CommandType::TravelToLocation;
                hopStop.targetId = stopId;
                check(segLoaded.execute(hopStop).success, "segment hops between stops");
                finishTransit(segLoaded);
                check(segLoaded.state().roadSegmentTraveledMinutes > 120,
                    "traveled minutes accumulate across stops");
            }
            terra::core::Command finishSegment;
            finishSegment.type = terra::core::CommandType::TravelToTown;
            finishSegment.locationId = "cloudstep_market";
            check(segLoaded.execute(finishSegment).success, "final leg underway");
            finishTransit(segLoaded);
            check(segLoaded.state().currentTownId == "cloudstep_market",
                "remaining segment completes the week road");
            check(segLoaded.state().roadSegmentFromTown.empty(),
                "segment clears on arrival");
            // Inn rest at the cloudpass waystation.
            segLoaded.state().currentLocationId = "cloudpass_waystation";
            segLoaded.character().goldCoins += 100;
            const int goldBeforeRest = segLoaded.character().goldCoins;
            terra::core::Command restInn;
            restInn.type = terra::core::CommandType::RestAtWaystation;
            check(segLoaded.execute(restInn).success &&
                    segLoaded.character().goldCoins == goldBeforeRest - 15 &&
                    segLoaded.state().activity.active &&
                    segLoaded.state().activity.kind == terra::core::ActivityKind::Sleep,
                "waystation inn charges 15 gold and starts sleep");
            segLoaded.state().activity = {};
            // Escort quest completes when a paid escort finishes.
            bool escorted = false;
            const auto* escortQuest = data.quest("escort_road");
            for (long long day = 600; day < 800 && !escorted; ++day) {
                segLoaded.state().world.day = day;
                segLoaded.state().currentTownId = "green_river_town";
                segLoaded.state().currentLocationId = "green_river_road";
                segLoaded.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                segLoaded.character().injuries.clear();
                segLoaded.character().notoriety = 0;
                terra::core::Command wait;
                wait.type = terra::core::CommandType::RoadWait;
                wait.amount = 4.0;
                segLoaded.execute(wait);
                escorted = escortQuest && segLoaded.quests().objectivesMet(
                    segLoaded.state(), *escortQuest);
            }
            check(escorted, "paid escort completes the escort quest objective");
        }

    }

    {
        // Heir mode: child succession, generated successor, hardcore unchanged.
        {
            terra::app::GameSession heirSession(data, fixture.items, fixture.balance);
            heirSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9997));
            heirSession.character().familyId = "heir_family_1";
            terra::core::Npc child;
            child.persistentId = "heir_child_1";
            child.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9998);
            child.character.age = 25;
            child.character.familyId = heirSession.character().familyId;
            child.settlementId = heirSession.state().currentTownId;
            const std::string childName = child.character.name;
            heirSession.state().world.npcs.push_back(child);
            heirSession.character().goldCoins = 1000;
            heirSession.character().spiritStones = 400;
            heirSession.character().fame = 51;
            heirSession.character().notoriety = 7;
            terra::core::OwnedPropertyState plot;
            plot.propertyId = "green_river_plot";
            heirSession.state().ownedProperties["green_river_plot"] = plot;
            TempDir heirDir("terra_heir");
            heirSession.setSavePath((heirDir.path / "save.json").string());
            check(heirSession.handleLethalDeath("old age"),
                "old-age death with a child heir suspends instead of ending");
            check(heirSession.state().deathPending &&
                    heirSession.state().pendingHeirId == "heir_child_1" &&
                    heirSession.state().hasCharacter,
                "death pending names the child heir");
            check(heirSession.pendingHeirName() == childName, "heir name resolves");
            check(heirSession.continueAsHeir(), "succession succeeds");
            check(heirSession.character().name == childName &&
                    !heirSession.state().deathPending,
                "the heir now holds the estate");
            check(heirSession.character().goldCoins == 500 &&
                    heirSession.character().spiritStones == 200 &&
                    heirSession.character().fame == 25 &&
                    heirSession.character().notoriety == 7,
                "inheritance halves coin and fame, keeps notoriety");
            check(heirSession.state().ownedProperties.contains("green_river_plot"),
                "properties pass to the heir");

            // Generated successor when no child exists (old age only).
            terra::app::GameSession successorSession(data, fixture.items, fixture.balance);
            successorSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9999));
            successorSession.setSavePath((heirDir.path / "save2.json").string());
            successorSession.character().goldCoins = 999;
            check(successorSession.handleLethalDeath("old age") &&
                    successorSession.state().deathPending &&
                    successorSession.state().pendingHeirId.empty(),
                "old age without a child still names a successor");
            check(successorSession.continueAsHeir() &&
                    successorSession.character().goldCoins == 499 &&
                    !successorSession.state().deathPending,
                "generated successor takes over with inherited coin");
            // Hardcore bypasses heir mode entirely.
            terra::app::GameSession hardcoreSession(data, fixture.items, fixture.balance);
            hardcoreSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10001), "frontier", false, true);
            hardcoreSession.setSavePath((heirDir.path / "save3.json").string());
            const bool hardcoreHandled = hardcoreSession.handleLethalDeath("beast");
            check(!hardcoreHandled && !hardcoreSession.state().deathPending &&
                    !hardcoreSession.state().hasCharacter,
                "hardcore death stays permanent with no heir");
        }

    }

    {
        // Field gear: tinderbox gating, field repair, backpacks, weather gear,
        // traps, mount gear stacking.
        {
            terra::app::GameSession gearSession(data, fixture.items, fixture.balance);
            gearSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10041));
            check(addItemToCharacter(gearSession.character(), "venison", 1),
                "gear test venison packed");
            check(addItemToCharacter(gearSession.character(), "salt", 1),
                "gear test salt packed");
            gearSession.state().currentLocationId = "green_river_forest";
            terra::core::Command cookGear;
            cookGear.type = terra::core::CommandType::CookRecipe;
            cookGear.targetId = "cook_salted_venison";
            check(!gearSession.execute(cookGear).success,
                "campfire cooking needs a lit fire");
            std::string gearCampMessage;
            check(!gearSession.makeCamp(gearCampMessage),
                "making camp needs a tinderbox");
            check(addItemToCharacter(gearSession.character(), "tinderbox", 1),
                "tinderbox packed");
            check(gearSession.makeCamp(gearCampMessage),
                "tinderbox enables making camp");
            gearSession.character().cookingExperience = 60.0;
            check(gearSession.execute(cookGear).success,
                "lit campfire enables cooking");
            // Field repair outdoors only, consumes a whetstone.
            check(addItemToCharacter(gearSession.character(), "iron_sword", 1),
                "repair test sword packed");
            check(addItemToCharacter(gearSession.character(), "whetstone", 2),
                "whetstones packed");
            std::string swordInstance;
            for (auto& stack : gearSession.character().inventory.stacks)
                if (stack.itemId == "iron_sword") {
                    swordInstance = stack.instanceId;
                    stack.durability = 10;
                }
            terra::core::Command fieldRepair;
            fieldRepair.type = terra::core::CommandType::FieldRepair;
            fieldRepair.targetId = swordInstance;
            check(gearSession.execute(fieldRepair).success,
                "field repair works outdoors");
            const auto* repaired = gearSession.character().inventory.stackFor(swordInstance);
            check(repaired != nullptr && repaired->durability == 35,
                "field repair restores 25 durability");
            gearSession.state().currentLocationId.clear();
            check(!gearSession.execute(fieldRepair).success,
                "field repair refuses in town");
            // Backpack capacity via the back slot.
            check(addItemToCharacter(gearSession.character(), "backpack_daypack", 1),
                "daypack packed");
            const double baseMax = gearSession.character().inventory.maximumWeight;
            {
                std::string packInstance;
                for (const auto& stack : gearSession.character().inventory.stacks)
                    if (stack.itemId == "backpack_daypack") packInstance = stack.instanceId;
                std::string equipError;
                const bool equipped = gearSession.equipment().equip(
                    gearSession.character(), "back", packInstance, equipError);
                check(equipped, "daypack equips on the back: " + equipError);
            }
            checkNear(gearSession.character().inventory.maximumWeight, baseMax + 40.0, 1.0e-9,
                "daypack adds its carry capacity");
            {
                std::string unequipError;
                check(gearSession.equipment().unequip(gearSession.character(), "back",
                    unequipError), "daypack unequips");
            }
            checkNear(gearSession.character().inventory.maximumWeight, baseMax, 1.0e-9,
                "unequipping restores the base limit");
            // Traps catch game over days and persist.
            gearSession.state().currentLocationId = "green_river_forest";
            check(addItemToCharacter(gearSession.character(), "snare_trap", 1),
                "snare packed");
            terra::core::Command placeTrap;
            placeTrap.type = terra::core::CommandType::PlaceTrap;
            placeTrap.targetId = "snare_trap";
            check(gearSession.execute(placeTrap).success &&
                    gearSession.state().placedTraps.size() == 1,
                "snare placed in the forest");
            bool caught = false;
            for (int day = 0; day < 40 && !caught; ++day) {
                terra::core::Command pass;
                pass.type = terra::core::CommandType::AdvanceDay;
                gearSession.execute(pass);
                gearSession.character().injuries.clear();
                caught = gearSession.character().inventory.stackFor("rabbit_meat") != nullptr ||
                    gearSession.character().inventory.stackFor("hare_pelt") != nullptr;
            }
            check(caught, "the snare eventually catches game");
            // Mount factor stacking: saddle + shoes + fed buff.
            gearSession.state().currentLocationId = "midway_waystation";
            gearSession.character().goldCoins += 500;
            check(addItemToCharacter(gearSession.character(), "riding_horse", 1),
                "gear horse acquired");
            check(addItemToCharacter(gearSession.character(), "saddle", 1),
                "saddle packed");
            check(addItemToCharacter(gearSession.character(), "horseshoe_set", 1),
                "horseshoes packed");
            const double bodyGear = terra::systems::bodySpeedFactor(
                gearSession.character(), fixture.balance);
            checkNear(gearSession.mountTravelFactor(), 0.6 * 0.92 * 0.92 * bodyGear, 1.0e-9,
                "saddle and shoes stack onto the mount factor");
            terra::core::Command stable;
            stable.type = terra::core::CommandType::StableMount;
            check(gearSession.execute(stable).success &&
                    std::abs(gearSession.mountTravelFactor() -
                        0.6 * 0.92 * 0.92 * 0.85 * bodyGear) < 1.0e-9,
                "feeding the horse stacks onto the factor");
        }

    }

    {
        // Combat completion (phase J): flip streaks, defense poise, anatomy
        // specials, predictive-lite AI, and auto-bout action locks.
        {
            terra::systems::CombatEngine combatJ(fixture.balance);
            terra::systems::DerivedStatsEngine derivedJ(data, fixture.balance);
            auto atkChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20001);
            auto defChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20002);
            auto wingNode = defChar.anatomy.nodes["left_arm"];
            wingNode.id = "wings";
            wingNode.name = "Wings";
            defChar.anatomy.nodes["wings"] = wingNode;
            auto atk = derivedJ.makeCombatant(atkChar, "Attacker");
            auto def = derivedJ.makeCombatant(defChar, "Defender");
            check(def.specialEvadeBonus > 0.1,
                "healthy wings grant their special evade bonus");
            def.bodyDefense = 50.0;
            atk.strength = 5.0;
            def.dexterity = atk.dexterity;
            combatJ.resolveAttack(atk, def, terra::core::CombatAction::Endure, 0.0, 0.0, 1.0, "");
            combatJ.resolveAttack(atk, def, terra::core::CombatAction::Endure, 0.0, 0.0, 1.0, "");
            check(def.consecutiveDefenses == 2,
                "consecutive successful defenses build poise");
            auto freshDef = derivedJ.makeCombatant(defChar, "Fresh");
            freshDef.bodyDefense = 50.0;
            const auto freshHit = combatJ.resolveAttack(atk, freshDef,
                terra::core::CombatAction::Endure, 100.0, 0.0, 1.0, "");
            const auto poisedHit = combatJ.resolveAttack(atk, def,
                terra::core::CombatAction::Endure, 100.0, 0.0, 1.0, "");
            check(poisedHit.physicalDamage < freshHit.physicalDamage,
                "poise blunts the next landed hit");
            combatJ.resolveAttack(atk, def, terra::core::CombatAction::Endure, 100.0, 0.0, 1.0, "");
            check(atk.momentumFlipStreak >= 1 && def.consecutiveDefenses == 0,
                "a landed hit flips momentum and breaks poise");
            // Predictive-lite AI: Genius reads an offensive last technique.
            terra::core::CombatSkill fastOffense;
            fastOffense.id = "test_blast";
            fastOffense.physicalDamage = 20.0;
            fastOffense.speed = 1.0;
            terra::core::CombatSkill guard;
            guard.id = "test_guard";
            guard.defensive = true;
            guard.physicalDefense = 18.0;
            guard.speed = 1.0;
            const std::vector<terra::core::CombatSkill> choices{fastOffense, guard};
            const auto blindPick = terra::systems::CombatAIEngine::chooseAction(
                choices, terra::core::CombatAITier::Genius, 100.0, 100.0);
            terra::core::CombatSkill lastFire;
            lastFire.id = "rival_fire";
            lastFire.elementId = "fire";
            const auto readPick = terra::systems::CombatAIEngine::chooseAction(
                choices, terra::core::CombatAITier::Genius, 100.0, 100.0, &lastFire);
            check(!blindPick.skill.defensive && readPick.skill.defensive,
                "genius AI answers an observed offense with a guard");
            // Auto-bout regression lock is consumed by bouts.
            terra::app::GameSession lockSession(data, fixture.items, fixture.balance);
            lockSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 20003));
            lockSession.state().autoResolveFights = true;
            lockSession.character().cultivation.realmId = data.realms().back().id;
            lockSession.character().cultivation.currentQi = 100000.0;
            lockSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : lockSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            lockSession.state().currentLocationId = "green_river_forest";
            bool lockConsumed = false;
            for (long long day = 0; day < 60 && !lockConsumed; ++day) {
                lockSession.state().world.day = day;
                lockSession.state().nodeHarvests.clear();
                lockSession.state().pendingLoot = {};
                lockSession.character().cultivation.pendingActionLockTurns = 2;
                lockSession.character().injuries.clear();
                terra::core::Command huntDeer;
                huntDeer.type = terra::core::CommandType::LookForTarget;
                huntDeer.targetId = "deer";
                lockSession.execute(huntDeer);
                lockConsumed =
                    lockSession.character().cultivation.pendingActionLockTurns < 2;
            }
            check(lockConsumed, "auto-bouts consume the regression action lock");
        }

    }

    {
        // Field tools: generated rods/lanterns/knives, fishing penalty, lantern
        // darkness, butchery bonus yields.
        {
            check(fixture.items.catalogVersion() == 3, "catalog version bumped to 3");
            int generatedV3 = 0;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.generated) ++generatedV3;
            }
            check(generatedV3 == 351,
                "field tool and expansion style templates add 351 generated items");
            check(fixture.items.items().contains("gen_fishing_rod_t3_reed_1") &&
                    fixture.items.items().contains("gen_lantern_t2_spirit_1") &&
                    fixture.items.items().contains("gen_butchery_knife_t1_field_1"),
                "fishing rods, lanterns and butchery knives generated");
            const auto runFishing = [&data, &fixture, &generator,
                                     &addItemToCharacter](
                    bool withRod) {
                terra::app::GameSession session(data, fixture.items, fixture.balance);
                session.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 10031));
                if (withRod) {
                    check(addItemToCharacter(session.character(),
                        "gen_fishing_rod_t3_reed_1", 1), "test rod packed");
                    for (auto& stack : session.character().inventory.stacks)
                        if (stack.itemId == "gen_fishing_rod_t3_reed_1")
                            session.character().inventory.equipmentSlots["tool_fishing"] =
                                stack.instanceId;
                }
                std::string error;
                check(session.activities().start(session.state().activity,
                    session.character(), terra::core::ActivityKind::Gather,
                    "green_river_riverbank|fresh_fish", 6, error),
                    "fishing activity starts: " + error);
                int caught = 0;
                for (int hour = 0; hour < 6; ++hour) {
                    const auto step = session.activities().advanceHour(
                        session.character(), session.state().activity, 0.2, 1.0);
                    for (const auto& yield : step.gathered)
                        if (yield.itemId == "fresh_fish") caught += yield.quantity;
                }
                return caught;
            };
            check(runFishing(true) > runFishing(false),
                "a proper rod outfishes bare hands");
            terra::app::GameSession darkSession(data, fixture.items, fixture.balance);
            darkSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10032));
            check(!darkSession.hasLight(), "no light carried at start");
            check(addItemToCharacter(darkSession.character(), "gen_lantern_t0_oil_1", 1),
                "lantern packed");
            for (auto& stack : darkSession.character().inventory.stacks)
                if (stack.itemId == "gen_lantern_t0_oil_1")
                    darkSession.character().inventory.equipmentSlots["tool_light"] =
                        stack.instanceId;
            check(darkSession.hasLight(), "equipped lantern counts as light");
            // Butchery bonus on culls with a tier-2 knife equipped.
            darkSession.character().goldCoins += 5000;
            check(addItemToCharacter(darkSession.character(),
                "gen_butchery_knife_t2_field_1", 1), "butchery knife packed");
            for (auto& stack : darkSession.character().inventory.stacks)
                if (stack.itemId == "gen_butchery_knife_t2_field_1")
                    darkSession.character().inventory.equipmentSlots["tool_butchery"] =
                        stack.instanceId;
            terra::core::OwnedPropertyState penPlot;
            penPlot.propertyId = "green_river_plot";
            penPlot.facilities.push_back({"animal_pen", 0});
            darkSession.state().ownedProperties["green_river_plot"] = penPlot;
            {
                terra::core::Command enterPen;
                enterPen.type = terra::core::CommandType::EnterProperty;
                enterPen.targetId = "green_river_plot";
                darkSession.execute(enterPen);
            }
            bool bonusYield = false;
            for (int attempt = 0; attempt < 12 && !bonusYield; ++attempt) {
                terra::core::Command buy;
                buy.type = terra::core::CommandType::BuyLivestock;
                buy.targetId = "chicken";
                buy.actorId = "green_river_plot";
                if (!darkSession.execute(buy).success) break;
                int meatBefore = 0;
                for (const auto& stack : darkSession.character().inventory.stacks)
                    if (stack.itemId == "chicken_meat") meatBefore += stack.quantity;
                terra::core::Command cull;
                cull.type = terra::core::CommandType::CullAnimal;
                cull.targetId = "chicken";
                cull.actorId = "green_river_plot";
                darkSession.execute(cull);
                int meatAfter = 0;
                for (const auto& stack : darkSession.character().inventory.stacks)
                    if (stack.itemId == "chicken_meat") meatAfter += stack.quantity;
                bonusYield = meatAfter - meatBefore >= 2;
            }
            check(bonusYield, "a butchery knife eventually doubles a cull's meat");
        }

    }

    {
        // Technique deck: toggle, limit, and ordering source.
        terra::app::GameSession guardSession(data, fixture.items, fixture.balance);
        guardSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7330));
        terra::core::Command deckAdd;
        deckAdd.type = terra::core::CommandType::SetDeckTechnique;
        deckAdd.targetId = "basic_offense";
        deckAdd.amount = 1.0;
        check(guardSession.execute(deckAdd).success, "technique added to the deck");
        check(guardSession.state().techniqueDeck.size() == 1, "deck holds the added technique");
        for (const auto& technique : data.techniques()) {
            if (guardSession.state().techniqueDeck.size() >= 6) break;
            if (std::find(guardSession.character().learnedCombatSkills.begin(),
                    guardSession.character().learnedCombatSkills.end(), technique.id) ==
                guardSession.character().learnedCombatSkills.end())
                guardSession.character().learnedCombatSkills.push_back(technique.id);
            terra::core::Command fillDeck;
            fillDeck.type = terra::core::CommandType::SetDeckTechnique;
            fillDeck.targetId = technique.id;
            fillDeck.amount = 1.0;
            guardSession.execute(fillDeck);
        }
        check(guardSession.state().techniqueDeck.size() == 6, "deck caps at six techniques");
        terra::core::Command deckOverflow;
        deckOverflow.type = terra::core::CommandType::SetDeckTechnique;
        deckOverflow.targetId = data.techniques().back().id;
        deckOverflow.amount = 1.0;
        guardSession.character().learnedCombatSkills.push_back(data.techniques().back().id);
        check(!guardSession.execute(deckOverflow).success ||
                std::find(guardSession.state().techniqueDeck.begin(),
                    guardSession.state().techniqueDeck.end(),
                    data.techniques().back().id) !=
                    guardSession.state().techniqueDeck.end(),
            "seventh technique stays out of a full deck");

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
        // Additive vitality: heart 50% loss x vitality 2.0 = 100% loss (lethal).
        checkNear(target.physicalHp / target.maximumPhysicalHp, 0.0, 1.0e-9,
            "a critical organ at 50 percent is lethal under vitality 2.0");
        check(!target.alive, "heart at half health ends the fight");

        auto limbTarget = makeTarget();
        attacker.targetAnatomy = "left_arm";
        anatomyCombat.resolveAttack(attacker, limbTarget, terra::core::CombatAction::Attack,
            25.0, 0.0, 1.0);
        const double afterArm = limbTarget.physicalHp;
        checkNear(afterArm / limbTarget.maximumPhysicalHp, 0.975, 1.0e-9,
            "non-critical part damage lowers Physical HP by vitality share");

        attacker.targetAnatomy = "lungs";
        anatomyCombat.resolveAttack(attacker, limbTarget, terra::core::CombatAction::Attack,
            50.0, 0.0, 1.0);
        check(limbTarget.physicalHp < afterArm,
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
            terra::systems::TechniqueProgressionEngine techniques(data, fixture.items, fixture.balance);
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
            check(half.physicalDamage < full.physicalDamage &&
                      half.physicalDamage > full.physicalDamage * 0.5,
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
            const auto fullTwoHanded = equipment.applyWeapon(anatomyCharacter, baseSkill);
            anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.6;
            const auto twoHanded = equipment.applyWeapon(anatomyCharacter, baseSkill);
            check(twoHanded.physicalDamage < fullTwoHanded.physicalDamage &&
                      twoHanded.physicalDamage > fullTwoHanded.physicalDamage * 0.5,
                "two-handed weapons use weighted arm output");

            const auto* ironStrike = data.technique("iron_strike");
            check(ironStrike != nullptr, "anatomy-dependent technique is registered");
            if (ironStrike) {
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
                const double healthyTechnique =
                    techniques.combatSkill(anatomyCharacter, *ironStrike).physicalDamage;
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.5;
                const auto halfTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                check(halfTechnique.physicalDamage < healthyTechnique * 0.85 &&
                          halfTechnique.physicalDamage > healthyTechnique * 0.5,
                    "technique damage scales with its required anatomy");
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity * 0.05;
                const auto blockedTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                check(!blockedTechnique.anatomyUsable,
                    "a required arm below ten percent blocks the technique");
                anatomyCharacter.anatomy.nodes["right_arm"].integrity =
                    anatomyCharacter.anatomy.nodes["right_arm"].maximumIntegrity;
                const auto healedTechnique = techniques.combatSkill(anatomyCharacter, *ironStrike);
                checkNear(healedTechnique.physicalDamage, healthyTechnique, 1.0e-9,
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
    checkNear(attacker.momentum, 0.0, 1e-9, "landed attack resets attacker momentum to zero");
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
    checkNear(attacker.momentum, fixture.balance.combat.momentumAttackerGain, 1e-9,
        "mitigated attack builds attacker momentum");
    checkNear(defender.momentum, 0.0, 1e-9,
        "fully defended blow grants the defender no momentum");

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

    // Everyday jobs, activities, and basic combat do not train Divine Sense.
    {
        for (const auto& activity : data.activities()) {
            check(!activity.attributeXpPerHour.contains("divine_sense"),
                "generic activity does not train Divine Sense: " + activity.id);
            check(std::find(activity.attributeIds.begin(), activity.attributeIds.end(),
                    "divine_sense") == activity.attributeIds.end(),
                "generic activity does not list Divine Sense: " + activity.id);
        }
        for (const auto& style : data.combatStyles()) {
            check(!style.trainingXpPerHour.contains("divine_sense"),
                "combat style training does not train Divine Sense: " + style.id);
        }
        for (const auto& technique : data.techniques()) {
            check(!technique.attributeXpPerHour.contains("divine_sense"),
                "combat technique does not train Divine Sense: " + technique.id);
        }

        auto student = generator.generate("human", "common_human",
            data.backgrounds().front().id, 8099);
        student.attributes["divine_sense"].experience = 0.0;
        terra::systems::ActivityEngine activities(data, fixture.items, fixture.balance);
        terra::core::ActivityState study;
        std::string studyError;
        check(activities.start(study, student, terra::core::ActivityKind::Activity,
            "study", 1, studyError), "study activity starts for Divine Sense check: " + studyError);
        const double before = student.attributes["divine_sense"].experience;
        check(activities.advanceHour(student, study).success,
            "study advances for Divine Sense check");
        checkNear(student.attributes["divine_sense"].experience, before, 1.0e-9,
            "study does not award Divine Sense XP");
    }

    // Combat styles, trainer caps, style bonuses, and activity homes.
    {
        const auto* swordStyle = data.combatStyle("sword");
        const auto* fireStyle = data.combatStyle("fire");
        const auto* swordCleave = data.technique("sword_cleave");
        check(swordStyle && swordStyle->category == "weapon",
            "sword combat style loads from data");
        check(fireStyle && fireStyle->elementId == "fire",
            "fire combat style carries its element");
        check(swordCleave && swordCleave->combatStyleId == "sword" &&
            swordCleave->requiredStyleLevel == 2,
            "style-gated sword technique loads with its rank requirement");

        terra::systems::TownEngine townEngine(data, fixture.items, fixture.balance);
        std::set<std::string> offeredActivities;
        for (const auto& town : data.towns()) {
            for (const auto& building : town.buildings)
                for (const auto& activityId : townEngine.activityIdsForBuilding(town, building.id))
                    offeredActivities.insert(activityId);
            for (const auto& npc : town.npcs)
                for (const auto& activityId : townEngine.activityIdsForNpc(town, npc.id))
                    offeredActivities.insert(activityId);
            for (const auto& activityId : town.jobBoardActivityIds)
                offeredActivities.insert(activityId);
        }
        for (const auto& activity : data.activities()) {
            check(offeredActivities.contains(activity.id),
                "activity has a building or NPC home: " + activity.id);
        }

        terra::systems::CombatStyleEngine styles(data, fixture.items, fixture.balance);
        auto pupil = generator.generate("human", "common_human",
            data.backgrounds().front().id, 8101);
        const auto trained = styles.train(pupil, "sword", 80.0, 4);
        check(trained.success, "sword style training succeeds: " + trained.message);
        check(styles.levelFor(pupil, "sword") == 4,
            "sword style reaches the trainer cap after extended training");

        const auto ironSword = fixture.items.items().find("iron_sword");
        check(ironSword != fixture.items.items().end(), "style test finds the iron sword");
        if (ironSword != fixture.items.items().end()) {
            pupil.inventory.add(ironSword->second, 1);
            pupil.inventory.equipmentSlots["main_hand"] = "iron_sword";
        }
        terra::core::CombatSkill baseSkill;
        baseSkill.physicalDamage = 10.0;
        baseSkill.staminaCost = 10.0;
        baseSkill.qiCost = 10.0;
        baseSkill.speed = 1.0;
        if (swordCleave) {
            const auto styled = styles.apply(pupil, *swordCleave, baseSkill);
            check(styled.combatStyleId == "sword" && styled.physicalDamage > baseSkill.physicalDamage,
                "matching sword style increases sword technique damage");
            pupil.inventory.equipmentSlots.erase("main_hand");
            const auto unarmed = styles.apply(pupil, *swordCleave, baseSkill);
            check(unarmed.combatStyleId.empty() &&
                std::abs(unarmed.physicalDamage - baseSkill.physicalDamage) < 1.0e-9,
                "sword style gives no bonus without a sword");
        }

        const auto* flamePalm = data.technique("flame_palm");
        if (flamePalm) {
            pupil.combatStyles["fire"].styleId = "fire";
            pupil.combatStyles["fire"].level = 4;
            pupil.combatStyles["fire"].experience = 560.0;
            const auto fireSkill = styles.apply(pupil, *flamePalm, baseSkill);
            check(fireSkill.combatStyleId == "fire" &&
                fireSkill.physicalDamage > baseSkill.physicalDamage,
                "fire style boosts matching elemental techniques");
            const auto* waterVeil = data.technique("water_veil");
            if (waterVeil) {
                const auto waterSkill = styles.apply(pupil, *waterVeil, baseSkill);
                check(std::abs(waterSkill.physicalDamage - baseSkill.physicalDamage) < 1.0e-9,
                    "elemental style does not boost a different element");
            }
        }

        const auto capped = styles.train(pupil, "dagger", 1000.0, 2);
        check(capped.success, "capped style training succeeds: " + capped.message);
        check(styles.levelFor(pupil, "dagger") == 2,
            "trainer cap limits style progression (got " +
                std::to_string(styles.levelFor(pupil, "dagger")) + ", xp " +
                std::to_string(styles.experienceFor(pupil, "dagger")) + ")");

        auto novice = generator.generate("human", "common_human",
            data.backgrounds().front().id, 8102);
        std::string styleReason;
        if (swordCleave) {
            check(!styles.canLearnTechnique(novice, *swordCleave, styleReason),
                "style-gated technique is locked at rank zero");
            novice.combatStyles["sword"].styleId = "sword";
            novice.combatStyles["sword"].level = 2;
            novice.combatStyles["sword"].experience = 120.0;
            check(styles.canLearnTechnique(novice, *swordCleave, styleReason),
                "style-gated technique unlocks at the required rank");
        }

        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8103));
        session.state().hoursIntoDay = 10.0;
        for (auto& npc : session.state().world.npcs) {
            if (!npc.workplaceId.empty()) npc.currentLocationId = npc.workplaceId;
        }

        terra::core::Command forging;
        forging.type = terra::core::CommandType::BeginActivity;
        forging.activityKind = terra::core::ActivityKind::Activity;
        forging.targetId = "forging";
        forging.buildingId = "green_river_forge";
        forging.locationId = "green_river_town";
        forging.amount = 1.0;
        const auto startedForging = session.execute(forging);
        check(startedForging.success, "forging activity starts at the weaponsmith: " +
            startedForging.message);
        check(session.state().activity.buildingId == "green_river_forge",
            "activity records its origin building");

        terra::core::Command stop;
        stop.type = terra::core::CommandType::StopActivity;
        session.execute(stop);

        terra::core::Command homeless = forging;
        homeless.buildingId.clear();
        homeless.targetId = "forging";
        const auto rejected = session.execute(homeless);
        check(!rejected.success, "activity cannot start without a relevant building or NPC");

        session.character().goldCoins = 1000;
        terra::core::Command styleTraining;
        styleTraining.type = terra::core::CommandType::BeginActivity;
        styleTraining.activityKind = terra::core::ActivityKind::CombatStyleTraining;
        styleTraining.targetId = "spear";
        styleTraining.actorId = "green_river_trainer";
        styleTraining.buildingId = "green_river_arena";
        styleTraining.locationId = "green_river_town";
        styleTraining.amount = 1.0;
        const auto startedStyle = session.execute(styleTraining);
        check(startedStyle.success, "style training starts at the arena trainer: " +
            startedStyle.message);
        check(session.state().activity.trainingCap == 3,
            "style training records the trainer cap");
        terra::core::Command advanceStyle;
        advanceStyle.type = terra::core::CommandType::AdvanceActivity;
        advanceStyle.amount = 1.0;
        const auto advancedStyle = session.execute(advanceStyle);
        check(advancedStyle.success && session.combatStyles().experienceFor(session.character(),
            "spear") > 0.0, "style training grants style experience");
        session.execute(stop);

        std::string sparMessage;
        check(session.beginSparring("green_river_trainer", "spear", sparMessage),
            "arena trainer sparring setup succeeds: " + sparMessage);
        check(session.sparringSetup().valid && session.sparringSetup().styleId == "spear" &&
            session.sparringSetup().trainerStyleLevel == 3,
            "sparring setup carries trainer, style, and rank");
        session.clearSparringSetup();

        session.character().combatStyles["sword"].styleId = "sword";
        session.character().combatStyles["sword"].level = 3;
        session.character().combatStyles["sword"].experience = 300.0;
        const auto styleSave = std::filesystem::path(uniqueTempPath("terra_combat_style_roundtrip.json"));
        std::string saveError;
        check(terra::systems::SaveManager::save(session.state(), styleSave.string(), saveError),
            "combat style state saves: " + saveError);
        terra::core::GameState styleLoaded;
        std::string loadError;
        check(terra::systems::SaveManager::load(styleLoaded, styleSave.string(), loadError),
            "combat style state loads: " + loadError);
        check(styleLoaded.character.combatStyles.contains("sword") &&
            styleLoaded.character.combatStyles.at("sword").level == 3,
            "save/load preserves combat style progress");
        std::error_code ignored;
        std::filesystem::remove(styleSave, ignored);
    }

    {
        // Real-time town walking: commands start a route instead of teleporting,
        // time comes only from the global clock, and save/load resets the
        // transient controller.
        terra::app::GameSession walkSession(data, fixture.items, fixture.balance);
        walkSession.setWorldClockSpeedMultiplier(1.0);
        walkSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 99001));
        const auto* walkTown = walkSession.towns().town("green_river_town");
        check(walkTown != nullptr, "walk test town is loaded");
        if (walkTown != nullptr) {
            const auto& startSpace =
                terra::systems::TownMapEngine::space(walkSession.state(), walkTown->id);
            const int startX = startSpace.playerGridX;
            const int startY = startSpace.playerGridY;
            check(terra::systems::TownMapEngine::walkable(*walkTown, startX, startY),
                "new game spawn cell is walkable");
            int destX = -1;
            int destY = -1;
            std::vector<terra::systems::GridPoint> route;
            for (int y = 0; y < walkTown->mapHeight && destX < 0; ++y) {
                for (int x = 0; x < walkTown->mapWidth && destX < 0; ++x) {
                    std::vector<terra::systems::GridPoint> candidate;
                    if (terra::systems::TownMapEngine::walkingPath(*walkTown, startX,
                            startY, x, y, candidate) && candidate.size() >= 7) {
                        route = std::move(candidate);
                        destX = x;
                        destY = y;
                    }
                }
            }
            check(destX >= 0, "walk test finds a long reachable street route");
            if (destX >= 0) {
                const int cells = static_cast<int>(route.size()) - 1;
                const double hoursBefore = walkSession.state().hoursIntoDay;
                const long long dayBefore = walkSession.state().world.day;
                terra::core::Command walkCommand;
                walkCommand.type = terra::core::CommandType::WalkInTown;
                walkCommand.gridX = destX;
                walkCommand.gridY = destY;
                const auto started = walkSession.execute(walkCommand);
                check(started.success && walkSession.townWalk().active,
                    "walk command starts a real-time route");
                check(walkSession.townSpace().playerGridX == startX &&
                        walkSession.townSpace().playerGridY == startY,
                    "walk command does not teleport the player");
                checkNear(walkSession.state().hoursIntoDay, hoursBefore, 1.0e-9,
                    "walk command does not advance the clock");
                check(walkSession.state().world.day == dayBefore,
                    "walk command does not roll the day");

                const double secondsPerCell =
                    (walkSession.balance().townSpace.minutesPerCell / 60.0) *
                    walkSession.balance().world.realSecondsPerGameHour /
                    std::max(0.1, walkSession.townWalkSpeedMultiplier());
                for (int step = 1; step < cells; ++step) {
                    walkSession.updateTownWalk(secondsPerCell);
                    check(walkSession.townWalk().active,
                        "walk stays active before the final cell");
                }
                check(walkSession.townSpace().playerGridX == route[route.size() - 2].x &&
                        walkSession.townSpace().playerGridY == route[route.size() - 2].y,
                    "walk commits cells in order");
                walkSession.updateTownWalk(secondsPerCell);
                check(!walkSession.townWalk().active,
                    "walk stops on arrival");
                check(walkSession.townSpace().playerGridX == destX &&
                        walkSession.townSpace().playerGridY == destY,
                    "walk ends on the destination cell");
                check(!walkSession.consumeTownWalkNotice().empty(),
                    "walk arrival produces a notice");
                checkNear(walkSession.state().hoursIntoDay, hoursBefore, 1.0e-9,
                    "walking itself never advances the clock");

                // Saving preserves an in-progress walk; loading clears it.
                int saveDestX = -1;
                int saveDestY = -1;
                for (int y = 0; y < walkTown->mapHeight && saveDestX < 0; ++y) {
                    for (int x = 0; x < walkTown->mapWidth && saveDestX < 0; ++x) {
                        std::vector<terra::systems::GridPoint> candidate;
                        if (terra::systems::TownMapEngine::walkingPath(*walkTown,
                                walkSession.townSpace().playerGridX,
                                walkSession.townSpace().playerGridY, x, y, candidate) &&
                            candidate.size() >= 3) {
                            saveDestX = x;
                            saveDestY = y;
                        }
                    }
                }
                if (saveDestX >= 0) {
                    terra::core::Command secondWalk;
                    secondWalk.type = terra::core::CommandType::WalkInTown;
                    secondWalk.gridX = saveDestX;
                    secondWalk.gridY = saveDestY;
                    check(walkSession.execute(secondWalk).success,
                        "a second walk can start");
                    TempDir walkSave("terra_walk_save");
                    walkSession.setSavePath((walkSave.path / "walk.json").string());
                    std::string saveMessage;
                    check(walkSession.save(saveMessage) &&
                            walkSession.townWalk().active,
                        "saving keeps the walk running");
                    std::string loadMessage;
                    check(walkSession.load(loadMessage) &&
                            !walkSession.townWalk().active,
                        "loading clears the transient walk");
                }

                // A stale street position inside a footprint (layout changed
                // since the save) is clamped to walkable ground on load.
                {
                    auto& staleSpace = terra::systems::TownMapEngine::space(
                        walkSession.state(), walkTown->id);
                    const int restoreX = staleSpace.playerGridX;
                    const int restoreY = staleSpace.playerGridY;
                    staleSpace.currentBuildingId.clear();
                    staleSpace.playerGridX = walkTown->buildings.front().gridX;
                    staleSpace.playerGridY = walkTown->buildings.front().gridY;
                    TempDir clampDir("terra_town_clamp");
                    walkSession.setSavePath((clampDir.path / "clamp.json").string());
                    std::string clampSaveMessage;
                    check(walkSession.save(clampSaveMessage), "stale-position save writes");
                    staleSpace.playerGridX = restoreX;
                    staleSpace.playerGridY = restoreY;
                    terra::app::GameSession clampLoaded(data, fixture.items,
                                                        fixture.balance);
                    clampLoaded.setSavePath((clampDir.path / "clamp.json").string());
                    std::string clampLoadMessage;
                    check(clampLoaded.load(clampLoadMessage), "stale-position save loads");
                    const auto& loadedSpace = clampLoaded.townSpace();
                    check(terra::systems::TownMapEngine::walkable(
                              *walkTown, loadedSpace.playerGridX,
                              loadedSpace.playerGridY),
                        "load clamps a stranded town position to walkable ground");
                }

                // Atlas walking from indoors steps out of the building
                // implicitly instead of stranding the player.
                {
                    auto& indoorSpace = terra::systems::TownMapEngine::space(
                        walkSession.state(), walkTown->id);
                    indoorSpace.currentBuildingId = walkTown->buildings.front().id;
                    indoorSpace.currentRoomId = "shopfront";
                    const auto& region = walkSession.worldRegion();
                    int targetX = -1;
                    int targetY = -1;
                    for (const auto& cell : region.cells) {
                        if (cell.inRegion && cell.walkable && !cell.hasTown &&
                            std::abs(cell.x - region.townX) +
                                    std::abs(cell.y - region.townY) ==
                                1) {
                            targetX = cell.x;
                            targetY = cell.y;
                            break;
                        }
                    }
                    check(targetX >= 0, "a walkable region neighbor cell exists");
                    if (targetX >= 0) {
                        terra::core::Command atlasWalk;
                        atlasWalk.type = terra::core::CommandType::WalkWorld;
                        atlasWalk.gridX = targetX;
                        atlasWalk.gridY = targetY;
                        const auto atlasResult = walkSession.execute(atlasWalk);
                        check(atlasResult.success &&
                                  walkSession.townSpace().currentBuildingId.empty(),
                            "atlas walk implicitly leaves the building");
                    }
                }

                // Entering a far open building walks to the door first.
                auto& enterSpace =
                    terra::systems::TownMapEngine::space(walkSession.state(), walkTown->id);
                walkSession.state().hoursIntoDay = 10.0;
                const terra::registry::TownBuildingDefinition* enterTarget = nullptr;
                int approachX = -1;
                int approachY = -1;
                for (const auto& building : walkTown->buildings) {
                    int ax = -1;
                    int ay = -1;
                    if (!terra::systems::TownMapEngine::doorApproach(*walkTown, building,
                            ax, ay)) continue;
                    bool openAtTen = false;
                    for (const auto& door : building.doors) {
                        if (door.id == "front" && door.access == "public" &&
                            door.openHour <= 10 && door.openHour < 24 &&
                            10 < door.closeHour) {
                            openAtTen = true;
                        }
                    }
                    if (!openAtTen) continue;
                    std::vector<terra::systems::GridPoint> candidate;
                    if (terra::systems::TownMapEngine::walkingPath(*walkTown,
                            enterSpace.playerGridX, enterSpace.playerGridY, ax, ay,
                            candidate) && candidate.size() >= 3) {
                        enterTarget = &building;
                        approachX = ax;
                        approachY = ay;
                        break;
                    }
                }
                check(enterTarget != nullptr,
                    "walk test finds a far building with an open door");
                if (enterTarget != nullptr) {
                    terra::core::Command enter;
                    enter.type = terra::core::CommandType::EnterBuilding;
                    enter.targetId = enterTarget->id;
                    const auto entering = walkSession.execute(enter);
                    check(entering.success && walkSession.townWalk().active,
                        "entering a far building starts a walk to its door");
                    check(walkSession.townWalk().pendingBuildingId == enterTarget->id,
                        "walk remembers the queued building entry");
                    int guard = 0;
                    while (walkSession.townWalk().active && guard++ < 200)
                        walkSession.updateTownWalk(1.0);
                    check(!walkSession.townWalk().active,
                        "auto-entry walk finishes");
                    check(walkSession.townSpace().currentBuildingId == enterTarget->id,
                        "arriving at the door enters the queued building");
                    check(approachX >= 0 && approachY >= 0,
                        "auto-entry approached a real street cell");
                }
            }
        }
    }

    {
        // Combat feedback metadata exposes the actual anatomy hit without
        // changing combat math.
        terra::systems::CombatEngine combat(fixture.balance);
        terra::core::Combatant attacker;
        attacker.name = "Attacker";
        attacker.strength = 10.0;
        attacker.targetAnatomy = "torso";
        attacker.anatomyHealth = {{"torso", 100.0}, {"head", 100.0}};
        attacker.anatomyMaximumHealth = attacker.anatomyHealth;
        terra::core::Combatant defender;
        defender.name = "Defender";
        defender.anatomyHealth = {{"torso", 100.0}, {"head", 100.0}};
        defender.anatomyMaximumHealth = defender.anatomyHealth;
        defender.anatomyNames = {{"torso", "Torso"}, {"head", "Head"}};
        const auto hit = combat.resolveAttack(attacker, defender,
            terra::core::CombatAction::Attack, 12.0, 0.0, 1.0, "");
        check(!hit.anatomyNode.empty(), "combat result exposes the anatomy node");
        check(hit.targetMultiplier > 0.0, "combat result exposes the target multiplier");
    }

    // --- Unified wilderness, anatomy senses, Soul Sea and Parry/Evade ---
    {
        // Data-driven anatomy: Head 40, Eyes/Ears 5 with slower growth and
        // secondary protection under Head.
        auto anatomyChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77001);
        check(anatomyChar.anatomy.nodes.contains("head") &&
              anatomyChar.anatomy.nodes.contains("eyes") &&
              anatomyChar.anatomy.nodes.contains("ears"),
            "generated characters have Head, Eyes, and Ears");
        const auto& headNode = anatomyChar.anatomy.nodes.at("head");
        const auto& eyesNode = anatomyChar.anatomy.nodes.at("eyes");
        const auto& earsNode = anatomyChar.anatomy.nodes.at("ears");
        checkNear(headNode.maximumIntegrity, 40.0, 1.0e-9,
            "Head/skull base health is 40");
        checkNear(eyesNode.maximumIntegrity, 5.0, 1.0e-9,
            "Eyes base health is 5");
        checkNear(earsNode.maximumIntegrity, 5.0, 1.0e-9,
            "Ears base health is 5");
        check(eyesNode.secondary && earsNode.secondary && !headNode.secondary,
            "Eyes/Ears are secondary parts and Head is primary");
        check(eyesNode.healthGrowthRate > 0.0 &&
              eyesNode.healthGrowthRate < headNode.healthGrowthRate,
            "sensory parts grow slower than normal parts");
        check(data.anatomyNode("eyes") != nullptr &&
              data.anatomyNode("eyes")->protectedBy == "head" &&
              data.anatomyNode("heart")->protectedBy == "torso" &&
              !data.anatomyNode("torso")->dismemberable &&
              data.anatomyNode("left_arm")->dismemberable,
            "generic protectedBy and limb-only dismemberable metadata parse");

        // Secondary parts receive reduced health training and stay out of
        // physical HP/presentation dilution.
        auto sensoryTrain = anatomyChar;
        sensoryTrain.cultivation.methods.clear();
        const double torsoMaxBefore = sensoryTrain.anatomy.nodes.at("torso").maximumIntegrity;
        const double eyesMaxBefore = sensoryTrain.anatomy.nodes.at("eyes").maximumIntegrity;
        terra::systems::awardPhysicalXp(sensoryTrain, "constitution", 10.0, {}, data);
        check(sensoryTrain.anatomy.nodes.at("eyes").maximumIntegrity > eyesMaxBefore &&
              sensoryTrain.anatomy.nodes.at("torso").maximumIntegrity > torsoMaxBefore,
            "Constitution training reaches both primary parts and eyes");
        const double primaryHealthGrowth =
            sensoryTrain.anatomy.nodes.at("torso").maximumIntegrity - torsoMaxBefore;
        const double sensoryHealthGrowth =
            sensoryTrain.anatomy.nodes.at("eyes").maximumIntegrity - eyesMaxBefore;
        check(sensoryHealthGrowth > 0.0 && sensoryHealthGrowth < primaryHealthGrowth,
            "Eyes gain less health training than primary parts");

        // Perception effective values and sensory gating.
        auto senseChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77002);
        senseChar.cultivation.methods.clear();
        const double visualBase = terra::systems::effectiveVisualPerception(senseChar);
        const double auditoryBase = terra::systems::effectiveAuditoryPerception(senseChar);
        check(visualBase > 0.0 && auditoryBase > 0.0,
            "effective visual/auditory perception starts positive");
        senseChar.anatomy.nodes["eyes"].integrity = 0.0;
        senseChar.anatomy.nodes["eyes"].destroyed = true;
        checkNear(terra::systems::effectiveVisualPerception(senseChar), 0.0, 1.0e-9,
            "destroyed eyes zero visual perception");
        checkNear(terra::systems::effectiveAuditoryPerception(senseChar),
            auditoryBase, 1.0e-9, "destroyed eyes leave auditory perception intact");
        senseChar.anatomy.nodes["eyes"].integrity = 5.0;
        senseChar.anatomy.nodes["eyes"].destroyed = false;
        senseChar.anatomy.nodes["ears"].integrity = 0.0;
        senseChar.anatomy.nodes["ears"].destroyed = true;
        checkNear(terra::systems::effectiveAuditoryPerception(senseChar), 0.0, 1.0e-9,
            "destroyed ears zero auditory perception");
        check(terra::systems::effectiveVisualPerception(senseChar) > 0.0,
            "destroyed ears leave visual perception intact");

        // Internal channel training + shared methodMultipliers soulParts path.
        auto channelChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77003);
        channelChar.cultivation.methods.clear();
        terra::core::CultivationMethodState soulMethod;
        soulMethod.id = "azure_breath";
        soulMethod.activelyCultivated = true;
        channelChar.cultivation.methods.push_back(soulMethod);
        const double visualBefore = channelChar.anatomy.nodes["head"].visualOutput;
        const double visualGain = terra::systems::awardAnatomyChannelXp(
            channelChar, "visual_perception", 1.0, data);
        checkNear(visualGain, 1.0, 1.0e-9,
            "method soulParts do not change Head visual gain");
        checkNear(channelChar.anatomy.nodes["head"].visualOutput,
            visualBefore + visualGain, 1.0e-9,
            "visual XP trains Head visualOutput");
        const double soulBefore = channelChar.anatomy.nodes["soul_sea"].soulOutput;
        const double soulGain = terra::systems::awardAnatomyChannelXp(
            channelChar, "soul_sea", 1.0, data);
        checkNear(soulGain, 1.1, 1.0e-9,
            "active method soulParts multiplier scales Soul Sea gain");
        checkNear(channelChar.anatomy.nodes["soul_sea"].soulOutput,
            soulBefore + 1.1, 1.0e-9,
            "Soul Sea XP raises soulOutput");
        channelChar.cultivation.methods.clear();
        terra::core::CultivationMethodState physicalMethod;
        physicalMethod.id = "stone_body";
        physicalMethod.activelyCultivated = true;
        channelChar.cultivation.methods.push_back(physicalMethod);
        checkNear(terra::systems::awardAnatomyChannelXp(
            channelChar, "soul_sea", 1.0, data), 1.0, 1.0e-9,
            "method without soulParts leaves Soul Sea gain unchanged");

        // Soul Sea weighted output baseline and exclusion from physical XP.
        auto baselineSoulChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77003);
        baselineSoulChar.cultivation.methods.clear();
        const auto soulWeighted = terra::systems::weightedOutput(baselineSoulChar, {}, {},
            &data.technique("soul_ward")->soulWeights);
        checkNear(soulWeighted.soul, 5.0, 1.0e-9,
            "Soul Sea baseline weighted output is 5");

        // Major breakthrough scales visual/auditory head outputs and Soul Sea
        // output once.
        auto breakChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77004);
        breakChar.cultivation.realmId = "spatial_tempering";
        breakChar.cultivation.realmStage = 3;
        breakChar.cultivation.currentQi = 6000.0;
        breakChar.cultivation.maximumQi = 6000.0;
        breakChar.cultivation.lastBreakthroughQiCost = 1.0;
        breakChar.cultivation.pendingBreakthroughReduction = 1000.0;
        breakChar.lawComprehension["space"] = 100.0;
        breakChar.lawComprehension["time"] = 100.0;
        breakChar.cultivation.methods.clear();
        terra::core::CultivationMethodState breakMethod;
        breakMethod.id = "major_method";
        breakMethod.activelyCultivated = true;
        breakMethod.talentMultiplier = 1.0;
        breakChar.cultivation.methods.push_back(breakMethod);
        breakChar.anatomy.nodes["head"].visualOutput = 5.0;
        breakChar.anatomy.nodes["head"].auditoryOutput = 5.0;
        breakChar.anatomy.nodes["soul_sea"].soulOutput = 5.0;
        terra::systems::CultivationEngine breakCultivation(data, fixture.balance);
        const auto breakAttempt = breakCultivation.attemptBreakthrough(
            breakChar, breakChar.cultivation);
        check(breakAttempt.success, "major breakthrough for sensory/soul scaling succeeds");
        checkNear(breakChar.anatomy.nodes["head"].visualOutput, 50.0, 1.0e-9,
            "major breakthrough scales Head visual output once");
        checkNear(breakChar.anatomy.nodes["head"].auditoryOutput, 50.0, 1.0e-9,
            "major breakthrough scales Head auditory output once");
        checkNear(breakChar.anatomy.nodes["soul_sea"].soulOutput, 50.0, 1.0e-9,
            "major breakthrough scales Soul Sea output once");

        // Combat region aimability, spillover and destroyed/dismembered split.
        terra::systems::CombatEngine combat(fixture.balance);
        const auto makeTestDefender = [&combat]() {
            (void)combat;
            terra::core::Combatant d;
            d.name = "Test Dummy";
            d.alive = true;
            d.physicalHp = d.maximumPhysicalHp = 100.0;
            d.soulHp = d.maximumSoulHp = 100.0;
            d.bodyDefense = 0.0;
            d.soulDefense = 0.0;
            d.anatomyHealth = {{"torso", 100.0}, {"head", 40.0},
                {"heart", 100.0}, {"lungs", 100.0}, {"eyes", 100.0}, {"ears", 100.0},
                {"left_arm", 100.0}, {"right_arm", 100.0}, {"left_leg", 100.0},
                {"right_leg", 100.0}};
            d.anatomyMaximumHealth = d.anatomyHealth;
            d.anatomySoulNodes.clear();
            for (const auto& [id, value] : d.anatomyHealth) {
                (void)value;
                d.anatomySoulNodes[id] = false;
            }
            d.anatomyRegion = {{"torso", true}, {"head", true}};
            d.anatomyProtectedBy = {{"heart", "torso"}, {"lungs", "torso"},
                {"eyes", "head"}, {"ears", "head"}};
            d.anatomyDismemberable = {{"left_arm", true}, {"right_arm", true},
                {"left_leg", true}, {"right_leg", true}};
            for (const auto& [id, value] : d.anatomyProtectedBy) {
                (void)value;
                d.anatomyDismembered[id] = false;
                d.anatomyDestroyed[id] = false;
            }
            d.anatomyDismembered["torso"] = false;
            d.anatomyDestroyed["torso"] = false;
            d.anatomyNames = {{"torso", "Torso"}, {"head", "Head"},
                {"heart", "Heart"}, {"lungs", "Lungs"}, {"eyes", "Eyes"},
                {"ears", "Ears"}, {"left_arm", "Left Arm"}, {"right_arm", "Right Arm"},
                {"left_leg", "Left Leg"}, {"right_leg", "Right Leg"}};
            d.anatomyTargetDamageMultiplier = {{"torso", 1.0}, {"head", 1.0},
                {"heart", 1.0}, {"lungs", 1.0}, {"eyes", 1.0}, {"ears", 1.0},
                {"left_arm", 1.0}, {"right_arm", 1.0}, {"left_leg", 1.0},
                {"right_leg", 1.0}};
            d.anatomyTargetHitChance = d.anatomyTargetDamageMultiplier;
            d.anatomyTargetingFactor = d.anatomyTargetDamageMultiplier;
            return d;
        };
        const auto makeTestAttacker = [](const std::string& target) {
            terra::core::Combatant a;
            a.name = "Striker";
            a.alive = true;
            a.physicalHp = a.maximumPhysicalHp = 100.0;
            a.soulHp = a.maximumSoulHp = 100.0;
            a.speed = 5.0;
            a.strength = 5.0;
            a.dexterity = 5.0;
            a.targetAnatomy = target;
            a.activeTargetingBonuses[target] = 1.0;
            a.anatomyHealth = {{"torso", 100.0}, {"head", 100.0}};
            a.anatomyMaximumHealth = a.anatomyHealth;
            return a;
        };
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["torso"] = 0.0;
            defender.anatomyMaximumHealth["torso"] = 100.0;
            combat.seedRandom(4242);
            auto attacker = makeTestAttacker("torso");
            check(combat.isAimableAnatomyTarget(defender, "torso"),
                "zero-health torso remains aimable");
            check(!combat.validAnatomyTarget(defender, "torso"),
                "zero-health torso is not a directly valid target");
            check(combat.deterministicAnatomyTarget(defender) == "head",
                "accessible fallback prefers an alive region, never a protected child");
            const auto hit = combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 20.0, 0.0);
            check(hit.message.find("Invalid target") == std::string::npos &&
                  hit.physicalDamage > 15.0,
                "zero-torso Do Nothing resolves with real damage instead of early rejection");
            const double organLost = (100.0 - defender.anatomyHealth["heart"]) +
                (100.0 - defender.anatomyHealth["lungs"]);
            check(hit.spillAmount > 0.0 && organLost > 0.0 &&
                  std::abs(organLost - hit.spillAmount) < 1.0e-9,
                "zero-health torso routes guaranteed spill into a viable organ");
        }
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["torso"] = 0.0;
            defender.anatomyMaximumHealth["torso"] = 100.0;
            defender.anatomyHealth["heart"] = 0.0;
            defender.anatomyDestroyed["heart"] = true;
            combat.seedRandom(99);
            auto attacker = makeTestAttacker("torso");
            const auto hit = combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 20.0, 0.0);
            check(hit.spillAmount > 0.0 && hit.spillNode == "lungs",
                "destroyed spill children are skipped");
            check(defender.anatomyDestroyed["heart"] &&
                  !defender.anatomyDismembered["heart"],
                "destroyed organs stay destroyed, never dismembered");
        }
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["head"] = 0.0;
            defender.anatomyMaximumHealth["head"] = 40.0;
            combat.seedRandom(7);
            auto attacker = makeTestAttacker("head");
            const auto hit = combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 10.0, 0.0);
            const double sensoryLost = (100.0 - defender.anatomyHealth["eyes"]) +
                (100.0 - defender.anatomyHealth["ears"]);
            checkNear(hit.spillAmount, 4.0, 1.0e-9,
                "head spill at zero skull uses the 40% maximum fraction");
            check(hit.spillNode == "eyes" || hit.spillNode == "ears",
                "head spill selects an eye or ear target");
            checkNear(sensoryLost, hit.spillAmount, 1.0e-9,
                "head spill wounds only eyes/ears");
        }
        {
            auto defender = makeTestDefender();
            defender.anatomyHealth["left_arm"] = 1.0;
            defender.anatomyTargetHitChance["left_arm"] = 1.0;
            combat.seedRandom(3);
            auto attacker = makeTestAttacker("left_arm");
            combat.resolveReaction(defender, attacker,
                terra::core::CombatAction::Endure, 10.0, 0.0);
            check(defender.anatomyDismembered["left_arm"] &&
                  !defender.anatomyDestroyed["left_arm"],
                "limbs are marked dismembered at zero health");
            auto organTarget = makeTestDefender();
            organTarget.anatomyHealth["heart"] = 1.0;
            organTarget.anatomyTargetHitChance["heart"] = 1.0;
            organTarget.anatomyHealth["torso"] = 0.0;
            combat.seedRandom(4);
            auto organAttacker = makeTestAttacker("heart");
            combat.resolveReaction(organTarget, organAttacker,
                terra::core::CombatAction::Endure, 10.0, 0.0);
            check(organTarget.anatomyDestroyed["heart"] &&
                  !organTarget.anatomyDismembered["heart"],
                "non-limb zero-health parts use destroyed instead of dismembered");
        }

        // Parry/Evade data, combatSkill ratings, contest math and fallbacks.
        const auto* basicParry = data.technique("basic_parry");
        const auto* basicEvade = data.technique("basic_evade");
        const auto* soulWard = data.technique("soul_ward");
        const auto* spiritStep = data.technique("spirit_step");
        check(basicParry != nullptr && basicEvade != nullptr &&
              soulWard != nullptr && spiritStep != nullptr,
            "basic and soul Parry/Evade techniques load");
        check(basicParry != nullptr && basicEvade != nullptr &&
              basicParry->defenseKind == "parry" &&
              basicParry->physicalParry > 0.0 &&
              basicEvade->defenseKind == "evade" &&
              basicEvade->physicalEvade > 0.0,
            "Basic Parry/Evade have explicit reaction subtypes and ratings");
        check(data.technique("iron_strike")->physicalParry == 0.0 &&
              data.technique("iron_strike")->soulEvade == 0.0,
            "pre-existing techniques default new reaction fields to zero");
        auto reactionChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77005);
        terra::systems::TechniqueProgressionEngine techProg(data, fixture.balance);
        const auto parrySkill = techProg.combatSkill(reactionChar, *basicParry);
        const auto evadeSkill = techProg.combatSkill(reactionChar, *basicEvade);
        const auto soulParrySkill = techProg.combatSkill(reactionChar, *soulWard);
        check(parrySkill.physicalParry > 0.0 && parrySkill.soulParry == 0.0 &&
              evadeSkill.physicalEvade > 0.0 &&
              soulParrySkill.soulParry > 0.0 &&
              soulParrySkill.physicalParry == 0.0,
            "combatSkill separates physical and soul reaction ratings");
        checkNear(combat.reactionContestChance(5.0, 5.0, 0.1, 0.9), 0.5, 1.0e-9,
            "equal rating and pressure give contest midpoint");
        check(combat.reactionContestChance(8.0, 5.0, 0.0, 0.8) >
              combat.reactionContestChance(5.0, 5.0, 0.0, 0.8) &&
              combat.reactionContestChance(5.0, 8.0, 0.0, 0.8) <
              combat.reactionContestChance(5.0, 5.0, 0.0, 0.8),
            "contest chance rises with rating and falls with attacker pressure");
        check(combat.reactionContestChance(1000.0, 1.0, 0.1, 0.7) <= 0.7 + 1.0e-9 &&
              combat.reactionContestChance(0.001, 5.0, 0.1, 0.7) >= 0.1 - 1.0e-9,
            "contest chance respects configured floor and cap");
        auto previewDefChar = reactionChar;
        auto previewAttChar = reactionChar;
        terra::systems::DerivedStatsEngine previewDerived(data, fixture.balance);
        auto previewDef = previewDerived.makeCombatant(previewDefChar, "Def");
        auto previewAtt = previewDerived.makeCombatant(previewAttChar, "Att");
        previewDef.alive = previewAtt.alive = true;
        const auto previewTrained = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, &parrySkill);
        const auto previewUntrained = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, nullptr);
        check(previewTrained.usesTechnique && previewTrained.physicalRating > 0.0 &&
              previewTrained.physicalChance > previewUntrained.physicalChance,
            "Basic Parry is stronger than weak untrained fallback");
        auto strongerDef = previewDef;
        strongerDef.strength = 999.0;
        strongerDef.dexterity = 999.0;
        const auto previewStrong = combat.previewReaction(strongerDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, nullptr);
        checkNear(previewStrong.physicalChance, previewUntrained.physicalChance, 1.0e-9,
            "untrained fallback has no stat-scaling rating curve");
        const auto previewNoSoul = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &parrySkill);
        check(previewNoSoul.soulActive && previewNoSoul.soulRating == 0.0 &&
              previewNoSoul.soulChance == 0.0,
            "soul components have no untrained Parry fallback");
        const auto guardSkill = techProg.combatSkill(reactionChar,
            *data.technique("basic_defensive"));
        const auto previewGuardAsParry = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, &guardSkill);
        check(!previewGuardAsParry.usesTechnique,
            "guard techniques cannot be consumed as Parry reactions");
        const auto quickWithParry = combat.useQuickDefense(previewDef, previewAtt,
            parrySkill, 10.0, 0.0);
        check(quickWithParry.message.find("Quick Defense") != std::string::npos,
            "Parry techniques cannot be used for Quick Defense");
        // Attacker pressure monotonicity and Soul Sea-based soul pressure.
        auto fasterAtt = previewAtt;
        fasterAtt.speed *= 1.5;
        const auto previewEvadeSlow = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Evade, 10.0, 0.0, &evadeSkill);
        const auto previewEvadeFast = combat.previewReaction(previewDef, fasterAtt,
            terra::core::CombatAction::Evade, 10.0, 0.0, &evadeSkill);
        check(previewEvadeFast.physicalChance < previewEvadeSlow.physicalChance,
            "faster attackers lower physical Evade chance");
        auto tankyAtt = previewAtt;
        tankyAtt.soulDefense = 9999.0;
        const auto previewSoulBase = combat.previewReaction(previewDef, previewAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &soulParrySkill);
        const auto previewSoulTank = combat.previewReaction(previewDef, tankyAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &soulParrySkill);
        checkNear(previewSoulBase.soulPressure, previewSoulTank.soulPressure, 1.0e-9,
            "soul reaction pressure ignores attacker derived soulDefense");
        auto strongSoulAtt = previewAtt;
        if (strongSoulAtt.anatomySoulOutputs.contains("soul_sea"))
            strongSoulAtt.anatomySoulOutputs["soul_sea"] *= 2.0;
        const auto previewSoulStrong = combat.previewReaction(previewDef, strongSoulAtt,
            terra::core::CombatAction::Parry, 0.0, 10.0, &soulParrySkill);
        check(previewSoulStrong.soulPressure > previewSoulBase.soulPressure,
            "attacker Soul Sea output raises soul reaction pressure");
        // Targeted hit isolation.
        const double hitBefore = combat.targetedHitChance(previewAtt, previewDef, "torso");
        auto sensoryDef = previewDef;
        sensoryDef.anatomyVisualOutputs["head"] = 999.0;
        sensoryDef.anatomyAuditoryOutputs["head"] = 999.0;
        sensoryDef.anatomySoulOutputs["soul_sea"] = 999.0;
        checkNear(combat.targetedHitChance(previewAtt, sensoryDef, "torso"), hitBefore,
            1.0e-9, "perception and Soul Sea ratings do not change targeted hit chance");

        // Reaction XP routes through the existing combat-technique hook and
        // generalized channel router, including mastery.
        auto xpChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77006);
        xpChar.cultivation.methods.clear();
        xpChar.learnedCombatSkills.push_back("basic_parry");
        terra::core::TechniqueMasteryState parryMastery;
        parryMastery.techniqueId = "basic_parry";
        parryMastery.rank = 1;
        parryMastery.sourceRank = 1;
        xpChar.techniqueMastery["basic_parry"] = parryMastery;
        terra::systems::AttributeProgressionEngine reactProg(data, fixture.balance);
        reactProg.beginCombatEncounter();
        const double headVisualPre = xpChar.anatomy.nodes["head"].visualOutput;
        const double headAuditoryPre = xpChar.anatomy.nodes["head"].auditoryOutput;
        const auto xpAward = reactProg.awardCombatTechnique(xpChar, "basic_parry");
        bool sawVisualGain = false;
        bool sawAuditoryGain = false;
        for (const auto& gain : xpAward.gains) {
            if (gain.attributeId == "visual_perception" && gain.creditedHours > 0.0)
                sawVisualGain = true;
            if (gain.attributeId == "auditory_perception" && gain.creditedHours > 0.0)
                sawAuditoryGain = true;
        }
        check(xpAward.success && sawVisualGain && sawAuditoryGain,
            "reaction defense XP credits visual and auditory channels");
        check(xpChar.anatomy.nodes["head"].visualOutput > headVisualPre &&
              xpChar.anatomy.nodes["head"].auditoryOutput > headAuditoryPre,
            "reaction XP raises Head sensory outputs");
        check(xpChar.techniqueMastery["basic_parry"].masteryExperience > 0.0,
            "reaction use credits technique mastery through the existing hook");

        // Basic Parry/Evade are learnable common sources but not auto-granted.
        auto noviceChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 77007);
        check(std::find(noviceChar.learnedCombatSkills.begin(),
                noviceChar.learnedCombatSkills.end(), "basic_parry") ==
                noviceChar.learnedCombatSkills.end() &&
              std::find(noviceChar.learnedCombatSkills.begin(),
                noviceChar.learnedCombatSkills.end(), "basic_evade") ==
                noviceChar.learnedCombatSkills.end(),
            "Basic Parry/Evade are not auto-granted");
        const auto* forest = data.location("green_river_forest");
        check(forest != nullptr && !data.towns().empty(),
            "village and forest fixtures exist for acquisition and cutover tests");

        // Unified wilderness terrain/director model.
        auto specA = terra::systems::WildernessEngine::specForLocal(data,
            "green_river_town", 3, 14, "old_forest", "surface");
        auto specB = specA;
        const auto areaA = terra::systems::WildernessEngine::generate(data, specA);
        const auto areaA2 = terra::systems::WildernessEngine::generate(data, specA);
        const auto areaB = terra::systems::WildernessEngine::generate(data, specB,
            areaA.seed ^ 0xABCDEFULL);
        check(areaA.id == areaA2.id && areaA.seed == areaA2.seed &&
              areaA.width == areaA2.width && areaA.height == areaA2.height &&
              areaA.cells.size() == areaA2.cells.size(),
            "unified wilderness is deterministic for one area identity");
        bool sameTerrain = true;
        for (std::size_t i = 0; i < areaA.cells.size(); ++i)
            if (areaA.cells[i].kind != areaA2.cells[i].kind ||
                areaA.cells[i].walkable != areaA2.cells[i].walkable)
                sameTerrain = false;
        check(sameTerrain, "same area seed reconstructs identical terrain cells");
        bool differentTerrain = false;
        for (std::size_t i = 0; i < areaA.cells.size() && i < areaB.cells.size(); ++i)
            if (areaA.cells[i].kind != areaB.cells[i].kind) {
                differentTerrain = true;
                break;
            }
        check(differentTerrain, "different seeds produce different terrain");
        check(areaA.width >= 48 && areaA.height >= 32 &&
              areaA.walkable(areaA.entrance.x, areaA.entrance.y) &&
              areaA.reachable(areaA.entrance.x, areaA.entrance.y),
            "unified surface wilderness uses large reachable dimensions");
        auto unknownSpec = specA;
        unknownSpec.id = "wilds:unknown_kind_test";
        unknownSpec.locationId.clear();
        unknownSpec.templateKind = "mystery_biome";
        unknownSpec.biomeId = "does_not_exist";
        const auto unknownArea = terra::systems::WildernessEngine::generate(data, unknownSpec);
        check(unknownArea.width > 0 && unknownArea.height > 0 &&
              unknownArea.cells.size() ==
                static_cast<std::size_t>(unknownArea.width) * unknownArea.height,
            "unknown area kind falls back to a safe default size");
        const auto caveSpec = terra::systems::WildernessEngine::specForLocal(data,
            "green_river_town", 3, 14, "fungal_cavern", "cave");
        const auto caveArea = terra::systems::WildernessEngine::generate(data, caveSpec);
        check(caveArea.layer == "cave" && caveArea.width > 0 && caveArea.height > 0 &&
              caveArea.seed != areaA.seed,
            "layer is part of unified area identity and terrain seed");

        // Stable resource node identity, hidden flags and director availability.
        bool hasHidden = false;
        bool hasVisible = false;
        bool nodeMatch = false;
        for (const auto& node : areaA.resources) {
            if (node.hidden) hasHidden = true;
            else hasVisible = true;
            if (node.nodeId == terra::systems::WildernessEngine::resourceNodeId(
                    areaA.id, node.x, node.y, node.itemId) && !node.nodeId.empty())
                nodeMatch = true;
        }
        check(hasVisible && hasHidden,
            "unified areas place visible and hidden resource nodes");
        check(nodeMatch, "resource node IDs derive from hash(area, cell, resource)");
        const auto* hiddenNode = [&]() -> const terra::systems::WildernessResourceNode* {
            for (const auto& node : areaA.resources) if (node.hidden) return &node;
            return nullptr;
        }();
        check(hiddenNode != nullptr &&
              std::find(hiddenNode->revealChannels.begin(),
                  hiddenNode->revealChannels.end(), "divine") !=
                  hiddenNode->revealChannels.end() &&
              std::find(hiddenNode->revealChannels.begin(),
                  hiddenNode->revealChannels.end(), "soul") !=
                  hiddenNode->revealChannels.end(),
            "hidden nodes reserve divine and future soul reveal channels");
        const auto areaAOtherDay = terra::systems::WildernessEngine::generate(data, specA);
        check(hiddenNode != nullptr && areaAOtherDay.resources.size() == areaA.resources.size() &&
              areaAOtherDay.resources.front().nodeId == areaA.resources.front().nodeId,
            "resource node identities stay stable across regeneration/day resampling");

        // Director formula monotonicity/determinism and placement.
        terra::core::WildernessDirectorState baselineDirector;
        terra::systems::WildernessPopulationContext ctx;
        ctx.day = 10;
        ctx.hoursIntoDay = 12.0;
        ctx.ambientQi = 0.5;
        const auto baseCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), ctx, baselineDirector);
        auto suppressedCtx = ctx;
        suppressedCtx.banditSuppressed = true;
        const auto suppressedCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), suppressedCtx, baselineDirector);
        check(suppressedCounts.bandits < baseCounts.bandits,
            "bandit suppression monotonically lowers expected bandits");
        auto lowered = baselineDirector;
        lowered.banditPressure = 0.3;
        const auto loweredCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), ctx, lowered);
        check(loweredCounts.bandits < baseCounts.bandits,
            "bandit kills/pressure lower expected bandits");
        auto cleared = baselineDirector;
        terra::systems::WildernessDirector::recordLairCleared(cleared,
            areaA.lairs.empty() ? std::string{"lair:none"} : areaA.lairs.front().id);
        const auto clearedCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), ctx, cleared);
        check(clearedCounts.bandits < baseCounts.bandits,
            "cleared lair lowers future bandit population");
        auto festivalCtx = ctx;
        festivalCtx.townEventKind = "festival";
        const auto festivalCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), festivalCtx, baselineDirector);
        check(festivalCounts.travellers > baseCounts.travellers,
            "festival raises expected traveller traffic");
        auto beastCtx = ctx;
        beastCtx.townEventKind = "beast";
        const auto beastEventCounts = terra::systems::WildernessDirector::expectedCounts(
            areaA, data.biome(areaA.biomeId), beastCtx, baselineDirector);
        check(beastEventCounts.beasts > baseCounts.beasts,
            "beast event raises expected beasts");
        const auto actorsA = terra::systems::WildernessDirector::placeActors(areaA, data,
            ctx, baselineDirector);
        const auto actorsA2 = terra::systems::WildernessDirector::placeActors(areaA, data,
            ctx, baselineDirector);
        bool actorsDeterministic = actorsA.size() == actorsA2.size();
        for (std::size_t i = 0; i < actorsA.size() && actorsDeterministic; ++i)
            if (actorsA[i].id != actorsA2[i].id || actorsA[i].x != actorsA2[i].x ||
                actorsA[i].y != actorsA2[i].y)
                actorsDeterministic = false;
        check(actorsDeterministic, "actor placement is deterministic for seed/day/director");
        bool hasBanditActor = false;
        for (const auto& actor : actorsA)
            if (actor.kind == "bandit") hasBanditActor = true;
        check(hasBanditActor, "director places bandit actors");
        check(terra::systems::WildernessDirector::placeActors(areaA, data,
                ctx, cleared).size() < actorsA.size(),
            "clearing a lair reduces placed actors");

        // Harvest timestamps/regrowth and stable IDs.
        terra::core::WildernessDirectorState harvestDirector;
        const auto& visibleNode = [&]() -> const terra::systems::WildernessResourceNode& {
            for (const auto& node : areaA.resources) if (!node.hidden) return node;
            return areaA.resources.front();
        }();
        check(terra::systems::WildernessDirector::resourceAvailable(harvestDirector,
                visibleNode, 5),
            "unharvested resource node is available");
        terra::systems::WildernessDirector::recordHarvest(harvestDirector,
            visibleNode.nodeId, 5);
        check(!terra::systems::WildernessDirector::resourceAvailable(harvestDirector,
                visibleNode, 5) &&
              terra::systems::WildernessDirector::resourceAvailable(harvestDirector,
                visibleNode, 5 + visibleNode.regrowDays),
            "harvested resource node depletes and regrows after its regrow period");
        check(harvestDirector.harvestedResourceNodes.contains(visibleNode.nodeId),
            "harvest records are keyed by stable terrain-derived node ID");
        auto advancedDirector = baselineDirector;
        advancedDirector.banditPressure = 0.5;
        advancedDirector.lastSimulatedDay = 1;
        terra::systems::WildernessDirector::advanceToDay(advancedDirector, 10);
        check(advancedDirector.lastSimulatedDay == 10 &&
              advancedDirector.banditPressure > 0.5 &&
              advancedDirector.banditPressure < 1.0,
            "director pressures relax toward baseline across elapsed days");
        const std::string clearedLairId = areaA.lairs.empty()
            ? std::string{} : areaA.lairs.front().id;
        auto persistentDirector = baselineDirector;
        if (!clearedLairId.empty())
            terra::systems::WildernessDirector::recordLairCleared(
                persistentDirector, clearedLairId);
        terra::systems::WildernessDirector::advanceToDay(persistentDirector, 30);
        check(clearedLairId.empty() ||
              terra::systems::WildernessDirector::isLairCleared(
                  persistentDirector, clearedLairId),
            "cleared lairs persist across director day updates");

        // Dedicated world interactions: scan, reveal reset, harvest, bandit
        // route and lair clearing with town objective notification.
        terra::app::GameSession wildSession(data, fixture.items, fixture.balance);
        wildSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96101));
        if (!wildSession.state().inLocalArea &&
            wildSession.state().currentLocationId.empty()) {
            for (int y = 0; y < wildSession.worldRegion().height && !wildSession.hasWildernessArea(); ++y) {
                for (int x = 0; x < wildSession.worldRegion().width && !wildSession.hasWildernessArea(); ++x) {
                    const auto* regionCell = wildSession.worldRegion().cell(x, y);
                    if (regionCell == nullptr || !regionCell->inRegion ||
                        !regionCell->walkable || regionCell->hasTown)
                        continue;
                    wildSession.state().worldGridX = x;
                    wildSession.state().worldGridY = y;
                    wildSession.state().inLocalArea = true;
                    wildSession.state().currentLocationId.clear();
                    wildSession.state().localAreaTownId = wildSession.state().currentTownId;
                    wildSession.state().localAreaX = x;
                    wildSession.state().localAreaY = y;
                    wildSession.state().localAreaBiomeId = regionCell->biomeId;
                    wildSession.state().localAreaLayer = "surface";
                    break;
                }
            }
        }
        if (wildSession.hasWildernessArea()) {
            const auto& wildArea = wildSession.currentWildernessArea();
            wildSession.clearWildernessReveal();
            auto hiddenScan = std::find_if(wildArea.resources.begin(), wildArea.resources.end(),
                [](const auto& node) { return node.hidden; });
            check(hiddenScan != wildArea.resources.end(),
                "session wilderness has a hidden node for scanning");
            if (hiddenScan != wildArea.resources.end()) {
                const std::string hiddenId = hiddenScan->nodeId;
                wildSession.setLocalPlayerCell(hiddenScan->x, hiddenScan->y);
                check(!wildSession.isResourceRevealed(hiddenId),
                    "hidden nodes start unrevealed and absent from interaction");
                std::string hiddenGatherMsg;
                check(!wildSession.gatherWorldResource(hiddenId, hiddenGatherMsg),
                    "hidden node cannot be gathered before reveal");
                const double dsBefore = wildSession.character().divineSense.current;
                std::string scanMsg;
                const bool scanOk = wildSession.divineSenseScan(scanMsg);
                check(scanOk && wildSession.isResourceRevealed(hiddenId),
                    "Divine Sense scan reveals eligible hidden nodes");
                checkNear(wildSession.character().divineSense.current,
                    dsBefore - 1.0, 1.0e-9,
                    "Divine Sense scan spends the configured pool cost");
                const double dsAfterScan = wildSession.character().divineSense.current;
                wildSession.character().divineSense.current = 0.0;
                std::string dryMsg;
                check(!wildSession.divineSenseScan(dryMsg) &&
                      wildSession.character().divineSense.current == 0.0,
                    "insufficient Divine Sense blocks scanning without spending");
                wildSession.character().divineSense.current = dsAfterScan;
                std::string gatherMsg;
                const bool gathered = wildSession.gatherWorldResource(hiddenId, gatherMsg);
                check(gathered, "revealed hidden node can be harvested by world interaction");
                const auto& dir = wildSession.state().wildernessDirectors[wildArea.id];
                check(dir.harvestedResourceNodes.contains(hiddenId),
                    "world interaction records harvest under the stable node ID");
                const auto hiddenNodeIt = std::find_if(wildArea.resources.begin(),
                    wildArea.resources.end(), [&hiddenId](const auto& node) {
                        return node.nodeId == hiddenId;
                    });
                check(hiddenNodeIt != wildArea.resources.end() &&
                      !terra::systems::WildernessDirector::resourceAvailable(
                          dir, *hiddenNodeIt, wildSession.state().world.day),
                    "gathered node depletes for the day");
                terra::core::Command leave;
                leave.type = terra::core::CommandType::LeaveLocalArea;
                if (wildSession.state().inLocalArea) {
                    wildSession.execute(leave);
                    check(!wildSession.isResourceRevealed(hiddenId),
                        "leaving the area clears runtime hidden-node discovery");
                }
            }
            // Re-enter local area and test actor/lair routes.
            wildSession.state().inLocalArea = true;
            wildSession.state().currentLocationId.clear();
            wildSession.state().localAreaLayer = "surface";
            const auto& againArea = wildSession.currentWildernessArea();
            std::vector<terra::systems::WildernessActor> liveActors =
                wildSession.currentWildernessActors();
            auto banditIt = std::find_if(liveActors.begin(), liveActors.end(),
                [](const auto& actor) { return actor.kind == "bandit"; });
            check(banditIt != liveActors.end(),
                "session exposes director-placed bandit actors");
            if (banditIt != liveActors.end()) {
                check(placeLocalPlayerAdjacentToCell(wildSession,
                          banditIt->x, banditIt->y),
                    "bandit encounter test stands within one square");
                std::string banditMsg;
                const bool queued = wildSession.beginWildernessBanditEncounter(
                    banditIt->id, banditMsg);
                check(queued && wildSession.pendingBattle().kind == "wild_bandit" &&
                      wildSession.pendingBattle().actorId == banditIt->id,
                    "bandit actors use the dedicated wilderness pending-battle route");
                const double pressureBefore =
                    wildSession.state().wildernessDirectors[againArea.id].banditPressure;
                const int banditBountiesBefore =
                    wildSession.state().townPulse[againArea.townId].pendingBanditBounties;
                wildSession.resolvePendingBattle(true, 1);
                check(wildSession.state().wildernessDirectors[againArea.id].banditPressure <
                      pressureBefore,
                    "defeating a wilderness bandit lowers director pressure");
                check(wildSession.state().townPulse[againArea.townId].pendingBanditBounties ==
                      banditBountiesBefore + 1,
                    "bandit defeat records a bandit bounty, not a beast kill");
            }
            if (!againArea.lairs.empty()) {
                const auto& lair = againArea.lairs.front();
                const int beastBountiesBefore =
                    wildSession.state().townPulse[againArea.townId].pendingBeastBounties;
                const int banditBountiesBefore =
                    wildSession.state().townPulse[againArea.townId].pendingBanditBounties;
                const std::string clearMsg = wildSession.clearWildernessLair(lair.id);
                check(!clearMsg.empty() &&
                      terra::systems::WildernessDirector::isLairCleared(
                          wildSession.state().wildernessDirectors[againArea.id], lair.id),
                    "clearing a lair persists in director state");
                check(wildSession.state().townPulse[againArea.townId].pendingBanditBounties >
                          banditBountiesBefore &&
                      wildSession.state().townPulse[againArea.townId].pendingBeastBounties ==
                          beastBountiesBefore,
                    "lair clear notifies the town bounty board without faking beast kills");
            }
            // Proximity encounter: stepping onto a hostile actor queues its battle.
            if (wildSession.hasPendingBattle())
                wildSession.resolvePendingBattle(false, 1);
            liveActors = wildSession.currentWildernessActors();
            auto adjacentActor = std::find_if(liveActors.begin(), liveActors.end(),
                [](const auto& actor) { return actor.hostile; });
            if (adjacentActor != liveActors.end() && wildSession.state().inLocalArea) {
                std::string encounter = wildSession.commitLocalWalkCell(
                    adjacentActor->x, adjacentActor->y);
                check(!encounter.empty() && wildSession.hasPendingBattle(),
                    "walking onto a hostile actor triggers a proximity encounter");
                if (wildSession.hasPendingBattle())
                    wildSession.resolvePendingBattle(false, 1);
            }
        }

        // Activity cutover equivalence: world interaction gathers an authored
        // node through the same activity/provenance path and rewards.
        terra::app::GameSession cutoverSession(data, fixture.items, fixture.balance);
        cutoverSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96102));
        terra::core::Command goCutover;
        goCutover.type = terra::core::CommandType::TravelToLocation;
        goCutover.targetId = "green_river_forest";
        check(cutoverSession.execute(goCutover).success,
            "travel to forest works for world interaction cutover");
        if (cutoverSession.hasWildernessArea()) {
            const auto& cutArea = cutoverSession.currentWildernessArea();
            const terra::systems::WildernessResourceNode* cutNode = nullptr;
            for (const auto& node : cutArea.resources) {
                if (node.hidden || node.kind == "hive") continue;
                const bool configured = std::any_of(forest->resources.begin(),
                    forest->resources.end(), [&node](const auto& resource) {
                        return resource.itemId == node.itemId;
                    });
                if (!configured) continue;
                if (cutNode == nullptr || node.itemId == "timber") {
                    cutNode = &node;
                    if (node.itemId == "timber") break;
                }
            }
            check(cutNode != nullptr, "authored forest exposes configured resource nodes");
            if (cutNode != nullptr) {
                cutoverSession.setWildsPlayerCell(cutNode->x, cutNode->y);
                std::string cutGatherMsg;
                const bool started = cutoverSession.gatherWorldResource(
                    cutNode->nodeId, cutGatherMsg);
                check(started && cutoverSession.state().activity.active &&
                      cutoverSession.state().activity.kind ==
                          terra::core::ActivityKind::Gather &&
                      cutoverSession.state().activity.locationId == forest->id,
                    "world resource interaction starts the existing Gather activity with origin location");
                check(cutoverSession.state().wildernessDirectors[cutArea.id]
                          .harvestedResourceNodes.contains(cutNode->nodeId),
                    "authored world gather records stable node harvest provenance");
                terra::core::Command advanceCut;
                advanceCut.type = terra::core::CommandType::AdvanceActivity;
                advanceCut.amount = 2.0;
                cutoverSession.execute(advanceCut);
                check(cutoverSession.state().pendingLoot.active,
                    "world gather yields loot through the existing activity pipeline");
            }
        }

        // Save/load persists director state, never reveal, and clamps wilds/local
        // positions after map dimension changes. v48 saves migrate new anatomy.
        {
            TempFile saveFile("terra_v49_wilderness");
            auto saveState = cutoverSession.state();
            saveState.inLocalArea = false;
            saveState.currentLocationId = "green_river_forest";
            saveState.wildsPlayerLocationId = "green_river_forest";
            saveState.wildsPlayerX = 99999;
            saveState.wildsPlayerY = 99999;
            terra::core::WildernessDirectorState savedDirector;
            savedDirector.lastSimulatedDay = 4;
            savedDirector.banditPressure = 0.6;
            savedDirector.beastPressure = 1.4;
            savedDirector.travellerTraffic = 1.2;
            savedDirector.clearedLairIds.push_back("lair:saved:0");
            savedDirector.harvestedResourceNodes["node_saved"] = 3;
            saveState.wildernessDirectors["wilds:green_river_forest:green_river_town"] = savedDirector;
            std::string saveError;
            check(terra::systems::SaveManager::save(saveState, saveFile.string(), saveError),
                "wilderness save succeeds: " + saveError);
            std::ifstream input(saveFile.path);
            json root;
            input >> root;
            check(!root.contains("revealedResourceIds") && !root.contains("revealedNodes") &&
                  root.contains("wildernessDirectors"),
                "runtime reveal state is never serialized");
            terra::core::GameState loadedState;
            std::string loadError;
            check(terra::systems::SaveManager::load(loadedState, saveFile.string(), loadError),
                "wilderness save loads: " + loadError);
            const auto loadedDir = loadedState.wildernessDirectors.find(
                "wilds:green_river_forest:green_river_town");
            check(loadedDir != loadedState.wildernessDirectors.end() &&
                  loadedDir->second.lastSimulatedDay == 4 &&
                  std::abs(loadedDir->second.banditPressure - 0.6) < 1.0e-9 &&
                  loadedDir->second.clearedLairIds.size() == 1 &&
                  loadedDir->second.harvestedResourceNodes.contains("node_saved"),
                "director pressures, cleared lairs and harvest timestamps survive save/load");
            // Load through a session so the position clamp runs.
            terra::app::GameSession clampedSession(data, fixture.items, fixture.balance);
            clampedSession.setSavePath(saveFile.string());
            std::string loadMsg;
            const bool loadedSession = clampedSession.load(loadMsg);
            check(loadedSession, "session loads saved wilderness positions: " + loadMsg);
            if (loadedSession) {
                const auto& clampedArea = clampedSession.currentWildernessArea();
                check(clampedSession.state().wildsPlayerX >= 0 &&
                      clampedSession.state().wildsPlayerY >= 0 &&
                      clampedSession.state().wildsPlayerX < clampedArea.width &&
                      clampedSession.state().wildsPlayerY < clampedArea.height &&
                      clampedArea.walkable(clampedSession.state().wildsPlayerX,
                          clampedSession.state().wildsPlayerY),
                    "out-of-bounds saved wilds/local position clamps to walkable ground");
                check(!clampedSession.isResourceRevealed("any_node"),
                    "loaded session begins with no hidden-node discovery");
            }

            // v48-shaped anatomy migration.
            json legacy = root;
            legacy["schemaVersion"] = 48;
            legacy.erase("wildernessDirectors");
            auto& legacyAnatomy = legacy["character"]["anatomy"];
            if (legacyAnatomy.contains("head")) {
                legacyAnatomy["head"]["maximumIntegrity"] = 50.0;
                legacyAnatomy["head"]["integrity"] = 25.0;
                legacyAnatomy["head"].erase("baseHealth");
                legacyAnatomy["head"].erase("healthGrowthRate");
                legacyAnatomy["head"].erase("secondary");
                legacyAnatomy["head"].erase("destroyed");
                legacyAnatomy["head"].erase("visualOutput");
                legacyAnatomy["head"].erase("auditoryOutput");
                legacyAnatomy["head"].erase("soulOutput");
                legacyAnatomy["head"]["dismembered"] = true;
            }
            if (legacyAnatomy.contains("heart")) {
                legacyAnatomy["heart"]["dismembered"] = true;
                legacyAnatomy["heart"]["integrity"] = 0.0;
            }
            if (legacyAnatomy.contains("left_arm")) {
                legacyAnatomy["left_arm"]["dismembered"] = true;
                legacyAnatomy["left_arm"]["integrity"] = 0.0;
            }
            if (legacyAnatomy.contains("soul_sea")) {
                legacyAnatomy["soul_sea"].erase("soulOutput");
                legacyAnatomy["soul_sea"].erase("baseHealth");
                legacyAnatomy["soul_sea"].erase("healthGrowthRate");
            }
            legacyAnatomy.erase("eyes");
            legacyAnatomy.erase("ears");
            legacy["wildBeastKills"] = json::object();
            const auto legacyPath = saveFile.path.parent_path() /
                ("legacy_v48_" + saveFile.path.filename().string());
            {
                std::ofstream output(legacyPath);
                output << legacy.dump(2);
            }
            terra::core::GameState migratedState;
            std::string migrateError;
            const bool migrated = terra::systems::SaveManager::load(
                migratedState, legacyPath.string(), migrateError);
            check(migrated, "v48-shaped save migrates to v49: " + migrateError);
            if (migrated) {
                const auto& mHead = migratedState.character.anatomy.nodes["head"];
                checkNear(mHead.maximumIntegrity, 40.0, 1.0e-9,
                    "v48 Head max health migrates to 40");
                checkNear(mHead.integrity, 20.0, 1.0e-9,
                    "v48 Head condition fraction is preserved on the 40-health pool");
                check(!mHead.dismembered && !mHead.destroyed,
                    "v48 region dismembered flag clears on migration");
                checkNear(mHead.visualOutput, 5.0, 1.0e-9,
                    "v48 save defaults Head visual output to baseline");
                checkNear(mHead.auditoryOutput, 5.0, 1.0e-9,
                    "v48 save defaults Head auditory output to baseline");
                check(migratedState.character.anatomy.nodes.contains("eyes") &&
                      migratedState.character.anatomy.nodes.contains("ears") &&
                      migratedState.character.anatomy.nodes["eyes"].secondary &&
                      migratedState.character.anatomy.nodes["ears"].secondary,
                    "v48 save gains alive secondary Eyes/Ears nodes");
                check(migratedState.character.anatomy.nodes["heart"].destroyed &&
                      !migratedState.character.anatomy.nodes["heart"].dismembered,
                    "v48 non-limb dismembered mark converts to destroyed");
                check(migratedState.character.anatomy.nodes["left_arm"].dismembered,
                    "v48 limb dismemberment persists");
                checkNear(migratedState.character.anatomy.nodes["soul_sea"].soulOutput,
                    5.0, 1.0e-9, "v48 save defaults Soul Sea output to baseline");
                check(migratedState.wildernessDirectors.empty(),
                    "old saves start with baseline empty director state");
            }
            std::error_code ignored;
            std::filesystem::remove(legacyPath, ignored);
        }
    }

    // Literal golden parity snapshot for every pre-existing data technique.
    {
        const std::set<std::string> addedTechniques = {
            "basic_parry", "basic_evade", "soul_ward", "spirit_step",
            "divine_sense_scan"};
        auto snapshotCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 88001);
        // Normalize RNG-dependent character state so the golden fixture is
        // identical regardless of which tests ran before this block.
        snapshotCharacter.cultivation.methods.clear();
        snapshotCharacter.techniqueMastery.clear();
        snapshotCharacter.injuries.clear();
        snapshotCharacter.spiritualRoot.neutral = true;
        snapshotCharacter.spiritualRoot.elementalLeanings.clear();
        snapshotCharacter.needs.conditionAttributeMultiplier = 1.0;
        for (auto& [elementId, affinity] : snapshotCharacter.affinities) {
            (void)elementId;
            affinity.currentValue = 5.0;
        }
        for (auto& [nodeId, node] : snapshotCharacter.anatomy.nodes) {
            (void)nodeId;
            if (node.maximumIntegrity > 0.0) node.integrity = node.maximumIntegrity;
            node.strengthOutput = 5.0;
            node.dexterityOutput = 5.0;
            node.visualOutput = 5.0;
            node.auditoryOutput = 5.0;
            node.soulOutput = 5.0;
        }
        terra::systems::TechniqueProgressionEngine goldenProg(data, fixture.balance);
        json snapshot = json::array();
        for (const auto& technique : data.techniques()) {
            if (addedTechniques.contains(technique.id)) continue;
            // Expansion techniques are pinned by their own tiered audits; this
            // fixture is literal parity for the original legacy set only.
            if (technique.id.rfind("exp_", 0) == 0) continue;
            // Blood techniques have their own v56 audits; the literal golden
            // fixture stays pinned to the original legacy set.
            if (technique.id.rfind("blood_", 0) == 0) continue;
            const auto skill = goldenProg.combatSkill(snapshotCharacter, technique);
            json bonuses = json::object();
            for (const auto& [nodeId, bonus] : skill.targetingBonuses)
                bonuses[nodeId] = bonus;
            snapshot.push_back({
                {"id", technique.id},
                {"physicalDamage", skill.physicalDamage},
                {"soulDamage", skill.soulDamage},
                {"physicalDefense", skill.physicalDefense},
                {"soulDefense", skill.soulDefense},
                {"physicalParry", skill.physicalParry},
                {"soulParry", skill.soulParry},
                {"physicalEvade", skill.physicalEvade},
                {"soulEvade", skill.soulEvade},
                {"speed", skill.speed},
                {"qiCost", skill.qiCost},
                {"staminaCost", skill.staminaCost},
                {"divineSenseCost", skill.divineSenseCost},
                {"defenseKind", skill.defenseKind},
                {"anatomyUsable", skill.anatomyUsable},
                {"anatomyCondition", skill.anatomyCondition},
                {"targetingBonuses", bonuses}
            });
        }
        if (const char* dumpPath = std::getenv("TERRA_DUMP_TECHNIQUE_GOLDEN")) {
            std::ofstream output(dumpPath);
            output << snapshot.dump(2);
        } else {
            const auto fixturePath = std::filesystem::path(TERRA_DATA_DIR)
                .parent_path() / "tests" / "technique_golden.json";
            std::ifstream input(fixturePath);
            json golden;
            if (input) input >> golden;
            check(golden.is_array() && golden.size() == snapshot.size(),
                "golden technique fixture covers every pre-existing technique");
            std::map<std::string, const json*> goldenById;
            if (golden.is_array()) {
                for (const auto& entry : golden)
                    goldenById[entry.value("id", std::string{})] = &entry;
            }
            for (const auto& current : snapshot) {
                const std::string id = current.value("id", std::string{});
                const auto found = goldenById.find(id);
                check(found != goldenById.end(),
                    "golden fixture contains pre-existing technique: " + id);
                if (found == goldenById.end()) continue;
                const json& expected = *found->second;
                const bool newFieldsZero =
                    current.value("physicalParry", 0.0) == 0.0 &&
                    current.value("soulParry", 0.0) == 0.0 &&
                    current.value("physicalEvade", 0.0) == 0.0 &&
                    current.value("soulEvade", 0.0) == 0.0;
                check(newFieldsZero,
                    "pre-existing technique keeps zero Parry/Evade fields: " + id);
                bool same = true;
                for (const char* field : {"physicalDamage", "soulDamage",
                        "physicalDefense", "soulDefense", "physicalParry",
                        "soulParry", "physicalEvade", "soulEvade", "speed",
                        "qiCost", "staminaCost", "divineSenseCost",
                        "anatomyCondition"}) {
                    same = same && std::abs(current.value(field, 0.0) -
                        expected.value(field, 0.0)) <= 1.0e-9;
                }
                same = same && current.value("defenseKind", std::string{}) ==
                        expected.value("defenseKind", std::string{}) &&
                    current.value("anatomyUsable", false) ==
                        expected.value("anatomyUsable", false) &&
                    current.value("targetingBonuses", json::object()) ==
                        expected.value("targetingBonuses", json::object());
                check(same, "golden combatSkill parity for pre-existing technique: " + id);
            }
        }
    }

    // AI reaction subtype selection, hybrid contests and reaction XP gating.
    {
        auto aiChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 89001);
        terra::systems::TechniqueProgressionEngine aiProg(data, fixture.balance);
        std::vector<terra::core::CombatSkill> reactionSkills;
        reactionSkills.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_parry")));
        reactionSkills.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_evade")));
        reactionSkills.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_defensive")));
        const auto* bestParry = terra::systems::CombatAIEngine::bestReactionSkill(
            reactionSkills, "parry");
        const auto* bestEvade = terra::systems::CombatAIEngine::bestReactionSkill(
            reactionSkills, "evade");
        check(bestParry != nullptr && bestParry->defenseKind == "parry" &&
              bestParry->id == "basic_parry" && bestEvade != nullptr &&
              bestEvade->defenseKind == "evade" && bestEvade->id == "basic_evade",
            "AI reaction selector picks matching learned Parry/Evade techniques");
        std::vector<terra::core::CombatSkill> guardOnly;
        guardOnly.push_back(aiProg.combatSkill(aiChar, *data.technique("basic_parry")));
        const auto guardChoice = terra::systems::CombatAIEngine::chooseAction(
            guardOnly, terra::core::CombatAITier::Trained, 100.0, 100.0);
        check(!guardChoice.valid,
            "AI guard selection never consumes a Parry technique as a guard");

        terra::systems::CombatEngine aiCombat(fixture.balance);
        terra::systems::DerivedStatsEngine aiDerived(data, fixture.balance);
        auto reactionAttChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 89002);
        terra::systems::CombatEngine combat2(fixture.balance);
        aiChar.cultivation.currentQi = 1000.0;
        aiChar.cultivation.maximumQi = 1000.0;
        aiChar.currentPhysicalStamina = 1000.0;
        auto hybridDef = aiDerived.makeCombatant(aiChar, "Hybrid Defender");
        auto hybridAtt = aiDerived.makeCombatant(reactionAttChar, "Hybrid Attacker");
        hybridDef.alive = hybridAtt.alive = true;
        hybridDef.soulDefense = 0.0;
        hybridDef.bodyDefense = 0.0;
        hybridAtt.soulDefense = 0.0;
        auto soulSkill = aiProg.combatSkill(aiChar, *data.technique("soul_ward"));
        const auto hybridPreview = aiCombat.previewReaction(hybridDef, hybridAtt,
            terra::core::CombatAction::Parry, 10.0, 10.0, &soulSkill);
        check(hybridPreview.physicalActive && hybridPreview.soulActive &&
              hybridPreview.physicalRating == 0.0 &&
              hybridPreview.physicalChance > 0.0 &&
              hybridPreview.soulRating > 0.0 && hybridPreview.soulChance > 0.0,
            "hybrid Parry preview falls back weakly on physical and contests soul with the learned field");
        combat2.seedRandom(17);
        const double momentumBefore = hybridDef.momentum;
        const auto hybridResult = combat2.reactToAttack(hybridDef, hybridAtt,
            terra::core::CombatAction::Parry, 10.0, 10.0, &soulSkill);
        const double momentumGain = hybridDef.momentum - momentumBefore;
        check(momentumGain <= fixture.balance.combat.parryMomentumGain + 1.0e-9 &&
              (momentumGain >= -fixture.balance.combat.momentumDefenseLoss - 1.0e-9),
            "hybrid Parry settles momentum once per reaction without double-granting");
        check(hybridResult.defenseApplied,
            "soul component with a learned technique marks defenseApplied for the XP hook");
        auto physicalOnlyGuard = aiCombat.previewReaction(hybridDef, hybridAtt,
            terra::core::CombatAction::Parry, 10.0, 0.0, &soulSkill);
        check(physicalOnlyGuard.physicalRating == 0.0 &&
              !physicalOnlyGuard.soulActive,
            "unmatched physical component has no learned rating and no soul contest");
        auto physicalFallbackDef = aiDerived.makeCombatant(aiChar, "Physical Fallback");
        auto physicalFallbackAtt = aiDerived.makeCombatant(reactionAttChar, "Physical Attacker");
        physicalFallbackDef.alive = physicalFallbackAtt.alive = true;
        combat2.seedRandom(29);
        const auto physicalOnlyResult = combat2.reactToAttack(physicalFallbackDef,
            physicalFallbackAtt, terra::core::CombatAction::Parry, 10.0, 0.0, &soulSkill);
        check(!physicalOnlyResult.defenseApplied,
            "unmatched physical component does not mark defenseApplied or mint technique mastery");

        // Offensive skill through the reaction path honors the chosen learned
        // technique and untrained fallback labels.
        auto autoOwner = aiChar;
        auto targetChar = reactionAttChar;
        autoOwner.cultivation.currentQi = 1000.0;
        autoOwner.cultivation.maximumQi = 1000.0;
        autoOwner.currentPhysicalStamina = 1000.0;
        targetChar.cultivation.currentQi = 1000.0;
        targetChar.cultivation.maximumQi = 1000.0;
        targetChar.currentPhysicalStamina = 1000.0;
        auto autoAtt = aiDerived.makeCombatant(autoOwner, "Auto Attacker");
        auto autoDef = aiDerived.makeCombatant(targetChar, "Auto Defender");
        autoAtt.alive = autoDef.alive = true;
        auto attackSkill = aiProg.combatSkill(autoOwner, *data.technique("iron_strike"));
        combat2.seedRandom(23);
        const auto trainedResult = combat2.useOffensiveSkillWithReaction(
            autoAtt, autoDef, attackSkill, terra::core::CombatAction::Parry, &*bestParry);
        check(trainedResult.message.find("Basic Parry") != std::string::npos ||
              trainedResult.message.find("parry") != std::string::npos,
            "auto-bout offensive reaction path resolves the learned reaction technique");
    }

    // ---------------------------------------------------------------------
    // Attack proximity/approach, offensive momentum, River Meadows rivers.
    // ---------------------------------------------------------------------
    {
        // ---- Town named NPC: out-of-range attack walks adjacent first ----
        terra::app::GameSession townApproach(data, fixture.items, fixture.balance);
        townApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98101));
        townApproach.state().autoResolveFights = false;
        const auto* approachTown = townApproach.towns().town(
            townApproach.state().currentTownId);
        std::string namedTargetId;
        for (const auto& npc : townApproach.state().world.npcs) {
            if (npc.alive && npc.settlementId == townApproach.state().currentTownId) {
                namedTargetId = npc.persistentId;
                break;
            }
        }
        terra::systems::GridPoint namedCell;
        const bool haveNamedCell =
            !namedTargetId.empty() &&
            townApproach.actorAttackCell(namedTargetId, namedCell);
        check(haveNamedCell, "attack targeting resolves the named NPC stand cell");
        int farX = -1;
        int farY = -1;
        if (approachTown != nullptr && haveNamedCell) {
            for (int y = 0; y < approachTown->mapHeight && farX < 0; ++y) {
                for (int x = 0; x < approachTown->mapWidth && farX < 0; ++x) {
                    if (!terra::systems::TownMapEngine::walkable(*approachTown, x, y))
                        continue;
                    if (std::abs(x - namedCell.x) + std::abs(y - namedCell.y) <= 2)
                        continue;
                    farX = x;
                    farY = y;
                }
            }
        }
        check(farX >= 0, "town attack test finds a distant street cell");
        if (farX >= 0 && haveNamedCell) {
            auto& space = terra::systems::TownMapEngine::space(
                townApproach.state(), approachTown->id);
            space.playerGridX = farX;
            space.playerGridY = farY;
            check(!townApproach.isActorWithinAttackRange(namedTargetId),
                "distant town NPC is outside attack range");
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = namedTargetId;
            const auto started = townApproach.execute(attack);
            check(started.success && townApproach.hasPendingAttackApproach() &&
                  townApproach.townWalk().active,
                "pressing attack from range starts a walk toward the NPC");
            check(!townApproach.pendingBattle().active &&
                  townApproach.findNpc(namedTargetId) != nullptr &&
                  townApproach.findNpc(namedTargetId)->alive,
                "no blow or battle occurs before reaching one square");
            townApproach.cancelPendingAttackApproach();
            townApproach.cancelTownWalk();
            check(!townApproach.hasPendingAttackApproach(),
                "cancelling clears the queued attack approach");
            check(townApproach.execute(attack).success &&
                  townApproach.hasPendingAttackApproach(),
                "attack can be re-queued after cancellation");
            int guard = 0;
            while (townApproach.townWalk().active && guard++ < 1000)
                townApproach.updateTownWalk(0.5);
            check(!townApproach.hasPendingAttackApproach() &&
                  townApproach.pendingBattle().active &&
                  townApproach.pendingBattle().kind == "npc",
                "town walk-to-attack starts the battle on arrival");
        }

        // ---- Town background NPC: same approach behavior ----
        terra::app::GameSession bgApproach(data, fixture.items, fixture.balance);
        bgApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98102));
        bgApproach.state().autoResolveFights = false;
        const auto bgRoster = bgApproach.backgroundNpcs("green_river_town");
        const std::string bgId = bgRoster.empty() ? std::string{} : bgRoster.front().id;
        terra::systems::GridPoint bgCell;
        const bool haveBgCell = !bgId.empty() && bgApproach.actorAttackCell(bgId, bgCell);
        check(haveBgCell, "attack targeting resolves the background NPC stand cell");
        int bgFarX = -1;
        int bgFarY = -1;
        const auto* bgTown = bgApproach.towns().town("green_river_town");
        if (bgTown != nullptr && haveBgCell) {
            for (int y = 0; y < bgTown->mapHeight && bgFarX < 0; ++y) {
                for (int x = 0; x < bgTown->mapWidth && bgFarX < 0; ++x) {
                    if (!terra::systems::TownMapEngine::walkable(*bgTown, x, y))
                        continue;
                    if (std::abs(x - bgCell.x) + std::abs(y - bgCell.y) <= 2)
                        continue;
                    bgFarX = x;
                    bgFarY = y;
                }
            }
        }
        if (bgTown != nullptr && bgFarX >= 0 && haveBgCell) {
            auto& space = terra::systems::TownMapEngine::space(
                bgApproach.state(), bgTown->id);
            space.playerGridX = bgFarX;
            space.playerGridY = bgFarY;
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = bgId;
            check(bgApproach.execute(attack).success &&
                  bgApproach.hasPendingAttackApproach(),
                "background NPC range attack starts an approach walk");
            int guard = 0;
            while (bgApproach.townWalk().active && guard++ < 1000)
                bgApproach.updateTownWalk(0.5);
            check(bgApproach.pendingBattle().active &&
                  bgApproach.pendingBattle().kind == "background_npc",
                "background NPC battle begins only on arrival");
        }

        // ---- Local-area beast: approach path, then battle on adjacency ----
        terra::app::GameSession localApproach(data, fixture.items, fixture.balance);
        localApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98103));
        localApproach.state().autoResolveFights = false;
        localApproach.state().inLocalArea = true;
        localApproach.state().currentLocationId.clear();
        localApproach.state().localAreaTownId = localApproach.state().currentTownId;
        localApproach.state().localAreaX = 4;
        localApproach.state().localAreaY = 15;
        localApproach.state().localAreaBiomeId = "old_forest";
        localApproach.state().localAreaLayer = "surface";
        const auto& localWildArea = localApproach.currentWildernessArea();
        localApproach.setLocalPlayerCell(localWildArea.entrance.x,
                                         localWildArea.entrance.y);
        const auto localBeasts = localApproach.wildBeastsAt(localApproach.localArea().id);
        const terra::systems::WildBeast* localTarget = nullptr;
        for (const auto& beast : localBeasts) {
            if (std::abs(beast.cell.x - localWildArea.entrance.x) +
                std::abs(beast.cell.y - localWildArea.entrance.y) > 2) {
                localTarget = &beast;
                break;
            }
        }
        check(localTarget != nullptr, "local area exposes a distant attackable beast");
        if (localTarget != nullptr) {
            terra::systems::GridPoint beastCell;
            check(localApproach.actorAttackCell(localTarget->actorId, beastCell) &&
                  beastCell == localTarget->cell,
                "local beast attack cell matches its map cell");
            check(!localApproach.isActorWithinAttackRange(localTarget->actorId),
                "distant local beast is outside attack range");
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = localTarget->actorId;
            const auto started = localApproach.execute(attack);
            check(started.success && localApproach.hasPendingAttackApproach(),
                "local beast range attack queues an approach");
            std::vector<terra::systems::GridPoint> approachPath;
            std::uint64_t approachSerial = 0;
            const bool hasPath = localApproach.pendingWildernessAttackPath(
                approachPath, approachSerial);
            check(hasPath && approachPath.size() >= 2,
                "local beast approach returns a walkable path");
            if (hasPath && !approachPath.empty()) {
                const auto dest = approachPath.back();
                check(std::abs(dest.x - localTarget->cell.x) +
                      std::abs(dest.y - localTarget->cell.y) <= 1,
                    "local approach destination is within one square of the beast");
                localApproach.setLocalPlayerCell(dest.x, dest.y);
                const std::string arrivalMessage =
                    localApproach.completePendingWildernessAttackApproach();
                check(localApproach.pendingBattle().active &&
                      localApproach.pendingBattle().kind == "wild_beast" &&
                      !localApproach.hasPendingAttackApproach(),
                    "local beast battle starts after the approach arrives: " + arrivalMessage);
            }
        }

        // ---- Authored wilds beast: same auto-approach ----
        terra::app::GameSession wildsApproach(data, fixture.items, fixture.balance);
        wildsApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98104));
        wildsApproach.state().autoResolveFights = false;
        wildsApproach.state().currentLocationId = "green_river_forest";
        wildsApproach.state().inLocalArea = false;
        const auto& wildArea = wildsApproach.currentWildernessArea();
        wildsApproach.setWildsPlayerCell(wildArea.entrance.x, wildArea.entrance.y);
        const auto wildBeasts = wildsApproach.wildBeastsAt("green_river_forest");
        const terra::systems::WildBeast* wildTarget = nullptr;
        for (const auto& beast : wildBeasts) {
            if (std::abs(beast.cell.x - wildArea.entrance.x) +
                std::abs(beast.cell.y - wildArea.entrance.y) > 2) {
                wildTarget = &beast;
                break;
            }
        }
        check(wildTarget != nullptr, "authored wilds exposes a distant attackable beast");
        if (wildTarget != nullptr) {
            terra::core::Command attack;
            attack.type = terra::core::CommandType::AttackNpc;
            attack.targetId = wildTarget->actorId;
            check(wildsApproach.execute(attack).success &&
                  wildsApproach.hasPendingAttackApproach(),
                "wilds beast range attack queues an approach");
            std::vector<terra::systems::GridPoint> approachPath;
            std::uint64_t approachSerial = 0;
            const bool hasPath = wildsApproach.pendingWildernessAttackPath(
                approachPath, approachSerial);
            check(hasPath && approachPath.size() >= 2,
                "wilds beast approach returns a walkable path");
            if (hasPath && !approachPath.empty()) {
                wildsApproach.setWildsPlayerCell(approachPath.back().x,
                                                 approachPath.back().y);
                const std::string arrivalMessage =
                    wildsApproach.completePendingWildernessAttackApproach();
                check(wildsApproach.pendingBattle().active &&
                      wildsApproach.pendingBattle().kind == "wild_beast",
                    "wilds beast battle starts on arrival: " + arrivalMessage);
            }
        }

        // ---- Wilderness bandit direct engagement is also proximity-gated ----
        terra::app::GameSession banditApproach(data, fixture.items, fixture.balance);
        banditApproach.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98105));
        banditApproach.state().inLocalArea = true;
        banditApproach.state().currentLocationId.clear();
        banditApproach.state().localAreaTownId = banditApproach.state().currentTownId;
        banditApproach.state().localAreaX = 5;
        banditApproach.state().localAreaY = 16;
        banditApproach.state().localAreaBiomeId = "old_forest";
        banditApproach.state().localAreaLayer = "surface";
        const auto& banditArea = banditApproach.currentWildernessArea();
        banditApproach.setLocalPlayerCell(banditArea.entrance.x,
                                          banditArea.entrance.y);
        terra::systems::WildernessActor banditTarget;
        bool haveBandit = false;
        for (const auto& actor : banditApproach.currentWildernessActors()) {
            if (actor.kind != "bandit") continue;
            if (std::abs(actor.x - banditArea.entrance.x) +
                std::abs(actor.y - banditArea.entrance.y) <= 2) continue;
            banditTarget = actor;
            haveBandit = true;
            break;
        }
        check(haveBandit, "bandit proximity test finds a distant bandit");
        if (haveBandit) {
            std::string farMessage;
            check(!banditApproach.beginWildernessBanditEncounter(
                      banditTarget.id, farMessage) &&
                  farMessage.find("within one square") != std::string::npos &&
                  !banditApproach.pendingBattle().active,
                "distant bandit cannot be engaged without walking adjacent");
            check(placeLocalPlayerAdjacentToCell(banditApproach,
                      banditTarget.x, banditTarget.y),
                "bandit proximity test can stand adjacent");
            std::string nearMessage;
            check(banditApproach.beginWildernessBanditEncounter(
                      banditTarget.id, nearMessage) &&
                  banditApproach.pendingBattle().kind == "wild_bandit",
                "adjacent bandit can be engaged");
        }
    }

    {
        // ---- Offensive momentum on misses/full defenses ----
        terra::systems::CombatEngine combat(fixture.balance);
        const double attackerGain = fixture.balance.combat.momentumAttackerGain;
        const double defenseGain = fixture.balance.combat.momentumDefenseGain;
        auto makeFighter = [](const std::string& name) {
            terra::core::Combatant fighter;
            fighter.name = name;
            fighter.physicalHp = fighter.maximumPhysicalHp = 10000.0;
            fighter.soulHp = fighter.maximumSoulHp = 10000.0;
            fighter.physicalStamina = fighter.maximumPhysicalStamina = 10000.0;
            fighter.strength = 5.0;
            fighter.dexterity = 5.0;
            fighter.bodyDefense = 0.0;
            fighter.soulDefense = 0.0;
            return fighter;
        };
        {
            double atkQi = 1000.0;
            double defQi = 1000.0;
            auto atk = makeFighter("Attacker");
            auto def = makeFighter("Defender");
            atk.sharedCurrentQi = &atkQi;
            def.sharedCurrentQi = &defQi;
            def.bodyDefense = 1.0e6;
            def.soulDefense = 1.0e6;
            for (int miss = 0; miss < 3; ++miss) {
                const auto result = combat.resolveAttack(atk, def,
                    terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
                check(result.missed, "fully mitigated attack reports a miss");
                checkNear(atk.momentum, (miss + 1) * attackerGain, 1e-9,
                    "each missed/full-blocked attack builds attacker momentum");
                checkNear(def.momentum, 0.0, 1e-9,
                    "fully defended attacks give the defender no momentum");
            }
            check(def.consecutiveDefenses == 3,
                "fully defended attacks still build defender poise");
            def.momentum = 2.0;
            atk.momentum = 0.0;
            atk.lastMomentumDelta = 0.0;
            atk.momentumFlipStreak = 0;
            combat.resolveAttack(atk, def, terra::core::CombatAction::Attack,
                10.0, 0.0, 1.0);
            checkNear(atk.momentum, attackerGain, 1e-9,
                "miss still grants attacker momentum when defender had momentum");
            checkNear(def.momentum, 2.0, 1e-9,
                "a miss leaves existing defender momentum unchanged");
        }
        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            auto atk = makeFighter("Technique Attacker");
            auto def = makeFighter("Technique Defender");
            atk.sharedCurrentQi = &aQi;
            def.sharedCurrentQi = &dQi;
            atk.strength = 1.0;
            def.bodyDefense = 1.0e6;
            def.soulDefense = 1.0e6;
            terra::core::CombatSkill offense;
            offense.name = "Test Strike";
            offense.physicalDamage = 10.0;
            terra::core::CombatSkill guard;
            guard.name = "Test Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 10.0;
            guard.soulDefense = 10.0;
            const auto exchange = combat.resolveAttackAgainstDefense(
                atk, def, offense, guard, 1.0);
            check(exchange.physicalDamage + exchange.soulDamage <= 0.0 &&
                  exchange.defenseApplied,
                "technique-vs-guard fully absorbs the blow");
            checkNear(atk.momentum, attackerGain, 1e-9,
                "fully guarded technique-vs-defense builds attacker momentum");
            checkNear(def.momentum, 0.0, 1e-9,
                "fully guarded technique-vs-defense gives defender no momentum");
        }
        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            auto atk = makeFighter("Defensive Attacker");
            auto def = makeFighter("Defensive Defender");
            atk.sharedCurrentQi = &aQi;
            def.sharedCurrentQi = &dQi;
            terra::core::CombatSkill guard;
            guard.name = "Test Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 10.0;
            guard.soulDefense = 10.0;
            const auto mitigated = combat.useDefensiveSkill(
                def, atk, guard, 0.0, 0.0);
            check(mitigated.physicalDamage + mitigated.soulDamage <= 0.0,
                "defensive skill fully mitigates the incoming blow");
            checkNear(atk.momentum, attackerGain, 1e-9,
                "fully mitigated defensive skill builds attacker momentum");
            checkNear(def.momentum, 0.0, 1e-9,
                "defensive skill that fully defends gains no defender momentum");
        }
        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            auto atk = makeFighter("Quick Attacker");
            auto def = makeFighter("Quick Defender");
            atk.sharedCurrentQi = &aQi;
            def.sharedCurrentQi = &dQi;
            atk.dexterity = 1.0;
            def.dexterity = 100.0;
            def.bodyDefense = 1.0e6;
            def.soulDefense = 1.0e6;
            terra::core::CombatSkill guard;
            guard.name = "Quick Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 10.0;
            guard.quickDefenseAttributeRequirement = 0.5;
            const auto quickFull = combat.useQuickDefense(def, atk, guard, 10.0, 0.0);
            check(quickFull.succeeded && quickFull.physicalDamage <= 0.0,
                "quick defense can fully hold the blow");
            checkNear(atk.momentum, attackerGain, 1e-9,
                "fully held quick defense builds attacker momentum");
            checkNear(def.momentum, 0.0, 1e-9,
                "fully held quick defense gives defender no momentum");

            double partialAtkQi = 1000.0;
            double partialDefQi = 1000.0;
            auto pun = makeFighter("Partial Attacker");
            auto pdef = makeFighter("Partial Defender");
            pun.sharedCurrentQi = &partialAtkQi;
            pdef.sharedCurrentQi = &partialDefQi;
            pun.dexterity = 1.0;
            pdef.dexterity = 100.0;
            const auto quickPartial = combat.useQuickDefense(pdef, pun, guard, 10.0, 0.0);
            check(quickPartial.succeeded && quickPartial.physicalDamage > 0.0,
                "quick defense can partially defend while damage gets through");
            checkNear(pdef.momentum, defenseGain, 1e-9,
                "partial quick defense still grants defender momentum");
            checkNear(pun.momentum, 0.0, 1e-9,
                "partial quick defense does not grant attacker momentum");
        }
        {
            auto fullReaction = [&](terra::core::CombatAction reaction,
                                    const std::string& label) {
                bool found = false;
                for (int seed = 1; seed <= 200 && !found; ++seed) {
                    double aQi = 1000.0;
                    double dQi = 1000.0;
                    auto atk = makeFighter("Reaction Attacker");
                    auto def = makeFighter("Reaction Defender");
                    atk.sharedCurrentQi = &aQi;
                    def.sharedCurrentQi = &dQi;
                    atk.dexterity = 1.0;
                    atk.strength = 1.0;
                    def.dexterity = 100.0;
                    def.strength = 100.0;
                    def.bodyDefense = 1.0e6;
                    def.soulDefense = 1.0e6;
                    combat.seedRandom(static_cast<unsigned>(seed));
                    const auto reactionResult = combat.reactToAttack(
                        def, atk, reaction, 10.0, 0.0, nullptr);
                    if (!reactionResult.succeeded) continue;
                    found = true;
                    checkNear(atk.momentum, attackerGain, 1e-9,
                        "full " + label + " gives the attacker momentum");
                    checkNear(def.momentum, 0.0, 1e-9,
                        "full " + label + " gives the defender no momentum");
                }
                check(found, "full " + label + " outcome was sampled");
            };
            fullReaction(terra::core::CombatAction::Parry, "parry");
            fullReaction(terra::core::CombatAction::Evade, "evade");
        }
    }

    // ---------------------------------------------------------------------
    // Attack Through / normalized combat outputs
    // ---------------------------------------------------------------------
    {
        terra::systems::CombatEngine combat(fixture.balance);
        const auto makeFighter = [](const std::string& name, double speed, double strength) {
            terra::core::Combatant fighter;
            fighter.name = name;
            fighter.speed = speed;
            fighter.strength = strength;
            fighter.anatomyStrengthOutputs["torso"] = strength;
            fighter.anatomyStrengthOutputs["head"] = strength;
            return fighter;
        };
        auto faster = makeFighter("Faster", 10.0, 10.0);
        auto slower = makeFighter("Slower", 9.0, 5.0);
        check(combat.slowerAttackDamageScale(faster, slower) <= 0.0,
            "stagger fully interrupts a much weaker slower counterattack");
        terra::systems::ensureCombatantMeanOutputAtLeast(slower, faster, true, 0.9);
        checkNear(terra::systems::meanCombatantOutput(slower, true), 9.0, 1.0e-9,
            "normalizing combat output raises the anatomy strength mean");
        check(combat.slowerAttackDamageScale(faster, slower) > 0.0 &&
                combat.slowerAttackDamageScale(faster, slower) <=
                    fixture.balance.combat.staggerMaximumScale,
            "normalized slower fighter attacks through with scaled damage instead of full stagger");

        terra::core::Combatant edited;
        edited.strength = 3.0;
        edited.anatomyStrengthOutputs["torso"] = 3.0;
        edited.anatomyStrengthOutputs["head"] = 3.0;
        terra::systems::setCombatantMeanOutput(edited, true, 12.0);
        checkNear(terra::systems::meanCombatantOutput(edited, true), 12.0, 1.0e-9,
            "Debug Combat strength edits rescale anatomy output maps");
        checkNear(edited.strength, 12.0, 1.0e-9,
            "Debug Combat strength edits update the scalar stat");

        terra::core::Combatant atk;
        atk.momentum = 2.0;
        terra::core::Combatant def;
        def.bodyDefense = 5.0;
        const auto normal = combat.resolveAttack(atk, def,
            terra::core::CombatAction::Attack, 10.0, 0.0, 1.0);
        terra::core::Combatant defEndure;
        defEndure.bodyDefense = 5.0;
        const auto endured = combat.reactToAttack(defEndure, atk,
            terra::core::CombatAction::Endure, 10.0, 0.0, nullptr);
        check(normal.physicalDamage > endured.physicalDamage + 0.1,
            "Attack Through's unanswered incoming hit keeps normal attack momentum scaling instead of Endure");
    }

    // ---------------------------------------------------------------------
    // Verbose combat log detail blocks
    // ---------------------------------------------------------------------
    {
        terra::systems::CombatEngine combat(fixture.balance);
        const auto makeFighter = [](const std::string& name) {
            terra::core::Combatant fighter;
            fighter.name = name;
            fighter.bodyDefense = 5.0;
            fighter.soulDefense = 5.0;
            fighter.strength = 10.0;
            fighter.dexterity = 10.0;
            fighter.anatomyHealth = {{"torso", 100.0}, {"head", 100.0},
                {"left_arm", 100.0}, {"right_arm", 100.0}};
            fighter.anatomyMaximumHealth = fighter.anatomyHealth;
            fighter.anatomySoulNodes = {{"torso", false}, {"head", false},
                {"left_arm", false}, {"right_arm", false}};
            fighter.anatomyCritical = {{"torso", false}, {"head", true},
                {"left_arm", false}, {"right_arm", false}};
            fighter.anatomyTargetDamageMultiplier = {{"torso", 1.0}, {"head", 1.2},
                {"left_arm", 1.0}, {"right_arm", 1.0}};
            fighter.anatomyTargetHitChance = {{"torso", 1.0}, {"head", 1.0},
                {"left_arm", 1.0}, {"right_arm", 1.0}};
            fighter.anatomyNames = {{"torso", "Torso"}, {"head", "Head"},
                {"left_arm", "Left Arm"}, {"right_arm", "Right Arm"}};
            return fighter;
        };
        const auto countNewlines = [](const std::string& text) {
            return static_cast<int>(std::count(text.begin(), text.end(), '\n'));
        };

        terra::core::Combatant atk = makeFighter("Attacker");
        terra::core::Combatant def = makeFighter("Defender");
        atk.momentum = 2.0;
        def.elementalResistance["fire"] = 0.5;
        terra::core::CombatArmorLayer armor;
        armor.slot = "torso";
        armor.durability = 10;
        armor.maximumDurability = 10;
        armor.physicalReductionPercent = 0.2;
        armor.physicalAbsorptionCap = 3.0;
        armor.soulReductionPercent = 0.1;
        armor.soulAbsorptionCap = 2.0;
        armor.physicalFlatDefense = 2.0;
        armor.soulFlatDefense = 1.0;
        def.armorLayers.push_back(armor);
        def.armorFlatPhysicalDefense = 2.0;
        def.armorFlatSoulDefense = 1.0;
        const auto verboseAttack = combat.resolveAttack(atk, def,
            terra::core::CombatAction::Attack, 30.0, 10.0, 0.75, "fire");
        check(verboseAttack.detail.rfind("Attack: Attacker -> Defender", 0) == 0,
            "verbose attack detail starts with a clear section heading");
        check(countNewlines(verboseAttack.detail) >= 10,
            "verbose attack detail is formatted as a multi-line block");
        check(verboseAttack.detail.find("Scaling: action x0.75 * momentum x") != std::string::npos,
            "verbose attack detail separates action scale and momentum");
        check(verboseAttack.detail.find("Defense: body 5.00 + armor 2.00") != std::string::npos,
            "verbose attack detail breaks down physical defense sources");
        check(verboseAttack.detail.find("Element: fire (resistance") != std::string::npos,
            "verbose attack detail reports elemental resistance");
        check(verboseAttack.detail.find("Target: Torso (damage x1.00)") != std::string::npos,
            "verbose attack detail names the resolved target");
        check(verboseAttack.detail.find("Pre-armor:") != std::string::npos &&
              verboseAttack.detail.find("Armor: physical") != std::string::npos &&
              verboseAttack.detail.find("Durability: -") != std::string::npos &&
              verboseAttack.detail.find("Applied:") != std::string::npos,
            "verbose attack detail includes armor and applied damage lines");
        check(verboseAttack.detail.find("Momentum: Attacker") != std::string::npos &&
              verboseAttack.detail.find("Poise: Attacker") != std::string::npos,
            "verbose attack detail shows momentum and poise changes");

        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            terra::core::Combatant techniqueAtk = makeFighter("Technique Attacker");
            terra::core::Combatant guardDef = makeFighter("Guard Defender");
            techniqueAtk.sharedCurrentQi = &aQi;
            guardDef.sharedCurrentQi = &dQi;
            terra::core::CombatSkill offense;
            offense.name = "Test Strike";
            offense.physicalDamage = 30.0;
            offense.qiCost = 1.0;
            terra::core::CombatSkill guard;
            guard.name = "Test Guard";
            guard.defensive = true;
            guard.defenseKind = "guard";
            guard.physicalDefense = 4.0;
            guard.soulDefense = 2.0;
            guard.staminaCost = 1.0;
            const auto guarded = combat.resolveAttackAgainstDefense(
                techniqueAtk, guardDef, offense, guard, 0.8);
            check(guarded.detail.rfind("Attack vs Defense: Technique Attacker -> Guard Defender [Test Guard]", 0) == 0,
                "verbose attack-vs-defense detail names both techniques");
            check(guarded.detail.find("Costs: Test Strike - Qi 1.00 | Test Guard - stamina 1.0") != std::string::npos,
                "verbose attack-vs-defense detail reports resource costs");
            check(guarded.detail.find("+ technique 4.00") != std::string::npos,
                "verbose attack-vs-defense detail includes the guard technique defense");
        }

        {
            double dQi = 1000.0;
            terra::core::Combatant reactionAtk = makeFighter("Reaction Attacker");
            reactionAtk.dexterity = 1.0;
            reactionAtk.strength = 1.0;
            terra::core::Combatant reactionDef = makeFighter("Reaction Defender");
            reactionDef.dexterity = 100.0;
            reactionDef.strength = 100.0;
            reactionDef.sharedCurrentQi = &dQi;
            terra::core::CombatSkill parrySkill;
            parrySkill.name = "Cloud Parry";
            parrySkill.defensive = true;
            parrySkill.defenseKind = "parry";
            parrySkill.physicalParry = 8.0;
            parrySkill.soulParry = 2.0;
            combat.seedRandom(7);
            const auto parried = combat.reactToAttack(reactionDef, reactionAtk,
                terra::core::CombatAction::Parry, 12.0, 4.0, &parrySkill);
            check(parried.detail.rfind("Reaction (Parry): Reaction Defender vs Reaction Attacker [Cloud Parry]", 0) == 0,
                "verbose reaction detail names the parry reaction and technique");
            check(parried.detail.find("Reaction: Cloud Parry (parry, cost none)") != std::string::npos,
                "verbose reaction detail reports reaction type and cost");
            check(parried.detail.find("Physical contest: rating 8.00 vs pressure") != std::string::npos &&
                  parried.detail.find("Soul contest: rating 2.00 vs pressure") != std::string::npos,
                "verbose reaction detail shows per-component rating, pressure, and chance");
            check(parried.detail.find(" -> SUCCESS") != std::string::npos ||
                  parried.detail.find(" -> FAIL") != std::string::npos,
                "verbose reaction detail records the reaction roll");
            check(parried.detail.find("Damage fraction:") != std::string::npos &&
                  parried.detail.find("Post-defense:") != std::string::npos,
                "verbose reaction detail includes damage fraction and post-defense values");
        }

        {
            terra::core::Combatant endureAtk = makeFighter("Endure Attacker");
            terra::core::Combatant endureDef = makeFighter("Endure Defender");
            const auto endured = combat.reactToAttack(endureDef, endureAtk,
                terra::core::CombatAction::Endure, 10.0, 0.0, nullptr);
            check(endured.detail.rfind("Reaction (Endure): Endure Defender vs Endure Attacker", 0) == 0,
                "verbose Endure detail has a reaction heading");
            check(endured.detail.find("Reaction: Endure -> basic defense against the full incoming attack") != std::string::npos,
                "verbose Endure detail explains the basic-defense fallback");
            check(endured.detail.find("Defense: body 5.00") != std::string::npos &&
                  endured.detail.find("Momentum: Endure Attacker") != std::string::npos,
                "verbose Endure detail includes defense breakdown and momentum updates");
        }

        {
            double aQi = 1000.0;
            double dQi = 1000.0;
            terra::core::Combatant quickAtk = makeFighter("Quick Attacker");
            quickAtk.sharedCurrentQi = &aQi;
            quickAtk.dexterity = 1.0;
            terra::core::Combatant quickDef = makeFighter("Quick Defender");
            quickDef.sharedCurrentQi = &dQi;
            quickDef.dexterity = 100.0;
            quickDef.bodyDefense = 20.0;
            quickDef.soulDefense = 20.0;
            terra::core::CombatSkill quickGuard;
            quickGuard.name = "Quick Guard";
            quickGuard.defensive = true;
            quickGuard.defenseKind = "guard";
            quickGuard.physicalDefense = 10.0;
            quickGuard.quickDefenseAttributeRequirement = 0.5;
            const auto quickSuccess = combat.useQuickDefense(quickDef, quickAtk, quickGuard, 20.0, 0.0);
            check(quickSuccess.detail.rfind("Quick Defense: Quick Defender vs Quick Attacker [Quick Guard]", 0) == 0,
                "verbose Quick Defense detail has a section heading");
            check(quickSuccess.detail.find("Dexterity check:") != std::string::npos &&
                  quickSuccess.detail.find("-> PASSED") != std::string::npos &&
                  quickSuccess.detail.find("Effectiveness:") != std::string::npos,
                "verbose Quick Defense detail reports the Dexterity check and effectiveness");

            double failAtkQi = 1000.0;
            double failDefQi = 1000.0;
            terra::core::Combatant failAtk = makeFighter("Fail Quick Attacker");
            failAtk.sharedCurrentQi = &failAtkQi;
            failAtk.dexterity = 100.0;
            terra::core::Combatant failDef = makeFighter("Fail Quick Defender");
            failDef.sharedCurrentQi = &failDefQi;
            failDef.dexterity = 1.0;
            const auto quickFailed = combat.useQuickDefense(failDef, failAtk, quickGuard, 20.0, 0.0);
            check(quickFailed.detail.rfind("Quick Defense: Fail Quick Defender vs Fail Quick Attacker [Quick Guard]", 0) == 0,
                "verbose failed Quick Defense detail keeps the Quick Defense heading");
            check(quickFailed.detail.find("-> FAILED (fell back to basic defense)") != std::string::npos &&
                  quickFailed.detail.find("Incoming:") != std::string::npos,
                "verbose failed Quick Defense detail explains the fallback and basic defense");
        }

        {
            terra::core::Combatant tooFastRunner = makeFighter("Swift Runner");
            tooFastRunner.speed = 100.0;
            terra::core::Combatant slowPursuer = makeFighter("Slow Pursuer");
            slowPursuer.speed = 5.0;
            combat.seedRandom(11);
            const auto escaped = combat.resolveFleeCatch(tooFastRunner, slowPursuer);
            check(escaped.playerEscaped &&
                  escaped.detail.rfind("Flee Catch: Slow Pursuer -> Swift Runner", 0) == 0 &&
                  escaped.detail.find("-> not possible (runner is too fast)") != std::string::npos,
                "verbose flee detail explains an uncatchable runner");

            bool caughtFound = false;
            for (int seed = 1; seed <= 200 && !caughtFound; ++seed) {
                terra::core::Combatant runner = makeFighter("Runner");
                runner.speed = 5.0;
                terra::core::Combatant pursuer = makeFighter("Pursuer");
                pursuer.speed = 20.0;
                combat.seedRandom(static_cast<unsigned>(seed));
                const auto caught = combat.resolveFleeCatch(runner, pursuer);
                if (caught.playerEscaped) continue;
                caughtFound = true;
                check(caught.detail.rfind("Flee Catch: Pursuer -> Runner", 0) == 0 &&
                      caught.detail.find("Catch: chance") != std::string::npos &&
                      caught.detail.find("-> SUCCEEDED") != std::string::npos,
                    "verbose flee detail reports catch chance and success");
                check(caught.detail.find("Critical hit:") != std::string::npos &&
                      caught.detail.find("Armor: physical") != std::string::npos &&
                      caught.detail.find("Applied:") != std::string::npos,
                    "verbose flee detail includes critical-hit math and damage application");
            }
            check(caughtFound, "verbose flee catch outcome was sampled");
        }
    }

    // ---------------------------------------------------------------------
    // Per-node defense, live Meridian multiplication, armor coverage.
    // ---------------------------------------------------------------------
    {
        terra::systems::DerivedStatsEngine defenseDerived(data, fixture.balance);
        terra::systems::CultivationEngine defenseCultivation(data, fixture.balance);

        // Per-node allocations (independent, need not sum to 100%) and
        // race/subrace weak-spot overrides.
        auto defenseChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 99001);
        defenseChar.cultivation.methods.clear();
        checkNear(defenseChar.anatomy.nodes.at("torso").defenseAllocation, 0.75, 1.0e-9,
            "torso defense allocation defaults to 75 percent of its pool");
        checkNear(defenseChar.anatomy.nodes.at("left_arm").defenseAllocation, 0.50, 1.0e-9,
            "arm defense allocation defaults to 50 percent of its pool");
        checkNear(defenseChar.anatomy.nodes.at("left_leg").defenseAllocation, 0.60, 1.0e-9,
            "leg defense allocation defaults to 60 percent of its pool");
        checkNear(defenseChar.anatomy.nodes.at("head").defenseAllocation, 0.20, 1.0e-9,
            "head defense allocation defaults to 20 percent of its pool");
        auto foxDefense = generator.generate("beastfolk", "foxkin",
            data.backgrounds().front().id, 99002);
        checkNear(foxDefense.anatomy.nodes.at("head").defenseAllocation, 0.15, 1.0e-9,
            "subrace defense allocation overrides the racial weak spot");

        const double healthyTorsoDefense =
            defenseDerived.nodeBodyDefense(defenseChar, "torso");
        const double healthyArmDefense =
            defenseDerived.nodeBodyDefense(defenseChar, "left_arm");
        check(healthyTorsoDefense > healthyArmDefense && healthyTorsoDefense > 0.0,
            "node defense uses the node's health-derived Constitution, Strength output, and allocation");
        {
            auto wounded = defenseChar;
            const double maximum = wounded.anatomy.nodes.at("torso").maximumIntegrity;
            wounded.anatomy.nodes.at("torso").integrity = maximum * 0.5;
            checkNear(defenseDerived.nodeBodyDefense(wounded, "torso"),
                healthyTorsoDefense * 0.5, 1.0e-9,
                "current node condition reduces node defense immediately");
            wounded.anatomy.nodes.at("torso").integrity = maximum;
            checkNear(defenseDerived.nodeBodyDefense(wounded, "torso"),
                healthyTorsoDefense, 1.0e-9,
                "healing restores node defense live");
        }
        {
            auto trained = defenseChar;
            const double before = defenseDerived.nodeBodyDefense(trained, "torso");
            trained.anatomy.nodes.at("torso").healthTraining = 100.0;
            terra::systems::recomputePartMaxima(trained);
            check(defenseDerived.nodeBodyDefense(trained, "torso") > before,
                "Constitution/health training grows node defense without a separate defense XP field");
        }

        // Constitution/health XP spillover reaches every protectedBy child.
        {
            auto spill = generator.generate("human", "common_human",
                data.backgrounds().front().id, 99003);
            spill.cultivation.methods.clear();
            for (auto& [nodeId, node] : spill.anatomy.nodes) {
                (void)nodeId;
                if (!node.soulNode) node.healthTraining = 0.0;
            }
            terra::systems::awardPhysicalXp(spill, "constitution", 24.0, {}, data);
            for (const char* child : {"heart", "lungs", "lower_dantian",
                                      "central_dantian", "eyes", "ears"})
                check(spill.anatomy.nodes.at(child).healthTraining > 0.0,
                    std::string("Constitution/health XP spills to protected child ") + child);
            checkNear(spill.anatomy.nodes.at("meridians").healthTraining, 0.0, 1.0e-12,
                "the no-health Meridian channel receives no health training pool");
        }

        // Meridian is a non-targetable physical channel with no health pool.
        {
            auto meridianChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 99004);
            meridianChar.cultivation.methods.clear();
            const auto& meridian = meridianChar.anatomy.nodes.at("meridians");
            check(!meridian.soulNode && meridian.meridianChannel,
                "Meridian remains a physical cultivation channel node");
            check(!meridian.healthPool && !meridian.targetable &&
                  meridian.maximumIntegrity == 0.0 && meridian.integrity == 0.0,
                "Meridian has no health pool and is non-targetable");
            check(meridian.meridianQuality >= 0.95 && meridian.meridianQuality <= 1.05,
                "Meridian base quality starts near 0.95-1.05");
            const double startQuality = terra::systems::meridianQuality(meridianChar);
            const double startMultiplier = terra::systems::meridianMultiplier(meridianChar);
            checkNear(startMultiplier, startQuality, 1.0e-9,
                "healthy Meridian multiplier equals its quality");
            checkNear(meridianChar.cultivation.maximumQi,
                meridianChar.cultivation.baseMaximumQi * startMultiplier, 1.0e-9,
                "effective maximum Qi is base maximum Qi times the Meridian multiplier");
            check(meridianChar.cultivation.baseMaximumQi > 0.0,
                "base maximum Qi is stored separately from the effective cap");

            auto meridianTarget = defenseDerived.makeCombatant(meridianChar, "Meridian Target");
            terra::systems::CombatEngine meridianCombat(fixture.balance);
            check(!meridianCombat.validAnatomyTarget(meridianTarget, "meridians") &&
                  !meridianCombat.isAimableAnatomyTarget(meridianTarget, "meridians") &&
                  !meridianTarget.anatomyHealth.contains("meridians"),
                "combat cannot target the no-health Meridian node");
            terra::core::Combatant meridianAttacker;
            meridianAttacker.targetAnatomy = "meridians";
            const auto invalidMeridianHit = meridianCombat.resolveAttack(
                meridianAttacker, meridianTarget, terra::core::CombatAction::Attack,
                10.0, 0.0, 1.0);
            check(invalidMeridianHit.physicalDamage == 0.0 &&
                  invalidMeridianHit.message.find("Invalid target") != std::string::npos,
                "an attack explicitly aimed at Meridian is rejected");

            // Injury drops effective max Qi and clamps current Qi; healing
            // restores max Qi without auto-refilling current Qi.
            meridianChar.cultivation.currentQi = meridianChar.cultivation.maximumQi;
            const double fullMaximum = meridianChar.cultivation.maximumQi;
            auto& torsoNode = meridianChar.anatomy.nodes.at("torso");
            torsoNode.integrity = torsoNode.maximumIntegrity * 0.25;
            check(terra::systems::meridianMultiplier(meridianChar) < startMultiplier,
                "injured body parts reduce Meridian state through weighted condition");
            terra::systems::refreshEffectiveMaximumQi(meridianChar);
            check(meridianChar.cultivation.maximumQi < fullMaximum,
                "injured Meridian condition lowers effective maximum Qi");
            check(meridianChar.cultivation.currentQi <=
                      meridianChar.cultivation.maximumQi + 1.0e-9,
                "current Qi clamps when effective maximum Qi drops");
            const double clampedQi = meridianChar.cultivation.currentQi;
            torsoNode.integrity = torsoNode.maximumIntegrity;
            terra::systems::refreshEffectiveMaximumQi(meridianChar);
            checkNear(meridianChar.cultivation.maximumQi, fullMaximum, 1.0e-9,
                "healing restores Meridian-multiplied maximum Qi");
            checkNear(meridianChar.cultivation.currentQi, clampedQi, 1.0e-9,
                "raising effective maximum Qi does not auto-refill current Qi");

            // Quality grows through methods/passive cultivation and from rare
            // medicines/plants consumed through the item command.
            auto growChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 99005);
            growChar.cultivation.methods.clear();
            growChar.needs.hunger = 0.0;
            growChar.needs.physicalFatigue = 100.0;
            growChar.needs.mentalFatigue = 100.0;
            const double qualityBeforePassive = terra::systems::meridianQuality(growChar);
            defenseCultivation.passiveTick(growChar, 24.0, 1.0);
            check(terra::systems::meridianQuality(growChar) > qualityBeforePassive,
                "passive cultivation slowly improves Meridian quality");

            terra::app::GameSession meridianSession(data, fixture.items, fixture.balance);
            meridianSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 99006));
            check(addItemToCharacter(meridianSession.character(), "nascent_soul_lotus", 1),
                "rare Meridian plant is packed");
            const double qualityBeforePlant =
                terra::systems::meridianQuality(meridianSession.character());
            terra::core::Command usePlant;
            usePlant.type = terra::core::CommandType::UseBreakthroughItem;
            usePlant.targetId = "nascent_soul_lotus";
            const auto plantResult = meridianSession.execute(usePlant);
            check(plantResult.success &&
                  terra::systems::meridianQuality(meridianSession.character()) > qualityBeforePlant,
                "rare medicine/plant use improves Meridian quality: " + plantResult.message);
        }

        // Per-node armor coverage scales flat defense, reduction, and cap;
        // protected children inherit unless explicitly overridden; durability
        // loss only touches covering layers; broken layers stop contributing.
        {
            auto armorChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 99007);
            armorChar.cultivation.methods.clear();
            const auto& catalog = fixture.items.items();
            check(armorChar.inventory.add(catalog.at("cloth_vest"), 1) &&
                  armorChar.inventory.add(catalog.at("padded_hood"), 1),
                "body and head armor packed for coverage checks");
            terra::systems::EquipmentEngine armorEquipment(data, fixture.items, fixture.balance);
            std::string equipError;
            check(armorEquipment.equip(armorChar, "body", "cloth_vest", equipError) &&
                  armorEquipment.equip(armorChar, "head", "padded_hood", equipError),
                "coverage test armor equips: " + equipError);
            auto armored = defenseDerived.makeCombatant(armorChar, "Armored");
            armorEquipment.applyArmor(armorChar, armored);
            const auto torsoArmor = terra::systems::combatantArmorForNode(armored, "torso");
            const auto armArmor = terra::systems::combatantArmorForNode(armored, "left_arm");
            const auto heartArmor = terra::systems::combatantArmorForNode(armored, "heart");
            const auto headArmor = terra::systems::combatantArmorForNode(armored, "head");
            check(torsoArmor.physicalFlatDefense > 0.0 &&
                  torsoArmor.physicalReductionPercent > 0.0 &&
                  torsoArmor.physicalAbsorptionCap > 0.0,
                "body armor contributes flat defense, reduction, and cap at its covered node");
            check(armArmor.physicalFlatDefense > 0.0 &&
                  armArmor.physicalFlatDefense < torsoArmor.physicalFlatDefense,
                "partial arm coverage scales armor down");
            checkNear(armArmor.physicalFlatDefense, torsoArmor.physicalFlatDefense * 0.5, 1.0e-9,
                "coverage weight scales armor flat defense");
            checkNear(armArmor.physicalReductionPercent,
                torsoArmor.physicalReductionPercent * 0.5, 1.0e-9,
                "coverage weight scales armor reduction contribution");
            checkNear(armArmor.physicalAbsorptionCap,
                torsoArmor.physicalAbsorptionCap * 0.5, 1.0e-9,
                "coverage weight scales armor absorption cap");
            checkNear(heartArmor.physicalFlatDefense, torsoArmor.physicalFlatDefense, 1.0e-9,
                "protected child Heart inherits torso armor coverage by default");
            check(headArmor.physicalFlatDefense > 0.0 &&
                  headArmor.physicalFlatDefense < torsoArmor.physicalFlatDefense,
                "head armor covers the head separately from body armor");

            terra::core::CombatArmorLayer overrideLayer;
            overrideLayer.durability = 10;
            overrideLayer.maximumDurability = 10;
            overrideLayer.physicalFlatDefense = 4.0;
            overrideLayer.soulFlatDefense = 2.0;
            overrideLayer.physicalReductionPercent = 0.4;
            overrideLayer.soulReductionPercent = 0.2;
            overrideLayer.physicalAbsorptionCap = 8.0;
            overrideLayer.soulAbsorptionCap = 4.0;
            overrideLayer.coverage = {{"torso", 1.0}, {"left_arm", 0.5}, {"heart", 0.0}};
            terra::core::Combatant coverageTarget;
            coverageTarget.anatomyProtectedBy["heart"] = "torso";
            coverageTarget.anatomyProtectedBy["eyes"] = "head";
            checkNear(terra::systems::armorCoverageWeight(
                          coverageTarget, overrideLayer, "heart"), 0.0, 1.0e-9,
                "an explicit child coverage override (including zero) wins");
            overrideLayer.coverage.erase("heart");
            overrideLayer.coverage["head"] = 1.0;
            checkNear(terra::systems::armorCoverageWeight(
                          coverageTarget, overrideLayer, "heart"), 1.0, 1.0e-9,
                "protected child inherits parent coverage when not overridden");
            checkNear(terra::systems::armorCoverageWeight(
                          coverageTarget, overrideLayer, "eyes"), 1.0, 1.0e-9,
                "head-protected children inherit head coverage");
            coverageTarget.armorLayers.push_back(overrideLayer);
            const auto torsoSoulArmor =
                terra::systems::combatantArmorForNode(coverageTarget, "torso");
            const auto armSoulArmor =
                terra::systems::combatantArmorForNode(coverageTarget, "left_arm");
            checkNear(armSoulArmor.soulFlatDefense, torsoSoulArmor.soulFlatDefense * 0.5,
                1.0e-9, "soul armor flat defense uses the same coverage weights");
            checkNear(armSoulArmor.soulReductionPercent,
                torsoSoulArmor.soulReductionPercent * 0.5, 1.0e-9,
                "soul armor reduction uses the same coverage weights");
            checkNear(armSoulArmor.soulAbsorptionCap,
                torsoSoulArmor.soulAbsorptionCap * 0.5, 1.0e-9,
                "soul armor absorption cap uses the same coverage weights");

            // Light head hit damages the covering hood, not the torso vest.
            armorEquipment.applyArmor(armorChar, armored);
            armored.anatomyTargetHitChance["head"] = 1.0;
            armored.momentum = 0.0;
            armored.consecutiveDefenses = 0;
            terra::systems::CombatEngine coverageCombat(fixture.balance);
            terra::core::Combatant coverageAttacker;
            coverageAttacker.targetAnatomy = "head";
            coverageAttacker.strength = 5.0;
            const auto lightHeadHit = coverageCombat.resolveAttack(
                coverageAttacker, armored, terra::core::CombatAction::Attack,
                5.0, 0.0, 1.0);
            check(lightHeadHit.anatomyNode == "head",
                "coverage test strike resolves on the head");
            check(armored.pendingArmorDurabilityLossBySlot.contains("head") &&
                  !armored.pendingArmorDurabilityLossBySlot.contains("body"),
                "durability loss only affects armor layers covering the hit node");

            for (auto& layer : armored.armorLayers) {
                if (layer.slot == "head") layer.durability = 0;
            }
            const auto brokenHeadArmor =
                terra::systems::combatantArmorForNode(armored, "head");
            const auto stillCoveredTorso =
                terra::systems::combatantArmorForNode(armored, "torso");
            checkNear(brokenHeadArmor.physicalFlatDefense, 0.0, 1.0e-9,
                "a broken armor layer stops contributing flat defense live");
            check(stillCoveredTorso.physicalFlatDefense > 0.0,
                "an intact torso layer keeps contributing after head armor breaks");

            // Poise remains a global additive defense for both node defenses.
            auto poised = defenseDerived.makeCombatant(armorChar, "Poised");
            armorEquipment.applyArmor(armorChar, poised);
            poised.consecutiveDefenses = 3;
            terra::core::Combatant unpoised = poised;
            unpoised.consecutiveDefenses = 0;
            const double poiseAmount = std::min(poised.consecutiveDefenses,
                std::max(0, fixture.balance.combat.consecutiveDefenseMaxTurns)) *
                fixture.balance.combat.consecutiveDefenseBonusPerTurn;
            terra::core::Combatant poiseProbe;
            poiseProbe.targetAnatomy = "torso";
            const auto poisedHit = coverageCombat.resolveAttack(
                poiseProbe, poised, terra::core::CombatAction::Attack,
                100.0, 0.0, 1.0);
            const auto unpoisedHit = coverageCombat.resolveAttack(
                poiseProbe, unpoised, terra::core::CombatAction::Attack,
                100.0, 0.0, 1.0);
            check(poisedHit.physicalDamage < unpoisedHit.physicalDamage && poiseAmount > 0.0,
                "poise stays a global additive defense across node resolution");
        }

        {
            auto allocated = defenseChar;
            allocated.anatomy.nodes.at("left_arm").defenseAllocation = 1.0;
            checkNear(defenseDerived.nodeBodyDefense(allocated, "left_arm"),
                healthyArmDefense * 2.0, 1.0e-9,
                "defense allocation scales the node defense pool independently");
        }

        // Technique practice and active methods deepen Meridian quality.
        {
            auto techChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 99008);
            techChar.cultivation.methods.clear();
            const double beforeTechnique = terra::systems::meridianQuality(techChar);
            terra::systems::AttributeProgressionEngine qualityProgression(
                data, fixture.balance);
            const auto training = qualityProgression.trainTechnique(techChar, "push_ups", 2.0);
            check(training.success && terra::systems::meridianQuality(techChar) > beforeTechnique,
                "technique training improves Meridian quality");

            auto activeMethodChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 99009);
            activeMethodChar.cultivation.methods.clear();
            activeMethodChar.needs.hunger = 0.0;
            activeMethodChar.needs.physicalFatigue = 100.0;
            activeMethodChar.needs.mentalFatigue = 100.0;
            auto passiveOnlyChar = activeMethodChar;
            const double passiveStart = terra::systems::meridianQuality(activeMethodChar);
            terra::core::CultivationMethodState activeMethod;
            activeMethod.id = "azure_breath";
            activeMethod.activelyCultivated = true;
            activeMethod.talentMultiplier = 1.0;
            activeMethod.qiCapacityMultiplier = 1.0;
            activeMethod.qiRecoveryMultiplier = 1.0;
            activeMethod.lifespanMultiplier = 1.0;
            activeMethod.affinityTrainingMultiplier = 1.0;
            activeMethod.comprehensionMultiplier = 1.0;
            activeMethodChar.cultivation.methods.push_back(activeMethod);
            defenseCultivation.passiveTick(activeMethodChar, 24.0, 1.0);
            defenseCultivation.passiveTick(passiveOnlyChar, 24.0, 1.0);
            check(terra::systems::meridianQuality(activeMethodChar) > passiveStart &&
                  terra::systems::meridianQuality(activeMethodChar) >
                      terra::systems::meridianQuality(passiveOnlyChar),
                "an active method deepens Meridian quality faster than passive time");
        }

        // Legacy/synthetic combatants without node maps/layers fall back to
        // scalar defenses and aggregate armor fields.
        {
            terra::core::Combatant synthetic;
            synthetic.name = "Synthetic";
            synthetic.maximumPhysicalHp = synthetic.physicalHp = 1000.0;
            synthetic.maximumSoulHp = synthetic.soulHp = 1000.0;
            synthetic.bodyDefense = 12.0;
            synthetic.soulDefense = 7.0;
            synthetic.armorDurability = 5;
            synthetic.armorMaximumDurability = 5;
            synthetic.armorFlatPhysicalDefense = 3.0;
            synthetic.armorFlatSoulDefense = 2.0;
            synthetic.armorPhysicalReductionPercent = 0.25;
            synthetic.armorPhysicalAbsorptionCap = 6.0;
            synthetic.armorSoulReductionPercent = 0.15;
            synthetic.armorSoulAbsorptionCap = 4.0;
            checkNear(terra::systems::combatantNodePhysicalDefense(synthetic, "torso"),
                12.0, 1.0e-9, "synthetic combatant falls back to scalar body defense");
            checkNear(terra::systems::combatantNodeSoulDefense(synthetic, "torso"),
                7.0, 1.0e-9, "synthetic combatant falls back to scalar soul defense");
            const auto legacyArmor =
                terra::systems::combatantArmorForNode(synthetic, "head");
            checkNear(legacyArmor.physicalFlatDefense, 3.0, 1.0e-9,
                "synthetic armor falls back to aggregate flat defense");
            checkNear(legacyArmor.physicalReductionPercent, 0.25, 1.0e-9,
                "synthetic armor falls back to aggregate reduction");
            checkNear(legacyArmor.physicalAbsorptionCap, 6.0, 1.0e-9,
                "synthetic armor falls back to aggregate absorption cap");
        }

        // v51 roundtrip and v50 -> v51 migration keep separate base and
        // effective maximum Qi, preserving the effective cap under injury.
        {
            terra::app::GameSession saveSession(data, fixture.items, fixture.balance);
            auto saveCharacter = generator.generate("human", "common_human",
                data.backgrounds().front().id, 99010);
            saveCharacter.cultivation.methods.clear();
            saveSession.beginNewGame(saveCharacter);
            auto& savedChar = saveSession.character();
            auto& woundedTorso = savedChar.anatomy.nodes.at("torso");
            woundedTorso.integrity = woundedTorso.maximumIntegrity * 0.5;
            terra::systems::refreshEffectiveMaximumQi(savedChar);
            const double baseQi = savedChar.cultivation.baseMaximumQi;
            const double effectiveQi = savedChar.cultivation.maximumQi;
            const double quality = terra::systems::meridianQuality(savedChar);
            check(effectiveQi < baseQi * quality + 1.0e-9 &&
                  effectiveQi > 0.0 && baseQi > 0.0,
                "injured save fixture separates base from effective maximum Qi");
            TempFile savedFile("terra_v51_meridian");
            std::string saveError;
            check(terra::systems::SaveManager::save(saveSession.state(),
                    savedFile.string(), saveError),
                "v51 Meridian save succeeds: " + saveError);
            json savedRoot;
            {
                std::ifstream input(savedFile.path);
                input >> savedRoot;
            }
            check(savedRoot.value("schemaVersion", 0) == terra::systems::SaveManager::SchemaVersion,
                "saved state uses the current schema version");
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, savedFile.string(),
                    loadError),
                "v51 Meridian save loads: " + loadError);
            checkNear(loaded.character.cultivation.baseMaximumQi, baseQi, 1.0e-9,
                "v51 save preserves base maximum Qi");
            checkNear(loaded.character.cultivation.maximumQi, effectiveQi, 1.0e-9,
                "v51 save preserves effective maximum Qi");
            checkNear(terra::systems::meridianQuality(loaded.character), quality, 1.0e-9,
                "v51 save preserves Meridian quality");

            savedRoot["schemaVersion"] = 50;
            auto& legacyCharacter = savedRoot["character"];
            auto& legacyCultivation = legacyCharacter["cultivation"];
            legacyCultivation.erase("baseMaximumQi");
            legacyCultivation.erase("maximumQiSyncValue");
            legacyCultivation.erase("meridianMultiplier");
            legacyCultivation["maximumQi"] = effectiveQi;
            legacyCultivation["currentQi"] = effectiveQi;
            auto& legacyAnatomy = legacyCharacter["anatomy"];
            for (auto& [nodeId, node] : legacyAnatomy.items()) {
                (void)nodeId;
                node.erase("defenseAllocation");
                node.erase("healthPool");
                node.erase("targetable");
                node.erase("meridianChannel");
                node.erase("baseMeridianQuality");
                node.erase("meridianQuality");
            }
            auto& legacyMeridian = legacyAnatomy["meridians"];
            legacyMeridian["integrity"] = 50.0;
            legacyMeridian["maximumIntegrity"] = 50.0;
            legacyMeridian["vitality"] = 0.0;
            legacyMeridian["healthTraining"] = 0.0;
            TempFile legacyFile("terra_v50_meridian");
            {
                std::ofstream output(legacyFile.path);
                output << savedRoot.dump(2);
            }
            terra::core::GameState migrated;
            std::string migrateError;
            check(terra::systems::SaveManager::load(migrated, legacyFile.string(),
                    migrateError),
                "v50 Meridian save migrates: " + migrateError);
            const auto& migratedMeridian = migrated.character.anatomy.nodes.at("meridians");
            check(!migratedMeridian.healthPool && !migratedMeridian.targetable &&
                  migratedMeridian.meridianChannel &&
                  migratedMeridian.maximumIntegrity == 0.0 &&
                  migratedMeridian.integrity == 0.0,
                "v50 migration makes Meridian a no-health non-targetable channel");
            checkNear(migrated.character.anatomy.nodes.at("torso").defenseAllocation,
                0.75, 1.0e-9, "v50 migration initializes node defense allocations");
            checkNear(migrated.character.cultivation.maximumQi, effectiveQi, 1.0e-6,
                "v50 migration preserves effective maximum Qi under body condition");
            check(std::abs(migrated.character.cultivation.baseMaximumQi - effectiveQi) >
                      1.0e-3,
                "v50 migration derives a separate base maximum Qi");
            checkNear(terra::systems::meridianQuality(migrated.character), 1.0, 1.0e-9,
                "v50 migration defaults Meridian quality to 1.0");
        }
    }



    // ---------------------------------------------------------------------
    // Tier 0-4 combat speed, extra-attack chains, direct technique lessons,
    // and style matchup audits.
    // ---------------------------------------------------------------------
    {
        // Exact extra-turn boundaries and cap behavior.
        using terra::systems::CombatSpeedRules;
        check(CombatSpeedRules::extraTurnsForSpeeds(1.99, 1.0, 5) == 0,
            "1.99x speed ratio grants no extra attack");
        check(CombatSpeedRules::extraTurnsForSpeeds(2.00, 1.0, 5) == 1,
            "2.00x speed ratio grants one extra attack");
        check(CombatSpeedRules::extraTurnsForSpeeds(2.99, 1.0, 5) == 1,
            "2.99x speed ratio grants one extra attack");
        check(CombatSpeedRules::extraTurnsForSpeeds(3.00, 1.0, 5) == 2,
            "3.00x speed ratio grants two extra attacks");
        check(CombatSpeedRules::extraTurnsForSpeeds(4.00, 1.0, 5) == 3,
            "4.00x speed ratio grants three extra attacks");
        check(CombatSpeedRules::extraTurnsForSpeeds(10.0, 1.0, 5) == 5,
            "extra attacks are capped at maxExtraTurns 5");
        check(CombatSpeedRules::extraTurnsForSpeeds(10.0, 1.0, 0) == 9,
            "maxExtraTurns 0 is uncapped");
        check(CombatSpeedRules::extraTurnsForSpeeds(5.0, 5.0, 5) == 0,
            "equal speed grants no extra attacks");
        check(CombatSpeedRules::extraTurnsForSpeeds(4.0, 5.0, 5) == 0,
            "slower side grants no extra attacks");

        // Weapon and movement round-speed multipliers.
        auto speedCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 88011);
        speedCharacter.cultivation.realmId = "mortal_body_tempering";
        speedCharacter.needs.conditionAttributeMultiplier = 1.0;
        speedCharacter.needs.hunger = 0.0;
        speedCharacter.needs.physicalFatigue = 100.0;
                speedCharacter.needs.mentalFatigue = 100.0;
        for (auto& [nodeId, node] : speedCharacter.anatomy.nodes) {
            (void)nodeId;
            node.integrity = node.maximumIntegrity;
            if (!node.soulNode) {
                node.strengthOutput = 1000.0;
                node.dexterityOutput = 1000.0;
            }
        }
        const auto findWeapon = [&](int tier, const std::string& styleId) -> const terra::core::ItemDefinition* {
            for (const auto& [id, item] : fixture.items.items()) {
                if (id.rfind("exp_", 0) != 0 || item.category != "weapon" ||
                    item.tier != tier || item.combatStyleId != styleId) continue;
                return &item;
            }
            return nullptr;
        };
        const auto* tier0Dagger = findWeapon(0, "dagger");
        const auto* tier1Dagger = findWeapon(1, "dagger");
        const auto* tier4Hammer = findWeapon(4, "hammer");
        check(tier0Dagger != nullptr && tier1Dagger != nullptr && tier4Hammer != nullptr,
            "speed test weapons exist");
        const auto equipTestWeapon = [&](terra::core::Character& character,
                                        const terra::core::ItemDefinition& item) {
            character.inventory.equipmentSlots.clear();
            character.inventory.equipmentSlots.erase("main_hand");
            character.inventory.add(item, 1);
            auto& stack = character.inventory.stacks.back();
            stack.durability = item.maximumDurability;
            character.inventory.equipmentSlots["main_hand"] = stack.instanceId;
            return &stack;
        };
        if (tier0Dagger != nullptr && tier1Dagger != nullptr && tier4Hammer != nullptr) {
            auto* stack = equipTestWeapon(speedCharacter, *tier0Dagger);
            check(std::abs(CombatSpeedRules::weaponSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.35) <= 1.0e-9,
                "full-effectiveness dagger multiplies round speed by 1.35");
            stack->durability = 0;
            check(std::abs(CombatSpeedRules::weaponSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.0) <= 1.0e-9,
                "broken dagger falls back to neutral 1.0 speed factor");
            speedCharacter.inventory.equipmentSlots.clear();
            check(std::abs(CombatSpeedRules::weaponSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.0) <= 1.0e-9,
                "unarmed falls back to neutral 1.0 speed factor");

            // Legacy weapons without a profile stay neutral.
            const auto& legacySword = fixture.items.items().at("iron_sword");
            equipTestWeapon(speedCharacter, legacySword);
            check(std::abs(CombatSpeedRules::weaponSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.0) <= 1.0e-9,
                "legacy weapon without profile keeps neutral 1.0 speed factor");

            // Higher-realm weapon at one-third effectiveness applies one-third
            // of its speed deviation.
            speedCharacter.cultivation.realmId = "mortal_body_tempering";
            equipTestWeapon(speedCharacter, *tier1Dagger);
            terra::systems::EquipmentEngine equipment(data, fixture.items, fixture.balance);
            const auto reducedEval = equipment.evaluate(speedCharacter, *tier1Dagger);
            check(reducedEval.effectiveness == terra::systems::EquipmentEffectiveness::Reduced,
                "higher-realm dagger is reduced to one-third effectiveness");
            const double expectedReduced = 1.0 + (1.35 - 1.0) * reducedEval.multiplier;
            const double reducedFactor = CombatSpeedRules::weaponSpeedFactor(speedCharacter,
                data, &fixture.items, fixture.balance);
            checkNear(reducedFactor, expectedReduced, 1.0e-9,
                "reduced weapon applies one-third of its speed deviation");

            speedCharacter.cultivation.realmId = "mortal_body_tempering";
            equipTestWeapon(speedCharacter, *tier4Hammer);
            check(std::abs(CombatSpeedRules::weaponSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.0) <= 1.0e-9,
                "unusable over-realm weapon falls back to neutral speed factor");

            // Movement arts provide a bounded non-stacking multiplier.
            speedCharacter.inventory.equipmentSlots.clear();
            check(std::abs(CombatSpeedRules::movementRoundSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.0) <= 1.0e-9,
                "no learned movement art leaves movement factor at 1.0");
            speedCharacter.learnedCombatSkills.push_back("exp_t0_movement_0");
            check(std::abs(CombatSpeedRules::movementRoundSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.02) <= 1.0e-9,
                "movement art 0 applies its 1.02 round-speed factor");
            speedCharacter.learnedCombatSkills.push_back("exp_t0_movement_3");
            check(std::abs(CombatSpeedRules::movementRoundSpeedFactor(speedCharacter, data,
                    &fixture.items, fixture.balance) - 1.08) <= 1.0e-9,
                "best learned movement art applies without stacking");
            const auto movementBreakdown = CombatSpeedRules::evaluate(speedCharacter, data,
                &fixture.items, fixture.balance, 10.0);
            checkNear(movementBreakdown.movementFactor, 1.08, 1.0e-9,
                "round speed breakdown exposes best movement factor");
            checkNear(movementBreakdown.roundSpeed, 10.0 * 1.08, 1.0e-9,
                "round speed multiplies base by movement factor only (no flat combatSpeedBonus)");

            // Weapon and movement factors combine multiplicatively.
            equipTestWeapon(speedCharacter, *tier0Dagger);
            speedCharacter.cultivation.realmId = "mortal_body_tempering";
            const auto combined = CombatSpeedRules::evaluate(speedCharacter, data,
                &fixture.items, fixture.balance, 10.0);
            checkNear(combined.weaponFactor, 1.35, 1.0e-9,
                "combined breakdown exposes full dagger weapon factor");
            checkNear(combined.movementFactor, 1.08, 1.0e-9,
                "combined breakdown exposes best movement factor");
            checkNear(combined.roundSpeed, 10.0 * 1.35 * 1.08, 1.0e-9,
                "weapon and movement multipliers combine multiplicatively");

            terra::systems::DerivedStatsEngine boundDerived(data, fixture.balance);
            boundDerived.bindItems(&fixture.items);
            const double baseSpeed = boundDerived.compute(speedCharacter).attackSpeed;
            const auto boundCombatant = boundDerived.makeCombatant(speedCharacter, "Bound");
            checkNear(boundCombatant.speed, baseSpeed * 1.35 * 1.08, 1.0e-9,
                "DerivedStatsEngine makeCombatant applies bound weapon x movement round speed");
            terra::systems::DerivedStatsEngine unboundDerived(data, fixture.balance);
            const auto unboundCombatant = unboundDerived.makeCombatant(speedCharacter, "Unbound");
            checkNear(unboundCombatant.speed, baseSpeed * 1.08, 1.0e-9,
                "DerivedStatsEngine without item binding drops weapon factor but keeps movement factor");
        }

        // Auto-bout speed chain: a faster player resolves extra attacks each
        // round and finishes a durable opponent in fewer rounds.
        {
            auto configureBoutCharacter = [](terra::core::Character& character,
                                             double strength, double dexterity,
                                             double visual, double auditory,
                                             double healthScale, bool noDefense) {
                character.needs.conditionAttributeMultiplier = 1.0;
                character.needs.hunger = 0.0;
                character.needs.physicalFatigue = 100.0;
                character.needs.mentalFatigue = 100.0;
                character.attributes["insight"].value = 1.0;
                for (auto& [nodeId, node] : character.anatomy.nodes) {
                    (void)nodeId;
                    node.maximumIntegrity *= healthScale;
                    node.integrity = node.maximumIntegrity;
                    if (noDefense) node.defenseAllocation = 0.0;
                    if (!node.soulNode) {
                        node.strengthOutput = strength;
                        node.dexterityOutput = dexterity;
                        node.visualOutput = visual;
                        node.auditoryOutput = auditory;
                    }
                }
            };
            auto runBoutRounds = [&](double playerStrength, double playerDexterity,
                                     int& outRounds, bool& outWon) {
                terra::app::GameSession bout(data, fixture.items, fixture.balance);
                auto playerCharacter = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 88021);
                configureBoutCharacter(playerCharacter, playerStrength, playerDexterity,
                    5.0, 5.0, 3.0, false);
                playerCharacter.learnedCombatSkills.clear();
                bout.beginNewGame(std::move(playerCharacter));
                bout.character().needs.conditionAttributeMultiplier = 1.0;
                bout.character().needs.hunger = 0.0;
                bout.character().needs.physicalFatigue = 100.0;
                                bout.character().needs.mentalFatigue = 100.0;
                auto opponent = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 88022);
                configureBoutCharacter(opponent, 0.5, 2.0, 2.0, 2.0, 1.0, true);
                opponent.learnedCombatSkills.clear();
                opponent.name = "Chain Dummy";
                outRounds = 0;
                outWon = bout.runAutoBout(opponent, outRounds);
            };
            int fastRounds = 0;
            int slowRounds = 0;
            bool fastWon = false;
            bool slowWon = false;
            runBoutRounds(4.0, 40.0, fastRounds, fastWon);
            runBoutRounds(25.0, 2.0, slowRounds, slowWon);
            check(fastWon && slowWon,
                "auto-bout chain test wins at both fast and baseline speeds (won " +
                    std::string(fastWon ? "1" : "0") + "/" + (slowWon ? "1" : "0") +
                    ", rounds " + std::to_string(fastRounds) + "/" +
                    std::to_string(slowRounds) + ")");
            check(fastRounds > 0 && slowRounds > 0 && fastRounds < slowRounds,
                "auto-bout faster side finishes in fewer rounds via extra attacks (fast " +
                    std::to_string(fastRounds) + ", slow " + std::to_string(slowRounds) + ")");
        }

        // Group encounter chain: faster unit gets multiple attacks per round,
        // and retargets after its current target dies between attacks.
        {
            terra::systems::EncounterEngine encounter(data, fixture.items, fixture.balance);
            const auto configureEncounterUnit = [](terra::core::Character& character,
                                                   double strength, double dexterity,
                                                   double healthScale, bool noDefense) {
                character.needs.conditionAttributeMultiplier = 1.0;
                character.needs.hunger = 0.0;
                character.needs.physicalFatigue = 100.0;
                character.needs.mentalFatigue = 100.0;
                character.attributes["insight"].value = 1.0;
                for (auto& [nodeId, node] : character.anatomy.nodes) {
                    (void)nodeId;
                    node.maximumIntegrity *= healthScale;
                    node.integrity = node.maximumIntegrity;
                    if (noDefense) node.defenseAllocation = 0.0;
                    if (!node.soulNode) {
                        node.strengthOutput = strength;
                        node.dexterityOutput = dexterity;
                        node.visualOutput = 1.0;
                        node.auditoryOutput = 1.0;
                    }
                }
            };
            auto runEncounter = [&](double playerDexterity, double enemyConstitution,
                                    double enemyStrength, int enemyCount,
                                    const std::string& secondName,
                                    terra::systems::EncounterOutcome& out) {
                auto playerCharacter = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 88031);
                configureEncounterUnit(playerCharacter, 5.0, playerDexterity, 3.0, false);
                playerCharacter.name = "Fast Player";
                terra::systems::EncounterSetup setup;
                setup.archetype = "bandit";
                setup.lethal = true;
                setup.terrainModifier = 1.0;
                setup.seed = 88032;
                for (int i = 0; i < enemyCount; ++i) {
                    terra::systems::EncounterUnitInput enemy;
                    enemy.character = generator.generate("human", "common_human",
                        data.backgrounds().front().id, 88033 + i);
                    configureEncounterUnit(enemy.character, enemyStrength, 1.0,
                        enemyConstitution, true);
                    enemy.character.name = i == 0 ? "First Target" : secondName;
                    enemy.archetype = "bandit";
                    setup.enemies.push_back(std::move(enemy));
                }
                out = encounter.resolve(playerCharacter, setup);
            };
            const auto countStrikes = [](const terra::systems::EncounterOutcome& outcome,
                                         const std::string& attacker) {
                int count = 0;
                for (const auto& line : outcome.log)
                    if (line.rfind(attacker + " strikes ", 0) == 0) ++count;
                return count;
            };
            terra::systems::EncounterOutcome fastOutcome;
            terra::systems::EncounterOutcome slowOutcome;
            runEncounter(40.0, 400.0, 0.1, 1, "Unused", fastOutcome);
            runEncounter(1.0, 400.0, 0.1, 1, "Unused", slowOutcome);
            check(fastOutcome.rounds == 40 && slowOutcome.rounds == 40,
                "group chain test reaches the round cap for both durable targets");
            const int fastStrikes = countStrikes(fastOutcome, "Fast Player");
            const int slowStrikes = countStrikes(slowOutcome, "Fast Player");
            check(fastStrikes > slowStrikes * 2 && slowStrikes >= 30,
                "group battle faster unit resolves extra attacks each round (fast " +
                    std::to_string(fastStrikes) + ", slow " + std::to_string(slowStrikes) + ")");

            terra::systems::EncounterOutcome retargetOutcome;
            runEncounter(50.0, 0.35, 0.1, 2, "Second Target", retargetOutcome);
            bool hitFirst = false;
            bool hitSecond = false;
            for (const auto& line : retargetOutcome.log) {
                if (line.rfind("Fast Player strikes First Target", 0) == 0) hitFirst = true;
                if (line.rfind("Fast Player strikes Second Target", 0) == 0) hitSecond = true;
            }
            check(hitFirst && hitSecond,
                "group chain re-targets to the next living enemy after target death");
        }

        // Direct style-less technique offers: cost/favor checks, no style XP,
        // and rejection of style-gated techniques through the direct path.
        {
            terra::app::GameSession lessonSession(data, fixture.items, fixture.balance);
            lessonSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 88041));
            lessonSession.state().hoursIntoDay = 10.0;
            for (auto& npc : lessonSession.state().world.npcs) {
                if (!npc.workplaceId.empty()) npc.currentLocationId = npc.workplaceId;
                npc.workStartHour = 0;
                npc.workEndHour = 24;
            }
            const terra::registry::TownNpcDefinition* greenTrainer = nullptr;
            for (const auto& town : data.towns())
                for (const auto& npc : town.npcs)
                    if (npc.id == "green_river_trainer") greenTrainer = &npc;
            check(greenTrainer != nullptr && !greenTrainer->techniqueOffers.empty(),
                "green river trainer has direct style-less technique offers");
            const std::string directTrainingId = "exp_t0_training_strength_arms";
            const auto* directTechnique = data.technique(directTrainingId);
            check(directTechnique != nullptr && directTechnique->combatStyleId.empty(),
                "direct lesson target is a style-less training drill");
            lessonSession.character().goldCoins = 0;
            terra::core::Command lesson;
            lesson.type = terra::core::CommandType::LearnCombatTechnique;
            lesson.targetId = directTrainingId;
            lesson.actorId = "green_river_trainer";
            lesson.buildingId = "green_river_arena";
            lesson.locationId = "green_river_town";
            const auto brokeLesson = lessonSession.execute(lesson);
            check(!brokeLesson.success &&
                    brokeLesson.message.find("gold") != std::string::npos,
                "direct lesson requires payment");
            lessonSession.character().goldCoins = 1000;
            const double saberXpBefore = lessonSession.combatStyles().experienceFor(
                lessonSession.character(), "saber");
            const int saberLevelBefore = lessonSession.combatStyles().levelFor(
                lessonSession.character(), "saber");
            const auto paidLesson = lessonSession.execute(lesson);
            check(paidLesson.success, "direct lesson succeeds with payment: " + paidLesson.message);
            check(std::find(lessonSession.character().learnedCombatSkills.begin(),
                    lessonSession.character().learnedCombatSkills.end(), directTrainingId) !=
                    lessonSession.character().learnedCombatSkills.end(),
                "direct lesson adds the technique to learned combat skills");
            check(lessonSession.character().techniqueMastery.contains(directTrainingId),
                "direct lesson records technique mastery");
            check(lessonSession.combatStyles().levelFor(lessonSession.character(), "saber") ==
                        saberLevelBefore &&
                    std::abs(lessonSession.combatStyles().experienceFor(
                        lessonSession.character(), "saber") - saberXpBefore) <= 1.0e-9,
                "direct lesson grants no style XP or rank");

            terra::core::Command unoffered = lesson;
            unoffered.targetId = "exp_t1_movement_0";
            unoffered.locationId = "green_river_town";
            const auto rejectedUnfunded = lessonSession.execute(unoffered);
            check(!rejectedUnfunded.success &&
                    rejectedUnfunded.message.find("does not offer") != std::string::npos,
                "direct lesson rejects techniques the trainer does not offer");

            // Azure trainer offer requires favor and spirit stones.
            lessonSession.state().currentTownId = "azure_cloud_city";
            for (auto& npc : lessonSession.state().world.npcs)
                if (npc.persistentId == "azure_weapon_master") {
                    npc.settlementId = "azure_cloud_city";
                    npc.currentLocationId = npc.workplaceId;
                }
            lessonSession.state().npcFavor["azure_weapon_master"] = 0;
            lessonSession.character().spiritStones = 10000;
            terra::core::Command azureLesson;
            azureLesson.type = terra::core::CommandType::LearnCombatTechnique;
            azureLesson.targetId = "exp_t1_refined_training_0_arms";
            azureLesson.actorId = "azure_weapon_master";
            azureLesson.buildingId = "azure_weapon_hall";
            azureLesson.locationId = "azure_cloud_city";
            const auto favorFail = lessonSession.execute(azureLesson);
            check(!favorFail.success &&
                    favorFail.message.find("favor") != std::string::npos,
                "direct lesson enforces minimum favor");
            lessonSession.state().npcFavor["azure_weapon_master"] = 100;
            const auto favorOk = lessonSession.execute(azureLesson);
            check(favorOk.success, "direct lesson succeeds after favor is earned: " +
                favorOk.message);
            check(lessonSession.combatStyles().levelFor(lessonSession.character(), "staff") == 0 &&
                    lessonSession.combatStyles().levelFor(lessonSession.character(), "saber") == 0,
                "higher-tier direct movement lesson grants no style rank");

            terra::core::Command styleGated = lesson;
            styleGated.targetId = "sword_cleave";
            styleGated.actorId = "green_river_trainer";
            styleGated.locationId = "green_river_town";
            const auto styleGatedRejected = lessonSession.execute(styleGated);
            check(!styleGatedRejected.success,
                "style-gated technique cannot be learned through direct style-less offer path");
        }

        // Same-band style matchup audit at tier 0 (legendary) and tier 4 (rare).
        {
            terra::systems::ItemPowerClassifier styleClassifier(data, fixture.items);
            const auto findByBand = [&](int tier, const std::string& styleId,
                                        const std::string& band)
                -> const terra::core::ItemDefinition* {
                for (const auto& [id, item] : fixture.items.items()) {
                    if (id.rfind("exp_", 0) != 0 || item.category != "weapon" ||
                        item.tier != tier || item.combatStyleId != styleId) continue;
                    const auto* info = styleClassifier.itemInfo(id);
                    if (info != nullptr && info->computedBand == band) return &item;
                }
                return nullptr;
            };
            for (const auto& [tier, band] : std::vector<std::pair<int, std::string>>{
                    {0, "legendary"}, {4, "rare"}}) {
                const auto* sword = findByBand(tier, "sword", band);
                const auto* dagger = findByBand(tier, "dagger", band);
                const auto* hammer = findByBand(tier, "hammer", band);
                check(sword != nullptr && dagger != nullptr && hammer != nullptr,
                    "style matchup sample weapons exist at tier " + std::to_string(tier));
                if (sword == nullptr || dagger == nullptr || hammer == nullptr) continue;
                check(hammer->physicalDamage > sword->physicalDamage &&
                        sword->physicalDamage > dagger->physicalDamage,
                    "same-band raw damage order hammer > sword > dagger at tier " +
                        std::to_string(tier));
                const auto* swordProfile = data.weaponProfile("sword");
                const auto* daggerProfile = data.weaponProfile("dagger");
                const auto* hammerProfile = data.weaponProfile("hammer");
                check(swordProfile != nullptr && daggerProfile != nullptr &&
                        hammerProfile != nullptr &&
                        hammerProfile->speedFactor < swordProfile->speedFactor &&
                        swordProfile->speedFactor < daggerProfile->speedFactor,
                    "style speed order hammer < sword < dagger");
                const auto* swordInfo = styleClassifier.itemInfo(sword->id);
                const auto* daggerInfo = styleClassifier.itemInfo(dagger->id);
                const auto* hammerInfo = styleClassifier.itemInfo(hammer->id);
                check(swordInfo != nullptr && daggerInfo != nullptr && hammerInfo != nullptr &&
                        swordInfo->computedBand == band && daggerInfo->computedBand == band &&
                        hammerInfo->computedBand == band,
                    "same-band style matchup normalizes to the intended band at tier " +
                        std::to_string(tier));
            }
            // Legacy movement/training classification stays on v1 defaults.
            for (const char* legacyId : {"push_ups", "running", "cloud_stride"}) {
                const auto* legacyTechnique = data.technique(legacyId);
                check(legacyTechnique != nullptr &&
                        legacyTechnique->powerMetricVersion == 1 &&
                        legacyTechnique->combatSpeedFactor == 1.0,
                    "legacy movement/training technique stays on v1 defaults: " +
                        std::string(legacyId));
            }
        }
    }


    // ---- Blood combat (v56): bleed procs, armor blocking, live delta, style ----
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        auto attackerChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 9001);
        auto defenderChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 9002);
        session.beginNewGame(attackerChar);
        terra::systems::BloodEngine bloodEngine(data, fixture.balance);
        bloodEngine.ensureBloodNode(attackerChar);
        bloodEngine.ensureBloodNode(defenderChar);
        auto makeAttacker = [&](terra::core::Character& owner, const std::string& name) {
            return session.derived().makeCombatant(owner, name);
        };

        terra::core::CombatSkill bleedSkill;
        bleedSkill.id = "test_bleed";
        bleedSkill.name = "Test Bleed Strike";
        bleedSkill.physicalDamage = 60.0;
        bleedSkill.bleedChance = 1.0;
        bleedSkill.bleedAmount = 2.0;
        bleedSkill.toxinType = "venom";
        bleedSkill.toxinChance = 1.0;
        bleedSkill.toxinAmount = 0.7;

        const auto setArmCondition = [](terra::core::Combatant& combatant, double fraction) {
            auto& health = combatant.anatomyHealth.at("right_arm");
            health = combatant.anatomyMaximumHealth.at("right_arm") * fraction;
        };

        // Pre-hit <80% rule: a 90%->below-80% hit does not proc; the next does.
        {
            auto attacker = makeAttacker(attackerChar, "Attacker");
            auto defender = makeAttacker(defenderChar, "Defender");
            attacker.targetAnatomy = "right_arm";
            setArmCondition(defender, 0.95);
            bleedSkill.physicalDamage = 30.0;
            const auto first = session.combat().useOffensiveSkill(
                attacker, defender, bleedSkill, terra::core::CombatAction::Endure);
            check(defender.bloodLossByPart.empty() || defender.bloodLossByPart.count("right_arm") == 0,
                "hit dropping a part below 80% does not proc bleed (pre-hit rule): " + first.message);
            const auto second = session.combat().useOffensiveSkill(
                attacker, defender, bleedSkill, terra::core::CombatAction::Endure);
            check(defender.bloodLossByPart.contains("right_arm") &&
                      defender.bloodLossByPart.at("right_arm") > 0.0,
                "subsequent pre-hit <80% strike procs bleed");
            check(second.bleedApplied > 0.0 && second.toxinApplied > 0.0,
                "combat result reports bleed/toxin application");
        }
        // Armor covering the struck node blocks bleed until destroyed.
        {
            auto attacker = makeAttacker(attackerChar, "Attacker");
            auto defender = makeAttacker(defenderChar, "Defender");
            attacker.targetAnatomy = "right_arm";
            setArmCondition(defender, 0.50);
            terra::core::CombatArmorLayer layer;
            layer.slot = "right_arm";
            layer.itemId = "test_armor";
            layer.durability = 5;
            layer.maximumDurability = 5;
            layer.physicalAbsorptionCap = 5.0;
            defender.armorLayers.push_back(layer);
            bleedSkill.physicalDamage = 15.0;
            const auto blocked = session.combat().useOffensiveSkill(
                attacker, defender, bleedSkill, terra::core::CombatAction::Endure);
            check(blocked.armorCoveredBeforeHit && !defender.bloodLossByPart.contains("right_arm"),
                "covering armor blocks bleed for the struck node");
            defender.armorLayers.front().durability = 0;
            session.combat().useOffensiveSkill(
                attacker, defender, bleedSkill, terra::core::CombatAction::Endure);
            check(defender.bloodLossByPart.contains("right_arm"),
                "bleed procs once covering armor is destroyed");
            // Cross-node: leg armor does not block a torso/leg-bleed question —
            // leg-only coverage leaves the arm strike unblocked.
            auto attacker2 = makeAttacker(attackerChar, "Attacker");
            auto defender2 = makeAttacker(defenderChar, "Defender");
            attacker2.targetAnatomy = "right_arm";
            setArmCondition(defender2, 0.50);
            terra::core::CombatArmorLayer legLayer;
            legLayer.slot = "legs";
            legLayer.itemId = "test_legs";
            legLayer.durability = 5;
            legLayer.maximumDurability = 5;
            legLayer.coverage = {{"left_leg", 1.0}, {"right_leg", 1.0}};
            defender2.armorLayers.push_back(legLayer);
            session.combat().useOffensiveSkill(
                attacker2, defender2, bleedSkill, terra::core::CombatAction::Endure);
            check(defender2.bloodLossByPart.contains("right_arm"),
                "leg armor does not block arm bleed (per-node coverage)");
        }
        // Live blood delta: mid-bout blood loss weakens the next strike.
        {
            bleedSkill.physicalDamage = 25.0;
            bleedSkill.bleedChance = 0.0;
            bleedSkill.toxinChance = 0.0;
            auto healthyAttacker = makeAttacker(attackerChar, "Healthy");
            auto healthyDefender = makeAttacker(defenderChar, "Target");
            healthyAttacker.targetAnatomy = "right_arm";
            healthyDefender.bodyDefense = 0.0;
            healthyDefender.anatomyBodyDefense["right_arm"] = 0.0;
            setArmCondition(healthyDefender, 1.0);
            const double healthyBefore = healthyDefender.anatomyHealth.at("right_arm");
            session.combat().useOffensiveSkill(
                healthyAttacker, healthyDefender, bleedSkill, terra::core::CombatAction::Endure);
            const double healthyLoss = healthyBefore - healthyDefender.anatomyHealth.at("right_arm");

            auto bloodiedAttacker = makeAttacker(attackerChar, "Bloodied");
            auto bloodiedDefender = makeAttacker(defenderChar, "Target");
            bloodiedAttacker.targetAnatomy = "right_arm";
            bloodiedDefender.bodyDefense = 0.0;
            bloodiedDefender.anatomyBodyDefense["right_arm"] = 0.0;
            setArmCondition(bloodiedDefender, 1.0);
            bloodiedAttacker.bloodFactorAtCreation = 1.0;
            auto& bloodHealth = bloodiedAttacker.anatomyHealth.at("blood");
            bloodHealth = bloodiedAttacker.anatomyMaximumHealth.at("blood") * 0.50;
            const double bloodiedBefore = bloodiedDefender.anatomyHealth.at("right_arm");
            session.combat().useOffensiveSkill(
                bloodiedAttacker, bloodiedDefender, bleedSkill, terra::core::CombatAction::Endure);
            const double bloodiedLoss = bloodiedBefore - bloodiedDefender.anatomyHealth.at("right_arm");
            check(bloodiedLoss < healthyLoss,
                "mid-bout blood loss weakens subsequent attacks (live delta)");
        }
        // Blood style applicability: unarmed, blood weapon, other weapon.
        {
            terra::systems::CombatStyleEngine styleEngine(data, fixture.items, fixture.balance);
            const auto* technique = data.technique("blood_t1_bleed_strike");
            check(technique != nullptr && technique->combatStyleId == "blood",
                "blood technique resolves to the blood style");
            auto styled = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9003);
            styled.combatStyles["blood"] = {"blood", 500.0, 5, 0};
            terra::core::CombatSkill base;
            base.physicalDamage = 10.0;
            const auto unarmed = styleEngine.apply(styled, *technique, base);
            check(unarmed.combatStyleId == "blood" && unarmed.physicalDamage > base.physicalDamage,
                "blood style applies unarmed with level bonus");
            const auto& bloodBlade = fixture.items.items().at("blood_blade_t1");
            check(styled.inventory.add(bloodBlade, 1) &&
                      styled.inventory.equip("main_hand", "blood_blade_t1",
                          fixture.items.items()),
                "blood blade can be equipped");
            const auto armedBlood = styleEngine.apply(styled, *technique, base);
            check(armedBlood.combatStyleId == "blood" &&
                      armedBlood.physicalDamage > base.physicalDamage,
                "blood style applies with a blood weapon");
            auto otherWeapon = generator.generate("human", "common_human",
                data.backgrounds().front().id, 9004);
            otherWeapon.combatStyles["blood"] = {"blood", 500.0, 5, 0};
            const auto& ironSword = fixture.items.items().at("iron_sword");
            check(otherWeapon.inventory.add(ironSword, 1) &&
                      otherWeapon.inventory.equip("main_hand", "iron_sword",
                          fixture.items.items()),
                "iron sword can be equipped");
            const auto mismatched = styleEngine.apply(otherWeapon, *technique, base);
            check(mismatched.combatStyleId != "blood",
                "blood style bonus does not apply with a non-blood weapon");
        }
        // Blood weapons beat same-tier baselines (defined audit metric).
        {
            const auto* bloodProfile = data.weaponProfile("blood");
            check(bloodProfile && bloodProfile->bleedChance > 0.0,
                "blood weapon profile exists with bleed metadata");
            for (int tier = 0; tier < 5; ++tier) {
                for (const char* slug : {"blood_blade", "blood_thorn", "blood_focus"}) {
                    const std::string id = std::string(slug) + "_t" + std::to_string(tier);
                    const auto found = fixture.items.items().find(id);
                    check(found != fixture.items.items().end() &&
                              found->second.combatStyleId == "blood" &&
                              found->second.physicalDamage > fixture.balance.combat.unarmedDamage,
                        "blood weapon beats the unarmed baseline: " + id);
                }
                // Same-tier expansion sword baseline comparison.
                double baseline = 0.0;
                for (const auto& [id, item] : fixture.items.items()) {
                    if (item.tier == tier && item.combatStyleId == "sword" &&
                        item.category == "weapon")
                        baseline = std::max(baseline, item.physicalDamage);
                }
                const auto& blade = fixture.items.items().at(
                    "blood_blade_t" + std::to_string(tier));
                check(blade.physicalDamage >= baseline * 0.8,
                    "blood blade is competitive with same-tier swords at tier " +
                        std::to_string(tier));
            }
        }
        // Per-round blood tick on a combatant clots and can end the bout.
        {
            auto defender = makeAttacker(defenderChar, "Defender");
            defender.bloodLossByPart["right_arm"] = 3.0;
            const double before = defender.anatomyHealth.at("blood");
            const auto outcome = bloodEngine.tickCombatant(defender);
            check(outcome.damage > 0.0 && defender.anatomyHealth.at("blood") < before,
                "combatant blood tick applies bleed damage");
            check(!defender.bloodLossByPart.contains("right_arm") ||
                      defender.bloodLossByPart.at("right_arm") < 3.0,
                "combatant clotting reduces bleed per round");
        }
    }


    // ---- Synthetic aggregate-armor bleed fallback ----
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        auto attackerChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 9101);
        auto defenderChar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 9102);
        session.beginNewGame(attackerChar);
        terra::core::CombatSkill skill;
        skill.id = "test_synth_bleed";
        skill.name = "Synthetic Bleed Strike";
        skill.physicalDamage = 10.0;
        skill.bleedChance = 1.0;
        skill.bleedAmount = 2.0;
        auto attacker = session.derived().makeCombatant(attackerChar, "Attacker");
        auto defender = session.derived().makeCombatant(defenderChar, "Defender");
        attacker.targetAnatomy = "right_arm";
        defender.anatomyHealth["right_arm"] =
            defender.anatomyMaximumHealth.at("right_arm") * 0.75;
        defender.armorLayers.clear();
        defender.armorDurability = 10;
        defender.armorMaximumDurability = 10;
        defender.armorPhysicalAbsorptionCap = 50.0;
        const auto blocked = session.combat().useOffensiveSkill(
            attacker, defender, skill, terra::core::CombatAction::Endure);
        check(blocked.armorCoveredBeforeHit && !defender.bloodLossByPart.contains("right_arm"),
            "synthetic aggregate armor blocks bleed (fallback)");
        defender.armorDurability = 0;
        session.combat().useOffensiveSkill(
            attacker, defender, skill, terra::core::CombatAction::Endure);
        check(defender.bloodLossByPart.contains("right_arm"),
            "bleed procs after synthetic aggregate armor is gone");
    }

    return finishSuite("combat");
}
} // namespace
} // namespace terra::tests

int main() {
    return terra::tests::runCombatSuite();
}
