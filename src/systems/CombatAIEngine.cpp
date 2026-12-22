#include "CombatAIEngine.h"

#include "core/Rng.h"

#include <algorithm>
#include <random>

namespace terra::systems {
namespace {
double outputScore(const terra::core::CombatSkill& skill) {
    return skill.physicalDamage + skill.soulDamage * 1.2 +
        skill.physicalDefense * 0.9 + skill.soulDefense * 1.1 +
        (skill.physicalParry + skill.soulParry +
         skill.physicalEvade + skill.soulEvade) * 1.0 + skill.speed * 2.0;
}
}

terra::core::CombatAIChoice CombatAIEngine::chooseAction(
        const std::vector<terra::core::CombatSkill>& skills,
        terra::core::CombatAITier tier, double currentQi, double currentStamina,
        const terra::core::CombatSkill* opponentLastSkill) {
    std::vector<const terra::core::CombatSkill*> available;
    for (const auto& skill : skills) {
        // Parry/Evade techniques are reaction-only and must never be chosen as
        // guard techniques or Quick Defense payloads by the guard AI.
        if (skill.defenseKind == "parry" || skill.defenseKind == "evade") continue;
        if (skill.qiCost <= currentQi && skill.staminaCost <= currentStamina &&
            skill.anatomyUsable)
            available.push_back(&skill);
    }
    if (available.empty()) return {};

    if (tier == terra::core::CombatAITier::Novice) {
        static core::SeededRng randomEngine{0xBADA55ull};
        std::uniform_int_distribution<std::size_t> select(0, available.size() - 1);
        return {*available[select(randomEngine)], true};
    }

    const bool lowResources = currentQi < 15.0 || currentStamina < 30.0;
    const terra::core::CombatSkill* best = available.front();
    double bestScore = -1.0e9;
    for (const auto* skill : available) {
        double score = 0.0;
        if (tier == terra::core::CombatAITier::Trained) {
            score = outputScore(*skill) - skill->qiCost * 0.15 - skill->staminaCost * 0.06;
        } else if (tier == terra::core::CombatAITier::Tactical) {
            const double defenseWeight = lowResources ? 2.0 : 0.7;
            score = skill->physicalDamage + skill->soulDamage + skill->speed * 2.0 +
                (skill->physicalDefense + skill->soulDefense) * defenseWeight -
                skill->qiCost * 0.25 - skill->staminaCost * 0.15;
            if (lowResources && skill->defensive) score += 12.0;
        } else {
            const double resources = std::max(1.0, skill->qiCost + skill->staminaCost * 0.5);
            score = outputScore(*skill) / resources + skill->speed;
            if (lowResources && skill->defensive) score += 18.0;
            if (lowResources && (skill->qiCost > currentQi * 0.45 ||
                skill->staminaCost > currentStamina * 0.45)) score -= 10.0;
        }
        // Predictive-lite (Phase J): Tactical/Genius read the opponent's
        // last technique and weight reactions/interrupts accordingly.
        if (opponentLastSkill != nullptr &&
            tier != terra::core::CombatAITier::Novice &&
            tier != terra::core::CombatAITier::Trained) {
            const double readBonus = tier == terra::core::CombatAITier::Genius ? 10.0 : 6.0;
            if (!opponentLastSkill->defensive && skill->defensive) score += readBonus;
            if (!opponentLastSkill->elementId.empty() &&
                skill->elementId != opponentLastSkill->elementId)
                score += skill->speed * 0.5;
        }
        if (score > bestScore) {
            bestScore = score;
            best = skill;
        }
    }
    return {*best, true};
}

const terra::core::CombatSkill* CombatAIEngine::bestReactionSkill(
        const std::vector<terra::core::CombatSkill>& skills,
        const std::string& defenseKind, const terra::core::Combatant* defender) {
    const terra::core::CombatSkill* best = nullptr;
    double bestRating = 0.0;
    for (const auto& skill : skills) {
        if (!skill.anatomyUsable || skill.defenseKind != defenseKind) continue;
        const bool parry = defenseKind == "parry";
        const double rating = parry
            ? std::max(skill.physicalParry, skill.soulParry)
            : std::max(skill.physicalEvade, skill.soulEvade);
        if (rating <= 0.0) continue;
        if (defender != nullptr) {
            if (defender->sharedCurrentQi &&
                *defender->sharedCurrentQi < skill.qiCost) continue;
            if (defender->physicalStamina < skill.staminaCost) continue;
        }
        if (best == nullptr || rating > bestRating) {
            bestRating = rating;
            best = &skill;
        }
    }
    return best;
}

} // namespace terra::systems
