#include "EncounterEngine.h"

#include "CombatSpeedRules.h"
#include "systems/CombatEngine.h"
#include "systems/BloodEngine.h"
#include "systems/DerivedStatsEngine.h"

#include <algorithm>
#include <cmath>
#include <deque>

namespace terra::systems {
namespace {

struct Unit {
    core::Character character;
    core::Combatant combatant;
    bool ally{false};
    bool player{false};
    bool boss{false};
    bool elite{false};
    bool dead{false};
    bool fled{false};
    bool surrendered{false};
    bool phaseTriggered{false};
    std::string archetype;
    std::string signatureItemId;
    double damageMultiplier{1.0};
    double defenseMultiplier{1.0};
};

double hpFraction(const Unit& unit) {
    const double maximum = std::max(1.0, unit.combatant.maximumPhysicalHp);
    return unit.combatant.physicalHp / maximum;
}

bool unitActive(const Unit& unit) {
    return !unit.dead && !unit.fled && !unit.surrendered &&
        unit.combatant.physicalHp > 0.0 && unit.combatant.soulHp > 0.0;
}

double weaponBonus(const registry::ItemRegistry& items, const core::Character& character) {
    double bonus = 0.0;
    for (const auto& [slot, equipped] : character.inventory.equipmentSlots) {
        (void)slot;
        for (const auto& stack : character.inventory.stacks) {
            if (stack.itemId != equipped && stack.instanceId != equipped) continue;
            const auto found = items.items().find(stack.itemId);
            if (found != items.items().end())
                bonus = std::max(bonus, found->second.physicalDamage * 0.5);
            break;
        }
    }
    return bonus;
}

} // namespace

EncounterEngine::EncounterEngine(const registry::GameDataRegistry& data,
                                 const registry::ItemRegistry& items,
                                 const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

double EncounterEngine::formationDamageMultiplier(const std::string& formation) {
    if (formation == "wedges" || formation == "wedge") return 1.10;
    if (formation == "skirmish") return 1.05;
    if (formation == "phalanx") return 0.95;
    if (formation == "circle") return 0.90;
    return 1.0;
}

bool EncounterEngine::formationGuardsBackline(const std::string& formation) {
    return formation == "phalanx" || formation == "circle";
}

double EncounterEngine::defaultTerrainModifier(const std::string& terrain,
                                               const std::string& weather) {
    double modifier = 1.0;
    if (terrain == "forest" || terrain == "marsh") modifier *= 0.95;
    else if (terrain == "cliff" || terrain == "ridge") modifier *= 1.05;
    else if (terrain == "cave") modifier *= 0.92;
    else if (terrain == "road" || terrain == "plains") modifier *= 1.02;
    if (weather == "storm") modifier *= 0.90;
    else if (weather == "rain") modifier *= 0.96;
    else if (weather == "snow") modifier *= 0.92;
    return modifier;
}

EncounterOutcome EncounterEngine::resolve(core::Character& player,
                                          const EncounterSetup& setup) const {
    EncounterOutcome outcome;
    if (setup.enemies.empty()) return outcome;
    outcome.terrainModifier = setup.terrainModifier;
    const bool sparring = setup.archetype == "sparring";
    const bool nonLethal = !setup.lethal || sparring;
    DerivedStatsEngine derived(data_, balance_);
    derived.bindItems(&items_);
    CombatEngine combat(balance_);
    core::SeededRng rng(setup.seed);
    combat.bindRng(&rng);

    // Deque keeps references/pointers stable when boss phases append adds
    // during an exchange (vector reallocation previously invalidated targets).
    std::deque<Unit> units;
    auto makeUnit = [&](core::Character character, bool ally, bool mainPlayer,
                        bool boss, bool elite, const std::string& archetype,
                        const std::string& signature) {
        Unit unit;
        unit.character = std::move(character);
        const std::string name = unit.character.name;
        unit.combatant = derived.makeCombatant(unit.character, name);
        unit.ally = ally;
        unit.player = mainPlayer;
        unit.boss = boss;
        unit.elite = elite;
        unit.archetype = archetype;
        unit.signatureItemId = signature;
        units.push_back(std::move(unit));
    };
    core::Character playerCopy = player;
    makeUnit(playerCopy, true, true, false, false, "player", {});
    for (auto ally : setup.playerAllies)
        makeUnit(std::move(ally), true, false, false, false, "ally", {});
    for (const auto& enemy : setup.enemies) {
        auto copy = enemy.character;
        makeUnit(std::move(copy), false, false, enemy.boss, enemy.elite,
                 enemy.archetype.empty() ? setup.archetype : enemy.archetype,
                 enemy.signatureItemId);
    }
    std::vector<BossPhaseDefinition> phases = setup.bossPhases;

    auto aliveCount = [&](bool allySide) {
        int count = 0;
        for (const auto& unit : units)
            if (unit.ally == allySide && unitActive(unit)) ++count;
        return count;
    };
    auto pickTarget = [&](const Unit& attacker) -> Unit* {
        const bool targetAllySide = !attacker.ally;
        std::vector<Unit*> candidates;
        for (auto& unit : units)
            if (unit.ally == targetAllySide && unitActive(unit)) candidates.push_back(&unit);
        if (candidates.empty()) return nullptr;
        if (targetAllySide) {
            // Enemies prefer the player, but may strike allies who stand in
            // front; a guard ally draws some of that pressure.
            Unit* playerTarget = nullptr;
            std::vector<Unit*> allies;
            for (auto* candidate : candidates) {
                if (candidate->player) playerTarget = candidate;
                else allies.push_back(candidate);
            }
            if (playerTarget != nullptr && (allies.empty() || rng.chance(0.65)))
                return playerTarget;
            if (!allies.empty()) return allies[static_cast<std::size_t>(
                rng.rangeInt(0, static_cast<int>(allies.size()) - 1))];
            return playerTarget;
        }
        // Player/allies target frontliners first when the enemy uses a
        // backline-guarding formation.
        const bool guardsBackline = formationGuardsBackline(setup.enemyFormation);
        if (guardsBackline && candidates.size() > 1) {
            // Last non-boss/backline unit is protected by frontliners.
            std::vector<Unit*> front;
            for (auto* candidate : candidates)
                if (!candidate->boss || candidates.size() == 1) front.push_back(candidate);
            if (!front.empty()) candidates = std::move(front);
        }
        Unit* lowest = candidates.front();
        for (auto* candidate : candidates)
            if (hpFraction(*candidate) < hpFraction(*lowest)) lowest = candidate;
        return lowest;
    };

    auto triggerPhases = [&](Unit& unit) {
        if (!unit.boss && !unit.elite) return;
        if (unit.phaseTriggered) return;
        const double percent = std::clamp(hpFraction(unit) * 100.0, 0.0, 100.0);
        std::vector<const BossPhaseDefinition*> matched;
        for (const auto& phase : phases)
            if (percent <= static_cast<double>(phase.healthPercentThreshold))
                matched.push_back(&phase);
        if (matched.empty() && unit.boss && percent <= 50.0) {
            unit.phaseTriggered = true;
            unit.damageMultiplier *= 1.2;
            unit.combatant.bodyDefense *= 1.15;
            unit.combatant.soulDefense *= 1.15;
            outcome.log.push_back(unit.character.name +
                " enters a desperate second phase (enraged).");
            return;
        }
        for (const auto* phase : matched) {
            if (unit.phaseTriggered) break;
            unit.phaseTriggered = true;
            unit.damageMultiplier *= std::max(0.1, phase->damageMultiplier);
            unit.defenseMultiplier *= std::max(0.1, phase->defenseMultiplier);
            unit.combatant.bodyDefense *= unit.defenseMultiplier;
            unit.combatant.soulDefense *= unit.defenseMultiplier;
            outcome.log.push_back(unit.character.name + " shifts into phase: " +
                (phase->name.empty() ? "new stance" : phase->name) + ".");
            for (const auto& reinforcement : phase->reinforcements) {
                Unit add;
                add.character = reinforcement.character;
                add.combatant = derived.makeCombatant(add.character, add.character.name);
                add.ally = false;
                add.boss = reinforcement.boss;
                add.elite = reinforcement.elite;
                add.archetype = reinforcement.archetype.empty()
                    ? setup.archetype : reinforcement.archetype;
                add.signatureItemId = reinforcement.signatureItemId;
                add.phaseTriggered = true;
                outcome.log.push_back(add.character.name + " joins the fight!");
                units.push_back(std::move(add));
            }
        }
    };

    auto checkMorale = [&](Unit& unit) {
        if (!unitActive(unit) || unit.player) return;
        const double fraction = hpFraction(unit);
        if (fraction > 0.35) return;
        if (sparring) return;
        if (setup.archetype == "bandit" || unit.archetype == "bandit") {
            if (fraction < 0.25 && rng.chance(0.22)) {
                unit.fled = true;
                ++outcome.enemiesFled;
                outcome.log.push_back(unit.character.name + " breaks and flees!");
            }
        } else if (setup.archetype == "beast" || unit.archetype == "beast") {
            if (fraction < 0.20 && rng.chance(0.30)) {
                unit.fled = true;
                ++outcome.enemiesFled;
                outcome.log.push_back(unit.character.name + " bolts into the wilds!");
            }
        } else if (nonLethal && fraction < 0.20 && rng.chance(0.50)) {
            unit.surrendered = true;
            ++outcome.enemiesSurrendered;
            outcome.log.push_back(unit.character.name + " yields the fight.");
        }
    };

    auto applyDeath = [&](Unit& unit, bool causeByPlayerSide) {
        if (unit.dead || unit.fled || unit.surrendered) return;
        if (unit.combatant.physicalHp > 0.0 && unit.combatant.soulHp > 0.0) return;
        if (!unit.ally && nonLethal) {
            unit.surrendered = true;
            ++outcome.enemiesSurrendered;
            outcome.nonLethalYield = true;
            outcome.log.push_back(unit.character.name + " is beaten and yields.");
            return;
        }
        unit.dead = true;
        if (!unit.ally) {
            ++outcome.enemiesDefeated;
            if (!unit.signatureItemId.empty() && causeByPlayerSide)
                outcome.signatureDrops.push_back(unit.signatureItemId);
            outcome.log.push_back(unit.character.name + " falls.");
        } else if (!unit.player) {
            ++outcome.playerAlliesLost;
            outcome.log.push_back(unit.character.name + " falls.");
        }
    };

    for (int round = 0; round < 40; ++round) {
        outcome.rounds = round + 1;
        if (aliveCount(false) == 0) {
            outcome.playerWon = true;
            break;
        }
        if (!units.empty() && !unitActive(units.front())) {
            if (units.front().dead) outcome.playerDied = true;
            if (!nonLethal || units.front().dead) outcome.playerWon = false;
            else outcome.nonLethalYield = true;
            break;
        }
        // Speed order among currently active units.
        std::vector<std::size_t> order;
        for (std::size_t i = 0; i < units.size(); ++i)
            if (unitActive(units[i])) order.push_back(i);
        std::stable_sort(order.begin(), order.end(), [&units](std::size_t a, std::size_t b) {
            return units[a].combatant.speed > units[b].combatant.speed;
        });
        bool stop = false;
        for (const std::size_t index : order) {
            if (index >= units.size()) continue;
            Unit& actor = units[index];
            if (!unitActive(actor)) continue;
            // Sparring/yield threshold: stop before a killing blow.
            if (sparring || (setup.archetype == "guard" && nonLethal)) {
                bool threshold = false;
                for (const auto& candidate : units) {
                    if (!unitActive(candidate) || candidate.player) continue;
                    if (hpFraction(candidate) <= 0.20) threshold = true;
                }
                if (threshold) {
                    outcome.nonLethalYield = true;
                    stop = true;
                    break;
                }
            }
            Unit* target = pickTarget(actor);
            if (target == nullptr) break;
            const double formation = actor.ally
                ? formationDamageMultiplier(setup.playerFormation)
                : formationDamageMultiplier(setup.enemyFormation);
            const double base = (3.0 + actor.combatant.strength * 0.70 +
                weaponBonus(items_, actor.character)) * formation *
                std::max(0.25, actor.damageMultiplier) * std::max(0.25, setup.terrainModifier);
            // The faster actor gets a chain of extra attacks against its
            // current target. Re-pick the target and re-check every end
            // condition between individual attacks.
            const int extraTurns = CombatSpeedRules::extraTurnsForSpeeds(
                actor.combatant.speed, target->combatant.speed,
                balance_.combat.maxExtraTurns);
            for (int attackIndex = 0; attackIndex < 1 + extraTurns; ++attackIndex) {
                if (!unitActive(actor)) break;
                if (target == nullptr || !unitActive(*target)) target = pickTarget(actor);
                if (target == nullptr) break;
                const double before = target->combatant.physicalHp;
                // Weapon-profile bleed/toxin (v56) via a synthetic strike skill.
                core::CombatSkill strikeSkill;
                strikeSkill.id = "group_strike";
                {
                    const auto slot = actor.character.inventory.equipmentSlots.find("main_hand");
                    if (slot != actor.character.inventory.equipmentSlots.end()) {
                        const core::ItemDefinition* mainHand = nullptr;
                        if (const auto direct = items_.items().find(slot->second);
                            direct != items_.items().end())
                            mainHand = &direct->second;
                        else {
                            for (const auto& stack : actor.character.inventory.stacks) {
                                if (stack.instanceId != slot->second &&
                                    stack.itemId != slot->second) continue;
                                if (const auto found = items_.items().find(stack.itemId);
                                    found != items_.items().end()) { mainHand = &found->second; break; }
                            }
                        }
                        if (mainHand != nullptr) {
                            strikeSkill.bleedChance = mainHand->bleedChance;
                            strikeSkill.bleedAmount = mainHand->bleedAmount;
                            if (!mainHand->weaponProfileId.empty()) {
                                if (const auto* profile = data_.weaponProfile(mainHand->weaponProfileId)) {
                                    if (profile->bleedChance > strikeSkill.bleedChance) {
                                        strikeSkill.bleedChance = profile->bleedChance;
                                        strikeSkill.bleedAmount = profile->bleedAmount;
                                    }
                                    strikeSkill.toxinType = profile->toxinType;
                                    strikeSkill.toxinChance = profile->toxinChance;
                                    strikeSkill.toxinAmount = profile->toxinAmount;
                                }
                            }
                        }
                    }
                }
                const auto result = combat.resolveAttack(actor.combatant, target->combatant,
                    core::CombatAction::Endure, base, 0.0, 1.0, "", &strikeSkill);
                const double dealt = std::max(0.0, before - target->combatant.physicalHp);
                if (target->player) outcome.totalPlayerDamage += dealt;
                outcome.log.push_back(actor.character.name + " strikes " +
                    target->character.name + " for " + std::to_string(static_cast<int>(dealt)) +
                    ".");
                if (!target->ally) triggerPhases(*target);
                applyDeath(*target, actor.ally);
                if (unitActive(*target)) checkMorale(*target);
                // Check end conditions after every attack.
                if (aliveCount(false) == 0) { outcome.playerWon = true; stop = true; break; }
                if (!units.empty() && !unitActive(units.front())) {
                    if (units.front().dead) outcome.playerDied = true;
                    if (!nonLethal || units.front().dead) outcome.playerWon = false;
                    else outcome.nonLethalYield = true;
                    stop = true;
                    break;
                }
            }
            if (stop) break;
        }
        if (stop) break;
        // Per-round resource recovery from the shared combat engine.
        for (auto& unit : units) {
            if (!unitActive(unit)) continue;
            combat.restoreQiAfterRound(unit.combatant, unit.character.cultivation.maximumQi);
            combat.restoreStaminaAfterRound(unit.combatant, false);
        }
        // Per-round blood tick (v56): once per unit per round after all acted.
        {
            BloodEngine bloodEngine(data_, balance_);
            for (auto& unit : units) {
                if (unit.dead || unit.fled || unit.surrendered) continue;
                const double creationBefore = unit.combatant.bloodFactorAtCreation;
                auto outcome = bloodEngine.tickCombatant(unit.combatant);
                if (sparring && outcome.lethal) {
                    // Practice floor: blood death becomes yield/incapacitated,
                    // never permanent world death.
                    const auto maximum = unit.combatant.anatomyMaximumHealth.find("blood");
                    if (maximum != unit.combatant.anatomyMaximumHealth.end())
                        unit.combatant.anatomyHealth["blood"] =
                            (balance_.blood.deathThreshold + 0.05) * maximum->second;
                    unit.combatant.alive = true;
                    outcome.lethal = false;
                    outcome.bloodPercent = bloodEngine.combatantBloodPercent(unit.combatant);
                }
                bloodEngine.syncToCharacter(unit.combatant, unit.character);
                const double liveFactor = bloodEngine.combatantBloodFactor(unit.combatant);
                const double ratio = creationBefore > 1.0e-9
                    ? liveFactor / creationBefore : 1.0;
                if (std::abs(ratio - 1.0) > 1.0e-9) {
                    unit.combatant.strength *= ratio;
                    unit.combatant.dexterity *= ratio;
                }
                unit.combatant.bloodFactorAtCreation = liveFactor;
                if (outcome.lethal) {
                    unit.combatant.physicalHp = 0.0;
                    applyDeath(unit, unit.ally);
                }
            }
            if (!units.empty() && units.front().dead) outcome.playerDied = true;
            if (aliveCount(false) == 0) outcome.playerWon = true;
        }
    }

    if (outcome.rounds >= 40 && !outcome.playerWon && !outcome.playerDied &&
        !outcome.nonLethalYield) {
        // Stalemate: treat as a withdrawal for the player side.
        outcome.playerFled = true;
    }
    if (outcome.playerWon) {
        // Apply yields/flee flags to units that remained active at stop.
        for (auto& unit : units) {
            if (unit.ally) continue;
            if (!unit.dead && !unit.fled && !unit.surrendered) {
                unit.surrendered = true;
                ++outcome.enemiesSurrendered;
            }
        }
    }
    for (const auto& unit : units) {
        if (unit.player) continue;
        EncounterUnitResult entry;
        entry.name = unit.character.name;
        entry.ally = unit.ally;
        entry.boss = unit.boss;
        entry.survived = !unit.dead;
        entry.fled = unit.fled;
        entry.surrendered = unit.surrendered;
        entry.signatureItemId = unit.signatureItemId;
        outcome.units.push_back(std::move(entry));
    }
    // Deduplicate signature drops.
    std::sort(outcome.signatureDrops.begin(), outcome.signatureDrops.end());
    outcome.signatureDrops.erase(std::unique(outcome.signatureDrops.begin(),
        outcome.signatureDrops.end()), outcome.signatureDrops.end());
    return outcome;
}

} // namespace terra::systems
