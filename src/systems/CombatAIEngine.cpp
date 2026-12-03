#include "CombatAIEngine.h"

#include <random>

namespace terra::systems {

terra::core::CombatAIChoice CombatAIEngine::chooseAction(
        const std::vector<terra::core::CombatSkill>& skills,
        terra::core::CombatAITier tier, double currentQi, double currentStamina) {
    if (tier != terra::core::CombatAITier::Novice) return {};

    std::vector<const terra::core::CombatSkill*> available;
    for (const auto& skill : skills) {
        if (skill.qiCost <= currentQi && skill.staminaCost <= currentStamina)
            available.push_back(&skill);
    }
    if (available.empty()) return {};

    static std::mt19937 randomEngine{std::random_device{}()};
    std::uniform_int_distribution<std::size_t> select(0, available.size() - 1);
    return {*available[select(randomEngine)], true};
}

} // namespace terra::systems
