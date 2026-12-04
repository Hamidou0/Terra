#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/CharacterGenerator.h"
#include "systems/CombatEngine.h"
#include "systems/CultivationEngine.h"
#include "systems/DerivedStatsEngine.h"
#include "systems/SaveManager.h"

#include <cmath>
#include <filesystem>
#include <iostream>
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
    checkNear(attacker.momentum, 0.0, 1e-9, "mitigated attack does not drain attacker momentum");
    checkNear(defender.momentum, fixture.balance.combat.momentumDefenseGain, 1e-9,
        "successful natural defense gains defender momentum");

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
    state.character = character;
    state.character.name = "Round Trip";
    state.world.day = 42;
    const auto savePath = (std::filesystem::temp_directory_path() / "terra_test_save.json").string();
    std::string saveError;
    check(terra::systems::SaveManager::save(state, savePath, saveError), "save succeeds: " + saveError);
    terra::core::GameState loaded;
    std::string loadError;
    check(terra::systems::SaveManager::load(loaded, savePath, loadError), "load succeeds: " + loadError);
    check(loaded.hasCharacter, "loaded has character");
    check(loaded.character.name == "Round Trip", "loaded character name");
    check(loaded.character.attributes.size() == character.attributes.size(), "loaded attributes");
    check(loaded.character.anatomy.nodes.size() == character.anatomy.nodes.size(), "loaded anatomy");
    check(loaded.world.day == 42, "loaded world day");
    std::error_code ignored;
    std::filesystem::remove(savePath, ignored);

    if (failures == 0) {
        std::cout << "All Terra domain tests passed.\n";
        return 0;
    }
    std::cerr << failures << " test(s) failed.\n";
    return 1;
}
