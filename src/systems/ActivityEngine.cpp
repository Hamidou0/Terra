#include "ActivityEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

ActivityEngine::ActivityEngine(const registry::GameDataRegistry& data,
                               const registry::ItemRegistry& items,
                               const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance), cultivation_(data, balance),
      progression_(data, balance), affinities_(data, balance),
      combatStyles_(data, items, balance) {}

bool ActivityEngine::start(core::ActivityState& state, const core::Character& character,
                           core::ActivityKind kind, const std::string& targetId, int totalHours,
                           std::string& error) const {
    if (totalHours <= 0) {
        error = "Choose a positive whole-hour duration.";
        return false;
    }
    switch (kind) {
    case core::ActivityKind::Meditation:
        break;
    case core::ActivityKind::TechniqueTraining: {
        const auto* technique = data_.technique(targetId);
        if (!technique || technique->role != "training") {
            error = "That technique cannot be used for deliberate training.";
            return false;
        }
        if (std::find(character.learnedCombatSkills.begin(), character.learnedCombatSkills.end(),
            targetId) == character.learnedCombatSkills.end()) {
            error = "The character has not learned " + technique->name + ".";
            return false;
        }
        break;
    }
    case core::ActivityKind::AffinityStudy:
        if (!character.affinities.contains(targetId)) {
            error = "The character has no affinity for " + targetId + ".";
            return false;
        }
        break;
    case core::ActivityKind::MaterialStudy:
        if (targetId.empty()) {
            error = "Choose material knowledge to study.";
            return false;
        }
        break;
    case core::ActivityKind::CombatStyleTraining:
        if (!data_.combatStyle(targetId)) {
            error = "Unknown combat style: " + targetId + ".";
            return false;
        }
        break;
    case core::ActivityKind::Activity:
        if (!std::any_of(data_.activities().begin(), data_.activities().end(),
            [&targetId](const auto& activity) { return activity.id == targetId; })) {
            error = "Unknown activity: " + targetId + ".";
            return false;
        }
        break;
    case core::ActivityKind::Wait:
    case core::ActivityKind::Sleep:
        break;
    case core::ActivityKind::None:
        error = "Choose an activity.";
        return false;
    }
    state = core::ActivityState{};
    state.active = true;
    state.kind = kind;
    state.targetId = targetId;
    state.totalHours = totalHours;
    state.completedHours = 0;
    state.lastMessage = "Activity started.";
    return true;
}

ActivityStepResult ActivityEngine::advanceHour(core::Character& character,
                                               core::ActivityState& state,
                                               double ambientQiDensity) {
    ActivityStepResult result;
    if (!state.active || state.completedHours >= state.totalHours) {
        result.message = "No activity is in progress.";
        return result;
    }
    const registry::ActivityDefinition* completedActivity = nullptr;

    switch (state.kind) {
    case core::ActivityKind::Meditation: {
        const auto meditation = cultivation_.meditate(character, character.cultivation, 1.0,
            ambientQiDensity);
        result.success = meditation.success;
        result.message = meditation.message;
        break;
    }
    case core::ActivityKind::TechniqueTraining: {
        const auto training = progression_.trainTechnique(character, state.targetId, 1.0);
        result.success = training.success;
        result.message = training.message;
        break;
    }
    case core::ActivityKind::AffinityStudy: {
        const auto study = affinities_.study(character, state.targetId, 1.0);
        result.success = study.success;
        result.message = study.message;
        break;
    }
    case core::ActivityKind::MaterialStudy:
        result.success = true;
        result.message = "Studied material knowledge for 1 h.";
        break;
    case core::ActivityKind::CombatStyleTraining: {
        const auto* style = data_.combatStyle(state.targetId);
        if (!style) {
            result.message = "That combat style is no longer registered.";
            return result;
        }
        const auto gain = combatStyles_.train(character, state.targetId, 1.0, state.trainingCap);
        if (!gain.success) {
            result.message = gain.message;
            return result;
        }
        result.success = true;
        result.message = gain.message;
        if (!style->trainingXpPerHour.empty()) {
            const auto training = progression_.trainRates(character, style->trainingXpPerHour, 1.0);
            if (training.success && !training.gains.empty())
                result.message += " " + AttributeProgressionEngine::formatGains(training);
        }
        if (!style->elementId.empty() && style->affinityXpPerHour > 0.0) {
            const auto affinity = affinities_.study(character, style->elementId, 1.0);
            if (affinity.success && affinity.valueGained > 0.0)
                result.message += " " + affinity.elementName + " affinity +" +
                    std::to_string(affinity.valueGained) + ".";
        }
        break;
    }
    case core::ActivityKind::Activity: {
        const auto found = std::find_if(data_.activities().begin(), data_.activities().end(),
            [&state](const auto& activity) { return activity.id == state.targetId; });
        if (found == data_.activities().end()) {
            result.message = "That activity is no longer registered.";
            return result;
        }
        completedActivity = &*found;
        const auto training = progression_.trainRates(character, found->attributeXpPerHour, 1.0);
        result.success = true;
        result.message = found->name + " for 1 h";
        if (training.success) result.message += ": " + AttributeProgressionEngine::formatGains(training);
        double toolMultiplier = 1.0;
        if (!found->toolCategory.empty()) {
            const auto slot = character.inventory.equipmentSlots.find(
                "tool_" + found->toolCategory);
            if (slot != character.inventory.equipmentSlots.end()) {
                const auto stack = character.inventory.stackFor(slot->second);
                const auto item = stack ? items_.items().find(stack->itemId) : items_.items().end();
                if (stack && item != items_.items().end() && stack->durability > 0) {
                    toolMultiplier = std::min(1.0 + balance_.activity.toolPayBonusCap,
                        1.0 + item->second.toolPower * balance_.activity.toolPayBonusPerPoint);
                    stack->durability = std::max(0,
                        stack->durability - item->second.toolWearPerHour);
                }
            }
        }
        state.goldAccumulator += found->goldRewardPerHour * toolMultiplier;
        const int payableGold = std::max(0,
            static_cast<int>(std::floor(state.goldAccumulator + 1.0e-9)) -
            state.goldPaidThisRun);
        if (payableGold > 0) {
            character.goldCoins += payableGold;
            state.goldPaidThisRun += payableGold;
            result.message += " Gold +" + std::to_string(payableGold);
        }
        const int stones = static_cast<int>(std::lround(std::max(0.0, found->spiritStoneRewardPerHour)));
        if (stones > 0) {
            character.spiritStones += stones;
            result.message += ". Spirit stones +" + std::to_string(stones);
        }
        if (!found->organizationId.empty()) {
            for (auto& membership : character.society.memberships) {
                if (membership.organizationId != found->organizationId) continue;
                membership.service += found->servicePerHour;
                membership.reputation += found->reputationPerHour;
                membership.contribution += found->contributionPerHour;
                membership.loyalty += found->loyaltyPerHour;
                result.message += " | " + found->organizationId + " service +" +
                    std::to_string(found->servicePerHour);
                break;
            }
        }
        result.message += ".";
        break;
    }
    case core::ActivityKind::Wait:
        result.success = true;
        result.message = "Waited for 1 h.";
        break;
    case core::ActivityKind::Sleep:
        result.success = true;
        result.message = "Slept for 1 h.";
        break;
    case core::ActivityKind::None:
        result.message = "No activity is in progress.";
        return result;
    }

    if (!result.success) return result;
    ++state.completedHours;
    if (state.completedHours >= state.totalHours) {
        state.active = false;
        if (completedActivity && !state.completionPaid) {
            state.completionPaid = true;
            const int remainderGold = std::max(0,
                static_cast<int>(std::lround(state.goldAccumulator)) -
                state.goldPaidThisRun);
            int extraGold = completedActivity->completionGoldReward + remainderGold;
            if (extraGold > 0) {
                character.goldCoins += extraGold;
                state.goldPaidThisRun += extraGold;
                result.message += " Completion gold +" + std::to_string(extraGold) + ".";
            }
            if (completedActivity->completionSpiritStoneReward > 0) {
                character.spiritStones += completedActivity->completionSpiritStoneReward;
                result.message += " Spirit stones +" +
                    std::to_string(completedActivity->completionSpiritStoneReward) + ".";
            }
        }
    }
    state.lastMessage = result.message;
    return result;
}

} // namespace terra::systems
