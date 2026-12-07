#include "UtilitySkillEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

UtilitySkillEngine::UtilitySkillEngine(const registry::GameDataRegistry& data,
                                       const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

void UtilitySkillEngine::award(core::Character& character, const std::string& skillId,
                               double amount) const {
    if (amount <= 0.0) return;
    character.utilityProficiency[skillId] += amount;
}

int UtilitySkillEngine::level(const core::Character& character,
                              const std::string& skillId) const {
    const auto found = character.utilityProficiency.find(skillId);
    if (found == character.utilityProficiency.end()) return 0;
    return std::min(10, static_cast<int>(std::sqrt(std::max(0.0, found->second) / 10.0)));
}

double UtilitySkillEngine::charmPriceFactor(const core::Character& character) const {
    return std::clamp(1.0 - level(character, "charm") * 0.02, 0.80, 1.0);
}

int UtilitySkillEngine::concealmentLevel(const core::Character& character) const {
    return level(character, "stealth") + level(character, "illusion");
}

double UtilitySkillEngine::pacifyChance(const core::Character& character,
                                        int animalTier) const {
    const double insight = core::effectiveAttributeValue(character, "insight");
    const double chance = 0.05 + insight * 0.004 +
        level(character, "charm") * 0.03 - static_cast<double>(animalTier) * 0.04;
    return std::clamp(chance, 0.0, 0.6);
}

double UtilitySkillEngine::interruptionFactor(const core::Character& character) const {
    return std::clamp(1.0 - level(character, "scheduling") * 0.08, 0.2, 1.0);
}

} // namespace terra::systems
