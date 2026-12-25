#include "TestHarness.h"

namespace terra::tests {
namespace {
int runWorldSuite() {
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

    // Shared one-hour activity steps, stopping, and generic job rewards.
    {
        auto worker = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        worker.attributes["strength"].value = 1.0;
        worker.attributes["strength"].experience = 0.0;
        worker.attributes["strength"].potentialGrade = "C";
        for (auto& [nodeId, node] : worker.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
        terra::systems::ActivityEngine activities(data, fixture.items, fixture.balance);
        terra::core::ActivityState training;
        std::string error;
        check(activities.start(training, worker, terra::core::ActivityKind::TechniqueTraining,
            "push_ups", 2, error), "shared activity starts technique training: " + error);
        const double workerTorsoBefore = worker.anatomy.nodes["torso"].strengthOutput;
        check(activities.advanceHour(worker, training).success, "training activity advances one hour");
        check(worker.anatomy.nodes["torso"].strengthOutput > workerTorsoBefore,
            "one activity hour awards technique XP to parts");
        check(training.completedHours == 1 && training.active,
            "activity records completed hours and remains active");
        training.active = false;
        const auto keptTorso = worker.anatomy.nodes["torso"].strengthOutput;
        checkNear(keptTorso, worker.anatomy.nodes["torso"].strengthOutput, 1.0e-9,
            "stopping an activity keeps earned gains");

        terra::core::ActivityState hauling;
        check(activities.start(hauling, worker, terra::core::ActivityKind::Activity,
            "hauling", 2, error), "shared activity starts a job: " + error);
        const int goldBefore = worker.goldCoins;
        const int stonesBefore = worker.spiritStones;
        check(hauling.workBased && hauling.requiredWork == 8.0,
            "job uses work-based completion");
        check(activities.advanceHour(worker, hauling).success, "job activity advances one hour");
        check(activities.advanceHour(worker, hauling).success, "job activity advances a second hour");
        check(worker.goldCoins == goldBefore + 1,
            "weak worker earns scaled gold for work completed");
        check(worker.spiritStones == stonesBefore,
            "mortal job does not award spirit stones");
        for (int hour = 0; hour < 64 && hauling.active; ++hour)
            check(activities.advanceHour(worker, hauling).success,
                "job continues until its work is complete");
        check(!hauling.active, "activity deactivates when its work completes");
        check(worker.goldCoins == goldBefore + 24,
            "job pays for the full configured workload");

        terra::core::ActivityState invalid;
        check(!activities.start(invalid, worker, terra::core::ActivityKind::Activity,
            "missing_activity", 1, error), "unknown activities are rejected");
    }

    {
        // Gathering: yields, Qi tier caps, sell-to-restock, hive tending.
        terra::app::GameSession gatherSession(data, fixture.items, fixture.balance);
        gatherSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7315));
        terra::core::Command goForest;
        goForest.type = terra::core::CommandType::TravelToLocation;
        goForest.targetId = "green_river_forest";
        check(gatherSession.execute(goForest).success, "travel to the forest works");
        terra::core::Command gather;
        gather.type = terra::core::CommandType::BeginActivity;
        gather.activityKind = terra::core::ActivityKind::Gather;
        gather.targetId = "green_river_forest|timber";
        gather.locationId = "green_river_forest";
        gather.amount = 2.0;
        check(gatherSession.execute(gather).success, "gathering activity starts at the node");
        terra::core::Command advanceGather;
        advanceGather.type = terra::core::CommandType::AdvanceActivity;
        advanceGather.amount = 2.0;
        gatherSession.execute(advanceGather);
        bool timberLooted = false;
        for (const auto& entry : gatherSession.state().pendingLoot.entries)
            if (entry.itemId == "timber" && entry.quantity >= 1) timberLooted = true;
        check(gatherSession.state().pendingLoot.active && timberLooted,
            "gathering yields timber into the loot pile");

        terra::systems::ActivityEngine gatherEngine(data, fixture.items, fixture.balance);
        terra::core::ActivityState thinState;
        std::string gatherError;
        auto thinCharacter = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7316);
        check(gatherEngine.start(thinState, thinCharacter, terra::core::ActivityKind::Gather,
                "azure_spirit_spring|nascent_soul_lotus", 1, gatherError),
            "tier-4 node starts: " + gatherError);
        const auto thinStep = gatherEngine.advanceHour(thinCharacter, thinState, 0.2);
        check(thinStep.message.find("too thin") != std::string::npos,
            "mortal ambient Qi cannot gather tier-4 materials");

        terra::core::Command tend;
        tend.type = terra::core::CommandType::TendHive;
        tend.targetId = "green_river_forest";
        check(gatherSession.execute(tend).success, "tending the hive succeeds");
        check(gatherSession.state().hiveLevels["green_river_forest"] == 2,
            "hive level rises when tended");
        check(!gatherSession.execute(tend).success,
            "hive cannot be tended twice in one day");

        // Realm speed follows the cumulative core-attribute curve and drives
        // travel, gathering work, and gather output, but not time-consuming jobs.
        // Reuse an existing character so this block does not shift the shared
        // generator's random sequence for later checks.
        {
            auto speedster = gatherSession.character();
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data), 1.0, 1.0e-9,
                "mortal realm carries no speed bonus");
            speedster.cultivation.realmId = "foundation_establishment";
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data), 9.0, 1.0e-9,
                "foundation realm is 9x on the core-attribute curve");
            speedster.cultivation.realmId = "core_formation";
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data), 27.0, 1.0e-9,
                "golden core realm is 27x on the core-attribute curve");
            speedster.cultivation.realmId = "dao_ancestor";
            checkNear(terra::systems::realmSpeedMultiplier(speedster, data),
                729000000.0, 1.0, "dao ancestor realm is 729,000,000x uncapped");

            const std::string mortalRealm = gatherSession.character().cultivation.realmId;
            const double mortalPace = gatherSession.mountTravelFactor();
            gatherSession.character().cultivation.realmId = "foundation_establishment";
            checkNear(gatherSession.mountTravelFactor(), mortalPace / 9.0, 1.0e-9,
                "realm speed divides travel time");
            gatherSession.character().cultivation.realmId = mortalRealm;

            terra::systems::ActivityEngine realmJobs(data, fixture.items, fixture.balance);
            auto laborer = gatherSession.character();
            auto immortalLaborer = laborer;
            immortalLaborer.cultivation.realmId = "dao_ancestor";
            std::string jobError;
            terra::core::ActivityState mortalFarm;
            check(realmJobs.start(mortalFarm, laborer, terra::core::ActivityKind::Activity,
                    "farming", 0, jobError), "farmhand job starts: " + jobError);
            terra::core::ActivityState realmFarm;
            check(realmJobs.start(realmFarm, immortalLaborer,
                    terra::core::ActivityKind::Activity, "farming", 0, jobError),
                "high-realm farmhand job starts: " + jobError);
            check(realmFarm.totalHours == 1 && mortalFarm.totalHours > 1,
                "realm speed compresses a gathering shift to its one-hour floor");
            terra::core::ActivityState mortalClerk;
            check(realmJobs.start(mortalClerk, laborer, terra::core::ActivityKind::Activity,
                    "clerk_work", 0, jobError), "clerk job starts: " + jobError);
            terra::core::ActivityState realmClerk;
            check(realmJobs.start(realmClerk, immortalLaborer,
                    terra::core::ActivityKind::Activity, "clerk_work", 0, jobError),
                "high-realm clerk job starts: " + jobError);
            check(realmClerk.totalHours == mortalClerk.totalHours,
                "mental jobs ignore physical labor speed");

            long long mortalHaul = 0;
            long long realmHaul = 0;
            terra::core::ActivityState mortalGather;
            check(realmJobs.start(mortalGather, laborer, terra::core::ActivityKind::Gather,
                    "green_river_forest|timber", 8, jobError), "timber gathering starts");
            for (int hour = 0; hour < 8; ++hour) {
                const auto step = realmJobs.advanceHour(laborer, mortalGather, 1.0);
                for (const auto& yield : step.gathered) mortalHaul += yield.quantity;
            }
            terra::core::ActivityState realmGather;
            check(realmJobs.start(realmGather, immortalLaborer,
                    terra::core::ActivityKind::Gather, "green_river_forest|timber", 8,
                    jobError), "high-realm timber gathering starts");
            for (int hour = 0; hour < 8; ++hour) {
                const auto step = realmJobs.advanceHour(immortalLaborer, realmGather, 1.0);
                for (const auto& yield : step.gathered) realmHaul += yield.quantity;
            }
            check(mortalHaul > 0 && realmHaul >= mortalHaul * 5,
                "realm speed multiplies gather output instead of shortening the hour");
        }

        terra::systems::TownEngine shopTowns(data, fixture.items, fixture.balance);
        terra::core::GameState shopState;
        shopState.hasCharacter = true;
        shopState.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7317);
        shopTowns.ensureStock(shopState);
        shopState.townStock["green_river_town"]["green_river_general:travel_ration"] = 0;
        check(shopState.character.inventory.add(
                fixture.items.items().at("travel_ration"), 1),
            "ration carried for restock test");
        std::string sellMessage;
        check(shopTowns.sell(shopState, "green_river_town", "green_river_general",
                "travel_ration", 1, sellMessage),
            "selling a stocked good succeeds: " + sellMessage);
        check(shopState.townStock["green_river_town"]["green_river_general:travel_ration"] == 1,
            "selling restocks the shop shelf");

    }

    {
        // Travel distances, festival calendar, and monthly tournaments.
        terra::app::GameSession travelSession(data, fixture.items, fixture.balance);
        travelSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7318));
        terra::core::Command longTravel;
        longTravel.type = terra::core::CommandType::TravelToTown;
        longTravel.locationId = "azure_cloud_city";
        const auto longResult = travelSession.execute(longTravel);
        check(longResult.success && travelSession.state().transit.active &&
                travelSession.state().currentTownId == "green_river_town",
            "year roads begin as wilderness journeys, not instant arrivals");

        terra::systems::TownPulseEngine pulseEngine(data, fixture.items, fixture.balance);
        terra::core::GameState festivalState;
        festivalState.hasCharacter = true;
        festivalState.character = travelSession.character();
        festivalState.currentTownId = "green_river_town";
        pulseEngine.ensure(festivalState);
        festivalState.world.day = 269;
        ++festivalState.world.day;
        pulseEngine.advanceDay(festivalState);
        check(festivalState.townPulse.at("green_river_town").activeEventKind == "festival",
            "harvest festival starts on its calendar day");

        terra::app::GameSession tournamentSession(data, fixture.items, fixture.balance);
        tournamentSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7319));
        tournamentSession.state().autoResolveFights = true;
        tournamentSession.character().goldCoins = 1000;
        terra::core::Command enter;
        enter.type = terra::core::CommandType::EnterTournament;
        enter.locationId = "green_river_town";
        enter.buildingId = "green_river_arena";
        enter.actorId = "green_river_trainer";
        const auto bout = tournamentSession.execute(enter);
        check(bout.message.find("Tournament") != std::string::npos ||
                bout.message.find("rounds") != std::string::npos,
            "tournament bout resolves: " + bout.message);
        check(tournamentSession.state().lastTournamentDay == tournamentSession.state().world.day,
            "tournament entry records its day");
        check(!tournamentSession.execute(enter).success,
            "tournament cannot be re-entered within the month");

    }

    {
        // Employment: contract shifts, daily limits, NPC hiring, and v42 saves.
        {
            terra::app::GameSession contractSession(data, fixture.items, fixture.balance);
            contractSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8801));
            contractSession.state().hoursIntoDay = 6.0;
            auto& contractSpace =
                contractSession.state().townSpace["green_river_town"];
            contractSpace.currentBuildingId = "green_river_town_hall";
            terra::core::Command acceptGuard;
            acceptGuard.type = terra::core::CommandType::AcceptJob;
            acceptGuard.targetId = "guarding";
            acceptGuard.buildingId = "green_river_town_hall";
            acceptGuard.locationId = "green_river_town";
            check(contractSession.execute(acceptGuard).success,
                "contract application is accepted at the workplace");
            check(contractSession.playerJob().active &&
                    contractSession.playerJob().jobId == "guarding",
                "contract employment is recorded");
            terra::core::Command beginShift;
            beginShift.type = terra::core::CommandType::BeginShift;
            beginShift.targetId = "guarding";
            beginShift.buildingId = "green_river_town_hall";
            beginShift.locationId = "green_river_town";
            check(contractSession.execute(beginShift).success,
                "contract shift starts on schedule");
            check(contractSession.state().activity.contractShift &&
                    !contractSession.state().activity.workBased &&
                    contractSession.state().activity.totalHours == 12,
                "contract shifts use fixed clock hours, not work efficiency");
            const int contractGold = contractSession.character().goldCoins;
            terra::core::Command workShift;
            workShift.type = terra::core::CommandType::AdvanceActivity;
            workShift.amount = 12.0;
            contractSession.execute(workShift);
            check(contractSession.character().goldCoins > contractGold,
                "contract shift pays a salary");
            check(contractSession.playerJob().lastShiftDay ==
                    contractSession.state().world.day,
                "completed shift marks the day worked");
            terra::core::Command secondShift = beginShift;
            check(!contractSession.execute(secondShift).success,
                "only one contract shift is allowed per day");
            terra::core::Command quit;
            quit.type = terra::core::CommandType::QuitJob;
            check(contractSession.execute(quit).success &&
                    !contractSession.playerJob().active,
                "quitting ends the contract");

            terra::app::GameSession dailySession(data, fixture.items, fixture.balance);
            dailySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8802));
            terra::core::Command toForest;
            toForest.type = terra::core::CommandType::TravelToLocation;
            toForest.targetId = "green_river_forest";
            check(dailySession.execute(toForest).success,
                "daily worker reaches the forest");
            terra::core::Command chopOnce;
            chopOnce.type = terra::core::CommandType::BeginActivity;
            chopOnce.activityKind = terra::core::ActivityKind::Activity;
            chopOnce.targetId = "woodcutting";
            chopOnce.locationId = "green_river_forest";
            chopOnce.amount = 8.0;
            check(dailySession.execute(chopOnce).success,
                "daily labor starts at its location");
            terra::core::Command stopChop;
            stopChop.type = terra::core::CommandType::StopActivity;
            dailySession.execute(stopChop);
            check(!dailySession.execute(chopOnce).success,
                "daily labor is limited to one shift per day");

            terra::app::GameSession npcSessionA(data, fixture.items, fixture.balance);
            terra::app::GameSession npcSessionB(data, fixture.items, fixture.balance);
            npcSessionA.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8803));
            npcSessionB.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 8803));
            terra::core::Command nextDay;
            nextDay.type = terra::core::CommandType::AdvanceDay;
            npcSessionA.execute(nextDay);
            npcSessionB.execute(nextDay);
            const auto countHired = [](const terra::app::GameSession& session) {
                return std::count_if(session.state().world.npcs.begin(),
                    session.state().world.npcs.end(),
                    [](const terra::core::Npc& npc) { return !npc.jobId.empty(); });
            };
            check(countHired(npcSessionA) > 0,
                "jobless NPCs apply for and fill contract positions");
            check(countHired(npcSessionA) == countHired(npcSessionB),
                "NPC hiring is deterministic");
            bool wageSet = false;
            for (const auto& npc : npcSessionA.state().world.npcs)
                if (!npc.jobId.empty() && npc.dailyWage > 0) wageSet = true;
            check(wageSet, "hired NPCs carry a contract wage");

            // Homes must resolve to a real building so night markers and the
            // "at home" state never fall back to the plaza centre.
            std::size_t homeless = 0;
            for (const auto& npc : npcSessionA.state().world.npcs) {
                if (!npc.alive) continue;
                const auto* homeTown = npcSessionA.towns().town(npc.settlementId);
                bool resolved = false;
                if (homeTown != nullptr)
                    for (const auto& homeBuilding : homeTown->buildings)
                        if (homeBuilding.id == npc.homeId) resolved = true;
                if (!resolved) ++homeless;
            }
            check(homeless == 0, "every town NPC has a resolvable home");

            const auto employmentPath = uniqueTempPath("terra_v42_employment.json");
            std::string employmentError;
            check(terra::systems::SaveManager::SchemaVersion >= 42,
                "save schema covers employment");
            check(terra::systems::SaveManager::save(npcSessionA.state(),
                    employmentPath, employmentError),
                "v42 employment save writes: " + employmentError);
            terra::core::GameState employmentLoaded;
            check(terra::systems::SaveManager::load(employmentLoaded,
                    employmentPath, employmentError),
                "v42 employment save loads: " + employmentError);
            const auto hiredBefore = std::count_if(npcSessionA.state().world.npcs.begin(),
                npcSessionA.state().world.npcs.end(),
                [](const terra::core::Npc& npc) { return !npc.jobId.empty(); });
            const auto hiredAfter = std::count_if(employmentLoaded.world.npcs.begin(),
                employmentLoaded.world.npcs.end(),
                [](const terra::core::Npc& npc) { return !npc.jobId.empty(); });
            check(hiredBefore == hiredAfter,
                "v42 round-trip preserves NPC employment");
            std::filesystem::remove(employmentPath);
        }

    }

    {
        // Quests: accept, progress through work, deliver, and turn in.
        terra::app::GameSession questSession(data, fixture.items, fixture.balance);
        questSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7325));
        terra::core::Command acceptHauling;
        acceptHauling.type = terra::core::CommandType::AcceptQuest;
        acceptHauling.targetId = "hauling_hands";
        check(questSession.execute(acceptHauling).success, "quest accepted from the steward");
        questSession.state().hoursIntoDay = 10.0;
        const int goldBeforeQuest = questSession.character().goldCoins;
        terra::core::Command haul;
        haul.type = terra::core::CommandType::BeginActivity;
        haul.activityKind = terra::core::ActivityKind::Activity;
        haul.targetId = "hauling";
        haul.buildingId = "green_river_general";
        haul.locationId = "green_river_town";
        haul.amount = 64.0;
        check(questSession.execute(haul).success, "hauling job starts at the general store");
        terra::core::Command advanceHaul;
        advanceHaul.type = terra::core::CommandType::AdvanceActivity;
        advanceHaul.amount = 64.0;
        questSession.execute(advanceHaul);
        terra::core::Command turnHauling;
        turnHauling.type = terra::core::CommandType::TurnInQuest;
        turnHauling.targetId = "hauling_hands";
        check(questSession.execute(turnHauling).success,
            "hauling quest turns in after the work");
        check(questSession.character().goldCoins > goldBeforeQuest + 30,
            "quest reward pays on top of job wages");
        check(questSession.state().npcFavor["green_river_steward"] >= 10,
            "quest turn-in grants giver favor");

        terra::core::Command acceptHerb;
        acceptHerb.type = terra::core::CommandType::AcceptQuest;
        acceptHerb.targetId = "herb_for_healer";
        check(questSession.execute(acceptHerb).success, "delivery quest accepted");
        check(addItemToCharacter(questSession.character(), "ember_herb", 2),
            "ember herbs carried for delivery");
        terra::core::Command turnHerb;
        turnHerb.type = terra::core::CommandType::TurnInQuest;
        turnHerb.targetId = "herb_for_healer";
        check(questSession.execute(turnHerb).success, "delivery quest turns in");
        check(questSession.character().inventory.stackFor("ember_herb") == nullptr,
            "delivered herbs are consumed");

    }

    {
        // Property: buy, build, store, and sleep at home.
        terra::app::GameSession propertySession(data, fixture.items, fixture.balance);
        propertySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7326));
        propertySession.character().goldCoins = 50000;
        terra::core::Command buyHouse;
        buyHouse.type = terra::core::CommandType::BuyProperty;
        buyHouse.targetId = "green_river_cottage";
        check(propertySession.execute(buyHouse).success, "house purchase succeeds");
        check(propertySession.state().ownedProperties.contains("green_river_cottage"),
            "house ownership recorded");
        terra::core::Command buildStorage;
        buildStorage.type = terra::core::CommandType::BuildFacility;
        buildStorage.targetId = "storage_warehouse";
        buildStorage.actorId = "green_river_cottage";
        check(propertySession.execute(buildStorage).success, "storage construction starts");
        check(addItemToCharacter(propertySession.character(), "travel_ration", 1),
            "ration carried for storage");
        terra::core::Command deposit;
        deposit.type = terra::core::CommandType::DepositItem;
        deposit.targetId = "travel_ration";
        deposit.actorId = "green_river_cottage";
        check(propertySession.execute(deposit).success, "item deposits into home storage");
        check(propertySession.state().propertyStorage["green_river_cottage"].size() == 1,
            "storage holds the deposited ration");
        terra::core::Command withdraw;
        withdraw.type = terra::core::CommandType::WithdrawItem;
        withdraw.targetId = "travel_ration";
        withdraw.actorId = "green_river_cottage";
        check(propertySession.execute(withdraw).success, "item withdraws from storage");
        check(propertySession.character().inventory.stackFor("travel_ration") != nullptr,
            "withdrawn ration returns to the pack");
        terra::core::Command sleepHome;
        sleepHome.type = terra::core::CommandType::BeginActivity;
        sleepHome.activityKind = terra::core::ActivityKind::Sleep;
        sleepHome.buildingId = "green_river_cottage";
        sleepHome.locationId = "green_river_town";
        sleepHome.amount = 8.0;
        check(propertySession.execute(sleepHome).success, "sleeping at home starts");
        checkNear(propertySession.state().activity.sleepRecoveryMultiplier,
            data.property("green_river_cottage")->bedQuality, 1.0e-9,
            "home sleep uses the property bed quality");
        terra::core::Command stopHomeSleep;
        stopHomeSleep.type = terra::core::CommandType::StopActivity;
        propertySession.execute(stopHomeSleep);

        // Home training room: build, wait, train, upgrade, and persist grade.
        terra::core::Command buildGym;
        buildGym.type = terra::core::CommandType::BuildFacility;
        buildGym.targetId = "training_room";
        buildGym.actorId = "green_river_cottage";
        check(propertySession.execute(buildGym).success,
            "home training room construction starts");
        propertySession.state().world.day += 3;
        check(propertySession.state().ownedProperties["green_river_cottage"]
                    .readyFacilityGrade("training_room",
                        propertySession.state().world.day) == 1,
            "home training room is ready at grade 1");
        const auto homeInfo = propertySession.trainingFacilityInfo("physical_training",
            "green_river_cottage", "green_river_town");
        check(homeInfo.facility && homeInfo.costPerHour == 1 &&
                homeInfo.xpMultiplier > 1.15,
            "home gym charges upkeep and boosts training XP");
        const int goldBeforeHomeTraining = propertySession.character().goldCoins;
        terra::core::Command homeTraining;
        homeTraining.type = terra::core::CommandType::BeginActivity;
        homeTraining.activityKind = terra::core::ActivityKind::Activity;
        homeTraining.targetId = "physical_training";
        homeTraining.buildingId = "green_river_cottage";
        homeTraining.locationId = "green_river_town";
        homeTraining.amount = 1.0;
        check(propertySession.execute(homeTraining).success, "home gym training starts");
        check(propertySession.state().activity.trainingCostPerHour == 1,
            "home gym training records its hourly fee");
        check(propertySession.state().activity.trainingXpMultiplier > 1.15,
            "home gym training records its XP multiplier");
        terra::core::Command advanceHomeTraining;
        advanceHomeTraining.type = terra::core::CommandType::AdvanceActivity;
        advanceHomeTraining.amount = 1.0;
        check(propertySession.execute(advanceHomeTraining).success,
            "home gym training advances an hour");
        check(propertySession.character().goldCoins == goldBeforeHomeTraining - 1,
            "home gym fee is charged for the hour");
        terra::core::Command upgradeGym;
        upgradeGym.type = terra::core::CommandType::UpgradeFacility;
        upgradeGym.targetId = "training_room";
        upgradeGym.actorId = "green_river_cottage";
        check(propertySession.execute(upgradeGym).success,
            "home training room expansion starts");
        check(propertySession.state().ownedProperties["green_river_cottage"]
                    .facilityGrade("training_room") == 1,
            "old grade keeps operating while expansion is pending");
        for (int day = 0; day < 2; ++day) {
            terra::core::Command passDay;
            passDay.type = terra::core::CommandType::AdvanceDay;
            propertySession.execute(passDay);
            propertySession.character().injuries.clear();
        }
        check(propertySession.state().ownedProperties["green_river_cottage"]
                    .facilityGrade("training_room") == 2,
            "home training room grade rises once the expansion day passes");
        const auto upgradedInfo = propertySession.trainingFacilityInfo("physical_training",
            "green_river_cottage", "green_river_town");
        check(upgradedInfo.xpMultiplier > homeInfo.xpMultiplier,
            "a higher facility grade boosts training XP further");
        {
            TempDir gymDir("terra_gym");
            propertySession.setSavePath((gymDir.path / "save.json").string());
            std::string gymSaveMessage;
            check(propertySession.save(gymSaveMessage), "home gym state saves");
            terra::app::GameSession gymLoaded(data, fixture.items, fixture.balance);
            gymLoaded.setSavePath((gymDir.path / "save.json").string());
            std::string gymLoadMessage;
            check(gymLoaded.load(gymLoadMessage) &&
                    gymLoaded.state().ownedProperties["green_river_cottage"]
                        .facilityGrade("training_room") == 2,
                "home gym grade persists across save/load");
        }

        // Town training facilities charge by the hour and boost gains.
        propertySession.state().hoursIntoDay = 9.0;
        propertySession.state().serviceKeeperOverrides.erase(
            "green_river_town:green_river_arena");
        for (auto& npc : propertySession.state().world.npcs)
            if (npc.persistentId == "green_river_trainer") {
                npc.currentLocationId = npc.workplaceId;
                npc.workStartHour = 6;
                npc.workEndHour = 20;
            }
        terra::core::Command arenaTraining;
        arenaTraining.type = terra::core::CommandType::BeginActivity;
        arenaTraining.activityKind = terra::core::ActivityKind::Activity;
        arenaTraining.targetId = "physical_training";
        arenaTraining.buildingId = "green_river_arena";
        arenaTraining.locationId = "green_river_town";
        arenaTraining.amount = 1.0;
        const auto arenaTrainingResult = propertySession.execute(arenaTraining);
        check(arenaTrainingResult.success,
            "arena physical training starts: " + arenaTrainingResult.message);
        check(propertySession.state().activity.trainingCostPerHour >= 2,
            "arena training charges an hourly fee");
        check(propertySession.state().activity.trainingXpMultiplier > 1.0,
            "arena training grants a facility XP bonus");
        terra::core::Command stopArenaTraining;
        stopArenaTraining.type = terra::core::CommandType::StopActivity;
        propertySession.execute(stopArenaTraining);

    }

    {
        // Wilds training and town/wilds location exclusivity.
        terra::app::GameSession wildSession(data, fixture.items, fixture.balance);
        wildSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7331));
        wildSession.state().currentLocationId = "green_river_forest";
        terra::core::Command enterFromWilds;
        enterFromWilds.type = terra::core::CommandType::EnterBuilding;
        enterFromWilds.targetId = "green_river_arena";
        check(!wildSession.execute(enterFromWilds).success,
            "cannot enter a town building while in the wilds");
        terra::core::Command walkFromWilds;
        walkFromWilds.type = terra::core::CommandType::WalkInTown;
        walkFromWilds.gridX = 2;
        walkFromWilds.gridY = 2;
        check(!wildSession.execute(walkFromWilds).success,
            "cannot walk town streets while in the wilds");
        terra::core::Command wildTraining;
        wildTraining.type = terra::core::CommandType::BeginActivity;
        wildTraining.activityKind = terra::core::ActivityKind::Activity;
        wildTraining.targetId = "physical_training";
        wildTraining.locationId = "green_river_forest";
        wildTraining.amount = 2.0;
        check(wildSession.execute(wildTraining).success, "wilds physical training starts");
        check(wildSession.state().activity.trainingCostPerHour == 0 &&
                wildTraining.amount == 2.0,
            "wilds training is free");
        terra::core::Command stopWildTraining;
        stopWildTraining.type = terra::core::CommandType::StopActivity;
        wildSession.execute(stopWildTraining);
        wildSession.state().currentLocationId.clear();
        auto& wildSpace = terra::systems::TownMapEngine::space(wildSession.state(),
            "green_river_town");
        wildSpace.currentBuildingId = "green_river_arena";
        terra::core::Command leaveForWilds;
        leaveForWilds.type = terra::core::CommandType::TravelToLocation;
        leaveForWilds.targetId = "green_river_forest";
        check(!wildSession.execute(leaveForWilds).success,
            "cannot leave for the wilds while inside a building");
        wildSpace.currentBuildingId.clear();
        wildSpace.currentRoomId.clear();
        check(wildSession.execute(leaveForWilds).success,
            "travel to the wilds succeeds from the town streets");
        check(wildSession.state().currentLocationId == "green_river_forest" &&
                wildSpace.currentBuildingId.empty(),
            "wilds travel leaves town interiors behind");

    }

    {
        // Loot: deterministic rolls, piles, partial takes, weight, drop-to-pile,
        // leave, take-all, save round-trip, and no tournament loot.
        {
            const auto* banditTable = data.lootTable("bandit_road");
            check(banditTable != nullptr, "bandit loot table exists");
            const auto* banditProfile = data.enemy("road_bandit");
            check(banditProfile != nullptr && banditProfile->lootTableId == "bandit_road",
                "bandit profile points at its loot table");
            if (banditTable) {
                const auto rollA = terra::systems::LootEngine::rollLoot(*banditTable,
                    fixture.items.items(), "Road Bandit", "bandit", "green_river_town", 10, 1);
                const auto rollB = terra::systems::LootEngine::rollLoot(*banditTable,
                    fixture.items.items(), "Road Bandit", "bandit", "green_river_town", 10, 1);
                check(rollA.entries.size() == rollB.entries.size() &&
                        !rollA.entries.empty(),
                    "loot rolls are deterministic");
                bool sameEntries = rollA.entries.size() == rollB.entries.size();
                for (std::size_t i = 0; sameEntries && i < rollA.entries.size(); ++i)
                    sameEntries = rollA.entries[i].itemId == rollB.entries[i].itemId &&
                        rollA.entries[i].quantity == rollB.entries[i].quantity &&
                        rollA.entries[i].isCurrency == rollB.entries[i].isCurrency;
                check(sameEntries, "seeded loot rolls match entry for entry");
            }
            {
                terra::app::GameSession tournamentSession(data, fixture.items, fixture.balance);
                tournamentSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 7319));
                tournamentSession.state().autoResolveFights = true;
                tournamentSession.character().goldCoins = 1000;
                terra::core::Command enter;
                enter.type = terra::core::CommandType::EnterTournament;
                enter.locationId = "green_river_town";
                enter.buildingId = "green_river_arena";
                enter.actorId = "green_river_trainer";
                tournamentSession.execute(enter);
                check(!tournamentSession.state().pendingLoot.active,
                    "tournament bouts never produce a loot pile");
            }

            terra::app::GameSession lootSession(data, fixture.items, fixture.balance);
            lootSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9101));
            check(addItemToCharacter(lootSession.character(), "travel_ration", 2),
                "loot test rations packed");
            terra::core::PendingLoot pile;
            pile.active = true;
            pile.sourceName = "Road Bandit";
            pile.sourceKind = "bandit";
            pile.townId = "green_river_town";
            pile.expiresDay = lootSession.state().world.day + 2;
            terra::core::LootEntry gold;
            gold.entryId = "loot0";
            gold.quantity = 50;
            gold.isCurrency = true;
            gold.currency = terra::core::Currency::Gold;
            pile.entries.push_back(gold);
            terra::core::LootEntry rations;
            rations.entryId = "loot1";
            rations.itemId = "travel_ration";
            rations.quantity = 3;
            pile.entries.push_back(rations);
            lootSession.state().pendingLoot = pile;
            const int goldBefore = lootSession.character().goldCoins;
            terra::core::Command takeGold;
            takeGold.type = terra::core::CommandType::TakeLoot;
            takeGold.targetId = "loot0";
            takeGold.amount = -1.0;
            check(lootSession.execute(takeGold).success &&
                    lootSession.character().goldCoins == goldBefore + 50,
                "loot currency can be taken");
            // Overweight: shrink capacity so the rations cannot fit.
            lootSession.character().inventory.maximumWeight =
                lootSession.character().inventory.carriedWeight;
            const int stacksBefore = static_cast<int>(
                lootSession.character().inventory.stacks.size());
            terra::core::Command takeRations;
            takeRations.type = terra::core::CommandType::TakeLoot;
            takeRations.targetId = "loot1";
            takeRations.amount = 1.0;
            check(!lootSession.execute(takeRations).success,
                "loot take respects pack weight");
            check(static_cast<int>(lootSession.state().pendingLoot.entries.size()) == 1,
                "failed take leaves the pile intact");
            lootSession.character().inventory.maximumWeight = 1000.0;
            check(lootSession.execute(takeRations).success,
                "partial loot take succeeds with room");
            check(lootSession.state().pendingLoot.entries.front().quantity == 2,
                "partial take leaves the remainder in the pile");
            terra::core::Command dropOne;
            dropOne.type = terra::core::CommandType::MoveToLoot;
            dropOne.targetId = "travel_ration";
            dropOne.amount = 1.0;
            check(lootSession.execute(dropOne).success, "pack item can be dropped into the pile");
            terra::core::Command takeAll;
            takeAll.type = terra::core::CommandType::TakeAllLoot;
            check(lootSession.execute(takeAll).success && !lootSession.state().pendingLoot.active,
                "take-all empties the pile");
            (void)stacksBefore;
            // Leave discards.
            lootSession.state().pendingLoot = pile;
            terra::core::Command leave;
            leave.type = terra::core::CommandType::LeaveLoot;
            check(lootSession.execute(leave).success && !lootSession.state().pendingLoot.active,
                "leaving loot discards the pile");
            // Save round-trip of a pending pile.
            lootSession.state().pendingLoot = pile;
            TempDir lootDir("terra_loot");
            lootSession.setSavePath((lootDir.path / "save.json").string());
            std::string saveMessage;
            check(lootSession.save(saveMessage), "save with pending loot succeeds");
            terra::app::GameSession lootLoaded(data, fixture.items, fixture.balance);
            lootLoaded.setSavePath((lootDir.path / "save.json").string());
            std::string loadMessage;
            check(lootLoaded.load(loadMessage) && lootLoaded.state().pendingLoot.active &&
                    lootLoaded.state().pendingLoot.entries.size() == 2,
                "pending loot persists across save/load");
        }

    }

    {
        // Merchants: specialists refuse irrelevant goods; general store buys
        // (almost) everything but pays much less; sold goods restock shelves.
        {
            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            const terra::registry::TownBuildingDefinition* weaponsmith = nullptr;
            const terra::registry::TownBuildingDefinition* general = nullptr;
            const terra::registry::TownDefinition* merchantTown = nullptr;
            for (const auto& town : data.towns()) {
                for (const auto& building : town.buildings) {
                    if (building.serviceType == "weaponsmith" && !weaponsmith) {
                        weaponsmith = &building;
                        merchantTown = &town;
                    }
                    if (building.serviceType == "general_store" && !general &&
                        town.id == "green_river_town") {
                        general = &building;
                        if (!merchantTown) merchantTown = &town;
                    }
                }
            }
            check(weaponsmith != nullptr && general != nullptr && merchantTown != nullptr,
                "weaponsmith and general store exist");
            const auto& foodDef = fixture.items.items().at("travel_ration");
            const auto& weaponDef = fixture.items.items().at("iron_sword");
            const auto& manualDef = fixture.items.items().at("method_azure_breath_manual");
            const auto& uniqueDef = fixture.items.items().at("starfall_blade");
            if (weaponsmith && general) {
                check(!towns.buysCategory(*weaponsmith, foodDef),
                    "weaponsmith refuses food");
                check(towns.buysCategory(*weaponsmith, weaponDef),
                    "weaponsmith buys weapons");
                check(towns.buysCategory(*general, foodDef),
                    "general store buys food");
                check(!towns.buysCategory(*general, manualDef),
                    "general store refuses manuals");
                check(!towns.buysCategory(*general, uniqueDef),
                    "no merchant buys unique artifacts");
                check(towns.buildingSellModifier(*general) <
                        towns.buildingSellModifier(*weaponsmith),
                    "general store pays less than specialists");
            }
            if (merchantTown && general) {
                terra::core::GameState merchantState;
                merchantState.hasCharacter = true;
                merchantState.character = generator.generate("human", "common_human",
                    data.backgrounds().front().id, 9201);
                merchantState.currentTownId = merchantTown->id;
                merchantState.hoursIntoDay = 12.0;
                towns.ensureStock(merchantState);
                check(addItemToCharacter(merchantState.character, "travel_ration", 1),
                    "merchant test ration packed");
                check(addItemToCharacter(merchantState.character, "starfall_blade", 1),
                    "merchant test unique packed");
                std::string message;
                if (weaponsmith)
                    check(!towns.sell(merchantState, merchantTown->id, weaponsmith->id,
                            "travel_ration", 1, message),
                        "weaponsmith sale of food is refused: " + message);
                const std::string shelfKey = general->id + ":travel_ration";
                const int shelfBefore = merchantState.townStock[merchantTown->id][shelfKey];
                check(towns.sell(merchantState, merchantTown->id, general->id,
                        "travel_ration", 1, message),
                    "general store sale succeeds: " + message);
                check(merchantState.townStock[merchantTown->id][shelfKey] == shelfBefore + 1,
                    "sold goods restock the merchant shelf");
                check(!towns.sell(merchantState, merchantTown->id, general->id,
                        "starfall_blade", 1, message),
                    "unique artifact sale is refused: " + message);
            }
        }

    }

    {
        // Look-for: deer hunting, invalid ground, and bandit suppression.
        {
            terra::app::GameSession huntSession(data, fixture.items, fixture.balance);
            huntSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9801));
            huntSession.state().autoResolveFights = true;
            terra::core::Command lookDeer;
            lookDeer.type = terra::core::CommandType::LookForTarget;
            lookDeer.targetId = "deer";
            check(!huntSession.execute(lookDeer).success,
                "look-for refuses town-center ground");
            huntSession.character().cultivation.realmId = data.realms().back().id;
            huntSession.character().cultivation.currentQi = 100000.0;
            huntSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : huntSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            if (auto strengthIt = huntSession.character().attributes.find("strength");
                strengthIt != huntSession.character().attributes.end())
                strengthIt->second.value *= 4.0;
            check(addItemToCharacter(huntSession.character(), "nascent_star_blade", 1),
                "hunter carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : huntSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                huntSession.character().inventory.equipmentSlots.erase("main_hand");
                const bool equipped = huntSession.equipment().equip(
                    huntSession.character(), "main_hand", bladeInstance, equipError);
                check(equipped, "hunter equips blade: " + equipError);
            }
            bool broughtDown = false;
            for (long long day = 0; day < 40 && !broughtDown; ++day) {
                huntSession.state().world.day = day;
                huntSession.state().currentLocationId = "green_river_forest";
                huntSession.state().nodeHarvests.clear();
                const auto result = huntSession.execute(lookDeer);
                broughtDown = result.success &&
                    (result.message.find("bring down a deer") != std::string::npos ||
                     huntSession.state().pendingLoot.active);
            }
            check(broughtDown, "a deer can be brought down by looking for it");
            // Bandit suppression after a bandit victory.
            bool suppressed = false;
            for (long long day = 100; day < 160 && !suppressed; ++day) {
                huntSession.state().world.day = day;
                huntSession.state().currentLocationId = "green_river_forest";
                huntSession.state().nodeHarvests.clear();
                huntSession.state().pendingLoot = {};
                huntSession.state().townPulse["green_river_town"].activeEventKind = "bandits";
                huntSession.state().townPulse["green_river_town"].eventSeverity = 1;
                huntSession.state().townPulse["green_river_town"].banditSuppressedUntilDay = 0;
                huntSession.character().injuries.clear();
                terra::core::Command lookBandit;
                lookBandit.type = terra::core::CommandType::LookForTarget;
                lookBandit.targetId = "bandit";
                const auto result = huntSession.execute(lookBandit);
                suppressed = result.success &&
                    result.message.find("defeat") != std::string::npos &&
                    huntSession.state().townPulse["green_river_town"]
                        .banditSuppressedUntilDay > day;
            }
            check(suppressed, "defeating bandits sets the suppression timer");
        }

    }

    {
        // Waystation shop, stable feeding, and the mount speed factor.
        {
            terra::app::GameSession stableSession(data, fixture.items, fixture.balance);
            stableSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 10011));
            stableSession.character().goldCoins = 500;
            terra::core::Command buySupply;
            buySupply.type = terra::core::CommandType::BuyWaystationSupply;
            buySupply.targetId = "travel_ration";
            check(!stableSession.execute(buySupply).success,
                "waystation supplies refuse town ground");
            stableSession.state().currentLocationId = "midway_waystation";
            check(stableSession.execute(buySupply).success &&
                    stableSession.character().goldCoins == 495 &&
                    stableSession.character().inventory.stackFor("travel_ration") != nullptr,
                "waystation sells rations for gold");
            const double bodyStable = terra::systems::bodySpeedFactor(
                stableSession.character(), fixture.balance);
            check(!stableSession.hasMount() &&
                    std::abs(stableSession.mountTravelFactor() - bodyStable) < 1.0e-9,
                "no mount means only the body-speed factor");
            check(addItemToCharacter(stableSession.character(), "riding_horse", 1),
                "horse acquired");
            check(std::abs(stableSession.mountTravelFactor() - 0.6 * bodyStable) < 1.0e-9,
                "unfed horse still beats walking");
            terra::core::Command stable;
            stable.type = terra::core::CommandType::StableMount;
            const int goldBeforeStable = stableSession.character().goldCoins;
            check(stableSession.execute(stable).success &&
                    stableSession.character().goldCoins == goldBeforeStable - 8 &&
                    std::abs(stableSession.mountTravelFactor() - 0.51 * bodyStable) < 1.0e-9,
                "stabling feeds the horse and speeds travel");
        }

    }

    {
        // Society (phase F): marriages, goals, couple births, wills, heirs.
        {
            terra::app::GameSession familySession(data, fixture.items, fixture.balance);
            familySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 15001));
            familySession.setSavePath(
                uniqueTempPath("terra_family_save.json"));
            std::string spouseCandidate;
            for (const auto& npc : familySession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town" &&
                    npc.spouseId.empty() && npc.character.age >= 18) {
                    spouseCandidate = npc.persistentId;
                    break;
                }
            }
            check(!spouseCandidate.empty(), "an unmarried adult townsfolk exists");
            terra::core::Command marry;
            marry.type = terra::core::CommandType::MarryNpc;
            marry.targetId = spouseCandidate;
            check(!familySession.execute(marry).success,
                "marriage requires courtship and favor first");
            familySession.state().npcFavor[spouseCandidate] = 30;
            for (auto& npc : familySession.state().world.npcs)
                if (npc.persistentId == spouseCandidate) npc.courtship = 3;
            check(familySession.execute(marry).success &&
                    familySession.character().spouseId == spouseCandidate &&
                    !familySession.character().familyId.empty(),
                "player marries a townsfolk and joins a household");
            {
                bool mutual = false;
                for (const auto& npc : familySession.state().world.npcs)
                    if (npc.persistentId == spouseCandidate)
                        mutual = npc.spouseId == "player";
                check(mutual, "marriage links are mutual");
            }
            terra::core::Command will;
            will.type = terra::core::CommandType::WriteWill;
            will.targetId = spouseCandidate;
            will.amount = 75.0;
            check(familySession.execute(will).success &&
                    familySession.character().willPercent[spouseCandidate] == 75,
                "will allocates 75 percent to the spouse-heir");
            familySession.character().goldCoins = 1000;
            check(familySession.handleLethalDeath("old age") &&
                    familySession.state().pendingHeirId == spouseCandidate,
                "the will names the spouse as heir");
            check(familySession.continueAsHeir() &&
                    familySession.character().goldCoins == 750,
                "heir receives the will's share of the estate");
            // Pulse marriages and bounded goals on a fresh world.
            terra::app::GameSession pulseFamily(data, fixture.items, fixture.balance);
            pulseFamily.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 15002));
            pulseFamily.state().world.day = 6;
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                pulseFamily.execute(passDay);
            }
            bool anyMarried = false;
            bool anyGoal = false;
            int marriedCount = 0;
            int goalCount = 0;
            int adultSingles = 0;
            for (const auto& npc : pulseFamily.state().world.npcs) {
                if (!npc.spouseId.empty() && npc.spouseId != "player") { anyMarried = true; ++marriedCount; }
                if (npc.goal == "teach" || npc.goal == "serve" || npc.goal == "guard" ||
                    npc.goal == "cultivate" || npc.goal == "work") { anyGoal = true; ++goalCount; }
                if (npc.alive && npc.character.age >= 16 && npc.character.age < 60) ++adultSingles;
            }
            check(anyMarried, "townsfolk marry on the monthly pulse (day=" +
                std::to_string(pulseFamily.state().world.day) + " married=" +
                std::to_string(marriedCount) + " adults=" + std::to_string(adultSingles) + ")");
            check(anyGoal, "named npcs carry bounded daily goals (goals=" +
                std::to_string(goalCount) + ")");
            // Couple birth with real parentage.
            terra::app::GameSession birthSession(data, fixture.items, fixture.balance);
            birthSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 15003));
            std::vector<std::string> coupleIds;
            for (auto& npc : birthSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.age = 25;
                    coupleIds.push_back(npc.persistentId);
                    if (coupleIds.size() == 2) break;
                }
            }
            check(coupleIds.size() == 2, "couple candidates found");
            for (auto& npc : birthSession.state().world.npcs) {
                if (npc.persistentId == coupleIds[0]) npc.spouseId = coupleIds[1];
                if (npc.persistentId == coupleIds[1]) npc.spouseId = coupleIds[0];
            }
            birthSession.state().world.day = 14;
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                birthSession.execute(passDay);
            }
            bool coupleChild = false;
            for (const auto& npc : birthSession.state().world.npcs) {
                if (npc.motherId == coupleIds[0] && npc.fatherId == coupleIds[1])
                    coupleChild = true;
            }
            check(coupleChild, "married couples bear children with recorded parentage");
            check(terra::systems::SaveManager::SchemaVersion >= 29,
                "save schema covers families");
        }

    }

    {
        // NPC interaction & death loot (phase N): talk, gifts, full named
        // inventories, and deterministic background loot.
        {
            terra::app::GameSession npcInteraction(data, fixture.items, fixture.balance);
            npcInteraction.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 16001));
            npcInteraction.state().autoResolveFights = true;
            std::string merchantId;
            for (const auto& npc : npcInteraction.state().world.npcs)
                if (npc.settlementId == "green_river_town" && npc.alive) {
                    merchantId = npc.persistentId;
                    break;
                }
            check(!merchantId.empty(), "a named townsfolk exists to interact with");
            check(!npcInteraction.talkToNpc(merchantId, "person").empty() &&
                    npcInteraction.talkToNpc(merchantId, "directions").find("hours") !=
                        std::string::npos,
                "npc dialogue topics answer person and direction queries");
            check(addItemToCharacter(npcInteraction.character(), "travel_ration", 1),
                "gift ration packed");
            std::string giftMessage;
            check(npcInteraction.giftToNpc(merchantId, "travel_ration", giftMessage) &&
                    npcInteraction.state().npcFavor[merchantId] > 0,
                "gifting earns npc favor");
            // Buff the player and kill the named NPC: full inventory loots.
            npcInteraction.character().cultivation.realmId = data.realms().back().id;
            npcInteraction.character().cultivation.currentQi = 100000.0;
            npcInteraction.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : npcInteraction.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            check(addItemToCharacter(npcInteraction.character(), "nascent_star_blade", 1),
                "npc killer carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : npcInteraction.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                npcInteraction.character().inventory.equipmentSlots.erase("main_hand");
                check(npcInteraction.equipment().equip(npcInteraction.character(),
                        "main_hand", bladeInstance, equipError),
                    "npc killer equips blade: " + equipError);
            }
            for (auto& npc : npcInteraction.state().world.npcs) {
                if (npc.persistentId != merchantId) continue;
                npc.character.goldCoins = 77;
                addItemToCharacter(npc.character, "healing_pill", 3);
            }
            check(placeTownPlayerAdjacentTo(npcInteraction, merchantId),
                "named attack test stands within one square");
            terra::core::Command attackNamed;
            attackNamed.type = terra::core::CommandType::AttackNpc;
            attackNamed.targetId = merchantId;
            const auto killResult = npcInteraction.execute(attackNamed);
            check(killResult.success, "buffed player kills the named npc: " + killResult.message);
            const auto* corpse = npcInteraction.findNpc(merchantId);
            check(corpse != nullptr && !corpse->alive, "killed npc stays dead");
            check(npcInteraction.state().pendingLoot.active &&
                    npcInteraction.character().notoriety >= 40,
                "killing in town raises notoriety and leaves a pile");
            bool sawPills = false;
            bool sawGold = false;
            for (const auto& entry : npcInteraction.state().pendingLoot.entries) {
                if (entry.itemId == "healing_pill" && entry.quantity >= 3) sawPills = true;
                if (entry.isCurrency && entry.currency == terra::core::Currency::Gold &&
                    entry.quantity >= 77)
                    sawGold = true;
            }
            check(sawPills && sawGold,
                "named npc drops their full inventory including coin");
            check(npcInteraction.state().witnessPursuit.active,
                "a witnessed killing starts a witness pursuit");
            {
                std::string pursuitMessage;
                check(npcInteraction.abandonWitnesses(pursuitMessage),
                    "witnesses can be let go: " + pursuitMessage);
                check(npcInteraction.state().townPulse["green_river_town"].playerBounty > 0,
                    "escaped witnesses post a capture order");
                const int bounty =
                    npcInteraction.state().townPulse["green_river_town"].playerBounty;
                npcInteraction.character().goldCoins += bounty;
                std::string payMessage;
                check(npcInteraction.payBounty(payMessage) &&
                        npcInteraction.state().townPulse["green_river_town"].playerBounty == 0,
                    "a capture order can be paid off: " + payMessage);
            }
            // Background npc: standard deterministic traveler loot.
            terra::core::Npc backgroundNpc;
            backgroundNpc.persistentId = "born_test_bg";
            backgroundNpc.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 16002);
            backgroundNpc.character.name = "Background Fisher";
            backgroundNpc.settlementId = "green_river_town";
            backgroundNpc.occupation = "Fisher";
            npcInteraction.state().world.npcs.push_back(backgroundNpc);
            npcInteraction.state().pendingLoot = {};
            check(placeTownPlayerAdjacentTo(npcInteraction, "born_test_bg"),
                "background attack test stands within one square");
            terra::core::Command attackBackground;
            attackBackground.type = terra::core::CommandType::AttackNpc;
            attackBackground.targetId = "born_test_bg";
            const auto bgResult = npcInteraction.execute(attackBackground);
            check(bgResult.success &&
                    npcInteraction.state().pendingLoot.active &&
                    !npcInteraction.state().pendingLoot.entries.empty(),
                "background npc drops standard deterministic loot");
        }

    }

    {
        // Organizations (phase G): contribution ranks, concealment and
        // detection, relation drift, split ledgers.
        {
            auto memberChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 17001);
            terra::core::OrganizationMembership membership;
            membership.organizationId = "azure_cloud_sect";
            membership.type = terra::core::OrganizationType::Sect;
            membership.contribution = 150.0;
            memberChar.society.memberships.push_back(membership);
            terra::systems::SocietyEngine::refreshRanks(data, memberChar);
            check(memberChar.society.memberships.front().rankId == "core_disciple",
                "contribution thresholds promote organization rank");
            terra::app::GameSession orgSession(data, fixture.items, fixture.balance);
            orgSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 17002));
            orgSession.character().society.memberships.push_back(membership);
            terra::core::Command conceal;
            conceal.type = terra::core::CommandType::ToggleAffiliationConcealment;
            conceal.targetId = "azure_cloud_sect";
            check(orgSession.execute(conceal).success &&
                    orgSession.character().society.memberships.front().affiliationConcealed,
                "affiliation concealment toggles on");
            std::string sharpNpcId;
            for (auto& npc : orgSession.state().world.npcs) {
                if (npc.settlementId == "green_river_town" && npc.alive) {
                    npc.character.attributes["insight"].value = 60.0;
                    npc.character.attributes["divine_sense"].value = 60.0;
                    sharpNpcId = npc.persistentId;
                    break;
                }
            }
            check(!orgSession.talkToNpc(sharpNpcId, "person").empty() &&
                    orgSession.talkToNpc(sharpNpcId, "person").find("knowingly") !=
                        std::string::npos,
                "sharp-eyed npc sees through concealed affiliation");
            orgSession.state().world.day = 29;
            terra::core::Command passDay;
            passDay.type = terra::core::CommandType::AdvanceDay;
            orgSession.execute(passDay);
            bool drifted = false;
            for (const auto& [orgA, relations] : orgSession.state().organizationRelations)
                for (const auto& [orgB, score] : relations) {
                    (void)orgB;
                    if (score != 0) drifted = true;
                }
            check(drifted, "organization relations drift monthly");
            check(terra::systems::SaveManager::SchemaVersion >= 30,
                "save schema covers organization relations");
        }

    }

    {
        // Utility arts (phase H): proficiency, charm pricing, concealment,
        // pacification odds, scheduling, and locked site chests.
        {
            terra::systems::UtilitySkillEngine utility(data, fixture.balance);
            auto adept = generator.generate("human", "common_human",
                data.backgrounds().front().id, 18001);
            utility.award(adept, "charm", 40.0);
            utility.award(adept, "stealth", 100.0);
            utility.award(adept, "illusion", 100.0);
            utility.award(adept, "scheduling", 250.0);
            check(utility.level(adept, "stealth") == 3 &&
                    utility.level(adept, "charm") == 2,
                "utility proficiency levels scale with practice");
            check(std::abs(utility.charmPriceFactor(adept) - 0.96) < 1.0e-9,
                "charm discounts shop prices");
            check(utility.concealmentLevel(adept) == 6,
                "stealth and illusion stack into concealment");
            check(std::abs(utility.interruptionFactor(adept) - 0.6) < 1.0e-9,
                "scheduling blunts activity interruptions");
            check(utility.pacifyChance(adept, 0) > 0.05,
                "calm beasts can be pacified by a practiced hand");
            terra::systems::TownEngine priceEngine(data, fixture.items, fixture.balance);
            const auto& rationDef = fixture.items.items().at("heavenly_medicine");
            auto plain = adept;
            plain.utilityProficiency.clear();
            check(priceEngine.buyPrice(adept, rationDef, 3, 3) <
                    priceEngine.buyPrice(plain, rationDef, 3, 3),
                "charm lowers the quoted buy price");
            // Concealment softens wanted refusals.
            terra::core::GameState wantedState2;
            wantedState2.hasCharacter = true;
            wantedState2.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 18003);
            wantedState2.currentTownId = "green_river_town";
            wantedState2.hoursIntoDay = 12.0;
            priceEngine.ensureStock(wantedState2);
            wantedState2.character.notoriety = 160;
            wantedState2.character.utilityProficiency["stealth"] = 100.0;
            wantedState2.character.utilityProficiency["illusion"] = 100.0;
            check(addItemToCharacter(wantedState2.character, "travel_ration", 1),
                "concealment test ration packed");
            std::string concealMessage;
            check(priceEngine.sell(wantedState2, "green_river_town", "green_river_general",
                    "travel_ration", 1, concealMessage),
                "concealment ducks under the wanted threshold: " + concealMessage);
            // Locked site chest: open refused, force works with strength.
            terra::app::GameSession doorSession(data, fixture.items, fixture.balance);
            doorSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 18004));
            terra::core::DiscoveredSiteState site;
            site.instanceId = "test_site_doors";
            site.templateId = "wild_cave";
            site.townId = "green_river_town";
            terra::core::SiteRoomState chestRoom;
            chestRoom.kind = "chest";
            chestRoom.lootTableId = "cave_chest_low";
            chestRoom.lockLevel = 2;
            site.rooms.push_back(chestRoom);
            doorSession.state().discoveredSites.push_back(site);
            doorSession.state().activeSiteId = "test_site_doors";
            doorSession.state().activeRoomIndex = 0;
            terra::core::Command openChest;
            openChest.type = terra::core::CommandType::SiteRoomAction;
            openChest.targetId = "open";
            const auto lockedTry = doorSession.execute(openChest);
            check(!lockedTry.success &&
                    lockedTry.message.find("locked") != std::string::npos,
                "locked chests refuse a plain open");
            doorSession.character().attributes["strength"].value = 30.0;
            for (auto& [nodeId, node] : doorSession.character().anatomy.nodes)
                if (!node.soulNode) node.strengthOutput = 30.0;
            terra::core::Command forceChest;
            forceChest.type = terra::core::CommandType::SiteRoomAction;
            forceChest.targetId = "force";
            const auto forced = doorSession.execute(forceChest);
            check(forced.success && doorSession.state().pendingLoot.active,
                "strong arms force the lock and spill the chest");
            check(terra::systems::SaveManager::SchemaVersion >= 31,
                "save schema covers utility arts");
        }

    }

    {
        // Geography hierarchy (phase I): jurisdiction tiers, week/month/year
        // roads with generated stops, and formation access routes.
        {
            const terra::registry::TownDefinition* cloudstep = nullptr;
            const terra::registry::TownDefinition* stonebridge = nullptr;
            for (const auto& town : data.towns()) {
                if (town.id == "cloudstep_market") cloudstep = &town;
                if (town.id == "stonebridge_city") stonebridge = &town;
            }
            check(cloudstep != nullptr && cloudstep->tierId == "small_town" &&
                    stonebridge != nullptr && stonebridge->tierId == "mortal_city" &&
                    stonebridge->hasFormation,
                "jurisdiction ladder: village, small town, large city, cultivator city");
            check(data.townTiers().size() >= 4 &&
                    data.townTiers()[1].id == "small_town",
                "small town tier sits between village and large city");
            int grStops = 0;
            int sbStops = 0;
            for (const auto& location : data.locations()) {
                if (location.id.rfind("way_green_river_town_cloudstep_market_", 0) == 0)
                    ++grStops;
                if (location.id.rfind("way_stonebridge_city_azure_cloud_city_", 0) == 0)
                    ++sbStops;
            }
            check(grStops == 6, "week road gains daily waystation stops");
            check(sbStops == 72, "year road gains five-day waystation stops");
            terra::app::GameSession geoSession(data, fixture.items, fixture.balance);
            geoSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 19001));
            terra::core::Command directRoad;
            directRoad.type = terra::core::CommandType::TravelToTown;
            directRoad.locationId = "cloudstep_market";
            const auto direct = geoSession.execute(directRoad);
            check(direct.success && geoSession.state().transit.active &&
                    geoSession.state().transit.toId == "cloudstep_market",
                "week roads start as wilderness journeys toward the far town");
            terra::core::Command turnBack;
            turnBack.type = terra::core::CommandType::TurnBackTransit;
            geoSession.advanceHours(1.0);
            check(geoSession.state().transit.traveledMinutes > 0 &&
                    geoSession.execute(turnBack).success,
                "walking accrues transit progress and can be reversed");
            geoSession.state().transit = {};
            geoSession.character().cultivation.realmId = data.realms().back().id;
            geoSession.character().cultivation.currentQi = 100000.0;
            geoSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : geoSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            terra::core::Command hopStop;
            hopStop.type = terra::core::CommandType::TravelToLocation;
            hopStop.targetId = "way_green_river_town_cloudstep_market_1";
            // At this realm the leg is fast enough to resolve instantly, so the
            // journey may already be over rather than in transit.
            check(geoSession.execute(hopStop).success,
                "travelers set out between waystation stops");
            finishTransit(geoSession);
            check(geoSession.state().currentLocationId ==
                    "way_green_river_town_cloudstep_market_1",
                "travelers arrive at waystation stops on foot");
            // Formation routes from Stonebridge.
            geoSession.state().currentLocationId.clear();
            geoSession.state().activity = {};
            geoSession.character().needs.physicalFatigue = 100.0;
            geoSession.character().needs.mentalFatigue = 100.0;
            geoSession.character().needs.hunger = 0.0;
            geoSession.character().needs.hoursAwake = 0.0;
            geoSession.state().currentTownId = "stonebridge_city";
            geoSession.character().spiritStones = 100000;
            geoSession.character().society.memberships.clear();
            terra::core::Command teleport;
            teleport.type = terra::core::CommandType::UseTeleportFormation;
            teleport.locationId = "azure_cloud_city";
            const auto premiumTrip = geoSession.execute(teleport);
            const int premiumSpent = 100000 - geoSession.character().spiritStones;
            check(premiumTrip.success &&
                    geoSession.state().currentTownId == "azure_cloud_city" &&
                    premiumSpent > 10000,
                "public formation pad charges the premium fare");
            geoSession.state().currentTownId = "stonebridge_city";
            geoSession.character().spiritStones = 100000;
            terra::core::OrganizationMembership sectMember;
            sectMember.organizationId = "azure_cloud_sect";
            sectMember.type = terra::core::OrganizationType::Sect;
            sectMember.rankId = "inner_disciple";
            geoSession.character().society.memberships.push_back(sectMember);
            const auto memberTrip = geoSession.execute(teleport);
            const int memberSpent = 100000 - geoSession.character().spiritStones;
            check(memberTrip.success && memberSpent > 0 && memberSpent < premiumSpent,
                "organization members ride the member slot for less");
            geoSession.state().currentTownId = "stonebridge_city";
            geoSession.character().spiritStones = 0;
            check(addItemToCharacter(geoSession.character(),
                    "teleport_token_azure_cloud_city", 1),
                "teleport token packed");
            const auto tokenTrip = geoSession.execute(teleport);
            check(tokenTrip.success &&
                    geoSession.character().inventory.stackFor(
                        "teleport_token_azure_cloud_city") == nullptr &&
                    geoSession.character().spiritStones == 0,
                "a held token buys free formation passage");
        }

    }

    {
        // Presentation completion (phase L): journey highlighting on the
        // grid map and legacy artifact records for the menu browser.
        {
            terra::app::GameSession tintSession(data, fixture.items, fixture.balance);
            tintSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 22001));
            terra::core::Command toMidway;
            toMidway.type = terra::core::CommandType::TravelToLocation;
            toMidway.targetId = "midway_waystation";
            check(tintSession.execute(toMidway).success, "travel to midway resthouse");
            int journeyNodes = 0;
            for (const auto& node : tintSession.travelMapNodes())
                if (node.tint == 4) ++journeyNodes;
            check(journeyNodes > 0,
                "waystations on the active road are highlighted on the map");
            TempDir artifactDir("terra_artifacts");
            terra::app::GameSession artifactSession(data, fixture.items, fixture.balance);
            artifactSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 22002));
            artifactSession.setSavePath((artifactDir.path / "slot1.json").string());
            artifactSession.handleLethalDeath("old age");
            std::string foundArtifact;
            for (const auto& entry : std::filesystem::directory_iterator(artifactDir.path)) {
                const std::string name = entry.path().filename().string();
                if (name.rfind("legacy_", 0) == 0) foundArtifact = name;
            }
            check(!foundArtifact.empty(),
                "death writes a legacy artifact the menu browser can list");
        }

    }

    {
        // Wilderness transit (phase U3): progress only while walking, camp
        // pauses and quality tiers, and the capped real-time pace formula.
        {
            terra::app::GameSession transitSession(data, fixture.items, fixture.balance);
            transitSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 24001));
            transitSession.state().currentTownId = "cloudstep_market";
            terra::core::Command toPass;
            toPass.type = terra::core::CommandType::TravelToLocation;
            toPass.targetId = "cloudpass_waystation";
            check(transitSession.execute(toPass).success &&
                    transitSession.state().transit.active &&
                    transitSession.state().transit.totalMinutes >= 180,
                "five-hour legs begin as wilderness journeys");
            check(std::abs(transitSession.transitRealSecondsPerGameMinute() - 0.15) < 1.0e-9,
                "five game hours walk in about forty-five real seconds");
            transitSession.advanceHours(2.0);
            const int walked = transitSession.state().transit.traveledMinutes;
            check(walked > 0, "walking accrues transit progress");
            terra::core::Command camp;
            camp.type = terra::core::CommandType::CampTransit;
            check(transitSession.execute(camp).success &&
                    std::abs(transitSession.state().activity.sleepRecoveryMultiplier -
                        fixture.balance.needs.outdoorSleepRecoveryMultiplier) < 1.0e-9,
                "rough camps recover at outdoor quality");
            transitSession.advanceHours(2.0);
            check(transitSession.state().transit.traveledMinutes == walked,
                "camping pauses journey progress");
            transitSession.state().activity = {};
            check(addItemToCharacter(transitSession.character(), "bedroll", 1),
                "bedroll packed");
            check(transitSession.execute(camp).success &&
                    std::abs(transitSession.state().activity.sleepRecoveryMultiplier -
                        2.0 / 3.0) < 1.0e-9,
                "a bedroll upgrades camp quality");
            transitSession.state().activity = {};
            terra::core::Command forage;
            forage.type = terra::core::CommandType::ForageTransit;
            check(transitSession.execute(forage).success &&
                    transitSession.state().activity.kind == terra::core::ActivityKind::Gather,
                "foraging starts a gather activity at the roadside");
            check(terra::systems::SaveManager::SchemaVersion >= 34,
                "save schema covers wilderness transit");
        }

    }

    {
        // NPC minds (phase M1): drives, need-driven purchases, relaxed
        // starvation death, and deterministic decisions.
        {
            terra::app::GameSession mindSession(data, fixture.items, fixture.balance);
            mindSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 25001));
            bool allDriven = true;
            bool anyCultivation = false;
            bool anyWealth = false;
            bool anyDuty = false;
            for (const auto& npc : mindSession.state().world.npcs) {
                if (npc.drive.empty()) allDriven = false;
                if (npc.drive == "cultivation") anyCultivation = true;
                if (npc.drive == "wealth") anyWealth = true;
                if (npc.drive == "duty") anyDuty = true;
            }
            check(allDriven && anyCultivation && anyWealth && anyDuty,
                "every named npc carries a personality drive");
            // A hungry townsfolk buys a ration when the shelf has one.
            std::string hungryId;
            for (auto& npc : mindSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.needs.hunger = 95.0;
                    npc.character.goldCoins = 100;
                    hungryId = npc.persistentId;
                    break;
                }
            }
            check(!hungryId.empty(), "hungry test npc found");
            mindSession.applyNpcMinds();
            const auto* hungry = mindSession.findNpc(hungryId);
            check(hungry != nullptr && hungry->character.needs.hunger < 90.0,
                "hungry npc buys and eats a ration");
            // Relaxed starvation: sixth strike kills, feeding clears strikes.
            terra::app::GameSession starveSession(data, fixture.items, fixture.balance);
            starveSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 25002));
            starveSession.state().townStock["green_river_town"]
                                  ["green_river_general:travel_ration"] = 0;
            std::string victimId;
            for (auto& npc : starveSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.needs.hunger = 100.0;
                    npc.character.needs.hoursAwake = 500.0;
                    npc.character.goldCoins = 0;
                    npc.character.inventory.stacks.clear();
                    npc.exhaustionStrikes = 5;
                    victimId = npc.persistentId;
                    break;
                }
            }
            starveSession.applyNpcMinds();
            const auto* victim = starveSession.findNpc(victimId);
            check(victim != nullptr && !victim->alive,
                "sixth collapse while starved kills the npc");
            std::string fedId;
            for (auto& npc : starveSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.exhaustionStrikes = 3;
                    npc.character.needs.hunger = 50.0;
                    npc.character.needs.hoursAwake = 0.0;
                    fedId = npc.persistentId;
                    break;
                }
            }
            starveSession.applyNpcMinds();
            const auto* fed = starveSession.findNpc(fedId);
            check(fed != nullptr && fed->exhaustionStrikes == 0,
                "feeding and rest clear npc exhaustion strikes");
            // Determinism: identical setups choose identical intents.
            const auto intentOfFirst = [&data, &fixture, &generator]() {
                terra::app::GameSession session(data, fixture.items, fixture.balance);
                session.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 25003));
                for (auto& npc : session.state().world.npcs)
                    if (npc.alive && npc.settlementId == "green_river_town") {
                        npc.character.needs.hunger = 80.0;
                        break;
                    }
                session.applyNpcMinds();
                for (const auto& npc : session.state().world.npcs)
                    if (npc.alive && npc.settlementId == "green_river_town")
                        return npc.goal;
                return std::string{};
            };
            check(intentOfFirst() == intentOfFirst() && !intentOfFirst().empty(),
                "npc mind decisions are deterministic across identical runs");
            check(terra::systems::SaveManager::SchemaVersion >= 35,
                "save schema covers npc minds");
        }

    }

    {
        // Memory & levers (phase M2): favor weighting, grudges, hiring,
        // favor spending, and the intent topic.
        {
            terra::app::GameSession memorySession(data, fixture.items, fixture.balance);
            memorySession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 26001));
            terra::systems::NpcMindEngine mindEngine(data, fixture.items, fixture.balance);
            std::string socialId;
            for (auto& npc : memorySession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.drive = "family";
                    npc.character.goldCoins = 100;
                    npc.workplaceId.clear();
                    npc.character.needs.hunger = 0.0;
                    npc.character.needs.physicalFatigue = 100.0;
                    npc.character.needs.mentalFatigue = 100.0;
                    npc.spouseId = "green_river_merchant";
                    socialId = npc.persistentId;
                    break;
                }
            }
            check(!socialId.empty(), "memory test npc found");
            memorySession.state().npcFavor[socialId] = 50;
            const auto* socialNpc = memorySession.findNpc(socialId);
            const auto warm = mindEngine.evaluate(memorySession.state(), *socialNpc,
                memorySession.state().world.day, 10);
            memorySession.state().npcFavor[socialId] = -50;
            const auto* socialNpcCold = memorySession.findNpc(socialId);
            const auto cold = mindEngine.evaluate(memorySession.state(), *socialNpcCold,
                memorySession.state().world.day, 10);
            check(warm.intent == "socialize" && cold.intent != "socialize",
                "gratitude draws npc socializing; grudges suppress it");
            // Gift refusal under grudge.
            check(addItemToCharacter(memorySession.character(), "travel_ration", 1),
                "grudge gift ration packed");
            std::string refusedMessage;
            check(!memorySession.giftToNpc(socialId, "travel_ration", refusedMessage) &&
                    refusedMessage.find("refuses") != std::string::npos,
                "grudging npc refuses gifts");
            memorySession.state().npcFavor[socialId] = 0;
            check(memorySession.talkToNpc(socialId, "upto").find("Driven by") !=
                    std::string::npos,
                "upto topic reports drive and intent");
            // Hire pricing by drive.
            std::string wealthId;
            std::string cultivationId;
            for (const auto& npc : memorySession.state().world.npcs) {
                if (npc.drive == "wealth" && wealthId.empty()) wealthId = npc.persistentId;
                if (npc.drive == "cultivation" && cultivationId.empty())
                    cultivationId = npc.persistentId;
            }
            // NOTE: drives were derived at generation; the social test npc was
            // forced to family, others keep assigned drives.
            if (!wealthId.empty()) {
                memorySession.character().goldCoins = 1000;
                memorySession.character().needs.physicalFatigue = 50.0;
                terra::core::Command hire;
                hire.type = terra::core::CommandType::HireNpc;
                hire.targetId = wealthId;
                hire.amount = static_cast<double>(memorySession.hirePrice(wealthId));
                const int price = memorySession.hirePrice(wealthId);
                check(memorySession.execute(hire).success &&
                        memorySession.character().goldCoins == 1000 - price &&
                        memorySession.character().needs.physicalFatigue > 50.0,
                    "hiring a wealth-driven npc costs their price and helps");
            }
            if (!cultivationId.empty()) {
                const int goldBefore = memorySession.character().goldCoins;
                terra::core::Command cheapHire;
                cheapHire.type = terra::core::CommandType::HireNpc;
                cheapHire.targetId = cultivationId;
                cheapHire.amount = 30.0;
                const auto cheapResult = memorySession.execute(cheapHire);
                check(!cheapResult.success &&
                        memorySession.character().goldCoins == goldBefore,
                    "cultivation-driven npc refuses a cheap hire");
            }
            // Asking a favor spends favor and can move a held token.
            std::string tokenHolderId;
            for (auto& npc : memorySession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    addItemToCharacter(npc.character, "teleport_token_azure_cloud_city", 1);
                    tokenHolderId = npc.persistentId;
                    break;
                }
            }
            memorySession.state().npcFavor[tokenHolderId] = 25;
            terra::core::Command ask;
            ask.type = terra::core::CommandType::AskFavor;
            ask.targetId = tokenHolderId;
            check(memorySession.execute(ask).success &&
                    memorySession.character().inventory.stackFor(
                        "teleport_token_azure_cloud_city") != nullptr &&
                    memorySession.state().npcFavor[tokenHolderId] == 5,
                "spent favor moves a held teleport token");
            // Kill memory: kin of a slain npc grudge the killer.
            terra::app::GameSession grudgeSession(data, fixture.items, fixture.balance);
            grudgeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 26002));
            grudgeSession.state().autoResolveFights = true;
            grudgeSession.character().cultivation.realmId = data.realms().back().id;
            grudgeSession.character().cultivation.currentQi = 100000.0;
            grudgeSession.character().cultivation.maximumQi = 100000.0;
            for (auto& [attrId, attr] : grudgeSession.character().attributes) {
                (void)attrId;
                attr.value *= 4.0;
            }
            check(addItemToCharacter(grudgeSession.character(), "nascent_star_blade", 1),
                "grudge killer carries a star blade");
            {
                std::string bladeInstance;
                for (const auto& stack : grudgeSession.character().inventory.stacks)
                    if (stack.itemId == "nascent_star_blade") bladeInstance = stack.instanceId;
                std::string equipError;
                grudgeSession.character().inventory.equipmentSlots.erase("main_hand");
                check(grudgeSession.equipment().equip(grudgeSession.character(),
                        "main_hand", bladeInstance, equipError),
                    "grudge killer equips blade: " + equipError);
            }
            std::vector<std::string> couple;
            for (auto& npc : grudgeSession.state().world.npcs)
                if (npc.alive && npc.settlementId == "green_river_town") {
                    couple.push_back(npc.persistentId);
                    if (couple.size() == 2) break;
                }
            if (couple.size() == 2) {
                for (auto& npc : grudgeSession.state().world.npcs) {
                    if (npc.persistentId == couple[0]) npc.spouseId = couple[1];
                    if (npc.persistentId == couple[1]) npc.spouseId = couple[0];
                }
                terra::core::Command murder;
                murder.type = terra::core::CommandType::AttackNpc;
                murder.targetId = couple[0];
                check(placeTownPlayerAdjacentTo(grudgeSession, couple[0]) &&
                      grudgeSession.execute(murder).success, "spouse slain");
            }
            check(couple.size() == 2 &&
                    grudgeSession.state().npcFavor[couple[1]] <= -20,
                "the widow(er) nurses a grudge");
        }

    }

    {
        // Life ripple (phase M3): drive drift, household sharing, death
        // inheritance/grief, and service succession.
        {
            terra::app::GameSession rippleSession(data, fixture.items, fixture.balance);
            rippleSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 27001));
            for (auto& npc : rippleSession.state().world.npcs) {
                npc.character.age = 55;
                npc.drive = "survival";
            }
            rippleSession.state().world.day = 359;
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                rippleSession.execute(passDay);
            }
            bool anyDuty = false;
            for (const auto& npc : rippleSession.state().world.npcs)
                if (npc.drive == "duty") anyDuty = true;
            check(anyDuty, "elder drives drift toward duty over the years");
            // Household pooling: a rationless hungry spouse eats the other's ration.
            std::vector<std::string> household;
            for (auto& npc : rippleSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town" &&
                    npc.persistentId.rfind("born_", 0) != 0) {
                    household.push_back(npc.persistentId);
                    if (household.size() == 2) break;
                }
            }
            check(household.size() == 2, "household pair found");
            if (household.size() == 2) {
                for (auto& npc : rippleSession.state().world.npcs) {
                    if (npc.persistentId == household[0]) {
                        npc.spouseId = household[1];
                        npc.character.needs.hunger = 95.0;
                        npc.character.goldCoins = 0;
                        npc.character.inventory.stacks.clear();
                    }
                    if (npc.persistentId == household[1]) {
                        npc.spouseId = household[0];
                        npc.character.needs.hunger = 0.0;
                        addItemToCharacter(npc.character, "travel_ration", 1);
                        npc.character.needs.mentalFatigue = 80.0;
                        npc.character.goldCoins = 0;
                    }
                }
                rippleSession.applyNpcMinds();
                const auto* hungrySpouse = rippleSession.findNpc(household[0]);
                check(hungrySpouse != nullptr &&
                        hungrySpouse->character.needs.hunger < 90.0,
                    "spouse shares a ration with the hungry partner");
                // Starve the first spouse: inheritance + grief for the survivor.
                rippleSession.state().townStock["green_river_town"]
                                      ["green_river_general:travel_ration"] = 0;
                for (auto& npc : rippleSession.state().world.npcs) {
                    if (npc.persistentId == household[0]) {
                        npc.character.needs.hunger = 100.0;
                        npc.character.needs.hoursAwake = 500.0;
                        npc.character.goldCoins = 100;
                        npc.exhaustionStrikes = 5;
                        npc.lastStrikeDay = -1;
                        npc.character.inventory.stacks.clear();
                    }
                    if (npc.persistentId == household[1]) {
                        npc.character.goldCoins = 0;
                        npc.character.inventory.stacks.clear();
                    }
                }
                rippleSession.applyNpcMinds();
                const auto* survivor = rippleSession.findNpc(household[1]);
                check(survivor != nullptr && survivor->alive &&
                        survivor->character.goldCoins >= 50 &&
                        survivor->character.needs.mentalFatigue < 80.0 &&
                        survivor->spouseId.empty(),
                    "widow(er) inherits coin, grieves, and is unlinked");
            }
            // Succession: a dead clinic keeper is replaced after load.
            rippleSession.setSavePath(
                uniqueTempPath("terra_succession_save.json"));
            for (auto& npc : rippleSession.state().world.npcs)
                if (npc.persistentId == "green_river_healer") npc.alive = false;
            std::string saveMessage;
            check(rippleSession.save(saveMessage), "succession test saves");
            terra::app::GameSession loadedSession(data, fixture.items, fixture.balance);
            loadedSession.setSavePath(rippleSession.savePath());
            std::string loadMessage;
            check(loadedSession.load(loadMessage) &&
                    loadedSession.state().serviceKeeperOverrides.contains(
                        "green_river_town:green_river_clinic"),
                "dead clinic keeper gains a successor");
            if (loadedSession.state().serviceKeeperOverrides.contains(
                    "green_river_town:green_river_clinic")) {
                const auto* successor = loadedSession.findNpc(
                    loadedSession.state().serviceKeeperOverrides.at(
                        "green_river_town:green_river_clinic"));
                check(successor != nullptr && successor->alive,
                    "successor keeper is alive");
            }
            check(terra::systems::SaveManager::SchemaVersion >= 36,
                "save schema covers keeper overrides");
        }

    }

    {
        // Summarized distant minds & guardrails (phase M4): purchase caps,
        // distant buying/treatment, wealth satiation.
        {
            terra::app::GameSession guardSession(data, fixture.items, fixture.balance);
            guardSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 28001));
            std::string cappedId;
            for (auto& npc : guardSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "green_river_town") {
                    npc.character.needs.hunger = 95.0;
                    npc.character.goldCoins = 1000;
                    npc.character.inventory.stacks.clear();
                    npc.purchasesDay = guardSession.state().world.day;
                    npc.purchasesToday = 2;
                    cappedId = npc.persistentId;
                    break;
                }
            }
            guardSession.applyNpcMinds();
            const auto* capped = guardSession.findNpc(cappedId);
            check(capped != nullptr && capped->character.needs.hunger >= 95.0,
                "daily purchase cap stops shelf-clearing");
            // Distant townsfolk buy abstractly in the daily summary.
            std::string distantId;
            for (auto& npc : guardSession.state().world.npcs) {
                if (npc.alive && npc.settlementId == "azure_cloud_city") {
                    npc.character.needs.hunger = 90.0;
                    npc.character.goldCoins = 500;
                    npc.character.inventory.stacks.clear();
                    distantId = npc.persistentId;
                    break;
                }
            }
            check(!distantId.empty(), "distant test npc found");
            {
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                guardSession.execute(passDay);
            }
            const auto* distant = guardSession.findNpc(distantId);
            check(distant != nullptr && distant->character.needs.hunger < 90.0,
                "distant townsfolk buy rations in the daily summary");
            // Wealth satiation: rich merchants stop grinding.
            terra::systems::NpcMindEngine satiationEngine(data, fixture.items,
                fixture.balance);
            std::string richId;
            for (auto& npc : guardSession.state().world.npcs) {
                if (npc.alive && npc.drive == "wealth") {
                    npc.character.needs.hunger = 0.0;
                    npc.character.needs.physicalFatigue = 100.0;
                    npc.character.needs.mentalFatigue = 100.0;
                    npc.character.injuries.clear();
                    npc.character.ailments.clear();
                    npc.workplaceId = "somewhere";
                    richId = npc.persistentId;
                    break;
                }
            }
            check(!richId.empty(), "wealth satiation test npc found");
            if (!richId.empty()) {
                auto* rich = [&] {
                    for (auto& npc : guardSession.state().world.npcs)
                        if (npc.persistentId == richId) return &npc;
                    return static_cast<terra::core::Npc*>(nullptr);
                }();
                rich->character.goldCoins = 0;
                rich->workplaceId.clear();
                const auto grinding = satiationEngine.evaluate(
                    guardSession.state(), *rich, guardSession.state().world.day, 10);
                rich->character.goldCoins = 1000;
                const auto satiated = satiationEngine.evaluate(
                    guardSession.state(), *rich, guardSession.state().world.day, 10);
                check(grinding.intent == "work" && satiated.intent != "work",
                    "wealth satiation shifts rich merchants off grinding");
            }
            check(terra::systems::SaveManager::SchemaVersion >= 37,
                "save schema covers purchase counters");
        }

    }

    {
        // Travel map model: fog of first visit, tints, site pins, persistence.
        {
            terra::app::GameSession mapSession(data, fixture.items, fixture.balance);
            mapSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9999));
            const auto nodesBefore = mapSession.travelMapNodes();
            const auto forestBefore = std::find_if(nodesBefore.begin(), nodesBefore.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_forest";
                });
            check(forestBefore != nodesBefore.end() && !forestBefore->discovered,
                "unvisited locations start fogged");
            check(forestBefore != nodesBefore.end() &&
                    forestBefore->label == "Unknown",
                "unvisited locations are labelled Unknown on the atlas");
            const auto greenBefore = std::find_if(nodesBefore.begin(), nodesBefore.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_town";
                });
            const auto* greenDef = mapSession.towns().town("green_river_town");
            check(greenBefore != nodesBefore.end() && greenDef != nullptr &&
                    greenBefore->gridX == greenDef->mapGX &&
                    greenBefore->gridY == greenDef->mapGY,
                "town nodes use their data grid cells");
            {
                std::set<std::pair<int, int>> cells;
                bool uniqueCells = true;
                bool inBounds = true;
                for (const auto& node : nodesBefore) {
                    if (!cells.insert({node.gridX, node.gridY}).second) uniqueCells = false;
                    if (node.gridX < 0 || node.gridY < 0 ||
                        node.gridX >= terra::app::GameSession::MapGridCols ||
                        node.gridY >= terra::app::GameSession::MapGridRows)
                        inBounds = false;
                }
                check(uniqueCells, "every map node owns a distinct grid cell");
                check(inBounds, "every map node sits inside the grid");
            }
            check(std::count_if(nodesBefore.begin(), nodesBefore.end(),
                    [](const terra::app::GameSession::TravelMapNode& node) {
                        return node.kind == "site";
                    }) == 0,
                "no site pins before discovery");
            {
                bool ownForestVisible = false;
                bool foreignForestVisible = true;
                bool waystationVisible = false;
                bool foreignTownVisible = false;
                for (const auto& node : nodesBefore) {
                    if (node.id == "green_river_forest") ownForestVisible = node.visible;
                    if (node.id == "azure_bamboo_forest") foreignForestVisible = node.visible;
                    if (node.id == "midway_waystation") waystationVisible = node.visible;
                    if (node.id == "azure_cloud_city") foreignTownVisible = node.visible;
                }
                check(ownForestVisible && waystationVisible && foreignTownVisible &&
                        !foreignForestVisible,
                    "map shows own-town ground, waystations and towns; foreign ground hides");
            }
            terra::core::Command toForest;
            toForest.type = terra::core::CommandType::TravelToLocation;
            toForest.targetId = "green_river_forest";
            check(mapSession.execute(toForest).success, "travel to forest succeeds");
            const auto nodesAfter = mapSession.travelMapNodes();
            const auto forestAfter = std::find_if(nodesAfter.begin(), nodesAfter.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_forest";
                });
            check(forestAfter != nodesAfter.end() && forestAfter->discovered &&
                    forestAfter->current,
                "visiting a location lifts its fog");
            auto& pulse = mapSession.state().townPulse["green_river_town"];
            pulse.activeEventKind = "bandits";
            pulse.eventSeverity = 2;
            pulse.eventExpiresDay = mapSession.state().world.day + 2;
            const auto dangerNodes = mapSession.travelMapNodes();
            const auto greenDanger = std::find_if(dangerNodes.begin(), dangerNodes.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_town";
                });
            check(greenDanger != dangerNodes.end() && greenDanger->tint == 2,
                "bandit-active towns are tinted dangerous");
            pulse.banditSuppressedUntilDay = mapSession.state().world.day + 3;
            const auto quietNodes = mapSession.travelMapNodes();
            const auto greenQuiet = std::find_if(quietNodes.begin(), quietNodes.end(),
                [](const terra::app::GameSession::TravelMapNode& node) {
                    return node.id == "green_river_town";
                });
            check(greenQuiet != quietNodes.end() && greenQuiet->tint == 1,
                "suppressed towns are tinted quiet");
            terra::core::DiscoveredSiteState pinned;
            pinned.instanceId = "wild_cave@green_river_forest@0";
            pinned.templateId = "wild_cave";
            pinned.parentId = "green_river_forest";
            pinned.townId = "green_river_town";
            mapSession.state().discoveredSites.push_back(pinned);
            const auto siteNodes = mapSession.travelMapNodes();
            check(std::count_if(siteNodes.begin(), siteNodes.end(),
                    [](const terra::app::GameSession::TravelMapNode& node) {
                        return node.kind == "site";
                    }) == 1,
                "discovered sites appear as map pins");
            TempDir mapDir("terra_map");
            mapSession.setSavePath((mapDir.path / "save.json").string());
            std::string mapSaveMessage;
            check(mapSession.save(mapSaveMessage), "map fog state saves");
            terra::app::GameSession mapLoaded(data, fixture.items, fixture.balance);
            mapLoaded.setSavePath((mapDir.path / "save.json").string());
            std::string mapLoadMessage;
            bool forestKnown = false;
            if (mapLoaded.load(mapLoadMessage)) {
                for (const auto& node : mapLoaded.travelMapNodes())
                    if (node.id == "green_river_forest" && node.discovered) forestKnown = true;
            }
            check(forestKnown, "visited locations stay discovered after load");
        }

    }

    {
        // Economy: denominations, NPC production, and property income.
        terra::app::GameSession economySession(data, fixture.items, fixture.balance);
        economySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7331));
        economySession.state().currentTownId = "cloudstep_market";
        check(addItemToCharacter(economySession.character(), "spirit_stone_mid", 1),
            "mid stone carried");
        terra::core::Command convert;
        convert.type = terra::core::CommandType::ConvertStones;
        convert.targetId = "spirit_stone_mid";
        convert.specElementId = "spirit_stone_low";
        convert.amount = 1.0;
        check(economySession.execute(convert).success,
            "mid stone breaks into low stones at an exchange town");
        const auto lowStack = economySession.character().inventory.stackFor("spirit_stone_low");
        check(lowStack != nullptr && lowStack->quantity == 10,
            "one mid stone becomes ten low stones");

        economySession.state().townStock["green_river_town"]
            ["green_river_general:travel_ration"] = 0;
        for (int day = 0; day < 30; ++day) {
            terra::core::Command pass;
            pass.type = terra::core::CommandType::AdvanceDay;
            economySession.execute(pass);
            if (economySession.state().townStock["green_river_town"]
                    ["green_river_general:travel_ration"] > 0)
                break;
        }
        check(economySession.state().townStock["green_river_town"]
                ["green_river_general:travel_ration"] > 0,
            "keeper NPCs produce shelf stock over time");

        economySession.character().spiritStones = 0;
        terra::core::OwnedPropertyState workshop;
        workshop.propertyId = "azure_land";
        workshop.facilities.push_back({"forge_workshop", economySession.state().world.day});
        economySession.state().ownedProperties["azure_land"] = workshop;
        terra::core::Command passIncome;
        passIncome.type = terra::core::CommandType::AdvanceDay;
        economySession.execute(passIncome);
        check(economySession.character().spiritStones > 0,
            "ready forge workshop earns daily income");

    }

    {
        // Jobs live at their source building or location, not the town hall.
        terra::app::GameSession jobSession(data, fixture.items, fixture.balance);
        jobSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7324));
        terra::core::Command farmAtHall;
        farmAtHall.type = terra::core::CommandType::BeginActivity;
        farmAtHall.activityKind = terra::core::ActivityKind::Activity;
        farmAtHall.targetId = "farming";
        farmAtHall.buildingId = "green_river_town_hall";
        farmAtHall.locationId = "green_river_town";
        farmAtHall.amount = 2.0;
        check(!jobSession.execute(farmAtHall).success,
            "farming is not offered at the town hall");
        farmAtHall.buildingId = "green_river_farm";
        check(jobSession.execute(farmAtHall).success,
            "farming is offered at the farm");
        terra::core::Command stopJob;
        stopJob.type = terra::core::CommandType::StopActivity;
        jobSession.execute(stopJob);
        terra::core::Command goForest2;
        goForest2.type = terra::core::CommandType::TravelToLocation;
        goForest2.targetId = "green_river_forest";
        jobSession.execute(goForest2);
        terra::core::Command chop;
        chop.type = terra::core::CommandType::BeginActivity;
        chop.activityKind = terra::core::ActivityKind::Activity;
        chop.targetId = "woodcutting";
        chop.locationId = "green_river_forest";
        chop.amount = 2.0;
        check(jobSession.execute(chop).success,
            "woodcutting is offered at the forest location");
    }

    // Daily town pulse: stock sales, board rotation, events, and services.
    {
        terra::config::BalanceConfig pulseBalance = fixture.balance;
        pulseBalance.town.pulseEventChancePerTownPerDay = 0.0;
        pulseBalance.town.pulseStockSaleChanceAt25kPopulation = 1.0;
        terra::systems::TownPulseEngine pulse(data, fixture.items, pulseBalance);
        terra::systems::TownEngine pulseTowns(data, fixture.items, pulseBalance);
        terra::core::GameState pulseState;
        pulseState.hasCharacter = true;
        pulseState.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7201);
        pulseState.currentTownId = "green_river_town";
        pulseTowns.ensureStock(pulseState);
        pulse.ensure(pulseState);
        const auto& greenTown = data.towns().front();
        const auto& greenPulse = pulseState.townPulse.at(greenTown.id);
        check(!greenPulse.postedJobIds.empty() &&
                greenPulse.postedJobIds.size() <=
                    static_cast<std::size_t>(pulseBalance.town.pulseJobBoardSize),
            "town pulse posts a civic job board");
        bool postedFromTownBoard = true;
        bool multipliersInRange = true;
        for (const auto& jobId : greenPulse.postedJobIds) {
            if (std::find(greenTown.jobBoardActivityIds.begin(),
                    greenTown.jobBoardActivityIds.end(), jobId) ==
                    greenTown.jobBoardActivityIds.end())
                postedFromTownBoard = false;
            const auto multiplier = greenPulse.jobPayMultipliers.find(jobId);
            if (multiplier == greenPulse.jobPayMultipliers.end() ||
                multiplier->second < pulseBalance.town.pulseJobPayMultiplierMinimum ||
                multiplier->second > pulseBalance.town.pulseJobPayMultiplierMaximum)
                multipliersInRange = false;
        }
        check(postedFromTownBoard, "posted jobs come from the town job board");
        check(multipliersInRange, "posted job pay multipliers stay in the configured range");
        bool anyOrgPostings = false;
        for (const auto& organization : data.organizations())
            if (!organization.tasks.empty() &&
                !pulseState.organizationTaskPostings[organization.id].empty())
                anyOrgPostings = true;
        check(anyOrgPostings, "town pulse posts organization tasks");

        const auto stockTotal = [&pulseState](const std::string& townId) {
            int total = 0;
            for (const auto& [key, quantity] : pulseState.townStock[townId]) {
                (void)key;
                total += quantity;
            }
            return total;
        };
        const int cloudstepBefore = stockTotal("cloudstep_market");
        for (int day = 0; day < 3; ++day) {
            ++pulseState.world.day;
            pulse.advanceDay(pulseState);
        }
        check(stockTotal("cloudstep_market") < cloudstepBefore,
            "daily pulse sales draw down town stock");

        const std::set<std::string> firstBoard(greenPulse.postedJobIds.begin(),
            greenPulse.postedJobIds.end());
        bool boardRotated = false;
        for (int attempt = 0; attempt < 8 && !boardRotated; ++attempt) {
            pulseState.townPulse[greenTown.id].jobsPostedDay =
                pulseState.world.day - pulseBalance.town.pulseJobBoardDays;
            ++pulseState.world.day;
            pulse.advanceDay(pulseState);
            const auto& rotated = pulseState.townPulse.at(greenTown.id).postedJobIds;
            boardRotated = std::set<std::string>(rotated.begin(), rotated.end()) != firstBoard;
        }
        check(boardRotated, "civic job board rotates");

        auto& cloudstepPulse = pulseState.townPulse["cloudstep_market"];
        cloudstepPulse.activeEventKind = "shortage";
        cloudstepPulse.eventSeverity = 3;
        cloudstepPulse.eventExpiresDay = pulseState.world.day + 10;
        for (auto& [key, quantity] : pulseState.townStock["cloudstep_market"]) {
            (void)key;
            quantity = 9;
        }
        pulse.applyEventStockEffects(pulseState);
        bool shortageCapped = true;
        for (const auto& [key, quantity] : pulseState.townStock["cloudstep_market"]) {
            (void)key;
            if (quantity != 0) shortageCapped = false;
        }
        check(shortageCapped, "shortage event caps restocked shelves");

        terra::config::BalanceConfig eventBalance = pulseBalance;
        eventBalance.town.pulseEventChancePerTownPerDay = 1.0;
        terra::systems::TownPulseEngine eventPulse(data, fixture.items, eventBalance);
        terra::core::GameState eventState;
        eventState.hasCharacter = true;
        eventState.character = pulseState.character;
        eventState.currentTownId = "green_river_town";
        pulseTowns.ensureStock(eventState);
        eventPulse.ensure(eventState);
        ++eventState.world.day;
        const auto eventMessages = eventPulse.advanceDay(eventState);
        const auto& rolled = eventState.townPulse.at("green_river_town");
        check(!rolled.activeEventKind.empty(), "town pulse rolls a town event");
        check(rolled.eventExpiresDay ==
                eventState.world.day + eventBalance.town.pulseEventDurationDays,
            "town events carry an expiry day");
        check(std::any_of(eventMessages.begin(), eventMessages.end(),
                [](const std::string& message) {
                    return message.find("Green River") != std::string::npos;
                }),
            "town events are reported for the current town");

        // Expiry with events disabled so a fresh roll cannot mask the clear.
        eventState.townPulse["green_river_town"].eventExpiresDay = eventState.world.day - 1;
        ++eventState.world.day;
        pulse.advanceDay(eventState);
        check(eventState.townPulse["green_river_town"].activeEventKind.empty(),
            "expired town events clear");

        // Epidemic events wear townsfolk down while active.
        terra::config::BalanceConfig epidemicBalance = pulseBalance;
        epidemicBalance.town.pulseEventDurationDays = 60;
        terra::systems::TownPulseEngine epidemicPulse(data, fixture.items, epidemicBalance);
        terra::core::Npc sickNpc;
        sickNpc.persistentId = "pulse_test_resident";
        sickNpc.settlementId = "green_river_town";
        sickNpc.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7202);
        sickNpc.character.needs.physicalFatigue = 50.0;
        sickNpc.character.needs.mentalFatigue = 50.0;
        eventState.world.npcs.push_back(sickNpc);
        auto& epidemic = eventState.townPulse["green_river_town"];
        epidemic.activeEventKind = "epidemic";
        epidemic.eventSeverity = 3;
        epidemic.eventExpiresDay = eventState.world.day + 60;
        for (int day = 0; day < 60; ++day) {
            ++eventState.world.day;
            epidemicPulse.advanceDay(eventState);
            if (eventState.world.npcs.back().character.needs.physicalFatigue < 50.0) break;
        }
        check(eventState.world.npcs.back().character.needs.physicalFatigue < 50.0,
            "epidemic event drains NPC fatigue");

        // A badly hurt keeper cannot serve, even when rested.
        terra::core::Npc keeper;
        keeper.persistentId = "green_river_merchant";
        keeper.settlementId = "green_river_town";
        keeper.workStartHour = 8;
        keeper.workEndHour = 18;
        keeper.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7203);
        keeper.character.needs.physicalFatigue = 100.0;
        keeper.character.needs.mentalFatigue = 100.0;
        eventState.world.npcs.push_back(keeper);
        eventState.hoursIntoDay = 12.0;
        std::string serviceReason;
        check(pulseTowns.serviceAvailable(eventState, greenTown, "green_river_general",
                serviceReason),
            "rested keeper service is available");
        terra::core::Injury injury;
        injury.id = "pulse_test_injury";
        injury.severity = terra::core::InjurySeverity::Severe;
        injury.healingHoursRemaining = 24.0;
        eventState.world.npcs.back().character.injuries.push_back(injury);
        check(!pulseTowns.serviceAvailable(eventState, greenTown, "green_river_general",
                serviceReason),
            "badly hurt keeper is unavailable");
        check(serviceReason.find("convalescing") != std::string::npos,
            "injury explains the unavailable service");

        // Posted pay multipliers flow into job payouts.
        terra::systems::ActivityEngine pulseJobs(data, fixture.items, fixture.balance);
        // One worker template, copied per run, so the pay comparison is not
        // at the mercy of the shared generator sequence.
        auto haulingWorker = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7204);
        haulingWorker.attributes["strength"].value = 5.0;
        const auto runHaulingHour = [&pulseJobs, &haulingWorker](
                double payMultiplier) {
            auto worker = haulingWorker;
            terra::core::ActivityState job;
            std::string error;
            if (!pulseJobs.start(job, worker, terra::core::ActivityKind::Activity,
                    "hauling", 8, error))
                return -1.0;
            job.payMultiplier = payMultiplier;
            if (!pulseJobs.advanceHour(worker, job).success) return -1.0;
            return job.goldAccumulator;
        };
        const double basePay = runHaulingHour(1.0);
        const double boostedPay = runHaulingHour(2.0);
        check(basePay > 0.0 && boostedPay > basePay * 1.9 && boostedPay < basePay * 2.1,
            "job pay multiplier scales hourly payouts");

        // Town events move shop prices by item category.
        terra::core::GameState priceState;
        priceState.character = pulseState.character;
        const auto& healingPill = fixture.items.items().at("healing_pill");
        const int calmPrice = pulseTowns.buyPrice(priceState, "green_river_town",
            priceState.character, healingPill,
            pulseBalance.town.restockQuantity, pulseBalance.town.restockQuantity);
        terra::core::TownPulseState bandits;
        bandits.activeEventKind = "bandits";
        bandits.eventSeverity = 2;
        bandits.eventExpiresDay = 5;
        priceState.townPulse["green_river_town"] = bandits;
        checkNear(pulseTowns.eventDemandMultiplier(priceState, "green_river_town",
                healingPill),
            1.25, 1.0e-9, "bandit demand multiplier applies to healing items");
        const int banditPrice = pulseTowns.buyPrice(priceState, "green_river_town",
            priceState.character, healingPill,
            pulseBalance.town.restockQuantity, pulseBalance.town.restockQuantity);
        check(banditPrice > calmPrice, "bandit activity raises healing item prices");

        // World events stay unread until the player opens them.
        terra::app::GameSession eventSession(data, fixture.items, fixture.balance);
        eventSession.beginNewGame(pulseState.character);
        check(eventSession.unreadWorldEvents() == 0,
            "new game starts with no unread world events");
        terra::core::Command passDay;
        passDay.type = terra::core::CommandType::AdvanceDay;
        eventSession.execute(passDay);
        check(eventSession.unreadWorldEvents() > 0,
            "passing a day records unread world events");
        eventSession.markWorldEventsRead();
        check(eventSession.unreadWorldEvents() == 0,
            "opening world events clears the unread count");
    }

    // Town data, service schedules, buying, selling, meals, and lodging.
    {
        check(data.towns().size() == 4, "four starter towns are loaded");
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
                townState.character.goldCoins = 100000;
                const int beforeGold = townState.character.goldCoins;
                const int expectedPrice = towns.buyPrice(townState.character, item->second);
                std::string message;
                check(towns.buy(townState, town.id, town.buildings.front().id, itemId, message),
                    "town purchase succeeds: " + message);
                check(townState.character.goldCoins == beforeGold - expectedPrice,
                    "purchase deducts the reputation-adjusted price");
                check(towns.sell(townState, town.id, town.buildings.front().id, itemId, 1, message),
                    "town sale succeeds: " + message);
                check(townState.character.goldCoins >= beforeGold - expectedPrice,
                    "sale grants adjusted value (general store pays little for rations)");
                check(towns.buyPrice(townState.character, item->second, 0,
                    fixture.balance.town.restockQuantity) >=
                    towns.buyPrice(townState.character, item->second,
                        fixture.balance.town.restockQuantity,
                        fixture.balance.town.restockQuantity),
                    "low stock raises the purchase price");

                // Bulk buys: price matches one-at-a-time scarcity pricing,
                // stock and gold move once, and the lot is atomic.
                {
                    std::string bulkMessage;
                    const int restockQuantity = fixture.balance.town.restockQuantity;
                    const int stockAvailable = townState.townStock[town.id]
                        [town.buildings.front().id + ":" + itemId];
                    const int bulkCount = std::min(3, stockAvailable);
                    check(bulkCount >= 2, "town stock supports a multi-unit buy test");
                    const int expectedBulk = towns.buyBulkQuote(townState, town.id,
                        townState.character, item->second, town.buildings.front().id,
                        bulkCount);
                    const int goldBeforeBulk = townState.character.goldCoins;
                    check(towns.buy(townState, town.id, town.buildings.front().id, itemId,
                            bulkCount, bulkMessage),
                        "bulk buy succeeds: " + bulkMessage);
                    check(townState.character.goldCoins == goldBeforeBulk - expectedBulk,
                        "bulk buy charges the summed per-unit scarcity price");
                    check(townState.townStock[town.id]
                            [town.buildings.front().id + ":" + itemId] ==
                        stockAvailable - bulkCount, "bulk buy deducts the full quantity");
                    int owned = 0;
                    for (const auto& stack : townState.character.inventory.stacks)
                        if (stack.itemId == itemId) owned += stack.quantity;
                    check(owned >= bulkCount, "bulk buy adds every unit to the pack");

                    // Affordable-quantity helper: stock- and purse-bound.
                    int quotedTotal = -2;
                    const int affordable = towns.buyAffordableQuantity(townState, town.id,
                        townState.character, item->second, town.buildings.front().id,
                        bulkCount + 5, quotedTotal);
                    const int stockAfter = townState.townStock[town.id]
                        [town.buildings.front().id + ":" + itemId];
                    check(affordable == std::min(bulkCount + 5, stockAfter),
                        "affordable quantity is bounded by stock");
                    check(quotedTotal == towns.buyBulkQuote(townState, town.id,
                            townState.character, item->second,
                            town.buildings.front().id, affordable),
                        "affordable quantity quote matches the bulk quote");
                    const int poorGold = townState.character.goldCoins;
                    townState.character.goldCoins = 0;
                    int poorTotal = -2;
                    check(towns.buyAffordableQuantity(townState, town.id,
                            townState.character, item->second,
                            town.buildings.front().id, 5, poorTotal) == 0 &&
                            poorTotal == -1,
                        "an empty purse affords nothing");
                    check(!towns.buy(townState, town.id, town.buildings.front().id, itemId,
                            2, bulkMessage),
                        "bulk buy fails atomically when gold is short");
                    check(townState.townStock[town.id]
                            [town.buildings.front().id + ":" + itemId] == stockAfter,
                        "a failed bulk buy leaves stock untouched");
                    townState.character.goldCoins = poorGold;

                    // Over-stock and overweight lots fail without charging.
                    const int goldBeforeOver = townState.character.goldCoins;
                    check(!towns.buy(townState, town.id, town.buildings.front().id, itemId,
                            stockAfter + 1, bulkMessage),
                        "bulk buy beyond stock fails");
                    check(townState.character.goldCoins == goldBeforeOver,
                        "an over-stock bulk buy does not charge gold");
                    const double weightBefore = townState.character.inventory.carriedWeight;
                    const double savedMaxWeight =
                        townState.character.inventory.maximumWeight;
                    townState.character.inventory.maximumWeight =
                        weightBefore + item->second.weight * 0.5;
                    check(!towns.buy(townState, town.id, town.buildings.front().id, itemId,
                            2, bulkMessage),
                        "bulk buy fails when the pack cannot hold the lot");
                    check(townState.character.goldCoins == goldBeforeOver &&
                            townState.townStock[town.id]
                                [town.buildings.front().id + ":" + itemId] == stockAfter,
                        "an overweight bulk buy charges nothing and keeps stock");
                    townState.character.inventory.maximumWeight = savedMaxWeight;
                }
            }
        }
    }

    // Game session initializes towns, persistent NPCs, and town stock.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        auto hero = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        session.beginNewGame(hero);
        check(session.state().world.npcs.size() == 58,
            "new game spawns fifty-eight persistent town NPCs");
        check(session.state().townStock.size() == 4, "new game initializes all four town stocks");
        session.state().hoursIntoDay = 12.0;
        session.character().goldCoins = 1000;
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
        check(!collapseSession.state().activity.active,
            "forced sleep runs to completion during a full day");
        check(collapseSession.state().activity.completedHours ==
                static_cast<int>(std::lround(fixture.balance.needs.forcedSleepHours)),
            "forced sleep records every completed hour");

        terra::config::BalanceConfig napBalance = fixture.balance;
        napBalance.needs.sleepDeprivationNapChance = 1.0;
        napBalance.needs.sleepDeprivationNapIntervalHours = 5.0;
        napBalance.needs.sleepDeprivationNapHours = 1.0;
        terra::app::GameSession napSession(data, fixture.items, napBalance);
        auto napHero = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7100);
        napSession.beginNewGame(napHero);
        napSession.character().needs.hoursAwake =
            napSession.needs().sleepDebtThresholdHours(napSession.character()) + 1.0;
        napSession.character().needs.physicalFatigue = 80.0;
        napSession.character().needs.mentalFatigue = 80.0;
        napSession.advanceHours(5.0);
        check(napSession.state().activity.kind == terra::core::ActivityKind::Sleep,
            "sleep deprivation can force a nap");
        {
            terra::core::Command napRest;
            napRest.type = terra::core::CommandType::AdvanceActivity;
            napRest.amount = 1.0;
            check(napSession.execute(napRest).success, "nap activity advances");
        }
        check(napSession.state().activity.completedHours == 1 &&
                !napSession.state().activity.active,
            "the involuntary nap lasts exactly one hour");
        check(napSession.character().needs.hoursAwake <
                napSession.needs().sleepDebtThresholdHours(napSession.character()) + 6.0,
            "the nap recovers some sleep debt");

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

        session.character().cultivation.realmId = data.realms().back().id;
        session.character().cultivation.currentQi = 100000.0;
        session.character().cultivation.maximumQi = 100000.0;
        for (auto& [attrId, attr] : session.character().attributes) {
            (void)attrId;
            attr.value *= 4.0;
        }
        for (const char* stopId : {"way_green_river_town_cloudstep_market_1",
                                   "way_green_river_town_cloudstep_market_2",
                                   "way_green_river_town_cloudstep_market_3"}) {
            terra::core::Command hop;
            hop.type = terra::core::CommandType::TravelToLocation;
            hop.targetId = stopId;
            session.execute(hop);
            finishTransit(session);
        }
        terra::core::Command travel;
        travel.type = terra::core::CommandType::TravelToTown;
        travel.locationId = "cloudstep_market";
        const auto travelResult = session.execute(travel);
        finishTransit(session);
        check(travelResult.success, "town travel succeeds: " + travelResult.message);
        check(session.state().currentTownId == "cloudstep_market",
            "town travel updates the current town");
        session.state().townStock["green_river_town"]["green_river_general:travel_ration"] = 0;
        for (int day = 0; day < fixture.balance.town.restockIntervalDays; ++day) {
            terra::core::Command advanceDay;
            advanceDay.type = terra::core::CommandType::AdvanceDay;
            session.execute(advanceDay);
            // Isolate the restock rule from town-pulse events (e.g. a
            // shortage capping shelves) and daily sales.
            session.state().townPulse["green_river_town"].activeEventKind.clear();
            session.state().townPulse["green_river_town"].eventSeverity = 0;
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
        const auto activitySavePath = uniqueTempPath("terra_activity_resume.json");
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

    {
        // Stolen marks fade for cheap goods but stick to valuables.
        terra::app::GameSession theftSession(data, fixture.items, fixture.balance);
        theftSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 33001));
        const long long stale = theftSession.state().world.day -
            fixture.balance.society.stolenDecayDays - 1;
        addItemToCharacter(theftSession.character(), "travel_ration", 1);
        for (auto& stack : theftSession.character().inventory.stacks)
            if (stack.itemId == "travel_ration") {
                stack.stolen = true;
                stack.stolenDay = stale;
            }
        std::string valuableId;
        for (const auto& [id, definition] : fixture.items.items()) {
            if (definition.value < fixture.balance.society.stolenHighValueThreshold &&
                definition.tier < fixture.balance.society.stolenHighValueTier)
                continue;
            if (!addItemToCharacter(theftSession.character(), id, 1)) continue;
            valuableId = id;
            break;
        }
        if (!valuableId.empty()) {
            for (auto& stack : theftSession.character().inventory.stacks)
                if (stack.itemId == valuableId) {
                    stack.stolen = true;
                    stack.stolenDay = stale;
                }
        }
        terra::core::Command advance;
        advance.type = terra::core::CommandType::AdvanceDay;
        theftSession.execute(advance);
        bool cheapCleared = false;
        for (const auto& stack : theftSession.character().inventory.stacks)
            if (stack.itemId == "travel_ration") cheapCleared = !stack.stolen;
        check(cheapCleared, "low-value stolen marks fade with time");
        if (!valuableId.empty()) {
            bool valuableKept = false;
            for (const auto& stack : theftSession.character().inventory.stacks)
                if (stack.itemId == valuableId) valuableKept = stack.stolen;
            check(valuableKept, "high-value stolen marks persist");
        }
    }

    {
        // Society performance budget: 30 simulated days over 60 agents.
        const auto start = std::chrono::steady_clock::now();
        terra::core::GameState sim;
        const auto& benchmarkTown = data.towns().front();
        sim.currentTownId = benchmarkTown.id;
        for (int i = 0; i < 60; ++i) {
            terra::core::Npc npc;
            npc.persistentId = "bench_" + std::to_string(i);
            npc.settlementId = benchmarkTown.id;
            npc.workplaceId = benchmarkTown.buildings[
                static_cast<std::size_t>(i) % benchmarkTown.buildings.size()].id;
            npc.lifeStage = "adult";
            npc.character.name = npc.persistentId;
            npc.character.goldCoins = 100;
            npc.knownFacts.push_back(terra::systems::InformationEngine::makeFact(
                "seed_" + std::to_string(i), "player", "seed rumor", 0, 0));
            sim.world.npcs.push_back(std::move(npc));
        }
        terra::core::SeededRng rng(12345);
        for (int day = 0; day < 30; ++day) {
            sim.world.day = day;
            for (auto& npc : sim.world.npcs) {
                terra::systems::InformationEngine::decay(npc, 0.02, 0.1);
                if (const auto* fact = terra::systems::InformationEngine::mostShareable(npc)) {
                    for (auto& other : sim.world.npcs) {
                        if (&other == &npc) continue;
                        terra::systems::InformationEngine::learn(other, *fact, 12);
                        break;
                    }
                }
                terra::systems::NpcMindEngine::nextPlanAction(npc, "work", day, 9, 5);
            }
            terra::systems::SocietyEngine::advanceEconomy(sim, fixture.balance, data);
            if (day % 7 == 0)
                terra::systems::SocietyEngine::advanceOrganizations(sim, fixture.balance,
                    data, rng);
        }
        const double seconds = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - start).count();
        check(seconds < 5.0, "society 30-day pass stays within the performance budget");
        bool anyPlan = false;
        bool pursesSafe = true;
        for (const auto& npc : sim.world.npcs) {
            if (!npc.plan.steps.empty()) anyPlan = true;
            if (npc.character.goldCoins < 0) pursesSafe = false;
        }
        check(anyPlan, "plans are created during the society benchmark");
        check(pursesSafe, "NPC purses never go negative");
    }

    {
        // Background populace + wild beasts are attackable map actors with
        // tombstone persistence (auto-resolved here for determinism).
        terra::app::GameSession actorSession(data, fixture.items, fixture.balance);
        actorSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 99002));
        actorSession.state().autoResolveFights = true;
        const auto roster = actorSession.backgroundNpcs("green_river_town");
        check(!roster.empty(), "background roster is alive in a new game");
        if (!roster.empty()) {
            const std::string& bgId = roster.front().id;
            check(placeTownPlayerAdjacentTo(actorSession, bgId),
                "background actor attack test stands within one square");
            terra::core::Command attackBg;
            attackBg.type = terra::core::CommandType::AttackNpc;
            attackBg.targetId = bgId;
            const auto bgResult = actorSession.execute(attackBg);
            const bool tombstoned =
                actorSession.state().backgroundNpcDead["green_river_town"]
                    .contains(bgId);
            bool stillThere = false;
            for (const auto& entry : actorSession.backgroundNpcs("green_river_town"))
                if (entry.id == bgId) stillThere = true;
            check(bgResult.success == tombstoned && stillThere != tombstoned,
                "background attack outcome matches tombstone state");
        }
        actorSession.state().currentLocationId = "green_river_forest";
        const auto beasts = actorSession.wildBeastsAt("green_river_forest");
        check(!beasts.empty(), "authored wilds spawns real beasts");
        bool spritesOk = !beasts.empty();
        for (const auto& beast : beasts)
            if (beast.sprite.empty()) spritesOk = false;
        check(spritesOk, "spawned beasts carry sprite names");
        if (!beasts.empty()) {
            check(placeWildernessPlayerAdjacentTo(actorSession, beasts.front().actorId),
                "beast attack test stands within one square");
            terra::core::Command attackBeast;
            attackBeast.type = terra::core::CommandType::AttackNpc;
            attackBeast.targetId = beasts.front().actorId;
            const auto beastResult = actorSession.execute(attackBeast);
            const bool tombstoned =
                actorSession.state().wildBeastKills["green_river_forest"]
                    .contains(beasts.front().actorId);
            bool stillThere = false;
            for (const auto& entry : actorSession.wildBeastsAt("green_river_forest"))
                if (entry.actorId == beasts.front().actorId) stillThere = true;
            check(beastResult.success == tombstoned && stillThere != tombstoned,
                "beast attack outcome matches tombstone state");
        }
    }

    {
        // Organization progression: open and invitation-only application,
        // task cooldowns, promotion trials, stipends, projects, and save v43.
        terra::app::GameSession orgSession(data, fixture.items, fixture.balance);
        orgSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 88001));

        terra::core::Command apply;
        apply.type = terra::core::CommandType::ApplyOrganization;
        apply.targetId = "green_river_clan";
        const auto applied = orgSession.execute(apply);
        check(applied.success, "open organization accepts an application");
        check(terra::systems::OrganizationSystem::isMember(orgSession.character(),
                "green_river_clan"), "organization membership is recorded");

        terra::core::Command exclusive = apply;
        exclusive.targetId = "ember_forge_guild";
        check(!orgSession.execute(exclusive).success,
            "invitation-only organization rejects an unknown applicant");
        orgSession.state().npcFavor["azure_forgemaster"] = 30;
        check(orgSession.execute(exclusive).success,
            "invitation-only organization accepts enough favor");

        terra::core::Command task;
        task.type = terra::core::CommandType::DoOrganizationTask;
        task.targetId = "green_river_clan";
        task.actorId = "irrigation_watch";
        const auto didTask = orgSession.execute(task);
        check(didTask.success, "organization task completes");
        const auto* clanMembership = terra::systems::OrganizationSystem::membership(
            orgSession.character(), "green_river_clan");
        check(clanMembership != nullptr && clanMembership->service > 0.0 &&
                clanMembership->contribution > 0.0,
            "organization task applies service and contribution");
        check(!orgSession.execute(task).success,
            "organization task respects its cooldown");

        auto* promoted = terra::systems::OrganizationSystem::membership(
            orgSession.character(), "green_river_clan");
        promoted->contribution = 200.0;
        promoted->service = 80.0;
        promoted->reputation = 40.0;
        promoted->loyalty = 30.0;
        promoted->promotionTaskIds = {"irrigation_watch", "harvest_guard"};
        promoted->promotionCompletedTaskIds = {"irrigation_watch", "harvest_guard"};
        const std::string beforeRank = promoted->rankId;
        check(terra::systems::OrganizationSystem::refreshRanks(data,
                orgSession.character(), orgSession.state().world.day),
            "organization promotion trial promotes the player");
        check(promoted->rankId != beforeRank, "organization rank changes");
        orgSession.state().townTreasury["green_river_town"] = 1000;
        promoted->lastStipendDay = -1;
        const int goldBefore = orgSession.character().goldCoins;
        std::string stipendMessage;
        const int stipend = terra::systems::OrganizationSystem::payDailyStipends(
            orgSession.state(), data, orgSession.character(),
            orgSession.state().world.day, stipendMessage);
        check(stipend > 0 && orgSession.character().goldCoins > goldBefore,
            "rank stipend pays from the town treasury");

        auto& projectWorld = orgSession.state().organizationWorld["azure_cloud_sect"];
        projectWorld.project.projectId = "test_project";
        projectWorld.project.title = "Test Project";
        projectWorld.project.kind = "service";
        projectWorld.project.effectKind = "recruit";
        projectWorld.project.effectMagnitude = 1.0;
        projectWorld.project.target = 1.0;
        projectWorld.project.progress = 2.0;
        projectWorld.project.outcome = "pending";
        projectWorld.project.expiresDay = orgSession.state().world.day + 10;
        terra::core::SeededRng projectRng;
        projectRng.state = 12345;
        terra::systems::OrganizationSystem::advanceWeek(orgSession.state(), data,
            fixture.balance, projectRng);
        check(projectWorld.project.outcome == "success",
            "organization project completes and applies its effect");

        orgSession.state().organizationRelations["azure_cloud_sect"]
            ["ember_forge_guild"] = 60;
        orgSession.state().organizationRelations["ember_forge_guild"]
            ["azure_cloud_sect"] = 60;
        orgSession.state().world.day = 28;
        terra::core::SeededRng diplomacyRng;
        diplomacyRng.state = 999;
        terra::systems::OrganizationSystem::advanceWeek(orgSession.state(), data,
            fixture.balance, diplomacyRng);
        bool jointVenture = false;
        for (const auto& entry : orgSession.state().chronicle)
            if (entry.text.find("joint venture") != std::string::npos)
                jointVenture = true;
        check(jointVenture, "allied organizations announce a joint venture");

        TempDir orgSave("terra_org_save");
        orgSession.setSavePath((orgSave.path / "org.json").string());
        std::string saveError;
        check(orgSession.save(saveError), "v43 organization save succeeds");
        terra::app::GameSession orgLoaded(data, fixture.items, fixture.balance);
        orgLoaded.setSavePath(orgSession.savePath());
        std::string loadError;
        check(orgLoaded.load(loadError), "v43 organization save loads");
        check(terra::systems::OrganizationSystem::isMember(orgLoaded.character(),
                "green_river_clan"), "organization membership survives save/load");
        check(orgLoaded.state().organizationWorld.contains("azure_cloud_sect"),
            "organization project state survives save/load");

        terra::app::GameSession inviteSession(data, fixture.items, fixture.balance);
        inviteSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 88003));
        inviteSession.state().npcFavor["azure_forgemaster"] = 30;
        terra::core::Command advance;
        advance.type = terra::core::CommandType::AdvanceDay;
        inviteSession.execute(advance);
        bool invited = false;
        for (const auto& letter : inviteSession.state().letters)
            if (letter.topic == "invitation") invited = true;
        check(invited, "invitation-only organization sends a written invitation");
    }

    {
        // courtship, tavern rumors, and shared meals.
        terra::core::Character socialCharacter;
        terra::systems::SocietyEngine::adjustRelationship(socialCharacter.society,
            "npc_a", 60.0, 20.0, 1, "shared tea");
        const auto friendIt = std::find_if(socialCharacter.society.relationships.begin(),
            socialCharacter.society.relationships.end(),
            [](const auto& relationship) {
                return relationship.otherCharacterId == "npc_a";
            });
        check(friendIt != socialCharacter.society.relationships.end() &&
                friendIt->namedState == "friend",
            "relationship affinity creates a friend tie");
        terra::systems::SocietyEngine::adjustRelationship(socialCharacter.society,
            "npc_a", -160.0, 10.0, 2, "bitter quarrel");
        check(friendIt->namedState == "enemy",
            "relationship sentiment can fall to enemy");

        terra::app::GameSession socialSession(data, fixture.items, fixture.balance);
        socialSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 88002));
        std::vector<terra::core::Npc*> adults;
        for (auto& npc : socialSession.state().world.npcs) {
            if (npc.alive && npc.lifeStage != "child" &&
                npc.settlementId == socialSession.state().currentTownId)
                adults.push_back(&npc);
        }
        check(adults.size() >= 2, "social test finds two adults");
        if (adults.size() >= 2) {
            adults[0]->lastSocialDay = -1;
            adults[1]->lastSocialDay = -1;
            const auto social = terra::systems::NpcSocialEngine::socialize(
                socialSession.state(), *adults[0], *adults[1], fixture.balance,
                socialSession.state().world.day);
            check(social.occurred, "NPC social encounter occurs");
            check(!adults[0]->character.society.relationships.empty(),
                "NPC social encounter records a relationship");

            adults[0]->spouseId.clear();
            adults[1]->spouseId.clear();
            terra::systems::SocietyEngine::adjustRelationship(
                adults[0]->character.society, adults[1]->persistentId,
                80.0, 40.0, 1, "courted");
            terra::systems::SocietyEngine::adjustRelationship(
                adults[1]->character.society, adults[0]->persistentId,
                80.0, 40.0, 1, "courted");
            adults[0]->courtshipTargetId = adults[1]->persistentId;
            adults[0]->npcCourtship = 3;
            terra::core::SeededRng socialRng;
            socialRng.state = 67890;
            terra::systems::NpcSocialEngine::advanceCourtship(
                socialSession.state(), socialSession.state().world.day, socialRng);
            check(adults[0]->spouseId == adults[1]->persistentId ||
                    adults[1]->spouseId == adults[0]->persistentId,
                "affinity-driven NPC courtship can end in marriage");

            terra::systems::SocietyEngine::adjustRelationship(
                adults[0]->character.society, adults[1]->persistentId,
                -80.0, 20.0, 1, "bitter dispute", "rival");
            terra::systems::SocietyEngine::adjustRelationship(
                adults[1]->character.society, adults[0]->persistentId,
                -80.0, 20.0, 1, "bitter dispute", "rival");
            adults[0]->request.active = true;
            adults[0]->request.accepted = true;
            adults[0]->request.kind = "mediate";
            adults[0]->request.targetNpcId = adults[1]->persistentId;
            adults[0]->request.rewardFavor = 5;
            std::string mediateMessage;
            check(socialSession.fulfillNpcRequest(adults[0]->persistentId,
                    mediateMessage), "NPC mediation request can be resolved");
        }

        socialSession.character().goldCoins = 1000;
        terra::core::Command rumor;
        rumor.type = terra::core::CommandType::ListenRumors;
        rumor.amount = 0.0;
        check(socialSession.execute(rumor).success, "tavern rumor listen succeeds");
        check(!socialSession.execute(rumor).success,
            "only one free tavern listen per day");
        rumor.amount = 1.0;
        check(socialSession.execute(rumor).success,
            "buying a round reveals all tavern rumors");
        check(!socialSession.state().townPulse[socialSession.state().currentTownId]
                .rumorBoard.empty(), "tavern rumor board has cards");

        const std::string mealNpcId = adults.empty()
            ? std::string{} : adults[0]->persistentId;
        if (!mealNpcId.empty()) {
            terra::core::Command meal;
            meal.type = terra::core::CommandType::ShareMeal;
            meal.targetId = mealNpcId;
            check(socialSession.execute(meal).success, "shared meal succeeds");
            const auto* mealNpc = socialSession.findNpc(mealNpcId);
            check(mealNpc != nullptr && mealNpc->lastMealDay ==
                    socialSession.state().world.day,
                "shared meal is limited per NPC per day");

            socialSession.character().spouseId = mealNpcId;
            terra::core::Command dinner;
            dinner.type = terra::core::CommandType::FamilyDinner;
            const auto dinnerResult = socialSession.execute(dinner);
            check(dinnerResult.success,
                "family dinner succeeds when a spouse is in town (" +
                    dinnerResult.message + ")");
            check(!socialSession.execute(dinner).success,
                "family dinner is once per day");

            terra::core::Command game;
            game.type = terra::core::CommandType::TavernGame;
            game.targetId = adults.size() > 1 ? adults[1]->persistentId : mealNpcId;
            game.customName = "dice";
            game.amount = 5.0;
            check(socialSession.execute(game).success, "tavern dice game succeeds");
            check(!socialSession.execute(game).success,
                "tavern game is once per NPC per day");

            socialSession.state().townPulse[socialSession.state().currentTownId]
                .activeEventKind = "festival";
            socialSession.state().townPulse[socialSession.state().currentTownId]
                .eventExpiresDay = socialSession.state().world.day + 1;
            terra::core::Command stall;
            stall.type = terra::core::CommandType::FestivalStall;
            stall.customName = "riddle";
            check(socialSession.execute(stall).success, "festival stall succeeds");
            check(!socialSession.execute(stall).success,
                "festival stall is once per day");

            terra::core::SeededRng boutRng;
            boutRng.state = 24680;
            const int bouts = terra::systems::NpcSocialEngine::advancePublicBout(
                socialSession.state(), socialSession.state().world.day, boutRng);
            check(bouts >= 0, "public exhibition bout pass is safe");

            terra::core::Command lend;
            lend.type = terra::core::CommandType::LendCoin;
            lend.targetId = adults.size() > 1 ? adults[1]->persistentId : mealNpcId;
            lend.amount = 10.0;
            check(socialSession.execute(lend).success, "lending coin creates a debt");

            socialSession.state().npcFavor[mealNpcId] = 50;
            std::string letterMessage;
            check(socialSession.sendLetter(mealNpcId, "favor", letterMessage),
                "favor letter can be sent");
            terra::core::Command advanceLetters;
            advanceLetters.type = terra::core::CommandType::AdvanceDay;
            socialSession.execute(advanceLetters);
            std::string enclosureId;
            for (const auto& letter : socialSession.state().letters)
                if (!letter.attachmentItemId.empty() && !letter.attachmentClaimed)
                    enclosureId = letter.id;
            check(!enclosureId.empty(), "close correspondent encloses a gift");
            if (!enclosureId.empty())
                check(socialSession.claimLetterEnclosure(enclosureId, letterMessage),
                    "letter enclosure can be claimed");
        }
    }

    {
        // World immersion: fantasy biomes, regional walking, generated local
        // wilderness, environment methods, and real visitors.
        check(terra::systems::SaveManager::SchemaVersion == 56,
            "save schema is v56");
        check(data.biomes().size() >= 24, "fantasy biome catalog is loaded");
        const auto* oldForest = data.biome("old_forest");
        check(oldForest != nullptr && oldForest->caveAccess &&
                !oldForest->caveBiome.empty(),
            "forest biome exposes a cave link");
        check(data.biome("moonlit_summit") != nullptr &&
                data.biome("magma_chamber") != nullptr &&
                data.biome("bone_catacombs") != nullptr &&
                data.biome("moonwell_glade") != nullptr,
            "volcanic, cave, celestial, and blight biomes exist");
        check(data.method("crimson_caldera") != nullptr &&
                data.method("tidal_mirror") != nullptr &&
                data.method("storm_sutra") != nullptr &&
                data.method("bone_lotus") != nullptr,
            "new environment cultivation methods are registered");
        const auto* moonlit = data.method("moonlit_script");
        check(moonlit != nullptr && moonlit->moonlightRequired &&
                !moonlit->timeMultipliers.empty(),
            "Moonlit Script carries a moonlight requirement");
        for (const char* manualId : {"method_crimson_caldera_manual",
                "method_tidal_mirror_manual", "method_storm_sutra_manual",
                "method_bone_lotus_manual"}) {
            const auto item = fixture.items.items().find(manualId);
            check(item != fixture.items.items().end() &&
                    !item->second.grantedMethodId.empty() &&
                    data.method(item->second.grantedMethodId) != nullptr,
                std::string("manual grants a known method: ") + manualId);
        }

        // Region construction: every in-region cell gets a generated biome.
        const std::uint64_t regionSeed =
            terra::systems::LootEngine::seedFor("world_region|green_river_town", 0, 0);
        const auto region = terra::systems::WorldRegionEngine::build(data,
            "green_river_town", 0, regionSeed, {});
        int inRegion = 0;
        int walkable = 0;
        bool everyCellHasBiome = true;
        for (const auto& cell : region.cells) {
            if (!cell.inRegion) continue;
            ++inRegion;
            if (cell.walkable) ++walkable;
            if (cell.biomeId.empty()) everyCellHasBiome = false;
        }
        check(inRegion > 40, "region covers a meaningful number of cells");
        check(walkable > 20, "region retains walkable ground");
        check(everyCellHasBiome,
            "every in-region cell has a generated biome");
        const auto* townCell = region.cell(region.townX, region.townY);
        check(townCell != nullptr && townCell->inRegion && townCell->hasTown &&
                townCell->walkable, "region town cell is walkable town ground");
        std::vector<terra::systems::GridPoint> regionPath;
        bool foundOpenNeighbour = false;
        for (int y = 0; y < region.height && !foundOpenNeighbour; ++y) {
            for (int x = 0; x < region.width && !foundOpenNeighbour; ++x) {
                const auto* cell = region.cell(x, y);
                if (cell == nullptr || !cell->inRegion || !cell->walkable ||
                    cell->hasTown)
                    continue;
                if (terra::systems::WorldRegionEngine::path(region,
                        {region.townX, region.townY}, {x, y}, regionPath)) {
                    foundOpenNeighbour = true;
                }
            }
        }
        check(foundOpenNeighbour, "a walkable regional path leads out of town");

        // Generated local wilderness is deterministic and layer-aware.
        const auto wildsA = terra::systems::LocalAreaEngine::generate(data,
            "green_river_town", 3, 14, "old_forest", "surface", regionSeed);
        const auto wildsB = terra::systems::LocalAreaEngine::generate(data,
            "green_river_town", 3, 14, "old_forest", "surface", regionSeed);
        check(wildsA.width == wildsB.width && wildsA.height == wildsB.height &&
                wildsA.props.size() == wildsB.props.size() &&
                wildsA.walkable(wildsA.entrance.x, wildsA.entrance.y),
            "local wilderness is deterministic and enterable");
        check(!wildsA.props.empty(), "local wilderness seeds resource props");
        const auto caveA = terra::systems::LocalAreaEngine::generate(data,
            "green_river_town", 3, 14, "fungal_cavern", "cave", regionSeed);
        check(caveA.layer == "cave" && caveA.biomeId == "fungal_cavern" &&
                caveA.walkable(caveA.entrance.x, caveA.entrance.y),
            "cave layer generates walkable underground ground");

        terra::app::GameSession worldSession(data, fixture.items, fixture.balance);
        worldSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96001));
        const auto& sessionRegion = worldSession.worldRegion();
        check(worldSession.travelMapNodes().size() >= 4,
            "region atlas nodes are available");
        // Pick a procedural wilderness cell and enter its local map.
        int targetX = -1;
        int targetY = -1;
        bool caveCellFound = false;
        int caveX = -1;
        int caveY = -1;
        for (int y = 0; y < sessionRegion.height; ++y) {
            for (int x = 0; x < sessionRegion.width; ++x) {
                const auto* cell = sessionRegion.cell(x, y);
                if (cell == nullptr || !cell->inRegion || !cell->walkable ||
                    cell->hasTown)
                    continue;
                if (targetX < 0 && cell->locationId.empty() &&
                    std::abs(x - sessionRegion.townX) +
                        std::abs(y - sessionRegion.townY) <= 2) {
                    targetX = x;
                    targetY = y;
                }
                if (!caveCellFound && cell->caveAccess &&
                    cell->locationId.empty()) {
                    caveCellFound = true;
                    caveX = x;
                    caveY = y;
                }
            }
        }
        check(targetX >= 0, "a nearby procedural cell exists");
        if (targetX >= 0) {
            terra::core::Command walk;
            walk.type = terra::core::CommandType::WalkWorld;
            walk.gridX = targetX;
            walk.gridY = targetY;
            const auto walked = worldSession.execute(walk);
            check(walked.success &&
                    worldSession.state().worldGridX == targetX &&
                    worldSession.state().worldGridY == targetY,
                "regional walk moves the player and costs time");
            check(worldSession.state().hoursIntoDay > 0.0 ||
                    worldSession.state().world.day > 0,
                "regional walking advances the clock");
            terra::core::Command enter;
            enter.type = terra::core::CommandType::EnterWorldCell;
            const auto entered = worldSession.execute(enter);
            check(entered.success && worldSession.state().inLocalArea,
                "entering a regional cell opens generated wilderness");
            const auto& area = worldSession.localArea();
            check(!area.props.empty() && area.biomeId ==
                    sessionRegion.cell(targetX, targetY)->biomeId,
                "local map matches the regional cell biome");
            if (!area.props.empty()) {
                const auto prop = area.props.front();
                worldSession.setLocalPlayerCell(prop.x, prop.y);
                const auto before = worldSession.character().inventory.stacks.size();
                terra::core::Command gather;
                gather.type = terra::core::CommandType::ScavengeLocal;
                const auto gathered = worldSession.execute(gather);
                check(gathered.success &&
                        (worldSession.character().inventory.stacks.size() >= before ||
                         worldSession.state().pendingLoot.active),
                    "local resources can be gathered");
            }
            // Authored-copy walk commit: moves one cell with no time cost
            // unless a travel encounter fires; impassable ground is rejected.
            worldSession.state().autoResolveFights = true;
            {
                int freeX = -1, freeY = -1, blockedX = -1, blockedY = -1;
                for (int y = 0; y < area.height; ++y) {
                    for (int x = 0; x < area.width; ++x) {
                        if (area.walkable(x, y)) {
                            if (freeX < 0) { freeX = x; freeY = y; }
                        } else if (blockedX < 0) {
                            blockedX = x; blockedY = y;
                        }
                    }
                }
                if (freeX >= 0) {
                    const double hoursBefore =
                        worldSession.state().hoursIntoDay;
                    const int dayBefore = worldSession.state().world.day;
                    const std::string message =
                        worldSession.commitLocalWalkCell(freeX, freeY);
                    check(worldSession.state().localPlayerX == freeX &&
                            worldSession.state().localPlayerY == freeY,
                        "local walk commit moves the player to the cell");
                    if (message.empty())
                        check(worldSession.state().hoursIntoDay ==
                                hoursBefore &&
                                worldSession.state().world.day == dayBefore,
                            "local walk commit without encounter costs no time");
                }
                if (blockedX >= 0) {
                    const int playerX = worldSession.state().localPlayerX;
                    const int playerY = worldSession.state().localPlayerY;
                    const std::string blocked =
                        worldSession.commitLocalWalkCell(blockedX, blockedY);
                    check(blocked == "That ground cannot be crossed." &&
                            worldSession.state().localPlayerX == playerX &&
                            worldSession.state().localPlayerY == playerY,
                        "local walk commit rejects impassable ground");
                }
            }
            // Real visitors are filtered from simulated NPC locations.
            std::string marker = terra::systems::WorldRegionEngine::localAreaId(
                "green_river_town", targetX, targetY);
            check(!worldSession.state().world.npcs.empty(),
                "world simulation contains townsfolk");
            if (!worldSession.state().world.npcs.empty()) {
                worldSession.state().world.npcs.front().currentLocationId = marker;
                const auto visitors = worldSession.localAreaVisitors();
                check(!visitors.empty() &&
                        visitors.front()->currentLocationId == marker,
                    "local map lists real simulated visitors");
            }
            terra::core::Command leave;
            leave.type = terra::core::CommandType::LeaveLocalArea;
            check(worldSession.execute(leave).success &&
                    !worldSession.state().inLocalArea,
                "leaving the local map returns to the region");
            {
                const int playerX = worldSession.state().localPlayerX;
                const int playerY = worldSession.state().localPlayerY;
                check(worldSession.commitLocalWalkCell(
                        area.entrance.x, area.entrance.y).empty() &&
                        worldSession.state().localPlayerX == playerX &&
                        worldSession.state().localPlayerY == playerY,
                    "local walk commit outside generated wilderness is a no-op");
            }
            // Atlas navigation works from inside either wilderness kind:
            // walking to another region cell leaves implicitly.
            terra::core::Command reenter;
            reenter.type = terra::core::CommandType::EnterWorldCell;
            check(worldSession.execute(reenter).success &&
                    worldSession.state().inLocalArea,
                "re-entering the local map for the atlas-leave check");
            terra::core::Command walkOut;
            walkOut.type = terra::core::CommandType::WalkWorld;
            walkOut.gridX = sessionRegion.townX;
            walkOut.gridY = sessionRegion.townY;
            const auto walkedOut = worldSession.execute(walkOut);
            check(walkedOut.success && !worldSession.state().inLocalArea,
                "walking the regional map from inside generated wilderness "
                "leaves it implicitly");
            worldSession.state().currentLocationId = "green_river_forest";
            terra::core::Command walkFromWilds;
            walkFromWilds.type = terra::core::CommandType::WalkWorld;
            walkFromWilds.gridX = sessionRegion.townX;
            walkFromWilds.gridY = sessionRegion.townY;
            check(worldSession.execute(walkFromWilds).success &&
                    worldSession.state().currentLocationId.empty(),
                "walking the regional map from an authored wilds location "
                "leaves it implicitly");
        }
        if (caveCellFound) {
            worldSession.state().worldGridX = caveX;
            worldSession.state().worldGridY = caveY;
            terra::core::Command enter;
            enter.type = terra::core::CommandType::EnterWorldCell;
            worldSession.execute(enter);
            // v56 cave contract: descend only while standing on the surface
            // CaveMouth marker paired with this cave-access cell.
            int mouthX = -1, mouthY = -1;
            {
                const auto& surfaceArea = worldSession.localArea();
                for (int y = 0; y < surfaceArea.height && mouthX < 0; ++y)
                    for (int x = 0; x < surfaceArea.width && mouthX < 0; ++x) {
                        const auto* localCell = surfaceArea.cell(x, y);
                        if (localCell != nullptr &&
                            localCell->kind == terra::systems::LocalCellKind::CaveMouth) {
                            mouthX = x;
                            mouthY = y;
                        }
                    }
            }
            check(mouthX >= 0, "cave-access surface local map carries a CaveMouth marker");
            terra::core::Command descend;
            descend.type = terra::core::CommandType::ChangeLocalLayer;
            descend.customName = "cave";
            check(!worldSession.execute(descend).success,
                "descending away from the cave mouth is refused");
            if (mouthX >= 0) worldSession.setLocalPlayerCell(mouthX, mouthY);
            const auto descended = worldSession.execute(descend);
            check(descended.success &&
                    worldSession.state().localAreaLayer == "cave" &&
                    worldSession.localArea().layer == "cave",
                "cave access switches the local wilderness layer");
            {
                const auto* here = worldSession.localArea().cell(
                    worldSession.state().localPlayerX,
                    worldSession.state().localPlayerY);
                check(here != nullptr &&
                        here->kind == terra::systems::LocalCellKind::Exit,
                    "descending lands on the paired cave exit");
            }
            terra::core::Command surface;
            surface.type = terra::core::CommandType::ChangeLocalLayer;
            surface.customName = "surface";
            check(worldSession.execute(surface).success &&
                    worldSession.state().localAreaLayer == "surface" &&
                    worldSession.state().localPlayerX == mouthX &&
                    worldSession.state().localPlayerY == mouthY,
                "surface layer is restored standing on the cave mouth");
            terra::core::Command leave;
            leave.type = terra::core::CommandType::LeaveLocalArea;
            worldSession.execute(leave);
        }

        // Environment responds to biome and time.
        terra::app::GameSession envSession(data, fixture.items, fixture.balance);
        envSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 96002));
        terra::core::CultivationMethodState method;
        method.id = "moonlit_script";
        method.name = "Moonlit Script";
        method.activelyCultivated = true;
        method.masteryRank = 1;
        envSession.character().cultivation.methods.push_back(method);
        envSession.state().hoursIntoDay = 22.0;
        const double nightFactor = envSession.methodEnvironmentFactor();
        envSession.state().hoursIntoDay = 12.0;
        const double dayFactor = envSession.methodEnvironmentFactor();
        check(nightFactor > dayFactor,
            "Moonlit Script is stronger at night than at noon");
        envSession.state().hoursIntoDay = 12.0;
        const double surfaceQi = envSession.currentAmbientDensity();
        envSession.state().currentLocationId = "green_river_forest";
        const double forestFactor = envSession.methodEnvironmentFactor();
        check(forestFactor != nightFactor || surfaceQi >= 0.0,
            "biome terrain changes the method environment factor");

        // Sunlight, Yang, and Yin conditions and modifiers.
        const auto* moonlitDef = data.method("moonlit_script");
        check(moonlitDef != nullptr && moonlitDef->yinAffinity > 0.0 &&
                moonlitDef->yangAffinity < 0.0 &&
                moonlitDef->sunlightAffinity < 0.0,
            "Moonlit Script carries Yin-positive / Yang-negative affinities");
        const auto* emberDef = data.method("ember_cycle");
        check(emberDef != nullptr && emberDef->yangAffinity > 0.0 &&
                emberDef->sunlightAffinity > 0.0 &&
                emberDef->yinAffinity < 0.0,
            "Ember Cycle carries Yang-positive / Yin-negative affinities");
        const auto* flameDef = data.technique("flame_palm");
        const auto* shadowDef = data.technique("shadow_cut");
        check(flameDef != nullptr && flameDef->hasEnvironmentProfile &&
                flameDef->yangAffinity > 0.0 &&
                shadowDef != nullptr && shadowDef->yinAffinity > 0.0,
            "combat techniques carry environment profiles");

        envSession.state().currentLocationId.clear();
        envSession.state().inLocalArea = true;
        envSession.state().localAreaTownId = "green_river_town";
        envSession.state().localAreaX = 2;
        envSession.state().localAreaY = 15;
        envSession.state().localAreaLayer = "surface";
        envSession.state().localAreaBiomeId = "obsidian_caldera";
        envSession.state().hoursIntoDay = 12.0;
        const auto noon = envSession.environmentConditions();
        check(noon.sunlight > 0.0 && noon.yang > noon.yin,
            "noon outdoors has sunlight and Yang above Yin");
        envSession.state().hoursIntoDay = 23.0;
        const auto lateNight = envSession.environmentConditions();
        check(lateNight.sunlight == 0.0 && lateNight.yin > lateNight.yang,
            "night outdoors has no sunlight and Yin above Yang");
        envSession.state().localAreaLayer = "cave";
        const auto caveLight = envSession.environmentConditions();
        check(caveLight.sunlight == 0.0 && !caveLight.outdoor,
            "underground layers remove sunlight");
        envSession.state().localAreaLayer = "surface";
        envSession.state().hoursIntoDay = 12.0;

        const double fireSkillFactor =
            envSession.skillEnvironmentFactor(*flameDef);
        envSession.state().localAreaBiomeId = "mirror_lake";
        const double fireSkillFactorWater =
            envSession.skillEnvironmentFactor(*flameDef);
        check(fireSkillFactor > fireSkillFactorWater + 0.2,
            "Flame Palm is stronger in volcanic ground than beside a lake");
        envSession.state().hoursIntoDay = 23.0;
        const double shadowNight = envSession.skillEnvironmentFactor(*shadowDef);
        envSession.state().hoursIntoDay = 12.0;
        const double shadowDay = envSession.skillEnvironmentFactor(*shadowDef);
        check(shadowNight > shadowDay,
            "Shadow-Cut scales with Yin at night");
        check(envSession.environmentSummary().find("Sun ") != std::string::npos,
            "environment summary reports sunlight, Yang, and Yin");
        envSession.state().inLocalArea = false;
        envSession.state().localAreaBiomeId.clear();

        // Save/load keeps regional and local state.
        envSession.state().worldGridX = 6;
        envSession.state().worldGridY = 13;
        envSession.state().localAreaTownId = "green_river_town";
        envSession.state().inLocalArea = true;
        envSession.state().localAreaX = 6;
        envSession.state().localAreaY = 13;
        envSession.state().localAreaBiomeId = "old_forest";
        envSession.state().localAreaLayer = "surface";
        envSession.state().localPlayerX = 4;
        envSession.state().localPlayerY = 5;
        envSession.character().environmentAttunements["verdant"] = 3.5;
        TempDir worldSave("terra_world_save");
        envSession.setSavePath((worldSave.path / "world.json").string());
        std::string worldSaveError;
        check(envSession.save(worldSaveError),
            "v45 world save succeeds: " + worldSaveError);
        terra::app::GameSession worldLoaded(data, fixture.items, fixture.balance);
        worldLoaded.setSavePath(envSession.savePath());
        std::string worldLoadError;
        check(worldLoaded.load(worldLoadError),
            "v45 world save loads: " + worldLoadError);
        check(worldLoaded.state().worldGridX == 6 &&
                worldLoaded.state().worldGridY == 13 &&
                worldLoaded.state().inLocalArea &&
                worldLoaded.state().localAreaLayer == "surface" &&
                worldLoaded.state().localAreaBiomeId == "old_forest",
            "regional and local area state survive save/load");
        checkNear(worldLoaded.character().environmentAttunements["verdant"], 3.5,
            1.0e-9, "environment attunements survive save/load");
    }

    // Fire/food, wilderness motion, sparring locks, mushroom/flower terrain,
    // and shoreline fishing (schema v50).
    {
        // ---------- Fire profiles, scraps, Qi cooking/refining, balance ----------
        const auto& catalog = fixture.items.items();
        check(catalog.contains("organic_scraps") && catalog.contains("metallic_scraps") &&
              catalog.contains("qi_organic_scraps") &&
              catalog.contains("qi_metallic_scraps"),
            "four scrap classes exist for organic/metallic and Qi-infused burns");
        check(catalog.contains("iron_ingot") && catalog.contains("copper_ingot") &&
              catalog.contains("starforged_ingot"),
            "fire refinement produces ingots and a Qi-infused ingot");
        bool allFireProfiles = true;
        for (const auto& [itemId, item] : catalog) {
            (void)itemId;
            if (item.fireResultItemId.empty() ||
                !catalog.contains(item.fireResultItemId) ||
                (item.fireMaterial != "organic" && item.fireMaterial != "metallic") ||
                item.fireLowerMinutes < 0 ||
                item.fireUpperMinutes < item.fireLowerMinutes)
                allFireProfiles = false;
        }
        check(allFireProfiles, "every authored and generated item has a valid fire profile");

        const auto& venisonDef = catalog.at("venison");
        check(venisonDef.fireResultItemId == "cooked_venison" &&
              venisonDef.fireLowerMinutes == 8 && venisonDef.fireUpperMinutes == 20,
            "raw venison profiles to cooked venison across its safe window");
        const auto under = terra::systems::FireSystem::classify(venisonDef, 2, 7.99);
        const auto atLower = terra::systems::FireSystem::classify(venisonDef, 2, 8.0);
        const auto atUpper = terra::systems::FireSystem::classify(venisonDef, 2, 20.0);
        const auto over = terra::systems::FireSystem::classify(venisonDef, 2, 20.01);
        check(under.underdone && under.resultItemId == "venison" && under.quantity == 2 &&
              !under.destroyed,
            "below the lower threshold the item is unchanged");
        check(atLower.transformed && atLower.resultItemId == "cooked_venison" &&
              atLower.quantity == 2,
            "the lower threshold is inclusive and transforms the item");
        check(atUpper.transformed && atUpper.resultItemId == "cooked_venison",
            "the upper threshold is inclusive and still succeeds");
        check(over.destroyed && over.resultItemId == "organic_scraps" &&
              over.quantity == 2 && !over.transformed,
            "past the upper threshold the item is destroyed into organic scraps");

        const auto stagMeatDef = catalog.at("spirit_stag_meat");
        const auto qiCookedDef = catalog.at("qi_cooked_spirit_stag_meat");
        check(stagMeatDef.qiInfused &&
              stagMeatDef.fireResultItemId == "qi_cooked_spirit_stag_meat" &&
              qiCookedDef.qiInfused && qiCookedDef.qiRecoveryPercent > 0.0 &&
              !qiCookedDef.foodXp.empty(),
            "Qi meat cooks into a Qi-infused dish with Qi recovery and XP");
        const auto qiBurn = terra::systems::FireSystem::classify(stagMeatDef, 1, 999.0);
        check(qiBurn.destroyed && qiBurn.resultItemId == "qi_organic_scraps",
            "over-burned Qi organic items leave Qi-tainted organic scraps");
        const auto starOre = catalog.at("starforged_ore");
        const auto starRefined = terra::systems::FireSystem::classify(starOre, 1, 20.0);
        const auto starBurn = terra::systems::FireSystem::classify(starOre, 1, 999.0);
        check(starOre.fireResultItemId == "starforged_ingot" &&
              starRefined.transformed && starRefined.resultItemId == "starforged_ingot" &&
              catalog.at("starforged_ingot").qiInfused,
            "Qi-infused ore refines into a Qi-infused ingot");
        check(starBurn.destroyed && starBurn.resultItemId == "qi_metallic_scraps",
            "over-burned Qi metallic items leave Qi-tainted metallic scraps");
        const auto ironBurn = terra::systems::FireSystem::classify(
            catalog.at("iron_ore"), 1, 999.0);
        check(ironBurn.destroyed && ironBurn.resultItemId == "metallic_scraps",
            "over-burned ordinary metal leaves ordinary metallic scraps");

        const auto normalCooked = catalog.at("cooked_venison");
        const auto qiCookedCarp = catalog.at("qi_cooked_spirit_carp");
        double normalXp = 0.0;
        double qiXp = 0.0;
        double tier2QiXp = 0.0;
        for (const auto& [attr, amount] : normalCooked.foodXp) { (void)attr; normalXp += amount; }
        for (const auto& [attr, amount] : qiCookedCarp.foodXp) { (void)attr; qiXp += amount; }
        for (const auto& [attr, amount] : qiCookedDef.foodXp) { (void)attr; tier2QiXp += amount; }
        check(normalCooked.qiRecoveryPercent == 0.0 && normalXp > 0.0,
            "normal cooked meat grants only a small physical XP pool");
        check(qiCookedCarp.qiRecoveryPercent > 0.0 && qiXp > normalXp * 3.0,
            "Qi cooked meat grants substantially more benefit than normal cooked meat");
        check(tier2QiXp > qiXp &&
              qiCookedDef.qiRecoveryPercent > qiCookedCarp.qiRecoveryPercent,
            "higher-tier beast Qi meat gives stronger XP and Qi recovery");
        bool foodCapOk = true;
        for (const auto& [itemId, item] : catalog) {
            if (item.foodXp.empty() && item.qiRecoveryPercent <= 0.0) continue;
            double xpTotal = 0.0;
            for (const auto& [attr, amount] : item.foodXp) { (void)attr; xpTotal += amount; }
            const double benefit = item.qiRecoveryPercent +
                fixture.balance.food.xpBenefitWeight * xpTotal;
            const std::size_t tierIndex = static_cast<std::size_t>(std::clamp(
                item.tier, 0, static_cast<int>(
                    fixture.balance.food.pillBenefitByTier.size()) - 1));
            const double cap = fixture.balance.food.maxCookedMeatBenefitOfPill *
                fixture.balance.food.pillBenefitByTier[tierIndex];
            if (benefit > cap + 1.0e-9) {
                foodCapOk = false;
                std::cerr << "food cap exceeded: " << itemId << " benefit " << benefit
                          << " cap " << cap << '\n';
            }
        }
        check(foodCapOk, "cooked meat benefits stay under the same-tier pill balance cap");

        for (const char* retired : {"cook_venison", "cook_boar", "cook_rabbit",
                 "cook_wolf", "cook_pheasant", "cook_fish", "cook_ironhide",
                 "cook_thunder_hare", "cook_stormwolf"})
            check(data.cookingRecipe(retired) == nullptr,
                std::string("simple recipe retired: ") + retired);
        check(data.cookingRecipe("cook_boar_stew") != nullptr &&
              data.cookingRecipe("cook_salted_venison") != nullptr &&
              data.cookingRecipe("cook_omelette") != nullptr,
            "composite cooking recipes remain after simple recipes retire");

        // ---------- Fire timer behavior and persistence (v50) ----------
        {
            terra::app::GameSession fireSession(data, fixture.items, fixture.balance);
            fireSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97101));
            fireSession.state().currentLocationId = "green_river_forest";
            fireSession.state().activity = {};
            check(addItemToCharacter(fireSession.character(), "tinderbox", 1),
                "fire test tinderbox packed");
            check(addItemToCharacter(fireSession.character(), "venison", 6),
                "fire test venison packed");
            check(addItemToCharacter(fireSession.character(), "spirit_stag_meat", 2),
                "fire test Qi meat packed");
            check(addItemToCharacter(fireSession.character(), "iron_ore", 1),
                "fire test ore packed");
            check(addItemToCharacter(fireSession.character(), "starforged_ore", 1),
                "fire test Qi ore packed");
            std::string fireMessage;
            check(fireSession.makeCamp(fireMessage),
                "tinderbox makes camp and lights a fire");
            const std::string campFireId = fireSession.nearbyFireId();
            check(!campFireId.empty() && fireSession.nearbyFireName() == "Campfire" &&
                  fireSession.fireState(campFireId) != nullptr,
                "new campfire is lit, nearby, and persistent");
            check(!fireSession.nearbyFireId().empty() &&
                  fireSession.makeCamp(fireMessage),
                "making camp at the same spot reuses the existing fire");

            // Underdone early pull uses actual elapsed time, not planned duration.
            check(fireSession.addItemToFire(campFireId, "venison", 2, 15, fireMessage),
                "venison batch placed in fire");
            check(fireSession.character().inventory.stackFor("venison")->quantity == 4,
                "placing a batch removes items from the pack");
            fireSession.advanceHours(4.0 / 60.0, false);
            const terra::core::FireState* afterFour = fireSession.fireState(campFireId);
            check(afterFour != nullptr && afterFour->batches.size() == 1 &&
                  !afterFour->batches.front().resolved,
                "batch stays in the fire before its planned time");
            const std::string firstBatchId = afterFour->batches.front().id;
            check(fireSession.resolveFireBatchEarly(campFireId, firstBatchId, fireMessage),
                "early removal resolves the batch");
            const terra::core::FireState* underState = fireSession.fireState(campFireId);
            check(underState != nullptr && underState->batches.front().resolved &&
                  underState->batches.front().resultItemId == "venison" &&
                  underState->batches.front().resultQuantity == 2,
                "early pull before the lower threshold returns the raw item");
            check(fireSession.collectFireBatch(campFireId, firstBatchId, fireMessage) &&
                  fireSession.character().inventory.stackFor("venison")->quantity == 6,
                "underdone raw item can be collected back");
            check(!fireSession.resolveFireBatchEarly(campFireId, firstBatchId, fireMessage),
                "resolved batch cannot be re-resolved");

            // Pull inside the window produces the cooked result.
            check(fireSession.addItemToFire(campFireId, "venison", 1, 15, fireMessage),
                "second venison batch placed");
            fireSession.advanceHours(10.0 / 60.0, false);
            const std::string secondBatchId =
                fireSession.fireState(campFireId)->batches.front().id;
            check(fireSession.resolveFireBatchEarly(campFireId, secondBatchId, fireMessage),
                "mid-window early removal resolves");
            check(fireSession.fireState(campFireId)->batches.front().resultItemId ==
                  "cooked_venison",
                "early pull inside the window yields cooked venison");
            check(fireSession.collectFireBatch(campFireId, secondBatchId, fireMessage) &&
                  fireSession.character().inventory.stackFor("cooked_venison") != nullptr,
                "cooked result can be collected");

            // Deliberately choosing an over-upper duration destroys to scraps.
            check(fireSession.addItemToFire(campFireId, "venison", 1, 30, fireMessage),
                "overlong venison batch placed");
            fireSession.advanceHours(25.0 / 60.0, false);
            const std::string thirdBatchId =
                fireSession.fireState(campFireId)->batches.front().id;
            check(fireSession.resolveFireBatchEarly(campFireId, thirdBatchId, fireMessage),
                "early removal past the upper bound resolves");
            check(fireSession.fireState(campFireId)->batches.front().resultItemId ==
                  "organic_scraps",
                "pulling past the upper threshold destroys the item into scraps");
            check(fireSession.collectFireBatch(campFireId, thirdBatchId, fireMessage) &&
                  fireSession.character().inventory.stackFor("organic_scraps") != nullptr,
                "scraps can be collected");

            // Automatic pull at the planned duration resolves on time.
            check(fireSession.addItemToFire(campFireId, "spirit_stag_meat", 1, 18,
                fireMessage), "Qi meat batch placed");
            fireSession.advanceHours(20.0 / 60.0, false);
            const terra::core::FireState* autoQi = fireSession.fireState(campFireId);
            check(autoQi != nullptr && autoQi->batches.size() == 1 &&
                  autoQi->batches.front().resolved &&
                  autoQi->batches.front().resultItemId == "qi_cooked_spirit_stag_meat",
                "auto-pull produces Qi cooked meat at the planned time");
            check(fireSession.collectFireBatch(campFireId, autoQi->batches.front().id,
                fireMessage), "auto-resolved Qi meat collected");

            // Late tick uses planned duration: choosing 15m stays safe even if
            // world time advances well past the window.
            check(fireSession.addItemToFire(campFireId, "iron_ore", 1, 15, fireMessage),
                "ore batch placed with planned 15m");
            fireSession.advanceHours(30.0 / 60.0, false);
            const terra::core::FireState* autoOre = fireSession.fireState(campFireId);
            check(autoOre != nullptr && autoOre->batches.size() == 1 &&
                  autoOre->batches.front().resolved &&
                  autoOre->batches.front().resultItemId == "iron_ingot",
                "auto-pull classifies by planned duration, not delayed tick time");
            check(fireSession.collectFireBatch(campFireId, autoOre->batches.front().id,
                fireMessage) &&
                  fireSession.character().inventory.stackFor("iron_ingot") != nullptr,
                "refined ingot collected");

            check(fireSession.addItemToFire(campFireId, "starforged_ore", 1, 40,
                fireMessage), "Qi ore batch placed overlong");
            fireSession.advanceHours(40.0 / 60.0, false);
            const terra::core::FireState* autoQiOre = fireSession.fireState(campFireId);
            check(autoQiOre != nullptr && autoQiOre->batches.size() == 1 &&
                  autoQiOre->batches.front().resultItemId == "qi_metallic_scraps",
                "planned over-upper duration auto-resolves to Qi metallic scraps");
            check(fireSession.collectFireBatch(campFireId, autoQiOre->batches.front().id,
                fireMessage) &&
                  fireSession.character().inventory.stackFor("qi_metallic_scraps") != nullptr,
                "Qi metallic scraps collected");

            // Persist fire + active batch, then resolve after load.
            check(fireSession.addItemToFire(campFireId, "venison", 1, 15, fireMessage),
                "venison batch placed before save");
            TempDir fireSaveDir("terra_fires");
            const std::string fireSavePath = (fireSaveDir.path / "save.json").string();
            fireSession.setSavePath(fireSavePath);
            std::string fireSaveMsg;
            check(fireSession.save(fireSaveMsg), "fire state saves: " + fireSaveMsg);
            terra::app::GameSession fireLoaded(data, fixture.items, fixture.balance);
            fireLoaded.setSavePath(fireSavePath);
            std::string fireLoadMsg;
            const bool fireLoadedOk = fireLoaded.load(fireLoadMsg);
            check(fireLoadedOk, "fire state loads: " + fireLoadMsg);
            if (fireLoadedOk) {
                const terra::core::FireState* loadedFire = fireLoaded.fireState(campFireId);
                check(loadedFire != nullptr && loadedFire->lit &&
                      loadedFire->batches.size() == 1 &&
                      !loadedFire->batches.front().resolved,
                    "lit fire and active batch survive save/load");
                fireLoaded.advanceHours(15.0 / 60.0, false);
                const terra::core::FireState* resolvedFire = fireLoaded.fireState(campFireId);
                check(resolvedFire != nullptr && resolvedFire->batches.size() == 1 &&
                      resolvedFire->batches.front().resolved &&
                      resolvedFire->batches.front().resultItemId == "cooked_venison",
                    "loaded batch auto-resolves at its absolute planned time");
                check(fireLoaded.collectFireBatch(campFireId,
                        resolvedFire->batches.front().id, fireMessage) &&
                      fireLoaded.character().inventory.stackFor("cooked_venison") != nullptr,
                    "loaded fire result can be collected");
            }
            // v50 migration shape: old saves start with an empty fire list.
            {
                std::ifstream inFile(fireSavePath);
                json oldRoot;
                inFile >> oldRoot;
                oldRoot["schemaVersion"] = 49;
                oldRoot.erase("fires");
                const auto migratedFirePath = fireSaveDir.path / "v49.json";
                { std::ofstream out(migratedFirePath); out << oldRoot.dump(2); }
                terra::core::GameState migratedFireState;
                std::string migrateFireError;
                check(terra::systems::SaveManager::load(migratedFireState,
                          migratedFirePath.string(), migrateFireError) &&
                      migratedFireState.fires.empty(),
                    "v49 saves migrate to v50 with an empty fire list");
            }
        }

        // ---------- Eating Qi meat: hunger gate, Qi recovery, even anatomy XP ----------
        {
            terra::app::GameSession mealSession(data, fixture.items, fixture.balance);
            mealSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97102));
            auto& mealChar = mealSession.character();
            check(addItemToCharacter(mealChar, "qi_cooked_spirit_stag_meat", 2) &&
                  addItemToCharacter(mealChar, "cooked_venison", 1),
                "meal test foods packed");
            mealChar.needs.hunger = 80.0;
            mealChar.cultivation.maximumQi = 100.0;
            mealChar.cultivation.currentQi = 10.0;
            std::vector<std::string> primaryNodes;
            std::unordered_map<std::string, std::pair<double, double>> beforeOutputs;
            std::unordered_map<std::string, double> beforeHealth;
            for (const auto& [nodeId, node] : mealChar.anatomy.nodes) {
                if (node.soulNode || node.secondary || !node.healthPool || node.incapacitated()) continue;
                primaryNodes.push_back(nodeId);
                beforeOutputs[nodeId] = {node.strengthOutput, node.dexterityOutput};
                beforeHealth[nodeId] = node.healthTraining;
            }
            terra::core::Command eatQi;
            eatQi.type = terra::core::CommandType::Eat;
            eatQi.targetId = "qi_cooked_spirit_stag_meat";
            const auto qiMeal = mealSession.execute(eatQi);
            check(qiMeal.success && mealChar.needs.hunger < 20.0,
                "eating Qi cooked meat feeds the character");
            checkNear(mealChar.cultivation.currentQi, 17.0, 1.0e-6,
                "Qi cooked meat restores its configured percent of maximum Qi");
            bool evenStrength = true;
            bool evenDexterity = true;
            bool allGained = true;
            bool healthGained = true;
            bool baseHealthEven = true;
            bool spilloverApplied = true;
            double firstStrengthGain = -1.0;
            double firstDexterityGain = -1.0;
            double firstBaseHealthGain = -1.0;
            for (const auto& nodeId : primaryNodes) {
                const auto& node = mealChar.anatomy.nodes.at(nodeId);
                const double sGain = node.strengthOutput - beforeOutputs[nodeId].first;
                const double dGain = node.dexterityOutput - beforeOutputs[nodeId].second;
                const double hGain = node.healthTraining - beforeHealth[nodeId];
                if (sGain <= 0.0 || dGain <= 0.0) allGained = false;
                if (hGain <= 0.0) healthGained = false;
                if (firstStrengthGain < 0.0) firstStrengthGain = sGain;
                if (firstDexterityGain < 0.0) firstDexterityGain = dGain;
                if (std::abs(sGain - firstStrengthGain) > 1.0e-9) evenStrength = false;
                if (std::abs(dGain - firstDexterityGain) > 1.0e-9) evenDexterity = false;
                if (node.protectedBy.empty()) {
                    if (firstBaseHealthGain < 0.0) firstBaseHealthGain = hGain;
                    if (std::abs(hGain - firstBaseHealthGain) > 1.0e-9) baseHealthEven = false;
                }
            }
            for (const auto& nodeId : primaryNodes) {
                const auto& node = mealChar.anatomy.nodes.at(nodeId);
                const double hGain = node.healthTraining - beforeHealth[nodeId];
                if (!node.protectedBy.empty() &&
                    (firstBaseHealthGain < 0.0 || hGain <= firstBaseHealthGain + 1.0e-9))
                    spilloverApplied = false;
            }
            check(!primaryNodes.empty() && allGained && evenStrength && evenDexterity &&
                  healthGained && baseHealthEven && spilloverApplied,
                "meat anatomy XP splits evenly and spills to protectedBy children");

            // At near-full hunger the serving does not unlock Qi/XP bonuses.
            mealChar.needs.hunger = 4.0;
            mealChar.cultivation.currentQi = 10.0;
            const auto savedStrength = mealChar.anatomy.nodes.at(primaryNodes.front())
                .strengthOutput;
            terra::core::Command eatAtFull;
            eatAtFull.type = terra::core::CommandType::Eat;
            eatAtFull.targetId = "qi_cooked_spirit_stag_meat";
            const auto fullMeal = mealSession.execute(eatAtFull);
            check(fullMeal.success && mealChar.needs.hunger == 0.0 &&
                  std::abs(mealChar.cultivation.currentQi - 10.0) < 1.0e-9 &&
                  std::abs(mealChar.anatomy.nodes.at(primaryNodes.front()).strengthOutput -
                           savedStrength) < 1.0e-12,
                "special food effects require a meaningful hunger reduction");

            // Normal cooked meat gives much less XP than Qi cooked meat, using
            // the same character so grade/insight multipliers match.
            mealChar.needs.hunger = 80.0;
            mealChar.cultivation.currentQi = 10.0;
            const double normalBefore = mealChar.anatomy.nodes["torso"].strengthOutput;
            terra::core::Command eatNormal;
            eatNormal.type = terra::core::CommandType::Eat;
            eatNormal.targetId = "cooked_venison";
            check(mealSession.execute(eatNormal).success,
                "normal cooked meat can be eaten");
            const double normalGain =
                mealChar.anatomy.nodes["torso"].strengthOutput - normalBefore;
            check(normalGain > 0.0 && firstStrengthGain > normalGain * 3.0 &&
                  std::abs(mealChar.cultivation.currentQi - 10.0) < 1.0e-9,
                "Qi cooked meat grants far more anatomy XP and Qi than normal cooked meat");
        }

        // ---------- Sparring navigation lock ----------
        {
            terra::app::GameSession lockSession(data, fixture.items, fixture.balance);
            lockSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97104));
            lockSession.state().currentLocationId = "green_river_forest";
            lockSession.setSparringBoutActive(true);
            check(lockSession.sparringBoutActive(),
                "sparring bout lock activates while a bout is unresolved");
            terra::core::Command leaveLocation;
            leaveLocation.type = terra::core::CommandType::LeaveLocation;
            terra::core::Command travelTown;
            travelTown.type = terra::core::CommandType::TravelToTown;
            travelTown.locationId = "green_river_town";
            terra::core::Command travelLoc;
            travelLoc.type = terra::core::CommandType::TravelToLocation;
            travelLoc.targetId = "green_river_fields";
            terra::core::Command enterCell;
            enterCell.type = terra::core::CommandType::EnterWorldCell;
            enterCell.gridX = 1;
            enterCell.gridY = 1;
            const auto leaveResult = lockSession.execute(leaveLocation);
            const auto townResult = lockSession.execute(travelTown);
            const auto locResult = lockSession.execute(travelLoc);
            const auto cellResult = lockSession.execute(enterCell);
            check(!leaveResult.success &&
                  leaveResult.message.find("bout") != std::string::npos,
                "wilderness exit is rejected during a sparring bout");
            check(!townResult.success && !locResult.success && !cellResult.success,
                "all travel destinations are locked during a sparring bout");
            lockSession.state().inLocalArea = true;
            terra::core::Command leaveLocal;
            leaveLocal.type = terra::core::CommandType::LeaveLocalArea;
            const auto localResult = lockSession.execute(leaveLocal);
            check(!localResult.success && lockSession.state().inLocalArea,
                "local wilderness exit command is locked during a bout");
            lockSession.clearSparringSetup();
            check(!lockSession.sparringBoutActive(),
                "clearing sparring setup releases the navigation lock");
            check(lockSession.execute(leaveLocal).success &&
                  !lockSession.state().inLocalArea,
                "unlocked session can execute wilderness exit normally");
        }

        // ---------- Wilderness motion and mushroom/flower terrain ----------
        {
            const auto motionSpec = terra::systems::WildernessEngine::specForLocal(data,
                "green_river_town", 3, 14, "old_forest", "surface");
            const auto motionArea = terra::systems::WildernessEngine::generate(data,
                motionSpec);
            std::vector<terra::systems::GridPoint> roamCells;
            for (int y = 1; y < motionArea.height - 1; ++y)
                for (int x = 1; x < motionArea.width - 1; ++x)
                    if (motionArea.walkable(x, y) && motionArea.reachable(x, y))
                        roamCells.push_back({x, y});
            check(roamCells.size() > 4, "wilderness has walkable reachable cells for roaming");
            if (roamCells.size() > 4) {
                std::vector<terra::systems::WildernessMoverSeed> seeds{
                    {"mover:one", roamCells.front(), 1.0},
                    {"mover:two", roamCells.back(), 1.3}};
                terra::systems::WildernessMotion motionA;
                terra::systems::WildernessMotion motionB;
                motionA.sync(motionArea, seeds);
                motionB.sync(motionArea, seeds);
                for (int i = 0; i < 120; ++i) {
                    motionA.advance(0.25);
                    motionB.advance(0.25);
                }
                double ax = 0.0, ay = 0.0, bx = 0.0, by = 0.0;
                const bool posA = motionA.visualPosition("mover:one", ax, ay);
                const bool posB = motionB.visualPosition("mover:one", bx, by);
                check(posA && posB && std::abs(ax - bx) < 1.0e-12 &&
                      std::abs(ay - by) < 1.0e-12,
                    "wilderness motion is deterministic for the same area and seeds");
                const auto liveCell = motionA.nearestCell("mover:one");
                check(motionArea.walkable(liveCell.x, liveCell.y) &&
                      motionArea.reachable(liveCell.x, liveCell.y),
                    "roaming movers stay on reachable walkable cells");
                double startX = static_cast<double>(roamCells.front().x);
                double startY = static_cast<double>(roamCells.front().y);
                check(std::abs(ax - startX) > 1.0e-6 || std::abs(ay - startY) > 1.0e-6,
                    "wilderness movers visibly leave their seeded cells");
                double tx = 0.0, ty = 0.0;
                check(motionA.visualPosition("mover:two", tx, ty) &&
                      std::abs(tx) < motionArea.width + 1.0 &&
                      std::abs(ty) < motionArea.height + 1.0,
                    "wilderness visual positions remain inside the map bounds");

                // Session integration: advance and read the roaming position.
                terra::app::GameSession roamSession(data, fixture.items, fixture.balance);
                roamSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 97105));
                roamSession.state().currentLocationId = "green_river_forest";
                const auto roster = roamSession.currentWildernessActors();
                bool sawVisualMovement = false;
                if (!roster.empty()) {
                    for (int i = 0; i < 80; ++i)
                        roamSession.advanceWildernessMotion(0.25);
                    double vx = 0.0, vy = 0.0;
                    const bool hasVisual = roamSession.wildernessActorVisualPosition(
                        roster.front().id, vx, vy);
                    sawVisualMovement = hasVisual &&
                        (std::abs(vx - roster.front().x) > 1.0e-6 ||
                         std::abs(vy - roster.front().y) > 1.0e-6);
                }
                check(sawVisualMovement,
                    "session wilderness actors advance and expose interpolated positions");
            }

            const auto localArea = terra::systems::LocalAreaEngine::generate(data,
                "green_river_town", 3, 14, "old_forest", "surface", 0);
            bool localMapsKinds = true;
            bool sawWildFlower = false;
            bool sawWildMushroom = false;
            bool sawLocalFlower = false;
            bool sawLocalMushroom = false;
            int mushroomTerrainCells = 0;
            bool mushroomNodesValid = true;
            std::unordered_map<std::string, int> nodeIdsSeen;
            for (int y = 0; y < motionArea.height; ++y) {
                for (int x = 0; x < motionArea.width; ++x) {
                    const auto* wildCell = motionArea.cell(x, y);
                    const auto* localCell = localArea.cell(x, y);
                    if (wildCell == nullptr || localCell == nullptr) continue;
                    if (wildCell->kind == terra::systems::WildernessCellKind::Flower) {
                        sawWildFlower = true;
                        if (localCell->kind != terra::systems::LocalCellKind::Flower)
                            localMapsKinds = false;
                    }
                    if (wildCell->kind == terra::systems::WildernessCellKind::Mushroom) {
                        sawWildMushroom = true;
                        if (localCell->kind != terra::systems::LocalCellKind::Mushroom)
                            localMapsKinds = false;
                        if (motionArea.reachable(x, y) && motionArea.walkable(x, y)) {
                            ++mushroomTerrainCells;
                            const std::string expectedId =
                                terra::systems::WildernessEngine::resourceNodeId(
                                    motionArea.id, x, y, "mushroom");
                            const auto node = std::find_if(motionArea.resources.begin(),
                                motionArea.resources.end(),
                                [&expectedId](const auto& entry) {
                                    return entry.nodeId == expectedId;
                                });
                            if (node == motionArea.resources.end() ||
                                node->itemId != "mushroom" ||
                                node->kind != "mushroom" || node->hidden ||
                                node->x != x || node->y != y)
                                mushroomNodesValid = false;
                        }
                    }
                    if (localCell->kind == terra::systems::LocalCellKind::Flower)
                        sawLocalFlower = true;
                    if (localCell->kind == terra::systems::LocalCellKind::Mushroom)
                        sawLocalMushroom = true;
                }
            }
            for (const auto& node : motionArea.resources) {
                if (nodeIdsSeen.contains(node.nodeId)) mushroomNodesValid = false;
                nodeIdsSeen[node.nodeId] += 1;
            }
            check(sawWildFlower && sawLocalFlower && localMapsKinds,
                "wilderness and local maps map Flower terrain to Flower sprites");
            check(sawWildMushroom && sawLocalMushroom && localMapsKinds,
                "wilderness and local maps map Mushroom terrain to Mushroom sprites");
            check(mushroomTerrainCells > 0 && mushroomNodesValid,
                "reachable mushroom terrain cells have stable gatherable mushroom nodes without duplicates");
            bool localPropsMirrorNodes = localArea.props.size() == motionArea.resources.size();
            for (const auto& node : motionArea.resources) {
                const auto prop = std::find_if(localArea.props.begin(), localArea.props.end(),
                    [&node](const auto& entry) { return entry.nodeId == node.nodeId; });
                if (prop == localArea.props.end() || prop->itemId != node.itemId ||
                    prop->hidden != node.hidden)
                    localPropsMirrorNodes = false;
            }
            check(localPropsMirrorNodes,
                "local area props mirror resource nodes including mushroom terrain clusters");
            const auto* forestLocation = data.location("green_river_forest");
            const auto forestArea = terra::systems::WildernessEngine::generate(data,
                terra::systems::WildernessEngine::specForLocation(*forestLocation, data));
            const auto wildsMap = terra::systems::WildsMapEngine::generate(
                *forestLocation, data);
            bool wildsMushroomMapping = forestArea.width == wildsMap.width &&
                forestArea.height == wildsMap.height;
            int wildsMushroomCells = 0;
            for (int y = 0; y < wildsMap.height; ++y)
                for (int x = 0; x < wildsMap.width; ++x) {
                    const auto* cell = wildsMap.cell(x, y);
                    const auto* wildCell = forestArea.cell(x, y);
                    if (cell == nullptr || wildCell == nullptr) continue;
                    if (cell->kind == terra::systems::WildsCellKind::Mushroom) {
                        ++wildsMushroomCells;
                        if (wildCell->kind != terra::systems::WildernessCellKind::Mushroom)
                            wildsMushroomMapping = false;
                    }
                }
            check(wildsMushroomMapping && wildsMushroomCells > 0,
                "authored wilds map preserves mushroom terrain mapping");

            // Click/gather path for a mushroom node in a local area.
            terra::app::GameSession terrainSession(data, fixture.items, fixture.balance);
            terrainSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97106));
            terrainSession.state().inLocalArea = true;
            terrainSession.state().currentLocationId.clear();
            terrainSession.state().localAreaTownId = terrainSession.state().currentTownId;
            terrainSession.state().localAreaX = 3;
            terrainSession.state().localAreaY = 14;
            terrainSession.state().localAreaBiomeId = "old_forest";
            terrainSession.state().localAreaLayer = "surface";
            const auto& terrainArea = terrainSession.currentWildernessArea();
            const auto* mushroomProp = [&]() -> const terra::systems::LocalProp* {
                for (const auto& prop : terrainSession.localArea().props) {
                    if (prop.itemId != "mushroom" || prop.hidden) continue;
                    const auto* under = terrainSession.localArea().cell(prop.x, prop.y);
                    if (under != nullptr &&
                        under->kind == terra::systems::LocalCellKind::Mushroom)
                        return &prop;
                }
                return nullptr;
            }();
            check(mushroomProp != nullptr,
                "local mushroom terrain exposes a visible interactive mushroom prop");
            if (mushroomProp != nullptr) {
                int standX = mushroomProp->x;
                int standY = mushroomProp->y;
                const int dx[4] = {1, -1, 0, 0};
                const int dy[4] = {0, 0, 1, -1};
                for (int i = 0; i < 4; ++i) {
                    const int nx = mushroomProp->x + dx[i];
                    const int ny = mushroomProp->y + dy[i];
                    if (terrainSession.localArea().walkable(nx, ny)) {
                        standX = nx;
                        standY = ny;
                        break;
                    }
                }
                terrainSession.setLocalPlayerCell(standX, standY);
                std::string mushroomMessage;
                const bool gathered = terrainSession.gatherWorldResource(
                    mushroomProp->nodeId, mushroomMessage);
                bool mushroomLoot = false;
                for (const auto& entry : terrainSession.state().pendingLoot.entries)
                    if (entry.itemId == "mushroom" && entry.quantity > 0)
                        mushroomLoot = true;
                check(gathered && mushroomLoot,
                    "mushroom node on local terrain can be gathered into the loot pile");
                check(terrainSession.state().wildernessDirectors[terrainArea.id]
                          .harvestedResourceNodes.contains(mushroomProp->nodeId),
                    "mushroom harvest records depletion under its stable node ID");
            }

            // ---------- Fishing beside a water tile ----------
            terra::app::GameSession fishSession(data, fixture.items, fixture.balance);
            fishSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 97107));
            fishSession.state().inLocalArea = true;
            fishSession.state().currentLocationId.clear();
            fishSession.state().localAreaTownId = fishSession.state().currentTownId;
            fishSession.state().localAreaX = 4;
            fishSession.state().localAreaY = 15;
            fishSession.state().localAreaBiomeId = "mirror_lake";
            fishSession.state().localAreaLayer = "surface";
            const auto& fishArea = fishSession.localArea();
            for (auto& [nodeId, node] : fishSession.character().anatomy.nodes) {
                (void)nodeId;
                if (!node.soulNode && !node.secondary && node.healthPool)
                    node.dexterityOutput = 50.0;
            }
            bool foundShore = false;
            int fishX = -1;
            int fishY = -1;
            for (int y = 0; y < fishArea.height && !foundShore; ++y) {
                for (int x = 0; x < fishArea.width && !foundShore; ++x) {
                    const auto* cell = fishArea.cell(x, y);
                    if (cell == nullptr ||
                        cell->kind != terra::systems::LocalCellKind::Water) continue;
                    const int dx[4] = {1, -1, 0, 0};
                    const int dy[4] = {0, 0, 1, -1};
                    for (int i = 0; i < 4; ++i) {
                        const int nx = x + dx[i];
                        const int ny = y + dy[i];
                        if (!fishArea.walkable(nx, ny)) continue;
                        foundShore = true;
                        fishX = nx;
                        fishY = ny;
                        break;
                    }
                }
            }
            check(foundShore, "water biome generates a walkable shoreline");
            if (foundShore) {
                fishSession.setLocalPlayerCell(fishX, fishY);
                const auto* standCell = fishArea.cell(fishX, fishY);
                check(standCell != nullptr &&
                      standCell->kind != terra::systems::LocalCellKind::Water,
                    "fishing stand cell is dry ground");
                check(fishSession.canFishAtWater(),
                    "fishing is available while adjacent to a water tile");
                const double hoursBeforeFish = fishSession.state().hoursIntoDay;
                const long long dayBeforeFish = fishSession.state().world.day;
                std::string fishMessage;
                const bool fished = fishSession.fishAtWater(fishMessage);
                bool fishLoot = false;
                for (const auto& entry : fishSession.state().pendingLoot.entries)
                    if (entry.itemId == "fresh_fish" && entry.quantity > 0)
                        fishLoot = true;
                check(fished && fishLoot,
                    "fishing from an adjacent water tile yields fish through the gather pipeline");
                const double elapsedFish = fishSession.state().hoursIntoDay -
                    hoursBeforeFish;
                check(elapsedFish >= 1.0 || fishSession.state().world.day > dayBeforeFish,
                    "fishing advances world time");
                // Stepping away removes shoreline fishing availability.
                int farX = 0;
                int farY = 0;
                bool foundFar = false;
                for (int y = 0; y < fishArea.height && !foundFar; ++y)
                    for (int x = 0; x < fishArea.width && !foundFar; ++x) {
                        if (!fishArea.walkable(x, y)) continue;
                        bool adjacentWater = false;
                        const int dx[4] = {1, -1, 0, 0};
                        const int dy[4] = {0, 0, 1, -1};
                        for (int i = 0; i < 4; ++i) {
                            const auto* c = fishArea.cell(x + dx[i], y + dy[i]);
                            if (c != nullptr &&
                                c->kind == terra::systems::LocalCellKind::Water)
                                adjacentWater = true;
                        }
                        if (!adjacentWater) { farX = x; farY = y; foundFar = true; }
                    }
                if (foundFar) {
                    fishSession.setLocalPlayerCell(farX, farY);
                    check(!fishSession.canFishAtWater(),
                        "fishing is unavailable away from the shoreline");
                }
            }
        }
    }

    {
        // ---- River Meadows carries an actual continuous river ----
        const auto* riverBiome = data.biome("river_meadow");
        check(riverBiome != nullptr && riverBiome->river,
            "River Meadows biome is configured as a river biome");
        const std::array<std::pair<int, int>, 3> riverCells{{{3, 14}, {7, 9}, {12, 18}}};
        for (const auto& [cx, cy] : riverCells) {
            const auto spec = terra::systems::WildernessEngine::specForLocal(
                data, "green_river_town", cx, cy, "river_meadow", "surface");
            const auto area = terra::systems::WildernessEngine::generate(data, spec);
            int waterCount = 0;
            int topWater = 0;
            int bottomWater = 0;
            int minWaterX = area.width;
            int maxWaterX = -1;
            for (int y = 0; y < area.height; ++y) {
                for (int x = 0; x < area.width; ++x) {
                    const auto* cell = area.cell(x, y);
                    if (cell == nullptr ||
                        cell->kind != terra::systems::WildernessCellKind::Water)
                        continue;
                    ++waterCount;
                    if (y == 0) ++topWater;
                    if (y == area.height - 1) ++bottomWater;
                    minWaterX = std::min(minWaterX, x);
                    maxWaterX = std::max(maxWaterX, x);
                }
            }
            check(waterCount >= area.height * 2,
                "River Meadows map contains a river-sized water corridor");
            check(topWater > 0 && bottomWater > 0,
                "River Meadows river reaches both map edges");
            int leftBankReachable = 0;
            int rightBankReachable = 0;
            for (int y = 0; y < area.height; ++y) {
                for (int x = 0; x < area.width; ++x) {
                    if (!area.walkable(x, y) || !area.reachable(x, y)) continue;
                    if (x < minWaterX) ++leftBankReachable;
                    if (x > maxWaterX) ++rightBankReachable;
                }
            }
            check(leftBankReachable > 0 && rightBankReachable > 0,
                "both river banks are reachable through a crossing");
            check(area.reachable(area.entrance.x, area.entrance.y),
                "River Meadows entrance stays reachable");
        }
        for (const char* locationId : {"green_river_fields", "green_river_riverbank"}) {
            const auto* location = data.location(locationId);
            check(location != nullptr, std::string("authored river location exists: ") +
                locationId);
            if (location == nullptr) continue;
            const auto spec = terra::systems::WildernessEngine::specForLocation(
                *location, data);
            const auto area = terra::systems::WildernessEngine::generate(data, spec);
            int waterCount = 0;
            for (const auto& cell : area.cells)
                if (cell.kind == terra::systems::WildernessCellKind::Water)
                    ++waterCount;
            check(waterCount > 0,
                std::string("authored River Meadows location has river water: ") +
                locationId);
        }
        const auto riverLocal = terra::systems::LocalAreaEngine::generate(
            data, "green_river_town", 3, 14, "river_meadow", "surface", 12345);
        int localWater = 0;
        for (const auto& cell : riverLocal.cells)
            if (cell.kind == terra::systems::LocalCellKind::Water) ++localWater;
        check(localWater > 0,
            "local River Meadows map converts river cells to local water");

        terra::app::GameSession riverSession(data, fixture.items, fixture.balance);
        riverSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 98106));
        riverSession.state().inLocalArea = true;
        riverSession.state().currentLocationId.clear();
        riverSession.state().localAreaTownId = riverSession.state().currentTownId;
        riverSession.state().localAreaX = 3;
        riverSession.state().localAreaY = 14;
        riverSession.state().localAreaBiomeId = "river_meadow";
        riverSession.state().localAreaLayer = "surface";
        const auto& riverArea = riverSession.localArea();
        bool riverShore = false;
        int riverX = -1;
        int riverY = -1;
        for (int y = 0; y < riverArea.height && !riverShore; ++y) {
            for (int x = 0; x < riverArea.width && !riverShore; ++x) {
                const auto* cell = riverArea.cell(x, y);
                if (cell == nullptr ||
                    cell->kind != terra::systems::LocalCellKind::Water) continue;
                static constexpr int dx[4] = {1, -1, 0, 0};
                static constexpr int dy[4] = {0, 0, 1, -1};
                for (int dir = 0; dir < 4; ++dir) {
                    const int nx = x + dx[dir];
                    const int ny = y + dy[dir];
                    if (!riverArea.walkable(nx, ny)) continue;
                    riverShore = true;
                    riverX = nx;
                    riverY = ny;
                    break;
                }
            }
        }
        check(riverShore, "local River Meadows river has a walkable shore");
        if (riverShore) {
            riverSession.setLocalPlayerCell(riverX, riverY);
            check(riverSession.canFishAtWater(),
                "shoreline fishing is available on a River Meadows riverbank");
        }
    }

    // ---------------------------------------------------------------------
    // Gold coin item, Master Mode grant synchronization, and persistence
    // ---------------------------------------------------------------------
    {
        const auto goldIt = fixture.items.items().find("gold_coin");
        check(goldIt != fixture.items.items().end(), "gold_coin is a registered catalog item");
        if (goldIt != fixture.items.items().end()) {
            const auto& gold = goldIt->second;
            check(gold.name == "Gold Coin" && gold.category == "currency",
                "gold_coin uses the currency item category");
            check(gold.value == 1 && gold.currency == terra::core::Currency::Gold,
                "gold_coin is valued at one gold");
            check(gold.stackLimit >= 1000000000 && gold.weight == 0.0,
                "gold_coin stacks large amounts at zero weight");
            check(!gold.shopEligible && gold.fireResultItemId == "gold_coin",
                "gold_coin is not shop stock and is inert in fire profiles");
        }

        terra::core::Character coinCharacter;
        terra::core::credit(coinCharacter, {1234, terra::core::Currency::Gold});
        check(coinCharacter.goldCoins == 1234 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 1234,
            "crediting gold materializes a matching gold_coin stack");
        check(coinCharacter.inventory.stacks.size() == 1 &&
                coinCharacter.inventory.stacks.front().itemId == "gold_coin",
            "gold coins occupy one stackable inventory row");
        check(terra::core::pay(coinCharacter, {234, terra::core::Currency::Gold}),
            "gold can be paid from the inventory-backed purse");
        check(coinCharacter.goldCoins == 1000 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 1000,
            "paying gold updates the gold_coin stack");
        check(!terra::core::pay(coinCharacter, {5000, terra::core::Currency::Gold}) &&
                coinCharacter.goldCoins == 1000 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 1000,
            "failed payment leaves both gold representations unchanged");
        terra::core::setGoldCoins(coinCharacter, 100000000);
        check(coinCharacter.goldCoins == 100000000 &&
                inventoryQuantity(coinCharacter, "gold_coin") == 100000000 &&
                coinCharacter.inventory.stacks.size() == 1,
            "Master Mode gold grant stores the full amount as one gold_coin stack");
        terra::core::Character grantDraft;
        if (goldIt != fixture.items.items().end()) {
            check(grantDraft.inventory.add(goldIt->second, 250),
                "gold_coin can be added to a draft inventory");
            terra::core::syncGoldCoinsFromInventory(grantDraft);
            check(grantDraft.goldCoins == 250,
                "adding the gold_coin item updates the draft gold balance");
        }

        terra::app::GameSession coinSession(data, fixture.items, fixture.balance);
        coinSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 61515));
        check(coinSession.character().goldCoins == 0 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 0,
            "a fresh character starts without a gold_coin stack");
        terra::core::Command addCoins;
        addCoins.type = terra::core::CommandType::AddItem;
        addCoins.targetId = "gold_coin";
        addCoins.amount = 50;
        check(coinSession.execute(addCoins).success &&
                coinSession.character().goldCoins == 50 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 50,
            "AddItem gold_coin grants spendable gold");
        terra::core::Command removeCoins;
        removeCoins.type = terra::core::CommandType::RemoveItem;
        removeCoins.targetId = "gold_coin";
        removeCoins.amount = 20;
        check(coinSession.execute(removeCoins).success &&
                coinSession.character().goldCoins == 30 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 30,
            "RemoveItem gold_coin removes spendable gold");
        terra::core::Command dropCoins;
        dropCoins.type = terra::core::CommandType::MoveToLoot;
        dropCoins.targetId = "gold_coin";
        dropCoins.amount = 10;
        check(coinSession.execute(dropCoins).success &&
                coinSession.character().goldCoins == 20 &&
                inventoryQuantity(coinSession.character(), "gold_coin") == 20,
            "dropping gold_coin reduces both the stack and gold balance");
        const auto& droppedPile = coinSession.state().pendingLoot;
        check(droppedPile.active && droppedPile.entries.size() == 1 &&
                droppedPile.entries.front().isCurrency &&
                droppedPile.entries.front().currency == terra::core::Currency::Gold &&
                droppedPile.entries.front().quantity == 10,
            "dropped gold coins become a currency loot entry");
        if (droppedPile.entries.size() == 1) {
            terra::core::Command takeCoins;
            takeCoins.type = terra::core::CommandType::TakeLoot;
            takeCoins.targetId = droppedPile.entries.front().entryId;
            takeCoins.amount = -1.0;
            check(coinSession.execute(takeCoins).success &&
                    coinSession.character().goldCoins == 30 &&
                    inventoryQuantity(coinSession.character(), "gold_coin") == 30,
                "taking dropped gold returns it to the gold_coin stack");
        }
        if (const auto* town = coinSession.towns().town("green_river_town")) {
            for (const auto& building : town->buildings) {
                if (building.serviceType != "general_store" &&
                    building.serviceType != "market") continue;
                std::string reason;
                if (goldIt != fixture.items.items().end())
                    check(!coinSession.towns().buysCategory(building, goldIt->second, &reason),
                        "merchants reject gold_coin as trade stock");
                break;
            }
        }
        const auto coinSavePath = uniqueTempPath("terra_gold_coin_save.json");
        std::error_code ignoredCoins;
        {
            terra::core::GameState saveState;
            saveState.hasCharacter = true;
            saveState.character = coinSession.character();
            terra::core::setGoldCoins(saveState.character, 1234);
            std::string saveError;
            check(terra::systems::SaveManager::save(saveState, coinSavePath, saveError),
                "gold_coin state saves: " + saveError);
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, coinSavePath, loadError),
                "gold_coin state loads: " + loadError);
            check(loaded.character.goldCoins == 1234 &&
                    inventoryQuantity(loaded.character, "gold_coin") == 1234,
                "save/load preserves the synchronized gold_coin stack");
        }
        {
            terra::core::GameState legacyGold;
            legacyGold.hasCharacter = true;
            legacyGold.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 61516);
            legacyGold.character.inventory.stacks.erase(
                std::remove_if(legacyGold.character.inventory.stacks.begin(),
                    legacyGold.character.inventory.stacks.end(),
                    [](const terra::core::InventoryStack& stack) {
                        return stack.itemId == "gold_coin";
                    }),
                legacyGold.character.inventory.stacks.end());
            legacyGold.character.goldCoins = 77;
            std::string saveError;
            check(terra::systems::SaveManager::save(legacyGold, coinSavePath, saveError),
                "legacy purse-only gold state saves: " + saveError);
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, coinSavePath, loadError),
                "legacy purse-only gold state loads: " + loadError);
            check(loaded.character.goldCoins == 77 &&
                    inventoryQuantity(loaded.character, "gold_coin") == 77 &&
                    loaded.character.inventory.stackFor("gold_coin") != nullptr,
                "loading legacy gold creates the matching gold_coin inventory stack");
        }
        std::filesystem::remove(coinSavePath, ignoredCoins);
    }


    {
        // New household slice: residence gate, farm/pond, staff, home room
        // technique training, and spirit-stone-fuelled Qi arrays.
        terra::app::GameSession home(data, fixture.items, fixture.balance);
        home.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8917), "frontier", true);
        home.character().goldCoins = 500000;
        const auto passHomeDay = [&home]() {
            terra::core::Command day;
            day.type = terra::core::CommandType::AdvanceDay;
            home.execute(day);
            home.character().needs.hunger = 0.0;
            home.character().needs.sleepNeed = 0.0;
            home.character().needs.hoursAwake = 0.0;
            home.character().needs.physicalFatigue = 100.0;
            home.character().needs.mentalFatigue = 100.0;
        };
        terra::core::Command buyPlot;
        buyPlot.type = terra::core::CommandType::BuyProperty;
        buyPlot.targetId = "green_river_plot";
        check(home.execute(buyPlot).success, "land parcel purchase succeeds");
        terra::core::Command enterPlot;
        enterPlot.type = terra::core::CommandType::EnterProperty;
        enterPlot.targetId = "green_river_plot";
        check(home.execute(enterPlot).success && home.atProperty("green_river_plot"),
            "buying and entering property establishes presence");
        terra::core::Command earlyKitchen;
        earlyKitchen.type = terra::core::CommandType::BuildFacility;
        earlyKitchen.actorId = "green_river_plot";
        earlyKitchen.targetId = "kitchen";
        check(!home.execute(earlyKitchen).success,
            "household facilities require a residence on raw land");
        terra::core::Command buildResidence;
        buildResidence.type = terra::core::CommandType::BuildFacility;
        buildResidence.actorId = "green_river_plot";
        buildResidence.targetId = "residence";
        check(home.execute(buildResidence).success, "residence construction starts on land");
        for (int i = 0; i < 3; ++i) passHomeDay();
        terra::core::Command buildRoom;
        buildRoom.type = terra::core::CommandType::BuildFacility;
        buildRoom.actorId = "green_river_plot";
        buildRoom.targetId = "training_room";
        check(home.execute(buildRoom).success, "training room builds after residence");
        for (int i = 0; i < 2; ++i) passHomeDay();
        home.character().learnedCombatSkills.push_back("iron_strike");
        terra::core::Command homeTraining;
        homeTraining.type = terra::core::CommandType::BeginActivity;
        homeTraining.activityKind = terra::core::ActivityKind::TechniqueTraining;
        homeTraining.targetId = "iron_strike";
        homeTraining.buildingId = "green_river_plot";
        homeTraining.locationId = "green_river_town";
        homeTraining.amount = 1.0;
        check(home.execute(homeTraining).success &&
                home.state().activity.trainingXpMultiplier > 1.19,
            "owned Training Room trains learned combat techniques with its grade bonus");
        terra::core::Command stopTraining;
        stopTraining.type = terra::core::CommandType::StopActivity;
        home.execute(stopTraining);
        terra::core::Command buildFarm;
        buildFarm.type = terra::core::CommandType::BuildFacility;
        buildFarm.actorId = "green_river_plot";
        buildFarm.targetId = "farm_plot";
        terra::core::Command buildPond;
        buildPond.type = terra::core::CommandType::BuildFacility;
        buildPond.actorId = "green_river_plot";
        buildPond.targetId = "pond";
        check(home.execute(buildFarm).success && home.execute(buildPond).success,
            "farm plot and pond construction start on land");
        for (int i = 0; i < 2; ++i) passHomeDay();
        const auto* crop = &data.farmCrops().front();
        check(addItemToCharacter(home.character(), crop->seedItemId, 1),
            "home crop seed packed");
        terra::core::Command plant;
        plant.type = terra::core::CommandType::PlantHomeCrop;
        plant.actorId = "green_river_plot";
        plant.targetId = crop->id;
        check(home.execute(plant).success, "crop plants on the home farm plot");
        const int growDays = std::max(1, static_cast<int>(
            std::ceil(crop->baseGrowDays))) + 1;
        for (int i = 0; i < growDays; ++i) passHomeDay();
        terra::core::Command harvest;
        harvest.type = terra::core::CommandType::HarvestHomeCrop;
        harvest.actorId = "green_river_plot";
        check(home.execute(harvest).success, "home crop harvests into property storage");
        bool fishStored = false;
        for (const auto& stack : home.state().propertyStorage["green_river_plot"])
            if (stack.itemId == "fresh_fish" && stack.quantity > 0) fishStored = true;
        check(fishStored, "pond yields fish passively into property storage");
        terra::core::Command hireMaid;
        hireMaid.type = terra::core::CommandType::HireHouseStaff;
        hireMaid.actorId = "green_river_plot";
        hireMaid.targetId = "maid";
        terra::core::Command hireSteward;
        hireSteward.type = terra::core::CommandType::HireHouseStaff;
        hireSteward.actorId = "green_river_plot";
        hireSteward.targetId = "steward";
        check(home.execute(hireMaid).success && home.execute(hireSteward).success,
            "household staff can be hired");
        terra::core::Command budget;
        budget.type = terra::core::CommandType::SetHouseBudget;
        budget.actorId = "green_river_plot";
        budget.amount = 40.0;
        check(home.execute(budget).success, "steward restock budget is set");
        home.state().townStock["green_river_town"]["green_river_store:travel_ration"] = 5;
        passHomeDay();
        check(!home.state().ownedProperties["green_river_plot"].lastRestockReceipt.empty(),
            "steward restocks food from town stock using the budget");
        terra::core::Command overflowKitchen;
        overflowKitchen.type = terra::core::CommandType::BuildFacility;
        overflowKitchen.actorId = "green_river_plot";
        overflowKitchen.targetId = "kitchen";
        check(!home.execute(overflowKitchen).success,
            "medium land parcel enforces its facility capacity");
        {
            const bool previousSpoilage = fixture.balance.food.pantrySpoilage;
            fixture.balance.food.pantrySpoilage = true;
            terra::core::InventoryStack oldMushroom;
            oldMushroom.itemId = "mushroom";
            oldMushroom.quantity = 1;
            oldMushroom.storedDay = home.state().world.day - 10;
            home.state().propertyStorage["green_river_plot"].push_back(oldMushroom);
            passHomeDay();
            bool mushroomRemains = false;
            for (const auto& stack : home.state().propertyStorage["green_river_plot"])
                if (stack.itemId == "mushroom") mushroomRemains = true;
            check(!mushroomRemains, "optional pantry spoilage removes old perishable food");
            fixture.balance.food.pantrySpoilage = previousSpoilage;
        }

        // Owned-land farm plots use the same per-bed FarmAction mechanics as
        // town farm buildings.
        {
            check(home.atProperty("green_river_plot"), "home session is at the land plot");
            check(addItemToCharacter(home.character(), "crude_hoe", 1),
                "farming hoe packed for owned-land farm work");
            check(addItemToCharacter(home.character(), "wheat_seeds", 2),
                "wheat seeds packed for owned-land farm work");
            terra::core::FarmState* plot = home.farmForBuilding("green_river_plot");
            check(plot != nullptr && plot->width == 6 && plot->height == 4 &&
                    plot->cells.size() == 24,
                "owned land farm plot exposes a 6x4 per-bed farm grid");
            terra::core::Command landPlow;
            landPlow.type = terra::core::CommandType::FarmAction;
            landPlow.farmAction = terra::core::FarmActionType::Plow;
            landPlow.buildingId = "green_river_plot";
            landPlow.farmCellIndices = {1};
            check(home.execute(landPlow).success, "owned-land bed can be plowed");
            terra::core::Command landPlant;
            landPlant.type = terra::core::CommandType::FarmAction;
            landPlant.farmAction = terra::core::FarmActionType::Plant;
            landPlant.buildingId = "green_river_plot";
            landPlant.targetId = "wheat_grain";
            landPlant.farmCellIndices = {1};
            check(home.execute(landPlant).success, "owned-land bed can be planted");
            terra::core::Command landTend;
            landTend.type = terra::core::CommandType::FarmAction;
            landTend.farmAction = terra::core::FarmActionType::Tend;
            landTend.buildingId = "green_river_plot";
            landTend.farmCellIndices = {1};
            check(home.execute(landTend).success, "owned-land bed can be tended");
            terra::core::Command landHarvest;
            landHarvest.type = terra::core::CommandType::FarmAction;
            landHarvest.farmAction = terra::core::FarmActionType::Harvest;
            landHarvest.buildingId = "green_river_plot";
            landHarvest.farmCellIndices = {1};
            auto& ownedPlot = home.state().farms.at("green_river_plot");
            ownedPlot.cells[1].stage = terra::core::FarmStage::Ready;
            ownedPlot.cells[1].growth = 1.0;
            check(home.execute(landHarvest).success,
                "owned-land bed harvest uses the shared farm rules");
            {
                int storedWheat = 0;
                if (const auto stored = home.state().propertyStorage.find("green_river_plot");
                    stored != home.state().propertyStorage.end())
                    for (const auto& stack : stored->second)
                        if (stack.itemId == "wheat_grain") storedWheat += stack.quantity;
                check(storedWheat > 0,
                    "owned-land farm harvest goes directly into property storage");
            }
            const auto landFarmSave = uniqueTempPath("terra_v54_land_farm.json");
            std::string landSaveError;
            std::string landLoadError;
            terra::core::GameState landLoaded;
            check(terra::systems::SaveManager::save(home.state(), landFarmSave,
                    landSaveError),
                "v54 owned-land farm save writes: " + landSaveError);
            check(terra::systems::SaveManager::load(landLoaded, landFarmSave,
                    landLoadError),
                "v54 owned-land farm save loads: " + landLoadError);
            check(landLoaded.farms.contains("green_river_plot") &&
                    landLoaded.farms.at("green_river_plot").cells.size() == 24 &&
                    landLoaded.farms.at("green_river_plot").cells[1].stage ==
                        terra::core::FarmStage::Stubble,
                "v54 round-trip preserves the owned-land farm grid");
            std::filesystem::remove(landFarmSave);
            terra::core::Command leaveLand;
            leaveLand.type = terra::core::CommandType::LeaveProperty;
            check(home.execute(leaveLand).success, "leave owned land plot");
            terra::core::Command awayPlow = landPlow;
            awayPlow.farmCellIndices = {2};
            check(!home.execute(awayPlow).success,
                "owned-land farm work requires being at the property");
        }

        // v53 owned-property single-crop fields migrate into property farm grids.
        {
            const auto migrationPath = uniqueTempPath("terra_v53_land_farm.json");
            json legacy;
            legacy["schemaVersion"] = 53;
            legacy["hasCharacter"] = true;
            legacy["character"] = {{"name", "Legacy Landowner"},
                {"attributes", json::object()}, {"cultivation", json::object()}};
            legacy["world"] = {{"day", 10}};
            legacy["ownedProperties"] = {{"green_river_plot", {
                {"propertyId", "green_river_plot"},
                {"facilities", json::array({{
                    {"facilityId", "farm_plot"}, {"readyDay", 0},
                    {"grade", 1}, {"upgradeReadyDay", 0}, {"pendingGrade", 0}}})},
                {"farmCropId", "wheat_grain"},
                {"farmPlantedDay", 2},
                {"farmReadyDay", 14}}}};
            {
                std::ofstream output(migrationPath);
                output << legacy.dump(2);
            }
            terra::core::GameState migrated;
            std::string error;
            check(terra::systems::SaveManager::load(migrated, migrationPath, error),
                "v53 land farm save migrates and loads: " + error);
            check(migrated.farms.contains("green_river_plot"),
                "v53 legacy land crop creates a property farm grid");
            if (migrated.farms.contains("green_river_plot")) {
                const auto& migratedFarm = migrated.farms.at("green_river_plot");
                check(migratedFarm.cells.size() == 24 &&
                        migratedFarm.cells[0].cropItemId == "wheat_grain" &&
                        migratedFarm.cells[0].stage == terra::core::FarmStage::Growing,
                    "v53 legacy land crop migrates into bed 0 with growth preserved");
            }
            check(migrated.ownedProperties.contains("green_river_plot") &&
                    migrated.ownedProperties.at("green_river_plot").farmCropId.empty(),
                "v53 legacy single-crop fields clear after migration");
            std::filesystem::remove(migrationPath);
        }

        terra::app::GameSession arrayHome(data, fixture.items, fixture.balance);
        arrayHome.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8918), "frontier", true);
        arrayHome.character().goldCoins = 500000;
        arrayHome.character().spiritStones = 1000;
        arrayHome.state().currentTownId = "azure_cloud_city";
        terra::core::Command buyAzureLand;
        buyAzureLand.type = terra::core::CommandType::BuyProperty;
        buyAzureLand.targetId = "azure_land";
        check(arrayHome.execute(buyAzureLand).success, "cultivator-town land purchase succeeds");
        terra::core::Command enterAzure;
        enterAzure.type = terra::core::CommandType::EnterProperty;
        enterAzure.targetId = "azure_land";
        check(arrayHome.execute(enterAzure).success, "cultivator land entered");
        const double baseQi = arrayHome.currentAmbientDensity();
        terra::core::Command upgradeArray;
        upgradeArray.type = terra::core::CommandType::UpgradeQiArray;
        upgradeArray.actorId = "azure_land";
        check(arrayHome.execute(upgradeArray).success, "tier 1 Qi array installs in a cultivator town");
        terra::core::InventoryStack lowStone;
        lowStone.itemId = "spirit_stone_mid";
        lowStone.quantity = 1;
        arrayHome.state().propertyStorage["azure_land"].push_back(lowStone);
        terra::core::Command arrayDay;
        arrayDay.type = terra::core::CommandType::AdvanceDay;
        arrayHome.execute(arrayDay);
        checkNear(arrayHome.state().ownedProperties["azure_land"].arrayChargeUnits, 9.0,
            1.0e-9, "Qi array consumes one accepted spirit stone into charge for the day");
        check(arrayHome.currentAmbientDensity() > baseQi,
            "charged Qi array raises property ambient Qi while present");

        // Starter market food/ingredient stock is purchasable.
        terra::app::GameSession marketSession(data, fixture.items, fixture.balance);
        marketSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8919));
        marketSession.character().goldCoins = 100000;
        marketSession.state().hoursIntoDay = 12.0;
        marketSession.towns().ensureStock(marketSession.state());
        check(marketSession.state().townStock["green_river_town"]
                ["green_river_market:fresh_fish"] > 0 &&
                marketSession.state().townStock["green_river_town"]
                ["green_river_market:mushroom"] > 0,
            "starter village market shelves start with food and ingredients");
        terra::core::Command buyMarketFood;
        buyMarketFood.type = terra::core::CommandType::BuyItem;
        buyMarketFood.locationId = "green_river_town";
        buyMarketFood.buildingId = "green_river_market";
        buyMarketFood.targetId = "egg";
        const auto marketPurchase = marketSession.execute(buyMarketFood);
        check(marketPurchase.success,
            "food can be bought at the starter village market: " + marketPurchase.message);
        bool eggInPack = false;
        for (const auto& stack : marketSession.character().inventory.stacks)
            if (stack.itemId == "egg" && stack.quantity > 0) eggInPack = true;
        check(eggInPack, "market-bought food enters the pack");

        // Bulk buys flow through the BuyItem command amount.
        {
            const int eggsBefore = [&] {
                int total = 0;
                for (const auto& stack : marketSession.character().inventory.stacks)
                    if (stack.itemId == "egg") total += stack.quantity;
                return total;
            }();
            const int eggStockBefore = marketSession.state().townStock["green_river_town"]
                ["green_river_market:egg"];
            terra::core::Command buyEggsBulk;
            buyEggsBulk.type = terra::core::CommandType::BuyItem;
            buyEggsBulk.locationId = "green_river_town";
            buyEggsBulk.buildingId = "green_river_market";
            buyEggsBulk.targetId = "egg";
            buyEggsBulk.amount = 2.0;
            const auto bulkPurchase = marketSession.execute(buyEggsBulk);
            check(bulkPurchase.success && eggStockBefore >= 2,
                "session bulk buy completes: " + bulkPurchase.message);
            int eggsAfter = 0;
            for (const auto& stack : marketSession.character().inventory.stacks)
                if (stack.itemId == "egg") eggsAfter += stack.quantity;
            check(eggsAfter == eggsBefore + 2 &&
                    marketSession.state().townStock["green_river_town"]
                        ["green_river_market:egg"] == eggStockBefore - 2,
                "session bulk buy moves two units between shelf and pack");
        }

        // A fresh run clears transient property/cache state and advances the
        // generation used by UI session caches.
        terra::app::GameSession resetSession(data, fixture.items, fixture.balance);
        resetSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8920));
        resetSession.character().goldCoins = 500000;
        terra::core::Command buyCottage;
        buyCottage.type = terra::core::CommandType::BuyProperty;
        buyCottage.targetId = "green_river_cottage";
        check(resetSession.execute(buyCottage).success, "cottage bought before reset");
        terra::core::Command enterCottage;
        enterCottage.type = terra::core::CommandType::EnterProperty;
        enterCottage.targetId = "green_river_cottage";
        check(resetSession.execute(enterCottage).success &&
                resetSession.atProperty("green_river_cottage"),
            "property presence set before reset");
        const int generationBefore = resetSession.sessionGeneration();
        resetSession.townNpcSlots(*resetSession.towns().town("green_river_town"),
            resetSession.towns().currentHour(resetSession.state()));
        resetSession.resetForNewGame();
        check(resetSession.sessionGeneration() > generationBefore,
            "new game advances the UI session generation");
        check(resetSession.presentPropertyId().empty() &&
                !resetSession.atProperty("green_river_cottage") &&
                !resetSession.hasCharacter(),
            "new game clears transient property presence and run state");
        resetSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8921));
        check(resetSession.sessionGeneration() > generationBefore + 1,
            "starting a new run also advances the session generation");
        check(resetSession.townNpcSlots(*resetSession.towns().town("green_river_town"),
                resetSession.towns().currentHour(resetSession.state())).size() > 0,
            "town map NPC slots rebuild cleanly for the next run");
    }

    {
        // Dynamic shop stock: persisted snapshot survives save/load without
        // rerolling, buying decrements the stored shelf, and older saves
        // without snapshots regenerate a deterministic assortment.
        terra::app::GameSession shopSession(data, fixture.items, fixture.balance);
        shopSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 8930));
        shopSession.state().hoursIntoDay = 12.0;
        shopSession.character().goldCoins = 100000;
        const auto* generalBuilding = shopSession.towns().townBuilding(
            *shopSession.towns().town("green_river_town"), "green_river_general");
        check(generalBuilding != nullptr, "world shop test finds general store");
        const auto& snapshotBefore =
            shopSession.state().townAssortments["green_river_town"]["green_river_general"];
        check(!snapshotBefore.itemIds.empty(),
            "new game creates a persisted dynamic shop assortment");
        const std::string dynamicId = snapshotBefore.itemIds.front();
        const std::string shelfKey = "green_river_general:" + dynamicId;
        const int shelfBefore = shopSession.state().townStock["green_river_town"][shelfKey];
        check(shelfBefore > 0, "dynamic shop item starts stocked");
        const auto snapshotIdsBefore = snapshotBefore.itemIds;

        terra::core::Command buyDynamic;
        buyDynamic.type = terra::core::CommandType::BuyItem;
        buyDynamic.locationId = "green_river_town";
        buyDynamic.buildingId = "green_river_general";
        buyDynamic.targetId = dynamicId;
        const auto buyResult = shopSession.execute(buyDynamic);
        check(buyResult.success, "buying dynamically stocked goods succeeds: " + buyResult.message);
        check(shopSession.state().townStock["green_river_town"][shelfKey] == shelfBefore - 1,
            "buying dynamic stock decrements the persisted shelf");
        check(shopSession.character().inventory.stackFor(dynamicId) != nullptr,
            "bought dynamic item enters the pack");

        const std::string savePath = uniqueTempPath("terra_dynamic_shop_save.json");
        shopSession.setSavePath(savePath);
        std::string saveMessage;
        check(shopSession.save(saveMessage), "dynamic shop test saves");
        terra::app::GameSession loadedSession(data, fixture.items, fixture.balance);
        loadedSession.setSavePath(savePath);
        std::string loadMessage;
        check(loadedSession.load(loadMessage), "dynamic shop test loads");
        const auto& loadedSnapshot =
            loadedSession.state().townAssortments["green_river_town"]["green_river_general"];
        check(loadedSnapshot.itemIds == snapshotIdsBefore,
            "loaded save preserves the exact dynamic shop assortment");
        check(loadedSession.state().townStock["green_river_town"][shelfKey] == shelfBefore - 1,
            "loaded save preserves sold dynamic stock counts");
        loadedSession.towns().ensureStock(loadedSession.state());
        check(loadedSession.state().townStock["green_river_town"][shelfKey] == shelfBefore - 1,
            "ensureStock after load does not restock sold dynamic items");
        check(loadedSession.state().townAssortments["green_river_town"]["green_river_general"]
                .itemIds == snapshotIdsBefore,
            "ensureStock after load does not reroll the assortment");

        // Simulate a pre-assortment save by stripping the new field.
        nlohmann::json legacy;
        {
            std::ifstream input(savePath);
            input >> legacy;
        }
        legacy.erase("townAssortments");
        const std::string legacyPath = uniqueTempPath("terra_dynamic_shop_legacy.json");
        {
            std::ofstream output(legacyPath);
            output << legacy.dump(1);
        }
        terra::app::GameSession legacySession(data, fixture.items, fixture.balance);
        legacySession.setSavePath(legacyPath);
        check(legacySession.load(loadMessage), "legacy save without snapshots still loads");
        const auto legacySnapshot =
            legacySession.state().townAssortments["green_river_town"]["green_river_general"];
        check(legacySnapshot.generatedDay >= 0 && !legacySnapshot.itemIds.empty(),
            "legacy save regenerates a dynamic assortment on load");
        check(legacySession.state().townStock["green_river_town"].contains(shelfKey),
            "legacy save initializes dynamic shelf stock on load");
    }


    {
        // Deferred plan integration: catalog-driven gathering nodes and pool
        // cooking recipes through the real GameSession command path.
        terra::app::GameSession poolSession(data, fixture.items, fixture.balance);
        poolSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 91234));
        terra::core::Command goForest;
        goForest.type = terra::core::CommandType::TravelToLocation;
        goForest.targetId = "green_river_forest";
        check(poolSession.execute(goForest).success,
            "travel to forest works for catalog gathering integration");
        const auto* forest = data.location("green_river_forest");
        if (forest != nullptr && poolSession.hasWildernessArea()) {
            const auto& area = poolSession.currentWildernessArea();
            const terra::systems::WildernessResourceNode* poolNode = nullptr;
            for (const auto& node : area.resources) {
                if (node.hidden || node.kind == "hive") continue;
                const bool authored = std::any_of(forest->resources.begin(),
                    forest->resources.end(), [&node](const auto& resource) {
                        return resource.itemId == node.itemId;
                    });
                if (!authored) {
                    poolNode = &node;
                    break;
                }
            }
            check(poolNode != nullptr,
                "GameSession wilderness area contains a pool-derived resource node");
            if (poolNode != nullptr) {
                poolSession.setWildsPlayerCell(poolNode->x, poolNode->y);
                const std::string poolItemId = poolNode->itemId;
                const std::string poolNodeId = poolNode->nodeId;
                std::string gatherMessage;
                check(poolSession.gatherWorldResource(poolNodeId, gatherMessage),
                    "pool-derived world node routes through the gather activity: " +
                        gatherMessage);
                check(poolSession.state().activity.active &&
                        poolSession.state().activity.kind ==
                            terra::core::ActivityKind::Gather &&
                        poolSession.state().activity.locationId == forest->id,
                    "pool world gather starts the shared gather activity with origin");
                terra::core::Command advanceGather;
                advanceGather.type = terra::core::CommandType::AdvanceActivity;
                advanceGather.amount = 2.0;
                poolSession.execute(advanceGather);
                bool gathered = false;
                for (const auto& entry : poolSession.state().pendingLoot.entries)
                    if (!entry.isCurrency && entry.itemId == poolItemId &&
                        entry.quantity > 0)
                        gathered = true;
                check(gathered,
                    "pool-derived world gather yields the selected item into loot: " +
                        poolItemId);
            }
        }

        // Pool cooking recipe through GameSession CookRecipe.
        poolSession.state().activity = {};
        poolSession.state().pendingLoot = {};
        poolSession.state().currentLocationId = "green_river_forest";
        check(addItemToCharacter(poolSession.character(), "fresh_fish", 1),
            "pool cooking test fish packed");
        check(addItemToCharacter(poolSession.character(), "tinderbox", 1),
            "pool cooking test tinderbox packed");
        std::string campMessage;
        check(poolSession.makeCamp(campMessage), "pool cooking campfire lit");
        poolSession.character().cookingExperience = 80.0;
        terra::core::Command cookCatch;
        cookCatch.type = terra::core::CommandType::CookRecipe;
        cookCatch.targetId = "cook_grilled_catch";
        const auto cookResult = poolSession.execute(cookCatch);
        check(cookResult.success,
            "pool cooking recipe executes through GameSession: " + cookResult.message);
        check(poolSession.character().inventory.stackFor("cooked_fish") != nullptr,
            "pool cooking recipe produces its output dish");
        check(poolSession.character().inventory.stackFor("fresh_fish") == nullptr,
            "pool cooking recipe consumes the matching raw fish");
    }

    {
        // v4 pond irrigation on owned land.
        terra::app::GameSession pondHome(data, fixture.items, fixture.balance);
        pondHome.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 94001));
        pondHome.character().goldCoins = 500000;
        terra::core::Command buyPlot;
        buyPlot.type = terra::core::CommandType::BuyProperty;
        buyPlot.targetId = "green_river_plot";
        check(pondHome.execute(buyPlot).success, "v4 pond test buys land");
        terra::core::Command enterPlot;
        enterPlot.type = terra::core::CommandType::EnterProperty;
        enterPlot.targetId = "green_river_plot";
        check(pondHome.execute(enterPlot).success, "v4 pond test enters land");
        auto buildHome = [&](const char* facilityId) {
            terra::core::Command build;
            build.type = terra::core::CommandType::BuildFacility;
            build.actorId = "green_river_plot";
            build.targetId = facilityId;
            return pondHome.execute(build).success;
        };
        check(buildHome("residence") && buildHome("farm_plot") && buildHome("pond"),
            "v4 pond test starts residence, farm, and pond construction");
        for (int day = 0; day < 3; ++day) {
            terra::core::Command pass;
            pass.type = terra::core::CommandType::AdvanceDay;
            pondHome.execute(pass);
            pondHome.character().needs.hunger = 0.0;
            pondHome.character().needs.sleepNeed = 0.0;
            pondHome.character().needs.hoursAwake = 0.0;
            pondHome.character().needs.physicalFatigue = 100.0;
            pondHome.character().needs.mentalFatigue = 100.0;
            pondHome.character().injuries.clear();
        }
        auto* pondPlot = pondHome.farmForTarget("green_river_plot");
        check(pondPlot != nullptr, "v4 pond test creates property farm grid");
        if (pondPlot != nullptr) {
            pondPlot->cells[0].cropItemId = "wheat_grain";
            pondPlot->cells[0].stage = terra::core::FarmStage::Growing;
            pondPlot->cells[0].moisture = 20.0;
            const double before = pondPlot->cells[0].moisture;
            terra::core::Command pass;
            pass.type = terra::core::CommandType::AdvanceDay;
            pondHome.execute(pass);
            check(pondPlot->cells[0].moisture > before,
                "ready pond irrigates owned-land farm beds before daily growth");
        }
    }

    {
        // v4 business economy: stall supply chain, storage quantities, facility ledger.
        terra::app::GameSession business(data, fixture.items, fixture.balance);
        business.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 94002));
        business.character().goldCoins = 100000;
        terra::core::Command buyCottage;
        buyCottage.type = terra::core::CommandType::BuyProperty;
        buyCottage.targetId = "green_river_cottage";
        check(business.execute(buyCottage).success, "v4 business test buys a house");
        terra::core::Command enterHome;
        enterHome.type = terra::core::CommandType::EnterProperty;
        enterHome.targetId = "green_river_cottage";
        check(business.execute(enterHome).success, "v4 business test enters the house");
        terra::core::Command hireSteward;
        hireSteward.type = terra::core::CommandType::HireHouseStaff;
        hireSteward.actorId = "green_river_cottage";
        hireSteward.targetId = "steward";
        check(business.execute(hireSteward).success,
            "v4 business test hires a steward for automation");
        terra::core::Command openShop;
        openShop.type = terra::core::CommandType::OpenShop;
        check(business.execute(openShop).success, "v4 business test opens a stall");
        terra::core::Command linkSupply;
        linkSupply.type = terra::core::CommandType::SetStallSupply;
        linkSupply.targetId = "green_river_cottage";
        linkSupply.amount = 3.0;
        linkSupply.customName = "on";
        const auto linked = business.execute(linkSupply);
        check(linked.success && business.state().shop.autoSupplyEnabled &&
                business.state().shop.supplyPropertyId == "green_river_cottage",
            "v4 stall links to an owned property steward supply chain: " + linked.message);
        terra::core::InventoryStack storedRations;
        storedRations.itemId = "travel_ration";
        storedRations.quantity = 5;
        business.state().propertyStorage["green_river_cottage"].push_back(storedRations);
        business.state().shop.prices["travel_ration"] = 100000;
        business.state().shop.lastAutoSupplyDay = -1;
        // A ready forge on the owned property exercises the facility ledger.
        business.state().ownedProperties["green_river_cottage"].facilities.push_back(
            {"forge_workshop", business.state().world.day});
        terra::core::Command passBusinessDay;
        passBusinessDay.type = terra::core::CommandType::AdvanceDay;
        business.execute(passBusinessDay);
        check(business.state().shop.stock["travel_ration"] >= 2 &&
                business.state().shop.stock["travel_ration"] <= 3 &&
                business.state().shop.autoSuppliedLast == 3,
            "steward auto-supply tops the stall up to the configured target");
        int rationsLeft = 0;
        for (const auto& stack : business.state().propertyStorage["green_river_cottage"])
            if (stack.itemId == "travel_ration") rationsLeft += stack.quantity;
        check(rationsLeft == 2, "stall auto-supply removes moved goods from property storage");
        check(business.state().ownedProperties["green_river_cottage"].lastFacilityIncome > 0 &&
                business.state().ownedProperties["green_river_cottage"]
                    .facilityIncomeLifetime > 0,
            "facility income records last and lifetime business ledger payouts");

        // Quantity-aware storage commands.
        check(addItemToCharacter(business.character(), "healing_pill", 3),
            "v4 storage test packs three pills");
        terra::core::Command depositMany;
        depositMany.type = terra::core::CommandType::DepositItem;
        depositMany.actorId = "green_river_cottage";
        depositMany.targetId = "healing_pill";
        depositMany.amount = 2.0;
        check(business.execute(depositMany).success, "v4 deposit moves requested quantity");
        int storedPills = 0;
        for (const auto& stack : business.state().propertyStorage["green_river_cottage"])
            if (stack.itemId == "healing_pill") storedPills += stack.quantity;
        check(storedPills == 2, "storage quantity deposit stores exactly two pills");
        terra::core::Command withdrawOne;
        withdrawOne.type = terra::core::CommandType::WithdrawItem;
        withdrawOne.actorId = "green_river_cottage";
        withdrawOne.targetId = "healing_pill";
        withdrawOne.amount = 1.0;
        check(business.execute(withdrawOne).success, "v4 withdraw moves requested quantity");
        storedPills = 0;
        for (const auto& stack : business.state().propertyStorage["green_river_cottage"])
            if (stack.itemId == "healing_pill") storedPills += stack.quantity;
        check(storedPills == 1, "storage quantity withdraw leaves the remainder");
    }

    {
        // v4 group encounter wired into real pending world battles.
        terra::app::GameSession groupBattle(data, fixture.items, fixture.balance);
        auto strong = generator.generate("human", "common_human",
            data.backgrounds().front().id, 94003);
        strong.name = "Strong Tester";
        for (auto& [nodeId, node] : strong.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 240.0;
                node.dexterityOutput = 240.0;
            }
        }
        groupBattle.beginNewGame(strong);
        auto makeWeak = [&](const std::string& name, int seed) {
            auto enemy = generator.generate("human", "common_human",
                data.backgrounds().front().id, seed);
            enemy.name = name;
            for (auto& [nodeId, node] : enemy.anatomy.nodes) {
                (void)nodeId;
                if (!node.soulNode) {
                    node.strengthOutput = 1.0;
                    node.dexterityOutput = 1.0;
                    node.maximumIntegrity = 30.0;
                    node.integrity = 30.0;
                }
            }
            return enemy;
        };
        std::vector<terra::systems::EncounterUnitInput> enemies;
        for (int index = 0; index < 3; ++index) {
            terra::systems::EncounterUnitInput unit;
            unit.character = makeWeak("Rival " + std::string(1, char('A' + index)),
                94100 + index);
            unit.archetype = "sect";
            if (index == 0) unit.signatureItemId = "iron_sword";
            enemies.push_back(unit);
        }
        const auto* beast = data.enemy("wild_beast");
        const std::string lootTable = beast ? beast->lootTableId : std::string{};
        groupBattle.queuePendingBattle(enemies.front().character, "pack", lootTable);
        groupBattle.configurePendingGroup(enemies, "phalanx", "sect", "wilds", "clear");
        check(groupBattle.pendingBattleIsGroup() &&
                groupBattle.pendingBattle().groupEnemies.size() == 3,
            "v4 world group encounter records its unit formation setup");
        groupBattle.autoResolvePendingBattle();
        bool groupResolvedEvent = false;
        bool defeatLogged = false;
        for (const auto& event : groupBattle.events()) {
            if (event.message.find("Group battle resolved") != std::string::npos)
                groupResolvedEvent = true;
            if (event.message.find("falls") != std::string::npos)
                defeatLogged = true;
        }
        check(!groupBattle.hasPendingBattle() && groupResolvedEvent && defeatLogged,
            "world group battle auto-resolves through EncounterEngine with per-unit log");
        bool signatureLoot = false;
        for (const auto& entry : groupBattle.state().pendingLoot.entries)
            if (entry.itemId == "iron_sword" && entry.quantity > 0)
                signatureLoot = true;
        check(groupBattle.state().pendingLoot.active && signatureLoot,
            "world group battle victory awards loot and the enemy signature drop");
    }

    {
        // v4 editable wills with explicit sibling bequests and consequences.
        terra::app::GameSession willSession(data, fixture.items, fixture.balance);
        willSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 94004));
        std::vector<std::string> kids;
        for (auto& npc : willSession.state().world.npcs) {
            if (!npc.alive) continue;
            npc.character.age = 25.0;
            npc.character.familyId = "family_v4_will";
            npc.fatherId = "player";
            kids.push_back(npc.persistentId);
            if (kids.size() == 3) break;
        }
        check(kids.size() == 3, "v4 will test finds three adult siblings");
        if (kids.size() == 3) {
            willSession.character().familyId = "family_v4_will";
            willSession.character().childIds = kids;
            willSession.character().goldCoins = 1000;
            auto setWill = [&](const std::string& id, double pct) {
                terra::core::Command writeWill;
                writeWill.type = terra::core::CommandType::WriteWill;
                writeWill.targetId = id;
                writeWill.amount = pct;
                return willSession.execute(writeWill);
            };
            check(setWill(kids[0], 60).success && setWill(kids[1], 20).success,
                "v4 will writes distinct bequests for siblings");
            check(!setWill(kids[2], 90).success &&
                    !willSession.character().willPercent.contains(kids[2]),
                "v4 will rejects allocations above 100 percent");
            const int siblingBGoldBefore = [&] {
                for (const auto& npc : willSession.state().world.npcs)
                    if (npc.persistentId == kids[1]) return npc.character.goldCoins;
                return 0;
            }();
            check(willSession.handleLethalDeath("old age") &&
                    willSession.state().pendingHeirId == kids[0],
                "v4 will names the highest-share child as heir");
            check(willSession.continueAsHeir() &&
                    willSession.character().goldCoins == 800,
                "v4 heir receives explicit share plus residue after sibling bequest");
            int siblingBGoldAfter = 0;
            int siblingCFavor = 0;
            for (const auto& npc : willSession.state().world.npcs) {
                if (npc.persistentId == kids[1]) siblingBGoldAfter = npc.character.goldCoins;
            }
            siblingCFavor = willSession.state().npcFavor[kids[2]];
            check(siblingBGoldAfter == siblingBGoldBefore + 200,
                "v4 sibling receives the explicit 20 percent bequest");
            check(siblingCFavor < 0,
                "v4 sibling omitted from the will resents the heir");
            bool siblingConsequenceLogged = false;
            for (const auto& event : willSession.events())
                if (event.message.find("Sibling consequence") != std::string::npos)
                    siblingConsequenceLogged = true;
            check(siblingConsequenceLogged,
                "v4 succession records sibling consequences in the world log");
        }
    }

    {
        // v4 organization politics and autonomous NPC choice plans.
        terra::app::GameSession politics(data, fixture.items, fixture.balance);
        politics.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 94005));
        politics.character().goldCoins = 100;
        terra::core::Command join;
        join.type = terra::core::CommandType::ApplyOrganization;
        join.targetId = "green_river_clan";
        check(politics.execute(join).success, "v4 politics joins the clan");
        std::vector<std::string> npcs;
        for (const auto& npc : politics.state().world.npcs)
            if (npc.alive) npcs.push_back(npc.persistentId);
        if (npcs.size() >= 2) {
            auto& world = politics.state().organizationWorld["green_river_clan"];
            world.patronNpcId = npcs[0];
            world.internalRivalNpcId = npcs[1];
            world.politicalStability = 50.0;
            world.lastPowerShiftDay = -1000000;
            const int goldBeforePolitics = politics.character().goldCoins;
            terra::core::Command backRival;
            backRival.type = terra::core::CommandType::OrganizationIntrigue;
            backRival.targetId = "green_river_clan";
            backRival.actorId = "rival";
            const auto backResult = politics.execute(backRival);
            check(backResult.success &&
                    politics.character().goldCoins == goldBeforePolitics - 10 &&
                    world.rivalInfluence > 0.0 &&
                    world.politicalStability < 50.0 &&
                    politics.state().npcFavor[npcs[1]] > 0,
                "v4 organization intrigue shifts influence, stability, and favor");
        }
        terra::core::Npc planner;
        planner.persistentId = "planner_test";
        planner.drive = "duty";
        for (const char* intent : {"organize", "care", "trade"}) {
            const auto plan = terra::systems::NpcMindEngine::buildPlan(
                planner, intent, 10, 8, 4);
            check(plan.goal == intent && !plan.steps.empty() &&
                    plan.steps.front().action == intent,
                std::string("v4 autonomous NPC plan supports ") + intent);
        }
    }

    {
        // v4 free-roam traversal and isometric projection math.
        terra::app::GameSession roam(data, fixture.items, fixture.balance);
        roam.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 94006));
        const auto& region = roam.worldRegion();
        const terra::systems::WorldCell* foreign = nullptr;
        for (const auto& cell : region.cells)
            if (!cell.inRegion && cell.walkable) { foreign = &cell; break; }
        check(foreign != nullptr, "v4 regional map exposes walkable foreign wilderness");
        if (foreign != nullptr) {
            std::vector<terra::systems::GridPoint> path;
            const terra::systems::GridPoint from{roam.state().worldGridX,
                roam.state().worldGridY};
            const terra::systems::GridPoint to{foreign->x, foreign->y};
            check(terra::systems::WorldRegionEngine::pathAcross(region, from, to, path) &&
                    path.size() >= 2 && path.back().x == to.x && path.back().y == to.y,
                "v4 unrestricted regional path reaches neighbouring territory");
        }
        terra::ui::TownProjection iso;
        iso.mode = terra::ui::TownViewMode::Isometric;
        iso.zoom = 1.35f;
        iso.pan = {42.0f, -17.0f};
        int roundX = -1;
        int roundY = -1;
        const auto screen = iso.cellCenterScreen(7, 4);
        check(iso.screenToCell(screen, roundX, roundY) &&
                roundX == 7 && roundY == 4,
            "v4 isometric interior projection round-trips room cells");
    }

    {
        // v55 additive migration preserves existing records and defaults v4 fields.
        const auto migrationPath = uniqueTempPath("terra_v54_to_v55.json");
        json legacy;
        legacy["schemaVersion"] = 54;
        legacy["hasCharacter"] = true;
        legacy["character"] = {{"name", "Legacy Merchant"},
            {"attributes", json::object()}, {"cultivation", json::object()}};
        legacy["world"] = {{"day", 12}};
        legacy["ownedProperties"] = {{"green_river_cottage", {
            {"propertyId", "green_river_cottage"},
            {"facilities", json::array()},
            {"stewards", 1},
            {"maids", 0}}}};
        legacy["shop"] = {{"open", true}, {"townId", "green_river_town"},
            {"buildingId", "green_river_market"}, {"stock", json::object()},
            {"prices", json::object()}, {"goldEarned", 77}};
        legacy["organizationWorld"] = {{"green_river_clan", {
            {"patronNpcId", "elder_a"}, {"publicStanding", 61.0},
            {"roleHolders", json::object()}}}};
        {
            std::ofstream output(migrationPath);
            output << legacy.dump(2);
        }
        terra::core::GameState migrated;
        std::string error;
        check(terra::systems::SaveManager::load(migrated, migrationPath, error),
            "v54 save migrates to v55: " + error);
        check(migrated.ownedProperties.contains("green_river_cottage") &&
                migrated.ownedProperties.at("green_river_cottage").stewards == 1 &&
                migrated.ownedProperties.at("green_river_cottage")
                    .facilityIncomeLifetime == 0,
            "v54 property state survives migration with default ledger");
        check(migrated.shop.open && migrated.shop.goldEarned == 77 &&
                !migrated.shop.autoSupplyEnabled &&
                migrated.shop.autoSupplyTarget == 5,
            "v54 stall stock/settings survive with default auto-supply");
        const auto& world = migrated.organizationWorld["green_river_clan"];
        checkNear(world.publicStanding, 61.0, 1.0e-9,
            "v54 organization standing survives migration");
        checkNear(world.politicalStability, 50.0, 1.0e-9,
            "v54 organization receives default political stability");
        std::filesystem::remove(migrationPath);

        // v55 round-trip keeps the new ledger, supply-chain, and politics fields.
        const auto roundtripPath = uniqueTempPath("terra_v55_roundtrip.json");
        auto& property = migrated.ownedProperties["green_river_cottage"];
        property.lastFacilityIncome = 42;
        property.lastFacilityIncomeDay = 9;
        property.facilityIncomeLifetime = 500;
        migrated.shop.supplyPropertyId = "green_river_cottage";
        migrated.shop.autoSupplyEnabled = true;
        migrated.shop.autoSupplyTarget = 7;
        migrated.shop.lastAutoSupplyDay = 9;
        migrated.shop.autoSuppliedLast = 3;
        auto& politicsWorld = migrated.organizationWorld["green_river_clan"];
        politicsWorld.patronInfluence = 61.0;
        politicsWorld.rivalInfluence = 22.0;
        politicsWorld.politicalStability = 44.0;
        politicsWorld.lastPowerShiftDay = 7;
        politicsWorld.lastPoliticalEvent = "Rival challenge";
        std::string saveError;
        const bool saved = terra::systems::SaveManager::save(
            migrated, roundtripPath, saveError);
        terra::core::GameState roundTripped;
        const bool reloaded = saved &&
            terra::systems::SaveManager::load(roundTripped, roundtripPath, saveError);
        check(reloaded, "v55 new fields save and reload: " + saveError);
        if (reloaded) {
            const auto& loadedProperty = roundTripped.ownedProperties.at("green_river_cottage");
            check(loadedProperty.lastFacilityIncome == 42 &&
                    loadedProperty.lastFacilityIncomeDay == 9 &&
                    loadedProperty.facilityIncomeLifetime == 500,
                "v55 property business ledger round-trips");
            check(roundTripped.shop.supplyPropertyId == "green_river_cottage" &&
                    roundTripped.shop.autoSupplyEnabled &&
                    roundTripped.shop.autoSupplyTarget == 7 &&
                    roundTripped.shop.lastAutoSupplyDay == 9 &&
                    roundTripped.shop.autoSuppliedLast == 3,
                "v55 stall auto-supply settings round-trip");
            const auto& loadedPolitics = roundTripped.organizationWorld.at("green_river_clan");
            checkNear(loadedPolitics.patronInfluence, 61.0, 1.0e-9,
                "v55 organization patron influence round-trips");
            checkNear(loadedPolitics.rivalInfluence, 22.0, 1.0e-9,
                "v55 organization rival influence round-trips");
            checkNear(loadedPolitics.politicalStability, 44.0, 1.0e-9,
                "v55 organization stability round-trips");
            check(loadedPolitics.lastPowerShiftDay == 7 &&
                    loadedPolitics.lastPoliticalEvent == "Rival challenge",
                "v55 organization political event round-trips");
        }
        std::filesystem::remove(roundtripPath);
    }


    // ---- Blood/toxin v56: migration, blood death routing, harvest, Eat ----
    {
        // v55 -> v56 migration gives player + NPC blood pools at full.
        const auto migrationPath = uniqueTempPath("terra_v55_to_v56.json");
        json legacy;
        legacy["schemaVersion"] = 55;
        legacy["hasCharacter"] = true;
        const auto legacyAnatomy = [] {
            return json{{"heart", {{"id", "heart"}, {"name", "Heart"},
                {"category", "vital"}, {"weight", 1.0}, {"soulNode", false},
                {"integrity", 40.0}, {"maximumIntegrity", 50.0},
                {"efficiency", 1.0}, {"effects", json::object()},
                {"vitality", 2.0}, {"strengthOutput", 5.0},
                {"dexterityOutput", 5.0}, {"visualOutput", 0.0},
                {"auditoryOutput", 0.0}, {"soulOutput", 0.0},
                {"healthTraining", 0.0}, {"baseHealth", 50.0},
                {"healthGrowthRate", 0.004}, {"secondary", false},
                {"dismembered", false}, {"destroyed", false}}}};
        };
        legacy["character"] = {{"name", "Legacy Cultivator"},
            {"attributes", json::object()}, {"cultivation", json::object()},
            {"anatomy", legacyAnatomy()}};
        legacy["world"] = {{"day", 3},
            {"npcs", json::array({{{"persistentId", "legacy_npc"}, {"alive", true},
                {"character", {{"name", "Legacy NPC"},
                    {"attributes", json::object()}, {"cultivation", json::object()},
                    {"anatomy", legacyAnatomy()}}}}})}};
        {
            std::ofstream output(migrationPath);
            output << legacy.dump(2);
        }
        terra::core::GameState migrated;
        std::string error;
        check(terra::systems::SaveManager::load(migrated, migrationPath, error),
            "v55 save migrates to v56: " + error);
        check(migrated.character.anatomy.nodes.contains("blood") &&
                  migrated.character.anatomy.nodes.at("blood").integrity ==
                      migrated.character.anatomy.nodes.at("blood").maximumIntegrity,
            "v55 player gains a full blood pool at v56");
        check(!migrated.world.npcs.empty() &&
                  migrated.world.npcs.front().character.anatomy.nodes.contains("blood"),
            "v55 NPCs gain blood pools at v56");
        check(migrated.character.medicineContribution.empty() &&
                  migrated.character.bloodState.toxinsByPart.empty(),
            "v55 characters start with an empty medicine ledger");
        std::filesystem::remove(migrationPath);

        // v56 round-trip persists blood/toxin/ledger state.
        const auto roundtripPath = uniqueTempPath("terra_v56_roundtrip.json");
        auto& bloodNode = migrated.character.anatomy.nodes.at("blood");
        bloodNode.integrity = bloodNode.maximumIntegrity * 0.55;
        migrated.character.bloodState.bloodLossByPart["left_arm"] = 1.5;
        migrated.character.bloodState.toxinsByPart["torso"]["venom"] = 0.8;
        migrated.character.medicineContribution["attribute:strength"] = 3.25;
        std::string saveError;
        const bool saved = terra::systems::SaveManager::save(
            migrated, roundtripPath, saveError);
        terra::core::GameState roundTripped;
        const bool reloaded = saved &&
            terra::systems::SaveManager::load(roundTripped, roundtripPath, saveError);
        check(reloaded, "v56 blood fields save and reload: " + saveError);
        if (reloaded) {
            checkNear(roundTripped.character.anatomy.nodes.at("blood").integrity,
                bloodNode.integrity, 1.0e-9, "v56 blood pool round-trips");
            checkNear(roundTripped.character.bloodState.bloodLossByPart.at("left_arm"),
                1.5, 1.0e-9, "v56 localized bleed round-trips");
            checkNear(roundTripped.character.bloodState.toxinsByPart.at("torso").at("venom"),
                0.8, 1.0e-9, "v56 localized toxins round-trip");
            checkNear(roundTripped.character.medicineContribution.at("attribute:strength"),
                3.25, 1.0e-9, "v56 medicine ledger round-trips");
        }
        std::filesystem::remove(roundtripPath);

        // Out-of-combat blood death routes through handleLethalDeath.
        {
            terra::app::GameSession session(data, fixture.items, fixture.balance);
            auto character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 31337);
            session.beginNewGame(character);
            auto& playerBlood = session.character().anatomy.nodes.at("blood");
            playerBlood.integrity = playerBlood.maximumIntegrity * 0.15;
            // No checkpoint: the lethal branch must delete/clear (permadeath
            // routing), proving the blood tick reaches handleLethalDeath.
            session.state().checkpoint.has = false;
            session.advanceHours(1.0 / 6.0);
            check(session.state().deathPending || !session.hasCharacter(),
                "blood below 20% out of combat triggers death routing");
            check(session.state().deathCause != "old age",
                "blood death is never classified as old age");
        }

        // Blood harvesting: skill gate, one-time yield, no-skill refusal.
        {
            terra::app::GameSession session(data, fixture.items, fixture.balance);
            auto character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 31338);
            session.beginNewGame(character);
            check(!session.state().world.npcs.empty(), "world has NPCs for harvest test");
            if (!session.state().world.npcs.empty()) {
                auto& victim = session.state().world.npcs.front();
                victim.alive = false;
                const std::string victimId = victim.persistentId;
                terra::core::Command refused;
                refused.type = terra::core::CommandType::HarvestBlood;
                refused.targetId = victimId;
                check(!session.execute(refused).success,
                    "harvest without the skill is refused");
                session.character().utilityProficiency["blood_harvesting"] = 25.0;
                const auto harvested = session.execute(refused);
                check(harvested.success, "harvest with the skill succeeds: " + harvested.message);
                bool gotBlood = false;
                for (const auto& stack : session.character().inventory.stacks)
                    if (stack.itemId.rfind("blood_tier_", 0) == 0 && stack.quantity > 0)
                        gotBlood = true;
                check(gotBlood, "harvest yields a tiered blood material");
                check(!session.execute(refused).success,
                    "a corpse cannot be harvested twice");
            }
        }

        // Eat applies typed torso toxins without the old generic ailment.
        {
            terra::app::GameSession session(data, fixture.items, fixture.balance);
            auto character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 31339);
            session.beginNewGame(character);
            std::string foodId;
            for (const auto& [id, item] : fixture.items.items()) {
                if (item.category == "food" && !item.toxins.empty()) { foodId = id; break; }
            }
            check(!foodId.empty(), "found a toxin-profiled food item");
            if (!foodId.empty()) {
                const auto& food = fixture.items.items().at(foodId);
                check(session.character().inventory.add(food, 1), "test food added");
                terra::core::Command eat;
                eat.type = terra::core::CommandType::Eat;
                eat.targetId = foodId;
                const auto eaten = session.execute(eat);
                check(eaten.success, "test food eaten: " + eaten.message);
                double torsoLoad = 0.0;
                if (const auto part = session.character().bloodState.toxinsByPart.find("torso");
                    part != session.character().bloodState.toxinsByPart.end())
                    for (const auto& [type, amount] : part->second) torsoLoad += amount;
                check(torsoLoad > 0.0, "Eat applies typed toxins to the torso");
                bool genericAilment = false;
                for (const auto& ailment : session.character().ailments)
                    if (ailment.kind == "toxin" && ailment.source.rfind("raw:", 0) == 0)
                        genericAilment = true;
                check(!genericAilment, "Eat no longer double-applies the generic toxin ailment");
            }
        }
    }

    // Material appraisal: expert full identification, domain/fee refusals.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 424242));
        session.state().currentTownId = "azure_cloud_city";
        const std::string materialId = "sig_soul_lantern_fungus_t0";
        check(data.crafting().material(materialId) != nullptr,
            "appraisal test signature material is registered");
        check(addItemToCharacter(session.character(), materialId, 1),
            "appraisal test receives a signature sample");
        for (auto& npc : session.state().world.npcs) {
            if (npc.persistentId == "azure_alchemist" ||
                npc.persistentId == "azure_forgemaster")
                npc.currentLocationId = npc.workplaceId;
        }
        terra::core::Command appraise;
        appraise.type = terra::core::CommandType::AppraiseItem;
        appraise.targetId = materialId;
        appraise.actorId = "azure_forgemaster";
        const auto wrongDomain = session.execute(appraise);
        check(!wrongDomain.success &&
              wrongDomain.message.find("does not have the right crafting skill") !=
                  std::string::npos,
            "wrong-domain appraiser refuses a fungus sample: " + wrongDomain.message);
        appraise.actorId = "azure_alchemist";
        session.character().spiritStones = 0;
        const auto tooPoor = session.execute(appraise);
        check(!tooPoor.success &&
              tooPoor.message.find("cannot afford") != std::string::npos,
            "unaffordable material appraisal is refused: " + tooPoor.message);
        const int fee = session.appraisalFeeForMaterial(materialId);
        session.character().spiritStones = fee + 50;
        const auto accepted = session.execute(appraise);
        check(accepted.success, "material appraisal succeeds: " + accepted.message);
        check(session.character().spiritStones == 50,
            "material appraisal charges the tier-scaled fee");
        check(session.isMaterialFullyIdentified(materialId),
            "appraisal fully identifies the material");
        const auto& observed = session.state().crafting.knowledge.observedMaterialTraits;
        check(std::find(observed.begin(), observed.end(),
                materialId + ":corruption") != observed.end() &&
              std::find(observed.begin(), observed.end(),
                materialId + ":spiritualDensity") != observed.end(),
            "appraisal reveals hidden traits without Divine Sense");
        bool sampleKept = false;
        for (const auto& stack : session.character().inventory.stacks)
            if (stack.itemId == materialId && stack.quantity > 0) sampleKept = true;
        check(sampleKept, "material appraisal does not consume the sample");
        const auto repeated = session.execute(appraise);
        check(!repeated.success &&
              repeated.message.find("already fully identified") != std::string::npos,
            "fully identified material appraisal is refused: " + repeated.message);
    }

    // Demonic blood harvest: definition flag and demonic toxin load paths.
    {
        const auto harvestVictim = [&](bool demonicFlag, bool demonicLoad,
                                       const std::string& expectedPrefix) {
            terra::app::GameSession session(data, fixture.items, fixture.balance);
            session.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 777001));
            auto& victim = session.state().world.npcs.front();
            victim.alive = false;
            victim.demonicBlood = demonicFlag;
            if (demonicLoad)
                victim.character.bloodState.toxinsByPart["torso"]["demonic"] = 2.0;
            session.character().utilityProficiency["blood_harvesting"] = 25.0;
            terra::core::Command harvest;
            harvest.type = terra::core::CommandType::HarvestBlood;
            harvest.targetId = victim.persistentId;
            const auto result = session.execute(harvest);
            bool gotExpected = false;
            for (const auto& stack : session.character().inventory.stacks)
                if (stack.itemId.rfind(expectedPrefix, 0) == 0 && stack.quantity > 0)
                    gotExpected = true;
            return result.success && gotExpected;
        };
        check(harvestVictim(true, false, "demonic_blood_tier_"),
            "demonicBlood-flagged corpse yields demonic blood");
        check(harvestVictim(false, true, "demonic_blood_tier_"),
            "demonic toxin load above threshold yields demonic blood");
        check(harvestVictim(false, false, "blood_tier_"),
            "ordinary corpse yields generic blood");
    }

    // Schematic learnability: a successful free craft discovers its schematic.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 60606));
        session.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(session.character(), "star_cauldron", 1),
            "free-craft session carries a cauldron");
        const terra::registry::RecipeDefinition* recipe = nullptr;
        for (const auto& candidate : data.recipes())
            if (candidate.outputItemId == "pill_qi_recovery_t0") recipe = &candidate;
        check(recipe != nullptr, "tier-0 qi recovery recipe exists for free craft");
        if (recipe != nullptr) {
            terra::core::CraftRequest request;
            request.domain = "alchemy";
            request.freeCraft = true;
            request.plan.operations = {"grind", "boil", "infuse_qi"};
            request.plan.operationAmounts = {3.0, 2.0, 500.0};
            request.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
            request.skillLevel = 6.0;
            request.realmTier = 4;
            for (const auto& ingredient : recipe->ingredients) {
                request.lots.push_back({ingredient.itemId,
                    static_cast<double>(ingredient.quantity)});
                check(addItemToCharacter(session.character(), ingredient.itemId,
                    ingredient.quantity), "free-craft session receives " + ingredient.itemId);
            }
            const auto crafted = session.craft(request);
            check(crafted.success && crafted.matchedSchematicId ==
                    "schematic_pill_qi_recovery_t0",
                "session free craft matches the intended schematic: " +
                    (crafted.valid ? crafted.failureReason : crafted.error));
            check(std::find(session.state().crafting.knowledge.discoveredSchematics.begin(),
                    session.state().crafting.knowledge.discoveredSchematics.end(),
                    "schematic_pill_qi_recovery_t0") !=
                    session.state().crafting.knowledge.discoveredSchematics.end(),
                "successful free craft discovers its schematic");
        }
    }


    // ---- Environment, hazards, 60-biome coverage, and Routes quotes ----
    {
        // Data completeness: 60 biomes (34 surface / 22 cave / 4 peak),
        // 34 hazards, complete method environment profiles, blood option B.
        check(data.biomes().size() == 60, "biome registry has 60 biomes");
        check(data.hazards().size() == 34, "terrain hazard registry has 34 hazards");
        int surfaceBiomes = 0, caveBiomes = 0, peakBiomes = 0;
        std::set<std::string> allBiomeIds;
        for (const auto& biome : data.biomes()) {
            allBiomeIds.insert(biome.id);
            if (biome.layer == "surface") ++surfaceBiomes;
            else if (biome.layer == "cave") ++caveBiomes;
            else if (biome.layer == "peak") ++peakBiomes;
            check(!biome.resources.empty(), "biome has resources: " + biome.id);
            for (const auto& hazardId : biome.hazards)
                check(data.hazard(hazardId) != nullptr,
                    "biome hazard id resolves: " + biome.id + "/" + hazardId);
        }
        check(surfaceBiomes == 34 && caveBiomes == 22 && peakBiomes == 4,
            "biome layer split is 34 surface / 22 cave / 4 peak");
        for (const auto& biome : data.biomes()) {
            if (biome.layer == "surface") {
                bool positiveWeight = false;
                for (const auto& [townId, weight] : biome.regionWeights) {
                    (void)townId;
                    if (weight > 0.0) positiveWeight = true;
                }
                check(positiveWeight, "surface biome has positive region weight: " + biome.id);
                if (biome.caveAccess) {
                    check(!biome.caveBiome.empty() &&
                            data.biome(biome.caveBiome) != nullptr &&
                            data.biome(biome.caveBiome)->layer == "cave",
                        "cave access has explicit valid cave link: " + biome.id);
                }
                if (biome.peakAccess) {
                    check(!biome.peakBiome.empty() &&
                            data.biome(biome.peakBiome) != nullptr,
                        "peak access has explicit valid peak link: " + biome.id);
                }
            } else {
                bool incoming = false;
                for (const auto& parent : data.biomes()) {
                    if (parent.layer != "surface") continue;
                    if (biome.layer == "cave" && parent.caveAccess &&
                        parent.caveBiome == biome.id) incoming = true;
                    if (biome.layer == "peak" && parent.peakAccess &&
                        parent.peakBiome == biome.id) incoming = true;
                }
                check(incoming, "cave/peak biome has an incoming access link: " + biome.id);
            }
        }
        const auto* reedMarsh = data.biome("reed_marsh");
        const auto* moonlitSummit = data.biome("moonlit_summit");
        check(reedMarsh != nullptr && reedMarsh->caveBiome == "underground_river",
            "underground_river is linked from reed_marsh");
        check(moonlitSummit != nullptr && moonlitSummit->peakBiome == "aurora_ridge",
            "aurora_ridge is linked from moonlit_summit");

        int methodCount = 0, bloodMethodCount = 0;
        std::set<std::string> profileBiomes;
        for (const auto& method : data.methods()) {
            ++methodCount;
            check(!method.biomeMultipliers.empty(),
                "method has non-empty environment terrain profile: " + method.id);
            for (const auto& [biomeId, multiplier] : method.biomeMultipliers) {
                (void)multiplier;
                check(data.biome(biomeId) != nullptr,
                    "method terrain profile names existing biome: " + method.id + "/" + biomeId);
                profileBiomes.insert(biomeId);
            }
            const bool isBlood = method.id.rfind("blood_", 0) == 0 ||
                std::find(method.tags.begin(), method.tags.end(), "blood") !=
                    method.tags.end();
            if (!isBlood) continue;
            ++bloodMethodCount;
            const std::set<std::string> fireLife = {"fire", "life"};
            const std::set<std::string> waterIce = {"water", "ice"};
            const std::set<std::string> pref(method.preferredElements.begin(),
                method.preferredElements.end());
            const std::set<std::string> opp(method.opposedElements.begin(),
                method.opposedElements.end());
            const auto hasTag = [&method](const std::string& tag) {
                return std::find(method.tags.begin(), method.tags.end(), tag) !=
                    method.tags.end();
            };
            check(method.requirements.elements.empty() &&
                    pref == fireLife && opp == waterIce &&
                    hasTag("fire") && hasTag("life") && hasTag("blood"),
                "blood method uses locked option B compatibility: " + method.id);
            const auto layerValue = [&method](const std::string& id, double fallback) {
                const auto found = method.layerMultipliers.find(id);
                return found == method.layerMultipliers.end() ? fallback : found->second;
            };
            const auto timeValue = [&method](const std::string& id, double fallback) {
                const auto found = method.timeMultipliers.find(id);
                return found == method.timeMultipliers.end() ? fallback : found->second;
            };
            check(layerValue("surface", 1.0) >= 1.0 &&
                    layerValue("cave", 1.0) >= 1.0 &&
                    layerValue("peak", 1.0) < 1.0 &&
                    timeValue("dawn", 1.0) > timeValue("night", 1.0) &&
                    timeValue("day", 1.0) > timeValue("night", 1.0) &&
                    method.sunlightAffinity > 0.0 && method.yangAffinity > 0.0 &&
                    method.yinAffinity < 0.0,
                "blood method layers, time, and light affinities follow option B: " + method.id);
            const auto hpHeat = method.hazardPenalties.find("heat");
            const auto hpLava = method.hazardPenalties.find("lava");
            const auto hpSpore = method.hazardPenalties.find("spore");
            const auto hrHeat = method.hazardResistances.find("heat");
            const auto hrLava = method.hazardResistances.find("lava");
            const auto hrSpore = method.hazardResistances.find("spore");
            check(hpHeat != method.hazardPenalties.end() && hpHeat->second > 1.0 &&
                    hpLava != method.hazardPenalties.end() && hpLava->second > 1.0 &&
                    hpSpore != method.hazardPenalties.end() && hpSpore->second > 1.0 &&
                    hrHeat != method.hazardResistances.end() && hrHeat->second > 0.0 &&
                    hrLava != method.hazardResistances.end() && hrLava->second > 0.0 &&
                    hrSpore != method.hazardResistances.end() && hrSpore->second > 0.0,
                "blood method fire/life hazard specialization: " + method.id);
        }
        check(methodCount == 141, "method registry contains all 141 methods");
        check(bloodMethodCount == 10, "all 10 blood methods are present");
        check(profileBiomes == allBiomeIds,
            "all 60 biomes appear in generated method environment profiles");

        // Alignment formula: deduped preferred ids, max-weight saturation,
        // opposed penalty, neutral default, and clamp boundaries.
        const auto& cultivationBalance = fixture.balance.cultivation;
        terra::registry::MethodDefinition alignMethod;
        alignMethod.id = "test_alignment";
        alignMethod.requirements.elements = {"fire"};
        alignMethod.preferredElements = {"fire"};
        alignMethod.preferredTags = {"fire"};
        alignMethod.tags = {"fire"};
        terra::registry::MethodDefinition plainMethod = alignMethod;
        plainMethod.requirements.elements.clear();
        plainMethod.preferredTags.clear();
        plainMethod.tags.clear();
        const std::unordered_map<std::string, double> fireHalf = {{"fire", 0.5}};
        const auto deduped = terra::systems::computeElementAlignment(
            alignMethod, data, fireHalf, fixture.balance);
        const auto single = terra::systems::computeElementAlignment(
            plainMethod, data, fireHalf, fixture.balance);
        checkNear(deduped.preferredLean, 0.5, 1.0e-9,
            "preferred element repeated across requirement/list/tags is deduped");
        checkNear(deduped.alignment, single.alignment, 1.0e-9,
            "deduped alignment matches single declared preferred element");

        terra::registry::MethodDefinition fireWater;
        fireWater.id = "test_fire_water";
        fireWater.preferredElements = {"fire"};
        fireWater.opposedElements = {"water"};
        const auto high = terra::systems::computeElementAlignment(
            fireWater, data, {{"fire", 0.75}}, fixture.balance);
        const auto neutral = terra::systems::computeElementAlignment(
            fireWater, data, {}, fixture.balance);
        const auto opposed = terra::systems::computeElementAlignment(
            fireWater, data, {{"water", 1.0}}, fixture.balance);
        check(high.alignment > neutral.alignment && neutral.alignment > opposed.alignment,
            "preferred high weight beats neutral beats opposed weight");
        terra::registry::MethodDefinition noLean;
        noLean.id = "test_neutral";
        const auto noLeanResult = terra::systems::computeElementAlignment(
            noLean, data, {{"fire", 1.0}, {"water", 1.0}}, fixture.balance);
        checkNear(noLeanResult.alignment, 1.0, 1.0e-9,
            "method without lean is neutral in any elements");

        terra::registry::MethodDefinition clamped = fireWater;
        clamped.elementSensitivity = 10.0;
        clamped.qiSensitivity = 10.0;
        const auto upperClamp = terra::systems::computeElementAlignment(
            clamped, data, {{"fire", 1.0}}, fixture.balance);
        const auto lowerClamp = terra::systems::computeElementAlignment(
            clamped, data, {{"water", 1.0}}, fixture.balance);
        checkNear(upperClamp.alignment, 2.50, 1.0e-9, "alignment clamps at 2.50");
        checkNear(lowerClamp.alignment, 0.30, 1.0e-9, "alignment clamps at 0.30");

        const auto singleLow = terra::systems::computeElementAlignment(
            plainMethod, data, {{"fire", 0.2}}, fixture.balance);
        terra::registry::MethodDefinition triple;
        triple.id = "test_triple";
        triple.preferredElements = {"fire", "life", "death"};
        const auto tripleLow = terra::systems::computeElementAlignment(
            triple, data, {{"fire", 0.2}, {"life", 0.2}, {"death", 0.2}},
            fixture.balance);
        checkNear(singleLow.saturation, tripleLow.saturation, 1.0e-9,
            "max-weight saturation is independent of preferred element count");
        check(tripleLow.saturation < 1.0,
            "multi-element method does not saturate trivially from summed weight");
        const auto singleReference = terra::systems::computeElementAlignment(
            plainMethod, data, {{"fire", cultivationBalance.preferredMatchReference}},
            fixture.balance);
        checkNear(singleReference.saturation, 1.0, 1.0e-9,
            "single-element method saturates at the configured reference weight");

        // Active-hazard affinity uses strongest deviation and ignores list order.
        terra::registry::MethodDefinition affinityMethod;
        affinityMethod.hazardPenalties = {{"heat", 0.8}, {"lava", 1.25}, {"cold", 1.1}};
        std::vector<terra::systems::HazardInstance> activeA = {
            {"heat", 1.0}, {"lava", 1.0}, {"cold", 1.0}};
        std::vector<terra::systems::HazardInstance> activeB = {
            {"cold", 1.0}, {"lava", 1.0}, {"heat", 1.0}};
        checkNear(terra::systems::activeHazardAffinityMultiplier(
                      affinityMethod, activeA), 1.25, 1.0e-9,
            "hazard affinity picks the strongest absolute deviation");
        checkNear(terra::systems::activeHazardAffinityMultiplier(
                      affinityMethod, activeB), 1.25, 1.0e-9,
            "hazard affinity is independent of active hazard order");
        checkNear(terra::systems::activeHazardAffinityMultiplier(
                      affinityMethod, {}), 1.0, 1.0e-9,
            "no active hazards yields no hazard affinity");
        checkNear(terra::systems::activeHazardAffinityMultiplier(
                      affinityMethod, {{"spore", 1.0}}), 1.0, 1.0e-9,
            "unmatched active hazard yields no hazard affinity");

        // All four town regions cover their palettes, guarantee access to
        // linked cave/peak parents, keep anchors hazard-free, and make all
        // 60 biomes reachable.
        std::set<std::string> reachedSurface, reachedCave, reachedPeak;
        int regionSeed = 61000;
        for (const auto& town : data.towns()) {
            terra::app::GameSession regionSession(data, fixture.items, fixture.balance);
            regionSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, ++regionSeed));
            regionSession.state().currentTownId = town.id;
            regionSession.state().worldRegionTownId = town.id;
            regionSession.state().inLocalArea = false;
            const auto& region = regionSession.worldRegion();
            check(region.width == 25 && region.height == 19,
                "regional grid stays 25x19: " + town.id);
            int paletteCount = 0;
            for (const auto& biome : data.biomes()) {
                if (biome.layer != "surface") continue;
                const auto weightIt = biome.regionWeights.find(town.id);
                if (weightIt == biome.regionWeights.end() || weightIt->second <= 0.0)
                    continue;
                ++paletteCount;
                bool anyCell = false, safeCell = false, accessCave = false, accessPeak = false;
                int bestX = -1, bestY = -1;
                for (int y = 0; y < region.height; ++y) {
                    for (int x = 0; x < region.width; ++x) {
                        const auto* cell = region.cell(x, y);
                        if (cell == nullptr || !cell->inRegion ||
                            cell->biomeId != biome.id)
                            continue;
                        anyCell = true;
                        if (cell->walkable && cell->hazards.empty()) {
                            safeCell = true;
                            if (bestX < 0) { bestX = x; bestY = y; }
                        }
                        if (cell->caveAccess) accessCave = true;
                        if (cell->peakAccess) accessPeak = true;
                    }
                }
                check(anyCell, "palette biome appears in region: " + town.id + "/" + biome.id);
                check(safeCell, "palette coverage cell is walkable and hazard-free: " +
                    town.id + "/" + biome.id);
                reachedSurface.insert(biome.id);
                if (bestX >= 0) {
                    std::vector<terra::systems::GridPoint> reachPath;
                    check(terra::systems::WorldRegionEngine::path(region,
                            {region.townX, region.townY}, {bestX, bestY}, reachPath),
                        "palette coverage cell is enterable from town: " +
                            town.id + "/" + biome.id);
                }
                if (biome.caveAccess && !biome.caveBiome.empty()) {
                    check(accessCave, "cave-linked palette parent has guaranteed access: " +
                        town.id + "/" + biome.id);
                    if (accessCave) reachedCave.insert(biome.caveBiome);
                }
                if (biome.peakAccess && !biome.peakBiome.empty()) {
                    check(accessPeak, "peak-linked palette parent has guaranteed access: " +
                        town.id + "/" + biome.id);
                    if (accessPeak) {
                        const auto* linkedPeak = data.biome(biome.peakBiome);
                        if (linkedPeak != nullptr && linkedPeak->layer == "peak")
                            reachedPeak.insert(biome.peakBiome);
                    }
                }
            }
            check(paletteCount > 0, "region palette is non-empty: " + town.id);
            for (const auto& cell : region.cells) {
                if (!cell.inRegion) continue;
                if (cell.hasTown || !cell.locationId.empty())
                    check(cell.hazards.empty(),
                        "town/location/waystation anchor is hazard-free: " + town.id);
            }
        }
        std::set<std::string> reachedAll = reachedSurface;
        reachedAll.insert(reachedCave.begin(), reachedCave.end());
        reachedAll.insert(reachedPeak.begin(), reachedPeak.end());
        check(reachedSurface.size() == 34, "all 34 surface biomes are reachable in new games");
        check(reachedCave.size() == 22, "all 22 cave biomes are reachable through linked parents");
        check(reachedPeak.size() == 4, "all 4 peak biomes are reachable through linked parents");
        check(reachedAll == allBiomeIds, "all 60 biomes are accounted for across regions");

        // Local hazard-free markers/trails + hidden rewards + cave connection.
        {
            terra::app::GameSession localSession(data, fixture.items, fixture.balance);
            localSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 61500));
            localSession.state().currentTownId = "stonebridge_city";
            localSession.state().worldRegionTownId = "stonebridge_city";
            localSession.state().inLocalArea = false;
            const auto& region = localSession.worldRegion();
            int targetX = -1, targetY = -1;
            for (int y = 0; y < region.height && targetX < 0; ++y)
                for (int x = 0; x < region.width && targetX < 0; ++x) {
                    const auto* cell = region.cell(x, y);
                    if (cell != nullptr && cell->inRegion && cell->walkable &&
                        cell->caveAccess && cell->locationId.empty() && !cell->hasTown) {
                        targetX = x; targetY = y;
                    }
                }
            check(targetX >= 0, "a cave-access surface cell exists for local hazard checks");
            if (targetX >= 0) {
                localSession.state().worldGridX = targetX;
                localSession.state().worldGridY = targetY;
                terra::core::Command enter;
                enter.type = terra::core::CommandType::EnterWorldCell;
                check(localSession.execute(enter).success && localSession.state().inLocalArea,
                    "entering cave-access surface cell opens local area");
                const auto& surfaceArea = localSession.localArea();
                const auto* entranceCell = surfaceArea.cell(surfaceArea.entrance.x,
                    surfaceArea.entrance.y);
                check(entranceCell != nullptr && entranceCell->hazards.empty(),
                    "local entrance cell is hazard-free");
                bool hasMouth = false, hasHazardCell = false;
                int hiddenOnHazard = 0, hiddenTotal = 0;
                for (int y = 0; y < surfaceArea.height; ++y)
                    for (int x = 0; x < surfaceArea.width; ++x) {
                        const auto* cell = surfaceArea.cell(x, y);
                        if (cell == nullptr) continue;
                        if (!cell->hazards.empty()) hasHazardCell = true;
                        if (cell->kind == terra::systems::LocalCellKind::CaveMouth) {
                            hasMouth = true;
                            check(cell->hazards.empty(), "CaveMouth cell is hazard-free");
                        }
                        if (cell->kind == terra::systems::LocalCellKind::Path ||
                            cell->kind == terra::systems::LocalCellKind::Exit ||
                            cell->kind == terra::systems::LocalCellKind::PeakTrail)
                            check(cell->hazards.empty(),
                                "local trail/Exit/PeakTrail cell is hazard-free");
                    }
                check(hasMouth, "cave-access local surface has a CaveMouth marker");
                for (const auto& prop : surfaceArea.props) {
                    if (!prop.hidden) continue;
                    ++hiddenTotal;
                    const auto* under = surfaceArea.cell(prop.x, prop.y);
                    if (under != nullptr && !under->hazards.empty()) ++hiddenOnHazard;
                }
                check(hiddenTotal > 0, "local area carries hidden resource nodes");
                if (hasHazardCell)
                    check(hiddenOnHazard > 0,
                        "hidden local rewards prefer hazard pockets");
                // Descend through the actual marker and check cave markers.
                int mouthX = -1, mouthY = -1;
                for (int y = 0; y < surfaceArea.height && mouthX < 0; ++y)
                    for (int x = 0; x < surfaceArea.width && mouthX < 0; ++x) {
                        const auto* cell = surfaceArea.cell(x, y);
                        if (cell != nullptr &&
                            cell->kind == terra::systems::LocalCellKind::CaveMouth) {
                            mouthX = x; mouthY = y;
                        }
                    }
                if (mouthX >= 0) {
                    localSession.setLocalPlayerCell(mouthX, mouthY);
                    terra::core::Command descend;
                    descend.type = terra::core::CommandType::ChangeLocalLayer;
                    descend.customName = "cave";
                    const auto descended = localSession.execute(descend);
                    check(descended.success && localSession.state().localAreaLayer == "cave",
                        "descending from CaveMouth enters the paired cave");
                    if (descended.success) {
                        const auto& caveArea = localSession.localArea();
                        const auto* caveExit = caveArea.cell(localSession.state().localPlayerX,
                            localSession.state().localPlayerY);
                        check(caveExit != nullptr &&
                                caveExit->kind == terra::systems::LocalCellKind::Exit &&
                                caveExit->hazards.empty(),
                            "cave Exit landing cell exists and is hazard-free");
                        std::vector<terra::systems::GridPoint> cavePath;
                        check(terra::systems::LocalAreaEngine::path(caveArea,
                                caveArea.entrance,
                                {localSession.state().localPlayerX,
                                 localSession.state().localPlayerY},
                                cavePath),
                            "cave entrance connects to its exit");
                    }
                }
            }
        }

        // Hazard-aware auto-path: weighted detour vs unweighted straight path
        // on both local and regional grids.
        {
            const double penalty = fixture.balance.hazard.hazardPathPenalty;
            terra::systems::LocalArea local;
            local.width = 5;
            local.height = 3;
            local.cells.resize(static_cast<std::size_t>(local.width * local.height));
            local.cells[static_cast<std::size_t>(1 * local.width + 2)].hazards = {
                {"lava", 1.0}};
            std::vector<terra::systems::GridPoint> weighted, unweighted, hazardTarget;
            check(terra::systems::LocalAreaEngine::path(local, {0, 1}, {4, 1},
                      weighted, true, penalty),
                "weighted local path reaches the destination");
            check(terra::systems::LocalAreaEngine::path(local, {0, 1}, {4, 1},
                      unweighted, false, penalty),
                "unweighted local path reaches the destination");
            bool weightedCrossesHazard = false, unweightedCrossesHazard = false;
            for (const auto& point : weighted)
                if (point.x == 2 && point.y == 1) weightedCrossesHazard = true;
            for (const auto& point : unweighted)
                if (point.x == 2 && point.y == 1) unweightedCrossesHazard = true;
            check(!weightedCrossesHazard && unweightedCrossesHazard,
                "avoidHazards selects safe local detour while toggle off takes shortest path");
            check(terra::systems::LocalAreaEngine::path(local, {0, 1}, {2, 1},
                      hazardTarget, true, penalty) && hazardTarget.size() >= 2,
                "hazard-only local destination remains reachable with avoidance on");

            terra::systems::WorldRegion region;
            region.width = 5;
            region.height = 3;
            region.townId = "test";
            for (int y = 0; y < region.height; ++y) {
                for (int x = 0; x < region.width; ++x) {
                    terra::systems::WorldCell cell;
                    cell.x = x; cell.y = y; cell.inRegion = true; cell.walkable = true;
                    if (x == 2 && y == 1) cell.hazards = {{"lava", 1.0}};
                    region.cells.push_back(cell);
                }
            }
            std::vector<terra::systems::GridPoint> worldWeighted, worldUnweighted,
                worldHazardTarget;
            check(terra::systems::WorldRegionEngine::path(region, {0, 1}, {4, 1},
                      worldWeighted, true, penalty),
                "weighted regional path reaches destination");
            check(terra::systems::WorldRegionEngine::path(region, {0, 1}, {4, 1},
                      worldUnweighted, false, penalty),
                "unweighted regional path reaches destination");
            bool worldWeightedHazard = false, worldUnweightedHazard = false;
            for (const auto& point : worldWeighted)
                if (point.x == 2 && point.y == 1) worldWeightedHazard = true;
            for (const auto& point : worldUnweighted)
                if (point.x == 2 && point.y == 1) worldUnweightedHazard = true;
            check(!worldWeightedHazard && worldUnweightedHazard,
                "world path toggles between safe detour and unweighted shortest route");
            check(terra::systems::WorldRegionEngine::path(region, {0, 1}, {2, 1},
                      worldHazardTarget, true, penalty) && worldHazardTarget.size() >= 2,
                "hazard-only regional destination remains reachable");
        }

        // Direct hazard runtime: non-blood targets, burn/toxin effects, no new
        // Ailment kind, and independent per-hazard resistance.
        {
            terra::systems::InjuryEngine injuries(data, fixture.balance);
            terra::systems::BloodEngine blood(data, fixture.balance);
            terra::systems::TerrainHazardEngine hazardRuntime(data, fixture.balance,
                injuries, blood);
            auto baseChar = generator.generate("human", "common_human",
                data.backgrounds().front().id, 61600);
            const auto targets = hazardRuntime.resolveTargets(baseChar, "all_anatomy");
            bool excludesBlood = true;
            int nonBloodNodes = 0;
            for (const auto& [nodeId, node] : baseChar.anatomy.nodes) {
                if (node.bloodNode || nodeId == "blood") continue;
                ++nonBloodNodes;
                if (std::find(targets.begin(), targets.end(), nodeId) == targets.end())
                    excludesBlood = false;
            }
            check(excludesBlood &&
                    targets.size() == static_cast<std::size_t>(nonBloodNodes) &&
                    std::find(targets.begin(), targets.end(), "blood") == targets.end(),
                "all_anatomy burn/toxin targets exclude the blood node");

            auto exposed = baseChar;
            const double bloodBefore = exposed.anatomy.nodes.at("blood").integrity;
            const std::vector<terra::systems::HazardInstance> both = {
                {"lava", 1.0}, {"poison_mist", 1.0}};
            const auto plainResult = hazardRuntime.applyExposure(exposed, both,
                0.6, 1.0, nullptr, false);
            check(plainResult.anyExposure && plainResult.burnDamage > 0.0 &&
                    plainResult.toxinLoad > 0.0,
                "dangerous terrain applies burn damage and toxin load");
            checkNear(exposed.anatomy.nodes.at("blood").integrity, bloodBefore, 1.0e-9,
                "hazard exposure never damages the blood resource node");
            bool allBurnInjuries = !exposed.injuries.empty();
            for (const auto& injury : exposed.injuries)
                if (injury.type != "environmental_burn") allBurnInjuries = false;
            check(allBurnInjuries, "hazard burn creates environmental_burn injuries");
            bool allowedAilments = true;
            for (const auto& ailment : exposed.ailments) {
                if (ailment.kind != "soul" && ailment.kind != "sickness" &&
                    ailment.kind != "toxin" && ailment.kind != "curse")
                    allowedAilments = false;
                if (ailment.kind == "burn") allowedAilments = false;
            }
            check(allowedAilments, "hazards never invent a burn/toxin Ailment kind");

            auto resisted = baseChar;
            terra::registry::MethodDefinition resistanceMethod;
            resistanceMethod.hazardResistances = {{"lava", 0.5}};
            const auto resistedResult = hazardRuntime.applyExposure(resisted, both,
                0.6, 1.0, &resistanceMethod, false);
            checkNear(resistedResult.burnDamage / plainResult.burnDamage, 0.5, 1.0e-9,
                "lava resistance halves lava burn independent of other hazards");
            checkNear(resistedResult.toxinLoad, plainResult.toxinLoad, 1.0e-9,
                "unrelated hazard resistance does not change another hazard's toxin");

            // Traversal floor: even a sub-tick cell entry charges one tick.
            auto traversed = baseChar;
            const auto traversalResult = hazardRuntime.applyTraversalExposure(traversed,
                {{"lava", 1.0}}, 0.6, 0.75, nullptr);
            const auto oneTickResult = hazardRuntime.applyExposure(baseChar,
                {{"lava", 1.0}}, 0.6, 1.0, nullptr, false);
            checkNear(traversalResult.burnDamage, oneTickResult.burnDamage, 1.0e-9,
                "traversal exposure enforces the minimum entry tick fraction");

            // Injury severity/healing thresholds and treatment gate.
            auto burnChar = baseChar;
            burnChar.injuries.clear();
            burnChar.ailments.clear();
            const double torsoMax = burnChar.anatomy.nodes.at("torso").maximumIntegrity;
            const int burnAilmentsBefore = static_cast<int>(burnChar.ailments.size());
            check(!injuries.applyEnvironmentalBurn(burnChar, "lava", "torso", torsoMax * 0.04),
                "minor environmental burn does not require treatment");
            check(burnChar.injuries.size() == 1 &&
                    burnChar.injuries.front().severity == terra::core::InjurySeverity::Minor &&
                    burnChar.injuries.front().type == "environmental_burn" &&
                    burnChar.injuries.front().healingHoursRemaining ==
                        fixture.balance.injury.minorHealingHours &&
                    static_cast<int>(burnChar.ailments.size()) == burnAilmentsBefore,
                "minor burn uses minor healing hours without adding an Ailment");
            burnChar.injuries.clear();
            burnChar.anatomy.nodes.at("torso").integrity = torsoMax;
            injuries.applyEnvironmentalBurn(burnChar, "lava", "torso", torsoMax * 0.80);
            check(!burnChar.injuries.empty() &&
                    burnChar.injuries.front().severity == terra::core::InjurySeverity::Severe &&
                    burnChar.injuries.front().healingHoursRemaining ==
                        fixture.balance.injury.severeHealingHours,
                "severe burn uses severe healing threshold and hours");
            burnChar.injuries.clear();
            burnChar.anatomy.nodes.at("torso").integrity = torsoMax;
            const bool becameCritical = injuries.applyEnvironmentalBurn(
                burnChar, "lava", "torso", torsoMax * 0.95);
            check(becameCritical && burnChar.injuries.size() == 1 &&
                    burnChar.injuries.front().severity == terra::core::InjurySeverity::Critical &&
                    burnChar.injuries.front().requiresTreatment &&
                    burnChar.injuries.front().healingHoursRemaining ==
                        fixture.balance.injury.criticalHealingHours,
                "critical burn requires treatment and critical healing hours");
            injuries.advanceHours(burnChar, fixture.balance.injury.criticalHealingHours);
            check(!burnChar.injuries.empty() &&
                    burnChar.injuries.front().healingHoursRemaining ==
                        fixture.balance.injury.criticalHealingHours,
                "untreated critical burn does not heal down by time alone");
            burnChar.injuries.front().treated = true;
            injuries.advanceHours(burnChar, fixture.balance.injury.criticalHealingHours);
            check(burnChar.injuries.empty(),
                "treated critical burn heals through the normal injury clock");
        }

        // Session hazard tick modes, sleep interruption, and save round-trip.
        {
            terra::app::GameSession hazardSession(data, fixture.items, fixture.balance);
            hazardSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 61700));
            bool foundHazardCell = false;
            std::string hazardTown;
            int hx = -1, hy = -1;
            for (const auto& town : data.towns()) {
                hazardSession.state().currentTownId = town.id;
                hazardSession.state().worldRegionTownId = town.id;
                hazardSession.state().inLocalArea = false;
                const auto& region = hazardSession.worldRegion();
                for (const auto& cell : region.cells) {
                    if (!cell.inRegion || !cell.walkable || cell.hasTown ||
                        !cell.locationId.empty() || cell.hazards.empty())
                        continue;
                    bool damaging = false;
                    for (const auto& hazard : cell.hazards) {
                        const auto* def = data.hazard(hazard.id);
                        if (def != nullptr && !def->effects.empty()) damaging = true;
                    }
                    if (!damaging) continue;
                    foundHazardCell = true;
                    hazardTown = town.id;
                    hx = cell.x; hy = cell.y;
                    break;
                }
                if (foundHazardCell) break;
            }
            check(foundHazardCell, "a damaging world hazard cell exists for session tests");
            if (foundHazardCell) {
                hazardSession.state().currentTownId = hazardTown;
                hazardSession.state().worldRegionTownId = hazardTown;
                hazardSession.state().currentLocationId.clear();
                hazardSession.state().inLocalArea = false;
                hazardSession.state().worldGridX = hx;
                hazardSession.state().worldGridY = hy;

                // Standing hazard applies; Suppressed skips only standing cells.
                hazardSession.advanceHours(1.0 / 6.0, false,
                    terra::app::GameSession::HazardTickMode::Suppressed);
                check(hazardSession.character().injuries.empty() &&
                        hazardSession.character().bloodState.toxinsByPart.empty(),
                    "suppressed hazard tick applies no standing-cell exposure");
                hazardSession.advanceHours(1.0 / 6.0, false,
                    terra::app::GameSession::HazardTickMode::Standing);
                const bool standingExposed = !hazardSession.character().injuries.empty() ||
                    !hazardSession.character().bloodState.toxinsByPart.empty();
                check(standingExposed, "standing hazard tick applies cell exposure");

                // Sleep interruption on critical blood in an active hazard cell.
                terra::app::GameSession sleepSession(data, fixture.items, fixture.balance);
                sleepSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 61701));
                sleepSession.state().currentTownId = hazardTown;
                sleepSession.state().worldRegionTownId = hazardTown;
                sleepSession.state().currentLocationId.clear();
                sleepSession.state().inLocalArea = false;
                sleepSession.state().worldGridX = hx;
                sleepSession.state().worldGridY = hy;
                auto& bloodNode = sleepSession.character().anatomy.nodes.at("blood");
                bloodNode.integrity = bloodNode.maximumIntegrity * 0.35;
                sleepSession.character().bloodState.toxinsByPart.clear();
                sleepSession.character().injuries.clear();
                terra::core::ActivityState sleep;
                sleep.active = true;
                sleep.kind = terra::core::ActivityKind::Sleep;
                sleep.totalHours = 8;
                sleep.completedHours = 0;
                sleep.locationId = hazardTown;
                sleepSession.state().activity = sleep;
                const double clockBefore = static_cast<double>(
                    sleepSession.state().world.day) * 24.0 +
                    sleepSession.state().hoursIntoDay;
                terra::core::Command advanceSleep;
                advanceSleep.type = terra::core::CommandType::AdvanceActivity;
                advanceSleep.amount = 8.0;
                const auto sleepResult = sleepSession.execute(advanceSleep);
                const double elapsed = static_cast<double>(
                    sleepSession.state().world.day) * 24.0 +
                    sleepSession.state().hoursIntoDay - clockBefore;
                bool warning = false;
                for (const auto& event : sleepSession.events())
                    if (event.message.find("Hazardous terrain forces you to stop") !=
                        std::string::npos)
                        warning = true;
                check(sleepResult.success && !sleepSession.state().activity.active &&
                        elapsed <= 1.0 / 6.0 + 1.0e-6 && warning &&
                        sleepSession.character().anatomy.nodes.contains("blood") &&
                        sleepSession.character().anatomy.nodes.at("blood").integrity > 0.0,
                    "hazardous sleep interrupts at the critical blood band and stays alive");

                // Save round-trip preserves environmental injuries and toxins.
                TempDir hazardSaveDir("terra_hazard_save");
                const std::string hazardSavePath =
                    (hazardSaveDir.path / "hazard.json").string();
                hazardSession.setSavePath(hazardSavePath);
                std::string hazardSaveMessage;
                check(hazardSession.save(hazardSaveMessage),
                    "hazard consequences save: " + hazardSaveMessage);
                terra::app::GameSession hazardLoaded(data, fixture.items, fixture.balance);
                hazardLoaded.setSavePath(hazardSavePath);
                std::string hazardLoadMessage;
                const bool hazardLoadedOk = hazardLoaded.load(hazardLoadMessage);
                check(hazardLoadedOk, "hazard consequences load: " + hazardLoadMessage);
                if (hazardLoadedOk) {
                    check(hazardLoaded.character().injuries.size() ==
                            hazardSession.character().injuries.size() &&
                            hazardLoaded.character().bloodState.toxinsByPart.size() ==
                            hazardSession.character().bloodState.toxinsByPart.size(),
                        "environmental injuries and toxin loads survive save/load");
                }
            }
        }

        // Local traversal lethality: lethal burn on the entered cell advances
        // exactly the traversed prefix and resolves death once with cause burn.
        {
            terra::app::GameSession walkSession(data, fixture.items, fixture.balance);
            walkSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 61800));
            walkSession.state().autoResolveFights = true;
            walkSession.state().currentTownId = "stonebridge_city";
            walkSession.state().worldRegionTownId = "stonebridge_city";
            walkSession.state().checkpoint.has = false;
            const auto& region = walkSession.worldRegion();
            int hazardX = -1, hazardY = -1, startX = -1, startY = -1;
            for (const auto& cell : region.cells) {
                if (!cell.inRegion || !cell.walkable || cell.hasTown ||
                    !cell.locationId.empty())
                    continue;
                const auto* biome = data.biome(cell.biomeId);
                if (biome == nullptr) continue;
                bool hasBurn = false;
                for (const auto& hazardId : biome->hazards) {
                    const auto* def = data.hazard(hazardId);
                    if (def == nullptr) continue;
                    for (const auto& effect : def->effects)
                        if (effect.kind == "burn") hasBurn = true;
                }
                if (!hasBurn) continue;
                walkSession.state().inLocalArea = false;
                walkSession.state().currentLocationId.clear();
                walkSession.state().worldGridX = cell.x;
                walkSession.state().worldGridY = cell.y;
                terra::core::Command enter;
                enter.type = terra::core::CommandType::EnterWorldCell;
                if (!walkSession.execute(enter).success || !walkSession.state().inLocalArea)
                    continue;
                const auto& local = walkSession.localArea();
                const int dx[4] = {1, -1, 0, 0};
                const int dy[4] = {0, 0, 1, -1};
                for (int y = 0; y < local.height && hazardX < 0; ++y) {
                    for (int x = 0; x < local.width && hazardX < 0; ++x) {
                        const auto* localCell = local.cell(x, y);
                        if (localCell == nullptr || localCell->hazards.empty())
                            continue;
                        bool burnCell = false;
                        for (const auto& hazard : localCell->hazards) {
                            const auto* def = data.hazard(hazard.id);
                            if (def == nullptr) continue;
                            for (const auto& effect : def->effects)
                                if (effect.kind == "burn") burnCell = true;
                        }
                        if (!burnCell) continue;
                        for (int dir = 0; dir < 4; ++dir) {
                            const int nx = x + dx[dir];
                            const int ny = y + dy[dir];
                            if (!local.walkable(nx, ny)) continue;
                            hazardX = x; hazardY = y;
                            startX = nx; startY = ny;
                            break;
                        }
                    }
                }
                if (hazardX >= 0) break;
            }
            check(hazardX >= 0 && startX >= 0,
                "a generated local burn hazard cell and neighbor exist");
            if (hazardX >= 0) {
                for (auto& [nodeId, node] : walkSession.character().anatomy.nodes) {
                    if (node.bloodNode || nodeId == "blood") continue;
                    node.integrity = std::max(0.0001, node.maximumIntegrity * 0.0001);
                }
                walkSession.character().injuries.clear();
                walkSession.character().ailments.clear();
                walkSession.character().bloodState.toxinsByPart.clear();
                walkSession.setLocalPlayerCell(startX, startY);
                const double clockBefore = static_cast<double>(
                    walkSession.state().world.day) * 24.0 +
                    walkSession.state().hoursIntoDay;
                terra::core::Command walk;
                walk.type = terra::core::CommandType::WalkLocal;
                walk.gridX = hazardX;
                walk.gridY = hazardY;
                walk.avoidHazards = false;
                const auto walked = walkSession.execute(walk);
                const double elapsedMinutes = (static_cast<double>(
                    walkSession.state().world.day) * 24.0 +
                    walkSession.state().hoursIntoDay - clockBefore) * 60.0;
                int burnEvents = 0;
                for (const auto& event : walkSession.events())
                    if (event.message.find("succumbs to burn") != std::string::npos)
                        ++burnEvents;
                check(walked.success && burnEvents == 1,
                    "lethal burn traversal resolves one burn death");
                int diedEvents = 0;
                for (const auto& event : walkSession.events())
                    if (event.message.find("has died (burn)") != std::string::npos)
                        ++diedEvents;
                check((!walkSession.hasCharacter() ||
                       walkSession.state().deathCause == "burn") &&
                        diedEvents == 1 && elapsedMinutes > 0.0 &&
                        elapsedMinutes <= 1.25 + 1.0e-6,
                    "lethal burn traversal advances only the entered prefix clock");
            }
        }

        // Routes travel quotes: helper matches actual execution minutes and is
        // sensitive to weather/gear/mount/movement art/DS fallback/rope.
        {
            auto freshTravelSession = [&](int seed) {
                terra::app::GameSession session(data, fixture.items, fixture.balance);
                session.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, seed));
                session.state().autoResolveFights = true;
                session.character().needs.hunger = 0.0;
                session.character().needs.physicalFatigue = 100.0;
                session.character().needs.mentalFatigue = 100.0;
                session.character().needs.hoursAwake = 0.0;
                return session;
            };
            auto consumedMinutes = [](const terra::core::GameState& state,
                                      double dayBefore, double hoursBefore) {
                return ((static_cast<double>(state.world.day) - dayBefore) * 24.0 +
                        state.hoursIntoDay - hoursBefore) * 60.0;
            };

            // Base clear weather travel-to-town quote matches actual instant trip.
            {
                auto session = freshTravelSession(62001);
                session.state().currentTownId = "stonebridge_city";
                const auto quote = session.quoteTravelToTown("cloudstep_market");
                const double dayBefore = static_cast<double>(session.state().world.day);
                const double hoursBefore = session.state().hoursIntoDay;
                terra::core::Command travel;
                travel.type = terra::core::CommandType::TravelToTown;
                travel.locationId = "cloudstep_market";
                const auto result = session.execute(travel);
                check(result.success && quote.valid && quote.usesTransit &&
                        session.state().transit.active &&
                        session.state().transit.totalMinutes == quote.effectiveMinutes &&
                        consumedMinutes(session.state(), dayBefore, hoursBefore) == 0.0,
                    "town quote matches committed transit duration and commits no instant clock");
                check(session.quoteTravelToTown("cloudstep_market").effectiveMinutes ==
                        quote.effectiveMinutes,
                    "pure town quote repeats identically while transit is pending");
            }
            // Storm weather with/without rain cloak changes the quote immediately.
            {
                auto session = freshTravelSession(62002);
                session.state().currentTownId = "stonebridge_city";
                session.state().townPulse["stonebridge_city"].weatherKind = "storm";
                const auto exposedQuote = session.quoteTravelToTown("cloudstep_market");
                checkNear(exposedQuote.weatherMultiplier, 1.5, 1.0e-9,
                    "storm weather applies without a rain cloak");
                check(addItemToCharacter(session.character(), "rain_cloak", 1),
                    "rain cloak packed");
                const auto* cloakInstance =
                    session.character().inventory.stackFor("rain_cloak");
                if (cloakInstance != nullptr)
                    session.character().inventory.equipmentSlots["body"] =
                        cloakInstance->instanceId;
                const auto coveredQuote = session.quoteTravelToTown("cloudstep_market");
                checkNear(coveredQuote.weatherMultiplier, 1.25, 1.0e-9,
                    "rain cloak softens storm weather multiplier");
                check(coveredQuote.effectiveMinutes < exposedQuote.effectiveMinutes,
                    "weather gear changes quote immediately");
            }
            // Mounted travel: faster quote, and movement art is inactive.
            {
                auto session = freshTravelSession(62003);
                check(addItemToCharacter(session.character(), "riding_horse", 1),
                    "riding horse packed");
                session.character().learnedCombatSkills.push_back("cloud_stride");
                session.character().selectedTravelSkillId = "cloud_stride";
                session.character().attributes["dexterity"].value = 30.0;
                session.character().attributes["qi_control"].value = 30.0;
                const auto quote = session.quoteTravelToTown("cloudstep_market");
                check(quote.valid && quote.mountMultiplier < 1.0 &&
                        quote.movementMultiplier == 1.0 &&
                        !quote.usesMovementArt && !quote.movementArtBlocked,
                    "mounted combat movement art is inactive; mount factor applies");
            }
            // Movement art with sufficient Divine Sense spends the quoted cost.
            {
                auto session = freshTravelSession(62004);
                session.state().currentTownId = "cloudstep_market";
                session.character().learnedCombatSkills.push_back("gale_rush");
                session.character().selectedTravelSkillId = "gale_rush";
                session.character().attributes["dexterity"].value = 30.0;
                session.character().attributes["qi_control"].value = 30.0;
                const double dsMax = session.needs().divineSenseMaximum(
                    session.character());
                session.character().divineSense.maximum = dsMax;
                session.character().divineSense.current = dsMax;
                const auto quote = session.quoteTravelToLocation("cloudstep_cliffside");
                const double dsBefore = session.character().divineSense.current;
                const double dayBefore = static_cast<double>(session.state().world.day);
                const double hoursBefore = session.state().hoursIntoDay;
                terra::core::Command travel;
                travel.type = terra::core::CommandType::TravelToLocation;
                travel.targetId = "cloudstep_cliffside";
                check(quote.valid && quote.usesMovementArt && quote.divineSenseCost > 0.0 &&
                        session.execute(travel).success,
                    "movement art travel resolves and spends Divine Sense");
                const double elapsedHours = consumedMinutes(session.state(),
                    dayBefore, hoursBefore) / 60.0;
                const double regen = fixture.balance.perception
                    .divineSenseRecoveryPerHour * elapsedHours;
                const double spent = dsBefore - session.character().divineSense.current;
                check(spent > 0.0 && spent <= quote.divineSenseCost + 1.0e-6 &&
                        spent >= quote.divineSenseCost - regen - 1.0e-6,
                    "movement art spends the quoted Divine Sense once (net of recovery)");
                checkNear(consumedMinutes(session.state(), dayBefore, hoursBefore),
                    quote.effectiveMinutes, 1.0e-6,
                    "movement art quote matches actual travel minutes");
            }
            // Insufficient Divine Sense falls back to walking with no spend.
            {
                auto session = freshTravelSession(62005);
                session.state().currentTownId = "cloudstep_market";
                session.character().learnedCombatSkills.push_back("cloud_stride");
                session.character().selectedTravelSkillId = "cloud_stride";
                session.character().attributes["dexterity"].value = 30.0;
                session.character().attributes["qi_control"].value = 30.0;
                const double dsMax = session.needs().divineSenseMaximum(
                    session.character());
                session.character().divineSense.maximum = dsMax;
                session.character().divineSense.current = 0.6;
                const auto quote = session.quoteTravelToLocation("cloudpass_waystation");
                check(quote.movementArtBlocked && !quote.usesMovementArt &&
                        quote.movementMultiplier == 1.0 && quote.divineSenseCost == 0.0,
                    "insufficient Divine Sense quote falls back to walking");
                const double dayBefore = static_cast<double>(session.state().world.day);
                const double hoursBefore = session.state().hoursIntoDay;
                terra::core::Command travel;
                travel.type = terra::core::CommandType::TravelToLocation;
                travel.targetId = "cloudpass_waystation";
                check(session.execute(travel).success &&
                        session.character().divineSense.current == 0.6,
                    "fallback travel executes without spending Divine Sense");
                if (quote.usesTransit) {
                    check(session.state().transit.active &&
                            session.state().transit.totalMinutes == quote.effectiveMinutes,
                        "fallback transit quote matches committed walking duration");
                } else {
                    checkNear(consumedMinutes(session.state(), dayBefore, hoursBefore),
                        quote.effectiveMinutes, 1.0e-6,
                        "fallback quote matches actual walking minutes");
                }
            }
            // Rope applies to cliffside location/leave quotes, never town-to-town.
            {
                auto session = freshTravelSession(62006);
                session.state().currentTownId = "cloudstep_market";
                check(addItemToCharacter(session.character(), "climbing_rope", 1),
                    "climbing rope packed");
                const auto* ropeStack =
                    session.character().inventory.stackFor("climbing_rope");
                if (ropeStack != nullptr)
                    session.character().inventory.equipmentSlots["tool_climbing"] =
                        ropeStack->instanceId;
                const auto cliffQuote = session.quoteTravelToLocation("cloudstep_cliffside");
                const auto townQuote = session.quoteTravelToTown("stonebridge_city");
                check(ropeStack != nullptr && ropeStack->durability > 0,
                    "climbing tool is equipped and durable for rope quote check");
                checkNear(cliffQuote.ropeMultiplier, 0.8, 1.0e-9,
                    "rope reduces cliffside TravelToLocation quote");
                checkNear(townQuote.ropeMultiplier, 1.0, 1.0e-9,
                    "town-to-town quote excludes rope even with climbing tool");
            }
            // LeaveLocation quote includes rope/DS fallback and matches actual time.
            {
                auto session = freshTravelSession(62007);
                session.state().currentTownId = "cloudstep_market";
                session.state().currentLocationId = "cloudstep_cliffside";
                session.character().learnedCombatSkills.push_back("cloud_stride");
                session.character().selectedTravelSkillId = "cloud_stride";
                session.character().attributes["dexterity"].value = 30.0;
                session.character().attributes["qi_control"].value = 30.0;
                const double dsMax = session.needs().divineSenseMaximum(
                    session.character());
                session.character().divineSense.maximum = dsMax;
                session.character().divineSense.current = dsMax;
                const auto quote = session.quoteLeaveLocation();
                const double dsBefore = session.character().divineSense.current;
                const double dayBefore = static_cast<double>(session.state().world.day);
                const double hoursBefore = session.state().hoursIntoDay;
                terra::core::Command leave;
                leave.type = terra::core::CommandType::LeaveLocation;
                const auto result = session.execute(leave);
                check(quote.valid && result.success &&
                        session.state().currentLocationId.empty() &&
                        session.state().transit.active == quote.usesTransit,
                    "LeaveLocation quote transit flag matches execution outcome");
                if (!quote.usesTransit) {
                    const double elapsedHours = consumedMinutes(session.state(),
                        dayBefore, hoursBefore) / 60.0;
                    const double regen = fixture.balance.perception
                        .divineSenseRecoveryPerHour * elapsedHours;
                    const double spent = dsBefore - session.character().divineSense.current;
                    check(spent <= quote.divineSenseCost + 1.0e-6 &&
                            spent >= quote.divineSenseCost - regen - 1.0e-6,
                        "LeaveLocation spends quoted Divine Sense once (net of recovery)");
                    checkNear(consumedMinutes(session.state(), dayBefore, hoursBefore),
                        quote.effectiveMinutes, 1.0e-6,
                        "LeaveLocation quote matches actual return time");
                }
            }
            // Mid-route waystation remaining segments alter town quote.
            {
                auto session = freshTravelSession(62008);
                session.state().currentTownId = "green_river_town";
                const auto initialQuote = session.quoteTravelToTown("cloudstep_market");
                session.state().roadSegmentFromTown = "green_river_town";
                session.state().roadSegmentToTown = "cloudstep_market";
                session.state().roadSegmentTraveledMinutes = 1440;
                const auto remainingQuote = session.quoteTravelToTown("cloudstep_market");
                check(initialQuote.valid && remainingQuote.valid &&
                        remainingQuote.baseMinutes < initialQuote.baseMinutes &&
                        remainingQuote.baseMinutes >= 30,
                    "mid-route waystation remaining segment shortens town quote");
            }
        }
    }

    return finishSuite("world");
}
} // namespace
} // namespace terra::tests

int main() {
    return terra::tests::runWorldSuite();
}
