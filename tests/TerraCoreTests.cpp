#include "TestHarness.h"

namespace terra::tests {
namespace {
int runCoreSuite() {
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

    check(data.grades().size() == 5, "five grades are loaded");
    check(data.grades().front().id == "D", "grade order starts at D");
    check(data.grades().back().id == "S", "grade order ends at S");
    check(data.gradeRank("C") == 1, "C grade rank is 1");
    check(data.anatomyNodes().size() >= 10, "expanded anatomy registry");

    {
        // Physical-town layer: every town has a complete, consistent grid and
        // every building sits on it with a reachable door.
        check(!data.townInteriors().empty(), "town interior templates are loaded");
        for (const auto& town : data.towns()) {
            const std::string label = town.id;
            check(!town.mapCells.empty(), "town has a map: " + label);
            check(static_cast<int>(town.mapCells.size()) == town.mapWidth * town.mapHeight,
                "town map is complete: " + label);
            std::set<std::pair<int, int>> seen;
            for (const auto& cell : town.mapCells) {
                check(cell.gridX >= 0 && cell.gridY >= 0 && cell.gridX < town.mapWidth &&
                        cell.gridY < town.mapHeight, "town cell in bounds: " + label);
                check(seen.insert({cell.gridX, cell.gridY}).second,
                    "town cell is unique: " + label);
            }
            for (const auto& building : town.buildings) {
                check(!building.doors.empty(), "building has doors: " + building.id);
                check(!building.interiorId.empty() &&
                        data.interior(building.interiorId) != nullptr,
                    "building interior exists: " + building.id);
                int approachX = -1;
                int approachY = -1;
                check(terra::systems::TownMapEngine::doorApproach(town, building,
                        approachX, approachY),
                    "building has street access: " + building.id);
            }
            // Gates: 2..4, on the boundary, and connected through the plaza.
            std::vector<terra::systems::GridPoint> gates;
            bool hasPlaza = false;
            bool hasDirt = false;
            for (const auto& cell : town.mapCells) {
                if (cell.kind == "gate") gates.push_back({cell.gridX, cell.gridY});
                if (cell.kind == "plaza") hasPlaza = true;
                if (cell.kind == "dirt") hasDirt = true;
                check(cell.kind == "street" || cell.kind == "plaza" ||
                          cell.kind == "gate" || cell.kind == "garden" ||
                          cell.kind == "dirt" || cell.kind == "water" ||
                          cell.kind == "building",
                      "town cell kind is known: " + label);
            }
            check(gates.size() >= 2 && gates.size() <= 4,
                "town has 2-4 gates: " + label);
            check(hasPlaza, "town has a plaza: " + label);
            check(hasDirt, "town filler includes dirt: " + label);
            for (const auto& gate : gates)
                check(gate.x == 0 || gate.y == 0 || gate.x == town.mapWidth - 1 ||
                          gate.y == town.mapHeight - 1,
                      "town gate is on the boundary: " + label);
            const auto spawnCell = terra::systems::TownMapEngine::townSpawnCell(town);
            check(terra::systems::TownMapEngine::walkable(town, spawnCell.x,
                                                          spawnCell.y),
                "town spawn cell is walkable: " + label);
            // Canonical door approach is orthogonal, never a diagonal corner.
            for (const auto& building : town.buildings) {
                int approachX = -1;
                int approachY = -1;
                check(terra::systems::TownMapEngine::doorApproach(town, building,
                        approachX, approachY),
                    "building has street access: " + building.id);
                const bool diagonal =
                    (approachX == building.gridX - 1 ||
                     approachX == building.gridX + building.width) &&
                    (approachY == building.gridY - 1 ||
                     approachY == building.gridY + building.height);
                check(!diagonal, "door approach is not a diagonal corner: " +
                                     building.id);
            }
            const int across = gates.size() >= 2
                ? terra::systems::TownMapEngine::walkingMinutes(
                      town, gates.front().x, gates.front().y, gates.back().x,
                      gates.back().y)
                : -1;
            check(across >= 0, "town gate to gate is walkable: " + label);
            std::vector<terra::systems::GridPoint> route;
            check(gates.size() >= 2 &&
                    terra::systems::TownMapEngine::walkingPath(
                        town, gates.front().x, gates.front().y, gates.back().x,
                        gates.back().y, route),
                "town route exists: " + label);
            check(route.size() >= 2 && route.front() == gates.front() &&
                    route.back() == gates.back(),
                "town route spans gate to gate: " + label);
            bool chainValid = true;
            bool chainWalkable = true;
            for (std::size_t i = 1; i < route.size(); ++i) {
                const int dx = std::abs(route[i].x - route[i - 1].x);
                const int dy = std::abs(route[i].y - route[i - 1].y);
                if (dx + dy != 1) chainValid = false;
                if (!terra::systems::TownMapEngine::walkable(town, route[i].x,
                        route[i].y)) chainWalkable = false;
            }
            check(chainValid, "town route steps are adjacent: " + label);
            check(chainWalkable, "town route stays on open ground: " + label);
            check(static_cast<int>(route.size()) - 1 == across,
                "route length matches walking minutes: " + label);
            // Generated layout is deterministic and needs no legacy fallback.
            {
                std::string profile;
                check(terra::systems::TownLayoutEngine::fillerProfileFor(
                          town, data.biomes(), profile),
                      "town filler profile resolves: " + label);
                terra::systems::TownLayoutContext context{
                    data.towns(), data.biomes(), data.townTier(town.tierId), profile};
                auto copyA = town;
                auto copyB = town;
                const auto resultA =
                    terra::systems::TownLayoutEngine::generate(copyA, context);
                const auto resultB =
                    terra::systems::TownLayoutEngine::generate(copyB, context);
                check(!resultA.usedFallback && !resultB.usedFallback,
                      "town layout generated without fallback: " + label);
                bool same = copyA.mapWidth == copyB.mapWidth &&
                    copyA.mapHeight == copyB.mapHeight &&
                    copyA.mapCells.size() == copyB.mapCells.size();
                if (same) {
                    for (std::size_t i = 0; i < copyA.mapCells.size() && same; ++i)
                        same = copyA.mapCells[i].kind == copyB.mapCells[i].kind &&
                            copyA.mapCells[i].buildingId ==
                                copyB.mapCells[i].buildingId;
                    for (std::size_t i = 0; i < copyA.buildings.size() && same; ++i)
                        same = copyA.buildings[i].gridX == copyB.buildings[i].gridX &&
                            copyA.buildings[i].gridY == copyB.buildings[i].gridY &&
                            copyA.buildings[i].width == copyB.buildings[i].width &&
                            copyA.buildings[i].height == copyB.buildings[i].height;
                }
                check(same, "town layout is deterministic: " + label);
            }
            // Wider spacing: at least two empty cells between footprints,
            // seven-plus residences, larger ladder maps.
            {
                int minGap = 99;
                for (std::size_t i = 0; i < town.buildings.size(); ++i) {
                    for (std::size_t j = i + 1; j < town.buildings.size(); ++j) {
                        const auto& a = town.buildings[i];
                        const auto& b = town.buildings[j];
                        minGap = std::min(minGap,
                            terra::systems::rectCellGap(
                                {a.gridX, a.gridY, a.width, a.height},
                                {b.gridX, b.gridY, b.width, b.height}));
                    }
                }
                check(minGap >= 2,
                      "town buildings keep a one-cell alley: " + label);
                int residences = 0;
                for (const auto& building : town.buildings)
                    if (building.serviceType == "residence") ++residences;
                check(residences >= 7, "town has at least seven residences: " + label);
                check(town.mapWidth >= 24 && town.mapHeight >= 17,
                      "town map uses the larger ladder: " + label);
            }
            // ASCII layout dump for visual review (ctest log).
            {
                std::printf("\n=== %s %dx%d ===\n", town.id.c_str(),
                            town.mapWidth, town.mapHeight);
                for (int y = 0; y < town.mapHeight; ++y) {
                    std::string row;
                    row.reserve(static_cast<std::size_t>(town.mapWidth));
                    for (int x = 0; x < town.mapWidth; ++x) {
                        const auto* cell =
                            terra::systems::TownMapEngine::cellAt(town, x, y);
                        char ch = '?';
                        if (cell != nullptr) {
                            if (cell->kind == "building") ch = '#';
                            else if (cell->kind == "plaza") ch = 'P';
                            else if (cell->kind == "gate") ch = 'G';
                            else if (cell->kind == "garden") ch = 'g';
                            else if (cell->kind == "dirt") ch = 'd';
                            else if (cell->kind == "water") ch = 'w';
                            else ch = '.';
                        }
                        row.push_back(ch);
                    }
                    std::printf("%s\n", row.c_str());
                }
            }
        }

        // PlacePopulation: slots are walkable, reachable, deterministic, and
        // honor the preferred door anchor without sitting on the player.
        {
            const auto& town = data.towns().front();
            const auto anchors =
                terra::systems::TownLayoutEngine::buildNpcAnchors(town);
            check(!anchors.empty(), "town NPC anchors are emitted");
            terra::systems::LayoutGrid grid(town.mapWidth, town.mapHeight);
            for (const auto& cell : town.mapCells) {
                std::uint16_t mask = 0;
                if (cell.kind == "building")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Building);
                else if (cell.kind == "water")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Water);
                else if (cell.kind == "plaza")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Plaza);
                else if (cell.kind == "gate")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Gate) |
                        terra::systems::layoutFlag(terra::systems::LayoutFlag::Road);
                else if (cell.kind == "garden")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Garden);
                else if (cell.kind == "dirt")
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Dirt);
                else
                    mask = terra::systems::layoutFlag(terra::systems::LayoutFlag::Road);
                grid.addFlags(cell.gridX, cell.gridY, mask);
            }
            const auto spawn =
                terra::systems::TownMapEngine::townSpawnCell(town);
            const std::vector<std::string> npcIds{"a_npc", "b_npc", "c_npc",
                                                  "d_npc", "e_npc", "f_npc", "g_npc"};
            const std::string preferredDoor = "door:" + town.buildings.front().id;
            const auto preferred = [&preferredDoor](const std::string& npcId) {
                return npcId == "a_npc" ? preferredDoor : std::string{};
            };
            const auto slots = terra::systems::bindNpcSlots(
                grid, anchors, npcIds, town.id, spawn, preferred);
            const auto slotsAgain = terra::systems::bindNpcSlots(
                grid, anchors, npcIds, town.id, spawn, preferred);
            check(slots.size() == npcIds.size(), "every NPC gets a slot");
            bool slotsOk = slots.size() == slotsAgain.size();
            for (std::size_t i = 0; slotsOk && i < slots.size(); ++i) {
                slotsOk = grid.walkable(slots[i].cell.x, slots[i].cell.y) &&
                    !(slots[i].cell.x == spawn.x && slots[i].cell.y == spawn.y) &&
                    slots[i].cell == slotsAgain[i].cell;
            }
            check(slotsOk, "NPC slots are walkable, off the player, deterministic");
            bool preferredOk = false;
            for (const auto& slot : slots)
                if (slot.npcId == "a_npc") preferredOk = slot.anchorId == preferredDoor;
            check(preferredOk, "preferred NPC anchor is honored");
        }

        // Background populace rosters: deterministic, unique names, real
        // homes/workplaces.
        {
            checkNear(fixture.balance.townSpace.minutesPerCell, 0.5, 1.0e-9,
                "town walking is half a minute per cell");
            for (const auto& town : data.towns()) {
                const auto roster = terra::systems::PopulaceEngine::generateForTown(
                    town, data.populace(), &data);
                check(!roster.empty(), "town populace roster generated: " + town.id);
                std::set<std::string> ids;
                std::set<std::string> names;
                for (const auto& npcDef : town.npcs) names.insert(npcDef.name);
                bool ok = true;
                for (const auto& bg : roster) {
                    if (!ids.insert(bg.id).second || !names.insert(bg.name).second)
                        ok = false;
                    if (!bg.homeId.empty()) {
                        bool homeIsResidence = false;
                        for (const auto& building : town.buildings)
                            if (building.id == bg.homeId &&
                                building.serviceType == "residence")
                                homeIsResidence = true;
                        if (!homeIsResidence) ok = false;
                    }
                    if (bg.workplaceKind == "building") {
                        bool workplaceExists = false;
                        for (const auto& building : town.buildings)
                            if (building.id == bg.workplaceId) workplaceExists = true;
                        if (!workplaceExists) ok = false;
                    }
                }
                check(ok, "populace ids/names unique and homes valid: " + town.id);
            }
            const auto& green = data.towns().front();
            const auto first =
                terra::systems::PopulaceEngine::generateForTown(green, data.populace(),
                                                                &data);
            const auto second =
                terra::systems::PopulaceEngine::generateForTown(green, data.populace(),
                                                                &data);
            bool deterministic = first.size() == second.size();
            for (std::size_t i = 0; deterministic && i < first.size(); ++i)
                deterministic = first[i].id == second[i].id &&
                    first[i].name == second[i].name &&
                    first[i].homeId == second[i].homeId &&
                    first[i].workplaceId == second[i].workplaceId;
            check(deterministic, "populace roster is deterministic");
        }

        terra::systems::TownWalkController walk;
        walk.start({{0, 0}, {1, 0}, {2, 0}});
        check(walk.active() && walk.remainingCells() == 2.0,
            "walk controller starts with two cells remaining");
        walk.advance(0.5, 1.0);
        check(walk.state().committed == terra::systems::GridPoint{0, 0},
            "walk controller keeps the start cell until a cell-time is spent");
        checkNear(walk.state().stepProgress, 0.5, 1.0e-6,
            "walk controller tracks fractional progress");
        walk.advance(1.0, 1.0);
        check(walk.state().committed == terra::systems::GridPoint{1, 0},
            "walk controller commits a whole cell");
        checkNear(walk.state().stepProgress, 0.5, 1.0e-6,
            "walk controller carries leftover time into the next segment");
        walk.advance(0.5, 1.0);
        check(!walk.active() && walk.consumeArrival(),
            "walk controller arrives exactly once");
        check(!walk.consumeArrival(), "walk arrival flag is one-shot");
        checkNear(walk.remainingCells(), 0.0, 1.0e-6,
            "walk controller reports no remaining cells after arrival");

        terra::systems::TownWalkController cancelled;
        cancelled.start({{4, 4}, {4, 5}, {4, 6}});
        cancelled.advance(1.0, 1.0);
        cancelled.cancel();
        check(!cancelled.active() && cancelled.remainingCells() == 0.0,
            "cancelling a walk stops it cleanly");

        // Projection round trips are the contract both map views rely on.
        for (const auto mode : {terra::ui::TownViewMode::Flat,
                 terra::ui::TownViewMode::Isometric}) {
            terra::ui::TownProjection projection;
            projection.mode = mode;
            bool roundTrip = true;
            for (int y = 0; y < 6; ++y) {
                for (int x = 0; x < 7; ++x) {
                    int cx = -1;
                    int cy = -1;
                    const auto center = projection.cellCenterScreen(x, y);
                    projection.screenToCell(center, cx, cy);
                    if (cx != x || cy != y) roundTrip = false;
                }
            }
            check(roundTrip, mode == terra::ui::TownViewMode::Flat
                    ? "flat projection round trips"
                    : "isometric projection round trips");
        }
        terra::ui::TownProjection iso;
        iso.mode = terra::ui::TownViewMode::Isometric;
        terra::ui::TownPoint diamond[4];
        iso.cellQuadScreen(3, 2, diamond);
        check(terra::ui::TownProjection::pointInQuad(
                iso.cellCenterScreen(3, 2), diamond),
            "isometric hit test accepts the cell centre");
        check(!terra::ui::TownProjection::pointInQuad(
                iso.cellCenterScreen(5, 5), diamond),
            "isometric hit test rejects a distant cell");
    }

    {
        // Autonomous society: bounded knowledge, decay, and persisted plans.
        terra::core::Npc npc;
        npc.persistentId = "fact_npc";
        const int cap = fixture.balance.society.maxKnownFactsPerNpc;
        for (int i = 0; i < cap + 5; ++i)
            terra::systems::InformationEngine::learn(npc,
                terra::systems::InformationEngine::makeFact("fact_" + std::to_string(i),
                    "player", "rumor " + std::to_string(i), i, 0), cap);
        check(static_cast<int>(npc.knownFacts.size()) == cap, "known facts are bounded");
        const std::size_t before = npc.knownFacts.size();
        terra::systems::InformationEngine::learn(npc,
            terra::systems::InformationEngine::makeFact("fact_9", "player", "rumor", 9, 0), cap);
        check(npc.knownFacts.size() == before, "re-learning a fact does not duplicate it");
        terra::systems::InformationEngine::decay(npc, 0.5, 0.9);
        check(npc.knownFacts.size() < before, "facts decay and prune");

        terra::core::Npc planner;
        planner.persistentId = "planner";
        planner.drive = "ambition";
        const auto plan = terra::systems::NpcMindEngine::buildPlan(planner, "work", 5, 20,
            fixture.balance.society.maxPlanSteps);
        check(!plan.steps.empty() &&
                static_cast<int>(plan.steps.size()) <=
                    fixture.balance.society.maxPlanSteps,
            "plan steps are bounded");
        check(plan.steps.front().action == "work", "plan starts with its intent");
        check(plan.steps.front().dueDay == 5 && plan.steps.front().dueHour == 20,
            "plan records when each step is due");

        terra::core::SocialProfile profile;
        terra::systems::SocietyEngine::recordRelationshipEvent(profile, "npc_b",
            "friend", "talked");
        check(profile.relationships.size() == 1 &&
                profile.relationships.front().otherCharacterId == "npc_b",
            "relationship events are recorded");
    }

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

    // Phase A foundations: life-stage boundaries and discovery thresholds are
    // data-driven, and generated distributions stay within sane seeded bounds.
    check(fixture.balance.character.cultivationStartAge == 6 &&
            fixture.balance.character.workStartAge == 12 &&
            fixture.balance.character.marriageAge == 16 &&
            fixture.balance.character.adultAge == 18 &&
            fixture.balance.character.elderAge == 60,
        "life-stage boundaries loaded from balance data");
    check(std::abs(fixture.balance.perception.discoverBroadClueRatio - 0.80) < 1.0e-9 &&
            std::abs(fixture.balance.perception.discoverAlertRatio - 0.30) < 1.0e-9,
        "discovery broad-clue and alert ratios loaded");
    {
        std::map<std::size_t, int> leaningCounts;
        std::map<std::string, int> gradeCounts;
        constexpr int samples = 4000;
        for (int i = 0; i < samples; ++i) {
            const auto sample = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20000 + i);
            leaningCounts[sample.spiritualRoot.elementalLeanings.size()]++;
            gradeCounts[sample.spiritualRoot.grade]++;
            check(sample.spiritualRoot.currentValue >= 0.0 &&
                    sample.spiritualRoot.currentValue <= 10.0,
                "generated root values stay in range");
            if (i > 0) break; // range check above runs on the seeded stream below
        }
        // Full seeded sweep for distribution bounds (deterministic seeds).
        leaningCounts.clear();
        gradeCounts.clear();
        for (int i = 0; i < samples; ++i) {
            const auto sample = generator.generate("human", "common_human",
                data.backgrounds().front().id, 20000 + i);
            leaningCounts[sample.spiritualRoot.elementalLeanings.size()]++;
            gradeCounts[sample.spiritualRoot.grade]++;
        }
        check(leaningCounts[0] > samples / 20 && leaningCounts[1] > samples / 20 &&
                leaningCounts[2] > samples / 100 && leaningCounts[3] >= 1,
            "root leaning distribution covers neutral through three leanings");
        check(leaningCounts[3] < leaningCounts[1],
            "three-leaning roots are rarer than single-leaning roots");
        check(gradeCounts["S"] >= 1 && gradeCounts["S"] < samples / 10 &&
                gradeCounts["D"] > gradeCounts["S"],
            "root grade distribution keeps S rare and D dominant over S");
    }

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
        for (auto& [nodeId, node] : trainee.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
        const double torsoStrBefore = trainee.anatomy.nodes["torso"].strengthOutput;
        const double torsoHtBefore = trainee.anatomy.nodes["torso"].healthTraining;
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
        check(trainee.anatomy.nodes["torso"].strengthOutput > torsoStrBefore &&
                  trainee.anatomy.nodes["torso"].strengthOutput -
                          torsoStrBefore >
                      trainee.anatomy.nodes["left_leg"].strengthOutput - 1.0,
            "training awards Strength XP to torso-dominant parts");
        check(trainee.anatomy.nodes["torso"].healthTraining > torsoHtBefore,
            "training awards Physical Stamina XP as health training");
        const double traineeTorsoGainPerHour =
            (trainee.anatomy.nodes["torso"].strengthOutput - torsoStrBefore) / 2.0;

        auto gifted = trainee;
        for (auto& [nodeId, node] : gifted.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
        gifted.attributes["strength"].experience = 19.5;
        gifted.attributes["strength"].potentialGrade = "S";
        const auto levelUp = progression.trainTechnique(gifted, "push_ups", 1.0);
        check(levelUp.success, "training a potential-grade attribute succeeds");
        check(gifted.anatomy.nodes["torso"].strengthOutput - 1.0 >
                  traineeTorsoGainPerHour,
            "S-grade potential multiplies training XP to parts");
        double giftedMean = 0.0;
        int giftedCount = 0;
        for (const auto& [nodeId, node] : gifted.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode && !node.secondary && node.healthPool) {
                giftedMean += node.strengthOutput;
                ++giftedCount;
            }
        }
        checkNear(terra::core::effectiveAttributeValue(gifted, "strength"),
            giftedMean / static_cast<double>(giftedCount), 1.0e-9,
            "trained part outputs feed the effective attribute value");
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
        for (auto& [nodeId, node] : fighter.anatomy.nodes) {
            (void)nodeId;
            if (!node.soulNode) {
                node.strengthOutput = 1.0;
                node.dexterityOutput = 1.0;
                node.healthTraining = 0.0;
            }
        }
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
        check(fighter.anatomy.nodes["torso"].strengthOutput > 1.0,
            "capped combat XP awards Strength to parts");
        check(fighter.anatomy.nodes["torso"].healthTraining > 0.0,
            "capped combat XP applies each attribute's own rate");
        check(cappedAwards >= 2, "combat feedback reports cap-limited awards");
        progression.beginCombatEncounter();
        checkNear(progression.creditedCombatHours("strength"), 0.0, 1.0e-9,
            "a new encounter resets combat XP caps");
    }

    // Technique mastery raises effective stats and evolves rank at max level.
    {
        auto pupil = generator.generate("human", "common_human", data.backgrounds().front().id, 0);
        terra::systems::TechniqueProgressionEngine techniques(data, fixture.items, fixture.balance);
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
        fire.learningSpeed = 1.0;
        fire.comprehension = 1.0;
        fire.currentValue = 1.0;
        fire.experience = 19.5;
        affinityCharacter.spiritualRoot.neutral = true;
        affinityCharacter.spiritualRoot.elementalLeanings.clear();
        affinityCharacter.attributes["insight"].value = 0.0;
        terra::systems::AffinityProgressionEngine affinities(data, fixture.balance);
        const auto projection = affinities.estimateStudy(affinityCharacter, "fire", 1.0);
        check(projection.success, "affinity study projection succeeds");
        const auto study = affinities.study(affinityCharacter, "fire", 1.0);
        check(study.success, "affinity study succeeds");
        checkNear(fire.currentValue, 2.0, 1.0e-9, "affinity study raises numeric value at the threshold");
        checkNear(fire.experience, 0.5, 1.0e-9, "affinity study rolls over remaining XP");

        auto fast = affinityCharacter;
        fast.affinities["fire"].grade = "S";
        fast.affinities["fire"].learningSpeed = 4.0;
        fast.affinities["fire"].comprehension = 1.0;
        fast.affinities["fire"].currentValue = 1.0;
        fast.affinities["fire"].experience = 0.0;
        affinities.study(fast, "fire", 1.0);
        checkNear(fast.affinities["fire"].experience, 4.0, 1.0e-9,
            "higher affinity grade multiplies study XP");

        auto fighter = affinityCharacter;
        fighter.affinities["fire"].grade = "C";
        fighter.affinities["fire"].comprehension = 1.0;
        fighter.affinities["fire"].learningSpeed = 1.0;
        fighter.affinities["fire"].currentValue = 0.0;
        fighter.affinities["fire"].experience = 0.0;
        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        progression.beginCombatEncounter();
        progression.awardCombatTechnique(fighter, "flame_palm");
        checkNear(fighter.affinities["fire"].experience, 1.0, 1.0e-9,
            "successful elemental combat use awards affinity XP");

        terra::systems::TechniqueProgressionEngine techniques(data, fixture.items, fixture.balance);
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

    // Learning formulas: Insight scaling, grade ceilings, method XP, passive growth.
        auto learner = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7301);
        learner.attributes["insight"].value = 30.0;
        check(terra::systems::learningInsightFactor(fixture.balance, learner) > 1.5,
            "insight above the threshold accelerates learning");
        learner.attributes["insight"].value = 5.0;
        checkNear(terra::systems::learningInsightFactor(fixture.balance, learner), 1.0,
            1.0e-9, "insight at or below the threshold keeps the baseline factor");

        terra::systems::AttributeProgressionEngine progression(data, fixture.balance);
        learner.attributes["strength"].value = 4.0;
        learner.attributes["strength"].experience = 0.0;
        learner.attributes["strength"].potentialGrade = "C";
        for (auto& [nodeId, node] : learner.anatomy.nodes)
            if (!node.soulNode) node.strengthOutput = 4.0;
        checkNear(progression.usualMaximum(learner, "strength"), 5.0, 1.0e-9,
            "usual maximum is the grade ceiling times the human baseline");
        const std::unordered_map<std::string, double> rates{{"strength", 200.0}};
        progression.trainRates(learner, rates, 1.0);
        check(terra::core::effectiveAttributeValue(learner, "strength") > 4.0,
            "beyond-ceiling training still advances part outputs");

        terra::core::CultivationMethodState methodState;
        methodState.id = "azure_breath";
        methodState.name = "Azure Breath Method";
        methodState.masteryRank = 1;
        methodState.talentMultiplier = 1.0;
        methodState.activelyCultivated = true;
        learner.cultivation.methods.push_back(methodState);
        terra::systems::CultivationEngine cultivation(data, fixture.balance);
        cultivation.awardMethodExperience(learner,
            fixture.balance.cultivation.methodRankInitiateXp);
        check(learner.cultivation.methods.front().masteryRank == 2,
            "method XP raises mastery to Initiate at the threshold");
        cultivation.awardMethodExperience(learner,
            fixture.balance.cultivation.methodRankMasterXp);
        check(learner.cultivation.methods.front().masteryRank == 3,
            "method XP raises mastery to Master at the threshold");
        learner.cultivation.methods.front().activelyCultivated = false;
        cultivation.awardMethodExperience(learner, 1000.0);
        check(learner.cultivation.methods.front().masteryRank == 3,
            "method mastery is permanent while dormant");

        const double maxBefore = learner.cultivation.maximumQi;
        learner.needs.hunger = 0.0;
        learner.needs.physicalFatigue = 100.0;
        learner.needs.mentalFatigue = 100.0;
        const double gained = cultivation.passiveTick(learner, 24.0, 1.0);
        check(gained > 0.0 && learner.cultivation.maximumQi > maxBefore,
            "passive tick grows maximum Qi over a day");
        learner.needs.hunger = 90.0;
        const double starvedGain = cultivation.passiveTick(learner, 24.0, 1.0);
        checkNear(starvedGain, 0.0, 1.0e-12,
            "severe hunger blocks passive cultivation");


    {
        // Method learning: requirements, compatibility, flaws, manuals, favor.
        auto scholar = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7302);
        std::string learnMessage;
        const auto* azureBreath = data.method("azure_breath");
        check(azureBreath != nullptr &&
                cultivation.learnMethod(scholar, *azureBreath, "Common", learnMessage),
            "manual method learning succeeds: " + learnMessage);
        check(std::any_of(scholar.cultivation.methods.begin(),
                scholar.cultivation.methods.end(),
                [](const terra::core::CultivationMethodState& method) {
                    return method.id == "azure_breath" && method.masteryRank >= 1;
                }),
            "learned method is stored with mastery progress");
        const auto* worldRoot = data.method("world_root");
        scholar.spiritualRoot.grade = "D";
        scholar.spiritualRoot.currentValue = 0.0;
        check(worldRoot != nullptr &&
                !cultivation.learnMethod(scholar, *worldRoot, "Profound", learnMessage),
            "root requirements refuse an unqualified method");
        check(learnMessage.find("requires") != std::string::npos,
            "requirement refusal explains itself");
        const bool forcedFlaw = true;
        const auto* emberCycle = data.method("ember_cycle");
        auto flawedScholar = scholar;
        flawedScholar.affinities["fire"].currentValue = 10.0;
        flawedScholar.attributes["qi_control"].value = 10.0;
        check(emberCycle != nullptr &&
                cultivation.learnMethod(flawedScholar, *emberCycle, "Poor", learnMessage,
                    &forcedFlaw),
            "poor source can teach a flawed method");
        check(std::any_of(flawedScholar.cultivation.methods.begin(),
                flawedScholar.cultivation.methods.end(),
                [](const terra::core::CultivationMethodState& method) {
                    return method.id == "ember_cycle" && method.flawed;
                }),
            "flawed method records its flaw");

        terra::app::GameSession methodSession(data, fixture.items, fixture.balance);
        methodSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7303));
        check(addItemToCharacter(methodSession.character(), "method_azure_breath_manual", 1),
            "method manual can be carried");
        terra::core::Command learnFromManual;
        learnFromManual.type = terra::core::CommandType::LearnMethod;
        learnFromManual.targetId = "azure_breath";
        learnFromManual.actorId = "method_azure_breath_manual";
        check(methodSession.execute(learnFromManual).success,
            "studying a method manual learns the method");
        check(methodSession.character().inventory.stackFor(
                "method_azure_breath_manual") == nullptr,
            "method manual is consumed on study");
        terra::core::Command learnFromShen;
        learnFromShen.type = terra::core::CommandType::LearnMethod;
        learnFromShen.targetId = "azure_breath";
        learnFromShen.actorId = "cloudstep_retired_cultivator";
        learnFromShen.locationId = "cloudstep_market";
        const auto gated = methodSession.execute(learnFromShen);
        check(!gated.success,
            "NPC method offers refuse without enough favor");

    }

    {
        // Technique ranks, creation, derivation, and written manuals.
        terra::systems::TechniqueProgressionEngine techniqueEngine(data, fixture.items, fixture.balance);
        auto creator = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7304);
        creator.attributeCreationXp["strength"] = 1000.0;
        terra::systems::TechniqueCreationSpec spec;
        spec.name = "Ember Fist";
        spec.role = "offense";
        spec.elementId = "fire";
        spec.physicalDamage = 10.0;
        spec.speed = 1.1;
        const bool noFlaw = false;
        std::string createMessage;
        check(techniqueEngine.createTechnique(creator, spec, createMessage, &noFlaw),
            "technique creation within budget succeeds: " + createMessage);
        check(creator.customTechniques.size() == 1,
            "created technique is stored on the character");
        const std::string customId = creator.customTechniques.front().id;
        const auto resolved = techniqueEngine.resolveTechnique(creator, customId);
        check(resolved.has_value() && resolved->name == "Ember Fist",
            "custom technique resolves like a registry technique");
        check(techniqueEngine.combatSkill(creator, *resolved).physicalDamage > 0.0,
            "custom technique produces combat stats");
        terra::systems::TechniqueCreationSpec greedy = spec;
        greedy.name = "Impossible Palm";
        greedy.physicalDamage = 9999.0;
        check(!techniqueEngine.createTechnique(creator, greedy, createMessage, &noFlaw),
            "creation over budget is refused");
        auto& customMastery = creator.techniqueMastery[customId];
        customMastery.masteryLevel = 10;
        customMastery.rank = 2;
        terra::systems::TechniqueCreationSpec deriveSpec;
        deriveSpec.name = "Ember Fist Variant";
        check(techniqueEngine.deriveTechnique(creator, customId, deriveSpec, createMessage,
                &noFlaw),
            "derivation at max mastery rank 2 succeeds: " + createMessage);
        check(creator.customTechniques.size() == 2 &&
                creator.customTechniques.back().derivedFromId == customId,
            "derived technique records its source");
        const auto* ironStrike = data.technique("iron_strike");
        check(ironStrike != nullptr, "Iron Strike available for manual rank-up test");
        if (ironStrike) {
            auto ranked = generator.generate("human", "common_human",
                data.backgrounds().front().id, 7305);
            ranked.learnedCombatSkills.push_back("iron_strike");
            terra::core::TechniqueMasteryState masteryState;
            masteryState.techniqueId = "iron_strike";
            masteryState.masteryLevel = ironStrike->maxLevel;
            masteryState.rank = 2;
            ranked.techniqueMastery["iron_strike"] = masteryState;
            check(techniqueEngine.studyManualAdvancement(ranked, "iron_strike", createMessage),
                "manual study ranks up a mastered technique");
            check(ranked.techniqueMastery["iron_strike"].rank == 3,
                "manual rank-up reaches rank 3");
        }

        terra::app::GameSession manualSession(data, fixture.items, fixture.balance);
        manualSession.beginNewGame(creator);
        terra::core::Command writeManual;
        writeManual.type = terra::core::CommandType::WriteTechniqueManual;
        writeManual.targetId = customId;
        writeManual.amount = 1.0;
        check(manualSession.execute(writeManual).success,
            "created technique can be written to a manual");
        const auto written = std::find_if(manualSession.character().inventory.stacks.begin(),
            manualSession.character().inventory.stacks.end(),
            [](const terra::core::InventoryStack& stack) {
                return stack.customTechniqueId == "custom_ember_fist" ||
                    !stack.customTechniqueId.empty();
            });
        check(written != manualSession.character().inventory.stacks.end(),
            "written manual carries the custom technique");
        terra::app::GameSession studentSession(data, fixture.items, fixture.balance);
        studentSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7306));
        studentSession.character().inventory.stacks.push_back(*written);
        terra::core::Command studyWritten;
        studyWritten.type = terra::core::CommandType::StudyManual;
        studyWritten.targetId = written->instanceId;
        check(studentSession.execute(studyWritten).success,
            "written manual teaches its technique");
        check(std::find(studentSession.character().learnedCombatSkills.begin(),
                studentSession.character().learnedCombatSkills.end(), customId) !=
            studentSession.character().learnedCombatSkills.end(),
            "student learns the custom technique from the manual");

    }

    {
        // Checkpoints, hardcore death, save slots, and old-age death.
        terra::app::GameSession checkpointSession(data, fixture.items, fixture.balance);
        checkpointSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7327));
        TempDir checkpointDir("terra_checkpoint");
        checkpointSession.setSaveSlot(2);
        checkpointSession.setSavePath((checkpointDir.path / "slot2.json").string());
        check(checkpointSession.saveSlot() == 2 &&
                checkpointSession.savePath().find("slot2.json") != std::string::npos,
            "save slot selection switches the save file");
        checkpointSession.character().goldCoins = 500;
        // Week road: hop waystation stops until the remaining leg fits.
        checkpointSession.character().cultivation.realmId = data.realms().back().id;
        checkpointSession.character().cultivation.currentQi = 100000.0;
        checkpointSession.character().cultivation.maximumQi = 100000.0;
        for (auto& [attrId, attr] : checkpointSession.character().attributes) {
            (void)attrId;
            attr.value *= 4.0;
        }
        for (const char* stopId : {"way_green_river_town_cloudstep_market_1",
                                   "way_green_river_town_cloudstep_market_2",
                                   "way_green_river_town_cloudstep_market_3"}) {
            terra::core::Command hop;
            hop.type = terra::core::CommandType::TravelToLocation;
            hop.targetId = stopId;
            checkpointSession.execute(hop);
            finishTransit(checkpointSession);
        }
        terra::core::Command travelForCheckpoint;
        travelForCheckpoint.type = terra::core::CommandType::TravelToTown;
        travelForCheckpoint.locationId = "cloudstep_market";
        check(checkpointSession.execute(travelForCheckpoint).success,
            "week road completes in hops plus a final leg");
        finishTransit(checkpointSession);
        checkpointSession.character().goldCoins = 0;
        checkpointSession.setSaveSlot(3);
        checkpointSession.setSavePath((checkpointDir.path / "slot3.json").string());
        check(checkpointSession.handleLethalDeath("test ambush"),
            "ordinary death restores the settlement checkpoint");
        check(checkpointSession.character().goldCoins == 500,
            "checkpoint restores possessions to arrival state");
        check(checkpointSession.saveExists(),
            "restored checkpoint is saved to the active slot");

        terra::app::GameSession hardcoreSession(data, fixture.items, fixture.balance);
        hardcoreSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7328), "frontier", false, true);
        check(!hardcoreSession.handleLethalDeath("hardcore test") &&
                !hardcoreSession.hasCharacter(),
            "hardcore death is permanent");
        std::string hardcoreMessage;
        check(!hardcoreSession.save(hardcoreMessage),
            "hardcore manual save is refused");

        terra::app::GameSession mortalSession(data, fixture.items, fixture.balance);
        mortalSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7329));
        mortalSession.character().age = mortalSession.character().maximumLifespan;
        terra::core::Command passFinalDay;
        passFinalDay.type = terra::core::CommandType::AdvanceDay;
        mortalSession.execute(passFinalDay);
        check(mortalSession.hasCharacter() && mortalSession.state().deathPending,
            "old-age death suspends the run pending heir succession");
        check(mortalSession.continueAsHeir() && mortalSession.hasCharacter() &&
                !mortalSession.state().deathPending,
            "a successor continues after old-age death");

    }

    {
        // Observation learning and method creation.
        const terra::registry::TechniqueDefinition* observedTarget = data.technique("iron_strike");
        check(observedTarget != nullptr, "observation target technique exists");
        if (observedTarget) {
            terra::app::GameSession observeSession(data, fixture.items, fixture.balance);
            observeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 7332));
            if (std::find(observeSession.character().learnedCombatSkills.begin(),
                    observeSession.character().learnedCombatSkills.end(),
                    observedTarget->id) ==
                observeSession.character().learnedCombatSkills.end()) {
                terra::core::Command observe;
                observe.type = terra::core::CommandType::ObserveTechnique;
                observe.targetId = observedTarget->id;
                observe.amount = 2.0;
                check(!observeSession.execute(observe).success,
                    "unseen techniques cannot be observed");
                observeSession.noteEncounteredTechnique(observedTarget->id, "test sighting");
                check(observeSession.execute(observe).success,
                    "first observation recognizes the form");
                check(std::find(observeSession.character().learnedCombatSkills.begin(),
                        observeSession.character().learnedCombatSkills.end(),
                        observedTarget->id) ==
                    observeSession.character().learnedCombatSkills.end(),
                    "observation alone does not teach the technique");
                check(observeSession.execute(observe).success,
                    "second observation pieces the form together");
                const auto masteryIt = observeSession.character().techniqueMastery.find(
                    observedTarget->id);
                check(masteryIt != observeSession.character().techniqueMastery.end() &&
                        masteryIt->second.sourceRank ==
                            std::max(1, observedTarget->rank - 2),
                    "observed form carries the rank penalty");
            }
        }
        terra::app::GameSession methodCreator(data, fixture.items, fixture.balance);
        methodCreator.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7333));
        methodCreator.character().affinities["fire"].currentValue = 10.0;
        methodCreator.character().affinityCreationXp["fire"] = 100.0;
        terra::core::Command createMethod;
        createMethod.type = terra::core::CommandType::CreateMethod;
        createMethod.customName = "Ember Heart Art";
        createMethod.specElementId = "fire";
        createMethod.targetId = "C";
        check(methodCreator.execute(createMethod).success,
            "method creation succeeds with enough insight and affinity");
        check(std::any_of(methodCreator.character().cultivation.methods.begin(),
                methodCreator.character().cultivation.methods.end(),
                [](const terra::core::CultivationMethodState& method) {
                    return method.name == "Ember Heart Art";
                }),
            "created method is learned");

    }

    {
        // Item catalog: split authored files + deterministic template generation.
        {
            int generatedCount = 0;
            int authoredCount = 0;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.generated) ++generatedCount; else ++authoredCount;
            }
            check(authoredCount >= 98, "authored split catalog keeps every original item");
            check(generatedCount >= 150, "templates mass-generate tiered variants");
            const auto* ironSword = fixture.items.items().count("iron_sword")
                ? &fixture.items.items().at("iron_sword") : nullptr;
            check(ironSword && ironSword->physicalDamage == 7.0 && !ironSword->generated,
                "authored items survive the split unchanged");
            const auto* starfall = fixture.items.items().count("starfall_blade")
                ? &fixture.items.items().at("starfall_blade") : nullptr;
            check(starfall && starfall->unique && !starfall->shopEligible,
                "hand-authored unique is flagged and not shop-eligible");
            check(fixture.items.items().contains("gen_sword_t2_ember_1"),
                "generated items use stable content-derived ids");
            terra::registry::ItemRegistry itemsAgain;
            std::string reloadError;
            check(itemsAgain.loadCatalog(std::string(TERRA_DATA_DIR) + "/items",
                    std::string(TERRA_DATA_DIR) + "/item_templates.json", reloadError),
                "catalog reloads for the determinism check");
            check(itemsAgain.items().size() == fixture.items.items().size() &&
                    itemsAgain.items().at("gen_sword_t2_ember_1").physicalDamage ==
                        fixture.items.items().at("gen_sword_t2_ember_1").physicalDamage,
                "template generation is deterministic across loads");
            check(fixture.items.catalogVersion() >= 1, "catalog carries a version");
        }

    }

    {
        // Crafting/economy completion (phase K): timeline placement, rune
        // effects, soil quality, and checkpoint recipe rollback.
        {
            terra::systems::CraftingEngine placeEngine(data.crafting());
            const auto makeRequest = [](double firstPlacement, double secondPlacement) {
                terra::core::CraftRequest request;
                request.domain = "alchemy";
                request.schematicId = "qi_gathering_pill";
                terra::core::MaterialLot first;
                first.materialId = "spirit_ginseng";
                first.quantity = 2.0;
                first.placement = firstPlacement;
                terra::core::MaterialLot second;
                second.materialId = "iron_ore";
                second.quantity = 1.0;
                second.placement = secondPlacement;
                request.lots = {first, second};
                request.plan.operations = {"grind", "boil", "infuse_qi"};
                request.plan.operationAmounts = {3.0, 3.0, 500.0};
                request.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
                request.creatorId = "placer";
                request.skillLevel = 6.0;
                request.insight = 20.0;
                request.divineSense = 20.0;
                request.qiControl = 20.0;
                request.fireAffinity = 1.0;
                request.realmTier = 2;
                return request;
            };
            const auto earlyFirst = placeEngine.evaluate(makeRequest(1000.0, 9000.0));
            const auto lateFirst = placeEngine.evaluate(makeRequest(9000.0, 1000.0));
            check(earlyFirst.valid && lateFirst.valid &&
                    earlyFirst.fingerprint != lateFirst.fingerprint,
                "timeline placement changes the batch fingerprint");
            auto badPlacement = makeRequest(0.0, 5000.0);
            const auto rejected = placeEngine.evaluate(badPlacement);
            check(!rejected.valid &&
                    rejected.error.find("placement") != std::string::npos,
                "out-of-range placement is rejected");
            // Rune effects flow into combat skills.
            terra::app::GameSession runeSession(data, fixture.items, fixture.balance);
            runeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 21001));
            check(addItemToCharacter(runeSession.character(), "iron_sword", 1),
                "rune test sword packed");
            std::string swordInstance;
            for (auto& stack : runeSession.character().inventory.stacks)
                if (stack.itemId == "iron_sword") {
                    swordInstance = stack.instanceId;
                    stack.runes.push_back("swift_rune");
                    stack.runes.push_back("focus_rune");
                }
            runeSession.character().inventory.equipmentSlots["main_hand"] = swordInstance;
            const auto* strikeDef = data.technique("iron_strike");
            check(strikeDef != nullptr, "iron strike exists for rune test");
            const auto plainSkill = runeSession.combatSkill(
                runeSession.character(), *strikeDef);
            check(std::abs(runeSession.equipment().runeSpeedBonus(runeSession.character()) -
                    0.3) < 1.0e-9 &&
                    std::abs(runeSession.equipment().runeQiCostFactor(
                        runeSession.character()) - 0.65) < 1.0e-9,
                "socketed runes aggregate speed and qi-cost effects");
            check(plainSkill.speed > strikeDef->speed,
                "rune speed bonus reaches the combat skill");
            // Per-bed soil fertility starts in a sane range and planting keeps it.
            terra::app::GameSession soilSession(data, fixture.items, fixture.balance);
            soilSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 21002));
            check(addItemToCharacter(soilSession.character(), "wheat_seeds", 1),
                "wheat seeds packed");
            check(addItemToCharacter(soilSession.character(), "crude_hoe", 1),
                "hoe packed");
            terra::core::Command plow;
            plow.type = terra::core::CommandType::FarmAction;
            plow.farmAction = terra::core::FarmActionType::Plow;
            plow.buildingId = "green_river_farm";
            plow.farmCellIndices = {0};
            check(soilSession.execute(plow).success, "bed plowed");
            terra::core::Command plant;
            plant.type = terra::core::CommandType::FarmAction;
            plant.farmAction = terra::core::FarmActionType::Plant;
            plant.buildingId = "green_river_farm";
            plant.targetId = "wheat_grain";
            plant.farmCellIndices = {0};
            check(soilSession.execute(plant).success, "wheat planted");
            const auto& plot = soilSession.state().farms["green_river_farm"];
            check(plot.cells[0].fertility >= 20.0 && plot.cells[0].fertility <= 100.0 &&
                    plot.cells[0].growth == 0.0 &&
                    plot.cells[0].stage == terra::core::FarmStage::Seeded,
                "bed fertility is initialized and planting starts growth at zero");
            // Ordinary death rolls recipes back to the checkpoint.
            terra::app::GameSession recipeSession(data, fixture.items, fixture.balance);
            recipeSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 21003));
            recipeSession.craftingKnowledge().discoverSchematic(
                recipeSession.state().crafting.knowledge, "iron_blade");
            check(std::find(recipeSession.state().crafting.knowledge.discoveredSchematics.begin(),
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                    "iron_blade") !=
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                "schematic discovered after checkpoint");
            recipeSession.handleLethalDeath("test ambush");
            check(std::find(recipeSession.state().crafting.knowledge.discoveredSchematics.begin(),
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                    "iron_blade") ==
                    recipeSession.state().crafting.knowledge.discoveredSchematics.end(),
                "recipes learned after the checkpoint do not survive ordinary death");
            check(terra::systems::SaveManager::SchemaVersion >= 32,
                "save schema covers checkpoint crafting");
        }

    }

    {
        // Determinism: seeded RNG sequences, save/load continuation, v17->v18.
        {
            terra::app::GameSession rngA(data, fixture.items, fixture.balance);
            rngA.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9961));
            rngA.seedRng(424242);
            terra::app::GameSession rngB(data, fixture.items, fixture.balance);
            rngB.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9961));
            rngB.seedRng(424242);
            bool sequencesMatch = true;
            for (int i = 0; i < 8; ++i)
                sequencesMatch = sequencesMatch &&
                    rngA.nextRandom01() == rngB.nextRandom01();
            check(sequencesMatch, "seeded RNG sequences match across sessions");
            check(rngA.nextRandom01() != rngA.nextRandom01(),
                "RNG sequence actually advances");

            // Persistence: rolls continue identically after save/load.
            terra::app::GameSession rngC(data, fixture.items, fixture.balance);
            rngC.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9962));
            rngC.seedRng(777);
            std::vector<double> uninterrupted;
            for (int i = 0; i < 6; ++i) uninterrupted.push_back(rngC.nextRandom01());
            terra::app::GameSession rngD(data, fixture.items, fixture.balance);
            rngD.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 9962));
            rngD.seedRng(777);
            for (int i = 0; i < 3; ++i) rngD.nextRandom01();
            TempDir rngDir("terra_rng");
            rngD.setSavePath((rngDir.path / "save.json").string());
            std::string rngSaveMessage;
            check(rngD.save(rngSaveMessage), "RNG state saves");
            terra::app::GameSession rngE(data, fixture.items, fixture.balance);
            rngE.setSavePath((rngDir.path / "save.json").string());
            std::string rngLoadMessage;
            bool continued = rngE.load(rngLoadMessage);
            for (int i = 3; i < 6; ++i)
                continued = continued && rngE.nextRandom01() == uninterrupted[i];
            check(continued, "RNG sequence continues identically after save/load");

            // Migration: a v17 file without rngState loads with the default seed.
            {
                const auto path = rngDir.path / "save.json";
                std::ifstream in(path);
                json doc;
                in >> doc;
                doc["schemaVersion"] = 17;
                doc.erase("rngState");
                std::ofstream out(path);
                out << doc.dump();
            }
            terra::app::GameSession rngMigrated(data, fixture.items, fixture.balance);
            rngMigrated.setSavePath((rngDir.path / "save.json").string());
            std::string migrateMessage;
            check(rngMigrated.load(migrateMessage) &&
                    rngMigrated.state().rngState == 0x9E3779B97F4A7C15ull &&
                    rngMigrated.hasCharacter(),
                "v17 saves migrate to v18 with the default RNG seed");
        }

    }

    {
        // Item spectrum fill (C0): appended tiers, stable golden ids, loot audit.
        {
            check(fixture.items.catalogVersion() == 3, "catalog version bumped to 3");
            int generatedNow = 0;
            for (const auto& [id, def] : fixture.items.items()) {
                (void)id;
                if (def.generated) ++generatedNow;
            }
            check(generatedNow == 351,
                "generated catalog includes the 8 expansion style templates (231 + 120)");
            const auto goldenSword = fixture.items.items().find("gen_sword_t2_ember_1");
            check(goldenSword != fixture.items.items().end() &&
                    goldenSword->second.physicalDamage >= 15.0 &&
                    goldenSword->second.physicalDamage <= 26.0,
                "golden generated sword id stable with in-band damage");
            check(fixture.items.items().contains("gen_sword_t0_iron_1") &&
                    fixture.items.items().contains("gen_sword_t4_starforged_1"),
                "earliest and latest sword generations both present");
            check(fixture.items.items().contains("gen_tool_farming_t4_field_1") &&
                    fixture.items.items().contains("gen_pill_batch_t4_ember_1") &&
                    fixture.items.items().contains("gen_talisman_t4_heavenly_1") &&
                    fixture.items.items().contains("gen_trail_food_t3_honeyed_1"),
                "appended high-tier items generated");
            for (const char* tableId : {"bandit_road", "cave_chest_low", "beast_wild"}) {
                const auto* table = data.lootTable(tableId);
                check(table != nullptr, "low-tier loot table exists");
                if (!table) continue;
                bool withinBand = true;
                for (const auto& roll : table->rolls) {
                    if (!roll.itemId.empty()) {
                        const auto itemIt = fixture.items.items().find(roll.itemId);
                        if (itemIt == fixture.items.items().end() || itemIt->second.tier > 1)
                            withinBand = false;
                    }
                    if (roll.tier > 1) withinBand = false;
                }
                check(withinBand, "mortal-area loot never exceeds tier 1");
            }
        }

    }

    // Save / load round trip.
    {
        const auto character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 3);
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
    state.character.goldCoins = 23;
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
    state.character.needs.hoursAwake = 13.2;
    state.character.needs.consecutiveSleepHours = 2.5;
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
    savedNpc.plan.goal = "eat";
    savedNpc.plan.steps.push_back({"eat", "", 42, 7});
    savedNpc.plan.steps.push_back({"socialize", "", 42, 9});
    savedNpc.plan.current = 1;
    savedNpc.plan.createdDay = 42;
    savedNpc.plan.reason = "test";
    savedNpc.knownFacts.push_back({"fact_test", "player", "Round trip rumor", 41, 0.8, 1,
        {"npc_source"}});
    state.world.npcs.push_back(savedNpc);
    terra::core::TownPulseState savedPulse;
    savedPulse.postedJobIds = {"hauling", "guarding"};
    savedPulse.jobPayMultipliers = {{"hauling", 1.25}, {"guarding", 0.9}};
    savedPulse.jobsPostedDay = 4;
    savedPulse.activeEventKind = "bandits";
    savedPulse.activeEventMessage = "Bandits on the road.";
    savedPulse.eventExpiresDay = 9;
    savedPulse.eventSeverity = 2;
    state.townPulse["green_river_town"] = savedPulse;
    state.organizationTaskPostings["test_org"] = {"patrol"};
    state.organizationTasksPostedDay = 6;
    terra::core::TownSpaceState savedSpace;
    savedSpace.doors["green_river_general:front"] = {true, false, false, false};
    savedSpace.containers["green_river_general:stock_chest"] = {false, true, 0};
    savedSpace.discoveredRoomIds = {"green_river_general:shopfront"};
    savedSpace.alarmLevel = 2;
    savedSpace.alarmUntilDay = 44;
    savedSpace.trespass = true;
    savedSpace.trespassBuildingId = "green_river_general";
    savedSpace.playerGridX = 4;
    savedSpace.playerGridY = 5;
    savedSpace.currentBuildingId = "green_river_general";
    savedSpace.currentRoomId = "shopfront";
    savedSpace.awareness = "suspicious";
    savedSpace.suspicion = 4;
    savedSpace.hidden = true;
    state.townSpace["green_river_town"] = savedSpace;
    state.backgroundNpcDead["green_river_town"]["bg:green_river_town:0"] = 41;
    state.wildBeastKills["green_river_forest"]["beast:green_river_forest:0"] = 40;
    state.jailedUntilDay = 45;
    state.jailTownId = "green_river_town";
    state.townTreasury["green_river_town"] = 1234;
    state.pendingLoot.active = true;
    state.pendingLoot.sourceName = "Test stash";
    state.pendingLoot.stolen = true;
    terra::core::LootEntry stolenEntry;
    stolenEntry.entryId = "entry_test";
    stolenEntry.itemId = "travel_ration";
    stolenEntry.quantity = 2;
    stolenEntry.stolen = true;
    state.pendingLoot.entries.push_back(stolenEntry);
    if (!state.character.inventory.stacks.empty()) {
        state.character.inventory.stacks.front().stolen = true;
        state.character.inventory.stacks.front().stolenDay = 33;
    }
    const auto savePath = uniqueTempPath("terra_test_save.json");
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
    check(loaded.character.goldCoins == 23, "loaded gold coins");
    check(loaded.activity.active && loaded.activity.targetId == "study",
        "loaded active activity identity");
    check(loaded.activity.completedHours == 2 && loaded.activity.totalHours == 5,
        "loaded activity progress");
    check(loaded.character.injuries.size() == 1 &&
        loaded.character.injuries.front().anatomyNode == "torso",
        "loaded persistent injuries");
    checkNear(loaded.character.needs.hunger, 37.0, 1.0e-9, "loaded hunger");
    checkNear(loaded.character.needs.sleepNeed, 44.0, 1.0e-9, "loaded sleep need");
    checkNear(loaded.character.needs.hoursAwake, 13.2, 1.0e-9, "loaded hours awake");
    check(loaded.townPulse.contains("green_river_town") &&
            loaded.townPulse.at("green_river_town").postedJobIds ==
                std::vector<std::string>{"hauling", "guarding"},
        "loaded town pulse job board");
    check(loaded.townPulse.contains("green_river_town") &&
            loaded.townPulse.at("green_river_town").activeEventKind == "bandits" &&
            loaded.townPulse.at("green_river_town").eventExpiresDay == 9,
        "loaded town pulse event");
    check(loaded.organizationTaskPostings.contains("test_org") &&
            loaded.organizationTasksPostedDay == 6,
        "loaded organization task postings");
    check(loaded.townSpace.contains("green_river_town"), "loaded town space");
    if (loaded.townSpace.contains("green_river_town")) {
        const auto& space = loaded.townSpace.at("green_river_town");
        check(space.doors.contains("green_river_general:front") &&
                space.doors.at("green_river_general:front").open,
            "loaded town door state");
        check(space.containers.contains("green_river_general:stock_chest") &&
                space.containers.at("green_river_general:stock_chest").opened,
            "loaded town container state");
        check(space.alarmLevel == 2 && space.alarmUntilDay == 44,
            "loaded town alarm");
        check(space.trespass && space.trespassBuildingId == "green_river_general",
            "loaded trespass state");
        check(space.playerGridX == 4 && space.playerGridY == 5 &&
                space.currentBuildingId == "green_river_general" &&
                space.currentRoomId == "shopfront",
            "loaded town position");
        check(space.awareness == "suspicious" && space.suspicion == 4 && space.hidden,
            "loaded detection state");
    }
    check(loaded.backgroundNpcDead["green_river_town"]
                ["bg:green_river_town:0"] == 41,
        "loaded background NPC tombstones");
    check(loaded.wildBeastKills["green_river_forest"]
                ["beast:green_river_forest:0"] == 40,
        "loaded wild beast tombstones");
    check(loaded.jailedUntilDay == 45 && loaded.jailTownId == "green_river_town",
        "loaded jail state");
    check(loaded.townTreasury.contains("green_river_town") &&
            loaded.townTreasury.at("green_river_town") == 1234,
        "loaded town treasury");
    check(loaded.pendingLoot.stolen && loaded.pendingLoot.entries.size() == 1 &&
            loaded.pendingLoot.entries.front().stolen,
        "loaded stolen loot flags");
    check(!loaded.character.inventory.stacks.empty() &&
            loaded.character.inventory.stacks.front().stolen &&
            loaded.character.inventory.stacks.front().stolenDay == 33,
        "loaded stolen inventory mark");
    {
        const terra::core::Npc* loadedNpc = nullptr;
        for (const auto& npc : loaded.world.npcs)
            if (npc.persistentId == "round_trip_npc") loadedNpc = &npc;
        check(loadedNpc != nullptr, "loaded NPC");
        if (loadedNpc != nullptr) {
            check(loadedNpc->plan.goal == "eat" && loadedNpc->plan.steps.size() == 2 &&
                    loadedNpc->plan.current == 1 && loadedNpc->plan.createdDay == 42,
                "loaded NPC plan");
            check(loadedNpc->knownFacts.size() == 1 &&
                    loadedNpc->knownFacts.front().id == "fact_test" &&
                    loadedNpc->knownFacts.front().sentiment == 1,
                "loaded NPC known facts");
        }
    }
    checkNear(loaded.character.needs.consecutiveSleepHours, 2.5, 1.0e-9,
        "loaded consecutive sleep streak");
    checkNear(loaded.character.needs.physicalFatigue, 55.0, 1.0e-9, "loaded physical fatigue");
    checkNear(loaded.character.needs.mentalFatigue, 66.0, 1.0e-9, "loaded mental fatigue");
    check(loaded.townStock["green_river_town"]["green_river_general:travel_ration"] == 2,
        "loaded town stock changes");
    check(loaded.world.npcs.size() == 1 && loaded.world.npcs.front().workStartHour == 9 &&
        loaded.world.npcs.front().dialogue == "Round trip.",
        "loaded NPC schedule and dialogue");
    std::error_code ignored;
    std::filesystem::remove(savePath, ignored);

    }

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
        const auto migrationPath = uniqueTempPath("terra_test_legacy_save.json");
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
        std::error_code ignored;
        std::filesystem::remove(migrationPath, ignored);
    }

    // ---------------------------------------------------------------------
    // Registry and input validation
    // ---------------------------------------------------------------------
    {
        const auto& crafting = data.crafting();
        check(crafting.materials().size() >= 10, "crafting material registry is populated");
        check(crafting.traits().size() >= 20, "crafting trait registry is populated");
        check(!crafting.processes().empty(), "crafting process registry is populated");
        check(!crafting.outputFamilies().empty(), "crafting output family registry is populated");
        check(!crafting.schematics().empty(), "crafting schematic registry is populated");
        check(crafting.balance().evaluatorVersion == 1,
            "production crafting evaluator version is loaded");
        checkNear(crafting.balance().alchemyFailureThreshold, 0.5, 1.0e-9,
            "production alchemy failure threshold is loaded");
        checkNear(crafting.balance().autoCraftSuccessesRequired, 10.0, 1.0e-9,
            "production auto-craft success requirement is loaded");

        const auto* ginseng = crafting.material("spirit_ginseng");
        check(ginseng != nullptr, "valid material definitions load");
        if (ginseng) {
            double compositionTotal = 0.0;
            for (const auto& [component, share] : ginseng->composition) {
                (void)component;
                compositionTotal += share;
            }
            checkNear(compositionTotal, 1.0, 1.0e-9,
                "loaded material composition is normalized");
            checkNear(ginseng->composition.at("plant"), 0.70, 1.0e-9,
                "material composition shares are preserved after normalization");
            checkNear(ginseng->quality.purity, 0.88, 1.0e-9, "material quality is preserved");
            checkNear(ginseng->potency, 3.5, 1.0e-9, "material potency is preserved");
            checkNear(ginseng->spiritualDensity, 1.5, 1.0e-9,
                "material spiritual density is preserved");
            checkNear(ginseng->mass, 0.10, 1.0e-9, "material mass per unit is preserved");
            check(std::find(ginseng->tags.begin(), ginseng->tags.end(), "herb") !=
                ginseng->tags.end(), "material tags are preserved");
            check(std::find(ginseng->roles.begin(), ginseng->roles.end(), "medicinalIngredient") !=
                ginseng->roles.end(), "material roles are preserved");
            checkNear(ginseng->traits.at("medicinal"), 4.0, 1.0e-9,
                "material trait values are preserved");
        }
        const auto* hiddenTrait = crafting.trait("spiritualDensity");
        check(hiddenTrait != nullptr && hiddenTrait->hidden,
            "hidden spiritual-density trait is configured");
        if (hiddenTrait) checkNear(hiddenTrait->maximum, 20.0, 1.0e-9,
            "hidden trait maximum is loaded");

        expectCraftingRejected("duplicate material id", "materials.json",
            [](json& root) { root["materials"].push_back(root["materials"][0]); },
            "Duplicate material id");
        expectCraftingRejected("empty material id", "materials.json",
            [](json& root) { root["materials"][0]["id"] = ""; }, "Empty material id");
        expectCraftingRejected("duplicate trait id", "material_traits.json",
            [](json& root) { root["traits"].push_back(root["traits"][0]); },
            "Duplicate trait id");
        expectCraftingRejected("empty trait id", "material_traits.json",
            [](json& root) { root["traits"][0]["id"] = ""; }, "Empty trait id");
        expectCraftingRejected("duplicate process id", "processes.json",
            [](json& root) { root["processes"].push_back(root["processes"][0]); },
            "Duplicate process id");
        expectCraftingRejected("empty process id", "processes.json",
            [](json& root) { root["processes"][0]["id"] = ""; }, "Empty process id");
        expectCraftingRejected("duplicate output family id", "output_families.json",
            [](json& root) { root["families"].push_back(root["families"][0]); },
            "Duplicate output family id");
        expectCraftingRejected("empty output family id", "output_families.json",
            [](json& root) { root["families"][0]["id"] = ""; }, "Empty output family id");
        expectCraftingRejected("duplicate schematic id", "schematics.json",
            [](json& root) { root["schematics"].push_back(root["schematics"][0]); },
            "Duplicate schematic id");
        expectCraftingRejected("empty schematic id", "schematics.json",
            [](json& root) { root["schematics"][0]["id"] = ""; }, "Empty schematic id");

        expectCraftingRejected("negative composition share", "materials.json",
            [](json& root) { root["materials"][0]["composition"]["plant"] = -0.10; },
            "Negative or non-finite map value");
        expectCraftingRejected("negative material trait value", "materials.json",
            [](json& root) { root["materials"][0]["traits"]["medicinal"] = -1.0; },
            "Negative or non-finite map value");
        expectCraftingRejected("negative material mass", "materials.json",
            [](json& root) { root["materials"][0]["mass"] = -1.0; }, "Invalid material budget");
        expectCraftingRejected("negative material potency", "materials.json",
            [](json& root) { root["materials"][0]["potency"] = -1.0; }, "Invalid material budget");
        expectCraftingRejected("negative material spiritual density", "materials.json",
            [](json& root) { root["materials"][0]["spiritualDensity"] = -1.0; },
            "Invalid material budget");
        expectCraftingRejected("negative process loss", "processes.json",
            [](json& root) { root["processes"][0]["losses"]["massFraction"] = -0.5; },
            "Invalid process losses");
        expectCraftingRejected("negative minigame parameter", "minigame_balance.json",
            [](json& root) { root["alchemy"]["failureThreshold"] = -1.0; },
            "Invalid crafting balance values");
        expectCraftingRejected("non-finite composition share", "materials.json",
            [](json& root) {
                root["materials"][0]["composition"]["plant"] =
                    std::numeric_limits<double>::infinity();
            }, "Non-numeric map value");

        expectCraftingRejected("out-of-range quality field", "materials.json",
            [](json& root) { root["materials"][0]["quality"]["purity"] = 1.5; },
            "Quality value outside 0..1");
        expectCraftingRejected("unknown quality grade", "materials.json",
            [](json& root) { root["materials"][0]["quality"]["grade"] = "Z"; },
            "Unknown quality grade");

        expectCraftingRejected("unknown material trait reference", "materials.json",
            [](json& root) {
                root["materials"][0]["traits"] = json::object({{"mysteryTrait", 1.0}});
            }, "Unknown trait 'mysteryTrait'");
        expectCraftingRejected("unknown material tag reference", "materials.json",
            [](json& root) { root["materials"][0]["tags"] = json::array({"mysteryTag"}); },
            "Unknown tag 'mysteryTag'");
        expectCraftingRejected("unknown material role reference", "materials.json",
            [](json& root) { root["materials"][0]["roles"] = json::array({"mysteryRole"}); },
            "Unknown role 'mysteryRole'");
        expectCraftingRejected("unknown interaction trait reference", "trait_interactions.json",
            [](json& root) { root["interactions"][0]["firstTrait"] = "mysteryTrait"; },
            "Interaction references unknown trait");
        expectCraftingRejected("unknown process byproduct reference", "processes.json",
            [](json& root) { root["processes"][0]["byproducts"] = json::array({"mysteryItem"}); },
            "Process references unknown byproduct");
        expectCraftingRejected("unknown prior operation reference", "processes.json",
            [](json& root) {
                root["processes"][0]["requiresAnyPrevious"] = json::array({"mysteryProcess"});
            }, "Process references unknown prior operation");
        expectCraftingRejected("unknown output family reference", "schematics.json",
            [](json& root) { root["schematics"][0]["family"] = "mysteryFamily"; },
            "Schematic references unknown family");
        expectCraftingRejected("schematic range minimum above maximum", "schematics.json",
            [](json& root) {
                root["schematics"][0]["targetComposition"]["plant"] = json::array({0.9, 0.1});
            }, "Invalid range bounds");
        expectCraftingRejected("unsupported crafting data schema", "materials.json",
            [](json& root) { root["schemaVersion"] = 2; }, "Unsupported crafting data schemaVersion");
        expectCraftingRejected("missing required material composition", "materials.json",
            [](json& root) { root["materials"][0].erase("composition"); }, "composition");

        // Optional data falls back to documented defaults.
        terra::registry::CraftingRegistry optionalRegistry;
        std::string optionalError;
        const bool optionalLoaded = loadCraftingVariant("materials.json", [](json& root) {
            root["materials"][0].erase("quality");
            root["materials"][0].erase("name");
        }, optionalRegistry, optionalError);
        check(optionalLoaded, "optional material data loads with defaults: " + optionalError);
        if (optionalLoaded) {
            const auto* material = optionalRegistry.material("spirit_ginseng");
            check(material != nullptr, "material with optional data is indexed");
            if (material) {
                checkNear(material->quality.purity, 0.80, 1.0e-9,
                    "missing quality receives the default purity");
                check(material->name == material->id,
                    "missing material name falls back to its id");
            }
        }

        // Output templates are validated against the separately loaded catalog.
        std::unordered_map<std::string, std::string> itemCategories;
        std::string referenceError;
        check(!crafting.validateItemReferences(itemCategories, referenceError),
            "missing output templates are rejected");
        for (const auto& [id, item] : fixture.items.items()) itemCategories[id] = item.category;
        check(crafting.validateItemReferences(itemCategories, referenceError),
            "production output templates resolve against the item catalog: " + referenceError);
    }

    // ---------------------------------------------------------------------
    // Material profiles and batch evaluation
    // ---------------------------------------------------------------------
    {
        std::string error;
        terra::core::Batch single;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}}, single, error),
            "one-material batch builds: " + error);
        double compositionTotal = 0.0;
        for (const auto& [component, share] : single.composition) {
            (void)component;
            compositionTotal += share;
        }
        checkNear(compositionTotal, 1.0, 1.0e-9, "batch composition is normalized");
        const double ginsengCondition = 0.88 * (1.0 - 0.03) * (1.0 - 0.0);
        checkNear(single.mass, 0.20, 1.0e-9, "batch mass sums quantity times unit mass");
        checkNear(single.potency, 3.5 * 2.0 * ginsengCondition, 1.0e-9,
            "batch potency applies quantity and condition weighting");
        checkNear(single.spiritualDensity, 1.5 * 2.0 * ginsengCondition, 1.0e-9,
            "batch spiritual density applies quantity and condition weighting");
        checkNear(single.traits.at("medicinal"), 4.0 * ginsengCondition, 1.0e-9,
            "batch traits are condition-weighted");
        check(std::find(single.tags.begin(), single.tags.end(), "herb") != single.tags.end(),
            "batch tags are the union of input tags");
        check(std::find(single.roles.begin(), single.roles.end(), "medicinalIngredient") !=
            single.roles.end(), "batch roles are the union of input roles");
        checkNear(single.inputMass, single.mass, 1.0e-9, "batch captures its input mass budget");
        checkNear(single.inputPotency, single.potency, 1.0e-9,
            "batch captures its input potency budget");

        // Composition and quality are independent channels.
        const auto originalComposition = single.composition;
        const auto originalQuality = single.quality;
        single.quality.purity = 0.25;
        check(single.composition == originalComposition,
            "changing quality does not rewrite composition");
        single.quality = originalQuality;
        single.composition["plant"] = 0.1;
        checkNear(single.quality.purity, originalQuality.purity, 1.0e-9,
            "changing composition does not rewrite quality");

        // Elemental resonance is a trait, never a physical composition share.
        terra::core::Batch pepper;
        check(craftingEngine.buildBatch({{"fire_pepper", 1.0}}, pepper, error),
            "elemental material batch builds");
        check(!pepper.composition.contains("fireResonance"),
            "elemental resonance is not stored as composition");
        check(pepper.traits.contains("fireResonance"),
            "elemental resonance is stored as a trait");

        terra::core::Batch combined;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            combined, error), "multi-material batch builds: " + error);
        const double pepperCondition = 0.82 * (1.0 - 0.04) * (1.0 - 0.0);
        const double totalMass = 0.20 + 0.05;
        checkNear(combined.mass, totalMass, 1.0e-9, "multi-material mass combines");
        checkNear(combined.potency,
            3.5 * 2.0 * ginsengCondition + 2.8 * 1.0 * pepperCondition, 1.0e-9,
            "multi-material potency combines condition-weighted inputs");
        checkNear(combined.composition.at("plant"),
            (0.70 * 0.20 + 0.60 * 0.05) / totalMass, 1.0e-9,
            "composition shares are mass-weighted");
        checkNear(combined.composition.at("spirit"), (0.20 * 0.20) / totalMass, 1.0e-9,
            "trace composition shares are mass-weighted");
        checkNear(combined.traits.at("medicinal"),
            (4.0 * 0.20 * ginsengCondition + 0.5 * 0.05 * pepperCondition) / totalMass,
            1.0e-9, "trait values are mass-weighted and condition-weighted");
        check(std::find(combined.tags.begin(), combined.tags.end(), "fire-aligned") !=
            combined.tags.end(), "combined batch merges tags");
        check(std::find(combined.roles.begin(), combined.roles.end(), "fuel") !=
            combined.roles.end(), "combined batch merges roles");

        terra::core::Batch reordered;
        check(craftingEngine.buildBatch({{"fire_pepper", 1.0}, {"spirit_ginseng", 2.0}},
            reordered, error), "reordered multi-material batch builds");
        check(reordered.composition == combined.composition,
            "input list order does not change composition");
        check(reordered.traits == combined.traits,
            "input list order does not change traits");
        checkNear(reordered.mass, combined.mass, 1.0e-12,
            "input list order does not change mass");

        terra::core::Batch larger;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 4.0}, {"fire_pepper", 1.0}},
            larger, error), "larger batch builds");
        check(larger.mass > combined.mass, "increasing quantity increases batch mass");
        check(larger.potency > combined.potency, "increasing quantity increases batch potency");
        checkNear(larger.potency / (3.5 * 4.0 * ginsengCondition + 2.8 * pepperCondition),
            1.0, 1.0e-9, "quantity scales potency linearly before caps");

        // Quality and contamination direction, using isolated test materials.
        terra::registry::CraftingRegistry qualityRegistry;
        std::string qualityError;
        const bool qualityLoaded = loadCraftingVariant("materials.json", [](json& root) {
            root["materials"].push_back({
                {"id", "test_low_quality"},
                {"name", "Low Quality Test"},
                {"category", "herb"},
                {"composition", {{"plant", 1.0}}},
                {"traits", {{"medicinal", 2.0}}},
                {"quality", {{"grade", "C"}, {"purity", 0.50}, {"maturity", 1.0},
                    {"contamination", 0.0}, {"moisture", 0.0}, {"damage", 0.0},
                    {"structuralIntegrity", 1.0}, {"spiritualCoherence", 0.5}}},
                {"potency", 2.0}, {"spiritualDensity", 1.0}, {"mass", 1.0},
                {"unit", "piece"}, {"tags", json::array({"herb"})},
                {"roles", json::array({"medicinalIngredient"})}
            });
            root["materials"].push_back({
                {"id", "test_high_quality"},
                {"name", "High Quality Test"},
                {"category", "herb"},
                {"composition", {{"plant", 1.0}}},
                {"traits", {{"medicinal", 2.0}}},
                {"quality", {{"grade", "C"}, {"purity", 0.95}, {"maturity", 1.0},
                    {"contamination", 0.0}, {"moisture", 0.0}, {"damage", 0.0},
                    {"structuralIntegrity", 1.0}, {"spiritualCoherence", 1.0}}},
                {"potency", 2.0}, {"spiritualDensity", 1.0}, {"mass", 1.0},
                {"unit", "piece"}, {"tags", json::array({"herb"})},
                {"roles", json::array({"medicinalIngredient"})}
            });
            root["materials"].push_back({
                {"id", "test_dirty"},
                {"name", "Dirty Test"},
                {"category", "herb"},
                {"composition", {{"plant", 1.0}}},
                {"traits", {{"medicinal", 2.0}}},
                {"quality", {{"grade", "C"}, {"purity", 1.0}, {"maturity", 1.0},
                    {"contamination", 0.50}, {"moisture", 0.0}, {"damage", 0.20},
                    {"structuralIntegrity", 0.8}, {"spiritualCoherence", 0.5}}},
                {"potency", 2.0}, {"spiritualDensity", 1.0}, {"mass", 1.0},
                {"unit", "piece"}, {"tags", json::array({"herb"})},
                {"roles", json::array({"medicinalIngredient"})}
            });
        }, qualityRegistry, qualityError);
        check(qualityLoaded, "quality-direction fixtures load: " + qualityError);
        if (qualityLoaded) {
            terra::systems::CraftingEngine qualityEngine(qualityRegistry);
            terra::core::Batch low;
            terra::core::Batch high;
            terra::core::Batch dirty;
            check(qualityEngine.buildBatch({{"test_low_quality", 1.0}}, low, qualityError),
                "low quality fixture batch builds");
            check(qualityEngine.buildBatch({{"test_high_quality", 1.0}}, high, qualityError),
                "high quality fixture batch builds");
            check(qualityEngine.buildBatch({{"test_dirty", 1.0}}, dirty, qualityError),
                "contaminated fixture batch builds");
            check(high.potency > low.potency, "higher quality increases potency");
            check(high.traits.at("medicinal") > low.traits.at("medicinal"),
                "higher quality increases condition-weighted traits");
            check(dirty.potency < high.potency,
                "contamination and damage reduce effective potency");
            checkNear(dirty.quality.contamination, 0.50, 1.0e-9,
                "contamination is recorded on the batch quality profile");
            checkNear(dirty.quality.damage, 0.20, 1.0e-9,
                "damage is recorded on the batch quality profile");
        }

        // Invalid input is rejected rather than coerced into a success shape.
        terra::core::Batch invalid;
        check(!craftingEngine.buildBatch({}, invalid, error), "empty batches are rejected");
        check(error.find("no materials") != std::string::npos,
            "empty batch reports a useful error");
        check(!craftingEngine.buildBatch({{"spirit_ginseng", 0.0}}, invalid, error),
            "zero quantities are rejected");
        check(!craftingEngine.buildBatch({{"spirit_ginseng", -1.0}}, invalid, error),
            "negative quantities are rejected");
        check(!craftingEngine.buildBatch({{"missing_material", 1.0}}, invalid, error),
            "unknown material ids are rejected");
        check(error.find("Unknown material") != std::string::npos,
            "unknown material reports its id");
        check(!craftingEngine.buildBatch({{"spirit_ginseng",
            std::numeric_limits<double>::quiet_NaN()}}, invalid, error),
            "non-finite quantities are rejected");
        std::vector<terra::core::MaterialLot> tooMany;
        for (int index = 0; index < 65; ++index)
            tooMany.push_back({"spirit_ginseng", 1.0});
        check(!craftingEngine.buildBatch(tooMany, invalid, error),
            "too many material lots are rejected");
        check(!craftingEngine.buildBatch({{"spirit_ginseng", 0.001}}, invalid, error),
            "batches below the configured minimum mass are rejected");
        check(!craftingEngine.buildBatch({{"iron_ore", 1001.0}}, invalid, error),
            "batches above the configured maximum mass are rejected");

        // Roles and tags influence outcomes but never hard-block a domain.
        terra::core::CraftRequest alchemyRequest;
        alchemyRequest.schematicId = "qi_gathering_pill";
        alchemyRequest.domain = "alchemy";
        alchemyRequest.lots = {{"iron_ore", 1.0}};
        alchemyRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        alchemyRequest.plan.scores = {0.7, 0.7, 0.7, 0.7, 0.7, 0.0};
        const auto crossDomain = craftingEngine.evaluate(alchemyRequest);
        check(crossDomain.valid, "registered materials can be attempted in alchemy regardless of roles");
        check(crossDomain.fit >= 0.0 && crossDomain.fit <= 1.0,
            "cross-category attempts still produce a bounded fit");
        check(!crossDomain.item.family.empty(),
            "cross-category attempts resolve to an output family");
        check(!crossDomain.outcome.empty(), "cross-category attempts record an outcome");
        check(!crossDomain.fingerprint.empty(), "cross-category attempts have a fingerprint");

        terra::core::CraftRequest forgingRequest;
        forgingRequest.schematicId = "iron_blade";
        forgingRequest.domain = "forging";
        forgingRequest.lots = {{"spirit_ginseng", 1.0}};
        forgingRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        forgingRequest.plan.scores = {0.7, 0.7, 0.7, 0.7, 0.7, 0.0};
        const auto crossForge = craftingEngine.evaluate(forgingRequest);
        check(crossForge.valid, "registered materials can be attempted in forging regardless of roles");
        check(!crossForge.item.family.empty(), "unsuitable forging attempts resolve to an output family");

        terra::core::CraftRequest unknownRequest;
        unknownRequest.schematicId = "missing_schematic";
        unknownRequest.lots = {{"spirit_ginseng", 1.0}};
        check(!craftingEngine.evaluate(unknownRequest).valid,
            "unknown schematics fail evaluation");
        terra::core::CraftRequest badDomain;
        badDomain.schematicId = "qi_gathering_pill";
        badDomain.domain = "cooking";
        badDomain.lots = {{"spirit_ginseng", 1.0}};
        check(!craftingEngine.evaluate(badDomain).valid,
            "unknown crafting domains fail evaluation");
    }

    // ---------------------------------------------------------------------
    // Process operations and trait interactions
    // ---------------------------------------------------------------------
    {
        std::string error;
        terra::core::Batch batch;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            batch, error), "operation fixture batch builds");
        const double massBefore = batch.mass;
        const double potencyBefore = batch.potency;
        const double bindingBefore = batch.traits.contains("binding")
            ? batch.traits.at("binding") : 0.0;
        const auto* grind = data.crafting().process("grind");
        check(grind != nullptr, "grind process is registered");
        if (grind) {
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            check(craftingEngine.applyOperation(batch, *grind, scores, 1.0, error),
                "valid operation applies: " + error);
            check(batch.processHistory == std::vector<std::string>{"grind"},
                "process history records operation identity");
            checkNear(batch.traits.at("binding"), bindingBefore + 0.10, 1.0e-9,
                "grind applies its configured trait change");
            checkNear(batch.mass, massBefore * (1.0 - 0.02 * 0.75), 1.0e-9,
                "grind applies its configured mass loss");
            checkNear(batch.potency, potencyBefore * (1.0 - 0.01 * 0.75), 1.0e-9,
                "grind applies its configured potency loss");
        }

        // Heating reduces volatile traits unless binding protects them.
        terra::core::Batch unbound;
        terra::core::Batch bound;
        check(craftingEngine.buildBatch({{"fire_pepper", 2.0}}, unbound, error),
            "volatile fixture batch builds");
        bound = unbound;
        bound.traits["binding"] = 5.0;
        const auto* boil = data.crafting().process("boil");
        check(boil != nullptr, "boil process is registered");
        if (boil) {
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            const double initialVolatility = unbound.traits.at("volatility");
            check(craftingEngine.applyOperation(unbound, *boil, scores, 1.0, error),
                "unbound heating applies");
            check(craftingEngine.applyOperation(bound, *boil, scores, 1.0, error),
                "bound heating applies");
            check(unbound.traits.at("volatility") < initialVolatility,
                "heating reduces an unbound volatile trait");
            check(bound.traits.at("volatility") > unbound.traits.at("volatility"),
                "binding protects volatile traits from heat loss");
            check(std::find(unbound.byproducts.begin(), unbound.byproducts.end(), "impure_powder") !=
                unbound.byproducts.end(), "heating records its configured byproduct");
        }

        // Binding and stabilizing channels move in the configured directions.
        terra::core::Batch stabilizing;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            stabilizing, error), "stabilizing fixture batch builds");
        const auto* bind = data.crafting().process("bind");
        const auto* stabilize = data.crafting().process("stabilize");
        check(bind != nullptr && stabilize != nullptr,
            "bind and stabilize processes are registered");
        if (bind && stabilize) {
            terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
            const double volatilityBeforeBind = stabilizing.traits.at("volatility");
            check(craftingEngine.applyOperation(stabilizing, *bind, scores, 1.0, error),
                "bind operation applies");
            check(stabilizing.traits.at("binding") > bindingBefore,
                "bind raises the binding channel");
            check(stabilizing.traits.at("volatility") < volatilityBeforeBind,
                "bind lowers the volatility channel");
            const double volatilityBeforeStabilize = stabilizing.traits.at("volatility");
            check(craftingEngine.applyOperation(stabilizing, *stabilize, scores, 1.0, error),
                "stabilize operation applies");
            check(stabilizing.traits.at("stabilizing") > 0.0,
                "stabilize raises the stabilizing channel");
            check(stabilizing.traits.at("volatility") < volatilityBeforeStabilize,
                "stabilize lowers the volatility channel");
        }

        // Catalysts are reduced according to their configured rule.
        terra::core::ProcessDefinition catalystProcess;
        catalystProcess.id = "test_consume_catalyst";
        catalystProcess.domain = "alchemy";
        catalystProcess.consumesCatalyst = true;
        terra::core::Batch catalyst = makeTestBatch({{"catalyst", 2.0}});
        terra::core::ExecutionScores perfect{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
        check(craftingEngine.applyOperation(catalyst, catalystProcess, perfect, 1.0, error),
            "catalyst-consuming operation applies");
        checkNear(catalyst.traits.at("catalyst"), 1.0, 1.0e-9,
            "catalyst consumption follows the configured fraction and control");
        checkNear(catalyst.properties.at("catalystConsumed"), 1.0, 1.0e-9,
            "consumed catalyst is recorded on the batch");

        // Contamination and overwork create the configured defects.
        terra::core::Batch contaminated;
        check(craftingEngine.buildBatch({{"slag", 1.0}}, contaminated, error),
            "contaminated fixture batch builds");
        if (grind) {
            terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
            check(craftingEngine.applyOperation(contaminated, *grind, scores, 1.0, error),
                "processing a contaminated batch applies");
        }
        check(std::find(contaminated.defects.begin(), contaminated.defects.end(), "impure") !=
            contaminated.defects.end(), "contamination above the threshold creates the impure defect");

        terra::core::Batch overworked;
        check(craftingEngine.buildBatch({{"iron_ore", 2.0}}, overworked, error),
            "forging fixture batch builds");
        const auto* fold = data.crafting().process("fold");
        const auto* smeltForOverwork = data.crafting().process("smelt");
        check(fold != nullptr && smeltForOverwork != nullptr,
            "fold and smelt processes are registered");
        if (fold && smeltForOverwork) {
            terra::core::ExecutionScores baseScores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
            check(craftingEngine.applyOperation(overworked, *smeltForOverwork, baseScores, 1.0,
                error), "smelt prepares the overwork fixture");
            const double integrityBefore = overworked.quality.structuralIntegrity;
            terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.9};
            check(craftingEngine.applyOperation(overworked, *fold, scores, 1.0, error),
                "overworked hammer operation applies");
            check(overworked.quality.structuralIntegrity < integrityBefore,
                "overwork damages structural integrity");
        }

        // Repeated refinement has diminishing returns and cannot bypass caps.
        terra::core::Batch refined = makeTestBatch({{"toxicity", 5.0}});
        refined.inputQuality.purity = 0.5;
        refined.quality.purity = 0.5;
        const auto* refine = data.crafting().process("refine");
        check(refine != nullptr && refine->refines, "refine process is configured as refining");
        if (refine) {
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            const double firstBefore = refined.traits.at("toxicity");
            check(craftingEngine.applyOperation(refined, *refine, scores, 1.0, error),
                "first refinement applies");
            const double firstDelta = firstBefore - refined.traits.at("toxicity");
            const double secondBefore = refined.traits.at("toxicity");
            check(craftingEngine.applyOperation(refined, *refine, scores, 1.0, error),
                "second refinement applies");
            const double secondDelta = secondBefore - refined.traits.at("toxicity");
            const double thirdBefore = refined.traits.at("toxicity");
            check(craftingEngine.applyOperation(refined, *refine, scores, 1.0, error),
                "third refinement applies");
            const double thirdDelta = thirdBefore - refined.traits.at("toxicity");
            check(firstDelta > secondDelta && secondDelta > thirdDelta,
                "repeated refinement returns diminishing reductions");
            for (int index = 0; index < 20; ++index)
                craftingEngine.applyOperation(refined, *refine, scores, 1.0, error);
            check(refined.quality.purity <=
                std::min(1.0, refined.inputQuality.purity +
                    data.crafting().balance().maximumRefinementBonus) + 1.0e-9,
                "refinement cannot exceed the configured purity cap");
            check(refined.mass >= 0.0 && refined.potency >= 0.0,
                "refinement cannot create invalid negative budgets");
        }

        // Structurally invalid operation order is rejected without mutation.
        terra::core::Batch forgingBatch;
        check(craftingEngine.buildBatch({{"iron_ore", 4.0}}, forgingBatch, error),
            "forging order fixture batch builds");
        const auto* alloy = data.crafting().process("alloy");
        check(alloy != nullptr, "alloy process is registered");
        if (alloy) {
            const auto beforeHistory = forgingBatch.processHistory;
            const double massBeforeOrdering = forgingBatch.mass;
            terra::core::ExecutionScores scores{1.0, 1.0, 1.0, 1.0, 1.0, 0.0};
            check(!craftingEngine.applyOperation(forgingBatch, *alloy, scores, 1.0, error),
                "alloying before smelting is rejected");
            check(error.find("preceding") != std::string::npos,
                "invalid operation order reports the missing prerequisite");
            check(forgingBatch.processHistory == beforeHistory,
                "rejected operations do not record history");
            checkNear(forgingBatch.mass, massBeforeOrdering, 1.0e-12,
                "rejected operations do not apply losses");
            const auto* smelt = data.crafting().process("smelt");
            check(smelt != nullptr, "smelt process is registered");
            if (smelt) {
                check(craftingEngine.applyOperation(forgingBatch, *smelt, scores, 1.0, error),
                    "smelt applies first");
                check(craftingEngine.applyOperation(forgingBatch, *alloy, scores, 1.0, error),
                    "alloy applies after smelting");
            }
        }

        // Operation order matters where configured, while identical plans remain stable.
        terra::core::CraftRequest orderA;
        orderA.schematicId = "qi_gathering_pill";
        orderA.lots = {{"fire_pepper", 2.0}, {"spirit_ginseng", 2.0}};
        orderA.plan.operations = {"boil", "bind"};
        orderA.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        terra::core::CraftRequest orderB = orderA;
        orderB.plan.operations = {"bind", "boil"};
        const auto resultA = craftingEngine.evaluate(orderA);
        const auto resultB = craftingEngine.evaluate(orderB);
        check(resultA.valid && resultB.valid, "order-sensitive plans both evaluate");
        check(resultA.fingerprint != resultB.fingerprint,
            "changing operation order changes the fingerprint");
        check(std::abs(resultA.batch.traits.at("volatility") -
            resultB.batch.traits.at("volatility")) > 1.0e-9,
            "changing operation order changes heat-sensitive trait results");
        const auto resultARepeat = craftingEngine.evaluate(orderA);
        check(resultARepeat.fingerprint == resultA.fingerprint,
            "equivalent unchanged plans remain stable");
    }

    // ---------------------------------------------------------------------
    // Trait interaction matrix
    // ---------------------------------------------------------------------
    {
        const auto runInteractions = [&](terra::core::Batch batch) {
            terra::core::PausedBatch paused;
            paused.schematicId = "qi_gathering_pill";
            paused.domain = "alchemy";
            paused.batch = std::move(batch);
            paused.nextOperation = 0;
            return craftingEngine.resume(paused, 1.0);
        };

        const auto reinforcement = runInteractions(makeTestBatch({{"hardness", 4.0}, {"toughness", 4.0}}));
        check(reinforcement.valid, "reinforcement interaction evaluation is valid");
        checkNear(reinforcement.batch.properties.at("durabilityInteraction"),
            std::min(4.0, 4.0) * 0.35, 1.0e-9,
            "reinforcement writes the configured durability channel");

        const auto opposition = runInteractions(makeTestBatch({{"fireResonance", 4.0},
            {"waterResonance", 4.0}}));
        checkNear(opposition.batch.properties.at("instability"),
            std::min(4.0, 4.0) * 0.50, 1.0e-9,
            "elemental opposition writes the instability channel");

        const auto catalysis = runInteractions(makeTestBatch({{"catalyst", 2.0}, {"reactive", 2.0}}));
        checkNear(catalysis.batch.properties.at("amplification"),
            std::min(2.0, 2.0) * 0.30, 1.0e-9,
            "catalysis writes the amplification channel");
        checkNear(catalysis.batch.traits.at("catalyst"), 2.0 - 0.6, 1.0e-9,
            "catalysis consumes its configured second trait");

        const auto spiritBinding = runInteractions(makeTestBatch({{"binding", 2.0},
            {"spiritualDensity", 4.0}}));
        checkNear(spiritBinding.batch.properties.at("stabilityInteraction"),
            std::min(2.0, 4.0) * 0.40, 1.0e-9,
            "spirit binding writes the stability channel");

        const auto volatileHeat = runInteractions(makeTestBatch({{"volatility", 2.0},
            {"fireResonance", 2.0}}));
        checkNear(volatileHeat.batch.properties.at("instability"),
            std::min(2.0, 2.0) * 0.45, 1.0e-9,
            "volatile heat writes the instability channel");

        auto neutralBatch = makeTestBatch({{"medicinal", 2.0}, {"toxicity", 1.0}});
        neutralBatch.quality.contamination = 0.8;
        neutralBatch.inputQuality = neutralBatch.quality;
        const auto neutralization = runInteractions(neutralBatch);
        const double neutralEffect = std::min(2.0, 1.0) * 0.50;
        checkNear(neutralization.batch.quality.contamination,
            0.8 - neutralEffect * 0.01, 1.0e-9,
            "neutralization purifies contamination");
        checkNear(neutralization.batch.traits.at("toxicity"), 1.0 - neutralEffect * 0.05, 1.0e-9,
            "neutralization lowers toxicity");
        checkNear(neutralization.batch.potency, 1.0 - neutralEffect * 0.01, 1.0e-9,
            "neutralization spends a configured potency budget");

        const auto amplification = runInteractions(makeTestBatch({{"spiritResonance", 2.0},
            {"catalyst", 2.0}}));
        checkNear(amplification.batch.properties.at("resonanceInteraction"),
            std::min(2.0, 2.0) * 0.35, 1.0e-9,
            "resonance amplification writes the resonance channel");
        checkNear(amplification.batch.traits.at("catalyst"), 2.0 - 0.7, 1.0e-9,
            "resonance amplification consumes its configured trait");

        const auto insulation = runInteractions(makeTestBatch({{"insulating", 1.0},
            {"heatTolerance", 2.0}}));
        checkNear(insulation.batch.properties.at("heatRetention"),
            std::min(1.0, 2.0) * 0.25, 1.0e-9,
            "insulation writes the heat-retention channel");

        const auto conduction = runInteractions(makeTestBatch({{"qiConductivity", 2.0},
            {"spiritualDensity", 4.0}}));
        checkNear(conduction.batch.properties.at("qiBindingInteraction"),
            std::min(2.0, 4.0) * 0.30, 1.0e-9,
            "Qi conduction writes the Qi-binding channel");

        const auto corruption = runInteractions(makeTestBatch({{"corruption", 1.0},
            {"spiritualDensity", 2.0}}));
        checkNear(corruption.batch.properties.at("corruption"),
            std::min(1.0, 2.0) * 0.50, 1.0e-9,
            "corruption writes its bounded channel");

        auto purificationBatch = makeTestBatch({{"purityPressure", 2.0}, {"medicinal", 2.0}});
        purificationBatch.quality.contamination = 0.8;
        purificationBatch.inputQuality = purificationBatch.quality;
        const auto purification = runInteractions(purificationBatch);
        const double purifyEffect = std::min(2.0, 2.0) * 0.30;
        checkNear(purification.batch.quality.contamination,
            0.8 - purifyEffect * 0.01, 1.0e-9,
            "purification lowers contamination");
        checkNear(purification.batch.traits.at("toxicity"), 0.0, 1.0e-9,
            "purification does not create toxicity");

        const auto overwork = runInteractions(makeTestBatch({{"hardness", 2.0},
            {"elasticity", 2.0}}));
        const double overworkEffect = std::min(2.0, 2.0) * 0.20;
        checkNear(overwork.batch.quality.structuralIntegrity,
            1.0 - overworkEffect * 0.02, 1.0e-9,
            "overwork reduces structural integrity");
        check(std::find(overwork.batch.defects.begin(), overwork.batch.defects.end(), "brittle") !=
            overwork.batch.defects.end(), "overwork creates the brittle defect");

        // Missing interactions are neutral, and caps are enforced.
        const auto neutral = runInteractions(makeTestBatch({{"medicinal", 0.2}}));
        check(neutral.batch.properties.find("durabilityInteraction") ==
            neutral.batch.properties.end() ||
            std::abs(neutral.batch.properties.at("durabilityInteraction")) < 1.0e-12,
            "missing interactions remain neutral");
        const auto capped = runInteractions(makeTestBatch({{"medicinal", 100.0}}));
        check(capped.batch.traits.at("medicinal") <=
            data.crafting().trait("medicinal")->maximum + 1.0e-9,
            "interaction output respects trait caps");

        const auto first = runInteractions(makeTestBatch({{"hardness", 3.0}, {"toughness", 2.0},
            {"fireResonance", 2.0}, {"waterResonance", 2.0}}));
        const auto second = runInteractions(makeTestBatch({{"toughness", 2.0}, {"hardness", 3.0},
            {"waterResonance", 2.0}, {"fireResonance", 2.0}}));
        check(first.batch.properties == second.batch.properties,
            "interaction results are independent of input map iteration order");
    }

    // ---------------------------------------------------------------------
    // Conservation, quality, and defects
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 3.0}, {"fire_pepper", 1.0},
                        {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto result = craftingEngine.evaluate(request);
        check(result.valid, "conservation fixture evaluates");
        std::string error;
        const auto& batch = result.batch;
        check(batch.mass <= batch.inputMass + 1.0e-9,
            "final mass never exceeds input mass");
        check(batch.potency <= batch.inputPotency + 1.0e-9,
            "final potency never exceeds the input potency budget");
        check(batch.spiritualDensity <= batch.inputSpiritualDensity + 1.0e-9,
            "final spiritual density never exceeds the input budget");
        check(batch.quality.purity <=
            std::min(1.0, batch.inputQuality.purity +
                data.crafting().balance().maximumRefinementBonus) + 1.0e-9,
            "final purity respects the best-input plus process-bonus cap");
        for (const auto& [traitId, value] : batch.traits) {
            const auto* definition = data.crafting().trait(traitId);
            const double maximum = definition ? definition->maximum :
                data.crafting().balance().maximumTraitValue;
            check(value <= maximum + 1.0e-9,
                "trait value respects its configured maximum: " + traitId);
            check(value >= 0.0, "trait value remains non-negative: " + traitId);
        }
        check(batch.quality.purity >= 0.0 && batch.quality.purity <= 1.0,
            "final purity stays in the configured range");
        check(batch.quality.structuralIntegrity >= 0.0 &&
            batch.quality.structuralIntegrity <= 1.0,
            "structural integrity stays in the configured range");
        for (const auto& byproduct : batch.byproducts) {
            check(data.crafting().material(byproduct) != nullptr,
                "byproducts resolve to registered materials: " + byproduct);
        }
        for (const auto& [property, value] : batch.properties) {
            check(std::isfinite(value),
                "derived property is finite: " + property);
            if (property != "toxicity" && property != "instability") {
                check(value >= -1.0e-9,
                    "derived property is non-negative: " + property);
            }
        }

        // Zero-budget inputs cannot create positive output budgets.
        terra::core::Batch zero = makeTestBatch({});
        zero.potency = 0.0;
        zero.inputPotency = 0.0;
        zero.spiritualDensity = 0.0;
        zero.inputSpiritualDensity = 0.0;
        terra::core::PausedBatch paused;
        paused.schematicId = "qi_gathering_pill";
        paused.domain = "alchemy";
        paused.batch = zero;
        const auto zeroResult = craftingEngine.resume(paused, 1.0);
        checkNear(zeroResult.batch.potency, 0.0, 1.0e-12,
            "zero input potency cannot create positive potency");
        checkNear(zeroResult.batch.spiritualDensity, 0.0, 1.0e-12,
            "zero input spiritual density cannot create positive essence");

        // Defect thresholds apply to the intended channels.
        const auto* grind = data.crafting().process("grind");
        terra::core::ExecutionScores scores{0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        terra::core::Batch impure = makeTestBatch({});
        impure.quality.contamination = 0.30;
        check(craftingEngine.applyOperation(impure, *grind, scores, 1.0, error),
            "high-contamination batch processes");
        check(std::find(impure.defects.begin(), impure.defects.end(), "impure") !=
            impure.defects.end(), "contamination above threshold applies the impure defect");

        terra::core::Batch volatileBatch = makeTestBatch({{"volatility", 6.0}});
        check(craftingEngine.applyOperation(volatileBatch, *grind, scores, 1.0, error),
            "high-volatility batch processes");
        check(std::find(volatileBatch.defects.begin(), volatileBatch.defects.end(), "volatile") !=
            volatileBatch.defects.end(), "volatility above threshold applies the volatile defect");

        terra::core::Batch corruptedBatch = makeTestBatch({{"corruption", 3.0}});
        check(craftingEngine.applyOperation(corruptedBatch, *grind, scores, 1.0, error),
            "corrupted batch processes");
        check(std::find(corruptedBatch.defects.begin(), corruptedBatch.defects.end(), "corrupted") !=
            corruptedBatch.defects.end(), "corruption above threshold applies the corrupted defect");

        terra::core::Batch quenched;
        std::string forgingError;
        check(craftingEngine.buildBatch({{"iron_ore", 4.0}}, quenched, forgingError),
            "quench defect fixture builds");
        const auto* smelt = data.crafting().process("smelt");
        const auto* quench = data.crafting().process("quench");
        check(smelt != nullptr && quench != nullptr, "smelt and quench processes are registered");
        if (smelt && quench) {
            check(craftingEngine.applyOperation(quenched, *smelt, scores, 1.0, error),
                "smelt applies before quench");
            terra::core::ExecutionScores badTiming{0.2, 0.2, 0.2, 0.2, 0.2, 0.0};
            check(craftingEngine.applyOperation(quenched, *quench, badTiming, 1.0, error),
                "badly timed quench applies");
            check(std::find(quenched.defects.begin(), quenched.defects.end(), "cracked") !=
                quenched.defects.end(), "bad quench timing applies the cracked defect");
        }

        // Repeated processing cannot inflate any conserved budget.
        terra::core::Batch reprocessed;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            reprocessed, error), "reprocessing fixture builds");
        const auto* refine = data.crafting().process("refine");
        const auto* boil = data.crafting().process("boil");
        double previousMass = reprocessed.mass;
        double previousPotency = reprocessed.potency;
        double previousSpiritual = reprocessed.spiritualDensity;
        for (int index = 0; index < 12; ++index) {
            if (index % 2 == 0 && refine)
                craftingEngine.applyOperation(reprocessed, *refine, scores, 1.0, error);
            if (index % 2 == 1 && boil)
                craftingEngine.applyOperation(reprocessed, *boil, scores, 1.0, error);
            check(reprocessed.mass <= previousMass + 1.0e-12,
                "reprocessing cannot increase mass");
            check(reprocessed.potency <= previousPotency + 1.0e-12,
                "reprocessing cannot increase potency");
            check(reprocessed.spiritualDensity <= previousSpiritual + 1.0e-12,
                "reprocessing cannot increase spiritual density");
            check(reprocessed.mass <= reprocessed.inputMass + 1.0e-12,
                "reprocessed mass remains within the original input budget");
            previousMass = reprocessed.mass;
            previousPotency = reprocessed.potency;
            previousSpiritual = reprocessed.spiritualDensity;
        }
    }

    // ---------------------------------------------------------------------
    // Determinism and fingerprints
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.domain = "alchemy";
        request.lots = {{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0},
                        {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto first = craftingEngine.evaluate(request);
        const auto second = craftingEngine.evaluate(request);
        check(first.valid && second.valid, "deterministic fixture evaluates twice");
        check(first.fingerprint == second.fingerprint,
            "identical inputs produce identical fingerprints");
        check(first.batch.composition == second.batch.composition,
            "identical inputs produce identical composition");
        check(first.batch.traits == second.batch.traits,
            "identical inputs produce identical traits");
        check(first.item.stats == second.item.stats,
            "identical inputs produce identical generated stats");
        check(first.batch.processHistory == second.batch.processHistory,
            "identical inputs produce identical process history");
        check(first.batch.processHistory ==
            std::vector<std::string>{"grind", "boil", "infuse_qi"},
            "crafting records process identity and order");

        terra::core::CraftRequest reordered = request;
        reordered.lots = {{"spirit_stone_shard", 1.0}, {"fire_pepper", 1.0},
                          {"spirit_ginseng", 2.0}};
        const auto reorderedResult = craftingEngine.evaluate(reordered);
        check(reorderedResult.fingerprint == first.fingerprint,
            "reordering material input entries does not change the fingerprint");
        check(reorderedResult.item.stats == first.item.stats,
            "reordering material input entries does not change generated stats");

        terra::core::CraftRequest changedQuantity = request;
        changedQuantity.lots[0].quantity = 3.0;
        check(craftingEngine.evaluate(changedQuantity).fingerprint != first.fingerprint,
            "changing a material quantity changes the fingerprint");

        auto changedQuality = first.batch;
        changedQuality.quality.purity = std::max(0.0, changedQuality.quality.purity - 0.1);
        check(craftingEngine.fingerprint(changedQuality, request.plan) != first.fingerprint,
            "changing a profile quality value changes the fingerprint");

        auto changedComposition = first.batch;
        changedComposition.composition["plant"] =
            changedComposition.composition.at("plant") + 0.05;
        check(craftingEngine.fingerprint(changedComposition, request.plan) != first.fingerprint,
            "changing a composition value changes the fingerprint");

        terra::core::CraftRequest changedOrder = request;
        changedOrder.plan.operations = {"boil", "grind", "infuse_qi"};
        check(craftingEngine.evaluate(changedOrder).fingerprint != first.fingerprint,
            "changing process order changes the fingerprint");

        terra::core::CraftRequest changedScores = request;
        changedScores.plan.scores.accuracy = 0.6;
        check(craftingEngine.evaluate(changedScores).fingerprint != first.fingerprint,
            "changing execution scores changes the fingerprint");

        terra::core::CraftRequest targeted = request;
        targeted.plan.operationAmounts = {3.0, 2.0, 500.0};
        const auto targetedResult = craftingEngine.evaluate(targeted);
        check(targetedResult.valid && targetedResult.amountFit > 0.99,
            "amounts inside the schematic target range score full amount fit");

        terra::core::CraftRequest overshot = request;
        overshot.plan.operationAmounts = {10.0, 10.0, 1000.0};
        const auto overshotResult = craftingEngine.evaluate(overshot);
        check(overshotResult.valid, "out-of-target but in-range amounts are a valid experiment");
        check(overshotResult.amountFit < targetedResult.amountFit,
            "amounts farther from the target range reduce amount fit");
        check(overshotResult.fit < targetedResult.fit,
            "amount distance reduces final schematic fit");
        check(overshotResult.fingerprint != targetedResult.fingerprint,
            "changing process amounts changes the fingerprint");

        terra::core::CraftRequest invalidAmount = request;
        invalidAmount.plan.operationAmounts = {3.0, 2.0, 1001.0};
        check(!craftingEngine.evaluate(invalidAmount).valid,
            "amounts outside the process range are rejected");

        // Map insertion order cannot leak into the fingerprint.
        terra::core::Batch mapA = first.batch;
        terra::core::Batch mapB;
        mapB.lots = mapA.lots;
        mapB.quality = mapA.quality;
        mapB.potency = mapA.potency;
        mapB.spiritualDensity = mapA.spiritualDensity;
        mapB.mass = mapA.mass;
        mapB.inputMass = mapA.inputMass;
        mapB.inputPotency = mapA.inputPotency;
        mapB.inputSpiritualDensity = mapA.inputSpiritualDensity;
        mapB.inputQuality = mapA.inputQuality;
        std::vector<std::pair<std::string, double>> compositionEntries(
            mapA.composition.begin(), mapA.composition.end());
        std::vector<std::pair<std::string, double>> traitEntries(
            mapA.traits.begin(), mapA.traits.end());
        std::reverse(compositionEntries.begin(), compositionEntries.end());
        std::reverse(traitEntries.begin(), traitEntries.end());
        mapB.composition.insert(compositionEntries.begin(), compositionEntries.end());
        mapB.traits.insert(traitEntries.begin(), traitEntries.end());
        check(craftingEngine.fingerprint(mapA, request.plan) ==
            craftingEngine.fingerprint(mapB, request.plan),
            "fingerprints are independent of unordered container iteration order");

        // A changed evaluator version must not silently reuse the old fingerprint.
        terra::registry::CraftingRegistry versionRegistry;
        std::string versionError;
        const bool versionLoaded = loadCraftingVariant("minigame_balance.json", [](json& root) {
            root["evaluatorVersion"] = 2;
        }, versionRegistry, versionError);
        check(versionLoaded, "evaluator-version fixture loads: " + versionError);
        if (versionLoaded) {
            terra::systems::CraftingEngine versionTwo(versionRegistry);
            check(versionTwo.fingerprint(first.batch, request.plan) != first.fingerprint,
                "changing the evaluator version changes the fingerprint");
        }

        // Replaying a paused batch continues exactly once.
        std::string error;
        terra::core::Batch start;
        check(craftingEngine.buildBatch(request.lots, start, error),
            "paused replay fixture builds");
        const auto* grind = data.crafting().process("grind");
        check(grind != nullptr, "grind is available for paused replay");
        if (grind) {
            check(craftingEngine.applyOperation(start, *grind, request.plan.scores, 1.0, error),
                "paused replay applies its first operation");
        }
        terra::core::PausedBatch paused;
        paused.schematicId = request.schematicId;
        paused.domain = request.domain;
        paused.lots = request.lots;
        paused.plan = request.plan;
        paused.nextOperation = 1;
        paused.batch = start;
        paused.scores = request.plan.scores;
        const auto resumed = craftingEngine.resume(paused, 1.0);
        check(resumed.valid, "paused batch resumes");
        check(resumed.batch.processHistory == first.batch.processHistory,
            "resuming does not replay already-applied operations");
        check(resumed.fingerprint == first.fingerprint,
            "resuming produces the same fingerprint as a direct evaluation");
        checkNear(resumed.batch.mass, first.batch.mass, 1.0e-9,
            "resuming awards each loss exactly once");
    }

    // ---------------------------------------------------------------------
    // Schematic fit and outcome selection
    // ---------------------------------------------------------------------
    {
        const auto* qiSchematic = data.crafting().schematic("qi_gathering_pill");
        check(qiSchematic != nullptr, "Qi Gathering Pill schematic is registered");
        if (qiSchematic) {
            terra::core::Batch inside;
            inside.composition = {{"plant", 0.5}, {"spirit", 0.2}};
            inside.traits = {{"medicinal", 3.0}, {"spiritualDensity", 2.0},
                {"toxicity", 0.1}, {"volatility", 0.5}};
            inside.properties = {{"potency", 3.0}, {"stability", 3.0}};
            checkNear(craftingEngine.fitScore(inside, *qiSchematic), 1.0, 1.0e-9,
                "values inside every target range score a perfect fit");
            terra::core::Batch outside = inside;
            outside.properties["potency"] = 100.0;
            const double outsideFit = craftingEngine.fitScore(outside, *qiSchematic);
            check(outsideFit < 1.0, "values outside target ranges reduce fit");
            check(outsideFit >= 0.0 && outsideFit <= 1.0, "fit scores remain in 0..1");
        }

        // Boundary, zero-width, missing-value, and weight behavior.
        terra::core::SchematicDefinition rangeSchematic;
        rangeSchematic.targetProperties = {{"potency", {5.0, 5.0}}};
        rangeSchematic.weights = {{"composition", 0.0}, {"traits", 0.0}, {"properties", 1.0}};
        terra::core::Batch boundary;
        boundary.properties = {{"potency", 5.0}};
        checkNear(craftingEngine.fitScore(boundary, rangeSchematic), 1.0, 1.0e-9,
            "exact zero-width target boundaries score a perfect fit");
        terra::core::Batch above = boundary;
        above.properties["potency"] = 5.5;
        terra::core::Batch below = boundary;
        below.properties["potency"] = 4.5;
        const double aboveFit = craftingEngine.fitScore(above, rangeSchematic);
        const double belowFit = craftingEngine.fitScore(below, rangeSchematic);
        check(aboveFit < belowFit,
            "dangerous overshoot receives a stronger penalty than an equivalent shortfall");
        terra::core::Batch missing;
        checkNear(craftingEngine.fitScore(missing, rangeSchematic), 0.0, 1.0e-9,
            "missing optional properties are treated as zero by documented rules");

        terra::core::SchematicDefinition weighted;
        weighted.targetComposition = {{"plant", {0.0, 0.5}}};
        weighted.targetTraits = {{"medicinal", {2.0, 4.0}}};
        terra::core::Batch offCompositionOnTrait;
        offCompositionOnTrait.composition = {{"plant", 0.9}};
        offCompositionOnTrait.traits = {{"medicinal", 3.0}};
        weighted.weights = {{"composition", 1.0}, {"traits", 0.0}, {"properties", 0.0}};
        const double compositionWeighted = craftingEngine.fitScore(offCompositionOnTrait, weighted);
        weighted.weights = {{"composition", 0.0}, {"traits", 1.0}, {"properties", 0.0}};
        const double traitWeighted = craftingEngine.fitScore(offCompositionOnTrait, weighted);
        check(traitWeighted > compositionWeighted,
            "configured property weights influence fit in the expected direction");

        // Outcome bands use the configured thresholds and families.
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.domain = "alchemy";
        request.lots = {{"spirit_ginseng", 3.0}, {"fire_pepper", 1.0},
                        {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto baseline = craftingEngine.evaluate(request);
        check(baseline.valid, "outcome baseline evaluates");
        const double potency = baseline.batch.properties.at("potency");
        check(potency > 0.0, "outcome baseline has a positive potency property");

        terra::registry::CraftingRegistry outcomeRegistry;
        std::string outcomeError;
        const bool outcomeLoaded = loadCraftingVariant("schematics.json",
            [potency](json& root) {
                const auto add = [&](const std::string& id, double minimum, double maximum) {
                    root["schematics"].push_back({
                        {"id", id}, {"name", id}, {"family", "pill"},
                        {"outputTemplate", "qi_pill"}, {"difficulty", 10.0},
                        {"requiredSkill", "alchemy"}, {"requiredLevel", 1},
                        {"targetProperties", {{"potency", json::array({minimum, maximum})}}},
                        {"weights", {{"composition", 0.0}, {"traits", 0.0},
                            {"properties", 1.0}}}
                    });
                };
                add("test_high_fit", potency, potency);
                add("test_medium_fit", potency * 1.4, potency * 1.5);
                add("test_low_fit", potency * 2.5, potency * 2.6);
                add("test_slag_fit", potency * 5.0, potency * 5.1);
                add("test_dangerous_fit", potency * 0.10, potency * 0.20);
            }, outcomeRegistry, outcomeError);
        check(outcomeLoaded, "outcome schematics load: " + outcomeError);
        if (outcomeLoaded) {
            terra::systems::CraftingEngine outcomeEngine(outcomeRegistry);
            const auto evaluateOutcome = [&](const std::string& id) {
                auto candidate = request;
                candidate.schematicId = id;
                return outcomeEngine.evaluate(candidate);
            };
            const auto high = evaluateOutcome("test_high_fit");
            const auto medium = evaluateOutcome("test_medium_fit");
            const auto low = evaluateOutcome("test_low_fit");
            const auto slag = evaluateOutcome("test_slag_fit");
            const auto dangerous = evaluateOutcome("test_dangerous_fit");
            check(high.outcome == "intended", "high fit selects the intended outcome");
            check(medium.outcome == "weak", "medium fit selects the weak outcome");
            check(low.outcome == "unstable", "low fit selects the unstable outcome");
            check(slag.outcome == "slag", "very low fit selects the slag outcome");
            check(dangerous.outcome == "dangerous",
                "dangerous overshoot selects the dangerous outcome");
            check(high.family == "pill" && medium.family == "pill" && low.family == "pill",
                "fit bands retain the schematic output family");
            check(slag.family == "slag", "slag outcomes use the slag family");
            check(high.success, "high-fit recipes succeed");
            check(medium.success, "medium-fit recipes still succeed");
            check(!low.success, "low-fit recipes do not report success");
            check(!slag.success, "slag recipes do not report success");
            check(!dangerous.success, "dangerous recipes do not report success");
            check(slag.item.qualityGrade == "D" && slag.item.templateId == "slag",
                "slag output is a documented low-grade byproduct");
            check(slag.item.stats.size() == 1 && slag.item.stats.at("value") == 0.0,
                "slag output does not carry high-grade stats");
            check(high.fit >= 0.0 && high.fit <= 1.0 &&
                medium.fit >= 0.0 && medium.fit <= 1.0 &&
                low.fit >= 0.0 && low.fit <= 1.0 &&
                slag.fit >= 0.0 && slag.fit <= 1.0 &&
                dangerous.fit >= 0.0 && dangerous.fit <= 1.0,
                "all outcome fits remain in the inclusive range 0..1");
        }
    }

    // ---------------------------------------------------------------------
    // Output families and generated instances
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest pillRequest;
        pillRequest.schematicId = "qi_gathering_pill";
        pillRequest.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        pillRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        pillRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        pillRequest.creatorId = "Test Alchemist";
        const auto pill = craftingEngine.evaluate(pillRequest);
        check(pill.valid && pill.success, "pill instance fixture crafts successfully");
        const auto* pillFamily = data.crafting().outputFamily("pill");
        check(pillFamily != nullptr, "pill output family is registered");
        check(pill.item.family == "pill", "generated instance uses the pill family");
        check(pill.item.templateId == "qi_pill", "generated instance uses the schematic template");
        check(pill.item.creatorId == "Test Alchemist", "generated instance records its creator");
        check(pill.item.fingerprint == pill.fingerprint,
            "generated instance stores the evaluation fingerprint");
        check(!pill.item.instanceId.empty(), "generated instance has an identity");
        check(pill.item.qualityGrade == "S" || pill.item.qualityGrade == "A" ||
            pill.item.qualityGrade == "B" || pill.item.qualityGrade == "C" ||
            pill.item.qualityGrade == "D", "generated instance has a valid quality grade");
        check(pill.item.traits == pill.batch.traits,
            "generated instance preserves batch traits");
        check(pill.item.defects == pill.batch.defects,
            "generated instance preserves defects");
        check(pill.item.processHistory == pill.batch.processHistory,
            "generated instance preserves process history");
        checkNear(pill.item.quality.purity, pill.batch.quality.purity, 1.0e-9,
            "generated instance preserves quality");
        if (pillFamily) {
            for (const auto& property : pillFamily->properties) {
                check(pill.item.properties.contains(property),
                    "pill instance derives the configured property: " + property);
            }
        }
        check(pill.item.stats.contains("healing") &&
            pill.item.stats.contains("qiRestore") &&
            pill.item.stats.contains("stability") &&
            pill.item.stats.contains("toxicity") &&
            pill.item.stats.contains("durationHours"),
            "pill stats include potency, purity, stability, toxicity, and duration effects");
        for (const auto& [statName, value] : pill.item.stats) {
            check(std::isfinite(value) && value >= -1.0e-9,
                "pill stat is finite and non-negative: " + statName);
        }
        check(!pill.item.stats.contains("physicalDamage"),
            "pill instances do not carry weapon stats");

        terra::core::CraftRequest weaponRequest;
        weaponRequest.schematicId = "iron_blade";
        weaponRequest.domain = "forging";
        weaponRequest.lots = {{"iron_ore", 5.0}};
        weaponRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        weaponRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto weapon = craftingEngine.evaluate(weaponRequest);
        check(weapon.valid, "weapon instance fixture evaluates");
        check(weapon.item.family == "weapon", "generated instance uses the weapon family");
        check(weapon.item.templateId == "iron_sword",
            "weapon instance uses the configured template");
        check(weapon.item.stats.contains("physicalDamage") &&
            weapon.item.stats.contains("soulDamage") &&
            weapon.item.stats.contains("maximumDurability") &&
            weapon.item.stats.contains("runeSlots"),
            "weapon stats include damage, durability, and rune capacity");
        check(weapon.item.stats.at("physicalDamage") > 0.0,
            "weapon physical damage is positive");
        check(weapon.item.maximumDurability > 0,
            "weapon instance has positive durability");
        check(weapon.item.durability == weapon.item.maximumDurability,
            "new weapon instance starts at maximum durability");
        check(!weapon.item.stats.contains("healing"),
            "weapon instances do not carry consumable stats");
        const auto* weaponFamily = data.crafting().outputFamily("weapon");
        if (weaponFamily) {
            for (const auto& property : weaponFamily->properties) {
                check(weapon.item.properties.contains(property),
                    "weapon instance derives the configured property: " + property);
            }
        }

        terra::core::CraftRequest armorRequest;
        armorRequest.schematicId = "leather_vest";
        armorRequest.domain = "forging";
        armorRequest.lots = {{"beast_hide", 4.0}};
        armorRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        armorRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto armor = craftingEngine.evaluate(armorRequest);
        check(armor.valid, "armor instance fixture evaluates");
        check(armor.item.family == "armor", "generated instance uses the armor family");
        check(armor.item.stats.contains("physicalDefense") &&
            armor.item.stats.contains("physicalReductionPercent") &&
            armor.item.stats.contains("absorptionCap") &&
            armor.item.stats.contains("maximumDurability"),
            "armor stats include defense, reduction, absorption, and durability");
        check(armor.item.stats.at("physicalReductionPercent") >= 0.0 &&
            armor.item.stats.at("physicalReductionPercent") <= 0.5,
            "armor physical reduction respects its configured cap");
        check(armor.item.stats.at("maximumDurability") > 0.0,
            "armor maximum durability is positive");
        check(!armor.item.stats.contains("healing"),
            "armor instances do not carry consumable stats");

        // Material/process changes flow into generated stats.
        terra::core::CraftRequest changedWeapon = weaponRequest;
        changedWeapon.lots = {{"iron_ore", 5.0}, {"beast_hide", 2.0}};
        const auto changed = craftingEngine.evaluate(changedWeapon);
        check(changed.valid, "changed weapon batch evaluates");
        check(changed.item.stats != weapon.item.stats,
            "material changes are reflected in generated stats");
        terra::core::CraftRequest extraProcess = weaponRequest;
        extraProcess.plan.operations = {"smelt", "fold", "hammer_impurities", "quench"};
        const auto extra = craftingEngine.evaluate(extraProcess);
        check(extra.valid, "extra-process weapon batch evaluates");
        check(extra.item.stats != weapon.item.stats,
            "process changes are reflected in generated stats");

        // Insufficient batches never become a high-grade item.
        terra::core::CraftRequest invalidBatch = pillRequest;
        invalidBatch.lots = {{"spring_water", 10.0}};
        const auto invalidResult = craftingEngine.evaluate(invalidBatch);
        check(invalidResult.valid, "unsuitable batch still resolves structurally");
        check(!invalidResult.success, "unsuitable batch does not report success");
        check(invalidResult.item.qualityGrade != "S" && invalidResult.item.qualityGrade != "A",
            "unsuitable batch does not produce a top-grade item");
        check(invalidResult.outcome == "slag" || invalidResult.outcome == "unstable" ||
            invalidResult.outcome == "dangerous", "unsuitable batch records a failure outcome");
    }

    // ---------------------------------------------------------------------
    // Generated-item identity and inventory behavior
    // ---------------------------------------------------------------------
    {
        const auto* ore = [&]() -> const terra::core::ItemDefinition* {
            const auto found = fixture.items.items().find("iron_ore");
            return found == fixture.items.items().end() ? nullptr : &found->second;
        }();
        check(ore != nullptr, "authored inventory fixture item is registered");
        if (ore) {
            terra::core::Inventory inventory;
            inventory.maximumWeight = 100.0;
            check(inventory.add(*ore, 2), "authored items can be added in a stack");
            check(inventory.add(*ore, 3), "authored items merge into the existing stack");
            check(inventory.stacks.size() == 1, "authored items retain stack behavior");
            if (!inventory.stacks.empty())
                check(inventory.stacks.front().quantity == 5,
                    "authored item stacking accumulates quantity");
        }

        // Durability-bearing generated equipment is never merged.
        terra::core::ItemDefinition generatedSword;
        generatedSword.id = "generated_test_sword";
        generatedSword.category = "weapon";
        generatedSword.weight = 0.0;
        generatedSword.maximumDurability = 100;
        terra::core::Inventory weaponInventory;
        weaponInventory.maximumWeight = 100.0;
        check(weaponInventory.addInstance(generatedSword, "instance_a", 100),
            "first generated equipment instance is added");
        check(!weaponInventory.addInstance(generatedSword, "instance_a", 100),
            "duplicate generated instance identity is rejected");
        check(weaponInventory.addInstance(generatedSword, "instance_b", 90),
            "second generated equipment instance is added separately");
        check(weaponInventory.stacks.size() == 2,
            "generated equipment instances do not stack");
        for (const auto& stack : weaponInventory.stacks)
            check(stack.quantity == 1, "generated equipment stacks hold one item");

        // Generated consumables stack only for identical fingerprints.
        terra::app::GameSession stackSession(data, fixture.items, fixture.balance);
        stackSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(stackSession.character(), "travel_cauldron", 1),
            "stacking session has a cauldron");
        stackSession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(stackSession.character(), "spirit_ginseng", 8),
            "stacking session receives ginseng");
        check(addItemToCharacter(stackSession.character(), "spirit_stone_shard", 8),
            "stacking session receives spirit-stone shards");
        terra::core::CraftRequest stackRequest;
        stackRequest.schematicId = "qi_gathering_pill";
        stackRequest.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        stackRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        stackRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto firstCraft = stackSession.craft(stackRequest);
        check(firstCraft.success, "first generated consumable craft succeeds");
        const auto secondCraft = stackSession.craft(stackRequest);
        check(secondCraft.success, "second identical generated consumable craft succeeds");
        check(firstCraft.fingerprint == secondCraft.fingerprint,
            "identical consumable crafts share a fingerprint");
        check(stackSession.state().crafting.craftedItems.size() == 1,
            "identical generated consumables reuse one instance record");
        check(inventoryQuantity(stackSession.character(), "qi_pill") == 2,
            "identical generated consumables stack in the inventory");
        const auto* stackedPill = stackSession.craftedItem(firstCraft.item.instanceId);
        check(stackedPill != nullptr, "stacked consumable instance remains queryable");
        if (stackedPill)
            check(stackedPill->fingerprint == firstCraft.fingerprint,
                "stacked consumable retains its fingerprint");
        const auto* pillStack = inventoryInstance(stackSession.character(),
            firstCraft.item.instanceId);
        check(pillStack != nullptr && pillStack->quantity == 2,
            "stacked consumable inventory entry records quantity two");

        terra::core::CraftRequest otherRequest = stackRequest;
        otherRequest.plan.scores.accuracy = 0.65;
        const auto otherCraft = stackSession.craft(otherRequest);
        check(otherCraft.success, "different-score consumable craft succeeds");
        check(otherCraft.fingerprint != firstCraft.fingerprint,
            "different execution scores produce a different fingerprint");
        check(stackSession.state().crafting.craftedItems.size() == 2,
            "different fingerprints create separate crafted instances");
        int separatePillStacks = 0;
        for (const auto& stack : stackSession.character().inventory.stacks)
            if (stack.itemId == "qi_pill" && stack.quantity == 1) ++separatePillStacks;
        check(separatePillStacks >= 1,
            "different fingerprints do not merge into the stacked instance");

        // Generated equipment instances remain distinct when crafted repeatedly.
        terra::app::GameSession weaponSession(data, fixture.items, fixture.balance);
        weaponSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(weaponSession.character(), "iron_ore", 10),
            "weapon session receives iron ore");
        terra::core::CraftRequest weaponRequest;
        weaponRequest.schematicId = "iron_blade";
        weaponRequest.domain = "forging";
        weaponRequest.lots = {{"iron_ore", 5.0}};
        weaponRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        weaponRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        const auto weaponOne = weaponSession.craft(weaponRequest);
        const auto weaponTwo = weaponSession.craft(weaponRequest);
        check(weaponOne.valid && weaponTwo.valid, "generated weapon crafts are valid");
        check(weaponSession.state().crafting.craftedItems.size() == 2,
            "repeated generated equipment crafts create distinct instances");
        if (weaponSession.state().crafting.craftedItems.size() == 2) {
            check(weaponSession.state().crafting.craftedItems[0].instanceId !=
                weaponSession.state().crafting.craftedItems[1].instanceId,
                "repeated generated equipment crafts receive unique identities");
        }
        int weaponStacks = 0;
        for (const auto& stack : weaponSession.character().inventory.stacks)
            if (stack.itemId == "iron_sword") {
                ++weaponStacks;
                check(stack.quantity == 1, "generated weapons never stack");
            }
        check(weaponStacks == 2, "both generated weapons occupy separate inventory entries");

        // Capacity failures are atomic: materials are restored and no output appears.
        terra::app::GameSession capacitySession(data, fixture.items, fixture.balance);
        capacitySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(capacitySession.character(), "travel_cauldron", 1),
            "capacity session has a cauldron");
        capacitySession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(capacitySession.character(), "spirit_ginseng", 2),
            "capacity session receives ginseng");
        check(addItemToCharacter(capacitySession.character(), "spirit_stone_shard", 2),
            "capacity session receives shards");
        const int ginsengBefore = inventoryQuantity(capacitySession.character(), "spirit_ginseng");
        const int shardBefore = inventoryQuantity(capacitySession.character(), "spirit_stone_shard");
        const double hoursBeforeFailure = capacitySession.state().hoursIntoDay;
        capacitySession.character().inventory.maximumWeight = 0.0;
        const auto capacityResult = capacitySession.craft(stackRequest);
        check(!capacityResult.valid, "inventory capacity failure is reported as invalid");
        check(capacityResult.error.find("too full") != std::string::npos,
            "inventory capacity failure reports a useful error");
        check(inventoryQuantity(capacitySession.character(), "spirit_ginseng") == ginsengBefore,
            "capacity failure restores consumed materials");
        check(inventoryQuantity(capacitySession.character(), "spirit_stone_shard") == shardBefore,
            "capacity failure restores every consumed material");
        check(capacitySession.state().crafting.craftedItems.empty(),
            "capacity failure does not create a crafted item");
        checkNear(capacitySession.state().hoursIntoDay, hoursBeforeFailure, 1.0e-12,
            "capacity failure does not advance the clock");

        // Ownership and malformed requests do not consume materials or grant output.
        terra::app::GameSession emptySession(data, fixture.items, fixture.balance);
        emptySession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(emptySession.character(), "travel_cauldron", 1),
            "empty session has a cauldron");
        emptySession.state().currentTownId = "azure_cloud_city";
        const int initialStacks = static_cast<int>(emptySession.character().inventory.stacks.size());
        const auto missingMaterials = emptySession.craft(stackRequest);
        check(!missingMaterials.valid, "missing materials are reported as invalid");
        check(missingMaterials.error.find("Not enough") != std::string::npos,
            "missing materials report the missing item");
        check(static_cast<int>(emptySession.character().inventory.stacks.size()) == initialStacks,
            "missing materials do not mutate the inventory");
        check(emptySession.state().crafting.craftedItems.empty(),
            "missing materials do not create output");
        terra::core::CraftRequest unknownRequest = stackRequest;
        unknownRequest.schematicId = "missing_schematic";
        const auto unknownCraft = emptySession.craft(unknownRequest);
        check(!unknownCraft.valid && unknownCraft.error.find("Unknown schematic") !=
            std::string::npos, "unknown schematic requests fail before mutation");
        check(emptySession.state().crafting.craftedItems.empty(),
            "unknown schematic requests do not create output");
    }

    // ---------------------------------------------------------------------
    // Alchemy minigame scoring, thresholds, and backlash
    // ---------------------------------------------------------------------
    {
        const auto finishWithFocus = [](double focus) {
            terra::core::AlchemyParameters parameters;
            parameters.durationSeconds = 1.0;
            parameters.failureThreshold = 0.5;
            parameters.materialPurity = 0.8;
            parameters.qiControl = 1.0;
            parameters.fireAffinity = 1.0;
            terra::systems::AlchemyMinigame game;
            game.begin(parameters);
            game.update(focus, true);
            game.update(1.0 - focus, false);
            return game.finish();
        };
        const auto below = finishWithFocus(0.499);
        const auto exact = finishWithFocus(0.500);
        const auto above = finishWithFocus(0.501);
        checkNear(below.focusScore, 0.499, 1.0e-9, "focus ratio 0.499 is measured exactly");
        checkNear(exact.focusScore, 0.500, 1.0e-9, "focus ratio 0.500 is measured exactly");
        checkNear(above.focusScore, 0.501, 1.0e-9, "focus ratio 0.501 is measured exactly");
        check(!below.success, "focus below 0.50 fails");
        check(exact.success, "focus exactly 0.50 succeeds");
        check(above.success, "focus above 0.50 succeeds");

        const auto lowFocus = finishWithFocus(0.2);
        const auto highFocus = finishWithFocus(0.9);
        check(highFocus.purity > lowFocus.purity,
            "higher focus raises alchemy purity monotonically");
        check(highFocus.gradeValue > lowFocus.gradeValue,
            "higher focus raises alchemy grade value monotonically");
        check(lowFocus.purity >= 0.0 && lowFocus.purity <= 1.0,
            "alchemy purity stays in the configured range");
        check(highFocus.gradeValue >= 0.0 && highFocus.gradeValue <= 1.0,
            "alchemy grade value stays in the configured range");
        check(finishWithFocus(0.0).purity >= 0.0 &&
            finishWithFocus(1.0).purity <= 1.0,
            "alchemy bounds produce valid purity values");

        // Volatility and stability change the configured focus window.
        const auto* schematic = data.crafting().schematic("qi_gathering_pill");
        check(schematic != nullptr, "alchemy parameter fixture schematic exists");
        if (schematic) {
            terra::core::Batch volatileBatch = makeTestBatch({{"volatility", 5.0}});
            terra::core::Batch stableBatch = makeTestBatch({{"stabilizing", 5.0}});
            const auto volatileParameters = terra::systems::alchemyParametersFromBatch(
                volatileBatch, *schematic, 1.0, 1.0, 0.0, 0.0);
            const auto stableParameters = terra::systems::alchemyParametersFromBatch(
                stableBatch, *schematic, 1.0, 1.0, 0.0, 0.0);
            check(volatileParameters.focusRadius < stableParameters.focusRadius,
                "volatility narrows the alchemy focus radius");
            check(volatileParameters.focusSpeed > stableParameters.focusSpeed,
                "volatility increases alchemy focus speed");
            check(volatileParameters.jitter > stableParameters.jitter,
                "volatility increases alchemy jitter");
            check(stableParameters.focusRadius > volatileParameters.focusRadius &&
                stableParameters.jitter < volatileParameters.jitter,
                "stability widens and steadies the alchemy focus window");
            checkNear(volatileParameters.materialPurity, 0.8, 1.0e-9,
                "alchemy parameters carry material purity");
            checkNear(volatileParameters.difficulty, schematic->difficulty, 1.0e-9,
                "alchemy parameters carry schematic difficulty");
            checkNear(volatileParameters.qiControl, 1.0, 1.0e-9,
                "alchemy parameters carry Qi Control separately");
            checkNear(volatileParameters.fireAffinity, 1.0, 1.0e-9,
                "alchemy parameters carry Fire affinity separately");

            terra::core::Batch toxicBatch = makeTestBatch({{"toxicity", 2.0},
                {"spiritualDensity", 4.0}});
            const auto toxicParameters = terra::systems::alchemyParametersFromBatch(
                toxicBatch, *schematic, 1.0, 1.0, 0.0, 0.0);
            checkNear(toxicParameters.materialToxicity, 2.0, 1.0e-9,
                "alchemy parameters carry material toxicity");
            checkNear(toxicParameters.spiritualDensity, 4.0, 1.0e-9,
                "alchemy parameters carry material spiritual density");
        }

        // Attribute factors affect only their configured purity channel.
        const auto runWithAttributes = [](double qiControl, double fireAffinity) {
            terra::core::AlchemyParameters parameters;
            parameters.durationSeconds = 1.0;
            parameters.failureThreshold = 0.5;
            parameters.materialPurity = 0.8;
            parameters.qiControl = qiControl;
            parameters.fireAffinity = fireAffinity;
            terra::systems::AlchemyMinigame game;
            game.begin(parameters);
            game.update(0.8, true);
            game.update(0.2, false);
            return game.finish();
        };
        const auto mundane = runWithAttributes(0.0, 0.0);
        const auto skilled = runWithAttributes(10.0, 10.0);
        checkNear(skilled.focusScore, mundane.focusScore, 1.0e-9,
            "Qi Control and Fire affinity do not change cursor focus");
        check(skilled.purity > mundane.purity,
            "Qi Control and Fire affinity raise alchemy purity through their configured factor");

        // High instability backlashes on failure; low instability does not.
        terra::core::AlchemyParameters unstable;
        unstable.durationSeconds = 1.0;
        unstable.failureThreshold = 0.5;
        unstable.volatility = 3.0;
        unstable.materialToxicity = 1.0;
        unstable.stability = 0.5;
        terra::systems::AlchemyMinigame unstableGame;
        unstableGame.begin(unstable);
        unstableGame.update(0.2, true);
        unstableGame.update(0.8, false);
        const auto unstableResult = unstableGame.finish();
        check(!unstableResult.success, "unstable low-focus craft fails");
        check(unstableResult.backlash, "high instability triggers backlash on failure");
        check(!unstableResult.failureReason.empty(), "alchemy failure records an explanation");

        terra::core::AlchemyParameters calm;
        calm.durationSeconds = 1.0;
        calm.failureThreshold = 0.5;
        calm.volatility = 0.5;
        calm.materialToxicity = 0.0;
        calm.stability = 1.0;
        terra::systems::AlchemyMinigame calmGame;
        calmGame.begin(calm);
        calmGame.update(0.2, true);
        calmGame.update(0.8, false);
        const auto calmResult = calmGame.finish();
        check(!calmResult.success && !calmResult.backlash,
            "low instability failure does not trigger backlash");
    }

    // ---------------------------------------------------------------------
    // Auto-craft knowledge progression
    // ---------------------------------------------------------------------
    {
        terra::core::CraftingKnowledgeState knowledge;
        for (int index = 0; index < 9; ++index)
            craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 0.8, 0.8);
        check(!craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "qi_gathering_pill"),
            "nine successes do not unlock auto-craft");
        check(knowledge.autoCraft.at("qi_gathering_pill").successes == 9,
            "nine successes are recorded");
        craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 0.8, 0.8);
        check(craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "qi_gathering_pill"),
            "the tenth success unlocks auto-craft");
        check(knowledge.autoCraft.at("qi_gathering_pill").successes == 10,
            "the tenth success boundary is recorded");
        checkNear(craftingKnowledgeEngine.autoCraftEfficiency(knowledge, "qi_gathering_pill"),
            0.0, 1.0e-9, "unlock starts auto-craft at zero efficiency bonus");
        craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 0.9, 0.9);
        check(knowledge.autoCraft.at("qi_gathering_pill").successes == 11,
            "successes continue to accumulate after unlock");
        checkNear(craftingKnowledgeEngine.autoCraftEfficiency(knowledge, "qi_gathering_pill"),
            data.crafting().balance().autoCraftEfficiencyBonus, 1.0e-9,
            "the first post-unlock success adds the configured efficiency bonus");
        checkNear(craftingKnowledgeEngine.autoCraftFocus(knowledge, "qi_gathering_pill"),
            knowledge.autoCraft.at("qi_gathering_pill").averageFocus +
            knowledge.autoCraft.at("qi_gathering_pill").efficiency, 1.0e-9,
            "auto-craft focus uses the stored average plus efficiency");

        // Successes from different schematics never combine.
        for (int index = 0; index < 9; ++index)
            craftingKnowledgeEngine.recordSuccess(knowledge, "ember_tonic", 0.8, 0.8);
        check(!craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "ember_tonic"),
            "nine successes on another schematic do not inherit another unlock");
        check(craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "qi_gathering_pill"),
            "other-schematic progress does not alter the unlocked schematic");

        for (int index = 0; index < 40; ++index)
            craftingKnowledgeEngine.recordSuccess(knowledge, "qi_gathering_pill", 1.0, 1.0);
        check(craftingKnowledgeEngine.autoCraftEfficiency(knowledge, "qi_gathering_pill") <=
            data.crafting().balance().autoCraftMaximumEfficiency + 1.0e-9,
            "auto-craft efficiency respects its configured maximum");
        check(craftingKnowledgeEngine.autoCraftFocus(knowledge, "qi_gathering_pill") <= 1.0 + 1.0e-9,
            "auto-craft focus is capped at one");
        check(!craftingKnowledgeEngine.autoCraftUnlocked(knowledge, "unknown_schematic"),
            "unknown schematics report no auto-craft unlock");
        checkNear(craftingKnowledgeEngine.autoCraftFocus(knowledge, "unknown_schematic"),
            0.0, 1.0e-9, "unknown schematics report zero auto-craft focus");
    }

    // ---------------------------------------------------------------------
    // Forging minigame: smelt, hammer, rune, and quench
    // ---------------------------------------------------------------------
    {
        terra::core::SmeltParameters smelt;
        smelt.windowStart = 6200;
        smelt.windowEnd = 7400;
        smelt.contamination = 0.4;
        const auto inWindow = terra::systems::evaluateSmelt(smelt, 6800, 0.0, 0.0);
        const auto atStart = terra::systems::evaluateSmelt(smelt, 6200, 0.0, 0.0);
        const auto atEnd = terra::systems::evaluateSmelt(smelt, 7400, 0.0, 0.0);
        const auto early = terra::systems::evaluateSmelt(smelt, 6199, 0.0, 0.0);
        const auto late = terra::systems::evaluateSmelt(smelt, 7401, 0.0, 0.0);
        check(inWindow.inWindow, "smelt timeline accepts an in-window endpoint");
        check(atStart.inWindow && atEnd.inWindow,
            "smelt window boundaries are inclusive");
        check(early.early && !early.inWindow, "early smelt timing is reported");
        check(late.late && !late.inWindow, "late smelt timing is reported");
        checkNear(inWindow.compositionGain, 1.0, 1.0e-9,
            "correct smelt timing maximizes composition gain");
        checkNear(early.compositionGain, 0.4, 1.0e-9,
            "early smelt timing reduces composition gain");
        checkNear(late.compositionGain, 0.7, 1.0e-9,
            "late smelt timing partially reduces composition gain");
        checkNear(inWindow.impurity, 0.4 * 0.2, 1.0e-9,
            "correct smelt timing minimizes impurity");
        checkNear(early.impurity, 0.4, 1.0e-9, "early smelt leaves full contamination");
        checkNear(late.impurity, 0.4 * 1.5, 1.0e-9, "late smelt multiplies contamination");
        checkNear(early.slag, 0.4 * 0.5, 1.0e-9, "early smelt creates slag");
        check(late.essenceLoss > 0.0 && late.brittleness > 0.0,
            "late smelt burns essence and introduces brittleness");
        checkNear(inWindow.essenceLoss, 0.0, 1.0e-9,
            "correct smelt timing avoids essence loss");
        const auto clampedLow = terra::systems::evaluateSmelt(smelt, -100, 0.0, 0.0);
        const auto clampedHigh = terra::systems::evaluateSmelt(smelt, 999999, 0.0, 0.0);
        check(clampedLow.early, "out-of-range low smelt endpoints clamp safely");
        check(clampedHigh.late, "out-of-range high smelt endpoints clamp safely");

        terra::core::SmeltParameters widened = smelt;
        widened.fireWindowBonus = 100.0;
        widened.qiControlBonus = 50.0;
        const auto withoutAffinity = terra::systems::evaluateSmelt(widened, 6000, 0.0, 0.0);
        const auto withAffinity = terra::systems::evaluateSmelt(widened, 6000, 2.0, 1.0);
        check(withoutAffinity.early && withAffinity.inWindow,
            "Fire affinity and Qi Control widen the smelting window");
        check(!withAffinity.early, "widened smelting window accepts earlier timing");

        terra::core::HammerParameters hammer;
        hammer.requiredStrikes = 5;
        hammer.strength = 0.0;
        hammer.hardness = 0.5;
        hammer.toughness = 0.5;
        hammer.contamination = 0.2;
        const auto weakStrikes = terra::systems::evaluateHammer(hammer, 2, 0);
        const auto strongStrikes = terra::systems::evaluateHammer(hammer, 3, 0);
        checkNear(weakStrikes.score, 2.0 / 5.0, 1.0e-9,
            "hammer score is successful strikes over required strikes");
        check(!weakStrikes.success, "hammer scores below 0.5 fail");
        check(strongStrikes.success, "hammer scores at or above 0.5 succeed");
        check(strongStrikes.impurityRemoved > weakStrikes.impurityRemoved,
            "successful strikes remove more impurities");
        check(strongStrikes.hardnessGain > weakStrikes.hardnessGain,
            "successful strikes raise hardness");

        terra::core::HammerParameters strength = hammer;
        strength.strength = 10.0;
        const auto strong = terra::systems::evaluateHammer(strength, 3, 0);
        checkNear(strong.score, 1.0, 1.0e-9,
            "Strength reduces the required strike count");
        terra::core::HammerParameters rounding = hammer;
        rounding.requiredStrikes = 5;
        rounding.strength = 3.0;
        const auto rounded = terra::systems::evaluateHammer(rounding, 4, 0);
        checkNear(rounded.score, 1.0, 1.0e-9,
            "strength reduction rounds to the configured required strikes");

        const auto missed = terra::systems::evaluateHammer(hammer, 3, 2);
        check(missed.score < strongStrikes.score, "missed strikes reduce hammer score");
        check(missed.brittleness > 0.0, "missed strikes create brittleness");
        check(missed.structuralDamage > 0.0, "missed strikes damage structure");
        check(missed.impurityRemoved < strongStrikes.impurityRemoved,
            "missed strikes remove fewer impurities");

        terra::core::HammerParameters thresholdHammer;
        thresholdHammer.requiredStrikes = 10;
        thresholdHammer.strength = 0.0;
        const auto justBelow = terra::systems::evaluateHammer(thresholdHammer, 4, 0);
        const auto exactlyAt = terra::systems::evaluateHammer(thresholdHammer, 5, 0);
        const auto justAbove = terra::systems::evaluateHammer(thresholdHammer, 6, 0);
        check(!justBelow.success && exactlyAt.success && justAbove.success,
            "hammer success threshold is inclusive at exactly 0.5");
        checkNear(justBelow.score, 0.4, 1.0e-9, "hammer score below threshold is exact");
        checkNear(exactlyAt.score, 0.5, 1.0e-9, "hammer score at threshold is exact");
        checkNear(justAbove.score, 0.6, 1.0e-9, "hammer score above threshold is exact");

        // Rune compatibility, capacity, control, and fracture rules.
        terra::core::RuneParameters rune;
        rune.itemResonance = 3.0;
        rune.runeResonance = 3.0;
        rune.capacity = 2.0;
        rune.runeEssence = 1.0;
        rune.qiBinding = 0.9;
        const auto bound = terra::systems::evaluateRune(rune);
        check(bound.bound, "compatible rune resonance and capacity allow binding");
        check(!bound.fractured, "compatible rune binding does not fracture");
        checkNear(bound.integrity, 0.9, 1.0e-9,
            "rune integrity follows resonance compatibility and Qi control");

        terra::core::RuneParameters incompatible = rune;
        incompatible.runeResonance = 9.0;
        const auto incompatibleResult = terra::systems::evaluateRune(incompatible);
        check(!incompatibleResult.bound, "incompatible rune resonance rejects binding");
        check(incompatibleResult.failureReason.find("incompatible") != std::string::npos,
            "incompatible rune reports its failure reason");

        terra::core::RuneParameters overCapacity = rune;
        overCapacity.runeEssence = 3.0;
        const auto overCapacityResult = terra::systems::evaluateRune(overCapacity);
        check(!overCapacityResult.bound, "rune essence above capacity rejects binding");
        check(overCapacityResult.failureReason.find("capacity") != std::string::npos,
            "over-capacity rune reports its failure reason");

        terra::core::RuneParameters poorControl = rune;
        poorControl.qiBinding = 0.2;
        const auto poorControlResult = terra::systems::evaluateRune(poorControl);
        check(!poorControlResult.bound, "poor Qi channel control rejects binding");
        check(poorControlResult.failureReason.find("Qi channel") != std::string::npos,
            "poor Qi control reports its failure reason");

        terra::core::RuneParameters corrupted = rune;
        corrupted.corruption = 6.0;
        const auto corruptedResult = terra::systems::evaluateRune(corrupted);
        check(corruptedResult.fractured, "high corruption fractures a rune");

        // Quench timing and medium compatibility.
        terra::core::QuenchParameters quench;
        quench.timingAccuracy = 0.5;
        quench.mediumCompatibility = 0.8;
        quench.heatTolerance = 0.5;
        quench.hardness = 0.8;
        quench.elasticity = 0.6;
        quench.runeBinding = 0.7;
        const auto quenched = terra::systems::evaluateQuench(quench);
        check(!quenched.cracked, "acceptable quench timing does not crack the item");
        checkNear(quenched.hardnessLocked, 0.8 * 0.4, 1.0e-9,
            "quench locks hardness using timing times compatibility");
        checkNear(quenched.runeIntegrity, 0.7 * 0.4, 1.0e-9,
            "quench preserves rune integrity using the same score");

        terra::core::QuenchParameters badTiming = quench;
        badTiming.timingAccuracy = 0.1;
        const auto cracked = terra::systems::evaluateQuench(badTiming);
        check(cracked.cracked, "bad quench timing cracks the item");
        checkNear(cracked.hardnessLocked, 0.8 * (0.1 * 0.8), 1.0e-9,
            "bad timing locks less hardness");
        terra::core::QuenchParameters overquench = quench;
        overquench.timingAccuracy = 0.95;
        const auto overquenched = terra::systems::evaluateQuench(overquench);
        check(overquenched.overquenchPenalty > 0.0,
            "late quench timing applies an overquench penalty");
        checkNear(overquenched.elasticityLocked,
            quench.elasticity * (1.0 - (0.95 - 0.8) * 0.5), 1.0e-9,
            "overquench reduces locked elasticity by the configured penalty");
        terra::core::QuenchParameters volatileQuench = quench;
        volatileQuench.volatility = 20.0;
        volatileQuench.heatTolerance = 0.0;
        check(terra::systems::evaluateQuench(volatileQuench).cracked,
            "high volatility narrows the quench window until it cracks");

        // The combined forging state machine applies each phase once.
        terra::systems::ForgingMinigame forging;
        forging.begin();
        const auto firstSmelt = forging.smelt(smelt, 6800, 0.0, 0.0);
        check(forging.smeltDone(), "forging records the completed smelt phase");
        const auto replayedSmelt = forging.smelt(smelt, 0, 0.0, 0.0);
        checkNear(replayedSmelt.compositionGain, firstSmelt.compositionGain, 1.0e-9,
            "replaying a completed smelt phase cannot change its result");
        const auto firstHammer = forging.hammer(hammer, 5, 0);
        check(forging.hammerDone(), "forging records the completed hammer phase");
        const auto replayedHammer = forging.hammer(hammer, 0, 10);
        checkNear(replayedHammer.score, firstHammer.score, 1.0e-9,
            "replaying a completed hammer phase cannot duplicate its cost");
        const auto firstRune = forging.rune(rune);
        check(forging.runeDone() && firstRune.bound,
            "forging records the completed rune phase");
        const auto firstQuench = forging.quench(quench);
        check(forging.quenchDone() && !firstQuench.cracked,
            "forging records the completed quench phase");
        const auto completed = forging.finish(0.8, "B");
        check(completed.success, "a successful forged item passes every configured phase");
        check(completed.grade == "B", "forging result preserves the supplied grade");
        checkNear(completed.score, 0.8, 1.0e-9, "forging result records the quality score");
        check(completed.defects.empty(), "clean forging phases create no defects");

        terra::systems::ForgingMinigame failedForging;
        failedForging.begin();
        failedForging.smelt(smelt, 0, 0.0, 0.0);
        failedForging.hammer(hammer, 0, 0);
        const auto failed = failedForging.finish(0.9, "S");
        check(!failed.success, "failed forging phases cannot report a successful item");
        check(!failed.defects.empty(), "failed forging records at least one defect");
    }

    // ---------------------------------------------------------------------
    // Insight, Divine Sense, preview, and discovery
    // ---------------------------------------------------------------------
    {
        std::string error;
        terra::core::Batch batch;
        check(craftingEngine.buildBatch({{"spirit_ginseng", 2.0}, {"fire_pepper", 1.0}},
            batch, error), "preview fixture batch builds");
        const auto* schematic = data.crafting().schematic("qi_gathering_pill");
        check(schematic != nullptr, "preview fixture schematic exists");
        if (schematic) {
            const auto batchBefore = batch;
            const auto preview = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 2.0, 0.0);
            check(preview.family == schematic->family,
                "preview reports the schematic output family");
            checkNear(preview.fitEstimate, 0.8, 1.0e-9,
                "preview reports the supplied fit estimate");
            check(preview.fitLower <= preview.fitEstimate &&
                preview.fitUpper >= preview.fitEstimate,
                "preview fit range contains the estimate");
            check(preview.fitLower >= 0.0 && preview.fitUpper <= 1.0,
                "preview fit range stays in 0..1");
            checkNear(preview.predictedDifficulty, schematic->difficulty, 1.0e-9,
                "preview reports the schematic difficulty");
            for (const auto& [property, range] : schematic->targetProperties) {
                (void)range;
                check(preview.propertyRanges.contains(property),
                    "preview covers schematic property: " + property);
                const auto& estimate = preview.propertyRanges.at(property);
                check(estimate.first <= estimate.second,
                    "preview property range is ordered: " + property);
                const auto actual = batch.properties.find(property);
                if (actual != batch.properties.end()) {
                    check(actual->second >= estimate.first && actual->second <= estimate.second,
                        "preview property range contains the actual value: " + property);
                }
            }
            check(batch.composition == batchBefore.composition &&
                batch.traits == batchBefore.traits &&
                batch.properties == batchBefore.properties,
                "previewing a batch does not mutate it");

            const auto lowInsight = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 0.0, 0.0);
            const auto highInsight = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 20.0, 0.0);
            check(highInsight.confidence > lowInsight.confidence,
                "higher Insight increases prediction confidence");
            check(highInsight.fitUpper - highInsight.fitLower <
                lowInsight.fitUpper - lowInsight.fitLower,
                "higher Insight narrows the prediction range");
            check(craftingKnowledgeEngine.predictionConfidence(0.0) >= 0.0 &&
                craftingKnowledgeEngine.predictionConfidence(100.0) <= 1.0,
                "prediction confidence stays within 0..1");

            const auto noDivine = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 2.0, 0.0);
            const auto highDivine = craftingKnowledgeEngine.preview(batch, *schematic,
                0.8, 2.0, 10.0);
            check(noDivine.revealedTraits.empty(),
                "low Divine Sense does not reveal hidden traits");
            check(std::find(highDivine.revealedTraits.begin(), highDivine.revealedTraits.end(),
                "spiritualDensity") != highDivine.revealedTraits.end(),
                "high Divine Sense reveals hidden spiritual traits");
            check(!craftingKnowledgeEngine.revealsHiddenTraits(4.9),
                "Divine Sense below the configured reveal threshold remains hidden");
            check(craftingKnowledgeEngine.revealsHiddenTraits(5.0),
                "Divine Sense at the configured reveal threshold reveals traits");
        }

        const auto* ginseng = data.crafting().material("spirit_ginseng");
        check(ginseng != nullptr, "hidden-trait material is registered");
        if (ginseng) {
            const auto mundaneTraits = craftingKnowledgeEngine.visibleTraitIds(*ginseng, 0.0);
            const auto spiritualTraits = craftingKnowledgeEngine.visibleTraitIds(*ginseng, 10.0);
            check(std::find(mundaneTraits.begin(), mundaneTraits.end(), "spiritualDensity") ==
                mundaneTraits.end(), "hidden traits remain hidden at low Divine Sense");
            check(std::find(spiritualTraits.begin(), spiritualTraits.end(), "spiritualDensity") !=
                spiritualTraits.end(), "hidden traits are revealed at high Divine Sense");
            check(std::find(mundaneTraits.begin(), mundaneTraits.end(), "medicinal") !=
                mundaneTraits.end(), "visible traits remain visible");

            terra::core::CraftingKnowledgeState knowledge;
            craftingKnowledgeEngine.observeMaterial(knowledge, *ginseng, 0.0);
            check(std::find(knowledge.knownMaterials.begin(), knowledge.knownMaterials.end(),
                "spirit_ginseng") != knowledge.knownMaterials.end(),
                "observing a material records it as known");
            check(std::find(knowledge.observedMaterialTraits.begin(),
                knowledge.observedMaterialTraits.end(), "spirit_ginseng:spiritualDensity") ==
                knowledge.observedMaterialTraits.end(),
                "observation without Divine Sense does not record hidden traits");
            craftingKnowledgeEngine.observeMaterial(knowledge, *ginseng, 10.0);
            check(std::find(knowledge.observedMaterialTraits.begin(),
                knowledge.observedMaterialTraits.end(), "spirit_ginseng:spiritualDensity") !=
                knowledge.observedMaterialTraits.end(),
                "observation with Divine Sense records hidden traits");
            const auto observedCount = knowledge.observedMaterialTraits.size();
            craftingKnowledgeEngine.observeMaterial(knowledge, *ginseng, 10.0);
            check(knowledge.observedMaterialTraits.size() == observedCount,
                "repeated observation does not duplicate knowledge entries");
        }

        // Insight and Divine Sense do not change the underlying evaluator result.
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        request.insight = 1.0;
        request.divineSense = 1.0;
        const auto baseline = craftingEngine.evaluate(request);
        request.insight = 10.0;
        request.divineSense = 10.0;
        const auto predicted = craftingEngine.evaluate(request);
        check(baseline.fingerprint == predicted.fingerprint,
            "Insight and Divine Sense do not change the underlying fingerprint");
        check(baseline.item.stats == predicted.item.stats,
            "Insight and Divine Sense do not act as blanket stat multipliers");

        // Previewing through GameSession consumes nothing and grants no discovery.
        terra::app::GameSession previewSession(data, fixture.items, fixture.balance);
        previewSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(previewSession.character(), "spirit_ginseng", 2),
            "preview session receives ginseng");
        check(addItemToCharacter(previewSession.character(), "spirit_stone_shard", 2),
            "preview session receives shards");
        const int ginsengBefore = inventoryQuantity(previewSession.character(), "spirit_ginseng");
        const double hoursBefore = previewSession.state().hoursIntoDay;
        const auto previewResult = previewSession.previewCraft(request);
        check(previewResult.valid, "GameSession preview evaluates a valid request");
        check(inventoryQuantity(previewSession.character(), "spirit_ginseng") == ginsengBefore,
            "previewing does not consume materials");
        checkNear(previewSession.state().hoursIntoDay, hoursBefore, 1.0e-12,
            "previewing does not advance the shared clock");
        check(previewSession.state().crafting.knowledge.discoveredSchematics.empty(),
            "previewing does not grant schematic discovery");
        check(previewSession.state().crafting.craftedItems.empty(),
            "previewing does not create an item instance");

        // Successful and failed experiments are recorded distinctly.
        terra::app::GameSession experimentSession(data, fixture.items, fixture.balance);
        experimentSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(experimentSession.character(), "travel_cauldron", 1),
            "experiment session has a cauldron");
        experimentSession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(experimentSession.character(), "spirit_ginseng", 6),
            "experiment session receives ginseng");
        check(addItemToCharacter(experimentSession.character(), "spirit_stone_shard", 6),
            "experiment session receives shards");
        check(addItemToCharacter(experimentSession.character(), "spring_water", 10),
            "experiment session receives spring water");
        const auto successCraft = experimentSession.craft(request);
        check(successCraft.success, "experiment success fixture crafts");
        const auto& successKnowledge = experimentSession.state().crafting.knowledge;
        check(!successKnowledge.experiments.empty(),
            "a successful craft records an experiment");
        if (!successKnowledge.experiments.empty()) {
            const auto& record = successKnowledge.experiments.front();
            check(record.schematicId == request.schematicId,
                "experiment record stores the schematic");
            check(record.fingerprint == successCraft.fingerprint,
                "experiment record stores the fingerprint");
            check(record.success, "successful experiment is marked successful");
            check(!record.explanation.empty(), "successful experiment stores an explanation");
            check(!record.family.empty(), "successful experiment stores the output family");
        }
        const auto experimentsAfterSuccess = successKnowledge.experiments.size();
        const auto repeatedCraft = experimentSession.craft(request);
        check(repeatedCraft.success, "repeated experiment fixture crafts");
        check(experimentSession.state().crafting.knowledge.experiments.size() ==
            experimentsAfterSuccess, "identical experiments do not duplicate knowledge entries");
        const int successesBeforeFailure =
            experimentSession.state().crafting.knowledge.autoCraft.contains(request.schematicId)
            ? experimentSession.state().crafting.knowledge.autoCraft.at(
                request.schematicId).successes : 0;

        // A failed attempt records a failure explanation and never counts toward auto-craft.
        terra::core::CraftRequest failedRequest = request;
        failedRequest.lots = {{"spring_water", 10.0}};
        const auto failedCraft = experimentSession.craft(failedRequest);
        check(failedCraft.valid && !failedCraft.success, "failure experiment resolves as a failure");
        check(std::find(failedCraft.byproducts.begin(), failedCraft.byproducts.end(),
            "impure_powder") != failedCraft.byproducts.end(),
            "failed alchemy processing records its configured byproduct");
        check(inventoryQuantity(experimentSession.character(), "impure_powder") >= 1,
            "failed alchemy processing returns its byproduct to the inventory");
        const auto& failedKnowledge = experimentSession.state().crafting.knowledge;
        bool foundFailure = false;
        for (const auto& record : failedKnowledge.experiments) {
            if (record.fingerprint != failedCraft.fingerprint) continue;
            foundFailure = true;
            check(!record.success, "failed experiment is marked unsuccessful");
            check(!record.explanation.empty(), "failed experiment stores a failure explanation");
        }
        check(foundFailure, "failed experiment is recorded");
        const int successesAfterFailure =
            failedKnowledge.autoCraft.contains(request.schematicId)
            ? failedKnowledge.autoCraft.at(request.schematicId).successes : 0;
        check(successesAfterFailure == successesBeforeFailure,
            "failed crafts do not add auto-craft successes");

        // The world evaluator can resolve an undiscovered schematic.
        terra::core::CraftingKnowledgeState freshKnowledge;
        check(!craftingKnowledgeEngine.knowsSchematic(freshKnowledge, request.schematicId),
            "unlearned schematics remain unknown to the player");
        check(craftingEngine.evaluate(request).valid,
            "the world evaluator can still resolve an unlearned schematic");
        craftingKnowledgeEngine.discoverSchematic(freshKnowledge, request.schematicId);
        check(craftingKnowledgeEngine.knowsSchematic(freshKnowledge, request.schematicId),
            "discovery teaches a schematic to the player");
        const auto discoveredCount = freshKnowledge.discoveredSchematics.size();
        craftingKnowledgeEngine.discoverSchematic(freshKnowledge, request.schematicId);
        check(freshKnowledge.discoveredSchematics.size() == discoveredCount,
            "repeated discovery does not duplicate schematic entries");
    }

    // ---------------------------------------------------------------------
    // Knowledge checkpoints and death rollback policy
    // ---------------------------------------------------------------------
    {
        check(!data.crafting().schematics().empty(),
            "world schematic definitions are separate from player knowledge");
        terra::core::CraftingState crafting;
        crafting.knowledge.discoveredSchematics = {"qi_gathering_pill"};
        crafting.knowledge.observedMaterialTraits = {"spirit_ginseng:medicinal"};
        crafting.knowledge.knownMaterials = {"spirit_ginseng"};
        terra::core::ExperimentRecord checkpointExperiment;
        checkpointExperiment.schematicId = "qi_gathering_pill";
        checkpointExperiment.fingerprint = "checkpoint_fingerprint";
        checkpointExperiment.success = true;
        checkpointExperiment.explanation = "checkpoint success";
        crafting.knowledge.experiments.push_back(checkpointExperiment);
        terra::core::AutoCraftProgress checkpointProgress;
        checkpointProgress.successes = 4;
        checkpointProgress.averageFocus = 0.7;
        checkpointProgress.averageQuality = 0.6;
        checkpointProgress.efficiency = 0.0;
        checkpointProgress.unlocked = false;
        crafting.knowledge.autoCraft["qi_gathering_pill"] = checkpointProgress;
        crafting.knowledge.alchemyLevel = 3;
        crafting.knowledge.forgingLevel = 2;
        crafting.knowledge.alchemyExperience = 12.5;
        crafting.knowledge.forgingExperience = 8.0;

        craftingKnowledgeEngine.saveCheckpoint(crafting);
        check(crafting.checkpointKnowledge.discoveredSchematics ==
            crafting.knowledge.discoveredSchematics,
            "checkpoint snapshots discovered schematics");
        check(crafting.checkpointKnowledge.observedMaterialTraits ==
            crafting.knowledge.observedMaterialTraits,
            "checkpoint snapshots observed traits");
        check(crafting.checkpointKnowledge.experiments.size() == 1,
            "checkpoint snapshots experiment history");
        check(crafting.checkpointKnowledge.autoCraft.at("qi_gathering_pill").successes == 4,
            "checkpoint snapshots auto-craft progress");

        // Discover and learn after the checkpoint, then die/rollback.
        crafting.knowledge.discoveredSchematics.push_back("ember_tonic");
        crafting.knowledge.observedMaterialTraits.push_back("fire_pepper:fireResonance");
        terra::core::ExperimentRecord postCheckpointExperiment;
        postCheckpointExperiment.schematicId = "ember_tonic";
        postCheckpointExperiment.fingerprint = "post_checkpoint_fingerprint";
        postCheckpointExperiment.success = true;
        crafting.knowledge.experiments.push_back(postCheckpointExperiment);
        crafting.knowledge.autoCraft["ember_tonic"].successes = 8;
        crafting.knowledge.autoCraft["qi_gathering_pill"].successes = 9;
        crafting.knowledge.alchemyLevel = 7;
        craftingKnowledgeEngine.restoreCheckpoint(crafting);
        check(std::find(crafting.knowledge.discoveredSchematics.begin(),
            crafting.knowledge.discoveredSchematics.end(), "ember_tonic") ==
            crafting.knowledge.discoveredSchematics.end(),
            "rollback removes schematics discovered after the checkpoint");
        check(std::find(crafting.knowledge.observedMaterialTraits.begin(),
            crafting.knowledge.observedMaterialTraits.end(), "fire_pepper:fireResonance") ==
            crafting.knowledge.observedMaterialTraits.end(),
            "rollback removes traits observed after the checkpoint");
        check(crafting.knowledge.experiments.size() == 1,
            "rollback removes experiments recorded after the checkpoint");
        check(crafting.knowledge.autoCraft.at("qi_gathering_pill").successes == 4,
            "rollback restores auto-craft progress present at the checkpoint");
        check(!crafting.knowledge.autoCraft.contains("ember_tonic"),
            "rollback removes auto-craft progress started after the checkpoint");
        check(crafting.knowledge.alchemyLevel == 3 && crafting.knowledge.forgingLevel == 2,
            "rollback restores crafting levels present at the checkpoint");
        check(std::find(crafting.knowledge.discoveredSchematics.begin(),
            crafting.knowledge.discoveredSchematics.end(), "qi_gathering_pill") !=
            crafting.knowledge.discoveredSchematics.end(),
            "rollback keeps schematics present at the checkpoint");
        check(crafting.knowledge.experiments.front().fingerprint == "checkpoint_fingerprint",
            "rollback keeps the checkpoint experiment record");

        // Save/load preserves live knowledge; rollback remains a separate policy.
        terra::core::CraftingState liveCrafting;
        liveCrafting.knowledge.discoveredSchematics = {"qi_gathering_pill", "ember_tonic"};
        liveCrafting.knowledge.autoCraft["qi_gathering_pill"].successes = 11;
        liveCrafting.knowledge.autoCraft["qi_gathering_pill"].unlocked = true;
        liveCrafting.knowledge.autoCraft["qi_gathering_pill"].efficiency = 0.05;
        liveCrafting.checkpointKnowledge.discoveredSchematics = {"qi_gathering_pill"};
        const auto liveFresh = liveCrafting.knowledge.discoveredSchematics;
        const auto checkpointFresh = liveCrafting.checkpointKnowledge.discoveredSchematics;
        check(liveFresh.size() == 2 && checkpointFresh.size() == 1,
            "live knowledge and checkpoint knowledge are stored separately");
        craftingKnowledgeEngine.restoreCheckpoint(liveCrafting);
        check(liveCrafting.knowledge.discoveredSchematics.size() == 1,
            "restoring a checkpoint does not retain post-checkpoint live knowledge");

        // Item existence and recipe knowledge are independent.
        terra::core::CraftingState itemKnowledge;
        terra::core::CraftedItemInstance item;
        item.instanceId = "crafted_identity_test";
        item.fingerprint = "identity_test_fingerprint";
        item.family = "pill";
        itemKnowledge.craftedItems.push_back(item);
        check(itemKnowledge.craftedItems.size() == 1,
            "a crafted item exists independently of recipe knowledge");
        check(!craftingKnowledgeEngine.knowsSchematic(itemKnowledge.knowledge,
            "qi_gathering_pill"), "item existence does not imply recipe knowledge");
    }

    // ---------------------------------------------------------------------
    // Save/load and legacy compatibility
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        request.creatorId = "Save Tester";
        const auto crafted = craftingEngine.evaluate(request);
        check(crafted.valid && crafted.success, "save round-trip fixture crafts");
        std::string error;
        terra::core::Batch pausedBatch;
        check(craftingEngine.buildBatch(request.lots, pausedBatch, error),
            "save round-trip paused batch builds");
        const auto* grind = data.crafting().process("grind");
        check(grind != nullptr, "save round-trip first process exists");
        if (grind)
            check(craftingEngine.applyOperation(pausedBatch, *grind, request.plan.scores, 1.0,
                error), "save round-trip paused batch applies its first operation");

        terra::core::PausedBatch paused;
        paused.schematicId = request.schematicId;
        paused.domain = request.domain;
        paused.lots = request.lots;
        paused.plan = request.plan;
        paused.nextOperation = 1;
        paused.batch = pausedBatch;
        paused.scores = request.plan.scores;

        terra::core::GameState state;
        state.hasCharacter = true;
        state.character.name = "Craft Saver";
        state.character.raceId = "human";
        state.hoursIntoDay = 7.5;
        state.crafting.craftedItems.push_back(crafted.item);
        state.crafting.pausedBatches.push_back(paused);
        state.crafting.nextInstanceNumber = 7;
        state.crafting.knowledge.discoveredSchematics = {"qi_gathering_pill"};
        state.crafting.knowledge.observedMaterialTraits = {"spirit_ginseng:medicinal"};
        state.crafting.knowledge.knownMaterials = {"spirit_ginseng"};
        terra::core::ExperimentRecord experiment;
        experiment.schematicId = request.schematicId;
        experiment.family = crafted.family;
        experiment.fingerprint = crafted.fingerprint;
        experiment.success = true;
        experiment.explanation = "intended";
        state.crafting.knowledge.experiments.push_back(experiment);
        terra::core::AutoCraftProgress progress;
        progress.successes = 10;
        progress.averageFocus = 0.77;
        progress.averageQuality = 0.66;
        progress.efficiency = 0.05;
        progress.unlocked = true;
        state.crafting.knowledge.autoCraft[request.schematicId] = progress;
        state.crafting.knowledge.alchemyLevel = 4;
        state.crafting.knowledge.forgingLevel = 3;
        state.crafting.knowledge.alchemyExperience = 42.5;
        state.crafting.knowledge.forgingExperience = 17.25;
        state.crafting.checkpointKnowledge.discoveredSchematics = {"qi_gathering_pill"};
        state.crafting.evaluatorVersion = 7;

        std::filesystem::path savedPath;
        {
            TempFile temp("terra_crafting_roundtrip");
            savedPath = temp.path;
            std::string saveError;
            check(terra::systems::SaveManager::save(state, temp.string(), saveError),
                "crafting save succeeds: " + saveError);
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, temp.string(), loadError),
                "crafting save loads: " + loadError);
            check(loaded.crafting.craftedItems.size() == 1,
                "crafting instances survive save/load");
            check(loaded.crafting.evaluatorVersion == 7,
                "crafting evaluator version survives save/load");
            if (!loaded.crafting.craftedItems.empty()) {
                const auto& loadedItem = loaded.crafting.craftedItems.front();
                check(loadedItem.fingerprint == crafted.item.fingerprint,
                    "crafted fingerprint survives save/load");
                check(loadedItem.stats == crafted.item.stats,
                    "crafted stats are not rerolled on load");
                check(loadedItem.properties == crafted.item.properties,
                    "crafted properties survive save/load");
                check(loadedItem.traits == crafted.item.traits,
                    "crafted traits survive save/load");
                check(loadedItem.defects == crafted.item.defects,
                    "crafted defects survive save/load");
                check(loadedItem.processHistory == crafted.item.processHistory,
                    "crafted process history survives save/load");
                check(loadedItem.creatorId == crafted.item.creatorId,
                    "crafted creator survives save/load");
                check(loadedItem.durability == crafted.item.durability &&
                    loadedItem.maximumDurability == crafted.item.maximumDurability,
                    "crafted durability survives save/load");
                check(loadedItem.qualityGrade == crafted.item.qualityGrade &&
                    loadedItem.family == crafted.item.family &&
                    loadedItem.templateId == crafted.item.templateId,
                    "crafted identity survives save/load");
            }
            check(loaded.crafting.pausedBatches.size() == 1,
                "paused batches survive save/load");
            if (!loaded.crafting.pausedBatches.empty()) {
                const auto& loadedPaused = loaded.crafting.pausedBatches.front();
                check(loadedPaused.schematicId == paused.schematicId &&
                    loadedPaused.domain == paused.domain,
                    "paused batch identity survives save/load");
                check(loadedPaused.nextOperation == paused.nextOperation,
                    "paused batch next operation survives save/load");
                check(loadedPaused.plan.operations == paused.plan.operations,
                    "paused batch process order survives save/load");
                check(loadedPaused.lots.size() == paused.lots.size(),
                    "paused batch material lots survive save/load");
                check(loadedPaused.batch.processHistory == paused.batch.processHistory,
                    "paused batch process history survives save/load");
                checkNear(loadedPaused.batch.mass, paused.batch.mass, 1.0e-9,
                    "paused batch mass survives save/load");
                checkNear(loadedPaused.scores.accuracy, paused.scores.accuracy, 1.0e-12,
                    "paused batch execution scores survive save/load");
                const auto resumed = craftingEngine.resume(loadedPaused, 1.0);
                check(resumed.valid, "loaded paused batch resumes");
                check(resumed.batch.processHistory == crafted.batch.processHistory,
                    "loaded paused batch does not replay completed operations");
                check(resumed.fingerprint == crafted.fingerprint,
                    "loaded paused batch resumes to the same result");
            }
            check(loaded.crafting.nextInstanceNumber == 7,
                "next instance number survives save/load");
            check(loaded.crafting.knowledge.discoveredSchematics ==
                state.crafting.knowledge.discoveredSchematics,
                "discovered schematics survive save/load");
            check(loaded.crafting.knowledge.observedMaterialTraits ==
                state.crafting.knowledge.observedMaterialTraits,
                "observed traits survive save/load");
            check(loaded.crafting.knowledge.knownMaterials ==
                state.crafting.knowledge.knownMaterials,
                "known materials survive save/load");
            check(loaded.crafting.knowledge.experiments.size() == 1,
                "experiment history survives save/load");
            if (!loaded.crafting.knowledge.experiments.empty()) {
                check(loaded.crafting.knowledge.experiments.front().fingerprint ==
                    experiment.fingerprint,
                    "experiment fingerprints survive save/load");
                check(loaded.crafting.knowledge.experiments.front().explanation ==
                    experiment.explanation,
                    "experiment explanations survive save/load");
            }
            check(loaded.crafting.knowledge.autoCraft.contains(request.schematicId),
                "auto-craft progress survives save/load");
            if (loaded.crafting.knowledge.autoCraft.contains(request.schematicId)) {
                const auto& loadedProgress =
                    loaded.crafting.knowledge.autoCraft.at(request.schematicId);
                check(loadedProgress.successes == progress.successes &&
                    loadedProgress.unlocked == progress.unlocked,
                    "auto-craft successes and unlock survive save/load");
                checkNear(loadedProgress.averageFocus, progress.averageFocus, 1.0e-12,
                    "auto-craft average focus survives save/load");
                checkNear(loadedProgress.averageQuality, progress.averageQuality, 1.0e-12,
                    "auto-craft average quality survives save/load");
                checkNear(loadedProgress.efficiency, progress.efficiency, 1.0e-12,
                    "auto-craft efficiency survives save/load");
            }
            check(loaded.crafting.knowledge.alchemyLevel == 4 &&
                loaded.crafting.knowledge.forgingLevel == 3,
                "crafting levels survive save/load");
            checkNear(loaded.crafting.knowledge.alchemyExperience, 42.5, 1.0e-12,
                "alchemy experience survives save/load");
            checkNear(loaded.crafting.knowledge.forgingExperience, 17.25, 1.0e-12,
                "forging experience survives save/load");
            check(loaded.crafting.checkpointKnowledge.discoveredSchematics ==
                state.crafting.checkpointKnowledge.discoveredSchematics,
                "checkpoint knowledge survives save/load");
            checkNear(loaded.hoursIntoDay, 7.5, 1.0e-12,
                "shared clock state survives save/load");
        }
        std::error_code removalError;
        check(!std::filesystem::exists(savedPath, removalError),
            "temporary save file is removed after the round-trip test");

        // Legacy schema-v1 saves receive safe empty crafting state.
        {
            TempFile legacy("terra_crafting_legacy");
            json legacyRoot = {
                {"schemaVersion", 1},
                {"hasCharacter", true},
                {"character", {{"name", "Legacy Crafter"}, {"raceId", "human"},
                    {"attributes", json::object()}, {"cultivation", json::object()}}}
            };
            std::ofstream output(legacy.path);
            output << legacyRoot.dump(2);
            output.close();
            terra::core::GameState loaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(loaded, legacy.string(), loadError),
                "legacy save loads with crafting defaults: " + loadError);
            check(loaded.crafting.craftedItems.empty(),
                "legacy save receives empty crafted items");
            check(loaded.crafting.pausedBatches.empty(),
                "legacy save receives empty paused batches");
            check(loaded.crafting.knowledge.discoveredSchematics.empty() &&
                loaded.crafting.knowledge.experiments.empty(),
                "legacy save receives empty crafting knowledge");
            check(loaded.crafting.nextInstanceNumber == 1,
                "legacy save receives a safe next instance number");
        }

        // Unsupported future schema versions fail explicitly.
        {
            TempFile future("terra_crafting_future");
            json futureRoot = {
                {"schemaVersion", terra::systems::SaveManager::SchemaVersion + 1},
                {"hasCharacter", true},
                {"character", {{"name", "Future"}, {"raceId", "human"}}}
            };
            std::ofstream output(future.path);
            output << futureRoot.dump(2);
            output.close();
            terra::core::GameState loaded;
            std::string loadError;
            check(!terra::systems::SaveManager::load(loaded, future.string(), loadError),
                "future save schema versions are rejected");
            check(loadError.find("Unsupported") != std::string::npos,
                "future save rejection reports an unsupported schema");
        }

        // Truncated crafting data fails without a partial success state.
        {
            TempFile truncated("terra_crafting_truncated");
            {
                std::ofstream output(truncated.path);
                output << "{\"schemaVersion\":3,\"crafting\":";
            }
            terra::core::GameState loaded;
            loaded.hasCharacter = true;
            loaded.character.name = "Sentinel";
            const std::string sentinel = loaded.character.name;
            std::string loadError;
            check(!terra::systems::SaveManager::load(loaded, truncated.string(), loadError),
                "truncated crafting save data is rejected");
            check(!loadError.empty(), "truncated crafting save data reports an error");
            check(loaded.character.name == sentinel,
                "failed load does not produce a partial success state");
        }
    }

    // ---------------------------------------------------------------------
    // Domain integration and shared-clock behavior
    // ---------------------------------------------------------------------
    {
        terra::core::CraftRequest request;
        request.schematicId = "qi_gathering_pill";
        request.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};

        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(session.character(), "travel_cauldron", 1),
            "domain session has a cauldron");
        session.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(session.character(), "spirit_ginseng", 2),
            "domain session receives ginseng");
        check(addItemToCharacter(session.character(), "spirit_stone_shard", 2),
            "domain session receives shards");
        request.creatorId = session.character().name;
        const int ginsengBefore = inventoryQuantity(session.character(), "spirit_ginseng");
        const int shardBefore = inventoryQuantity(session.character(), "spirit_stone_shard");
        const double hoursBefore = session.state().hoursIntoDay;
        double npcHungerBefore = 0.0;
        if (!session.state().world.npcs.empty())
            npcHungerBefore = session.state().world.npcs.front().character.needs.hunger;
        const auto crafted = session.craft(request);
        check(crafted.valid && crafted.success, "GameSession crafting command succeeds");
        check(inventoryQuantity(session.character(), "spirit_ginseng") == ginsengBefore - 1,
            "crafting consumes exactly the intended ginseng quantity");
        check(inventoryQuantity(session.character(), "spirit_stone_shard") == shardBefore - 1,
            "crafting consumes exactly the intended shard quantity");
        check(inventoryQuantity(session.character(), "qi_pill") == 1,
            "crafting adds exactly one produced pill");
        check(session.state().crafting.craftedItems.size() == 1,
            "GameSession records exactly one crafted instance");
        check(session.craftedItem(crafted.item.instanceId) != nullptr,
            "crafted instance is queryable from the session");
        const auto* inventoryEntry = inventoryInstance(session.character(),
            crafted.item.instanceId);
        check(inventoryEntry != nullptr && inventoryEntry->itemId == "qi_pill",
            "crafted instance is present in the character inventory");
        const double expectedHours = (0.5 + 1.0 + 1.0) /
            session.physicalLaborSpeed();
        checkNear(session.state().hoursIntoDay, hoursBefore + expectedHours, 1.0e-9,
            "crafting advances the shared clock by process time scaled by labor speed");
        if (!session.state().world.npcs.empty())
            check(session.state().world.npcs.front().character.needs.hunger > npcHungerBefore,
                "crafting time advances clock-driven NPC needs");

        // Direct evaluator parity with the GameSession command path.
        terra::core::CraftRequest directRequest = request;
        directRequest.skillLevel = 1.0;
        directRequest.insight = 1.0;
        directRequest.divineSense = 1.0;
        directRequest.qiControl = 1.0;
        directRequest.fireAffinity = 1.0;
        const auto direct = craftingEngine.evaluate(directRequest);
        check(direct.fingerprint == crafted.fingerprint,
            "GameSession crafting produces the domain fingerprint");
        checkNear(direct.fit, crafted.fit, 1.0e-12,
            "GameSession crafting produces the domain fit score");
        check(direct.item.stats == crafted.item.stats,
            "GameSession crafting produces the domain generated stats");
        check(direct.batch.processHistory == crafted.batch.processHistory,
            "GameSession crafting produces the domain process history");

        // Invalid requests do not advance the clock or produce output.
        terra::app::GameSession invalidSession(data, fixture.items, fixture.balance);
        invalidSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(invalidSession.character(), "travel_cauldron", 1),
            "invalid session has a cauldron");
        invalidSession.state().currentTownId = "azure_cloud_city";
        const double invalidHoursBefore = invalidSession.state().hoursIntoDay;
        terra::core::CraftRequest badRequest = request;
        badRequest.schematicId = "missing_schematic";
        const auto bad = invalidSession.craft(badRequest);
        check(!bad.valid, "invalid crafting requests are rejected at the domain boundary");
        check(invalidSession.state().crafting.craftedItems.empty(),
            "invalid crafting requests create no output");
        checkNear(invalidSession.state().hoursIntoDay, invalidHoursBefore, 1.0e-12,
            "invalid crafting requests do not advance the clock");
        terra::core::CraftRequest missingMaterials = request;
        const auto missing = invalidSession.craft(missingMaterials);
        check(!missing.valid, "unowned materials are rejected at the domain boundary");
        check(invalidSession.state().crafting.craftedItems.empty(),
            "unowned material requests create no output");
        checkNear(invalidSession.state().hoursIntoDay, invalidHoursBefore, 1.0e-12,
            "unowned material requests do not advance the clock");

        // Previewing through the domain boundary never advances time.
        const double previewHoursBefore = session.state().hoursIntoDay;
        const auto preview = session.previewCraft(request);
        check(preview.valid, "GameSession preview returns a valid estimate");
        checkNear(session.state().hoursIntoDay, previewHoursBefore, 1.0e-12,
            "previewing through GameSession does not advance the clock");

        // Command path parity with direct crafting.
        terra::app::GameSession commandSession(data, fixture.items, fixture.balance);
        commandSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(commandSession.character(), "travel_cauldron", 1),
            "command session has a cauldron");
        commandSession.state().currentTownId = "azure_cloud_city";
        check(addItemToCharacter(commandSession.character(), "spirit_ginseng", 2),
            "command session receives ginseng");
        check(addItemToCharacter(commandSession.character(), "spirit_stone_shard", 2),
            "command session receives shards");
        terra::core::Command craftCommand;
        craftCommand.type = terra::core::CommandType::CraftItem;
        craftCommand.targetId = request.schematicId;
        craftCommand.craftingDomain = request.domain;
        craftCommand.materials = request.lots;
        craftCommand.operations = request.plan.operations;
        craftCommand.craftingScores = request.plan.scores;
        const double commandHoursBefore = commandSession.state().hoursIntoDay;
        const auto commandResult = commandSession.execute(craftCommand);
        check(commandResult.success, "CraftItem command completes through GameSession: " +
            commandResult.message);
        check(commandSession.state().crafting.craftedItems.size() == 1,
            "CraftItem command creates exactly one crafted instance");
        const double commandExpectedHours = (0.5 + 1.0 + 1.0) /
            commandSession.physicalLaborSpeed();
        checkNear(commandSession.state().hoursIntoDay,
            commandHoursBefore + commandExpectedHours,
            1.0e-9, "CraftItem command advances the shared clock once");

        // Checkpoint commands route through the session knowledge policy.
        terra::core::Command saveCheckpoint;
        saveCheckpoint.type = terra::core::CommandType::SaveCraftCheckpoint;
        check(session.execute(saveCheckpoint).success, "save-checkpoint command succeeds");
        session.state().crafting.knowledge.discoveredSchematics.push_back("ember_tonic");
        terra::core::Command restoreCheckpoint;
        restoreCheckpoint.type = terra::core::CommandType::RestoreCraftCheckpoint;
        check(session.execute(restoreCheckpoint).success, "restore-checkpoint command succeeds");
        check(std::find(session.state().crafting.knowledge.discoveredSchematics.begin(),
            session.state().crafting.knowledge.discoveredSchematics.end(), "ember_tonic") ==
            session.state().crafting.knowledge.discoveredSchematics.end(),
            "restore-checkpoint command rolls back post-checkpoint knowledge");

        // Session save/load preserves generated instance identity and stats.
        TempFile sessionSave("terra_crafting_session");
        session.setSavePath(sessionSave.string());
        std::string saveMessage;
        check(session.save(saveMessage), "crafting session saves: " + saveMessage);
        terra::app::GameSession reloaded(data, fixture.items, fixture.balance);
        reloaded.setSavePath(sessionSave.string());
        std::string loadMessage;
        check(reloaded.load(loadMessage), "crafting session loads: " + loadMessage);
        check(reloaded.state().crafting.craftedItems.size() == 1,
            "session load preserves crafted instance count");
        const auto* reloadedItem = reloaded.craftedItem(crafted.item.instanceId);
        check(reloadedItem != nullptr,
            "session load preserves crafted instance identity");
        if (reloadedItem) {
            check(reloadedItem->fingerprint == crafted.fingerprint,
                "session load preserves crafted fingerprint");
            check(reloadedItem->stats == crafted.item.stats,
                "session load does not reroll crafted stats");
            check(reloadedItem->durability == crafted.item.durability,
                "session load preserves crafted durability");
        }
    }

    {
        terra::systems::CharacterGenerator generator(data, fixture.items, fixture.balance);
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7001));
        terra::core::Command add;
        add.type = terra::core::CommandType::AddItem;
        add.targetId = "spear";
        add.amount = 3.0;
        check(session.execute(add).success, "three duplicate spears can be added");
        std::vector<std::string> ids;
        for (const auto& stack : session.character().inventory.stacks)
            if (stack.itemId == "spear") ids.push_back(stack.instanceId);
        check(ids.size() == 3, "duplicate spears become three inventory instances");
        check(ids.size() == 3 && ids[0] != ids[1] && ids[1] != ids[2] && ids[0] != ids[2],
            "duplicate spears receive unique instance identities");

        std::string error;
        check(session.equipment().equip(session.character(), "main_hand", ids[0], error),
            "first spear instance can be equipped: " + error);
        check(session.character().inventory.equipmentSlots["main_hand"] == ids[0],
            "equipment slot stores the equipped spear instance");
        check(session.character().inventory.equipmentSlots["main_hand"] != ids[1] &&
              session.character().inventory.equipmentSlots["main_hand"] != ids[2],
            "equipping one spear does not equip its duplicates");
        check(session.character().inventory.stackFor(ids[1])->durability ==
              fixture.items.items().at("spear").maximumDurability,
            "duplicate spears keep independent durability");
        check(session.character().inventory.stackFor(ids[1])->runes.empty(),
            "duplicate spears keep independent rune slots");

        session.character().inventory.stackFor(ids[0])->durability = 1;
        session.character().goldCoins = 100000;
        std::string repairMessage;
        check(session.equipment().repair(session.character(), ids[0], repairMessage),
            "repair targets only the selected spear instance: " + repairMessage);
        check(session.character().inventory.stackFor(ids[0])->durability ==
              fixture.items.items().at("spear").maximumDurability,
            "repaired instance is restored");
        check(session.character().inventory.stackFor(ids[1])->durability ==
              fixture.items.items().at("spear").maximumDurability,
            "repairing one duplicate does not alter another");

        session.character().inventory.add(fixture.items.items().at("flame_rune"), 1);
        std::string socketMessage;
        check(session.equipment().socketRune(session.character(), ids[0], "flame_rune",
            socketMessage), "rune can be socketed into one duplicate: " + socketMessage);
        check(session.character().inventory.stackFor(ids[0])->runes.size() == 1,
            "selected duplicate receives the rune");
        check(session.character().inventory.stackFor(ids[1])->runes.empty(),
            "other duplicates remain unsocketed");

        std::string sellMessage;
        check(session.towns().sell(session.character(), ids[2], 1, sellMessage),
            "selling one duplicate succeeds: " + sellMessage);
        check(session.character().inventory.stackFor(ids[2]) == nullptr,
            "sold duplicate is removed");
        check(session.character().inventory.stackFor(ids[0]) != nullptr &&
              session.character().inventory.stackFor(ids[1]) != nullptr,
            "selling one duplicate preserves the others");

        const auto instanceSave = std::filesystem::path(uniqueTempPath("terra_instance_roundtrip.json"));
        std::string saveError;
        check(terra::systems::SaveManager::save(session.state(), instanceSave.string(),
            saveError), "instance-aware inventory saves: " + saveError);
        terra::core::GameState instanceLoaded;
        std::string instanceLoadError;
        check(terra::systems::SaveManager::load(instanceLoaded, instanceSave.string(),
            instanceLoadError), "instance-aware inventory loads: " + instanceLoadError);
        check(instanceLoaded.character.inventory.stackFor(ids[0]) != nullptr &&
              instanceLoaded.character.inventory.stackFor(ids[1]) != nullptr,
            "save/load preserves separate duplicate instances");
        check(instanceLoaded.character.inventory.equipmentSlots["main_hand"] == ids[0],
            "save/load preserves the exact equipped instance");
        check(instanceLoaded.character.inventory.stackFor(ids[0])->runes.size() == 1 &&
              instanceLoaded.character.inventory.stackFor(ids[1])->runes.empty(),
            "save/load preserves per-instance rune state");
        std::error_code ignored;
        std::filesystem::remove(instanceSave, ignored);

        terra::core::GameState legacyInstanceState;
        legacyInstanceState.hasCharacter = true;
        legacyInstanceState.character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7002);
        legacyInstanceState.character.inventory = {};
        terra::core::InventoryStack legacySpear;
        legacySpear.itemId = "spear";
        legacySpear.quantity = 1;
        legacySpear.durability = 130;
        legacyInstanceState.character.inventory.stacks.push_back(legacySpear);
        legacyInstanceState.character.inventory.equipmentSlots["main_hand"] = "spear";
        const auto legacyInstancePath = std::filesystem::path(uniqueTempPath("terra_legacy_instance_migration.json"));
        std::string legacySaveError;
        check(terra::systems::SaveManager::save(legacyInstanceState,
            legacyInstancePath.string(), legacySaveError),
            "legacy instance state saves: " + legacySaveError);
        terra::app::GameSession migratedSession(data, fixture.items, fixture.balance);
        migratedSession.setSavePath(legacyInstancePath.string());
        std::string migratedLoadMessage;
        check(migratedSession.load(migratedLoadMessage),
            "legacy inventory instance state loads: " + migratedLoadMessage);
        check(migratedSession.character().inventory.stacks.size() == 1 &&
              !migratedSession.character().inventory.stacks.front().instanceId.empty(),
            "legacy non-stackable inventory receives an instance identity");
        if (!migratedSession.character().inventory.stacks.empty()) {
            const std::string migratedId =
                migratedSession.character().inventory.stacks.front().instanceId;
            check(migratedSession.character().inventory.equipmentSlots["main_hand"] == migratedId,
                "legacy equipped itemId is migrated to the matching instance identity");
        }
        std::filesystem::remove(legacyInstancePath, ignored);

        terra::app::GameSession forgeSession(data, fixture.items, fixture.balance);
        forgeSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7003));
        auto addMaterial = [&forgeSession](const std::string& itemId, int quantity) {
            terra::core::Command command;
            command.type = terra::core::CommandType::AddItem;
            command.targetId = itemId;
            command.amount = static_cast<double>(quantity);
            return forgeSession.execute(command).success;
        };
        check(addMaterial("iron_ore", 3) && addMaterial("beast_hide", 1) &&
              addMaterial("spirit_stone_shard", 1),
            "forging materials can be added for a crafted weapon test");
        terra::core::CraftRequest forgeRequest;
        forgeRequest.schematicId = "iron_blade";
        forgeRequest.domain = "forging";
        forgeRequest.lots = {{"iron_ore", 3.0}, {"beast_hide", 1.0},
                             {"spirit_stone_shard", 1.0}};
        forgeRequest.plan.operations = {"smelt", "hammer_impurities", "quench"};
        forgeRequest.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
        const auto forged = forgeSession.craft(forgeRequest);
        check(forged.valid, "forged weapon request is valid: " + forged.error);
        if (forged.valid && forged.item.family == "weapon") {
            std::string forgeEquipError;
            check(forgeSession.equipment().equip(forgeSession.character(), "main_hand",
                forged.item.instanceId, forgeEquipError),
                "generated weapon can be equipped by instance: " + forgeEquipError);
            const auto* resolvedForge = forgeSession.equipment().resolveItem(
                forged.item.instanceId, &forgeSession.character());
            check(resolvedForge != nullptr, "generated weapon instance resolves");
            if (resolvedForge) {
                check(resolvedForge->stats == forged.item.stats,
                    "equipped generated weapon uses stored instance stats");
                check(forgeSession.equipment().effectiveWeaponPhysical(
                    forgeSession.character(), *resolvedForge) > 0.0,
                    "generated weapon contributes effective physical damage");
            }
            check(forgeSession.character().inventory.equipmentSlots["main_hand"] ==
                forged.item.instanceId,
                "generated weapon equipment slot stores the instance identity");
        }
    }

    {
        terra::systems::CraftingEngine engine(data.crafting());
        terra::core::CraftRequest free;
        free.freeCraft = true;
        free.domain = "alchemy";
        free.lots = {{"spirit_ginseng", 2.0}, {"moon_lotus", 1.0},
                     {"fire_pepper", 1.0}};
        free.plan.operations = {"grind", "boil", "infuse_qi"};
        free.plan.scores = {0.8, 0.8, 0.8, 0.8, 0.8, 0.0};
        const auto freeResult = engine.evaluate(free);
        check(freeResult.valid, "free craft evaluates without a selected schematic");
        check(freeResult.freeCraft, "free craft result is marked as free");
        check(!freeResult.matchedSchematicId.empty(),
            "free craft records the closest matched schematic");
        if (freeResult.success) {
            check(freeResult.item.unidentified,
                "free craft success starts unidentified");
            check(freeResult.item.name.rfind("Unknown ", 0) == 0,
                "unidentified free craft uses an Unknown name");
        }
    }

    // Crafting minigame difficulty follows recipe attribute requirements.
    {
        std::unordered_map<std::string, double> requirements{{"strength", 5.0}};
        std::unordered_map<std::string, double> attributes{{"strength", 5.0}};
        const auto balanced = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        checkNear(balanced.difficultyScale, 1.0, 1.0e-9,
            "crafting challenge is neutral at the required attribute");
        attributes["strength"] = 6.5;
        const auto above = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        checkNear(above.difficultyScale, 0.35, 1.0e-9,
            "crafting challenge is very easy at 30% above requirement");
        attributes["strength"] = 4.0;
        const auto below = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        check(below.nearlyImpossible && below.difficultyScale >= 2.99,
            "crafting challenge is nearly impossible 20% below requirement");
        attributes["strength"] = 3.0;
        const auto farBelow = terra::systems::evaluateCraftingChallenge(requirements, attributes);
        check(farBelow.difficultyScale > below.difficultyScale,
            "crafting challenge keeps scaling below the requirement");
    }

    // Failed minigames consume the selected materials.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(session.character(), "spirit_ginseng", 2),
            "material-loss session receives ginseng");
        std::string message;
        const int before = inventoryQuantity(session.character(), "spirit_ginseng");
        check(session.consumeCraftingMaterials({{"spirit_ginseng", 1.0}}, message),
            "failed minigame material loss succeeds");
        check(inventoryQuantity(session.character(), "spirit_ginseng") == before - 1,
            "failed minigame consumes the selected material");
        check(session.consumeCraftingMaterials({{"spirit_ginseng", 5.0}}, message) == false,
            "failed minigame loss rejects unavailable quantities");
        check(inventoryQuantity(session.character(), "spirit_ginseng") == before - 1,
            "failed loss does not partially consume unavailable quantities");
    }

    // Appraisal is an NPC crafting service, not a free inventory action.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        session.character().spiritStones = 100;
        terra::core::CraftedItemInstance item;
        item.instanceId = "appraise_test";
        item.family = "weapon";
        item.templateId = "iron_sword";
        item.name = "Unknown Blade";
        item.baseName = "Iron Blade";
        item.unidentified = true;
        item.matchedSchematicId = "iron_blade";
        session.state().crafting.craftedItems.push_back(item);
        const auto sword = fixture.items.items().find("iron_sword");
        check(sword != fixture.items.items().end(), "appraisal test finds the iron sword item");
        if (sword != fixture.items.items().end())
            session.character().inventory.addInstance(sword->second, item.instanceId, 10);
        session.state().currentTownId = "green_river_town";
        for (auto& npc : session.state().world.npcs)
            if (npc.persistentId == "green_river_weaponsmith")
                npc.currentLocationId = npc.workplaceId;
        terra::core::Command command;
        command.type = terra::core::CommandType::AppraiseItem;
        command.targetId = item.instanceId;
        const auto rejected = session.execute(command);
        check(!rejected.success, "appraisal without a crafting NPC is rejected");
        command.actorId = "green_river_weaponsmith";
        const int fee = session.appraisalFee(item);
        const auto accepted = session.execute(command);
        check(accepted.success, "crafting NPC appraisal succeeds: " + accepted.message);
        check(session.character().spiritStones == 100 - fee,
            "appraisal charges the crafting NPC service fee");
        const auto* resolved = session.craftedItem(item.instanceId);
        check(resolved && !resolved->unidentified && resolved->name == "Iron Blade",
            "NPC appraisal reveals the crafted item name");
        check(std::find(session.state().crafting.knowledge.discoveredSchematics.begin(),
                session.state().crafting.knowledge.discoveredSchematics.end(), "iron_blade") ==
                session.state().crafting.knowledge.discoveredSchematics.end(),
            "appraisal does not grant the recipe");
    }

    // Material tiers, knowledge lists, and item scaling.
    {
        check(data.crafting().realmTierFor("nascent_soul") == 4,
            "realm tier lookup finds Nascent Soul at tier 4");
        const auto* tier4 = data.crafting().materialTier(4);
        const auto* tier9 = data.crafting().materialTier(9);
        check(tier4 && tier4->itemPower == 81.0,
            "Nascent item power follows the realm-matched curve");
        check(tier9 && tier9->itemPower == 243000.0,
            "post-Grand-Ascension item power is divided by three");

        terra::systems::CraftingKnowledgeEngine knowledgeEngine(data.crafting());
        terra::core::CraftingKnowledgeState knowledge;
        const auto* ginseng = data.crafting().material("spirit_ginseng");
        const auto* moonLotus = data.crafting().material("moon_lotus");
        check(ginseng && moonLotus, "knowledge test materials are registered");
        if (ginseng && moonLotus) {
            knowledgeEngine.encounterMaterial(knowledge, *ginseng, 0.0);
            check(!knowledgeEngine.knowsMaterial(knowledge, "spirit_ginseng"),
                "encountering a material before learning its list does not identify it");
            knowledgeEngine.learnKnowledgeList(knowledge, "basic_plants", 0.0);
            check(knowledgeEngine.knowsMaterial(knowledge, "spirit_ginseng"),
                "learning a list identifies encountered materials");
            check(std::find(knowledge.observedMaterialTraits.begin(),
                    knowledge.observedMaterialTraits.end(), "spirit_ginseng:medicinal") !=
                    knowledge.observedMaterialTraits.end(),
                "list knowledge reveals visible material traits");
            check(!knowledgeEngine.knowsMaterial(knowledge, "moon_lotus"),
                "learning a list does not identify unencountered materials");
            knowledgeEngine.encounterMaterial(knowledge, *moonLotus, 0.0);
            check(knowledgeEngine.knowsMaterial(knowledge, "moon_lotus"),
                "later encounters are identified by a learned list");
        }
    }

    // Material codex expansion: pinned budget, knowledge/toxin coverage,
    // signature lineages, crops, and full pill crafting coverage.
    {
        const auto& crafting = data.crafting();
        check(crafting.materials().size() == 345,
            "material registry holds the pinned 345-entry codex");
        std::map<int, int> perTier;
        std::map<std::string, int> lineageCounts;
        for (const auto& material : crafting.materials()) {
            ++perTier[material.tier];
            if (!material.signatureLineage.empty()) ++lineageCounts[material.signatureLineage];
            const auto* list = crafting.knowledgeListForMaterial(material);
            check(list != nullptr &&
                  material.tier >= list->minimumTier && material.tier <= list->maximumTier,
                "material resolves a knowledge list in tier range: " + material.id);
            check(fixture.items.items().contains(material.id),
                "material has a matching item definition: " + material.id);
            const bool generatedMaterial =
                material.id.rfind("sig_", 0) == 0 || material.id.rfind("codex_", 0) == 0 ||
                material.id.rfind("blood_tier_", 0) == 0 ||
                material.id.rfind("demonic_blood_", 0) == 0;
            if (generatedMaterial) {
                const auto& item = fixture.items.items().at(material.id);
                check(!item.toxins.empty(),
                    "generated material item carries explicit toxins: " + material.id);
                if (material.id.rfind("blood_tier_", 0) == 0)
                    check(item.toxins.size() == 1 && item.toxins.contains("rot"),
                        "generic blood carries rot toxin only: " + material.id);
                if (material.id.rfind("demonic_blood_", 0) == 0)
                    check(item.toxins.contains("rot") && item.toxins.contains("demonic"),
                        "demonic blood carries rot and demonic toxins: " + material.id);
            }
        }
        for (int tier = 0; tier <= 4; ++tier)
            check(perTier[tier] == 69,
                "codex tier " + std::to_string(tier) + " is fully populated (69 entries)");
        check(lineageCounts.size() == 12,
            "twelve signature lineages exist");
        for (const auto& [lineage, count] : lineageCounts)
            check(count == 5, "signature lineage has five tier variants: " + lineage);
        const auto listHasCategory = [&crafting](const std::string& listId,
                                                 const std::string& category) {
            const auto* list = crafting.knowledgeList(listId);
            return list && std::find(list->categories.begin(), list->categories.end(),
                category) != list->categories.end();
        };
        check(listHasCategory("basic_plants", "fungus") &&
              listHasCategory("basic_plants", "blood") &&
              listHasCategory("basic_ores", "metal") &&
              listHasCategory("basic_ores", "mineral") &&
              listHasCategory("basic_beasts", "gland") &&
              listHasCategory("basic_beasts", "blood"),
            "knowledge list filters cover the new material categories");
        for (const std::string& bookId : {"codex_basic_plants", "codex_basic_ores",
                 "codex_basic_beasts", "codex_basic_crystals", "codex_intermediate_plants",
                 "codex_intermediate_ores", "codex_intermediate_beasts",
                 "codex_intermediate_crystals"}) {
            const auto found = fixture.items.items().find(bookId);
            check(found != fixture.items.items().end() && !found->second.knowledgeListIds.empty(),
                "codex book exists for list coverage: " + bookId);
        }
        bool cloudstepTeaches = false, stonebridgeTeaches = false;
        for (const auto& town : data.towns()) {
            for (const auto& npc : town.npcs) {
                const bool teachesBasic = npc.teachingKnowledgeLists.size() >= 4 &&
                    std::find(npc.teachingKnowledgeLists.begin(),
                        npc.teachingKnowledgeLists.end(), "basic_plants") !=
                        npc.teachingKnowledgeLists.end();
                if (npc.id == "cloudstep_librarian") cloudstepTeaches = teachesBasic;
                if (npc.id == "stonebridge_librarian") stonebridgeTeaches = teachesBasic;
            }
        }
        check(cloudstepTeaches && stonebridgeTeaches,
            "Cloudstep and Stonebridge librarians teach the basic lists");
        check(data.farmCrops().size() == 63,
            "farm registry holds the three authored crops plus sixty codex crops");
        int generatedCrops = 0;
        for (const auto& crop : data.farmCrops()) {
            if (crop.id == "wheat_grain" || crop.id == "rice_grain" || crop.id == "spirit_rice")
                continue;
            ++generatedCrops;
            check(fixture.items.items().contains(crop.id) &&
                  fixture.items.items().contains(crop.seedItemId),
                "codex crop has harvest and seed items: " + crop.id);
        }
        check(generatedCrops == 60, "sixty generated farm crops exist");
        const auto* demonicEnemy = data.enemy("demonic_cultivator");
        check(demonicEnemy != nullptr && demonicEnemy->demonicBlood,
            "demonic cultivator enemy profile is flagged demonicBlood");
        check(crafting.balance().appraisalMaterialBaseFee > 0.0 &&
              crafting.balance().appraisalMaterialFeePerTier > 0.0 &&
              crafting.balance().appraisalMaterialValueFraction > 0.0,
            "material appraisal fee balance is configured");
        check(std::find(crafting.balance().starterSchematicIds.begin(),
                crafting.balance().starterSchematicIds.end(),
                "schematic_pill_qi_recovery_t0") != crafting.balance().starterSchematicIds.end(),
            "starter schematics include a tier-0 pill schematic");

        // Every tier 0-4 pill has a schematic and a recipe.
        std::map<std::string, const terra::core::SchematicDefinition*> pillSchematics;
        for (const auto& schematic : crafting.schematics()) {
            const std::string& out = schematic.outputTemplate;
            if (out.rfind("pill_", 0) == 0 || out.rfind("antidote_", 0) == 0)
                pillSchematics[out] = &schematic;
        }
        check(pillSchematics.size() == 125, "all 125 tier pills have schematics");
        std::map<std::string, const terra::registry::RecipeDefinition*> pillRecipes;
        for (const auto& recipe : data.recipes()) pillRecipes[recipe.outputItemId] = &recipe;
        std::map<std::string, int> lastCountByFamily;
        int recipeProblems = 0;
        std::string firstRecipeProblem;
        for (const auto& [pillId, schematic] : pillSchematics) {
            const auto recipeIt = pillRecipes.find(pillId);
            if (recipeIt == pillRecipes.end() || recipeIt->second->ingredients.empty()) {
                if (++recipeProblems == 1) firstRecipeProblem = "missing recipe: " + pillId;
                continue;
            }
            for (const auto& ingredient : recipeIt->second->ingredients) {
                if (!fixture.items.items().contains(ingredient.itemId)) {
                    if (++recipeProblems == 1)
                        firstRecipeProblem = "unknown ingredient " + ingredient.itemId +
                            " for " + pillId;
                    break;
                }
            }
            const std::string familyKey = pillId.substr(0, pillId.size() - 2);
            const int ingredientCount = static_cast<int>(recipeIt->second->ingredients.size());
            const auto previous = lastCountByFamily.find(familyKey);
            if (previous != lastCountByFamily.end() && ingredientCount < previous->second) {
                if (++recipeProblems == 1)
                    firstRecipeProblem = "ingredient count shrinks with tier: " + pillId;
            }
            lastCountByFamily[familyKey] = ingredientCount;
            if (!schematic->requiredSignatureLineages.empty()) {
                bool hasSignature = false;
                for (const auto& ingredient : recipeIt->second->ingredients) {
                    const auto* material = crafting.material(ingredient.itemId);
                    if (material && !material->signatureLineage.empty())
                        hasSignature = true;
                }
                if (!hasSignature) {
                    if (++recipeProblems == 1)
                        firstRecipeProblem = "attribute pill lacks signature ingredient: " + pillId;
                }
            }
            if (pillId.rfind("antidote_demonic_t", 0) == 0) {
                const std::string tierDigit = pillId.substr(pillId.size() - 1);
                bool hasDemonicBlood = false;
                for (const auto& ingredient : recipeIt->second->ingredients)
                    if (ingredient.itemId == "demonic_blood_tier_" + tierDigit)
                        hasDemonicBlood = true;
                if (!hasDemonicBlood) {
                    if (++recipeProblems == 1)
                        firstRecipeProblem = "demonic antidote lacks demonic blood: " + pillId;
                }
            }
        }
        check(recipeProblems == 0,
            "every pill recipe resolves with tier-scaled signature ingredients" +
            (firstRecipeProblem.empty() ? "" : " (" + firstRecipeProblem + ")"));

        // End-to-end: each recipe batch crafts its pill under its schematic,
        // and free craft matches the intended schematic.
        terra::core::CraftRequest baseRequest;
        baseRequest.domain = "alchemy";
        baseRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        baseRequest.plan.operationAmounts = {3.0, 2.0, 500.0};
        baseRequest.plan.scores = {0.9, 0.9, 0.9, 0.9, 0.9, 0.0};
        baseRequest.skillLevel = 6.0;
        baseRequest.realmTier = 4;
        int craftProblems = 0;
        std::string firstCraftProblem;
        for (const auto& [pillId, schematic] : pillSchematics) {
            const auto* recipe = pillRecipes.at(pillId);
            terra::core::CraftRequest selected = baseRequest;
            selected.freeCraft = false;
            selected.schematicId = schematic->id;
            for (const auto& ingredient : recipe->ingredients)
                selected.lots.push_back({ingredient.itemId,
                    static_cast<double>(ingredient.quantity)});
            const auto selectedResult = craftingEngine.evaluate(selected);
            if (!selectedResult.valid || !selectedResult.success ||
                selectedResult.item.templateId != pillId) {
                if (++craftProblems == 1)
                    firstCraftProblem = "selected craft failed for " + pillId + ": " +
                        (selectedResult.valid ? selectedResult.failureReason : selectedResult.error);
                continue;
            }
            terra::core::CraftRequest freeRequest = selected;
            freeRequest.freeCraft = true;
            freeRequest.schematicId.clear();
            const auto freeResult = craftingEngine.evaluate(freeRequest);
            if (!freeResult.valid || freeResult.matchedSchematicId != schematic->id) {
                if (++craftProblems == 1)
                    firstCraftProblem = "free craft matched " + freeResult.matchedSchematicId +
                        " instead of " + schematic->id + " for " + pillId;
            }
        }
        check(craftProblems == 0,
            "all 125 recipe batches craft their pill and free-craft to the intended schematic" +
            (firstCraftProblem.empty() ? "" : " (" + firstCraftProblem + ")"));

        // Signature gate: a non-signature batch cannot make an attribute pill.
        const auto* strengthSchematic = crafting.schematic("schematic_pill_focused_strength_t0");
        check(strengthSchematic != nullptr, "tier-0 strength schematic exists");
        if (strengthSchematic != nullptr) {
            terra::core::CraftRequest gated = baseRequest;
            gated.schematicId = strengthSchematic->id;
            gated.lots = {{"spirit_ginseng", 1.0}, {"spirit_stone_shard", 1.0}};
            const auto gatedResult = craftingEngine.evaluate(gated);
            check(!gatedResult.valid &&
                  gatedResult.error.find("signature") != std::string::npos,
                "selected schematic without its signature lineage is refused");
            terra::core::CraftRequest gatedFree = gated;
            gatedFree.freeCraft = true;
            gatedFree.schematicId.clear();
            const auto gatedFreeResult = craftingEngine.evaluate(gatedFree);
            check(gatedFreeResult.matchedSchematicId != strengthSchematic->id,
                "free craft skips schematics whose signature lineage is absent");
        }
    }

    // Codex study, unknown names, and material identification.
    {
        terra::app::GameSession session(data, fixture.items, fixture.balance);
        session.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 0));
        check(addItemToCharacter(session.character(), "spirit_ginseng", 1),
            "study session receives ginseng");
        check(addItemToCharacter(session.character(), "codex_basic_plants", 1),
            "study session receives the Plants Conservatory");
        session.recordEncounteredMaterials();
        check(session.materialDisplayName("spirit_ginseng") == "Unknown Herb",
            "unidentified materials use a generic display name");
        std::string studyMessage;
        check(session.beginKnowledgeStudy("basic_plants", "", "", studyMessage),
            "codex study starts: " + studyMessage);
        check(session.state().activity.kind == terra::core::ActivityKind::MaterialStudy,
            "codex study uses the material study activity");
        session.state().activity.totalHours = 1;
        terra::core::Command advance;
        advance.type = terra::core::CommandType::AdvanceActivity;
        advance.amount = 0.0;
        const auto advanced = session.execute(advance);
        check(advanced.success, "codex study completes: " + advanced.message);
        check(std::find(session.state().crafting.knowledge.learnedKnowledgeLists.begin(),
                session.state().crafting.knowledge.learnedKnowledgeLists.end(),
                "basic_plants") !=
                session.state().crafting.knowledge.learnedKnowledgeLists.end(),
            "codex study records the learned list");
        check(session.materialDisplayName("spirit_ginseng") == "Spirit Ginseng",
            "learning a list reveals encountered material names");
        check(session.state().activity.kind == terra::core::ActivityKind::MaterialStudy,
            "study activity identity remains readable after completion");
    }

    // Tiered recipe output and scaled requirements.
    {
        terra::systems::CraftingEngine engine(data.crafting());
        terra::core::CraftRequest request;
        request.schematicId = "nascent_qi_pill";
        request.lots = {{"nascent_soul_lotus", 2.0}, {"nascent_core_crystal", 1.0}};
        request.plan.operations = {"grind", "boil", "infuse_qi"};
        request.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        request.realmTier = 4;
        const auto result = engine.evaluate(request);
        check(result.valid, "tiered recipe evaluates");
        check(result.item.tier == 4, "tiered recipe produces a tier-4 instance");
        check(result.item.attributeRequirements.contains("insight") &&
            result.item.attributeRequirements.at("insight") > 100.0,
            "tiered item requirements scale with the realm attribute curve");
        if (result.item.stats.contains("qiRestore"))
            check(result.item.stats.at("qiRestore") > 0.0,
                "tiered pill output has scaled Qi restoration");
    }

    // Currency, exchange, tools, jobs, trainer offers, and town tiers.
    {
        check(fixture.items.items().at("travel_ration").currency ==
                terra::core::Currency::Gold,
            "mortal travel food is gold-priced");
        check(fixture.items.items().at("healing_pill").currency ==
                terra::core::Currency::SpiritStones,
            "cultivator pills are spirit-stone-priced");
        check(fixture.items.items().at("field_hoe").toolCategory == "farming",
            "field hoe carries a tool category");

        terra::app::GameSession exchangeSession(data, fixture.items, fixture.balance);
        exchangeSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 9001));
        exchangeSession.state().currentTownId = "cloudstep_market";
        exchangeSession.state().hoursIntoDay = 12.0;
        exchangeSession.character().goldCoins = 1000000;
        exchangeSession.character().spiritStones = 0;
        exchangeSession.towns().ensureExchange(exchangeSession.state());
        std::string exchangeMessage;
        const auto buyRate = exchangeSession.towns().exchangeBuyPrice(
            exchangeSession.state(), "cloudstep_market");
        const auto sellRate = exchangeSession.towns().exchangeSellPrice(
            exchangeSession.state(), "cloudstep_market");
        check(buyRate.currency == terra::core::Currency::Gold && buyRate.amount == 12500,
            "big-city exchange applies the scarcity premium");
        check(sellRate.amount == 7000, "big-city exchange applies the sell discount");
        check(buyRate.amount > sellRate.amount, "exchange buy rate exceeds sell rate");
        const int goldBeforeExchange = exchangeSession.character().goldCoins;
        check(exchangeSession.towns().buySpiritStones(exchangeSession.state(),
            "cloudstep_market", 2, exchangeMessage),
            "gold-to-spirit-stone exchange succeeds: " + exchangeMessage);
        check(exchangeSession.character().goldCoins == goldBeforeExchange - 25000 &&
            exchangeSession.character().spiritStones == 2,
            "exchange deducts gold and grants spirit stones");
        check(exchangeSession.towns().sellSpiritStones(exchangeSession.state(),
            "cloudstep_market", 1, exchangeMessage),
            "spirit-stone-to-gold exchange succeeds: " + exchangeMessage);
        check(exchangeSession.character().goldCoins == goldBeforeExchange - 18000 &&
            exchangeSession.character().spiritStones == 1,
            "exchange grants gold and deducts stones");
        check(!exchangeSession.towns().buySpiritStones(exchangeSession.state(),
            "green_river_town", 1, exchangeMessage),
            "mortal village has no spirit-stone exchange");
        const auto exchangePath = std::filesystem::path(uniqueTempPath("terra_exchange_roundtrip.json"));
        std::string exchangeSaveError;
        check(terra::systems::SaveManager::save(exchangeSession.state(),
            exchangePath.string(), exchangeSaveError),
            "exchange state saves: " + exchangeSaveError);
        terra::core::GameState exchangeLoaded;
        std::string exchangeLoadError;
        check(terra::systems::SaveManager::load(exchangeLoaded, exchangePath.string(),
            exchangeLoadError), "exchange state loads: " + exchangeLoadError);
        check(exchangeLoaded.townExchange.contains("cloudstep_market") &&
            exchangeLoaded.townExchange.at("cloudstep_market").spiritStonesAvailable == 4,
            "exchange reserves persist through save/load");
        std::error_code exchangeIgnored;
        std::filesystem::remove(exchangePath, exchangeIgnored);

        terra::app::GameSession toolSession(data, fixture.items, fixture.balance);
        toolSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 9002));
        terra::core::Command addHoe;
        addHoe.type = terra::core::CommandType::AddItem;
        addHoe.targetId = "field_hoe";
        addHoe.amount = 1.0;
        check(toolSession.execute(addHoe).success, "tool can be added to inventory");
        std::string equipError;
        const std::string hoeId = toolSession.character().inventory.stacks.back().instanceId;
        check(toolSession.equipment().equip(toolSession.character(), "tool_farming", hoeId,
            equipError), "farming tool can be equipped in its typed slot: " + equipError);
        terra::systems::ActivityEngine jobEngine(data, fixture.items, fixture.balance);
        terra::core::ActivityState farmJob;
        std::string jobError;
        check(jobEngine.start(farmJob, toolSession.character(),
            terra::core::ActivityKind::Activity, "farming", 8, jobError),
            "farming job starts: " + jobError);
        const int goldBeforeJob = toolSession.character().goldCoins;
        for (int hour = 0; hour < 64 && farmJob.active; ++hour)
            check(jobEngine.advanceHour(toolSession.character(), farmJob).success,
                "farming job hour advances");
        check(!farmJob.active, "farming job finishes its workload");
        check(toolSession.character().goldCoins > goldBeforeJob + 16,
            "equipped tool improves farming job pay");
        const auto* equippedHoe = toolSession.character().inventory.stackFor(hoeId);
        check(equippedHoe && equippedHoe->durability <
                fixture.items.items().at("field_hoe").maximumDurability,
            "tool durability drops while working");

        terra::core::ActivityState herbJob;
        check(jobEngine.start(herbJob, toolSession.character(),
            terra::core::ActivityKind::Activity, "herb_gathering", 4, jobError),
            "cultivator job starts: " + jobError);
        const int stonesBeforeJob = toolSession.character().spiritStones;
        for (int hour = 0; hour < 64 && herbJob.active; ++hour)
            check(jobEngine.advanceHour(toolSession.character(), herbJob).success,
                "cultivator job hour advances");
        check(!herbJob.active, "cultivator job finishes its workload");
        check(toolSession.character().spiritStones > stonesBeforeJob,
            "cultivator job pays spirit stones on completion");
        check(herbJob.completionPaid, "completion payout is recorded once");

        const auto* azureTown = terra::systems::TownEngine(data, fixture.items,
            fixture.balance).town("azure_cloud_city");
        check(azureTown != nullptr, "cultivator city loads");
        if (azureTown) {
            const auto& weaponMaster = *std::find_if(azureTown->npcs.begin(),
                azureTown->npcs.end(), [](const auto& npc) {
                    return npc.id == "azure_weapon_master";
                });
            const auto swordOffer = std::find_if(weaponMaster.combatStyleOffers.begin(),
                weaponMaster.combatStyleOffers.end(),
                [](const auto& offer) { return offer.styleId == "sword"; });
            const auto spearOffer = std::find_if(weaponMaster.combatStyleOffers.begin(),
                weaponMaster.combatStyleOffers.end(),
                [](const auto& offer) { return offer.styleId == "spear"; });
            check(swordOffer != weaponMaster.combatStyleOffers.end() &&
                swordOffer->lessonCurrency == terra::core::Currency::SpiritStones,
                "cultivator sword lesson uses spirit stones");
            check(spearOffer != weaponMaster.combatStyleOffers.end() &&
                spearOffer->lessonCurrency == terra::core::Currency::Gold,
                "mortal-compatible spear lesson uses gold at the same hall");
        }

        for (const auto& town : data.towns()) {
            for (const auto& building : town.buildings) {
                if (building.marketClass != "public_mortal") continue;
                for (const auto& itemId : building.stockItemIds) {
                    const auto item = fixture.items.items().find(itemId);
                    check(item != fixture.items.items().end() &&
                        item->second.currency == terra::core::Currency::Gold,
                        "public mortal shop stocks only gold goods: " + building.id + "/" + itemId);
                }
            }
            for (const auto& activityId : town.jobBoardActivityIds) {
                const auto found = std::find_if(data.activities().begin(), data.activities().end(),
                    [&activityId](const auto& activity) { return activity.id == activityId; });
                check(found != data.activities().end() &&
                    !(found->jobClass == "mortal" &&
                      (found->completionSpiritStoneReward > 0 ||
                       found->spiritStoneRewardPerHour > 0.0)),
                    "mortal town board does not reward spirit stones: " + activityId);
                check(found == data.activities().end() || !found->personalOnly,
                    "personal-only job stays off civic board: " + activityId);
            }
        }
        const auto* villageTier = data.townTier("mortal_village");
        check(villageTier && villageTier->spiritStoneAccess == "none" &&
            villageTier->maxPrivateCultivatorVendors == 0,
            "mortal village tier forbids spirit-stone commerce");
        const auto* cityTier = data.townTier("mortal_city");
        check(cityTier && cityTier->maxPrivateCultivatorVendors >= 1 &&
            cityTier->exchange.enabled,
            "big city tier allows a limited private cultivator vendor and exchange");
        const auto* azureTier = data.townTier("cultivator_city");
        check(azureTier && azureTier->spiritStoneAccess == "abundant" &&
            azureTier->maxElementalStyleRank > 0,
            "cultivator city tier allows an abundant stone economy and elemental training");

        const terra::systems::CraftingEngine crafting(data.crafting());
        terra::core::CraftRequest craftRequest;
        craftRequest.schematicId = "nascent_qi_pill";
        craftRequest.lots = {{"nascent_soul_lotus", 2.0}, {"nascent_core_crystal", 1.0}};
        craftRequest.plan.operations = {"grind", "boil", "infuse_qi"};
        craftRequest.plan.scores = {0.85, 0.85, 0.85, 0.85, 0.85, 0.0};
        craftRequest.realmTier = 4;
        const auto crafted = crafting.evaluate(craftRequest);
        check(crafted.valid && crafted.item.currency == terra::core::Currency::SpiritStones,
            "crafted output inherits its schematic currency");

        // Living Towns: chronicle cap/persistence, favor tiers, errands.
        {
            terra::app::GameSession livingSession(data, fixture.items, fixture.balance);
            livingSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 31001));
            for (int i = 0; i < 200; ++i)
                livingSession.recordChronicle("test", "entry " + std::to_string(i));
            check(livingSession.state().chronicle.size() ==
                    static_cast<std::size_t>(fixture.balance.social.chronicleCap),
                "chronicle stays bounded");
            check(livingSession.favorTier("nobody") == 0,
                "unknown people are strangers");
            check(!livingSession.state().world.npcs.empty(), "townsfolk exist");
            const std::string npcId =
                livingSession.state().world.npcs.front().persistentId;
            livingSession.state().npcFavor[npcId] =
                fixture.balance.social.favorTiers.front();
            check(livingSession.favorTier(npcId) == 1,
                "favor crosses into the first tier");

            auto& npc = livingSession.state().world.npcs.front();
            npc.request.active = true;
            npc.request.kind = "errand";
            npc.request.text = "Help me for an hour.";
            npc.request.rewardFavor = 5;
            npc.request.rewardGold = 7;
            std::string requestMessage;
            check(livingSession.acceptNpcRequest(npcId, requestMessage),
                "an errand can be accepted: " + requestMessage);
            const int favorBefore = livingSession.state().npcFavor[npcId];
            const int goldBefore = livingSession.character().goldCoins;
            check(livingSession.fulfillNpcRequest(npcId, requestMessage),
                "an accepted errand can be completed: " + requestMessage);
            check(!livingSession.state().world.npcs.front().request.active &&
                    livingSession.state().npcFavor[npcId] == favorBefore + 5 &&
                    livingSession.character().goldCoins == goldBefore + 7,
                "errand pays favor and coin");

            {
                const std::string letterTo =
                    livingSession.state().world.npcs.front().persistentId;
                std::string letterMessage;
                check(livingSession.sendLetter(letterTo, "news", letterMessage),
                    "a letter can be sent: " + letterMessage);
                livingSession.state().world.day =
                    livingSession.state().letters.front().deliverDay;
                terra::core::Command passDay;
                passDay.type = terra::core::CommandType::AdvanceDay;
                livingSession.execute(passDay);
                check(livingSession.state().letters.front().delivered &&
                        !livingSession.state().letters.front().reply.empty(),
                    "a letter is answered on the next day");
            }

            {
                const std::string refineId = livingSession.character().learnedCombatSkills.empty()
                    ? std::string{}
                    : livingSession.character().learnedCombatSkills.front();
                if (!refineId.empty()) {
                    const auto resolvedRefine = livingSession.techniques()
                        .resolveTechnique(livingSession.character(), refineId);
                    auto& mastery = livingSession.character().techniqueMastery[refineId];
                    mastery.techniqueId = refineId;
                    mastery.masteryLevel = resolvedRefine ? resolvedRefine->maxLevel : 10;
                    mastery.rank = 2;
                    livingSession.character().spiritStones += 500;
                    terra::core::Command refine;
                    refine.type = terra::core::CommandType::RefineTechnique;
                    refine.targetId = refineId;
                    const auto refineResult = livingSession.execute(refine);
                    check(refineResult.success &&
                            livingSession.character().techniqueMastery[refineId].rank == 3,
                        "a mastered technique can be refined past rank 2: " +
                            refineResult.message);
                }
            }
            {
                auto& festivalPulse = livingSession.state().townPulse["green_river_town"];
                festivalPulse.activeEventKind = "festival";
                festivalPulse.eventExpiresDay = livingSession.state().world.day + 1;
                const std::string festivalKey = "festival:green_river_town@" +
                    std::to_string(livingSession.state().world.day);
                terra::core::Command festival;
                festival.type = terra::core::CommandType::JoinFestival;
                const auto festivalResult = livingSession.execute(festival);
                check(festivalResult.success &&
                        livingSession.state().nodeHarvests[festivalKey] >= 1,
                    "a festival contest can be played once a day: " +
                        festivalResult.message);
            }

            {
                livingSession.state().currentTownId = "green_river_town";
                livingSession.character().goldCoins += 10;
                terra::core::Command openStall;
                openStall.type = terra::core::CommandType::OpenShop;
                check(livingSession.execute(openStall).success,
                    "a market stall can be opened");
                check(addItemToCharacter(livingSession.character(), "travel_ration", 5),
                    "rations packed for the stall");
                terra::core::Command stockStall;
                stockStall.type = terra::core::CommandType::StockShop;
                stockStall.targetId = "travel_ration";
                stockStall.amount = 5.0;
                check(livingSession.execute(stockStall).success &&
                        livingSession.state().shop.stock["travel_ration"] == 5,
                    "goods can be stocked at the stall");
                terra::core::Command priceStall;
                priceStall.type = terra::core::CommandType::SetShopPrice;
                priceStall.targetId = "travel_ration";
                priceStall.amount = 1.0;
                check(livingSession.execute(priceStall).success,
                    "a stall price can be set");
                const int goldBeforeShop = livingSession.character().goldCoins;
                for (int day = 0; day < 90 &&
                        livingSession.character().goldCoins == goldBeforeShop; ++day) {
                    terra::core::Command passDay;
                    passDay.type = terra::core::CommandType::AdvanceDay;
                    livingSession.execute(passDay);
                }
                check(livingSession.character().goldCoins > goldBeforeShop,
                    "the stall eventually sells goods");
            }
            {
                auto& owned = livingSession.state().ownedProperties["green_river_cottage"];
                owned.propertyId = "green_river_cottage";
                const int baseCapacity =
                    livingSession.propertyStorageCapacity("green_river_cottage");
                const double baseBed =
                    livingSession.propertyBedQuality("green_river_cottage");
                owned.facilities.push_back({"storage_warehouse", 0});
                owned.facilities.push_back({"guest_rooms", 0});
                check(livingSession.propertyStorageCapacity("green_river_cottage") ==
                        baseCapacity + 120 &&
                        livingSession.propertyBedQuality("green_river_cottage") > baseBed,
                    "ready property facilities improve storage and rest");
            }

            {
                livingSession.character().cultivation.realmId = data.realms().back().id;
                const int legacyBefore = livingSession.character().legacyCount;
                terra::core::Command ascend;
                ascend.type = terra::core::CommandType::Ascend;
                const auto ascendResult = livingSession.execute(ascend);
                check(ascendResult.success &&
                        livingSession.character().legacyCount == legacyBefore + 1 &&
                        livingSession.character().cultivation.realmId ==
                            data.realms().front().id,
                    "ascending begins a new cycle with a legacy: " + ascendResult.message);
            }

            // Chronicle and errand state round-trip.
            livingSession.state().world.npcs.front().request.active = true;
            livingSession.state().world.npcs.front().request.text = "A saved errand.";
            TempDir livingDir("terra_living");
            livingSession.setSavePath((livingDir.path / "save.json").string());
            std::string livingSave;
            check(livingSession.save(livingSave), "living state saves: " + livingSave);
            terra::app::GameSession livingLoaded(data, fixture.items, fixture.balance);
            livingLoaded.setSavePath((livingDir.path / "save.json").string());
            std::string livingLoad;
            check(livingLoaded.load(livingLoad) &&
                    livingLoaded.state().chronicle.size() ==
                        livingSession.state().chronicle.size() &&
                    livingLoaded.state().world.npcs.front().request.active &&
                    livingLoaded.state().world.npcs.front().request.text ==
                        "A saved errand.",
                "chronicle and errands persist through save/load");
        }

        // Intent reading: attribute-driven tiers, concealment, context, and
        // truthful hint text.
        {
            terra::core::Character observer;
            for (const char* id : {"insight", "divine_sense", "dexterity",
                     "qi_control", "spiritual_essence"})
                observer.attributes[id].value = 5.0;
            terra::core::Combatant target;
            target.dexterity = 5.0;
            target.speed = 5.0;
            target.powerRating = 5.0;
            target.physicalHp = target.maximumPhysicalHp = 100.0;
            terra::systems::IntentAction action;
            action.techniqueName = "Basic Punch";
            action.speed = 1.0;
            action.qiCost = 2.0;
            const terra::systems::IntentReadEngine reader(fixture.balance);
            const auto equalRead = reader.read(observer, target, action);
            check(equalRead.tier == 2, "an even match reads as a category hint");
            const auto baseRead = equalRead;
            for (const char* id : {"insight", "divine_sense", "dexterity",
                     "qi_control", "spiritual_essence"}) {
                auto sharpened = observer;
                sharpened.attributes[id].value = 25.0;
                check(reader.read(sharpened, target, action).tier >= baseRead.tier,
                    std::string("raising ") + id + " never lowers the read tier");
            }
            auto master = observer;
            master.attributes["insight"].value = 200.0;
            check(reader.read(master, target, action).tier == 4,
                "a vastly sharper observer reads the exact move");
            terra::core::Combatant hidden = target;
            hidden.powerRating = 500.0;
            check(reader.read(observer, hidden, action).tier == 0,
                "a vastly stronger opponent conceals their intent");
            terra::core::Combatant wounded = target;
            wounded.physicalHp = 40.0;
            check(reader.read(observer, wounded, action).tier >= baseRead.tier,
                "a wounded opponent is easier to read");
            check(reader.read(observer, target, action, true, false).tier <=
                    reader.read(observer, target, action, true, true).tier,
                "darkness without a light makes intent harder to read");
            auto fleeingAction = action;
            fleeingAction.fleeing = true;
            check(reader.read(observer, target, fleeingAction).tier >= baseRead.tier,
                "a fleeing opponent is easier to read");
            const std::string exact = reader.describe(
                reader.read(master, target, action), action);
            check(exact.find("Basic Punch") != std::string::npos,
                "a full read names the technique");
        }
    }


    {
        // Wellbeing helpers invert only hunger/sleep; fatigue is already good-high.
        terra::core::NeedsState display;
        display.hunger = 30.0;
        display.sleepNeed = 25.0;
        display.physicalFatigue = 80.0;
        display.mentalFatigue = 65.0;
        checkNear(display.satiationPercent(), 70.0, 1.0e-9,
            "fed bar displays 100 - raw hunger");
        checkNear(display.restedPercent(), 75.0, 1.0e-9,
            "rested bar displays 100 - raw sleep need");
        checkNear(display.physicalFatigue, 80.0, 1.0e-9,
            "fatigue is already remaining capacity and is not inverted");
        checkNear(display.limitingFatigue(), 65.0, 1.0e-9,
            "limiting fatigue remains the minimum pool");
        check(data.technique("push_ups") != nullptr, "conditioning technique exists");
        check(fixture.balance.injury.doctorTiers.size() == 5,
            "five doctor tiers are configured");
        checkNear(fixture.balance.injury.doctorTiers.front().minNodeIntegrity, 0.80,
            1.0e-9, "novice doctor treats at 80% node health");
        checkNear(fixture.balance.injury.doctorTiers.back().minNodeIntegrity, 0.01,
            1.0e-9, "grandmaster doctor treats at 1% node health");
        check(fixture.balance.injury.doctorTiers.back().feeMultiplier >
                fixture.balance.injury.doctorTiers.front().feeMultiplier,
            "better doctors charge more");
    }
    {
        // Organic material classification and derived raw food profile.
        terra::app::GameSession rawSession(data, fixture.items, fixture.balance);
        rawSession.beginNewGame(generator.generate("human", "common_human",
            data.backgrounds().front().id, 7781));
        check(rawSession.isOrganicMaterial("mushroom"),
            "mushroom is classified as edible organic matter");
        const auto mushroomFood = rawSession.rawFoodProfile("mushroom");
        check(mushroomFood.organic && mushroomFood.hungerReduction > 0.0,
            "mushroom derives a raw satiety value");
        check(mushroomFood.qiRecoveryPercent > 0.0 && mushroomFood.qiRecoveryPercent <= 5.0,
            "mushroom's spiritual trait grants modest capped raw Qi recovery");
        check(!rawSession.isOrganicMaterial("iron_ore") &&
                !rawSession.rawFoodProfile("iron_ore").organic,
            "inorganic ore is not food");
        check(addItemToCharacter(rawSession.character(), "mushroom", 1),
            "raw mushroom can be packed");
        rawSession.character().needs.hunger = 50.0;
        terra::core::Command eatMushroom;
        eatMushroom.type = terra::core::CommandType::Eat;
        eatMushroom.targetId = "mushroom";
        const auto ate = rawSession.execute(eatMushroom);
        check(ate.success && rawSession.character().needs.hunger < 50.0,
            "raw mushroom can be eaten through the normal Eat command");
        check(!rawSession.isOrganicMaterial("spirit_stone_low"),
            "spirit stones are fuel/value items, not food");
    }
    {
        // Deliberate practice works for combat techniques too, under the
        // Insight soft cap; pure conditioning keeps its old rate.
        auto learner = generator.generate("human", "common_human",
            data.backgrounds().front().id, 7782);
        learner.learnedCombatSkills.push_back("iron_strike");
        terra::systems::AttributeProgressionEngine trainingEngine(data, fixture.balance);
        learner.attributes["insight"].value = 8.0;
        const auto* ironStrike = data.technique("iron_strike");
        check(ironStrike != nullptr, "combat technique exists");
        const double atCap = ironStrike
            ? trainingEngine.deliberateTrainingInsightFactor(learner, *ironStrike) : 0.0;
        checkNear(atCap, 1.0, 1.0e-6, "Insight at the benchmark gives full technique training XP");
        learner.attributes["insight"].value = 4.0;
        const double below = ironStrike
            ? trainingEngine.deliberateTrainingInsightFactor(learner, *ironStrike) : 0.0;
        check(below > 0.30 && below < 0.50,
            "half the Insight benchmark gives a softer sub-cap multiplier");
        learner.attributes["insight"].value = 16.0;
        const double above = ironStrike
            ? trainingEngine.deliberateTrainingInsightFactor(learner, *ironStrike) : 0.0;
        check(above > 1.0 && above < 1.5,
            "Insight above the benchmark improves training with diminishing returns");
        const auto trained = trainingEngine.trainTechnique(learner, "iron_strike", 1.0, 0.75);
        check(trained.success,
            "combat techniques can be practised through the unified training path");
        check(!learner.techniqueMastery["iron_strike"].techniqueId.empty(),
            "combat practice records technique mastery");
    }

    {
        // Property lots participate in generated town maps, and land-use
        // facilities are registered.
        for (const auto& property : data.properties()) {
            const auto* town = [&]() -> const terra::registry::TownDefinition* {
                for (const auto& candidate : data.towns())
                    if (candidate.id == property.townId) return &candidate;
                return nullptr;
            }();
            bool placed = false;
            if (town) {
                for (const auto& building : town->buildings) {
                    if (building.id != "property:" + property.id) continue;
                    placed = !building.doors.empty() && building.width > 0 &&
                        building.height > 0;
                    break;
                }
            }
            check(placed, "property lot is placed on its town map: " + property.id);
        }
        check(data.facility("residence") != nullptr, "residence facility exists for land");
        check(data.facility("farm_plot") != nullptr, "home farm plot facility exists");
        check(data.facility("pond") != nullptr, "home pond facility exists");
        check(!data.property("green_river_plot")->landSize.empty(),
            "land parcels carry an explicit size class");

        // Starter village market and shop food/ingredient assortment.
        const terra::registry::TownDefinition* greenRiver = nullptr;
        for (const auto& town : data.towns())
            if (town.id == "green_river_town") greenRiver = &town;
        const terra::registry::TownBuildingDefinition* starterMarket = nullptr;
        if (greenRiver) {
            for (const auto& building : greenRiver->buildings)
                if (building.id == "green_river_market") starterMarket = &building;
        }
        check(starterMarket != nullptr && starterMarket->serviceType == "market",
            "starter village has a market building");
        for (const auto& town : data.towns()) {
            for (const auto& building : town.buildings) {
                if (building.serviceType != "general_store" &&
                    building.serviceType != "market") continue;
                if (std::find(building.acceptedCurrencies.begin(),
                        building.acceptedCurrencies.end(),
                        terra::core::Currency::Gold) == building.acceptedCurrencies.end())
                    continue;
                bool hasFood = false;
                bool hasIngredient = false;
                for (const auto& itemId : building.stockItemIds) {
                    const auto item = fixture.items.items().find(itemId);
                    if (item == fixture.items.items().end()) continue;
                    if (item->second.category == "food") hasFood = true;
                    if (item->second.category == "ingredient" ||
                        itemId == "salt" || itemId == "fresh_fish")
                        hasIngredient = true;
                }
                check(hasFood && hasIngredient,
                    "gold shop stocks food and cooking ingredients: " + building.id);
            }
        }
    }

    {
        terra::systems::ItemCatalog catalog(data, fixture.items, &fixture.balance);
        const bool audit = std::getenv("TERRA_POWER_AUDIT") != nullptr;
        if (audit) {
            std::cout << catalog.auditReport() << std::endl;
            std::cout << catalog.coverageReport() << std::endl;
        }
        const auto bandOf = [&catalog](const std::string& itemId) {
            const auto* info = catalog.itemInfo(itemId);
            return info ? info->powerBand : std::string{};
        };
        const auto techniqueBand = [&catalog](const std::string& techniqueId) {
            const auto* info = catalog.techniqueInfo(techniqueId);
            return info ? info->powerBand : std::string{};
        };
        const auto bandRank = [](const std::string& band) {
            return terra::systems::powerBandRank(band);
        };

        // Fixed-baseline invariant: adding a new legendary item must not move
        // any existing item's ratio or band (no live catalog averaging).
        {
            const double swordRatioBefore = catalog.itemInfo("wooden_sword")->ratio;
            const std::string swordBandBefore = bandOf("wooden_sword");
            terra::registry::ItemRegistry augmented = fixture.items;
            auto synthetic = fixture.items.items().at("iron_sword");
            synthetic.id = "test_ultra_blade";
            synthetic.name = "Test Ultra Blade";
            synthetic.physicalDamage = 999.0;
            synthetic.tier = 0;
            synthetic.unique = false;
            synthetic.shopEligible = true;
            augmented.addItem(synthetic);
            terra::systems::ItemCatalog augmentedCatalog(
                data, augmented, &fixture.balance);
            check(augmentedCatalog.itemInfo("wooden_sword") != nullptr &&
                    augmentedCatalog.itemInfo("wooden_sword")->ratio == swordRatioBefore &&
                    augmentedCatalog.itemInfo("wooden_sword")->powerBand == swordBandBefore,
                "adding a legendary item does not move fixed class/tier baselines");
            check(augmentedCatalog.itemInfo("test_ultra_blade") != nullptr &&
                    augmentedCatalog.itemInfo("test_ultra_blade")->powerBand == "legendary",
                "synthetic legendary item classifies as legendary within its tier");
        }

        // Rarity label alone never sets the band; final crafted stats do.
        {
            auto crafted = fixture.items.items().at("iron_sword");
            crafted.id = "test_sword_rarity";
            crafted.rarity = "legendary";
            const auto baseInfo = catalog.evaluateItem(crafted);
            check(baseInfo.powerBand == bandOf("iron_sword"),
                "changing only the rarity label does not change power band");
            crafted.physicalDamage *= 1.55; // CraftingEngine legendary rarity factor
            const auto boostedInfo = catalog.evaluateItem(crafted);
            check(bandRank(boostedInfo.powerBand) > bandRank(baseInfo.powerBand),
                "final stats boosted by crafting rarity raise the classified band");
        }

        // Realm tier mapping uses data/material_tiers.json indices.
        check(catalog.itemInfo("iron_sword") != nullptr &&
                catalog.itemInfo("iron_sword")->realmTier == 0,
            "Mortal items stay on tier 0");
        check(catalog.itemInfo("jade_fan") != nullptr &&
                catalog.itemInfo("jade_fan")->realmTier == 1,
            "Qi Condensation items use material tier 1");
        check(data.crafting().materialTier(1) != nullptr &&
                data.crafting().materialTier(1)->realmId == "qi_condensation",
            "material tier 1 maps to Qi Condensation");
        check(bandOf("wooden_sword") == "bad",
            "weak authored weapon classifies bad among tier-0 weapons");
        check(bandRank(bandOf("iron_sword")) > bandRank(bandOf("wooden_sword")),
            "stronger authored sword has a higher relative band than a wooden sword");
        check(!techniqueBand("iron_strike").empty() &&
                catalog.techniqueInfo("iron_strike") != nullptr &&
                catalog.techniqueInfo("iron_strike")->realmTier == 0,
            "technique tier is authored independently of mastery rank");
        check(bandRank(techniqueBand("basic_offense")) <
                bandRank(techniqueBand("sword_cleave")),
            "advanced sword art outranks the basic punch band");

        // Realm-relative band bands are tied to tier baselines, not global
        // raw values.
        for (const auto& [id, item] : fixture.items.items()) {
            const auto* info = catalog.itemInfo(id);
            check(info != nullptr && info->valid && !info->powerBand.empty(),
                "every catalog item resolves a power band: " + id);
            if (!info || !info->valid) continue;
            if (item.unique || item.category == "currency") continue;
            (void)item;
        }
        for (const auto& technique : data.techniques()) {
            const auto* info = catalog.techniqueInfo(technique.id);
            check(info != nullptr && info->valid && !info->powerBand.empty(),
                "every technique resolves a power band: " + technique.id);
        }

        // Budget gating examples: destitute Qi Condensation bandit and a
        // top-sect disciple.
        terra::systems::NpcLoadoutGenerator loadouts(
            data, fixture.items, catalog, fixture.balance);
        const auto makeActor = [&](unsigned seed, double minAttribute) {
            auto actor = generator.generate("human", "common_human",
                data.backgrounds().front().id, seed);
            for (auto& [attributeId, attribute] : actor.attributes) {
                (void)attributeId;
                attribute.value = std::max(attribute.value, minAttribute);
            }
            return actor;
        };
        const auto equippedItem = [](const terra::core::Character& actor,
                                     const std::string& slot) -> std::string {
            const auto found = actor.inventory.equipmentSlots.find(slot);
            if (found == actor.inventory.equipmentSlots.end()) return {};
            if (const auto* stack = actor.inventory.stackFor(found->second))
                return stack->itemId;
            return found->second;
        };
        const auto techniqueUsableByLoadout = [&](const terra::core::Character& actor,
                                                  const std::string& techniqueId,
                                                  const std::string& weaponId) {
            const auto* technique = data.technique(techniqueId);
            if (technique == nullptr) return false;
            const std::string weaponStyle = weaponId.empty() ? std::string{}
                : (fixture.items.items().at(weaponId).combatStyleId);
            if (!weaponId.empty() && technique->requiresFreeHand) return false;
            if (!technique->combatStyleId.empty()) {
                if (const auto* style = data.combatStyle(technique->combatStyleId)) {
                    if (style->category == "weapon" &&
                        (weaponId.empty() || weaponStyle != technique->combatStyleId))
                        return false;
                }
            }
            for (const auto& [attributeId, required] : technique->requirements.attributes) {
                const auto found = actor.attributes.find(attributeId);
                if (found == actor.attributes.end() || found->second.value + 1.0e-9 < required)
                    return false;
            }
            return true;
        };

        const auto* banditProfile = data.enemy("road_bandit");
        check(banditProfile != nullptr, "road bandit profile exists");
        if (banditProfile != nullptr) {
            terra::systems::NpcLoadoutRequest request;
            request.actorId = "road_bandit";
            request.seedKey = "core-bandit-test";
            request.tier = 1;
            request.budgetId = loadouts.budgetForEnemy(*banditProfile, 1);
            request.explicitTechniqueIds = banditProfile->techniqueIds;
            check(request.budgetId == "destitute_qc_bandit",
                "Qi Condensation bandit uses the destitute tier-1 budget");
            const auto actor = makeActor(8801, 8.0);
            const auto loadout = loadouts.generate(actor, request);
            if (audit) {
                std::cout << "bandit budget=" << request.budgetId
                          << " weapon=" << loadout.weaponItemId
                          << " armor=" << loadout.armorItemId << " techs=";
                for (const auto& id : loadout.techniqueIds) std::cout << id << " ";
                std::cout << std::endl;
            }
            check(!loadout.techniqueIds.empty(),
                "destitute bandit still receives usable low-tier techniques");
            check(!loadout.weaponItemId.empty(), "destitute bandit receives a weapon");
            if (!loadout.weaponItemId.empty()) {
                const auto* item = [&]() -> const terra::core::ItemDefinition* {
                    const auto it = fixture.items.items().find(loadout.weaponItemId);
                    return it == fixture.items.items().end() ? nullptr : &it->second;
                }();
                check(item != nullptr && item->tier <= 1,
                    "bandit weapon respects tier-1 realm ceiling");
                const int rank = bandRank(bandOf(loadout.weaponItemId));
                check(rank >= 0 && rank <= 1,
                    "bandit weapon is capped at common band");
                check(item != nullptr && !item->unique,
                    "bandit never receives unique gear from automatic pools");
            }
            for (const auto& techniqueId : loadout.techniqueIds) {
                const auto* techn = data.technique(techniqueId);
                check(techn != nullptr && techn->tier <= 1,
                    "bandit technique respects tier-1 ceiling: " + techniqueId);
                const int rank = bandRank(techniqueBand(techniqueId));
                check(rank >= 0 && rank <= 1,
                    "bandit technique is capped at common band: " + techniqueId);
                check(techniqueUsableByLoadout(actor, techniqueId, loadout.weaponItemId),
                    "bandit technique is compatible with equipped weapon and stats: " + techniqueId);
            }
            check(equippedItem(actor, "main_hand").empty(),
                "generate() does not mutate the actor before applyLoadout");
            auto equippedActor = actor;
            loadouts.applyLoadout(equippedActor, loadout);
            check(equippedItem(equippedActor, "main_hand") == loadout.weaponItemId,
                "applyLoadout equips the selected main-hand weapon");
            check(std::find(equippedActor.learnedCombatSkills.begin(),
                    equippedActor.learnedCombatSkills.end(), loadout.techniqueIds.front()) !=
                    equippedActor.learnedCombatSkills.end(),
                "applyLoadout records learned techniques");
        }

        {
            terra::systems::NpcLoadoutRequest request;
            request.actorId = "top_sect_disciple_test";
            request.seedKey = "core-top-sect-test";
            request.tier = 1;
            request.budgetId = "top_sect_disciple_qc";
            const auto actor = makeActor(8802, 10.0);
            const auto loadout = loadouts.generate(actor, request);
            if (audit) {
                std::cout << "top sect budget=" << request.budgetId
                          << " weapon=" << loadout.weaponItemId
                          << " armor=" << loadout.armorItemId << " techs=";
                for (const auto& id : loadout.techniqueIds) std::cout << id << " ";
                std::cout << std::endl;
            }
            bool anyRarePlus = false;
            bool anyBad = false;
            auto verifyPiece = [&](const std::string& itemId) {
                if (itemId.empty()) return;
                const auto it = fixture.items.items().find(itemId);
                if (it == fixture.items.items().end()) { anyBad = true; return; }
                check(it->second.tier <= 1, "top-sect item respects realm tier ceiling");
                const int rank = bandRank(bandOf(itemId));
                if (rank < 1) anyBad = true; // never bad
                if (rank >= 2) anyRarePlus = true;
            };
            verifyPiece(loadout.weaponItemId);
            verifyPiece(loadout.armorItemId);
            check(!loadout.techniqueIds.empty(), "top-sect disciple receives combat techniques");
            for (const auto& techniqueId : loadout.techniqueIds) {
                const auto* techn = data.technique(techniqueId);
                check(techn != nullptr && techn->tier <= 1,
                    "top-sect technique respects tier ceiling: " + techniqueId);
                const int rank = bandRank(techniqueBand(techniqueId));
                if (rank < 1) anyBad = true;
                if (rank >= 2) anyRarePlus = true;
                check(techniqueUsableByLoadout(actor, techniqueId, loadout.weaponItemId),
                    "top-sect technique compatible with weapon and requirements: " + techniqueId);
            }
            check(!anyBad, "top-sect disciple never receives bad gear or arts");
            check(anyRarePlus, "top-sect disciple is guaranteed at least one rare+ pick");
        }

        // Determinism: same seed produces identical loadout; different actors
        // vary within budget.
        {
            terra::systems::NpcLoadoutRequest request;
            request.actorId = "determinism_actor";
            request.seedKey = "det";
            request.tier = 1;
            request.budgetId = "town_guard";
            const auto actor = makeActor(8803, 8.0);
            const auto a = loadouts.generate(actor, request);
            const auto b = loadouts.generate(actor, request);
            check(a.weaponItemId == b.weaponItemId && a.armorItemId == b.armorItemId &&
                    a.techniqueIds == b.techniqueIds,
                "NPC loadout generation is deterministic for a stable seed");
        }

        // Dynamic shop assortments: deterministic, persisted snapshots, tier
        // and currency gates, pruning safety, and restock behavior.
        {
            terra::systems::TownEngine towns(data, fixture.items, fixture.balance);
            auto state = terra::core::GameState{};
            state.hasCharacter = true;
            state.character = makeActor(7317, 5.0);
            state.currentTownId = "green_river_town";
            state.hoursIntoDay = 12.0;
            towns.ensureStock(state);
            const auto* greenTown = towns.town("green_river_town");
            check(greenTown != nullptr, "green river town exists");
            const auto* greenGeneral = greenTown
                ? towns.townBuilding(*greenTown, "green_river_general") : nullptr;
            check(greenGeneral != nullptr, "green river general store exists");
            if (greenGeneral != nullptr) {
                const auto& snapshot = state.townAssortments["green_river_town"]["green_river_general"];
                check(snapshot.generatedDay >= 0 && !snapshot.itemIds.empty(),
                    "mortal village general store receives a dynamic assortment");
                if (audit) {
                    std::cout << "green_river_general dynamic:";
                    for (const auto& id : snapshot.itemIds)
                        std::cout << " " << id << "(" << bandOf(id) << ")";
                    std::cout << std::endl;
                }
                const auto stocked = terra::systems::TownEngine::stockedItemIds(
                    state, "green_river_town", *greenGeneral);
                for (const auto& itemId : snapshot.itemIds) {
                    const auto it = fixture.items.items().find(itemId);
                    check(it != fixture.items.items().end(),
                        "dynamic stock item is registered: " + itemId);
                    if (it == fixture.items.items().end()) continue;
                    const auto& item = it->second;
                    check(item.tier <= 0, "mortal village stock respects tier-0 cap: " + itemId);
                    check(item.currency == terra::core::Currency::Gold,
                        "mortal village stock is gold-denominated: " + itemId);
                    check(item.shopEligible && !item.unique,
                        "dynamic stock honors shopEligible and unique flags: " + itemId);
                    check(bandRank(bandOf(itemId)) <= 1,
                        "mortal general store does not stock rare/legendary goods: " + itemId);
                }
                check(std::find(snapshot.itemIds.begin(), snapshot.itemIds.end(),
                        "starfall_blade") == snapshot.itemIds.end(),
                    "unique artifact never enters dynamic shop stock");
                check(std::find(snapshot.itemIds.begin(), snapshot.itemIds.end(),
                        "healing_pill") == snapshot.itemIds.end(),
                    "spirit-stone pill never enters the gold-only mortal store");
                // Starter village library must not stock rare/legendary manuals.
                const auto* greenLibrary = towns.townBuilding(
                    *greenTown, "green_river_library");
                if (greenLibrary != nullptr) {
                    const auto& libraryIds = state.townAssortments["green_river_town"]
                        ["green_river_library"].itemIds;
                    for (const auto& itemId : libraryIds) {
                        const auto it = fixture.items.items().find(itemId);
                        if (it == fixture.items.items().end()) continue;
                        check(it->second.tier <= 0 &&
                                it->second.currency == terra::core::Currency::Gold,
                            "starter library stock stays tier-0 gold goods: " + itemId);
                        check(bandRank(bandOf(itemId)) <= 1,
                            "starter library excludes rare/legendary manual bands: " + itemId);
                    }
                }

                // Snapshot and sold counts survive ensureStock (buy/UI cadence).
                const std::string dynamicId = snapshot.itemIds.front();
                const std::string key = "green_river_general:" + dynamicId;
                state.townStock["green_river_town"][key] = 0;
                const auto snapshotBefore = snapshot.itemIds;
                towns.ensureStock(state);
                check(state.townAssortments["green_river_town"]["green_river_general"].itemIds ==
                        snapshotBefore,
                    "ensureStock does not regenerate or reroll assortment");
                check(state.townStock["green_river_town"][key] == 0,
                    "sold dynamic stock is not topped up before restock");
                // Buying path membership: dynamic keys are listed by the
                // shared stock helper and carry stock quantities; selling a
                // listed item restocks its shelf.
                check(state.townStock["green_river_town"].contains(key),
                    "dynamic assortment keys are initialized in townStock");
                check(std::find(stocked.begin(), stocked.end(), dynamicId) != stocked.end(),
                    "stockedItemIds includes dynamic assortment keys");

                // Restock interval refreshes assortment epoch and inventory.
                state.world.day += std::max(1, fixture.balance.town.restockIntervalDays);
                state.townLastRestockDay = 0;
                check(towns.restockIfDue(state), "restockIfDue fires after interval");
                const auto& refreshed =
                    state.townAssortments["green_river_town"]["green_river_general"];
                check(refreshed.restockEpoch ==
                        state.world.day / std::max(1, fixture.balance.town.restockIntervalDays),
                    "restockIfDue advances the persisted assortment epoch");
                const auto currentStocked = terra::systems::TownEngine::stockedItemIds(
                    state, "green_river_town", *greenGeneral);
                bool onlyCurrentKeys = true;
                for (const auto& [stockKey, quantity] : state.townStock["green_river_town"]) {
                    (void)quantity;
                    if (!stockKey.starts_with("green_river_general:")) continue;
                    const std::string itemId = stockKey.substr(std::string("green_river_general:").size());
                    if (std::find(currentStocked.begin(), currentStocked.end(), itemId) ==
                        currentStocked.end()) {
                        onlyCurrentKeys = false;
                        break;
                    }
                }
                check(onlyCurrentKeys,
                    "stale dynamic keys are pruned only after restock regenerates the snapshot");
            }

            const auto* azureTown = towns.town("azure_cloud_city");
            const auto* azureMarket = azureTown
                ? towns.townBuilding(*azureTown, "azure_spirit_market") : nullptr;
            check(azureMarket != nullptr, "azure spirit market exists");
            if (azureMarket != nullptr) {
                const auto& snapshot =
                    state.townAssortments["azure_cloud_city"]["azure_spirit_market"];
                check(!snapshot.itemIds.empty(),
                    "cultivator spirit market receives dynamic stock");
                if (audit) {
                    std::cout << "azure_spirit_market dynamic:";
                    for (const auto& id : snapshot.itemIds)
                        std::cout << " " << id << "(" << bandOf(id) << ")";
                    std::cout << std::endl;
                }
                for (const auto& itemId : snapshot.itemIds) {
                    const auto it = fixture.items.items().find(itemId);
                    if (it == fixture.items.items().end()) continue;
                    const auto& item = it->second;
                    check(item.currency == terra::core::Currency::SpiritStones,
                        "spirit market only stocks accepted spirit-stone goods: " + itemId);
                    const auto* tier = data.townTier(azureTown->tierId);
                    if (tier != nullptr) {
                        const int rank = bandRank(bandOf(itemId));
                        const int cap = rank <= 1 ? tier->commonItemTierCap : tier->rareItemTierCap;
                        check(item.tier <= cap,
                            "spirit market respects town tier caps by band: " + itemId);
                    }
                }
            }
        }

        // Loot budget: category rolls respect tier/band/currency caps, while
        // explicit authored item rolls stay pinned.
        {
            const auto* banditTable = data.lootTable("bandit_road");
            check(banditTable != nullptr && banditTable->itemBudgetId == "loot_bandit_road",
                "bandit road table carries its loot budget");
            if (banditTable != nullptr) {
                for (unsigned salt = 1; salt <= 40; ++salt) {
                    const auto pile = terra::systems::LootEngine::rollLoot(*banditTable,
                        fixture.items.items(), "Road Bandit", "bandit", "green_river_town",
                        10, salt, &catalog, &data);
                    for (const auto& entry : pile.entries) {
                        if (entry.isCurrency || entry.itemId.empty()) continue;
                        const auto it = fixture.items.items().find(entry.itemId);
                        if (it == fixture.items.items().end()) continue;
                        // Only category rolls are budget-filtered; explicit
                        // pinned entries have ids in the authored table.
                        const bool pinned = std::any_of(banditTable->rolls.begin(),
                            banditTable->rolls.end(), [&](const auto& roll) {
                                return roll.itemId == entry.itemId;
                            });
                        if (pinned) continue;
                        const auto& item = it->second;
                        check(item.tier <= 1, "bandit loot respects tier ceiling: " + item.id);
                        check(item.currency == terra::core::Currency::Gold,
                            "bandit loot category roll stays gold goods: " + item.id);
                        check(bandRank(bandOf(item.id)) <= 2,
                            "bandit loot excludes legendary category drops: " + item.id);
                        check(!item.unique, "bandit loot never drops unique items: " + item.id);
                    }
                }
            }
            // Container profile budget: low cave caches roll tier-0 gold goods;
            // explicit treasure/pill category rolls in the high ruin chest use
            // the high-tier budget.
            const auto* caveChest = data.lootTable("cave_chest_low");
            check(caveChest != nullptr &&
                    caveChest->containerProfileId == "cave_cache_low" &&
                    caveChest->itemBudgetId == "chest_low",
                "low cave chest carries a container profile and budget");
            if (caveChest != nullptr) {
                for (unsigned salt = 1; salt <= 30; ++salt) {
                    const auto pile = terra::systems::LootEngine::rollLoot(*caveChest,
                        fixture.items.items(), "Sealed cache", "chest", "green_river_town",
                        3, salt, &catalog, &data);
                    for (const auto& entry : pile.entries) {
                        if (entry.isCurrency || entry.itemId.empty()) continue;
                        const auto it = fixture.items.items().find(entry.itemId);
                        if (it == fixture.items.items().end()) continue;
                        const bool pinned = std::any_of(caveChest->rolls.begin(),
                            caveChest->rolls.end(), [&](const auto& roll) {
                                return roll.itemId == entry.itemId;
                            });
                        if (pinned) continue;
                        check(it->second.tier <= 0,
                            "low chest category drops stay tier-0: " + entry.itemId);
                        check(it->second.currency == terra::core::Currency::Gold,
                            "low chest category drops stay gold goods: " + entry.itemId);
                        check(bandRank(bandOf(entry.itemId)) <= 2,
                            "low chest excludes legendary category drops: " + entry.itemId);
                    }
                }
            }
            const auto* ruinChest = data.lootTable("ruin_chest_high");
            check(ruinChest != nullptr &&
                    ruinChest->containerProfileId == "ruin_cache_high",
                "high ruin chest carries the high-tier container profile");
        }

        // Catalog coverage: every non-unique shop-eligible item is reachable by
        // at least one shop/budget pool or an explicit authored reference.
        check(catalog.coverageReport().find("orphaned=0") != std::string::npos,
            "catalog coverage report has no orphaned shop-eligible items");
        // Every enemy profile has a valid derived or authored budget.
        for (const auto& enemy : data.enemies()) {
            if (enemy.kind == "beast" || enemy.kind == "prey") continue;
            for (int tier = enemy.tierMin; tier <= enemy.tierMax; ++tier) {
                const std::string budgetId = loadouts.budgetForEnemy(enemy, tier);
                check(data.itemBudget(budgetId) != nullptr,
                    "enemy profile resolves a valid item budget: " + enemy.id + "@" +
                        std::to_string(tier));
            }
        }
        for (const auto& role : data.populace().roles) {
            if (!role.itemBudgetId.empty())
                check(data.itemBudget(role.itemBudgetId) != nullptr,
                    "populace role references a valid item budget: " + role.id);
        }

        // Manuals inherit the granted technique's relative classification.
        {
            const auto* manual = catalog.itemInfo("skill_iron_strike");
            check(manual != nullptr && manual->powerBand == techniqueBand("iron_strike"),
                "combat manual inherits its granted technique's power band");
        }
    }

    {
        // Deferred plan items: gathering pools, recipe ingredient tags/pools,
        // named kits (backgrounds, rank stores, quest rewards), and tavern
        // dynamic pantry stock.
        terra::systems::ItemCatalog catalog(data, fixture.items, &fixture.balance);
        const auto bandOf = [&catalog](const std::string& itemId) {
            const auto* info = catalog.itemInfo(itemId);
            return info ? info->powerBand : std::string{};
        };
        const auto bandRank = [](const std::string& band) {
            return terra::systems::powerBandRank(band);
        };

        // ---- Gathering resource pools ----
        {
            const auto* fields = data.location("green_river_fields");
            check(fields != nullptr, "fields location exists for gathering pools");
            if (fields != nullptr) {
                const auto resources = terra::systems::GatheringResolver::resourcesForLocation(
                    *fields, data, catalog, &fixture.balance);
                check(resources.size() > fields->resources.size(),
                    "location gathering pool appends catalog-picked resources");
                for (const auto& authored : fields->resources) {
                    const bool found = std::any_of(resources.begin(), resources.end(),
                        [&authored](const auto& entry) {
                            return entry.itemId == authored.itemId &&
                                entry.abundance == authored.abundance;
                        });
                    check(found, "explicit authored resource stays in resolved list: " +
                        authored.itemId);
                }
                int added = 0;
                for (const auto& resource : resources) {
                    const bool isAuthored = std::any_of(fields->resources.begin(),
                        fields->resources.end(), [&resource](const auto& entry) {
                            return entry.itemId == resource.itemId;
                        });
                    if (isAuthored) continue;
                    ++added;
                    const auto itemIt = fixture.items.items().find(resource.itemId);
                    check(itemIt != fixture.items.items().end(),
                        "pool resource resolves a catalog item: " + resource.itemId);
                    if (itemIt == fixture.items.items().end()) continue;
                    const auto& item = itemIt->second;
                    check(item.tier == 0,
                        "mortal fields pool yields only tier-0 resources: " + resource.itemId);
                    check(item.currency == terra::core::Currency::Gold,
                        "mortal fields pool yields gold goods: " + resource.itemId);
                    check(item.category == "food" || item.category == "ingredient",
                        "fields pool respects authored categories: " + resource.itemId);
                    check(bandRank(bandOf(resource.itemId)) <= 1,
                        "mortal fields pool caps band at common: " + resource.itemId);
                    checkNear(catalog.normalizedValue(item, catalog.defaultGoldPerSpiritStone())
                            <= 200.0 ? 1.0 : 0.0, 1.0, 1.0e-9,
                        "fields pool respects normalized value cap: " + resource.itemId);
                    check((resource.toolCategory == "farming" ||
                           resource.toolCategory == "harvesting") &&
                            resource.attribute == "insight",
                        "pool entries carry authored gather profile: " + resource.itemId);
                    check(resource.abundance >= 0.5 && resource.abundance <= 1.2 + 1.0e-9,
                        "pool abundance stays in authored range: " + resource.itemId);
                    const auto tags = terra::systems::IngredientPool::tagsForItem(item);
                    check(std::find(tags.begin(), tags.end(), "prepared") == tags.end(),
                        "natural gathering pool excludes prepared dishes: " + resource.itemId);
                }
                check(added > 0, "fields location resolves at least one pool resource");
                const auto again = terra::systems::GatheringResolver::resourcesForLocation(
                    *fields, data, catalog, &fixture.balance);
                bool deterministic = again.size() == resources.size();
                for (std::size_t i = 0; deterministic && i < resources.size(); ++i)
                    deterministic = again[i].itemId == resources[i].itemId &&
                        again[i].abundance == resources[i].abundance;
                check(deterministic, "gathering pool resolution is deterministic for a location");
            }

            const auto* spring = data.location("azure_spirit_spring");
            check(spring != nullptr, "spirit spring location exists for high-tier gathering");
            if (spring != nullptr) {
                const auto resources = terra::systems::GatheringResolver::resourcesForLocation(
                    *spring, data, catalog, &fixture.balance);
                check(resources.size() > spring->resources.size(),
                    "high-tier spirit spring appends pool resources");
                for (const auto& authored : spring->resources) {
                    check(std::any_of(resources.begin(), resources.end(),
                            [&authored](const auto& entry) {
                                return entry.itemId == authored.itemId;
                            }),
                        "spirit spring explicit resource retained: " + authored.itemId);
                }
                for (const auto& resource : resources) {
                    const auto itemIt = fixture.items.items().find(resource.itemId);
                    if (itemIt == fixture.items.items().end()) continue;
                    const bool isAuthored = std::any_of(spring->resources.begin(),
                        spring->resources.end(), [&resource](const auto& entry) {
                            return entry.itemId == resource.itemId;
                        });
                    if (isAuthored) continue;
                    check(itemIt->second.tier <= 4,
                        "spirit spring pool respects tier ceiling: " + resource.itemId);
                    check(itemIt->second.category == "food" ||
                            itemIt->second.category == "ingredient" ||
                            itemIt->second.category == "material" ||
                            itemIt->second.category == "treasure",
                        "spirit spring pool respects categories: " + resource.itemId);
                }
            }

            const auto* oldForest = data.biome("old_forest");
            check(oldForest != nullptr, "old forest biome exists");
            if (oldForest != nullptr) {
                const auto specPlain = terra::systems::WildernessEngine::specForLocal(
                    data, "green_river_town", 3, 14, "old_forest", "surface");
                const auto specPooled = terra::systems::WildernessEngine::specForLocal(
                    data, "green_river_town", 3, 14, "old_forest", "surface",
                    {}, {}, &catalog, &fixture.balance);
                check(specPooled.resources.size() > specPlain.resources.size(),
                    "wilderness spec appends biome gathering pool seeds when catalog bound");
                for (const auto& seed : specPlain.resources) {
                    check(std::any_of(specPooled.resources.begin(),
                            specPooled.resources.end(), [&seed](const auto& entry) {
                                return entry.itemId == seed.itemId;
                            }),
                        "wilderness spec retains authored biome resources: " + seed.itemId);
                }
                const auto specPooledAgain = terra::systems::WildernessEngine::specForLocal(
                    data, "green_river_town", 3, 14, "old_forest", "surface",
                    {}, {}, &catalog, &fixture.balance);
                check(specPooled.resources.size() == specPooledAgain.resources.size(),
                    "wilderness pool seeds are deterministic");
                for (std::size_t i = 0; i < specPooled.resources.size() &&
                        i < specPooledAgain.resources.size(); ++i)
                    check(specPooled.resources[i].itemId == specPooledAgain.resources[i].itemId,
                        "wilderness pool seed identity is stable");
            }

            // Locations list pools through the catalog-bound activity engine
            // while direct/unbound callers keep authored-only behavior.
            const auto* forest = data.location("green_river_forest");
            if (forest != nullptr) {
                const auto resolved = terra::systems::GatheringResolver::resourcesForLocation(
                    *forest, data, catalog, &fixture.balance);
                std::string poolOnlyItem;
                for (const auto& resource : resolved) {
                    const bool authored = std::any_of(forest->resources.begin(),
                        forest->resources.end(), [&resource](const auto& entry) {
                            return entry.itemId == resource.itemId;
                        });
                    if (!authored) { poolOnlyItem = resource.itemId; break; }
                }
                check(!poolOnlyItem.empty(),
                    "forest location exposes a pool-only resource");
                if (!poolOnlyItem.empty()) {
                    auto gatherer = generator.generate("human", "common_human",
                        data.backgrounds().front().id, 88041);
                    terra::systems::ActivityEngine boundEngine(data, fixture.items,
                        fixture.balance, &catalog);
                    terra::core::ActivityState gatherState;
                    std::string startError;
                    check(boundEngine.start(gatherState, gatherer,
                            terra::core::ActivityKind::Gather,
                            forest->id + "|" + poolOnlyItem, 2, startError),
                        "catalog-bound gather activity starts on a pool resource: " + startError);
                    terra::systems::ActivityEngine unboundEngine(data, fixture.items,
                        fixture.balance);
                    terra::core::ActivityState unboundState;
                    std::string unboundError;
                    check(!unboundEngine.start(unboundState, gatherer,
                            terra::core::ActivityKind::Gather,
                            forest->id + "|" + poolOnlyItem, 2, unboundError),
                        "unbound activity engine keeps authored-only gather validation");
                }
            }
        }

        // ---- Recipe ingredient tags/pools ----
        {
            const terra::registry::RecipeDefinition* poolRecipe = nullptr;
            for (const auto& recipe : data.recipes())
                if (recipe.id == "spirit_herb_pill_recipe") poolRecipe = &recipe;
            check(poolRecipe != nullptr && !poolRecipe->ingredients.empty() &&
                    poolRecipe->ingredients.front().itemId.empty() &&
                    std::find(poolRecipe->ingredients.front().tags.begin(),
                        poolRecipe->ingredients.front().tags.end(), "herb") !=
                        poolRecipe->ingredients.front().tags.end(),
                "recipe ingredient pool selector is authored");
            if (poolRecipe != nullptr && !poolRecipe->ingredients.empty()) {
                const auto candidates = terra::systems::IngredientPool::candidateItems(
                    fixture.items, poolRecipe->ingredients.front());
                check(!candidates.empty(), "recipe herb pool resolves candidates");
                bool includesEmber = false;
                bool includesGinseng = false;
                for (const auto* candidate : candidates) {
                    check(candidate->tier == 1,
                        "recipe herb pool respects tier range: " + candidate->id);
                    check(terra::systems::IngredientPool::matchesItem(
                            *candidate, poolRecipe->ingredients.front()),
                        "recipe pool candidate matches selector: " + candidate->id);
                    if (candidate->id == "ember_herb") includesEmber = true;
                    if (candidate->id == "spirit_ginseng") includesGinseng = true;
                    check(candidate->id != "frost_dew" && candidate->id != "spring_water" &&
                            candidate->id != "mushroom" &&
                            candidate->id != "nascent_soul_lotus",
                        "recipe herb pool excludes liquids, tier-0 and tier-4 items: " +
                            candidate->id);
                }
                check(includesEmber && includesGinseng,
                    "recipe herb pool includes authored spirit herbs");
            }
            const auto* explicitRecipe = data.recipes().empty() ? nullptr :
                &data.recipes().front();
            if (explicitRecipe != nullptr && !explicitRecipe->ingredients.empty()) {
                const auto& ingredient = explicitRecipe->ingredients.front();
                check(!ingredient.itemId.empty() &&
                        terra::systems::IngredientPool::matchesItem(
                            fixture.items.items().at(ingredient.itemId), ingredient),
                    "explicit recipe item ingredients remain pinned");
            }

            const auto* grill = data.cookingRecipe("cook_grilled_catch");
            check(grill != nullptr && grill->inputs.size() == 1 &&
                    grill->inputs.front().itemId.empty() &&
                    std::find(grill->inputs.front().tags.begin(),
                        grill->inputs.front().tags.end(), "fish") !=
                        grill->inputs.front().tags.end(),
                "cooking recipe ingredient pool selector is authored");
            if (grill != nullptr && grill->inputs.size() == 1) {
                const auto candidates = terra::systems::IngredientPool::candidateItems(
                    fixture.items, grill->inputs.front());
                bool freshFish = false;
                bool spiritCarp = false;
                for (const auto* candidate : candidates) {
                    const auto tags = terra::systems::IngredientPool::tagsForItem(*candidate);
                    check(std::find(tags.begin(), tags.end(), "fish") != tags.end(),
                        "fish pool candidate carries fish tag: " + candidate->id);
                    check(candidate->tier <= 1,
                        "fish pool candidate respects tier ceiling: " + candidate->id);
                    check(candidate->id != "cooked_fish" && candidate->id != "smoked_fish",
                        "prepared fish does not satisfy raw fish pool: " + candidate->id);
                    if (candidate->id == "fresh_fish") freshFish = true;
                    if (candidate->id == "spirit_carp") spiritCarp = true;
                }
                check(freshFish && spiritCarp,
                    "fish ingredient pool covers tier-0 and tier-1 raw fish");

                terra::core::Inventory inventory;
                const auto& fresh = fixture.items.items().at("fresh_fish");
                const auto& cooked = fixture.items.items().at("cooked_fish");
                check(inventory.add(fresh, 1) && inventory.add(cooked, 1),
                    "pool cooking test pack holds raw and prepared fish");
                check(terra::systems::IngredientPool::hasCookingIngredients(
                        inventory, fixture.items, *grill),
                    "pool recipe sees a matching raw fish in the pack");
                check(terra::systems::IngredientPool::consumeCookingIngredients(
                        inventory, fixture.items, *grill),
                    "pool recipe consumes a matching raw fish");
                check(inventory.stackFor("fresh_fish") == nullptr &&
                        inventory.stackFor("cooked_fish") != nullptr,
                    "pool consumption removes raw fish and leaves prepared fish");
                std::string missing;
                check(!terra::systems::IngredientPool::hasCookingIngredients(
                        inventory, fixture.items, *grill, &missing) && !missing.empty(),
                    "pool recipe reports a missing ingredient when only prepared fish remain");
                check(!terra::systems::IngredientPool::consumeCookingIngredients(
                        inventory, fixture.items, *grill),
                    "pool recipe consumption fails when no candidate remains");
            }
        }

        // ---- Named kits: backgrounds, organization rank stores, quests ----
        {
            const auto* backgroundKit = data.itemKit("background_wanderer_kit");
            check(backgroundKit != nullptr &&
                    std::find(backgroundKit->fixedItemIds.begin(),
                        backgroundKit->fixedItemIds.end(), "bedroll") !=
                        backgroundKit->fixedItemIds.end(),
                "background kit is authored with a fixed item");
            const auto kitItems = terra::systems::KitSystem::resolveById(data, catalog,
                "background_wanderer_kit",
                "background|wandering_orphan|human|common_human");
            check(!kitItems.empty() &&
                    std::find(kitItems.begin(), kitItems.end(), "bedroll") != kitItems.end(),
                "background kit resolution keeps fixed items");
            const auto kitItemsAgain = terra::systems::KitSystem::resolveById(data, catalog,
                "background_wanderer_kit",
                "background|wandering_orphan|human|common_human");
            check(kitItems == kitItemsAgain, "background kit resolution is deterministic");
            for (const auto& itemId : kitItems) {
                const auto itemIt = fixture.items.items().find(itemId);
                check(itemIt != fixture.items.items().end(),
                    "background kit item exists: " + itemId);
                if (itemIt == fixture.items.items().end()) continue;
                check(itemIt->second.tier == 0,
                    "background kit respects tier budget: " + itemId);
            }
            const auto wanderer = generator.generate("human", "common_human",
                "wandering_orphan", 0);
            check(wanderer.inventory.stackFor("bedroll") != nullptr,
                "wandering orphan background receives its starting kit item");

            const auto* rankKit = data.itemKit("rank_sect_inner_supplies");
            check(rankKit != nullptr && !rankKit->fixedItemIds.empty(),
                "rank stock kit is authored");
            const auto rankItems = terra::systems::KitSystem::resolveById(data, catalog,
                "rank_sect_inner_supplies", "rank|azure_cloud_sect|inner_disciple");
            check(rankItems.size() >= rankKit->fixedItemIds.size(),
                "rank kit resolves fixed and budget picks");
            for (const auto& itemId : rankItems) {
                const auto itemIt = fixture.items.items().find(itemId);
                if (itemIt == fixture.items.items().end()) continue;
                const bool fixed = std::find(rankKit->fixedItemIds.begin(),
                    rankKit->fixedItemIds.end(), itemId) != rankKit->fixedItemIds.end();
                check(fixed || itemIt->second.tier == 1,
                    "rank kit budget picks respect tier-1 budget: " + itemId);
                check(itemIt->second.category == "pill" ||
                        itemIt->second.category == "ingredient" ||
                        itemIt->second.category == "food" ||
                        itemIt->second.category == "tool",
                    "rank kit respects category budget: " + itemId);
            }

            terra::app::GameSession orgSession(data, fixture.items, fixture.balance);
            orgSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 88042));
            terra::core::OrganizationMembership membership;
            membership.organizationId = "azure_cloud_sect";
            membership.rankId = "inner_disciple";
            orgSession.character().society.memberships.push_back(membership);
            const auto stockIds = orgSession.organizationStockItemIds(
                "azure_cloud_sect", "inner_disciple");
            const auto* org = terra::systems::OrganizationSystem::findOrganization(
                data, "azure_cloud_sect");
            const auto* rank = org ? terra::systems::OrganizationSystem::findRank(
                *org, "inner_disciple") : nullptr;
            check(rank != nullptr, "inner disciple rank exists");
            if (rank != nullptr) {
                for (const auto& itemId : rank->stockItemIds)
                    check(std::find(stockIds.begin(), stockIds.end(), itemId) !=
                        stockIds.end(),
                        "rank store keeps explicit milestone stock: " + itemId);
                for (const auto& itemId : rankItems)
                    check(std::find(stockIds.begin(), stockIds.end(), itemId) !=
                        stockIds.end(),
                        "rank store includes resolved kit stock: " + itemId);
                check(stockIds.size() > rank->stockItemIds.size(),
                    "rank store merges dynamic kit stock without replacing milestones");
                std::string kitOnlyItem;
                for (const auto& itemId : rankItems)
                    if (std::find(rank->stockItemIds.begin(), rank->stockItemIds.end(),
                            itemId) == rank->stockItemIds.end()) {
                        kitOnlyItem = itemId;
                        break;
                    }
                check(!kitOnlyItem.empty(),
                    "rank kit adds at least one item outside explicit milestones");
                if (!kitOnlyItem.empty()) {
                    orgSession.character().goldCoins = 100000;
                    std::string buyMessage;
                    check(orgSession.buyOrganizationStock("azure_cloud_sect",
                            kitOnlyItem, buyMessage),
                        "rank store sells resolved kit stock: " + buyMessage);
                    check(orgSession.character().inventory.stackFor(kitOnlyItem) != nullptr,
                        "purchased rank kit item lands in the pack");
                }
                std::string rejectMessage;
                check(!orgSession.buyOrganizationStock("azure_cloud_sect",
                        "starfall_blade", rejectMessage),
                    "rank store rejects items outside explicit and kit stock");
            }

            const auto* hideQuest = data.quest("hide_delivery");
            check(hideQuest != nullptr &&
                    hideQuest->rewards.kitId == "quest_tanner_supplies",
                "quest reward pool kit is authored");
            if (hideQuest != nullptr) {
                terra::app::GameSession questKitSession(data, fixture.items,
                    fixture.balance);
                questKitSession.beginNewGame(generator.generate("human", "common_human",
                    data.backgrounds().front().id, 88043));
                auto& questState = questKitSession.state();
                questState.quests["hide_delivery"].stage = 1;
                check(addItemToCharacter(questState.character, "beast_hide", 4),
                    "quest turn-in hides packed");
                std::string turnInMessage;
                check(questKitSession.quests().turnIn(questState, *hideQuest,
                        turnInMessage),
                    "quest with reward kit turns in: " + turnInMessage);
                const auto expectedKit = terra::systems::KitSystem::resolveById(
                    data, catalog, hideQuest->rewards.kitId,
                    "quest|hide_delivery|" +
                        std::to_string(questState.world.day) + "|" +
                        questState.character.name);
                check(std::find(expectedKit.begin(), expectedKit.end(), "salt") !=
                        expectedKit.end(),
                    "quest reward kit resolves its fixed item");
                for (const auto& itemId : expectedKit)
                    check(questState.character.inventory.stackFor(itemId) != nullptr,
                        "quest turn-in grants resolved kit item: " + itemId);
            }
        }

        // ---- Living economy engine (v53) ----
        {
            terra::systems::ItemCatalog catalog(data, fixture.items, &fixture.balance);
            const auto* fishDef = fixture.items.items().contains("fresh_fish")
                ? &fixture.items.items().at("fresh_fish") : nullptr;
            check(fishDef != nullptr, "fresh_fish exists for economy tests");
            if (fishDef != nullptr) {
                terra::core::GameState neutralState;
                checkNear(terra::systems::MarketEngine::priceMultiplier(
                        neutralState, "green_river_town", *fishDef), 1.0, 1.0e-9,
                    "neutral market reproduces authored price multiplier");
                terra::systems::MarketEngine::recordPlayerTrade(
                    neutralState, "green_river_town", *fishDef, 5, true);
                const double afterBuy = terra::systems::MarketEngine::priceMultiplier(
                    neutralState, "green_river_town", *fishDef);
                check(afterBuy > 1.0 && afterBuy <= 1.75,
                    "buying raises local price pressure within bounds");
                terra::systems::MarketEngine::advanceDay(neutralState, data,
                    fixture.items, catalog, fixture.balance);
                const double afterDay = terra::systems::MarketEngine::priceMultiplier(
                    neutralState, "green_river_town", *fishDef);
                check(afterDay >= 1.0 && afterDay < afterBuy,
                    "daily market decay eases price pressure monotonically");
                terra::core::GameState sellState;
                terra::systems::MarketEngine::recordPlayerTrade(
                    sellState, "green_river_town", *fishDef, 8, false);
                const double afterSell = terra::systems::MarketEngine::priceMultiplier(
                    sellState, "green_river_town", *fishDef);
                check(afterSell < 1.0 && afterSell >= 0.65,
                    "player selling saturates supply and lowers price within bounds");
                check(terra::systems::MarketEngine::priceReason(
                        sellState, "green_river_town", *fishDef).find("supplied") !=
                        std::string::npos,
                    "market UI reason explains local surplus");
            }

            terra::app::GameSession econSession(data, fixture.items, fixture.balance);
            econSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 92101));
            auto& econState = econSession.state();
            // Buy order fulfilment is atomic: pays once and consumes goods once.
            check(addItemToCharacter(econState.character, "fresh_fish", 2),
                "buy order goods packed");
            terra::core::BuyOrderState order;
            order.id = "order_test";
            order.townId = "green_river_town";
            order.itemId = "fresh_fish";
            order.category = "food";
            order.quantity = 2;
            order.remaining = 2;
            order.unitPrice = 20;
            order.expiresDay = econState.world.day + 2;
            econState.buyOrders["green_river_town"].push_back(order);
            const int goldBeforeOrder = econState.character.goldCoins;
            std::string orderMessage;
            check(econSession.fulfilBuyOrder("green_river_town", "order_test",
                    "fresh_fish", 2, orderMessage),
                "buy order fulfils from packed goods: " + orderMessage);
            check(econState.character.goldCoins == goldBeforeOrder + 40,
                "buy order pays the agreed unit price once");
            check(econSession.character().inventory.stackFor("fresh_fish") == nullptr,
                "buy order removes the sold stack exactly once");
            check(!econSession.fulfilBuyOrder("green_river_town", "order_test",
                    "fresh_fish", 2, orderMessage),
                "fulfilled buy order cannot pay twice");

            // Caravan dispatch selects catalog goods through a shared budget.
            std::string caravanMessage;
            const std::size_t caravansBefore = econState.caravans.size();
            check(econSession.dispatchCaravan("green_river_town",
                    "stonebridge_city", caravanMessage),
                "caravan dispatches between authored towns: " + caravanMessage);
            check(econState.caravans.size() == caravansBefore + 1 &&
                    !econState.caravans.back().cargo.empty(),
                "caravan records bounded tracked cargo");
            if (!econState.caravans.back().cargo.empty()) {
                const auto cargoItem = fixture.items.items().find(
                    econState.caravans.back().cargo.front().itemId);
                check(cargoItem != fixture.items.items().end() &&
                        cargoItem->second.shopEligible && !cargoItem->second.unique,
                    "caravan cargo respects catalog shop/unique gates");
            }

            // Player auction listing escrow returns unsold goods atomically.
            check(econSession.marketAuctionAvailable("green_river_town"),
                "market town exposes the auction service");
            check(addItemToCharacter(econSession.character(), "travel_ration", 1),
                "auction test goods packed");
            const int marketStock = [&] {
                const auto stack = econSession.character().inventory.stackFor("travel_ration");
                return stack ? stack->quantity : 0;
            }();
            std::string auctionMessage;
            check(econSession.createAuctionListing("green_river_town", "travel_ration",
                    1, 10, 1, auctionMessage),
                "player lists goods at auction: " + auctionMessage);
            const auto afterEscrow = econSession.character().inventory.stackFor("travel_ration");
            check(marketStock > 0 && (afterEscrow == nullptr
                    ? marketStock == 1
                    : afterEscrow->quantity == marketStock - 1),
                "auction listing escrows the item immediately");
            for (auto& npc : econState.world.npcs) npc.character.goldCoins = 0;
            const std::string listedId = econState.auctionListings.back().id;
            econState.world.day = econState.auctionListings.back().closeDay;
            terra::systems::MarketEngine::advanceDay(econState, data, fixture.items,
                catalog, fixture.balance);
            const auto settled = std::find_if(econState.auctionListings.begin(),
                econState.auctionListings.end(),
                [&listedId](const auto& entry) { return entry.id == listedId; });
            check(settled != econState.auctionListings.end() && settled->settled &&
                    !settled->sold,
                "unsold auction closes without a sale");
            const auto returnedStack = econSession.character().inventory.stackFor(
                "travel_ration");
            check(returnedStack != nullptr && returnedStack->quantity == marketStock,
                "unsold auction escrow returns exactly the listed quantity");

            // Player bids escrow currency atomically and settlement delivers goods.
            terra::core::AuctionListingState npcListing;
            npcListing.id = "auction_npc_test";
            npcListing.townId = "green_river_town";
            npcListing.sellerId = "npc_seller";
            npcListing.itemId = "travel_ration";
            npcListing.quantity = 1;
            npcListing.minimumBid = 10;
            npcListing.closeDay = econState.world.day + 1;
            econState.auctionListings.push_back(npcListing);
            const int goldBeforeBid = econSession.character().goldCoins;
            check(econSession.placeAuctionBid("auction_npc_test", 25, auctionMessage),
                "player can bid on an NPC auction");
            check(econSession.character().goldCoins == goldBeforeBid - 25,
                "winning bid escrows currency");
            check(econSession.placeAuctionBid("auction_npc_test", 40, auctionMessage),
                "outbid refunds the previous bidder atomically");
            check(econSession.character().goldCoins == goldBeforeBid - 40,
                "only the final bid stays escrowed");
            const int rationBefore = [&] {
                const auto stack = econSession.character().inventory.stackFor("travel_ration");
                return stack ? stack->quantity : 0;
            }();
            econState.world.day = econState.auctionListings.back().closeDay;
            terra::systems::MarketEngine::advanceDay(econState, data, fixture.items,
                catalog, fixture.balance);
            const int rationAfter = [&] {
                const auto stack = econSession.character().inventory.stackFor("travel_ration");
                return stack ? stack->quantity : 0;
            }();
            check(rationAfter == rationBefore + 1,
                "auction settlement delivers the won item exactly once");

            // v53 round-trip keeps ledgers, filters, inventories, and snapshots.
            econState.uiFilters["inventory"] = {"haven", "food", "common", 6, false};
            TempFile econSave("terra_economy_roundtrip");
            std::string saveError;
            check(terra::systems::SaveManager::save(econState, econSave.string(), saveError),
                "v53 economy save succeeds: " + saveError);
            terra::core::GameState econLoaded;
            std::string loadError;
            check(terra::systems::SaveManager::load(econLoaded, econSave.string(), loadError),
                "v53 economy load succeeds: " + loadError);
            check(econLoaded.uiFilters.contains("inventory") &&
                    econLoaded.uiFilters.at("inventory").search == "haven" &&
                    econLoaded.uiFilters.at("inventory").sort == 6 &&
                    !econLoaded.uiFilters.at("inventory").sortAscending,
                "saved per-screen UI filters survive round-trip");
            check(econLoaded.auctionListings.size() == econState.auctionListings.size() &&
                    econLoaded.townMarkets.size() >= econState.townMarkets.size(),
                "market ledgers and auction listings persist across save/load");
        }

        // ---- Recipe/cooking deterministic planner ----
        {
            terra::registry::CookingRecipeDefinition cook;
            cook.id = "test_pool_cook";
            cook.outputItemId = "cooked_fish";
            terra::registry::CookingIngredient explicitIngredient;
            explicitIngredient.itemId = "fresh_fish";
            explicitIngredient.quantity = 2;
            cook.inputs.push_back(explicitIngredient);
            core::Inventory inv;
            const auto* fish = fixture.items.items().contains("fresh_fish")
                ? &fixture.items.items().at("fresh_fish") : nullptr;
            check(fish != nullptr, "fish exists for recipe planner");
            if (fish != nullptr) {
                inv.add(*fish, 1);
                const auto partial = terra::systems::IngredientPool::planCooking(
                    inv, fixture.items, cook);
                check(!partial.ok && partial.entries.size() == 1 &&
                        !partial.entries.front().satisfied &&
                        !partial.entries.front().missingReason.empty(),
                    "partial recipe plan reports missing reason without consuming");
                check(!terra::systems::IngredientPool::consumeCookingIngredients(
                        inv, fixture.items, cook),
                    "partial cooking consumption fails atomically");
                check(inv.stackFor("fresh_fish") != nullptr &&
                        inv.stackFor("fresh_fish")->quantity == 1,
                    "failed cooking leaves the partial stack untouched");
                inv.add(*fish, 1);
                const auto full = terra::systems::IngredientPool::planCooking(
                    inv, fixture.items, cook);
                check(full.ok && !full.entries.empty() &&
                        full.entries.front().take.size() == 1 &&
                        full.entries.front().take.front().first == "fresh_fish" &&
                        full.entries.front().take.front().second == 2,
                    "full planner reports the exact deterministic take list");
                check(terra::systems::IngredientPool::consumeCookingIngredients(
                        inv, fixture.items, cook) &&
                        inv.stackFor("fresh_fish") == nullptr,
                    "planner and consumption agree exactly");

                terra::registry::CookingIngredient poolSelector;
                poolSelector.quantity = 1;
                poolSelector.categories = {"food"};
                cook.inputs = {poolSelector};
                inv.add(*fish, 1);
                const auto selectorPlan = terra::systems::IngredientPool::planCooking(
                    inv, fixture.items, cook);
                check(selectorPlan.ok && !selectorPlan.entries.empty() &&
                        std::find(selectorPlan.entries.front().candidates.begin(),
                            selectorPlan.entries.front().candidates.end(), "fresh_fish") !=
                            selectorPlan.entries.front().candidates.end(),
                    "pool selector planner lists matching owned/catalog candidates");
                check(terra::systems::IngredientPool::consumeCookingIngredients(
                        inv, fixture.items, cook) &&
                        inv.stackFor("fresh_fish") == nullptr,
                    "pool selector consumes the selected matched item");
            }
            terra::registry::RecipeDefinition recipe;
            recipe.id = "test_recipe";
            terra::registry::RecipeIngredient present;
            present.itemId = "fresh_fish";
            present.quantity = 1;
            terra::registry::RecipeIngredient missing;
            missing.itemId = "definitely_missing_item";
            missing.quantity = 1;
            recipe.ingredients = {present, missing};
            core::Inventory recipeInv;
            recipeInv.add(fixture.items.items().at("fresh_fish"), 1);
            const auto recipePlan = terra::systems::IngredientPool::planRecipe(
                recipeInv, fixture.items, recipe);
            check(!recipePlan.ok && recipePlan.entries.size() == 2 &&
                    recipePlan.entries[0].satisfied &&
                    !recipePlan.entries[1].satisfied,
                "recipe planner reports every ingredient, not only the first miss");
        }

        // ---- Quest boards, dynamic turn-in, chains, and expiry ----
        {
            terra::app::GameSession questSession(data, fixture.items, fixture.balance);
            questSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 92102));
            auto& qState = questSession.state();
            questSession.quests().ensureBoard(qState, "green_river_town");
            const auto boardCopy = qState.questBoards.at("green_river_town").offers;
            check(!boardCopy.empty(), "town quest board offers rotating tasks");
            questSession.quests().ensureBoard(qState, "green_river_town");
            const auto& offersAfter = qState.questBoards.at("green_river_town").offers;
            check(offersAfter.size() == boardCopy.size() &&
                    offersAfter.front().id == boardCopy.front().id &&
                    offersAfter.front().templateId == boardCopy.front().templateId,
                "same-day quest board does not reroll persisted offers");
            const std::string firstOfferId = boardCopy.front().id;
            core::Command acceptBoard;
            acceptBoard.type = terra::core::CommandType::AcceptQuest;
            acceptBoard.targetId = "board:green_river_town:" + firstOfferId;
            const auto accepted = questSession.execute(acceptBoard);
            check(accepted.success && qState.dynamicQuests.size() == 1,
                "board offer accepts into a persisted dynamic quest: " + accepted.message);
            check(qState.questBoards.at("green_river_town").offers.front().accepted,
                "accepted board offer is marked used");

            terra::core::GameState questTestState;
            questTestState.hasCharacter = true;
            questTestState.character = generator.generate("human", "common_human",
                data.backgrounds().front().id, 92103);
            terra::core::DynamicQuestState chain;
            chain.instanceId = "dq_chain_test";
            chain.templateId = "board_river_fish";
            chain.name = "Fresh Catch for the Kitchen";
            chain.townId = "green_river_town";
            chain.objectiveType = "gather_item";
            chain.targetId = "fresh_fish";
            chain.requiredCount = 3;
            chain.stage = 1;
            chain.expiresDay = questTestState.world.day + 5;
            chain.rewardGold = 45;
            chain.chainNextTemplateId = "board_grill_fish";
            questTestState.dynamicQuests[chain.instanceId] = chain;
            addItemToCharacter(questTestState.character, "fresh_fish", 3);
            std::string turnInMessage;
            const int goldBeforeTurnIn = questTestState.character.goldCoins;
            check(questSession.quests().turnInDynamic(questTestState, "dq_chain_test",
                    turnInMessage),
                "dynamic board quest turns in once: " + turnInMessage);
            check(questTestState.character.goldCoins == goldBeforeTurnIn + 45,
                "dynamic quest pays authored gold reward");
            check(questTestState.dynamicQuests.at("dq_chain_test").stage == 2,
                "turned-in dynamic quest leaves the active stage");
            int followUps = 0;
            for (const auto& [id, quest] : questTestState.dynamicQuests)
                if (id != "dq_chain_test" && quest.stage == 1 &&
                    quest.templateId == "board_grill_fish")
                    ++followUps;
            check(followUps == 1, "quest chain advances exactly once to its next step");
            check(!questSession.quests().turnInDynamic(questTestState, "dq_chain_test",
                    turnInMessage),
                "completed dynamic quest cannot be turned in twice");

            terra::core::DynamicQuestState expiring;
            expiring.instanceId = "dq_expiry_test";
            expiring.templateId = "board_river_fish";
            expiring.name = "Expiring board task";
            expiring.townId = "green_river_town";
            expiring.objectiveType = "gather_item";
            expiring.targetId = "fresh_fish";
            expiring.requiredCount = 1;
            expiring.stage = 1;
            expiring.expiresDay = 5;
            expiring.giverNpcId = "green_river_merchant";
            expiring.expiryFavorPenalty = 4;
            questTestState.dynamicQuests[expiring.instanceId] = expiring;
            questTestState.npcFavor["green_river_merchant"] = 10;
            questTestState.world.day = 7;
            questSession.quests().advanceDay(questTestState);
            check(questTestState.dynamicQuests.at("dq_expiry_test").stage == 3 &&
                    questTestState.npcFavor.at("green_river_merchant") == 6,
                "expired quest applies its favor penalty once");
            questSession.quests().advanceDay(questTestState);
            check(questTestState.npcFavor.at("green_river_merchant") == 6,
                "expiry consequence does not apply a second time on later days");
        }

        // ---- Discover-based NPC observation ledger and loadout snapshots ----
        {
            terra::app::GameSession obsSession(data, fixture.items, fixture.balance);
            obsSession.beginNewGame(generator.generate("human", "common_human",
                data.backgrounds().front().id, 92104));
            obsSession.character().attributes["insight"].value = 60.0;
            obsSession.character().attributes["divine_sense"].value = 60.0;
            obsSession.character().divineSense.current = 100.0;
            terra::core::Command observe;
            observe.type = terra::core::CommandType::Discover;
            observe.discoverTargetKind = "npc";
            observe.targetId = "green_river_trainer";
            const auto observedResult = obsSession.execute(observe);
            check(observedResult.success,
                "Discover reveals structured NPC observation: " + observedResult.message);
            const auto* ledger = obsSession.npcObservation("green_river_trainer");
            check(ledger != nullptr && ledger->observedDay == obsSession.state().world.day &&
                    ledger->tier >= 1 && !ledger->facts.empty(),
                "observation ledger persists discovered facts only");
            check(obsSession.state().npcLoadoutStates.contains("green_river_trainer"),
                "named NPC has a persisted loadout snapshot");
            const auto revisionBefore = obsSession.npcLoadoutRevision("green_river_trainer");
            check(obsSession.upgradeNpcLoadout("green_river_trainer", "unit test promotion"),
                "named NPC budget loadout upgrades on explicit progression event");
            check(obsSession.npcLoadoutRevision("green_river_trainer") == revisionBefore + 1,
                "loadout upgrade advances its persisted revision");
            check(obsSession.npcObservationStale("green_river_trainer"),
                "loadout upgrade marks prior observation stale");
            const auto secondObserve = obsSession.execute(observe);
            check(!secondObserve.success &&
                    secondObserve.message.find("already searched") != std::string::npos,
                "stale observation cannot bypass the once-per-day Discover lock");

            auto weakObserver = generator.generate("human", "common_human",
                data.backgrounds().front().id, 92105);
            weakObserver.attributes["insight"].value = 0.0;
            weakObserver.attributes["divine_sense"].value = 0.0;
            weakObserver.divineSense.current = 0.0;
            terra::app::GameSession weakSession(data, fixture.items, fixture.balance);
            weakSession.beginNewGame(weakObserver);
            terra::core::Command weakObserve = observe;
            weakObserve.targetId = "green_river_merchant";
            const auto weakResult = weakSession.execute(weakObserve);
            check(!weakResult.success &&
                    weakSession.npcObservation("green_river_merchant") == nullptr,
                "weak senses cannot write an NPC observation ledger");

            // Save/load keeps NPC gear snapshots and ledgers unchanged.
            TempFile npcTemp("terra_npc_snapshot_roundtrip");
            obsSession.setSavePath(npcTemp.string());
            std::string npcSaveMessage;
            check(obsSession.save(npcSaveMessage), "NPC snapshot save succeeds: " + npcSaveMessage);
            const auto snapshotRevision = obsSession.npcLoadoutRevision("green_river_trainer");
            const auto trainerEquipment = obsSession.findNpc("green_river_trainer")->character
                .inventory.equipmentSlots;
            terra::app::GameSession reloaded(data, fixture.items, fixture.balance);
            reloaded.setSavePath(npcTemp.string());
            std::string npcLoadMessage;
            check(reloaded.load(npcLoadMessage), "NPC snapshot load succeeds: " + npcLoadMessage);
            check(reloaded.npcLoadoutRevision("green_river_trainer") == snapshotRevision &&
                    reloaded.findNpc("green_river_trainer")->character.inventory
                        .equipmentSlots == trainerEquipment,
                "persistent NPC gear and revision survive save/load unchanged");
            check(reloaded.npcObservation("green_river_trainer") != nullptr &&
                    reloaded.npcObservationStale("green_river_trainer"),
                "observation ledger and staleness survive save/load");
        }

        // ---- Gathering ecology: weather/season, pressure, hidden Divine-Sense nodes ----
        {
            terra::systems::ItemCatalog catalog(data, fixture.items, &fixture.balance);
            const auto* forest = data.location("green_river_forest");
            const auto* fields = data.location("green_river_fields");
            check(forest != nullptr && fields != nullptr, "ecology test locations exist");
            if (forest != nullptr) {
                terra::systems::GatherEnvironment hiddenEnv;
                hiddenEnv.weather = "clear";
                hiddenEnv.season = "spring";
                hiddenEnv.divineSense = 10.0;
                hiddenEnv.allowHidden = true;
                const auto hiddenResources = terra::systems::GatheringResolver::
                    resourcesForLocation(*forest, data, catalog, &fixture.balance, &hiddenEnv);
                bool foundHiddenTreasure = false;
                for (const auto& resource : hiddenResources)
                    if (resource.itemId == "heavenly_breakthrough_talisman" &&
                        resource.hidden && resource.minDivineSense >= 5)
                        foundHiddenTreasure = true;
                check(foundHiddenTreasure,
                    "Divine Sense opens a hidden rare gathering node");
                hiddenEnv.divineSense = 1.0;
                const auto noHidden = terra::systems::GatheringResolver::
                    resourcesForLocation(*forest, data, catalog, &fixture.balance, &hiddenEnv);
                bool leakedHidden = false;
                for (const auto& resource : noHidden)
                    if (resource.itemId == "heavenly_breakthrough_talisman")
                        leakedHidden = true;
                check(!leakedHidden, "low Divine Sense never exposes hidden node identities");
            }
            if (fields != nullptr) {
                terra::systems::GatherEnvironment spring;
                spring.weather = "clear";
                spring.season = "spring";
                const auto springResources = terra::systems::GatheringResolver::
                    resourcesForLocation(*fields, data, catalog, &fixture.balance, &spring);
                terra::systems::GatherEnvironment winter;
                winter.weather = "snow";
                winter.season = "winter";
                const auto winterResources = terra::systems::GatheringResolver::
                    resourcesForLocation(*fields, data, catalog, &fixture.balance, &winter);
                check(springResources.size() == winterResources.size(),
                    "weather/season changes yield weight without rerolling pool identity");
                bool changedYield = false;
                for (std::size_t i = 0; i < springResources.size() &&
                        i < winterResources.size(); ++i) {
                    if (springResources[i].itemId == winterResources[i].itemId &&
                        winterResources[i].abundance < springResources[i].abundance)
                        changedYield = true;
                }
                check(changedYield, "snow/winter reduces seasonal gather abundance");
                for (const auto& authored : fields->resources) {
                    bool unchanged = false;
                    for (const auto& resource : winterResources)
                        if (resource.itemId == authored.itemId &&
                            resource.abundance == authored.abundance)
                            unchanged = true;
                    check(unchanged, "authored static resources keep their authored abundance");
                }
                winter.harvestPressure = 4.0;
                const auto pressured = terra::systems::GatheringResolver::
                    resourcesForLocation(*fields, data, catalog, &fixture.balance, &winter);
                bool reducedByPressure = false;
                for (const auto& resource : pressured)
                    if (resource.poolId == "fields_forage")
                        for (const auto& base : winterResources)
                            if (base.itemId == resource.itemId &&
                                resource.abundance < base.abundance)
                                reducedByPressure = true;
                check(reducedByPressure, "over-harvest pressure lowers pool abundance");
                terra::core::GameState pressureState;
                terra::systems::GatheringResolver::recordHarvest(pressureState, "loc", "node", 2.0);
                checkNear(terra::systems::GatheringResolver::pressureFor(
                        pressureState, "loc", "node"), 2.0, 1.0e-9,
                    "harvest pressure is recorded per area/node");
                terra::systems::GatheringResolver::advanceDay(pressureState);
                check(terra::systems::GatheringResolver::pressureFor(
                        pressureState, "loc", "node") < 2.0,
                    "harvest pressure decays on daily tick");
            }
        }

        // ---- Encounter layer: formations, boss phase, signature loot, sparring ----
        {
            terra::systems::EncounterEngine encounter(data, fixture.items, fixture.balance);
            checkNear(terra::systems::EncounterEngine::defaultTerrainModifier("arena", "clear"),
                1.0, 1.0e-9, "neutral encounter terrain is identity");
            check(terra::systems::EncounterEngine::formationDamageMultiplier("wedge") > 1.0 &&
                    terra::systems::EncounterEngine::formationGuardsBackline("phalanx"),
                "formation rules change damage/guard behavior");
            const std::string signatureItem = "iron_sword";
            check(fixture.items.items().contains(signatureItem),
                "signature encounter item exists");
            auto strong = generator.generate("human", "common_human",
                data.backgrounds().front().id, 92106);
            for (auto& [nodeId, node] : strong.anatomy.nodes) {
                (void)nodeId;
                if (!node.soulNode) {
                    node.strengthOutput = 220.0;
                    node.dexterityOutput = 220.0;
                }
            }
            auto weak = generator.generate("human", "common_human",
                data.backgrounds().front().id, 92107);
            for (auto& [nodeId, node] : weak.anatomy.nodes) {
                (void)nodeId;
                if (!node.soulNode) {
                    node.strengthOutput = 1.0;
                    node.dexterityOutput = 1.0;
                    node.maximumIntegrity = 30.0;
                    node.integrity = 30.0;
                }
            }
            terra::systems::EncounterSetup setup;
            setup.archetype = "sect";
            setup.terrain = "road";
            setup.weather = "clear";
            setup.playerFormation = "wedge";
            setup.enemyFormation = "phalanx";
            setup.lethal = true;
            setup.seed = 424242ull;
            terra::systems::EncounterUnitInput boss;
            boss.character = weak;
            boss.character.name = "Bandit Chief";
            boss.boss = true;
            boss.archetype = "sect";
            boss.signatureItemId = signatureItem;
            setup.enemies.push_back(boss);
            terra::systems::BossPhaseDefinition phase;
            phase.name = "Last Stand";
            phase.healthPercentThreshold = 100;
            phase.damageMultiplier = 1.25;
            phase.defenseMultiplier = 1.15;
            terra::systems::EncounterUnitInput add;
            add.character = weak;
            add.character.name = "Sect Disciple";
            add.archetype = "sect";
            phase.reinforcements.push_back(add);
            setup.bossPhases.push_back(phase);
            auto strongRunA = strong;
            auto strongRunB = strong;
            const auto outcomeA = encounter.resolve(strongRunA, setup);
            const auto outcomeB = encounter.resolve(strongRunB, setup);
            check(outcomeA.playerWon && outcomeA.rounds == outcomeB.rounds &&
                    outcomeA.log == outcomeB.log,
                "encounter resolution is deterministic for the same seed/context");
            bool summonedReinforcement = false;
            for (const auto& line : outcomeA.log)
                if (line.find("joins the fight") != std::string::npos)
                    summonedReinforcement = true;
            check(summonedReinforcement, "boss phase triggers once and summons adds");
            check(std::find(outcomeA.signatureDrops.begin(), outcomeA.signatureDrops.end(),
                    signatureItem) != outcomeA.signatureDrops.end(),
                "defeated actor drops its real signature item once");

            terra::systems::EncounterSetup sparring = setup;
            sparring.archetype = "sparring";
            sparring.lethal = false;
            sparring.bossPhases.clear();
            sparring.enemies.clear();
            terra::systems::EncounterUnitInput partner;
            partner.character = weak;
            partner.character.name = "Sparring Partner";
            partner.archetype = "sparring";
            partner.signatureItemId = signatureItem;
            sparring.enemies.push_back(partner);
            auto strongSpar = strong;
            const auto sparOutcome = encounter.resolve(strongSpar, sparring);
            check(sparOutcome.nonLethalYield && sparOutcome.signatureDrops.empty() &&
                    sparOutcome.enemiesSurrendered >= 1,
                "sparring yields nonlethally without killing or signature loot");
            terra::systems::EncounterSetup guardSetup = sparring;
            guardSetup.archetype = "guard";
            guardSetup.enemies.clear();
            partner.archetype = "guard";
            guardSetup.enemies.push_back(partner);
            auto strongGuard = strong;
            const auto guardOutcome = encounter.resolve(strongGuard, guardSetup);
            check(guardOutcome.nonLethalYield && guardOutcome.signatureDrops.empty(),
                "guard encounter escalates nonlethally and yields rather than loots");
        }

        // ---- Tavern dynamic stock ----
        {
            terra::systems::TownEngine tavernTowns(data, fixture.items, fixture.balance);
            auto tavernState = terra::core::GameState{};
            tavernState.currentTownId = "green_river_town";
            tavernState.hoursIntoDay = 12.0;
            tavernTowns.ensureStock(tavernState);
            const auto* greenTown = tavernTowns.town("green_river_town");
            const auto* tavern = greenTown
                ? tavernTowns.townBuilding(*greenTown, "green_river_tavern") : nullptr;
            check(tavern != nullptr && tavern->serviceType == "tavern",
                "green river tavern building exists");
            if (tavern != nullptr) {
                const auto& snapshot = tavernState.townAssortments
                    ["green_river_town"][tavern->id];
                check(snapshot.generatedDay >= 0 && !snapshot.itemIds.empty(),
                    "tavern receives a dynamic pantry assortment");
                const auto stocked = terra::systems::TownEngine::stockedItemIds(
                    tavernState, "green_river_town", *tavern);
                for (const auto& itemId : snapshot.itemIds) {
                    const auto itemIt = fixture.items.items().find(itemId);
                    check(itemIt != fixture.items.items().end(),
                        "tavern pantry item exists: " + itemId);
                    if (itemIt == fixture.items.items().end()) continue;
                    const auto& item = itemIt->second;
                    check(item.category == "food" || item.category == "ingredient",
                        "tavern pantry stays food/ingredient: " + itemId);
                    check(item.currency == terra::core::Currency::Gold,
                        "tavern pantry stays gold-denominated: " + itemId);
                    check(item.tier == 0,
                        "tavern pantry respects mortal town tier cap: " + itemId);
                    check(bandRank(bandOf(itemId)) <= 1,
                        "tavern pantry respects mortal band cap: " + itemId);
                    check(catalog.normalizedValue(item,
                            catalog.defaultGoldPerSpiritStone()) <= 500.0 + 1.0e-9,
                        "tavern pantry respects shop value cap: " + itemId);
                    check(std::find(stocked.begin(), stocked.end(), itemId) != stocked.end(),
                        "tavern stock helper exposes pantry items: " + itemId);
                }
            }
        }
    }


    // ---------------------------------------------------------------------
    // Tier 0-4 content expansion audits: weapons, techniques, training,
    // methods, world wiring, source coverage, and split-catalog validation.
    // ---------------------------------------------------------------------
    {
        terra::systems::ItemPowerClassifier classifier(data, fixture.items);
        const auto expectedAttributeFor = [&data](int tier) {
            const auto* materialTier = data.crafting().materialTier(tier);
            return materialTier ? materialTier->expectedAttribute : 0.0;
        };
        const auto bandRankOf = [](const std::string& band) {
            return terra::systems::powerBandRank(band);
        };
        const std::map<std::string, std::pair<double, double>> expectedProfiles = {
            {"sword", {1.0, 1.0}}, {"spear", {1.08, 0.92}}, {"dagger", {0.72, 1.35}},
            {"saber", {1.22, 0.85}}, {"staff", {0.88, 0.88}}, {"halberd", {1.38, 0.72}},
            {"fan", {0.9525, 1.15}}, {"whip", {0.82, 1.22}}, {"claw", {0.93, 1.12}},
            {"hammer", {1.55, 0.65}}, {"twin_blades", {0.78, 1.30}}
        };
        check(data.weaponProfiles().size() == 12, "twelve weapon profiles are loaded (incl blood)");
        for (const auto& [styleId, factors] : expectedProfiles) {
            const auto* profile = data.weaponProfile(styleId);
            check(profile != nullptr && profile->combatStyleId == styleId &&
                    std::abs(profile->damageFactor - factors.first) <= 1.0e-9 &&
                    std::abs(profile->speedFactor - factors.second) <= 1.0e-9,
                "weapon profile factors match the style table: " + styleId);
        }
        check(data.weaponProfile("fan") != nullptr &&
                data.weaponProfile("fan")->damageFactor == 0.9525,
            "fan profile uses exact 0.9525 damage factor");
        check(data.techniques().size() == 311,
            "technique catalog merges 38 legacy + 250 tier 0-4 + 23 blood techniques");
        check(data.methods().size() == 141,
            "method catalog merges 11 legacy + 120 tier 0-4 + 10 blood methods");

        const auto* legacyStarforged = fixture.items.items().count("nascent_star_blade")
            ? &fixture.items.items().at("nascent_star_blade") : nullptr;
        const auto* legacyStarfall = fixture.items.items().count("starfall_blade")
            ? &fixture.items.items().at("starfall_blade") : nullptr;
        check(legacyStarforged != nullptr && legacyStarforged->physicalDamage == 40.0 &&
                legacyStarforged->powerBandOverride == "rare" &&
                legacyStarforged->weaponProfileId.empty(),
            "legacy nascent_star_blade keeps stats with author-rarity override label");
        check(legacyStarfall != nullptr && legacyStarfall->physicalDamage == 26.0 &&
                legacyStarfall->powerBandOverride == "legendary" &&
                legacyStarfall->weaponProfileId.empty(),
            "legacy starfall_blade keeps stats with author-rarity override label");
        const auto* ironSword = fixture.items.items().count("iron_sword")
            ? &fixture.items.items().at("iron_sword") : nullptr;
        check(ironSword != nullptr && ironSword->physicalDamage == 7.0 &&
                ironSword->weaponProfileId.empty(),
            "legacy iron_sword keeps stats and neutral profile");

        const auto& newStyles = std::set<std::string>{
            "saber", "staff", "halberd", "fan", "whip", "claw", "hammer", "twin_blades"};
        const auto& allElements = data.elements();
        std::map<int, int> expansionWeaponsPerTier;
        std::map<int, std::map<std::string, int>> expansionWeaponBandsPerTier;
        std::map<std::string, std::set<std::string>> weaponBandsByStyleAllTiers;
        std::map<std::string, std::set<std::string>> newStyleTier4Legendary;
        int expansionWeaponCount = 0;
        for (const auto& [id, item] : fixture.items.items()) {
            if (id.rfind("exp_", 0) != 0 || item.category != "weapon") continue;
            ++expansionWeaponCount;
            ++expansionWeaponsPerTier[item.tier];
            check(item.tier >= 0 && item.tier <= 4, "expansion weapon tier in range: " + id);
            const auto* profile = data.weaponProfile(item.weaponProfileId);
            check(profile != nullptr && !item.weaponProfileId.empty() &&
                    profile->combatStyleId == item.combatStyleId,
                "expansion weapon has matching profile: " + id);
            check(item.powerBandOverride.empty(), "expansion weapon has no band override: " + id);
            check(item.runeSlots >= 1 && item.runeSlots <= 2,
                "expansion weapon rune slots stay 1-2: " + id);
            if (item.combatStyleId == "fan" && item.tier == 1)
                check(item.runeSlots == 2, "fan reaches 2 rune slots early: " + id);
            const double expectedAttr = expectedAttributeFor(item.tier);
            for (const auto& [attributeId, required] : item.attributeRequirements) {
                (void)attributeId;
                check(required <= expectedAttr + 1.0e-9,
                    "expansion weapon requirement within tier expected attribute: " + id);
            }
            const auto* info = classifier.itemInfo(id);
            check(info != nullptr && info->valid && !info->overridden,
                "expansion weapon classifies without override: " + id);
            if (info != nullptr) {
                ++expansionWeaponBandsPerTier[item.tier][info->computedBand];
                weaponBandsByStyleAllTiers[item.combatStyleId].insert(info->computedBand);
                if (item.tier == 4 && info->computedBand == "legendary" &&
                    newStyles.contains(item.combatStyleId))
                    newStyleTier4Legendary[item.combatStyleId].insert(id);
            }
            if (item.combatStyleId == "fan") {
                check(item.soulDamage > 0.0 && item.physicalDamage > 0.0 &&
                        std::abs(item.soulDamage / item.physicalDamage - (0.35 / 0.55)) < 0.02,
                    "fan weapon keeps 0.55 physical / 0.35 soul split: " + id);
            }
        }
        check(expansionWeaponCount == 250, "250 expansion weapons are present");
        for (int tier = 0; tier < 5; ++tier) {
            check(expansionWeaponsPerTier[tier] == 50,
                "50 expansion weapons per tier: tier " + std::to_string(tier));
            const auto& bands = expansionWeaponBandsPerTier[tier];
            check(bands.at("bad") == 10 && bands.at("common") == 15 &&
                    bands.at("rare") == 15 && bands.at("legendary") == 10,
                "expansion weapon band counts 10/15/15/10: tier " + std::to_string(tier));
        }
        for (const auto& [styleId, profile] : expectedProfiles) {
            (void)profile;
            check(weaponBandsByStyleAllTiers[styleId].size() == 4,
                "every weapon style covers all four bands over the pass: " + styleId);
        }
        for (const auto& styleId : newStyles) {
            check(!newStyleTier4Legendary[styleId].empty(),
                "new style has a tier-4 legendary showcase weapon: " + styleId);
        }

        struct RoleBandCounts { int total{0}; std::map<std::string, int> bands; };
        std::map<int, std::map<std::string, RoleBandCounts>> techniqueRoleBands;
        std::map<int, std::map<std::string, int>> defenseKindCounts;
        std::map<int, std::set<std::string>> elementsPerTier;
        std::map<int, std::map<std::string, std::set<std::string>>> styleRolesPerTier;
        std::set<std::string> expansionTechniqueIds;
        int expansionTechniqueCount = 0;
        for (const auto& technique : data.techniques()) {
            if (technique.id.rfind("exp_", 0) != 0) continue;
            ++expansionTechniqueCount;
            expansionTechniqueIds.insert(technique.id);
            check(technique.tier >= 0 && technique.tier <= 4,
                "expansion technique tier in range: " + technique.id);
            check(technique.powerMetricVersion == 2,
                "expansion technique uses power metric version 2: " + technique.id);
            check(technique.powerBandOverride.empty(),
                "expansion technique has no band override: " + technique.id);
            const double expectedAttr = expectedAttributeFor(technique.tier);
            for (const auto& [attributeId, required] : technique.requirements.attributes) {
                (void)attributeId;
                check(required <= expectedAttr + 1.0e-9,
                    "expansion technique requirement within tier expected attribute: " + technique.id);
            }
            check(!technique.attributeXpPerHour.empty(),
                "expansion technique has attribute XP rates: " + technique.id);
            const auto* info = classifier.techniqueInfo(technique.id);
            check(info != nullptr && info->valid && !info->overridden,
                "expansion technique classifies without override: " + technique.id);
            if (info == nullptr) continue;
            auto& roleBucket = techniqueRoleBands[technique.tier][technique.role];
            ++roleBucket.total;
            ++roleBucket.bands[info->computedBand];
            if (technique.role == "defense") {
                ++defenseKindCounts[technique.tier][technique.defenseKind];
                check(technique.defenseKind == "guard" || technique.defenseKind == "parry" ||
                        technique.defenseKind == "evade",
                    "defense technique uses a known kind: " + technique.id);
            }
            if (technique.role != "training") {
                if (!technique.elementId.empty())
                    elementsPerTier[technique.tier].insert(technique.elementId);
                if (!technique.combatStyleId.empty()) {
                    styleRolesPerTier[technique.tier][technique.combatStyleId].insert(technique.role);
                    const auto* style = data.combatStyle(technique.combatStyleId);
                    bool unlocked = false;
                    if (style != nullptr) {
                        for (const auto& unlock : style->unlocks)
                            if (unlock.techniqueId == technique.id &&
                                unlock.level == technique.requiredStyleLevel)
                                unlocked = true;
                    }
                    check(unlocked, "style technique has matching style unlock level: " + technique.id);
                    check(technique.requiredStyleLevel >= 1 && technique.requiredStyleLevel <= 6,
                        "style technique is teachable within trainer rank 6: " + technique.id);
                }
            }
        }
        check(expansionTechniqueCount == 250, "250 expansion techniques are present");
        using BandMap = std::map<std::string, int>;
        const auto expectBands = [&](const std::string& label, const RoleBandCounts& got,
                                     int total, BandMap expected) {
            bool same = got.total == total && got.bands.size() == expected.size();
            for (const auto& [band, count] : expected)
                same = same && got.bands.contains(band) && got.bands.at(band) == count;
            check(same, label);
        };
        for (int tier = 0; tier < 5; ++tier) {
            const auto& roles = techniqueRoleBands[tier];
            if (tier == 0) {
                expectBands("tier-0 offense role/band counts", roles.at("offense"), 18,
                    {{"bad", 4}, {"common", 5}, {"rare", 5}, {"legendary", 4}});
                expectBands("tier-0 defense role/band counts", roles.at("defense"), 12,
                    {{"bad", 2}, {"common", 4}, {"rare", 4}, {"legendary", 2}});
                expectBands("tier-0 movement role/band counts", roles.at("movement"), 8,
                    {{"bad", 2}, {"common", 2}, {"rare", 2}, {"legendary", 2}});
                expectBands("tier-0 training role/band counts", roles.at("training"), 12,
                    {{"bad", 2}, {"common", 4}, {"rare", 4}, {"legendary", 2}});
            } else {
                expectBands("tier offense role/band counts: " + std::to_string(tier),
                    roles.at("offense"), 20,
                    {{"bad", 4}, {"common", 6}, {"rare", 6}, {"legendary", 4}});
                expectBands("tier defense role/band counts: " + std::to_string(tier),
                    roles.at("defense"), 15,
                    {{"bad", 3}, {"common", 4}, {"rare", 5}, {"legendary", 3}});
                expectBands("tier movement role/band counts: " + std::to_string(tier),
                    roles.at("movement"), 10,
                    {{"bad", 2}, {"common", 3}, {"rare", 3}, {"legendary", 2}});
                expectBands("tier training role/band counts: " + std::to_string(tier),
                    roles.at("training"), 5,
                    {{"bad", 1}, {"common", 2}, {"rare", 1}, {"legendary", 1}});
            }
            const int expectedKind = tier == 0 ? 4 : 5;
            check(defenseKindCounts[tier]["guard"] == expectedKind &&
                    defenseKindCounts[tier]["parry"] == expectedKind &&
                    defenseKindCounts[tier]["evade"] == expectedKind,
                "defense kind split matches the tier matrix: tier " + std::to_string(tier));
            check(elementsPerTier[tier].size() == allElements.size(),
                "all 16 elements appear in non-training techniques: tier " + std::to_string(tier));
            for (const auto& element : allElements) {
                check(elementsPerTier[tier].contains(element.id),
                    "element covered in tier " + std::to_string(tier) + ": " + element.id);
            }
            for (const auto& [styleId, factors] : expectedProfiles) {
                (void)factors;
                const auto& rolesForStyle = styleRolesPerTier[tier][styleId];
                check(rolesForStyle.contains("offense") && rolesForStyle.contains("defense"),
                    "weapon style has offense and defense technique in tier " +
                        std::to_string(tier) + ": " + styleId);
            }
            const auto& bareRoles = styleRolesPerTier[tier]["bare_fist"];
            check(bareRoles.contains("offense") && bareRoles.contains("defense"),
                "bare_fist has offense and defense technique in tier " + std::to_string(tier));
        }

        // Training coverage: every physical node is primary in both a strength
        // and a dexterity tier-0 drill; refined tiers cover all categories.
        {
            const std::vector<std::string> physicalNodes = {
                "head", "eyes", "ears", "left_arm", "right_arm", "torso",
                "lower_dantian", "central_dantian", "left_leg", "right_leg",
                "heart", "lungs", "tail", "wings", "horns"};
            std::vector<const terra::registry::TechniqueDefinition*> tier0Drills;
            const std::map<std::string, std::string> expectedTier0DrillNames = {
                {"exp_t0_training_strength_arms", "Grip & Curls"},
                {"exp_t0_training_dexterity_arms", "Wrist & Arm Weaving"},
                {"exp_t0_training_strength_legs", "Squats"},
                {"exp_t0_training_dexterity_legs", "Footwork Steps"},
                {"exp_t0_training_strength_core", "Planks"},
                {"exp_t0_training_dexterity_core", "Spine & Dantian Twists"},
                {"exp_t0_training_strength_senses", "Neck Bridges"},
                {"exp_t0_training_dexterity_senses", "Balance & Head-Turn Drills"},
                {"exp_t0_training_strength_vitals", "Deep-Breath"},
                {"exp_t0_training_dexterity_vitals", "Quick-Breath Coordination"},
                {"exp_t0_training_strength_species", "Tail, Wing & Horn Drive"},
                {"exp_t0_training_dexterity_species", "Tail Balance & Wing Gliding"}};
            for (const auto& technique : data.techniques()) {
                if (technique.id.rfind("exp_", 0) != 0 || technique.role != "training") continue;
                if (technique.tier == 0) {
                    tier0Drills.push_back(&technique);
                    const auto expectedName = expectedTier0DrillNames.find(technique.id);
                    check(expectedName != expectedTier0DrillNames.end() &&
                            technique.name == expectedName->second,
                        "tier-0 mortal drill uses table name: " + technique.id);
                    double shareSum = 0.0;
                    for (const auto& [nodeId, share] : technique.bodyXpShares) {
                        (void)nodeId;
                        shareSum += share;
                    }
                    check(std::abs(shareSum - 1.0) <= 1.0e-3,
                        "tier-0 drill body XP shares sum to 1: " + technique.id);
                    const auto strengthIt = technique.attributeXpPerHour.find("strength");
                    const auto dexterityIt = technique.attributeXpPerHour.find("dexterity");
                    const double strengthRate = strengthIt == technique.attributeXpPerHour.end()
                        ? 0.0 : strengthIt->second;
                    const double dexterityRate = dexterityIt == technique.attributeXpPerHour.end()
                        ? 0.0 : dexterityIt->second;
                    check((strengthRate > 0.0) != (dexterityRate > 0.0),
                        "tier-0 drill has one dominant strength/dexterity rate: " + technique.id);
                } else {
                    check(technique.tier >= 1 && technique.tier <= 4,
                        "refined drill tier in range: " + technique.id);
                }
            }
            check(tier0Drills.size() == 12, "tier 0 has 12 new training drills");
            for (const auto& nodeId : physicalNodes) {
                bool strengthPrimary = false;
                bool dexterityPrimary = false;
                for (const auto* drill : tier0Drills) {
                    const auto share = drill->bodyXpShares.find(nodeId);
                    if (share == drill->bodyXpShares.end() || share->second < 0.20) continue;
                    const auto strengthIt = drill->attributeXpPerHour.find("strength");
                    const auto dexterityIt = drill->attributeXpPerHour.find("dexterity");
                    const double strengthRate = strengthIt == drill->attributeXpPerHour.end()
                        ? 0.0 : strengthIt->second;
                    const double dexterityRate = dexterityIt == drill->attributeXpPerHour.end()
                        ? 0.0 : dexterityIt->second;
                    if (strengthRate > dexterityRate) strengthPrimary = true;
                    if (dexterityRate > strengthRate) dexterityPrimary = true;
                }
                check(strengthPrimary && dexterityPrimary,
                    "tier-0 training covers physical node in both strength and dexterity drills: " +
                        nodeId);
            }
            for (int tier = 1; tier <= 4; ++tier) {
                int count = 0;
                bool strengthDrill = false, dexterityDrill = false, vitalsDrill = false;
                bool coreMeridianDrill = false, speciesDrill = false;
                for (const auto& technique : data.techniques()) {
                    if (technique.id.rfind("exp_", 0) != 0 || technique.role != "training" ||
                        technique.tier != tier) continue;
                    ++count;
                    const bool hasStrength = technique.attributeXpPerHour.contains("strength");
                    const bool hasDexterity = technique.attributeXpPerHour.contains("dexterity");
                    strengthDrill = strengthDrill || hasStrength;
                    dexterityDrill = dexterityDrill || hasDexterity;
                    vitalsDrill = vitalsDrill ||
                        (technique.bodyXpShares.contains("heart") &&
                         technique.bodyXpShares.contains("lungs"));
                    coreMeridianDrill = coreMeridianDrill ||
                        (technique.bodyXpShares.contains("torso") &&
                         technique.bodyXpShares.contains("lower_dantian") &&
                         technique.bodyXpShares.contains("central_dantian") &&
                         technique.bodyXpShares.contains("meridians"));
                    speciesDrill = speciesDrill ||
                        (technique.bodyXpShares.contains("tail") &&
                         technique.bodyXpShares.contains("wings") &&
                         technique.bodyXpShares.contains("horns"));
                }
                check(count == 5, "refined tier has 5 training drills: tier " + std::to_string(tier));
                check(strengthDrill && dexterityDrill && vitalsDrill && coreMeridianDrill &&
                        speciesDrill,
                    "refined training covers strength/dexterity/vitals/core-meridian/species: tier " +
                        std::to_string(tier));
            }
        }

        // Method matrix, gates, coverage, compatibility, and manual coverage.
        {
            const std::map<int, std::string> expectedRealm = {
                {0, ""}, {1, "qi_condensation"}, {2, "foundation_establishment"},
                {3, "core_formation"}, {4, "nascent_soul"}};
            const std::set<std::string> expectedElements = {
                "earth", "wind", "water", "fire", "lightning", "light", "darkness",
                "life", "death", "destruction", "fate", "metal", "wood", "ice",
                "space", "time"};
            std::set<std::string> allAnatomyNodeIds;
            for (const auto& node : data.anatomyNodes()) allAnatomyNodeIds.insert(node.id);
            const double growthLo[5] = {1.05, 1.15, 1.20, 1.25, 1.30};
            const double growthHi[5] = {1.20, 1.30, 1.35, 1.45, 1.55};
            const double secondaryLo[5] = {1.02, 1.05, 1.08, 1.10, 1.12};
            const double secondaryHi[5] = {1.10, 1.18, 1.20, 1.25, 1.30};
            const double qiLo[5] = {0.90, 0.95, 1.00, 1.05, 1.10};
            const double qiHi[5] = {1.05, 1.12, 1.20, 1.30, 1.40};
            const double primaryReqMin[5] = {3.0, 8.0, 25.0, 75.0, 225.0};
            const double primaryReqMax[5] = {4.0, 12.0, 35.0, 105.0, 320.0};
            const double secondaryReqMin[5] = {2.0, 5.0, 15.0, 45.0, 135.0};
            const double secondaryReqMax[5] = {3.0, 8.0, 22.0, 70.0, 210.0};
            const std::map<int, std::set<std::string>> allowedGrades = {
                {0, {"D", "C"}}, {1, {"C", "B"}}, {2, {"B"}},
                {3, {"B", "A"}}, {4, {"A", "S"}}};
            std::map<int, std::set<std::string>> coveredNodesPerTier;
            int expansionMethodCount = 0;
            for (const auto& method : data.methods()) {
                if (method.id.rfind("exp_", 0) != 0) continue;
                ++expansionMethodCount;
                check(method.tier >= 0 && method.tier <= 4,
                    "expansion method tier in range: " + method.id);
                const int tier = method.tier;
                check(method.requirements.minimumRealmId == expectedRealm.at(tier),
                    "method realm gate matches tier: " + method.id);
                check(allowedGrades.at(tier).contains(method.grade),
                    "method grade within tier allowance: " + method.id);
                check(method.requirements.attributes.size() == 2,
                    "method lists primary and secondary attribute requirements: " + method.id);
                for (const auto& [attributeId, required] : method.requirements.attributes) {
                    (void)attributeId;
                    check(required >= secondaryReqMin[tier] - 1.0e-9 &&
                            required <= primaryReqMax[tier] + 1.0e-9 &&
                            required <= expectedAttributeFor(tier) + 1.0e-9,
                        "method attribute requirement within tier range: " + method.id);
                }
                if (tier == 0) {
                    check(method.requirements.minimumRootGrade.empty() &&
                            method.requirements.minimumRootValue == 0.0,
                        "tier-0 method has no root gate: " + method.id);
                } else if (tier == 1) {
                    check(method.requirements.minimumRootGrade.empty() &&
                            method.requirements.minimumRootValue >= 1.0 &&
                            method.requirements.minimumRootValue <= 2.0,
                        "tier-1 method requires root value 1-2: " + method.id);
                } else if (tier == 2) {
                    check(method.requirements.minimumRootGrade == "C" &&
                            method.requirements.minimumRootValue >= 3.0 &&
                            method.requirements.minimumRootValue <= 4.0,
                        "tier-2 method requires C root value 3+: " + method.id);
                } else if (tier == 3) {
                    check(method.requirements.minimumRootGrade == "B" &&
                            method.requirements.minimumRootValue >= 5.0 &&
                            method.requirements.minimumRootValue <= 6.0,
                        "tier-3 method requires B root value 5+: " + method.id);
                } else {
                    check((method.requirements.minimumRootGrade == "B" ||
                            method.requirements.minimumRootGrade == "A") &&
                            method.requirements.minimumRootValue >= 6.0 &&
                            method.requirements.minimumRootValue <= 8.0,
                        "tier-4 method requires B/A root value 6-8: " + method.id);
                }
                for (const auto& [attributeId, multiplier] : method.attributeGrowthMultipliers) {
                    (void)attributeId;
                    check(multiplier >= secondaryLo[tier] - 1.0e-9 &&
                            multiplier <= growthHi[tier] + 1.0e-9,
                        "method attribute growth within tier range: " + method.id);
                }
                check(method.qiCapacityMultiplier >= qiLo[tier] - 1.0e-9 &&
                        method.qiCapacityMultiplier <= qiHi[tier] + 1.0e-9 &&
                        method.qiRecoveryMultiplier >= qiLo[tier] - 1.0e-9 &&
                        method.qiRecoveryMultiplier <= qiHi[tier] + 1.0e-9,
                    "method Qi cap/recovery multipliers within tier range: " + method.id);
                check(method.lifespanMultiplier >= 1.0 && method.lifespanMultiplier <= 1.20,
                    "method lifespan multiplier valid: " + method.id);
                bool hasPrimaryBody = false;
                for (const auto& [nodeId, multiplier] : method.gainMultipliers.bodyParts) {
                    coveredNodesPerTier[tier].insert(nodeId);
                    check(multiplier >= 1.05 - 1.0e-9 && multiplier <= 1.35 + 1.0e-9,
                        "method body part gain in 1.05-1.35: " + method.id + "/" + nodeId);
                    if (multiplier >= 1.15 - 1.0e-9) hasPrimaryBody = true;
                }
                check(hasPrimaryBody, "method has at least one primary body gain: " + method.id);
                for (const auto& [nodeId, multiplier] : method.gainMultipliers.soulParts) {
                    coveredNodesPerTier[tier].insert(nodeId);
                    check(multiplier >= 1.10 - 1.0e-9 && multiplier <= 1.30 + 1.0e-9,
                        "method soul part gain in 1.10-1.30: " + method.id + "/" + nodeId);
                }
                for (const auto& [attributeId, multiplier] : method.gainMultipliers.globalAttributes) {
                    (void)attributeId;
                    check(multiplier >= 1.05 - 1.0e-9 && multiplier <= 1.20 + 1.0e-9,
                        "method global attribute gain in 1.05-1.20: " + method.id);
                }
                check(!method.complementaryMethodIds.empty(),
                    "method lists complementary methods: " + method.id);
                for (const auto& partnerId : method.complementaryMethodIds) {
                    const auto* partner = data.method(partnerId);
                    check(partner != nullptr && partner->tier == method.tier,
                        "method complementary partner is same-tier and valid: " +
                            method.id + " -> " + partnerId);
                }
                check(!method.biomeMultipliers.empty() && !method.layerMultipliers.empty() &&
                        !method.timeMultipliers.empty(),
                    "method has environment affinities: " + method.id);
                check(method.sunlightAffinity >= -1.0 && method.sunlightAffinity <= 1.0 &&
                        method.yangAffinity >= -1.0 && method.yangAffinity <= 1.0 &&
                        method.yinAffinity >= -1.0 && method.yinAffinity <= 1.0,
                    "method sunlight/yin-yang affinities bounded: " + method.id);
                check(!method.tags.empty() && !method.preferredTags.empty() &&
                        !method.opposedTags.empty(),
                    "method tags and compatibility tags present: " + method.id);
            }
            check(expansionMethodCount == 120, "120 expansion methods are present");
            for (int tier = 0; tier < 5; ++tier) {
                int single = 0, dual = 0, triple = 0, none = 0;
                std::set<std::string> singleElements;
                int bodyRole = 0, qiRole = 0, soulRole = 0, artRole = 0;
                for (const auto& method : data.methods()) {
                    if (method.id.rfind("exp_", 0) != 0 || method.tier != tier) continue;
                    const auto& elements = method.requirements.elements;
                    if (elements.size() == 1) {
                        ++single;
                        singleElements.insert(elements.front());
                    } else if (elements.size() == 2) {
                        ++dual;
                    } else if (elements.size() == 3) {
                        ++triple;
                    } else if (elements.empty()) {
                        ++none;
                        if (method.id.find("_none_body") != std::string::npos) ++bodyRole;
                        if (method.id.find("_none_qi") != std::string::npos) ++qiRole;
                        if (method.id.find("_none_soul") != std::string::npos) ++soulRole;
                        if (method.id.find("_none_art") != std::string::npos) ++artRole;
                    }
                }
                check(single == 16 && dual == 2 && triple == 2 && none == 4,
                    "method tier matrix 16/2/2/4: tier " + std::to_string(tier));
                check(singleElements == expectedElements,
                    "method tier covers each of the 16 elements once: tier " + std::to_string(tier));
                check(bodyRole == 1 && qiRole == 1 && soulRole == 1 && artRole == 1,
                    "non-elemental methods cover body/qi/soul/art roles: tier " +
                        std::to_string(tier));
                check(coveredNodesPerTier[tier] == allAnatomyNodeIds,
                    "methods collectively cover every anatomy/soul/meridian node: tier " +
                        std::to_string(tier));
            }
        }

        // Acquisition wiring and source coverage for every new content entry.
        {
            std::set<std::string> sourcedItems;
            std::map<std::string, std::set<std::string>> styleOfferCosts;
            std::set<std::string> styleOfferStyles;
            std::set<std::string> offeredTechniqueIds;
            for (const auto& town : data.towns()) {
                for (const auto& building : town.buildings)
                    for (const auto& itemId : building.stockItemIds)
                        sourcedItems.insert(itemId);
                for (const auto& npc : town.npcs) {
                    for (const auto& offer : npc.combatStyleOffers) {
                        styleOfferStyles.insert(offer.styleId);
                        if (offer.maximumRank >= 6) {
                            for (const auto& [techniqueId, cost] : offer.techniqueLessonCosts) {
                                (void)cost;
                                styleOfferCosts[offer.styleId].insert(techniqueId);
                            }
                        }
                    }
                    for (const auto& offer : npc.techniqueOffers) {
                        const auto* technique = data.technique(offer.techniqueId);
                        check(technique != nullptr && technique->combatStyleId.empty(),
                            "NPC techniqueOffers entry is an existing style-less technique: " +
                                offer.techniqueId);
                        offeredTechniqueIds.insert(offer.techniqueId);
                    }
                }
            }
            for (const auto& table : data.lootTables())
                for (const auto& roll : table.rolls)
                    if (!roll.itemId.empty()) sourcedItems.insert(roll.itemId);

            std::set<std::string> techniqueManualTargets;
            std::set<std::string> methodManualTargets;
            int techniqueManualCount = 0;
            int methodManualCount = 0;
            for (const auto& [id, item] : fixture.items.items()) {
                if (id.rfind("exp_", 0) != 0) continue;
                check(sourcedItems.contains(id), "expansion item has an acquisition source: " + id);
                if (item.category == "combat_skill" && !item.grantedSkillId.empty()) {
                    ++techniqueManualCount;
                    techniqueManualTargets.insert(item.grantedSkillId);
                }
                if (item.category == "manual" && !item.grantedMethodId.empty()) {
                    ++methodManualCount;
                    methodManualTargets.insert(item.grantedMethodId);
                }
            }
            check(techniqueManualCount == 250 && techniqueManualTargets == expansionTechniqueIds,
                "every expansion technique has a matching manual item");
            std::set<std::string> expansionMethodIds;
            for (const auto& method : data.methods())
                if (method.id.rfind("exp_", 0) == 0) expansionMethodIds.insert(method.id);
            check(methodManualCount == 120 && methodManualTargets == expansionMethodIds,
                "every expansion method has a matching manual item");
            for (const auto& styleId : newStyles) {
                check(styleOfferStyles.contains(styleId),
                    "new style has at least one trainer offer: " + styleId);
                for (const auto& technique : data.techniques()) {
                    if (technique.id.rfind("exp_", 0) == 0 && technique.combatStyleId == styleId)
                        check(styleOfferCosts[styleId].contains(technique.id),
                            "rank-6 trainer teaches every new style technique: " +
                                styleId + "/" + technique.id);
                }
            }
            int styleLessTrainingOrMovement = 0;
            for (const auto& technique : data.techniques()) {
                if (technique.id.rfind("exp_", 0) != 0 || !technique.combatStyleId.empty())
                    continue;
                if (technique.role != "training" && technique.role != "movement") continue;
                ++styleLessTrainingOrMovement;
                check(offeredTechniqueIds.contains(technique.id),
                    "style-less training/movement has a direct trainer offer: " + technique.id);
            }
            check(styleLessTrainingOrMovement > 0 && !offeredTechniqueIds.empty(),
                "generic style-less techniqueOffers are wired");
            check(data.hiddenSite("exp_azureseal_vault") != nullptr &&
                    data.hiddenSite("exp_ascendant_armory") != nullptr,
                "curated high-tier hidden sites are registered");
            const auto* showcase = data.lootTable("exp_vault_t4_showcase");
            check(showcase != nullptr, "tier-4 showcase reward table exists");
            if (showcase != nullptr) {
                std::set<std::string> showcaseStyles;
                for (const auto& roll : showcase->rolls) {
                    const auto found = fixture.items.items().find(roll.itemId);
                    if (found == fixture.items.items().end() ||
                        found->second.category != "weapon" ||
                        found->second.tier != 4) continue;
                    const auto* info = classifier.itemInfo(roll.itemId);
                    if (info != nullptr && info->computedBand == "legendary")
                        showcaseStyles.insert(found->second.combatStyleId);
                }
                for (const auto& styleId : newStyles)
                    check(showcaseStyles.contains(styleId),
                        "tier-4 showcase table includes legendary weapon for new style: " + styleId);
            }
            std::set<std::string> ordinaryAzureStock;
            std::set<std::string> azureAuctionStock;
            for (const auto& town : data.towns()) {
                if (town.id != "azure_cloud_city") continue;
                for (const auto& building : town.buildings) {
                    if (building.id == "azure_general" ||
                        building.id == "azure_spirit_market") {
                        for (const auto& itemId : building.stockItemIds)
                            ordinaryAzureStock.insert(itemId);
                    }
                    if (building.id == "azure_auction") {
                        for (const auto& itemId : building.stockItemIds)
                            azureAuctionStock.insert(itemId);
                    }
                }
            }
            for (const auto& [id, item] : fixture.items.items()) {
                if (id.rfind("exp_", 0) != 0 || item.category != "weapon" || item.tier < 3)
                    continue;
                const auto* info = classifier.itemInfo(id);
                if (info == nullptr) continue;
                const int rank = bandRankOf(info->computedBand);
                if (rank > 1) continue;
                check(!ordinaryAzureStock.contains(id),
                    "tier 3-4 bad/common weapon stays out of ordinary shop stock: " + id);
                check(azureAuctionStock.contains(id) || sourcedItems.contains(id),
                    "tier 3-4 bad/common weapon exists in authored auction/reward pools: " + id);
            }
        }

        // Split-catalog loader behavior: valid copy, style-gated offer
        // rejection, duplicate-ID rejection, and missing companion tolerance.
        {
            TempDir registryDir("terra_expansion_registry");
            const auto copiedData = registryDir.path / "data";
            std::filesystem::copy(std::filesystem::path(TERRA_DATA_DIR), copiedData,
                std::filesystem::copy_options::recursive |
                    std::filesystem::copy_options::overwrite_existing);
            terra::registry::GameDataRegistry copiedRegistry;
            std::string loadError;
            check(copiedRegistry.load(copiedData.string(), loadError),
                "copied split registry loads: " + loadError);

            const auto townsPath = copiedData / "towns.json";
            json townsRoot;
            check(readJsonFile(townsPath, townsRoot, loadError),
                "copied towns fixture reads: " + loadError);
            json originalTowns = townsRoot;
            for (auto& town : townsRoot["towns"])
                if (town.value("id", std::string{}) == "green_river_town")
                    for (auto& npc : town["npcs"])
                        if (npc.value("id", std::string{}) == "green_river_trainer")
                            npc["techniqueOffers"].push_back({{"techniqueId", "iron_strike"},
                                {"price", 10}, {"currency", "gold"}, {"minimumFavor", 0}});
            check(writeJsonFile(townsPath, townsRoot, loadError),
                "mutated towns fixture writes: " + loadError);
            terra::registry::GameDataRegistry badOfferRegistry;
            std::string badOfferError;
            check(!badOfferRegistry.load(copiedData.string(), badOfferError) &&
                    badOfferError.find("style-gated") != std::string::npos,
                "loader rejects style-gated techniqueOffers: " + badOfferError);
            check(writeJsonFile(townsPath, originalTowns, loadError),
                "towns fixture restored: " + loadError);

            const auto techniquesPath = copiedData / "techniques_tier_0.json";
            json techniquesRoot;
            check(readJsonFile(techniquesPath, techniquesRoot, loadError),
                "copied tier-0 technique fixture reads: " + loadError);
            json duplicateTechnique = techniquesRoot["techniques"].front();
            techniquesRoot["techniques"].push_back(duplicateTechnique);
            check(writeJsonFile(techniquesPath, techniquesRoot, loadError),
                "duplicate technique fixture writes: " + loadError);
            terra::registry::GameDataRegistry duplicateRegistry;
            std::string duplicateError;
            check(!duplicateRegistry.load(copiedData.string(), duplicateError) &&
                    duplicateError.find("Duplicate") != std::string::npos,
                "loader rejects duplicate technique IDs across merged files: " + duplicateError);
            std::filesystem::copy_file(std::filesystem::path(TERRA_DATA_DIR) / "techniques_tier_0.json",
                techniquesPath, std::filesystem::copy_options::overwrite_existing);

            const auto biomesPath = copiedData / "biomes.json";
            json biomesRoot;
            check(readJsonFile(biomesPath, biomesRoot, loadError),
                "copied biomes fixture reads: " + loadError);
            const json originalBiomes = biomesRoot;
            for (auto& biome : biomesRoot["biomes"]) {
                if (biome.value("id", std::string{}) == "reed_marsh")
                    biome["caveBiome"] = "";
            }
            check(writeJsonFile(biomesPath, biomesRoot, loadError),
                "mutated biomes fixture writes: " + loadError);
            terra::registry::GameDataRegistry brokenLinkRegistry;
            std::string brokenLinkError;
            check(!brokenLinkRegistry.load(copiedData.string(), brokenLinkError) &&
                    (brokenLinkError.find("underground_river") != std::string::npos ||
                     brokenLinkError.find("reed_marsh") != std::string::npos),
                "loader rejects missing access link naming the biome: " + brokenLinkError);
            check(writeJsonFile(biomesPath, originalBiomes, loadError),
                "biomes fixture restored: " + loadError);

            const auto removedTier4 = copiedData / "methods_tier_4.json";
            std::filesystem::remove(removedTier4);
            terra::registry::GameDataRegistry partialRegistry;
            std::string partialError;
            check(partialRegistry.load(copiedData.string(), partialError),
                "missing optional companion method file is tolerated: " + partialError);
        }
    }


    // ---- Blood/toxin/aging/alchemy (v56) ----
    {
        // Toxin registry: exactly the five locked types, valid rates.
        check(data.toxinTypes().size() == 5, "toxin registry has five types");
        std::set<std::string> toxinIds;
        for (const auto& def : data.toxinTypes()) toxinIds.insert(def.id);
        check(toxinIds == std::set<std::string>{"plant", "venom", "rot", "mineral", "demonic"},
            "toxin types are plant/venom/rot/mineral/demonic");
        const auto* demonic = data.toxinType("demonic");
        const auto* venom = data.toxinType("venom");
        const auto* rot = data.toxinType("rot");
        check(demonic && venom && rot &&
                  demonic->bloodDamageRate > venom->bloodDamageRate &&
                  venom->bloodDamageRate > rot->bloodDamageRate,
            "toxin damage rates are tiered (demonic > venom > rot)");

        // Blood anatomy node definition.
        const auto* bloodDef = data.anatomyNode("blood");
        check(bloodDef && bloodDef->bloodNode && bloodDef->vitalityDefined &&
                  bloodDef->vitality == 0.0 && bloodDef->weight == 0.0 &&
                  !bloodDef->targetable,
            "blood node is a defined-vitality-0 special pool");

        terra::systems::BloodEngine bloodEngine(data, fixture.balance);
        terra::systems::ConsumableEngine consumables(data, fixture.balance);
        auto character = generator.generate("human", "common_human",
            data.backgrounds().front().id, 4242);
        check(character.anatomy.nodes.contains("blood") &&
                  character.anatomy.nodes.at("blood").integrity ==
                      character.anatomy.nodes.at("blood").maximumIntegrity,
            "generated character starts with full blood pool");

        // Blood loss never eats physical HP (explicit vitality 0).
        const double physicalBefore = character.anatomy.physicalHealthFraction();
        auto& bloodNode = character.anatomy.nodes.at("blood");
        bloodNode.integrity = bloodNode.maximumIntegrity * 0.30;
        checkNear(character.anatomy.physicalHealthFraction(), physicalBefore, 1.0e-9,
            "blood at 30% leaves physical health fraction unchanged");

        // Blood factor thresholds (95/40/20) and all-attribute debuff.
        const auto params = terra::systems::modifierParams(fixture.balance);
        checkNear(terra::core::bloodFactorFromPercent(0.95, params), 1.0, 1.0e-9,
            "blood factor is 1 at 95%");
        checkNear(terra::core::bloodFactorFromPercent(0.40, params), 0.65, 1.0e-9,
            "blood factor at 40% equals the moderate penalty");
        checkNear(terra::core::bloodFactorFromPercent(0.20, params), 0.40, 1.0e-9,
            "blood factor at 20% equals the great penalty");
        bloodNode.integrity = bloodNode.maximumIntegrity; // restore for aging checks
        character.age = 25;
        character.maximumLifespan = 100;
        const double insightHealthy = terra::core::effectiveAttributeValue(character, "insight");
        bloodNode.integrity = bloodNode.maximumIntegrity * 0.50;
        const double insightBloodied = terra::core::effectiveAttributeValue(character, "insight");
        check(insightBloodied < insightHealthy && insightHealthy > 0.0,
            "blood loss debuffs non-physical attributes too");
        bloodNode.integrity = bloodNode.maximumIntegrity;

        // Aging: none below 50% lifespan, progressive above, physical only.
        character.age = 49;
        const double strengthYoung = terra::core::effectiveAttributeValue(character, "strength");
        const double insightYoung = terra::core::effectiveAttributeValue(character, "insight");
        character.age = 75;
        const double strengthOld = terra::core::effectiveAttributeValue(character, "strength");
        const double insightOld = terra::core::effectiveAttributeValue(character, "insight");
        character.age = 100;
        const double strengthElder = terra::core::effectiveAttributeValue(character, "strength");
        check(strengthOld < strengthYoung && strengthElder < strengthOld,
            "aging debuff grows past 50% lifespan");
        checkNear(insightOld, insightYoung, 1.0e-9,
            "aging does not touch non-physical attributes");
        checkNear(terra::core::agingPhysicalFactor(character, params),
            1.0 - fixture.balance.aging.physicalDebuffMaxPenalty, 1.0e-9,
            "aging factor at 100% lifespan equals the max penalty");
        character.age = 25;
        // Single application: weighted output matches the one modifier factor.
        {
            const auto weighted = terra::systems::weightedOutput(
                character, {{"right_arm", 1.0}}, {{"right_arm", 1.0}}, nullptr);
            const double expected = terra::core::attributeModifierFactor(
                character, "strength", params);
            const double joint = (weighted.strength + weighted.dexterity) / 2.0;
            const double rawJoint = (character.anatomy.nodes.at("right_arm").strengthOutput +
                                     character.anatomy.nodes.at("right_arm").dexterityOutput) / 2.0;
            if (rawJoint > 0.0) {
                checkNear(joint / rawJoint, expected, 1.0e-6,
                    "weightedOutput applies the modifier exactly once");
            }
        }

        // Organic item toxin audit over the full catalog.
        {
            const std::set<std::string> organicCats{"food", "material", "ingredient", "pill"};
            int organicCount = 0;
            bool auditOk = true;
            for (const auto& [id, item] : fixture.items.items()) {
                if (!organicCats.contains(item.category)) continue;
                ++organicCount;
                if (item.toxins.empty()) { auditOk = false; break; }
                for (const auto& [type, amount] : item.toxins) {
                    if (!data.toxinType(type) || amount <= 0.0) auditOk = false;
                }
                if (!auditOk) break;
            }
            check(auditOk && organicCount >= 100,
                "every organic catalog item resolves a valid typed toxin (" +
                    std::to_string(organicCount) + " items)");
        }

        // Pill catalog: 9 focused + 3 grouped + support per tier, 1.4x math.
        for (int tier = 0; tier < 5; ++tier) {
            int focused = 0;
            int grouped = 0;
            double groupedBodyTotal = 0.0;
            for (const auto& [id, item] : fixture.items.items()) {
                if (item.tier != tier || item.category != "pill") continue;
                if (id.rfind("pill_focused_", 0) == 0) {
                    ++focused;
                    check(item.attributeGain.size() == 1 &&
                              std::abs(item.attributeGain.begin()->second -
                                  1.4 * fixture.balance.alchemy.groupedGainByTier[tier]) < 1.0e-9,
                        "focused pill gives 1.4x grouped share: " + id);
                }
                if (id.rfind("pill_grouped_", 0) == 0) {
                    ++grouped;
                    if (id.find("body") != std::string::npos)
                        for (const auto& [attr, gain] : item.attributeGain) {
                            (void)attr;
                            groupedBodyTotal += gain;
                        }
                }
                check(!item.toxins.empty(), "every pill carries a toxin profile: " + id);
            }
            check(focused == 9, "9 focused pills at tier " + std::to_string(tier));
            check(grouped == 3, "3 grouped pills at tier " + std::to_string(tier));
            check(groupedBodyTotal >
                      1.4 * fixture.balance.alchemy.groupedGainByTier[tier],
                "grouped body total exceeds any single focused pill at tier " +
                    std::to_string(tier));
            for (const char* slug : {"pill_qi_recovery_t", "pill_qi_buff_t", "pill_max_qi_t",
                                     "pill_body_tempering_t", "pill_blood_recovery_t",
                                     "pill_blood_tempering_t"}) {
                check(fixture.items.items().contains(std::string(slug) + std::to_string(tier)),
                    std::string("support pill present: ") + slug + std::to_string(tier));
            }
        }

        // Ledger caps: permanent gains stop at the cap, toxin spikes 4.5x,
        // and swapping pill IDs cannot bypass (key is per attribute).
        {
            auto capped = generator.generate("human", "common_human",
                data.backgrounds().front().id, 777);
            const auto& focused = fixture.items.items().at("pill_focused_strength_t0");
            const auto before = terra::core::effectiveAttributeValue(capped, "strength");
            terra::systems::ConsumableOutcome last;
            for (int i = 0; i < 40; ++i) last = consumables.use(capped, focused);
            const double after = terra::core::effectiveAttributeValue(capped, "strength");
            const double cap = fixture.balance.alchemy.attributeCapByTier[0];
            check(last.overcap, "over-cap focused pill use reports overcap");
            check(after - before <= cap + 1.0e-6,
                "permanent attribute gain stops at the ledger cap");
            check(capped.medicineContribution["attribute:strength"] <= cap + 1.0e-9,
                "ledger contribution never exceeds the cap");
            // Training stays uncapped at a full ledger.
            const double trainedBefore =
                terra::systems::presentationAttributeValue(capped, "strength");
            const double gained = terra::systems::awardPhysicalXp(
                capped, "strength", 25.0, {}, data);
            check(gained > 0.0 &&
                      terra::systems::presentationAttributeValue(capped, "strength") >= trainedBefore,
                "natural training remains uncapped at full medicine ledger");
        }
        {
            // Toxin spike: a capped character takes 4.5x the torso toxin.
            auto fresh = generator.generate("human", "common_human",
                data.backgrounds().front().id, 778);
            const auto& focused = fixture.items.items().at("pill_focused_strength_t0");
            consumables.use(fresh, focused);
            const double normalToxin = fresh.bloodState.toxinsByPart["torso"]["rot"];
            auto capped = generator.generate("human", "common_human",
                data.backgrounds().front().id, 779);
            capped.medicineContribution["attribute:strength"] =
                fixture.balance.alchemy.attributeCapByTier[0];
            const auto outcome = consumables.use(capped, focused);
            const double cappedToxin = capped.bloodState.toxinsByPart["torso"]["rot"];
            check(outcome.overcap &&
                      std::abs(cappedToxin / std::max(1.0e-9, normalToxin) -
                          fixture.balance.alchemy.overcapToxinMultiplier) < 1.0e-6,
                "over-cap pill toxin is multiplied");
        }

        // Blood tick: constitution-scaled damage, clotting, clearance, cure.
        {
            auto wounded = generator.generate("human", "common_human",
                data.backgrounds().front().id, 780);
            bloodEngine.ensureBloodNode(wounded);
            const double maxBlood = wounded.anatomy.nodes.at("blood").maximumIntegrity;
            bloodEngine.applyBleed(wounded, "right_arm", 2.0);
            const auto tick = bloodEngine.tickCharacter(wounded, 1.0);
            check(tick.damage > 0.0 &&
                      wounded.anatomy.nodes.at("blood").integrity < maxBlood,
                "bleed tick damages the blood pool");
            const double clotted = wounded.bloodState.bloodLossByPart.contains("right_arm")
                ? wounded.bloodState.bloodLossByPart.at("right_arm") : 0.0;
            check(clotted < 2.0, "clotting reduces localized bleed per tick");
            check(bloodEngine.constitutionDamageFactor(2.0, 10.0) >
                      bloodEngine.constitutionDamageFactor(20.0, 10.0),
                "weak-part constitution scaling exceeds strong-part scaling");
            check(bloodEngine.constitutionDamageFactor(10.0, 2.0) >
                      bloodEngine.constitutionDamageFactor(10.0, 20.0),
                "heart constitution scaling reduces blood damage");
        }
        {
            auto poisoned = generator.generate("human", "common_human",
                data.backgrounds().front().id, 781);
            bloodEngine.ensureBloodNode(poisoned);
            auto& node = poisoned.anatomy.nodes.at("blood");
            node.integrity = node.maximumIntegrity * 0.8;
            const double integrityBefore = node.integrity;
            bloodEngine.applyToxin(poisoned, "torso", "plant", 5.0);
            bloodEngine.applyToxin(poisoned, "torso", "venom", 5.0);
            const double removed = bloodEngine.cureToxins(poisoned, {{"plant", 1.0}});
            const auto& loads = poisoned.bloodState.toxinsByPart.at("torso");
            checkNear(removed, 1.0, 1.0e-9, "type-specific cure removes its dose");
            check(loads.contains("venom") && std::abs(loads.at("venom") - 5.0) < 1.0e-9,
                "wrong-type toxin is untouched by treatment");
            checkNear(node.integrity, integrityBefore, 1.0e-9,
                "toxin treatment does not directly restore blood");
            // Multi-type diminished: dose / (1 + 0.25*(n-1)).
            const double removedMulti = bloodEngine.cureToxins(
                poisoned, {{"plant", 1.0}, {"venom", 1.0}});
            checkNear(removedMulti, 2.0 / 1.25, 1.0e-6,
                "multi-toxin cure applies diminished per-type dose");
        }
        {
            // Death threshold: below 20% blood the tick is lethal.
            auto dying = generator.generate("human", "common_human",
                data.backgrounds().front().id, 782);
            bloodEngine.ensureBloodNode(dying);
            auto& node = dying.anatomy.nodes.at("blood");
            node.integrity = node.maximumIntegrity * 0.19;
            const auto outcome = bloodEngine.tickCharacter(dying, 1.0);
            check(outcome.lethal && outcome.cause == "blood loss",
                "blood below 20% is lethal with cause blood loss");
        }
    }


    // ---- Blood extras: fractional ticks + explicit blood training ----
    {
        terra::systems::BloodEngine bloodEngine(data, fixture.balance);
        auto base = generator.generate("human", "common_human",
            data.backgrounds().front().id, 5150);
        bloodEngine.ensureBloodNode(base);
        bloodEngine.applyBleed(base, "right_arm", 2.0);
        auto halfTicks = base;
        bloodEngine.tickCharacter(halfTicks, 0.5);
        bloodEngine.tickCharacter(halfTicks, 0.5);
        auto fullTick = base;
        bloodEngine.tickCharacter(fullTick, 1.0);
        check(halfTicks.anatomy.nodes.at("blood").integrity >=
                  fullTick.anatomy.nodes.at("blood").integrity - 1.0e-9 &&
              fullTick.anatomy.nodes.at("blood").integrity <
                  base.anatomy.nodes.at("blood").integrity,
            "fractional (5-minute) blood ticks scale damage and clotting monotonically");
        const double bloodBefore = base.anatomy.nodes.at("blood").maximumIntegrity;
        const double bloodTrainingBefore = base.anatomy.nodes.at("blood").healthTraining;
        terra::systems::awardPhysicalXp(base, "constitution", 100.0, {{"blood", 1.0}}, data);
        check(base.anatomy.nodes.at("blood").healthTraining > bloodTrainingBefore &&
                  base.anatomy.nodes.at("blood").maximumIntegrity > bloodBefore,
            "explicit blood body-XP shares train the blood pool");
    }

    return finishSuite("core");
}
} // namespace
} // namespace terra::tests

int main() {
    return terra::tests::runCoreSuite();
}
