#include "systems/GatheringResolver.h"
#include "ActivityEngine.h"

#include "BodySpeed.h"
#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace terra::systems {

ActivityEngine::ActivityEngine(const registry::GameDataRegistry& data,
                               const registry::ItemRegistry& items,
                               const config::BalanceConfig& balance,
                               const ItemCatalog* catalog)
    : data_(data), items_(items), balance_(balance), catalog_(catalog),
      cultivation_(data, balance), progression_(data, balance),
      affinities_(data, balance), combatStyles_(data, items, balance) {}

bool ActivityEngine::start(core::ActivityState& state, const core::Character& character,
                           core::ActivityKind kind, const std::string& targetId, int totalHours,
                           std::string& error, bool contractShift) const {
    const registry::ActivityDefinition* selectedActivity = nullptr;
    switch (kind) {
    case core::ActivityKind::Meditation:
        break;
    case core::ActivityKind::TechniqueTraining: {
        const auto resolvedTechnique = progression_.resolveTechnique(character, targetId);
        const auto* technique = resolvedTechnique ? &*resolvedTechnique : nullptr;
        if (!technique) {
            error = "Unknown technique.";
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
    case core::ActivityKind::Activity: {
        const auto found = std::find_if(data_.activities().begin(), data_.activities().end(),
            [&targetId](const auto& activity) { return activity.id == targetId; });
        if (found == data_.activities().end()) {
            error = "Unknown activity: " + targetId + ".";
            return false;
        }
        selectedActivity = &*found;
        break;
    }
    case core::ActivityKind::Gather: {
        const auto separator = targetId.find('|');
        if (separator == std::string::npos) {
            error = "Choose a resource node to gather.";
            return false;
        }
        const auto* location = data_.location(targetId.substr(0, separator));
        const std::string itemId = targetId.substr(separator + 1);
        bool found = false;
        if (location != nullptr) {
            const auto resources = resolveLocationResources(*location);
            found = std::any_of(resources.begin(), resources.end(),
                [&itemId](const registry::ResourceNodeDefinition& entry) {
                    return entry.itemId == itemId;
                });
        }
        if (!found) {
            error = "There is nothing to gather there.";
            return false;
        }
        break;
    }
    case core::ActivityKind::Wait:
    case core::ActivityKind::Sleep:
        break;
    case core::ActivityKind::None:
        error = "Choose an activity.";
        return false;
    }
    const bool workBased = selectedActivity && selectedActivity->isJob() && !contractShift;
    if (!workBased && totalHours <= 0) {
        error = "Choose a positive whole-hour duration.";
        return false;
    }
    state = core::ActivityState{};
    state.active = true;
    state.kind = kind;
    state.targetId = targetId;
    state.completedHours = 0;
    state.lastMessage = "Activity started.";
    if (contractShift) {
        state.contractShift = true;
        state.workBased = false;
        state.totalHours = totalHours;
    } else if (workBased) {
        state.workBased = true;
        state.requiredWork = std::max(1.0, selectedActivity->baseHours);
        const double efficiency = workEfficiency(character, *selectedActivity);
        state.lastWorkEfficiency = efficiency;
        state.totalHours = std::max(1, static_cast<int>(std::ceil(
            state.requiredWork / std::max(1.0e-9, efficiency))));
    } else {
        state.totalHours = totalHours;
    }
    return true;
}

std::vector<registry::ResourceNodeDefinition> ActivityEngine::resolveLocationResources(
        const registry::LocationDefinition& location) const {
    if (catalog_ == nullptr) return location.resources;
    return GatheringResolver::resourcesForLocation(location, data_, *catalog_, &balance_);
}

double ActivityEngine::jobEfficiency(const core::Character& character,
                                     const registry::ActivityDefinition& activity) const {
    std::string attributeId = activity.governingAttribute;
    if (attributeId.empty() && !activity.attributeIds.empty())
        attributeId = activity.attributeIds.front();
    if (attributeId.empty()) return 1.0;
    const double baseline = std::max(0.01, balance_.activity.jobAttributeBaseline);
    double attribute = core::effectiveAttributeValue(character, attributeId);
    // Physical governing attributes read weighted part outputs, not globals.
    if (attributeId == "strength")
        attribute = weightedOutput(character, carryStrengthWeights(), {}).strength;
    else if (attributeId == "dexterity")
        attribute = weightedOutput(character, {},
                                   {{"right_arm", 0.30}, {"left_arm", 0.20},
                                    {"left_leg", 0.25}, {"right_leg", 0.25}})
                        .dexterity;
    return std::clamp(attribute / baseline, balance_.activity.jobEfficiencyMinimum,
        balance_.activity.jobEfficiencyMaximum);
}

double ActivityEngine::workEfficiency(const core::Character& character,
                                      const registry::ActivityDefinition& activity) const {
    double efficiency = jobEfficiency(character, activity);
    if (activity.physical)
        efficiency *= physicalLaborSpeed(character, balance_, data_);
    return std::max(0.0, efficiency);
}

int ActivityEngine::remainingHours(const core::Character& character,
                                   const core::ActivityState& state) const {
    if (!state.active) return 0;
    if (!state.workBased) return std::max(0, state.totalHours - state.completedHours);
    const auto found = std::find_if(data_.activities().begin(), data_.activities().end(),
        [&state](const auto& activity) { return activity.id == state.targetId; });
    if (found == data_.activities().end()) return 0;
    const double remainingWork = std::max(0.0, state.requiredWork - state.completedWork);
    if (remainingWork <= 0.0) return 0;
    const double efficiency = workEfficiency(character, *found);
    return std::max(1, static_cast<int>(std::ceil(
        remainingWork / std::max(1.0e-9, efficiency))));
}

ActivityStepResult ActivityEngine::advanceHour(core::Character& character,
                                               core::ActivityState& state,
                                               double ambientQiDensity,
                                               double elementalFactor) {
    ActivityStepResult result;
    const bool finished = !state.active ||
        (state.workBased ? state.completedWork >= state.requiredWork
                         : state.completedHours >= state.totalHours);
    if (finished) {
        result.message = "No activity is in progress.";
        return result;
    }
    const registry::ActivityDefinition* completedActivity = nullptr;

    switch (state.kind) {
    case core::ActivityKind::Meditation: {
        const auto meditation = cultivation_.meditate(character, character.cultivation, 1.0,
            ambientQiDensity, elementalFactor);
        result.success = meditation.success;
        result.message = meditation.message;
        break;
    }
    case core::ActivityKind::TechniqueTraining: {
        const auto training = progression_.trainTechnique(character, state.targetId, 1.0,
            std::clamp(state.trainingXpMultiplier, 0.0, 5.0));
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
        const double practiceHours =
            std::clamp(state.trainingXpMultiplier, 0.0, 5.0);
        const auto gain = combatStyles_.train(character, state.targetId, practiceHours,
            state.trainingCap);
        if (!gain.success) {
            result.message = gain.message;
            return result;
        }
        result.success = true;
        result.message = gain.message;
        if (!style->trainingXpPerHour.empty()) {
            const auto training = progression_.trainRates(character,
                style->trainingXpPerHour, practiceHours);
            if (training.success && !training.gains.empty())
                result.message += " " + AttributeProgressionEngine::formatGains(training);
        }
        if (!style->elementId.empty() && style->affinityXpPerHour > 0.0) {
            const auto affinity = affinities_.study(character, style->elementId,
                practiceHours);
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
        double workHours = 1.0;
        if (state.workBased) {
            const double efficiency = workEfficiency(character, *found);
            state.lastWorkEfficiency = efficiency;
            const double remainingWork = std::max(0.0,
                state.requiredWork - state.completedWork);
            workHours = std::min(efficiency, remainingWork);
            state.completedWork += workHours;
        }
        const auto training = progression_.trainRates(character, found->attributeXpPerHour,
            std::max(0.0, workHours * std::clamp(state.trainingXpMultiplier, 0.0, 5.0)),
            found->bodyXpShares);
        result.success = true;
        result.message = found->name + " for 1 h";
        if (training.success) result.message += ": " + AttributeProgressionEngine::formatGains(training);
        double toolMultiplier = 1.0;
        if (workHours > 0.0 && !found->toolCategory.empty()) {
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
        const double payMultiplier = std::clamp(state.payMultiplier, 0.05, 5.0);
        state.goldAccumulator += found->goldRewardPerHour * workHours * toolMultiplier *
            payMultiplier;
        const int payableGold = std::max(0,
            static_cast<int>(std::floor(state.goldAccumulator + 1.0e-9)) -
            state.goldPaidThisRun);
        if (payableGold > 0) {
            core::credit(character, {payableGold, core::Currency::Gold});
            state.goldPaidThisRun += payableGold;
            result.message += " Gold +" + std::to_string(payableGold);
        }
        state.spiritStoneAccumulator += found->spiritStoneRewardPerHour * workHours *
            payMultiplier;
        const int payableStones = std::max(0,
            static_cast<int>(std::floor(state.spiritStoneAccumulator + 1.0e-9)) -
            state.spiritStonesPaidThisRun);
        if (payableStones > 0) {
            character.spiritStones += payableStones;
            state.spiritStonesPaidThisRun += payableStones;
            result.message += ". Spirit stones +" + std::to_string(payableStones);
        }
        if (!found->organizationId.empty()) {
            for (auto& membership : character.society.memberships) {
                if (membership.organizationId != found->organizationId) continue;
                membership.service += found->servicePerHour * workHours;
                membership.reputation += found->reputationPerHour * workHours;
                membership.contribution += found->contributionPerHour * workHours;
                membership.loyalty += found->loyaltyPerHour * workHours;
                result.message += " | " + found->organizationId + " service +" +
                    std::to_string(found->servicePerHour);
                break;
            }
        }
        result.message += ".";
        break;
    }
    case core::ActivityKind::Gather: {
        result.success = true;
        const auto separator = state.targetId.find('|');
        const auto* location = separator == std::string::npos ? nullptr
            : data_.location(state.targetId.substr(0, separator));
        const std::string itemId = separator == std::string::npos
            ? std::string{} : state.targetId.substr(separator + 1);
        registry::ResourceNodeDefinition resource;
        bool foundResource = false;
        if (location != nullptr) {
            const auto resources = resolveLocationResources(*location);
            for (const auto& entry : resources) {
                if (entry.itemId != itemId) continue;
                resource = entry;
                foundResource = true;
            }
        }
        const auto itemIt = items_.items().find(itemId);
        if (!location || !foundResource || itemIt == items_.items().end()) {
            result.message = "There is nothing to gather there.";
            break;
        }
        result = gatherHour(character, state, itemId, resource,
                            ambientQiDensity, elementalFactor);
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
    const bool activityComplete = state.workBased
        ? state.completedWork + 1.0e-9 >= state.requiredWork
        : state.completedHours >= state.totalHours;
    if (activityComplete) {
        state.active = false;
        if (state.workBased) state.totalHours = state.completedHours;
        if (completedActivity && !state.completionPaid) {
            state.completionPaid = true;
            const int remainderGold = std::max(0,
                static_cast<int>(std::lround(state.goldAccumulator)) -
                state.goldPaidThisRun);
            int extraGold = completedActivity->completionGoldReward + remainderGold;
            if (extraGold > 0) {
                core::credit(character, {extraGold, core::Currency::Gold});
                state.goldPaidThisRun += extraGold;
                result.message += " Completion gold +" + std::to_string(extraGold) + ".";
            }
            const int remainderStones = std::max(0,
                static_cast<int>(std::floor(state.spiritStoneAccumulator + 1.0e-9)) -
                state.spiritStonesPaidThisRun);
            if (remainderStones > 0) {
                character.spiritStones += remainderStones;
                state.spiritStonesPaidThisRun += remainderStones;
            }
            if (completedActivity->completionSpiritStoneReward > 0) {
                character.spiritStones += completedActivity->completionSpiritStoneReward;
                result.message += " Spirit stones +" +
                    std::to_string(completedActivity->completionSpiritStoneReward) + ".";
            }
        }
    } else if (state.workBased) {
        const double remainingWork = std::max(0.0, state.requiredWork - state.completedWork);
        const double efficiency = std::max(balance_.activity.jobEfficiencyMinimum,
            state.lastWorkEfficiency);
        state.totalHours = state.completedHours + std::max(1,
            static_cast<int>(std::ceil(remainingWork / efficiency)));
    }
    state.lastMessage = result.message;
    return result;
}

ActivityStepResult ActivityEngine::gatherHour(
        core::Character& character, core::ActivityState& state,
        const std::string& itemId, const registry::ResourceNodeDefinition& resource,
        double ambientQiDensity, double elementalFactor) {
    (void)elementalFactor;
    ActivityStepResult result;
    result.success = true;
    const auto itemIt = items_.items().find(itemId);
    if (itemIt == items_.items().end()) {
        result.success = false;
        result.message = "There is nothing to gather there.";
        return result;
    }
    int materialTier = itemIt->second.tier;
    if (const auto* material = data_.crafting().material(itemId))
        materialTier = material->tier;
    const int tierCap = ambientQiDensity >= balance_.town.gatherTier4Ambient ? 4 :
        ambientQiDensity >= balance_.town.gatherTier1Ambient ? 1 : 0;
    if (materialTier > tierCap) {
        result.success = false;
        result.message = "The Qi here is too thin for " + itemIt->second.name + ".";
        return result;
    }
    const double attributeValue =
        core::effectiveAttributeValue(character, resource.attribute);
    const double efficiency = std::clamp(
        attributeValue / std::max(0.01, balance_.activity.jobAttributeBaseline),
        balance_.activity.jobEfficiencyMinimum, balance_.activity.jobEfficiencyMaximum);
    double toolMultiplier = 1.0;
    bool hasGatherTool = false;
    if (!resource.toolCategory.empty()) {
        const auto slot = character.inventory.equipmentSlots.find(
            "tool_" + resource.toolCategory);
        if (slot != character.inventory.equipmentSlots.end()) {
            const auto stack = character.inventory.stackFor(slot->second);
            const auto tool = stack ? items_.items().find(stack->itemId) : items_.items().end();
            if (stack && tool != items_.items().end() && stack->durability > 0) {
                hasGatherTool = true;
                toolMultiplier = std::min(1.0 + balance_.activity.toolPayBonusCap,
                    1.0 + tool->second.toolPower * balance_.activity.toolPayBonusPerPoint);
                stack->durability = std::max(0,
                    stack->durability - tool->second.toolWearPerHour);
            }
        }
    }
    if (resource.toolCategory == "fishing" && !hasGatherTool) toolMultiplier *= 0.4;
    const double hiveFactor = resource.hive ? std::max(1, state.hiveLevel) : 1.0;
    // Realm speed multiplies the haul, not the clock: the hour always passes,
    // so a task that would finish in a minute instead yields the equivalent
    // of an hour at that realm.
    const double realmSpeed = realmSpeedMultiplier(character, data_);
    state.gatherAccumulator += resource.abundance * efficiency * toolMultiplier *
        std::max(0.0, state.gatherDepletionFactor) * hiveFactor *
        std::max(0.0, state.gatherYieldMultiplier) * realmSpeed;
    constexpr int kMaximumGatherYield = 1'000'000'000;
    const double rawWhole = std::floor(state.gatherAccumulator + 1.0e-9);
    const int whole = static_cast<int>(std::min(rawWhole,
        static_cast<double>(kMaximumGatherYield)));
    state.gatherAccumulator = std::max(0.0, state.gatherAccumulator - whole);
    if (whole > 0) {
        result.gathered.push_back({itemId, whole});
        result.message = "Gathered " + std::to_string(whole) + "x " +
            itemIt->second.name + "; the haul awaits in your loot pile.";
    } else {
        result.message = "Gathered for 1 h (no whole yield yet).";
    }
    if (resource.danger > 0.0 &&
        std::bernoulli_distribution(std::min(1.0, resource.danger * 0.02))(rngRef())) {
        core::Injury injury;
        injury.id = "gathering_injury";
        injury.type = "gathering_injury";
        injury.anatomyNode = "torso";
        injury.severity = core::InjurySeverity::Minor;
        injury.healingHoursRemaining = balance_.injury.minorHealingHours;
        injury.totalHealingHours = balance_.injury.minorHealingHours;
        injury.description = "Hurt while gathering " + itemIt->second.name + ".";
        character.injuries.push_back(std::move(injury));
        result.message += " You are hurt!";
    }
    return result;
}

} // namespace terra::systems
