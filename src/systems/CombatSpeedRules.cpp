#include "CombatSpeedRules.h"

#include "systems/EquipmentEngine.h"
#include "systems/TechniqueProgressionEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

double CombatSpeedRules::weaponSpeedFactor(const core::Character& character,
                                           const registry::GameDataRegistry& data,
                                           const registry::ItemRegistry* items,
                                           const config::BalanceConfig& balance) {
    if (!items) return 1.0;
    const auto slot = character.inventory.equipmentSlots.find("main_hand");
    if (slot == character.inventory.equipmentSlots.end()) return 1.0;
    const auto* stack = character.inventory.stackFor(slot->second);
    if (!stack || stack->durability <= 0) return 1.0;
    EquipmentEngine equipment(data, *items, balance);
    const auto* item = equipment.resolveItem(slot->second, &character);
    if (!item || item->category != "weapon" || item->weaponProfileId.empty()) return 1.0;
    const auto* profile = data.weaponProfile(item->weaponProfileId);
    if (!profile) return 1.0;
    const auto evaluation = equipment.evaluate(character, *item);
    if (evaluation.effectiveness == EquipmentEffectiveness::Unusable) return 1.0;
    const double effectiveness = evaluation.effectiveness == EquipmentEffectiveness::Reduced
        ? std::clamp(evaluation.multiplier, 0.0, 1.0) : 1.0;
    const double factor = 1.0 + (profile->speedFactor - 1.0) * effectiveness;
    return std::max(0.1, std::isfinite(factor) ? factor : 1.0);
}

double CombatSpeedRules::movementRoundSpeedFactor(const core::Character& character,
                                                  const registry::GameDataRegistry& data,
                                                  const registry::ItemRegistry* items,
                                                  const config::BalanceConfig& balance) {
    TechniqueProgressionEngine progression =
        items ? TechniqueProgressionEngine(data, *items, balance)
              : TechniqueProgressionEngine(data, balance);
    double best = 1.0;
    for (const auto& techniqueId : character.learnedCombatSkills) {
        const auto resolved = progression.resolveTechnique(character, techniqueId);
        if (!resolved) continue;
        if (resolved->role != "movement" && !resolved->travelCapable) continue;
        if (!(resolved->combatSpeedFactor > 1.0)) continue;
        if (!progression.skillAvailability(character, *resolved).usable) continue;
        best = std::max(best, resolved->combatSpeedFactor);
    }
    return best;
}

CombatSpeedBreakdown CombatSpeedRules::evaluate(const core::Character& character,
                                                const registry::GameDataRegistry& data,
                                                const registry::ItemRegistry* items,
                                                const config::BalanceConfig& balance,
                                                double baseAttackSpeed) {
    CombatSpeedBreakdown result;
    result.baseAttackSpeed = std::max(0.1, baseAttackSpeed);
    result.weaponFactor = weaponSpeedFactor(character, data, items, balance);
    result.movementFactor = movementRoundSpeedFactor(character, data, items, balance);
    result.roundSpeed = std::max(0.1, result.baseAttackSpeed * result.weaponFactor *
                                          result.movementFactor);
    return result;
}

int CombatSpeedRules::extraTurnsForSpeeds(double fasterSpeed, double slowerSpeed,
                                          int maxExtraTurns) {
    if (!std::isfinite(fasterSpeed) || !std::isfinite(slowerSpeed)) return 0;
    if (fasterSpeed <= slowerSpeed) return 0;
    const double ratio = fasterSpeed / std::max(0.01, slowerSpeed);
    if (!std::isfinite(ratio) || ratio < 2.0 - 1.0e-9) return 0;
    const long long raw = static_cast<long long>(std::floor(ratio + 1.0e-9)) - 1;
    if (raw <= 0) return 0;
    if (maxExtraTurns <= 0) return static_cast<int>(std::min<long long>(raw, 1000));
    return static_cast<int>(std::min<long long>(raw, maxExtraTurns));
}

} // namespace terra::systems
