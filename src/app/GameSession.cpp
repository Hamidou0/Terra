#include "GameSession.h"

#include "systems/NpcSimulationEngine.h"
#include "systems/SaveManager.h"

#include <algorithm>
#include <cmath>
#include <exception>
#include <random>

namespace terra::app {
namespace {
std::mt19937& activityRng() {
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

std::string defaultSavePath() {
#ifdef TERRA_SAVE_DIR
    return std::string(TERRA_SAVE_DIR) + "/slot1.json";
#else
    return "saves/slot1.json";
#endif
}
}

GameSession::GameSession(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                         const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance),
      cultivation_(data, balance), combat_(balance), derived_(data, balance),
      progression_(data, balance), techniqueProgression_(data, balance),
      affinityProgression_(data, balance), activityEngine_(data, balance),
      equipmentEngine_(data, items, balance), injuryEngine_(data, balance),
      needsEngine_(balance), perceptionEngine_(data, balance),
      townEngine_(data, items, balance),
      savePath_(defaultSavePath()) {}

void GameSession::resetForNewGame() {
    state_ = core::GameState{};
    events_.clear();
    status_.clear();
    activityInterruptRequested_ = false;
    activityInterruptReason_.clear();
    progression_.beginCombatEncounter();
}

void GameSession::beginNewGame(core::Character character, const std::string& worldTemplateId,
                               bool masterMode) {
    state_ = core::GameState{};
    events_.clear();
    progression_.beginCombatEncounter();
    state_.hasCharacter = true;
    state_.masterMode = masterMode;
    state_.worldTemplateId = worldTemplateId;
    state_.character = std::move(character);
    for (auto& method : state_.character.cultivation.methods) {
        if (method.talentMultiplier <= 0.0) {
            const auto* definition = data_.method(method.id);
            method.talentMultiplier = systems::methodTalentFallback(
                balance_, definition ? definition->grade : "C");
        }
    }
    if (state_.character.cultivation.lastBreakthroughQiCost <= 0.0)
        state_.character.cultivation.lastBreakthroughQiCost = balance_.cultivation.startingBreakthroughQiCost;
    state_.character.cultivation.qiRecoveryPerDay =
        cultivation_.calculateQiRecoveryPerDay(state_.character);
    ensureTownContent();
    updateNpcLocations();
    recordEvent(core::DomainEventType::CharacterCreated,
        state_.character.name + " begins a new journey as a " + state_.character.subraceName + ".");
}

void GameSession::recordEvent(core::DomainEventType type, const std::string& message) {
    events_.push_back({state_.world.day, type, message});
    if (events_.size() > 200) events_.erase(events_.begin(), events_.begin() + 50);
}

core::CommandResult GameSession::execute(const core::Command& command) {
    core::CommandResult result;
    if (!state_.hasCharacter && command.type != core::CommandType::Load &&
        command.type != core::CommandType::Save) {
        result.message = "No character is loaded.";
        return result;
    }
    switch (command.type) {
        case core::CommandType::Meditate: {
            const auto meditation = cultivation_.meditate(character(), character().cultivation,
                command.amount, 1.0);
            result.success = meditation.success;
            result.message = meditation.message;
            if (meditation.success) {
                advanceHours(command.amount);
                recordEvent(core::DomainEventType::Meditation,
                    "Meditated for " + std::to_string(command.amount) + " hours; Qi +" +
                    std::to_string(meditation.qiGained) + ", max Qi +" +
                    std::to_string(meditation.maximumQiGained) + ".");
            }
            return result;
        }
        case core::CommandType::AttemptBreakthrough: {
            const auto breakthrough = cultivation_.attemptBreakthrough(character(), character().cultivation);
            result.success = breakthrough.success;
            result.message = breakthrough.message;
            if (breakthrough.success)
                recordEvent(core::DomainEventType::Breakthrough, breakthrough.message);
            return result;
        }
        case core::CommandType::SwitchMethod: {
            result.success = cultivation_.switchActiveMethod(character(), command.targetId);
            result.message = result.success ? "Active cultivation method changed."
                                            : "That method is not in the character's grimoire.";
            if (result.success)
                recordEvent(core::DomainEventType::MethodChanged, command.targetId.empty()
                    ? "Stopped active cultivation." : "Began cultivating " + command.targetId + ".");
            return result;
        }
        case core::CommandType::AdvanceDay: {
            advanceHours(24.0);
            result.success = true;
            result.message = "One day passes; the world continues moving.";
            return result;
        }
        case core::CommandType::StudyManual: {
            const auto item = items_.items().find(command.targetId);
            if (item == items_.items().end() || item->second.grantedSkillId.empty()) {
                result.message = "That item is not a readable manual.";
                return result;
            }
            const bool owned = std::any_of(character().inventory.stacks.begin(), character().inventory.stacks.end(),
                [&command](const auto& stack) { return stack.itemId == command.targetId && stack.quantity > 0; });
            if (!owned) {
                result.message = "The manual is not in the character's inventory.";
                return result;
            }
            const auto& skillId = item->second.grantedSkillId;
            if (std::find(character().learnedCombatSkills.begin(), character().learnedCombatSkills.end(), skillId) !=
                character().learnedCombatSkills.end()) {
                result.message = "That technique is already learned.";
                return result;
            }
            character().learnedCombatSkills.push_back(skillId);
            if (const auto* technique = data_.technique(skillId)) {
                core::TechniqueMasteryState mastery;
                mastery.techniqueId = skillId;
                mastery.rank = std::max(1, technique->rank);
                character().techniqueMastery.emplace(skillId, std::move(mastery));
            }
            result.success = true;
            result.message = "Studied " + item->second.name + " and learned " + skillId + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::AddItem: {
            const auto item = items_.items().find(command.targetId);
            const int quantity = std::max(1, static_cast<int>(command.amount));
            if (item == items_.items().end() || !character().inventory.add(item->second, quantity)) {
                result.message = "The item could not be added to the pack.";
                return result;
            }
            result.success = true;
            result.message = "Added " + item->second.name + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::RemoveItem: {
            const auto item = items_.items().find(command.targetId);
            const int quantity = std::max(1, static_cast<int>(command.amount));
            if (item == items_.items().end() ||
                !character().inventory.remove(command.targetId, quantity, item->second.weight)) {
                result.message = "The item could not be removed.";
                return result;
            }
            result.success = true;
            result.message = "Removed " + item->second.name + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::UseBreakthroughItem: {
            const auto item = items_.items().find(command.targetId);
            if (item == items_.items().end() || item->second.breakthroughDifficultyReduction <= 0.0) {
                result.message = "That item does not aid breakthroughs.";
                return result;
            }
            if (!character().inventory.remove(command.targetId, 1, item->second.weight)) {
                result.message = "The item is not in the character's inventory.";
                return result;
            }
            character().cultivation.pendingBreakthroughReduction =
                std::min(balance_.cultivation.maximumPendingBreakthroughReduction,
                    character().cultivation.pendingBreakthroughReduction +
                        item->second.breakthroughDifficultyReduction);
            result.success = true;
            result.message = "Used " + item->second.name + "; the next breakthrough is " +
                std::to_string(item->second.breakthroughDifficultyReduction) + " difficulty easier.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::TrainTechnique: {
            const auto* technique = data_.technique(command.targetId);
            if (!technique || technique->role != "training") {
                result.message = "That technique cannot be used for deliberate training.";
                return result;
            }
            if (std::find(character().learnedCombatSkills.begin(), character().learnedCombatSkills.end(),
                command.targetId) == character().learnedCombatSkills.end()) {
                result.message = "The character has not learned " + technique->name + ".";
                return result;
            }
            const double hours = command.amount;
            if (!std::isfinite(hours) || hours <= 0.0 || hours != std::floor(hours)) {
                result.message = "Choose a positive whole-hour training duration.";
                return result;
            }
            const auto training = progression_.trainTechnique(character(), command.targetId, hours);
            result.success = training.success;
            result.message = training.message;
            if (training.success) {
                advanceHours(hours);
                recordEvent(core::DomainEventType::Training, training.message);
            }
            return result;
        }
        case core::CommandType::StudyAffinity: {
            const auto* element = data_.element(command.targetId);
            if (!element) {
                result.message = "That element is not registered.";
                return result;
            }
            const double hours = command.amount;
            if (!std::isfinite(hours) || hours <= 0.0 || hours != std::floor(hours)) {
                result.message = "Choose a positive whole-hour study duration.";
                return result;
            }
            const auto study = affinityProgression_.study(character(), command.targetId, hours);
            result.success = study.success;
            result.message = study.message;
            if (study.success) {
                advanceHours(hours);
                recordEvent(core::DomainEventType::AffinityStudy, study.message);
            }
            return result;
        }
        case core::CommandType::BeginActivity: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before starting another.";
                return result;
            }
            const int hours = static_cast<int>(std::floor(command.amount));
            std::string activityError;
            if (!activityEngine_.start(state_.activity, character(), command.activityKind,
                command.targetId, hours, activityError)) {
                result.message = activityError;
                return result;
            }
            result.success = true;
            result.message = "Began " + std::string(core::activityKindId(command.activityKind)) +
                " for " + std::to_string(hours) + " hours.";
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::AdvanceActivity: {
            if (!state_.activity.active) {
                result.message = "No activity is in progress.";
                return result;
            }
            int requested = static_cast<int>(std::floor(command.amount));
            if (requested <= 0) requested = state_.activity.totalHours - state_.activity.completedHours;
            const int remaining = std::max(0,
                state_.activity.totalHours - state_.activity.completedHours);
            const int toAdvance = std::min(requested, remaining);
            int advanced = 0;
            std::string lastMessage = state_.activity.lastMessage;
            bool interrupted = false;
            std::string interruptionReason;
            const double interruptionChance = std::clamp(
                balance_.activity.interruptionChancePerHour, 0.0, 1.0);
            for (int hour = 0; hour < toAdvance; ++hour) {
                if (activityInterruptRequested_) {
                    interrupted = true;
                    interruptionReason = activityInterruptReason_;
                    activityInterruptRequested_ = false;
                    activityInterruptReason_.clear();
                    break;
                }
                if (interruptionChance > 0.0 &&
                    std::bernoulli_distribution(interruptionChance)(activityRng())) {
                    interrupted = true;
                    interruptionReason = "A world event interrupts the activity.";
                    break;
                }
                const auto step = activityEngine_.advanceHour(character(), state_.activity, 1.0);
                if (!step.success) {
                    result.message = "Activity stopped: " + step.message;
                    state_.activity.active = false;
                    return result;
                }
                lastMessage = step.message;
                ++advanced;
                advanceHours(1.0);
                if (!state_.activity.active) break;
            }
            result.success = true;
            if (interrupted) {
                state_.activity.active = false;
                result.message = "Interrupted after " + std::to_string(state_.activity.completedHours) +
                    " of " + std::to_string(state_.activity.totalHours) + " hours: " +
                    interruptionReason + " Earned gains are kept. Last: " + lastMessage;
            } else if (!state_.activity.active) {
                result.message = "Completed " + std::to_string(state_.activity.completedHours) +
                    " of " + std::to_string(state_.activity.totalHours) + " hours. Last: " + lastMessage;
            } else {
                result.message = "Advanced " + std::to_string(advanced) + " h; " +
                    std::to_string(state_.activity.completedHours) + "/" +
                    std::to_string(state_.activity.totalHours) + " complete. Last: " + lastMessage;
            }
            state_.activity.lastMessage = result.message;
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::StopActivity: {
            if (!state_.activity.active) {
                result.message = "No activity is in progress.";
                return result;
            }
            const int completed = state_.activity.completedHours;
            const int total = state_.activity.totalHours;
            const auto kind = state_.activity.kind;
            state_.activity = core::ActivityState{};
            result.success = true;
            result.message = "Stopped " + std::string(core::activityKindId(kind)) + " after " +
                std::to_string(completed) + " of " + std::to_string(total) +
                " hours; earned gains are kept.";
            recordEvent(core::DomainEventType::Training, result.message);
            return result;
        }
        case core::CommandType::TreatInjury: {
            const auto item = items_.items().find("healing_pill");
            if (item == items_.items().end()) {
                result.message = "No healing medicine is available.";
                return result;
            }
            if (!character().inventory.remove("healing_pill", 1, item->second.weight)) {
                result.message = "A Minor Healing Pill is required to treat that injury.";
                return result;
            }
            if (!injuryEngine_.treat(character(), command.targetId)) {
                character().inventory.add(item->second, 1);
                result.message = "That injury could not be treated.";
                return result;
            }
            result.success = true;
            result.message = "Treated the injury; remaining recovery time was reduced.";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::Eat: {
            const auto item = items_.items().find(command.targetId);
            if (item == items_.items().end() || item->second.hungerReduction <= 0.0) {
                result.message = "That item is not food.";
                return result;
            }
            if (!character().inventory.remove(command.targetId, 1, item->second.weight)) {
                result.message = "That food is not in the inventory.";
                return result;
            }
            needsEngine_.eat(character(), item->second.hungerReduction);
            result.success = true;
            result.message = "Ate " + item->second.name + "; hunger reduced by " +
                std::to_string(item->second.hungerReduction) + ".";
            recordEvent(core::DomainEventType::Item, result.message);
            return result;
        }
        case core::CommandType::BuyItem: {
            std::string message;
            result.success = townEngine_.buy(state_, command.locationId, command.buildingId,
                command.targetId, message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Item, message);
            return result;
        }
        case core::CommandType::SellItem: {
            std::string message;
            const int quantity = std::max(1, static_cast<int>(command.amount));
            result.success = townEngine_.sell(character(), command.targetId, quantity, message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Item, message);
            return result;
        }
        case core::CommandType::TavernMeal: {
            std::string message;
            result.success = townEngine_.buyMeal(state_, command.locationId, command.buildingId,
                message);
            result.message = message;
            if (result.success) recordEvent(core::DomainEventType::Food, message);
            return result;
        }
        case core::CommandType::TavernLodge: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before renting a room.";
                return result;
            }
            std::string message;
            const int hours = command.amount > 0.0 ? static_cast<int>(command.amount) : 8;
            if (!townEngine_.buyLodging(state_, command.locationId, command.buildingId, hours, message)) {
                result.message = message;
                return result;
            }
            std::string activityError;
            if (!activityEngine_.start(state_.activity, character(), core::ActivityKind::Sleep,
                std::string{}, hours, activityError)) {
                result.message = message + " " + activityError;
                return result;
            }
            result.success = true;
            result.message = message + " Sleep activity started.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::TravelToTown: {
            if (state_.activity.active) {
                result.message = "Stop the current activity before traveling.";
                return result;
            }
            if (!townEngine_.town(command.locationId)) {
                result.message = "Unknown destination town.";
                return result;
            }
            if (state_.currentTownId == command.locationId) {
                result.message = "You are already in that town.";
                return result;
            }
            state_.currentTownId = command.locationId;
            advanceHours(4.0);
            updateNpcLocations();
            const auto* town = townEngine_.town(state_.currentTownId);
            result.success = true;
            result.message = "Traveled to " + (town ? town->name : state_.currentTownId) +
                " in 4 hours.";
            recordEvent(core::DomainEventType::World, result.message);
            return result;
        }
        case core::CommandType::MasterAdjustQi: {
            if (!state_.masterMode) {
                result.message = "Qi adjustment is only available in Master Mode.";
                return result;
            }
            if (!std::isfinite(command.amount) || command.amount <= 0.0) {
                result.message = "Enter a positive Qi amount to add.";
                return result;
            }
            auto& cultivation = character().cultivation;
            cultivation.currentQi += command.amount;
            cultivation.maximumQi += command.amount;
            result.success = true;
            result.message = "Master Mode: added " + std::to_string(command.amount) +
                " Qi to both current and maximum Qi.";
            recordEvent(core::DomainEventType::Custom, result.message);
            return result;
        }
        case core::CommandType::Save:
            if (save(result.message)) { result.success = true; return result; }
            return result;
        case core::CommandType::Load:
            if (load(result.message)) { result.success = true; return result; }
            return result;
    }
    result.message = "Unknown command.";
    return result;
}

core::CombatSkill GameSession::combatSkill(const core::Character& character,
                                           const registry::TechniqueDefinition& technique) const {
    return equipmentEngine_.applyWeapon(character,
        techniqueProgression_.combatSkill(character, technique));
}

void GameSession::interruptActivity(const std::string& reason) {
    activityInterruptRequested_ = true;
    activityInterruptReason_ = reason;
}

void GameSession::advanceHours(double hours) {
    if (!std::isfinite(hours) || hours <= 0.0) return;
    const int healedInjuries = injuryEngine_.advanceHours(character(), hours);
    if (healedInjuries > 0)
        recordEvent(core::DomainEventType::World,
            std::to_string(healedInjuries) + " injur" +
            (healedInjuries == 1 ? "y" : "ies") + " finished healing.");
    if (character().needs.limitingFatigue() <= 0.0 &&
        state_.activity.kind != core::ActivityKind::Sleep) {
        std::string error;
        state_.activity = core::ActivityState{};
        if (activityEngine_.start(state_.activity, character(), core::ActivityKind::Sleep,
            std::string{}, static_cast<int>(std::lround(balance_.needs.forcedSleepHours)), error)) {
            recordEvent(core::DomainEventType::World,
                "Exhaustion overwhelms the body; the character collapses into forced sleep.");
        }
    }
    needsEngine_.advanceHours(character(), hours, state_.activity.kind);
    auto& playerNeeds = character().needs;
    if (playerNeeds.hunger >= 100.0 && character().cultivation.maximumQi > 1.0) {
        const double loss = character().cultivation.maximumQi *
            balance_.needs.starvationMaxQiLossPerDay * (hours / 24.0);
        character().cultivation.maximumQi = std::max(1.0,
            character().cultivation.maximumQi - loss);
        character().cultivation.currentQi = std::min(character().cultivation.currentQi,
            character().cultivation.maximumQi);
        if (lastStarvationEventDay_ != state_.world.day) {
            lastStarvationEventDay_ = static_cast<int>(state_.world.day);
            recordEvent(core::DomainEventType::World,
                "Starvation erodes the Dantian; maximum Qi is falling.");
        }
    }

    const double projectedHourValue = std::fmod(state_.hoursIntoDay + hours, 24.0);
    const int projectedHour = static_cast<int>(std::floor(projectedHourValue));
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        const bool working = npc.workStartHour <= npc.workEndHour
            ? projectedHour >= npc.workStartHour && projectedHour < npc.workEndHour
            : projectedHour >= npc.workStartHour || projectedHour < npc.workEndHour;
        const core::ActivityKind kind = working ? core::ActivityKind::Activity :
            (projectedHour < 6 || projectedHour >= 22 ? core::ActivityKind::Sleep
                                                       : core::ActivityKind::Wait);
        needsEngine_.advanceHours(npc.character, hours, kind);
    }
    state_.hoursIntoDay += hours;
    while (state_.hoursIntoDay >= 24.0) {
        state_.hoursIntoDay -= 24.0;
        advanceDay();
    }
    updateNpcLocations();
}

void GameSession::updateNpcLocations() {
    const int hour = static_cast<int>(std::floor(std::fmod(state_.hoursIntoDay, 24.0)));
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive) continue;
        const bool working = npc.workStartHour <= npc.workEndHour
            ? hour >= npc.workStartHour && hour < npc.workEndHour
            : hour >= npc.workStartHour || hour < npc.workEndHour;
        npc.currentLocationId = working ? npc.workplaceId : npc.homeId;
    }
}

void GameSession::ensureTownContent() {
    if (!state_.hasCharacter) return;
    townEngine_.ensureStock(state_);
    if (data_.towns().empty() || data_.races().empty() || data_.backgrounds().empty()) return;

    const registry::RaceDefinition* race = &data_.races().front();
    for (const auto& candidate : data_.races()) {
        if (candidate.id == "human") { race = &candidate; break; }
    }
    if (race->subraces.empty()) return;
    const registry::SubraceDefinition* subrace = &race->subraces.front();
    for (const auto& candidate : race->subraces) {
        if (candidate.id == "common_human") { subrace = &candidate; break; }
    }
    const std::string backgroundId = data_.backgrounds().front().id;
    auto characterGenerator = generator();
    for (const auto& town : data_.towns()) {
        for (const auto& definition : town.npcs) {
            const bool exists = std::any_of(state_.world.npcs.begin(), state_.world.npcs.end(),
                [&definition](const auto& npc) { return npc.persistentId == definition.id; });
            if (exists) continue;
            core::Npc npc;
            try {
                npc.character = characterGenerator.generate(race->id, subrace->id, backgroundId, 0);
            } catch (const std::exception&) {
                npc.character.name = definition.name;
            }
            npc.character.name = definition.name;
            npc.persistentId = definition.id;
            npc.settlementId = town.id;
            npc.occupation = definition.occupation;
            npc.workplaceId = definition.buildingId;
            npc.homeId = definition.homeId;
            npc.dialogue = definition.dialogue;
            npc.workStartHour = definition.workStartHour;
            npc.workEndHour = definition.workEndHour;
            npc.currentLocationId = definition.buildingId.empty() ? definition.homeId
                                                                  : definition.buildingId;
            npc.detailedSimulation = false;
            npc.lifeStage = npc.character.age < 16 ? "youth" :
                npc.character.age < 60 ? "adult" : "elder";
            state_.world.npcs.push_back(std::move(npc));
        }
    }
}

void GameSession::advanceDay() {
    systems::NpcSimulationEngine::advanceDay(state_.world);
    if (townEngine_.restockIfDue(state_))
        recordEvent(core::DomainEventType::World, "Town merchants restocked their shelves.");
    auto& player = character();
    ++player.elapsedDaysInYear;
    if (player.elapsedDaysInYear >= 365) {
        player.elapsedDaysInYear = 0;
        ++player.age;
    }
    player.lifeStage = player.age < 6 ? "child" : player.age < 16 ? "youth"
        : player.age < 60 ? "adult" : "elder";
    const double recovered = cultivation_.restoreQi(player, 24.0, false);
    if (recovered > 0.0) {
        recordEvent(core::DomainEventType::World,
            "A day passes. Passive Qi recovery: +" + std::to_string(recovered) + ".");
    } else {
        recordEvent(core::DomainEventType::World, "A day passes.");
    }
}

bool GameSession::save(std::string& message) {
    std::string error;
    if (!systems::SaveManager::save(state_, savePath_, error)) {
        message = "Save failed: " + error;
        return false;
    }
    message = "Game saved to " + savePath_ + ".";
    recordEvent(core::DomainEventType::Save, message);
    return true;
}

bool GameSession::load(std::string& message) {
    std::string error;
    if (!systems::SaveManager::load(state_, savePath_, error)) {
        message = "Load failed: " + error;
        return false;
    }
    if (!state_.character.anatomy.nodes.contains("torso")) {
        if (const auto* torso = data_.anatomyNode("torso")) {
            core::AnatomyNodeState node;
            node.id = torso->id;
            node.name = torso->name;
            node.category = torso->category;
            node.weight = torso->weight;
            node.soulNode = torso->soulNode;
            node.integrity = 100.0;
            node.maximumIntegrity = 100.0;
            node.efficiency = 1.0;
            node.effects = torso->effects;
            state_.character.anatomy.nodes.emplace(node.id, std::move(node));
        }
    }
    progression_.beginCombatEncounter();
    for (auto& method : state_.character.cultivation.methods) {
        if (method.talentMultiplier <= 0.0) {
            const auto* definition = data_.method(method.id);
            method.talentMultiplier = systems::methodTalentFallback(
                balance_, definition ? definition->grade : "C");
        }
    }
    if (state_.character.cultivation.lastBreakthroughQiCost <= 0.0)
        state_.character.cultivation.lastBreakthroughQiCost = balance_.cultivation.startingBreakthroughQiCost;
    state_.character.cultivation.qiRecoveryPerDay =
        cultivation_.calculateQiRecoveryPerDay(state_.character);
    ensureTownContent();
    updateNpcLocations();
    events_.clear();
    message = "Game loaded from " + savePath_ + ".";
    recordEvent(core::DomainEventType::Load, message);
    if (state_.activity.active) {
        const std::string resume = "Resumed " + std::string(core::activityKindId(state_.activity.kind)) +
            " at " + std::to_string(state_.activity.completedHours) + "/" +
            std::to_string(state_.activity.totalHours) + " hours.";
        message += " " + resume;
        recordEvent(core::DomainEventType::World, resume);
    }
    return true;
}

bool GameSession::saveExists() const {
    return systems::SaveManager::exists(savePath_);
}

} // namespace terra::app
