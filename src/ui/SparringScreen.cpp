#include "SparringScreen.h"

#include "Theme.h"
#include "components/CombatWidgets.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include "theme/Tokens.h"
#include "systems/AnatomyOutput.h"
#include "systems/AttributeProgressionEngine.h"
#include "systems/CombatAIEngine.h"
#include "systems/CombatSpeedRules.h"
#include "systems/IntentReadEngine.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace terra::ui {
namespace {
std::string fixed(double value, int precision = 2) {
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream.precision(precision);
    stream << value;
    return stream.str();
}

std::string percent(double fraction) {
    std::ostringstream stream;
    stream.setf(std::ios::fixed);
    stream.precision(0);
    stream << fraction * 100.0 << "%";
    return stream.str();
}

bool looksLikeFailure(const std::string& message) {
    return message.find("unavailable") != std::string::npos ||
        message.find("Failed") != std::string::npos ||
        message.find("failed") != std::string::npos ||
        message.find("insufficient") != std::string::npos ||
        message.find("not met") != std::string::npos;
}
} // namespace

void SparringScreen::log(const std::string& message, bool failure, bool header) {
    log_.push_back({message, failure, header, false, false});
    if (log_.size() > 5000) log_.erase(log_.begin(), log_.begin() + 1000);
    scrollLog_ = true;
}

void SparringScreen::logVerboseBlock(const std::string& detail) {
    std::istringstream stream(detail);
    std::string line;
    bool first = true;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        log_.push_back({line, false, false, first, !first});
        first = false;
    }
    if (!first) scrollLog_ = true;
}

void SparringScreen::buildActions(app::GameSession& session) {
    attackActions_.clear();
    defenseActions_.clear();
    resolvedStorage_.clear();
    resolvedStorage_.reserve(128);
    const auto considerDef = [this](const registry::TechniqueDefinition& definition) {
        const bool already = std::any_of(resolvedStorage_.begin(), resolvedStorage_.end(),
            [&definition](const registry::TechniqueDefinition& entry) {
                return entry.id == definition.id;
            });
        if (!already) resolvedStorage_.push_back(definition);
    };
    const auto consider = [this, &session, &considerDef](const std::string& skillId) {
        if (skillId.empty()) return;
        const auto resolved = session.techniques().resolveTechnique(session.character(), skillId);
        if (resolved) considerDef(*resolved);
    };
    weaponBasics_.clear();
    weaponBasics_.reserve(16);
    for (const auto& basic : session.weaponBasicTechniques(session.character())) {
        weaponBasics_.push_back(basic);
        considerDef(weaponBasics_.back());
    }
    for (const auto& skillId : session.character().learnedCombatSkills) consider(skillId);
    for (const auto& [slot, instanceId] : session.character().inventory.equipmentSlots) {
        (void)slot;
        const auto* stack = session.character().inventory.stackFor(instanceId);
        if (!stack) continue;
        const auto item = session.items().items().find(stack->itemId);
        if (item == session.items().items().end() || item->second.attachedSkillId.empty()) continue;
        consider(item->second.attachedSkillId);
    }
    std::vector<const registry::TechniqueDefinition*> ordered;
    ordered.reserve(resolvedStorage_.size());
    for (const auto& deckId : session.state().techniqueDeck) {
        const auto found = std::find_if(resolvedStorage_.begin(), resolvedStorage_.end(),
            [&deckId](const registry::TechniqueDefinition& entry) { return entry.id == deckId; });
        if (found != resolvedStorage_.end()) ordered.push_back(&*found);
    }
    for (const auto& technique : resolvedStorage_) {
        const bool inDeck = std::find(session.state().techniqueDeck.begin(),
            session.state().techniqueDeck.end(), technique.id) !=
            session.state().techniqueDeck.end();
        if (!inDeck) ordered.push_back(&technique);
    }
    std::unordered_map<std::string, std::string> innateWeapons;
    for (const auto& [slot, instanceId] : session.character().inventory.equipmentSlots) {
        (void)slot;
        const auto* stack = session.character().inventory.stackFor(instanceId);
        if (!stack) continue;
        const auto item = session.items().items().find(stack->itemId);
        if (item != session.items().items().end() && !item->second.attachedSkillId.empty())
            innateWeapons[item->second.attachedSkillId] = item->second.name;
    }
    for (const auto* techniquePtr : ordered) {
        const auto& technique = *techniquePtr;
        const auto availability = session.techniques().skillAvailability(session.character(),
            technique);
        std::string displayName = technique.name;
        if (const auto innateIt = innateWeapons.find(technique.id);
            innateIt != innateWeapons.end())
            displayName += " (innate | " + innateIt->second + ")";
        if (technique.role == "offense") {
            attackActions_.push_back({"Attack: " + displayName, ActionKind::OffensiveTechnique,
                core::CombatAction::Attack, &technique, !availability.usable,
                availability.reason});
        } else if ((technique.role == "defense" || technique.role == "movement") &&
                   technique.defenseKind != "parry" && technique.defenseKind != "evade") {
            defenseActions_.push_back({(technique.role == "movement" ? "Move: " : "Defend: ") +
                displayName, ActionKind::DefensiveTechnique,
                core::CombatAction::Defend, &technique, !availability.usable,
                availability.reason});
        }
    }
    if (attackActions_.empty()) {
        for (const auto& technique : session.data().techniques()) {
            if (technique.role == "offense")
                attackActions_.push_back({"Attack: " + technique.name, ActionKind::OffensiveTechnique,
                    core::CombatAction::Attack, &technique});
        }
    }
    if (defenseActions_.empty()) {
        for (const auto& technique : session.data().techniques()) {
            if (technique.role == "defense" &&
                technique.defenseKind != "parry" && technique.defenseKind != "evade")
                defenseActions_.push_back({"Defend: " + technique.name, ActionKind::DefensiveTechnique,
                    core::CombatAction::Defend, &technique});
        }
    }
    if (attackActions_.empty()) {
        attackActions_.push_back({"Attack: unarmed", ActionKind::OffensiveTechnique,
            core::CombatAction::Attack, nullptr});
    }
    if (defenseActions_.empty()) {
        defenseActions_.push_back({"Defend: natural defense", ActionKind::DefensiveTechnique,
            core::CombatAction::Defend, nullptr});
    }
}

void SparringScreen::buildOpponentActions(app::GameSession& session) {
    opponentAttackActions_.clear();
    opponentDefenseActions_.clear();
    if (!opponentCharacter_) return;
    auto addTechnique = [this](const registry::TechniqueDefinition& technique) {
        const bool already = std::any_of(opponentAttackActions_.begin(), opponentAttackActions_.end(),
            [&technique](const auto& action) {
                return action.technique && action.technique->id == technique.id;
            }) || std::any_of(opponentDefenseActions_.begin(), opponentDefenseActions_.end(),
            [&technique](const auto& action) {
                return action.technique && action.technique->id == technique.id;
            });
        if (already) return;
        if (technique.role == "offense") {
            opponentAttackActions_.push_back({"Attack: " + technique.name,
                ActionKind::OffensiveTechnique, core::CombatAction::Attack, &technique});
        } else if ((technique.role == "defense" || technique.role == "movement") &&
                   technique.defenseKind != "parry" && technique.defenseKind != "evade") {
            opponentDefenseActions_.push_back({(technique.role == "movement" ? "Move: " : "Defend: ") +
                technique.name, ActionKind::DefensiveTechnique, core::CombatAction::Defend,
                &technique});
        }
    };
    for (const auto& skillId : opponentCharacter_->learnedCombatSkills) {
        if (const auto* technique = session.data().technique(skillId)) {
            addTechnique(*technique);
            session.noteEncounteredTechnique(skillId, "seen in sparring");
        }
    }
    {
        const auto basics = session.weaponBasicTechniques(*opponentCharacter_);
        weaponBasics_.reserve(weaponBasics_.size() + basics.size());
        for (const auto& basic : basics) {
            weaponBasics_.push_back(basic);
            addTechnique(weaponBasics_.back());
        }
    }
    if (const auto* style = session.data().combatStyle(activeStyleId_)) {
        for (const auto& unlock : style->unlocks) {
            if (unlock.level > trainerStyleLevel_) continue;
            if (const auto* technique = session.data().technique(unlock.techniqueId))
                addTechnique(*technique);
        }
    }
    if (opponentAttackActions_.empty()) {
        for (const auto& technique : session.data().techniques())
            if (technique.role == "offense") addTechnique(technique);
    }
    if (opponentDefenseActions_.empty()) {
        for (const auto& technique : session.data().techniques())
            if (technique.role == "defense" &&
                technique.defenseKind != "parry" && technique.defenseKind != "evade")
                addTechnique(technique);
    }
    if (opponentAttackActions_.empty()) {
        opponentAttackActions_.push_back({"Attack: unarmed", ActionKind::OffensiveTechnique,
            core::CombatAction::Attack, nullptr});
    }
    if (opponentDefenseActions_.empty()) {
        opponentDefenseActions_.push_back({"Defend: natural defense",
            ActionKind::DefensiveTechnique, core::CombatAction::Defend, nullptr});
    }
}

void SparringScreen::reset(app::GameSession& session) {
    floatingTexts_.clear();
    flashPlayer_ = 0.0f;
    flashOpponent_ = 0.0f;
    lastHitNode_.clear();
    lastHitTime_ = -10.0;
    const auto& setup = session.sparringSetup();
    duelActive_ = setup.duel;
    duelFinished_ = false;
    activeStyleId_ = setup.styleId;
    trainerStyleLevel_ = setup.trainerStyleLevel;
    styleUses_ = 0;
    styleAwarded_ = false;
    playerCharacter_ = &session.character();
    opponentCharacter_ = nullptr;
    buildActions(session);
    session.progression().beginCombatEncounter();
    player_ = session.derived().makeCombatant(session.character(), session.character().name + " (you)");
    core::Npc* trainer = nullptr;
    for (auto& npc : session.state().world.npcs) {
        if (npc.persistentId == setup.trainerId) {
            trainer = &npc;
            break;
        }
    }
    if (duelActive_) {
        core::Character* duelOpponent = session.pendingBattleOpponent();
        opponentCharacter_ = duelOpponent;
        if (duelOpponent != nullptr) {
            opponent_ = session.derived().makeCombatant(*duelOpponent,
                setup.trainerName.empty() ? duelOpponent->name : setup.trainerName);
            opponent_.aiTier = setup.aiTier;
        } else {
            opponent_ = session.derived().makeCombatant(session.character(), "Opponent");
        }
    } else if (trainer) {
        opponentCharacter_ = &trainer->character;
        opponent_ = session.derived().makeCombatant(trainer->character,
            trainer->character.name.empty() ? setup.trainerName : trainer->character.name);
        opponent_.aiTier = setup.aiTier;
    } else {
        opponent_ = session.derived().makeCombatant(session.character(), "Sparring Partner");
    }
    opponent_.anatomyHealth = opponent_.anatomyMaximumHealth;
    if (duelActive_ && opponentCharacter_ != nullptr) {
        // Owner anatomy follows the full-health reset (live output plan v4).
        // The duel opponent is a session-owned copy, safe to mutate; practice
        // trainers keep their persistent anatomy untouched.
        auto* mutableOpponent = const_cast<core::Character*>(opponentCharacter_);
        for (auto& [nodeId, node] : mutableOpponent->anatomy.nodes) {
            (void)nodeId;
            if (node.incapacitated()) {
                node.integrity = 0.0;
                continue;
            }
            node.integrity = node.maximumIntegrity;
        }
    }
    session.equipment().applyArmor(session.character(), player_);
    if (opponentCharacter_) session.equipment().applyArmor(*opponentCharacter_, opponent_);
    // Trainers are normalized against the player's current combat scale so the
    // bout teaches the style rather than depending on randomized NPC stats.
    // Real encounters keep their own strength.
    if (!duelActive_) {
        opponent_.maximumPhysicalHp = std::max({20.0, opponent_.maximumPhysicalHp,
            player_.maximumPhysicalHp * 0.9});
        opponent_.physicalHp = opponent_.maximumPhysicalHp;
        opponent_.maximumSoulHp = std::max({20.0, opponent_.maximumSoulHp,
            player_.maximumSoulHp * 0.9});
        opponent_.soulHp = opponent_.maximumSoulHp;
        opponent_.strength = std::max(1.0, std::max(opponent_.strength, player_.strength * 0.9));
        opponent_.dexterity = std::max(1.0, std::max(opponent_.dexterity, player_.dexterity * 0.9));
        opponent_.speed = std::max(1.0, std::max(opponent_.speed, player_.speed * 0.9));
        opponent_.bodyDefense = std::max(1.0, std::max(opponent_.bodyDefense, player_.bodyDefense * 0.9));
        opponent_.soulDefense = std::max(1.0, std::max(opponent_.soulDefense, player_.soulDefense * 0.9));
        // Ratio checks (stagger, parry, evade, quick defense) read the anatomy
        // output maps rather than only the scalar stats above.
        systems::ensureCombatantMeanOutputAtLeast(opponent_, player_, true, 0.9);
        systems::ensureCombatantMeanOutputAtLeast(opponent_, player_, false, 0.9);
    }
    opponent_.momentum = 0.0;
    player_.momentum = 0.0;
    if (opponentCharacter_)
        opponentMaximumQi_ = std::max(1.0, opponentCharacter_->cultivation.maximumQi);
    else
        opponentMaximumQi_ = std::max(1.0, session.character().cultivation.maximumQi * 0.9);
    opponentQi_ = opponentMaximumQi_;
    opponent_.sharedCurrentQi = &opponentQi_;
    opponentDivineSense_ = opponentCharacter_
        ? std::max(1.0, opponentCharacter_->divineSense.current)
        : std::max(1.0, session.character().divineSense.maximum);
    opponent_.sharedDivineSense = &opponentDivineSense_;
    buildOpponentActions(session);

    targetNodeIds_.clear();
    targetNodeNames_.clear();
    for (const auto& [id, health] : player_.anatomyHealth) {
        (void)health;
        if (player_.anatomySoulNodes.contains(id) && player_.anatomySoulNodes.at(id)) continue;
        targetNodeIds_.push_back(id);
    }
    std::sort(targetNodeIds_.begin(), targetNodeIds_.end());
    for (const auto& id : targetNodeIds_) {
        const auto node = session.character().anatomy.nodes.find(id);
        targetNodeNames_.push_back(node == session.character().anatomy.nodes.end()
            ? id : node->second.name);
    }
    targetNodeIndex_ = 0;
    for (std::size_t i = 0; i < targetNodeIds_.size(); ++i) {
        if (targetNodeIds_[i] == player_.targetAnatomy) targetNodeIndex_ = static_cast<int>(i);
    }
    const std::string defaultTarget = targetNodeIds_.empty()
        ? std::string{} : targetNodeIds_[static_cast<std::size_t>(targetNodeIndex_)];
    player_.targetAnatomy = defaultTarget;
    opponent_.targetAnatomy = defaultTarget;

    log_.clear();
    pendingVerbose_.clear();
    intent_ = Intent::Attack;
    attackIndex_ = defenseIndex_ = phase2Index_ = 0;
    round_ = 0;
    active_ = true;
    session.setSparringBoutActive(true);
    encounterOver_ = false;
    phase_ = Phase::Phase1;
    pendingFaster_ = pendingSlower_ = pendingRunner_ = -1;
    chainAttackIndex_ = chainAttackTotal_ = 1;
    intentHintRound_ = -1;
    ++round_;
    log("=== Round 1 ===", false, true);
    log("Phase 1: choose Attack, Defend, or Flee, with separate attack and defense techniques. If both "
        "attack, the faster side's chain prompts a separate Phase 2 reaction for every attack.");
}

const core::Character* SparringScreen::characterFor(const core::Combatant& fighter) const {
    return &fighter == &player_ ? playerCharacter_ : opponentCharacter_;
}

core::CombatSkill SparringScreen::skillFromTechnique(
    const app::GameSession& session, const core::Character& character,
    const registry::TechniqueDefinition& technique) const {
    return session.combatSkill(character, technique);
}

SparringScreen::ActionOption SparringScreen::actionFor(int fighterIndex) const {
    if (fighterIndex == 1) {
        const int index = std::clamp(attackIndex_, 0, static_cast<int>(attackActions_.size()) - 1);
        return attackActions_[static_cast<std::size_t>(index)];
    }
    if (intent_ == Intent::Flee) return {"Flee", ActionKind::Flee, core::CombatAction::Flee, nullptr};
    if (intent_ == Intent::Defend) {
        const int index = std::clamp(defenseIndex_, 0, static_cast<int>(defenseActions_.size()) - 1);
        return defenseActions_[static_cast<std::size_t>(index)];
    }
    const int index = std::clamp(attackIndex_, 0, static_cast<int>(attackActions_.size()) - 1);
    return attackActions_[static_cast<std::size_t>(index)];
}

SparringScreen::ActionOption SparringScreen::aiAction(app::GameSession& session,
                                                      const core::Combatant& fighter) const {
    std::vector<core::CombatSkill> skills;
    std::vector<ActionOption> options;
    const auto& attacks = opponentAttackActions_.empty() ? attackActions_ : opponentAttackActions_;
    const auto& defenses = opponentDefenseActions_.empty() ? defenseActions_ : opponentDefenseActions_;
    const core::Character& character = opponentCharacter_ ? *opponentCharacter_ : session.character();
    for (const auto* list : {&attacks, &defenses}) {
        for (const auto& option : *list) {
            if (!option.technique) continue;
            const auto skill = skillFromTechnique(session, character, *option.technique);
            if (!session.combat().canAfford(fighter, skill)) continue;
            skills.push_back(skill);
            options.push_back(option);
        }
    }
    if (skills.empty()) return attacks.front();
    const double currentQi = fighter.sharedCurrentQi ? *fighter.sharedCurrentQi : 0.0;
    // Predictive-lite: read the rival's last technique from last round.
    std::optional<core::CombatSkill> opponentLast;
    const ActionOption& rivalLast = (&fighter == &opponent_) ? roundActionPlayer_
        : roundActionOpponent_;
    if (rivalLast.technique != nullptr) {
        const core::Character& rivalCharacter =
            (&fighter == &opponent_) ? session.character()
                : (opponentCharacter_ ? *opponentCharacter_ : session.character());
        opponentLast = skillFromTechnique(session, rivalCharacter, *rivalLast.technique);
    }
    const auto choice = systems::CombatAIEngine::chooseAction(skills, fighter.aiTier, currentQi,
        fighter.physicalStamina, opponentLast ? &*opponentLast : nullptr);
    if (!choice.valid) return attacks.front();
    for (std::size_t i = 0; i < skills.size(); ++i) {
        if (skills[i].id == choice.skill.id) return options[i];
    }
    return attacks.front();
}

void SparringScreen::buildPhase2Options(bool allowAttackThrough) {
    phase2Options_.clear();
    if (allowAttackThrough) {
        phase2Options_.push_back({"Attack Through", ActionKind::Reaction,
            core::CombatAction::AttackThrough, nullptr});
    }
    phase2Options_.push_back({"Endure", ActionKind::Reaction, core::CombatAction::Endure, nullptr});
    phase2Options_.push_back({"Evade", ActionKind::Reaction, core::CombatAction::Evade, nullptr});
    phase2Options_.push_back({"Parry", ActionKind::Reaction, core::CombatAction::Parry, nullptr});
    for (const auto& action : defenseActions_) {
        if (!action.technique) continue;
        phase2Options_.push_back({"Quick Defense: " + action.technique->name, ActionKind::QuickDefense,
            core::CombatAction::QuickDefense, action.technique});
    }
    phase2Options_.push_back({"Flee", ActionKind::Flee, core::CombatAction::Flee, nullptr});
    phase2Index_ = 0;
}

core::CombatResult SparringScreen::executeAttack(app::GameSession& session, core::Combatant& attacker,
                                                  core::Combatant& defender, const ActionOption& attack,
                                                  const ActionOption* reaction, double damageScale) {
    double basePhysical = 0.0;
    double baseSoul = 0.0;
    core::CombatSkill attackSkill;
    bool hasAttackSkill = false;
    const core::Character& attackerCharacter = characterFor(attacker)
        ? *characterFor(attacker) : session.character();
    const core::Character& defenderCharacter = characterFor(defender)
        ? *characterFor(defender) : session.character();
    if (attack.kind == ActionKind::OffensiveTechnique && attack.technique) {
        attackSkill = skillFromTechnique(session, attackerCharacter, *attack.technique);
        hasAttackSkill = true;
        basePhysical = attackSkill.physicalDamage;
        baseSoul = attackSkill.soulDamage;
    } else if (attack.kind == ActionKind::OffensiveTechnique) {
        basePhysical = session.balance().combat.unarmedDamage;
    } else {
        return {"No attack.", 0, 0, false, false, false};
    }

    if (!session.combat().isAimableAnatomyTarget(defender, attacker.targetAnatomy))
        return {"Invalid target: " + attacker.targetAnatomy +
            " is not a physical anatomy node of " + defender.name + ".", 0, 0, false, false, false};
    if (hasAttackSkill && !attackSkill.anatomyUsable)
        return {attackSkill.anatomyBlockReason, 0, 0, false, false, false};
    attacker.activeTargetingBonuses.clear();
    if (hasAttackSkill) attacker.activeTargetingBonuses = attackSkill.targetingBonuses;

    const auto finish = [&](core::CombatResult result) {
        recordRaw(attacker, result);
        addCombatFeedback(result, &attacker == &player_);
        awardCombatXp(session, attacker, &attack, result.attackConnected);
        if (reaction) awardCombatXp(session, defender, reaction, result.defenseApplied);
        if (result.message.find("instead") != std::string::npos ||
            result.message.find("Invalid target") != std::string::npos ||
            result.message.find("cannot be used") != std::string::npos)
            log(result.message, true);
        if (session.state().verboseCombatLog && !result.detail.empty())
            pendingVerbose_.push_back(result.detail);
        attacker.activeTargetingBonuses.clear();
        return result;
    };

    if (reaction && reaction->kind == ActionKind::DefensiveTechnique && reaction->technique) {
        const core::CombatSkill defenseSkill = skillFromTechnique(session, defenderCharacter,
            *reaction->technique);
        if (!defenseSkill.anatomyUsable) {
            if (hasAttackSkill && !session.combat().spendSkillCost(attacker, attackSkill))
                return {"Skill unavailable: insufficient Qi or stamina.", 0, 0, false, false, false};
            auto result = session.combat().reactToAttack(defender, attacker,
                core::CombatAction::Endure, basePhysical, baseSoul);
            result.message = defenseSkill.anatomyBlockReason +
                " Natural defense only. " + result.message;
            return finish(result);
        }
        if (hasAttackSkill && session.combat().canAfford(attacker, attackSkill) &&
            session.combat().canAfford(defender, defenseSkill)) {
            return finish(session.combat().resolveAttackAgainstDefense(attacker, defender, attackSkill,
                defenseSkill, damageScale));
        }
        if (hasAttackSkill && !session.combat().spendSkillCost(attacker, attackSkill))
            return {"Skill unavailable: insufficient Qi or stamina.", 0, 0, false, false, false};
        auto result = session.combat().reactToAttack(defender, attacker, core::CombatAction::Endure,
            basePhysical, baseSoul);
        result.message = "Defensive technique failed; natural defense only. " + result.message;
        return finish(result);
    }

    if (hasAttackSkill && !session.combat().spendSkillCost(attacker, attackSkill))
        return {"Skill unavailable: insufficient Qi or stamina.", 0, 0, false, false, false};

    if (reaction && reaction->kind == ActionKind::QuickDefense && reaction->technique) {
        const core::CombatSkill defenseSkill = skillFromTechnique(session, defenderCharacter,
            *reaction->technique);
        if (!defenseSkill.anatomyUsable) {
            auto result = session.combat().reactToAttack(defender, attacker,
                core::CombatAction::Endure, basePhysical, baseSoul);
            result.message = defenseSkill.anatomyBlockReason +
                " Natural defense only. " + result.message;
            return finish(result);
        }
        if (!session.combat().canAfford(defender, defenseSkill)) {
            auto result = session.combat().reactToAttack(defender, attacker, core::CombatAction::Endure,
                basePhysical, baseSoul);
            result.message = "Quick Defense failed (insufficient Qi/stamina); natural defense only. " +
                result.message;
            return finish(result);
        }
        return finish(session.combat().useQuickDefense(defender, attacker, defenseSkill, basePhysical,
            baseSoul));
    }

    if (reaction && reaction->kind == ActionKind::Reaction) {
        core::CombatAction action = reaction->reaction;
        if (action == core::CombatAction::Defend) action = core::CombatAction::Endure;
        if (action == core::CombatAction::AttackThrough) action = core::CombatAction::Endure;
        std::optional<core::CombatSkill> chosenReaction;
        if (action == core::CombatAction::Parry || action == core::CombatAction::Evade) {
            const std::string kind = action == core::CombatAction::Parry ? "parry" : "evade";
            double bestRating = -1.0;
            for (const auto& skillId : defenderCharacter.learnedCombatSkills) {
                const auto resolved = session.techniques().resolveTechnique(defenderCharacter, skillId);
                if (!resolved || resolved->defenseKind != kind) continue;
                auto candidate = skillFromTechnique(session, defenderCharacter, *resolved);
                if (!candidate.anatomyUsable) continue;
                const double rating = action == core::CombatAction::Parry
                    ? std::max(candidate.physicalParry, candidate.soulParry)
                    : std::max(candidate.physicalEvade, candidate.soulEvade);
                if (rating > bestRating) {
                    bestRating = rating;
                    chosenReaction = candidate;
                }
            }
        }
        auto result = session.combat().reactToAttack(defender, attacker, action, basePhysical,
            baseSoul, chosenReaction ? &*chosenReaction : nullptr);
        if (chosenReaction && result.defenseApplied && &defender == &player_) {
            const auto award = session.progression().awardCombatTechnique(
                session.character(), chosenReaction->id);
            if (!award.gains.empty()) log(award.message);
        }
        return finish(result);
    }

    return finish(session.combat().resolveAttack(attacker, defender, core::CombatAction::Attack,
        basePhysical, baseSoul, damageScale, attackSkill.elementId));
}

void SparringScreen::awardCombatXp(app::GameSession& session, const core::Combatant& user,
                                   const ActionOption* action, bool connected) {
    if (&user != &player_ || !action || !action->technique || !connected) return;
    if (!activeStyleId_.empty() &&
        session.combatSkill(session.character(), *action->technique).combatStyleId ==
            activeStyleId_)
        ++styleUses_;
    const auto award = session.progression().awardCombatTechnique(
        session.character(), action->technique->id);
    if (!award.gains.empty()) log(award.message, award.anyCapped);
}

void SparringScreen::awardStyleXp(app::GameSession& session) {
    if (styleAwarded_ || activeStyleId_.empty()) return;
    styleAwarded_ = true;
    const double xp = styleUses_ * session.balance().combatStyle.sparXpPerMatchingUse +
        session.balance().combatStyle.sparCompletionBonus;
    const auto gain = session.combatStyles().awardSparring(session.character(), activeStyleId_,
        xp, trainerStyleLevel_);
    if (!gain.message.empty()) log(gain.message);
    if (gain.success) {
        session.recordEvent(core::DomainEventType::Training, gain.message);
    }
}

void SparringScreen::addCombatFeedback(const core::CombatResult& result,
                                       bool attackerIsPlayer) {
    const int targetSide = attackerIsPlayer ? 1 : 0;
    const double now = static_cast<double>(ImGui::GetTime());
    if (result.physicalDamage > 0.5)
        floatingTexts_.push_back({targetSide,
            "-" + std::to_string(static_cast<int>(std::lround(result.physicalDamage))),
            now, result.critical, false});
    if (result.soulDamage > 0.5)
        floatingTexts_.push_back({targetSide,
            "-" + std::to_string(static_cast<int>(std::lround(result.soulDamage))) +
                " soul", now + 0.04, result.critical, false});
    if (result.physicalDamage + result.soulDamage <= 0.5) {
        const std::string label = result.missed ? "MISS"
            : result.blocked ? "BLOCK" : "GLANCING";
        floatingTexts_.push_back({targetSide, label, now, false, result.missed});
    }
    if (result.critical)
        floatingTexts_.push_back({targetSide, "CRITICAL", now + 0.10, true, false});
    if (targetSide == 1 && !result.anatomyNode.empty()) {
        lastHitNode_ = result.anatomyNode;
        lastHitTime_ = now;
    }
    if (targetSide == 0) flashPlayer_ = 0.35f;
    else flashOpponent_ = 0.35f;
}

void SparringScreen::drawCombatFeedback() {
    const float delta = std::max(0.0f, ImGui::GetIO().DeltaTime);
    flashPlayer_ = std::max(0.0f, flashPlayer_ - delta);
    flashOpponent_ = std::max(0.0f, flashOpponent_ - delta);
    if (floatingTexts_.empty()) return;
    const double now = static_cast<double>(ImGui::GetTime());
    const ImVec2 origin = ImGui::GetWindowPos();
    const ImVec2 size = ImGui::GetWindowSize();
    auto* draw = ImGui::GetWindowDrawList();
    floatingTexts_.erase(std::remove_if(floatingTexts_.begin(), floatingTexts_.end(),
        [now](const FloatingText& text) { return now - text.start > 1.1; }),
        floatingTexts_.end());
    for (const auto& text : floatingTexts_) {
        const double age = std::max(0.0, now - text.start);
        const float fade = static_cast<float>(std::clamp(1.0 - age / 1.1, 0.0, 1.0));
        const float rise = static_cast<float>(age) * 26.0f;
        const float shake = text.critical
            ? std::sin(static_cast<float>(age) * 58.0f) * 5.0f : 0.0f;
        const float x = origin.x + size.x * (text.side == 0 ? 0.24f : 0.76f) + shake;
        const float y = origin.y + 120.0f - rise;
        const ImVec4 color = text.critical ? tokens::Gold300
            : text.miss ? tokens::Paper300 : tokens::Cinnabar;
        const ImU32 packed = ImGui::GetColorU32(ImVec4(color.x, color.y, color.z, fade));
        const ImVec2 textSize = ImGui::CalcTextSize(text.text.c_str());
        draw->AddText(ImVec2(x - textSize.x * 0.5f, y), packed, text.text.c_str());
    }
}

void SparringScreen::recordRaw(const core::Combatant& attacker, const core::CombatResult& result) {
    if (&attacker == &player_) {
        rawDealtPhysicalPlayer_ += result.physicalDamage;
        rawDealtSoulPlayer_ += result.soulDamage;
    } else if (&attacker == &opponent_) {
        rawDealtPhysicalOpponent_ += result.physicalDamage;
        rawDealtSoulOpponent_ += result.soulDamage;
    }
}

std::string SparringScreen::attackOutcome(const core::CombatResult& result) {
    if (result.message.find("unavailable") != std::string::npos ||
        result.message.find("No attack") != std::string::npos)
        return "failed";
    if (result.physicalDamage + result.soulDamage > 0.0) return "landed";
    return "mitigated";
}

void SparringScreen::beginFleePrompt(app::GameSession& session, int runnerIndex) {
    auto& runner = runnerIndex == 0 ? player_ : opponent_;
    auto& pursuer = runnerIndex == 0 ? opponent_ : player_;
    pendingRunner_ = runnerIndex;

    if (!session.combat().canCatchFleeing(runner, pursuer)) {
        if (runnerIndex == 0) {
            actionResultPlayer_ = "escaped; too fast to catch";
            actionResultOpponent_ = "could not catch up";
        } else {
            actionResultOpponent_ = "escaped; too fast to catch";
            actionResultPlayer_ = "could not catch up";
        }
        if (session.state().verboseCombatLog) {
            pendingVerbose_.push_back("Flee: " + runner.name + " -> escaped\nOutcome: " +
                pursuer.name + " cannot catch " + runner.name + " (runner is too fast).");
        }
        encounterOver_ = true;
        finishExchange(session);
        return;
    }

    if (runnerIndex == 0) {
        actionResultPlayer_ = "attempting to flee";
        actionResultOpponent_ = "may pursue";
    } else {
        actionResultOpponent_ = "attempting to flee";
        actionResultPlayer_ = "may pursue";
    }
    phase_ = Phase::FleePrompt;
    // The opponent always pursues when the player runs.
    if (runnerIndex == 0) resolveFleePrompt(session, true);
}

void SparringScreen::resolveFleePrompt(app::GameSession& session, bool pursue) {
    if (phase_ != Phase::FleePrompt || pendingRunner_ < 0) return;
    auto& runner = pendingRunner_ == 0 ? player_ : opponent_;
    auto& pursuer = pendingRunner_ == 0 ? opponent_ : player_;
    const int runnerIndex = pendingRunner_;

    if (!pursue) {
        if (runnerIndex == 0) {
            actionResultPlayer_ = "escaped";
            actionResultOpponent_ = "declined pursuit";
        } else {
            actionResultOpponent_ = "escaped";
            actionResultPlayer_ = "declined pursuit";
        }
        if (session.state().verboseCombatLog) {
            pendingVerbose_.push_back("Flee: " + runner.name + " -> escaped\nOutcome: " +
                pursuer.name + " declined to pursue.");
        }
        encounterOver_ = true;
        finishExchange(session);
        return;
    }

    const core::CombatResult result = session.combat().resolveFleeCatch(runner, pursuer);
    if (session.state().verboseCombatLog && !result.detail.empty())
        pendingVerbose_.push_back(result.detail);
    recordRaw(pursuer, result);
    addCombatFeedback(result, &pursuer == &player_);
    if (result.playerEscaped) {
        if (runnerIndex == 0) {
            actionResultPlayer_ = "escaped the pursuit";
            actionResultOpponent_ = "pursuit failed";
        } else {
            actionResultOpponent_ = "escaped the pursuit";
            actionResultPlayer_ = "pursuit failed";
        }
        encounterOver_ = true;
        finishExchange(session);
        return;
    }

    if (runnerIndex == 0) {
        actionResultPlayer_ = runner.alive ? "caught and critically struck" : "caught and defeated";
        actionResultOpponent_ = "pursued and landed a critical hit";
    } else {
        actionResultOpponent_ = runner.alive ? "caught and critically struck" : "caught and defeated";
        actionResultPlayer_ = "pursued and landed a critical hit";
    }
    finishExchange(session);
}

void SparringScreen::resolvePhase1(app::GameSession& session) {
    if (!active_ || encounterOver_ || phase_ != Phase::Phase1) return;

    if (round_ > 2 && (round_ % 2) == 1) {
        log_.clear();
        pendingVerbose_.clear();
        log("=== Round " + std::to_string(round_) + " ===", false, true);
    }
    if (session.state().verboseCombatLog) {
        const double fasterSpeed = std::max(player_.speed, opponent_.speed);
        const double slowerSpeed = std::max(0.01, std::min(player_.speed, opponent_.speed));
        const double ratio = fasterSpeed / slowerSpeed;
        const int playerExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            player_.speed, opponent_.speed, session.balance().combat.maxExtraTurns);
        const int opponentExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            opponent_.speed, player_.speed, session.balance().combat.maxExtraTurns);
        logVerboseBlock("Speed: " + player_.name + " " + fixed(player_.speed) +
            " | " + opponent_.name + " " + fixed(opponent_.speed) +
            "\nRatio: " + fixed(ratio) + "x (cap " +
            std::to_string(session.balance().combat.maxExtraTurns) + ", 0 = uncapped)" +
            "\nPending extra attacks: " + player_.name + " " +
            std::to_string(playerExtra) + " | " + opponent_.name + " " +
            std::to_string(opponentExtra));
    }

    roundActionPlayer_ = actionFor(0);
    if (roundActionPlayer_.unavailable) {
        log(roundActionPlayer_.label + " unavailable: " +
            roundActionPlayer_.unavailableReason + ".", true);
        return;
    }
    if (session.character().cultivation.pendingActionLockTurns > 0) {
        --session.character().cultivation.pendingActionLockTurns;
        roundActionPlayer_ = {"Locked — recovering from regression",
            ActionKind::Reaction, core::CombatAction::Endure, nullptr};
        log("Realm regression locks your actions this turn.", true);
    }
    // Reuse the action shown by the intent hint so the read is always truthful
    // and the AI is not rolled twice.
    roundActionOpponent_ = (intentHintRound_ == round_ &&
            session.state().showIntentHints)
        ? intentHintAction_ : aiAction(session, opponent_);

    exchangeHpPlayer_ = player_.physicalHp;
    exchangeSoulPlayer_ = player_.soulHp;
    exchangeHpOpponent_ = opponent_.physicalHp;
    exchangeSoulOpponent_ = opponent_.soulHp;
    rawDealtPhysicalPlayer_ = rawDealtSoulPlayer_ = 0.0;
    rawDealtPhysicalOpponent_ = rawDealtSoulOpponent_ = 0.0;
    actionDescPlayer_ = roundActionPlayer_.label;
    actionDescOpponent_ = roundActionOpponent_.label;
    actionResultPlayer_ = "resolved";
    actionResultOpponent_ = "resolved";

    const bool playerFlee = roundActionPlayer_.kind == ActionKind::Flee;
    const bool opponentFlee = roundActionOpponent_.kind == ActionKind::Flee;
    if (playerFlee && opponentFlee) {
        actionResultPlayer_ = actionResultOpponent_ = "escaped";
        encounterOver_ = true;
        finishExchange(session);
        return;
    }
    if (playerFlee || opponentFlee) {
        beginFleePrompt(session, playerFlee ? 0 : 1);
        return;
    }

    const bool playerAttacks = roundActionPlayer_.kind == ActionKind::OffensiveTechnique;
    const bool opponentAttacks = roundActionOpponent_.kind == ActionKind::OffensiveTechnique;

    if (playerAttacks && opponentAttacks) {
        const auto actionSpeed = [&session, this](const ActionOption& action,
                                                   const core::Combatant& fighter) {
            double skillSpeed = 1.0;
            if (action.technique) {
                const auto* character = characterFor(fighter);
                skillSpeed = session.combatSkill(character ? *character : session.character(),
                    *action.technique).speed;
            }
            return (fighter.speed + fighter.momentum) * skillSpeed *
                session.combat().targetingSpeedMultiplier(fighter, fighter.targetAnatomy);
        };
        const double speedPlayer = actionSpeed(roundActionPlayer_, player_);
        const double speedOpponent = actionSpeed(roundActionOpponent_, opponent_);
        pendingFaster_ = speedPlayer >= speedOpponent ? 0 : 1;
        // Extra attack rounds belong to the side with the higher round speed
        // (weapon/movement multipliers only). At 2x+ that side leads the chain.
        const int roundFaster = player_.speed >= opponent_.speed ? 0 : 1;
        const int extraTurns = systems::CombatSpeedRules::extraTurnsForSpeeds(
            roundFaster == 0 ? player_.speed : opponent_.speed,
            roundFaster == 0 ? opponent_.speed : player_.speed,
            session.balance().combat.maxExtraTurns);
        if (extraTurns > 0 && roundFaster != pendingFaster_) pendingFaster_ = roundFaster;
        pendingSlower_ = 1 - pendingFaster_;
        chainAttackTotal_ = 1 + extraTurns;
        chainAttackIndex_ = 1;
        phase_ = Phase::Phase2;
        buildPhase2Options(chainAttackIndex_ >= chainAttackTotal_);
        phase2Index_ = 0;
        actionResultPlayer_ = "strike pending";
        actionResultOpponent_ = "strike pending";
        if (session.state().verboseCombatLog && extraTurns > 0) {
            logVerboseBlock("Speed chain: " + std::to_string(chainAttackTotal_) +
                " attacks; each attack gets its own Phase 2 reaction (Attack Through on the final attack only).");
        }
        if (pendingSlower_ == 1) resolvePhase2(session);
        return;
    }

    if (playerAttacks || opponentAttacks) {
        const bool playerIsAttacker = playerAttacks;
        auto& attacker = playerIsAttacker ? player_ : opponent_;
        auto& defender = playerIsAttacker ? opponent_ : player_;
        const auto& attack = playerIsAttacker ? roundActionPlayer_ : roundActionOpponent_;
        const auto& defense = playerIsAttacker ? roundActionOpponent_ : roundActionPlayer_;
        const int attackerExtraTurns = systems::CombatSpeedRules::extraTurnsForSpeeds(
            attacker.speed, defender.speed, session.balance().combat.maxExtraTurns);
        core::CombatResult result;
        int resolvedAttacks = 0;
        for (int i = 0; i < 1 + attackerExtraTurns; ++i) {
            if (!attacker.alive || !defender.alive) break;
            result = executeAttack(session, attacker, defender, attack, &defense, 1.0);
            ++resolvedAttacks;
            if (looksLikeFailure(result.message)) break;
        }
        if (resolvedAttacks <= 0) result = {"No attack.", 0, 0, false, false, false};
        const std::string attackerResult = attackOutcome(result) +
            (resolvedAttacks > 1 ? " (x" + std::to_string(resolvedAttacks) + ")" : "");
        const bool usedDefenseTechnique = defense.kind == ActionKind::DefensiveTechnique &&
            defense.technique;
        const std::string defenderResult = usedDefenseTechnique
            ? (result.physicalDamage + result.soulDamage <= 0.0
                ? "defended fully with technique" : "technique defended; some damage got through")
            : (result.physicalDamage + result.soulDamage <= 0.0
                ? "held defense" : "took damage");
        if (playerIsAttacker) {
            actionResultPlayer_ = attackerResult;
            actionResultOpponent_ = defenderResult;
        } else {
            actionResultOpponent_ = attackerResult;
            actionResultPlayer_ = defenderResult;
        }
        finishExchange(session);
        return;
    }

    actionResultPlayer_ = "held defense";
    actionResultOpponent_ = "held defense";
    finishExchange(session);
}

void SparringScreen::resolvePhase2(app::GameSession& session) {
    if (phase_ != Phase::Phase2 || pendingFaster_ < 0 || pendingSlower_ < 0) return;
    phase2Index_ = std::clamp(phase2Index_, 0, static_cast<int>(phase2Options_.size()) - 1);
    ActionOption reaction = pendingSlower_ == 1
        ? phase2Options_.front() : phase2Options_[static_cast<std::size_t>(phase2Index_)];
    const bool finalAttack = chainAttackIndex_ >= chainAttackTotal_;
    if (!finalAttack && reaction.reaction == core::CombatAction::AttackThrough) {
        reaction = {"Endure", ActionKind::Reaction, core::CombatAction::Endure, nullptr};
    }

    auto& faster = pendingFaster_ == 0 ? player_ : opponent_;
    auto& slower = pendingSlower_ == 0 ? player_ : opponent_;
    const auto& fasterAction = pendingFaster_ == 0 ? roundActionPlayer_ : roundActionOpponent_;
    const auto& slowerAction = pendingSlower_ == 0 ? roundActionPlayer_ : roundActionOpponent_;
    const auto setResult = [&](int fighterIndex, const std::string& text) {
        if (fighterIndex == 0) actionResultPlayer_ = text;
        else actionResultOpponent_ = text;
    };
    const auto advanceOrFinish = [&](const core::CombatResult* lastResult) {
        if (!player_.alive || !opponent_.alive) {
            finishExchange(session);
            return;
        }
        if (lastResult && looksLikeFailure(lastResult->message)) {
            finishExchange(session);
            return;
        }
        if (chainAttackIndex_ < chainAttackTotal_) {
            ++chainAttackIndex_;
            actionResultPlayer_ = "strike pending";
            actionResultOpponent_ = "strike pending";
            buildPhase2Options(chainAttackIndex_ >= chainAttackTotal_);
            phase2Index_ = 0;
            if (pendingSlower_ == 1) resolvePhase2(session);
            return;
        }
        finishExchange(session);
    };

    if (reaction.kind == ActionKind::Flee) {
        beginFleePrompt(session, pendingSlower_);
        return;
    }

    if (reaction.reaction == core::CombatAction::AttackThrough) {
        // Taking the hit means accepting a normal unanswered strike (natural
        // defenses and armor still apply, but no Endure reaction is invoked).
        const auto incoming = executeAttack(session, faster, slower, fasterAction, nullptr, 1.0);
        setResult(pendingFaster_, attackOutcome(incoming));
        if (!slower.alive) {
            setResult(pendingSlower_, "defeated before counterattack");
            finishExchange(session);
            return;
        }
        const double scale = session.combat().slowerAttackDamageScale(faster, slower);
        if (scale <= 0.0) {
            setResult(pendingSlower_, "attack through interrupted by stagger");
        } else {
            const auto outgoing = executeAttack(session, slower, faster, slowerAction, nullptr, scale);
            setResult(pendingSlower_, "attack through at " + percent(scale) + " damage — " +
                attackOutcome(outgoing));
        }
        finishExchange(session);
        return;
    }

    const auto incoming = executeAttack(session, faster, slower, fasterAction, &reaction, 1.0);
    setResult(pendingFaster_, attackOutcome(incoming));

    if (reaction.kind == ActionKind::QuickDefense) {
        setResult(pendingSlower_, looksLikeFailure(incoming.message)
            ? "quick defense failed; natural defense only" : "quick defense succeeded");
    } else if (reaction.reaction == core::CombatAction::Evade) {
        setResult(pendingSlower_, looksLikeFailure(incoming.message) ? "evade failed" : "evade succeeded");
    } else if (reaction.reaction == core::CombatAction::Parry) {
        setResult(pendingSlower_, looksLikeFailure(incoming.message) ? "parry failed" : "parry succeeded");
    } else {
        setResult(pendingSlower_, incoming.succeeded ? "endured without damage" : "endured");
    }

    advanceOrFinish(&incoming);
}

void SparringScreen::logExchangeState(app::GameSession& session) {
    if (!session.state().verboseCombatLog) return;
    const auto armorSummary = [](const core::Combatant& fighter) {
        std::string text;
        for (const auto& layer : fighter.armorLayers) {
            if (layer.durability <= 0) continue;
            if (!text.empty()) text += ", ";
            text += layer.slot + " " + std::to_string(layer.durability) + "/" +
                std::to_string(layer.maximumDurability);
        }
        return text.empty() ? std::string("none") : text;
    };
    const auto appendFighter = [&](const core::Combatant& fighter, double maximumQi,
                                   std::ostringstream& state) {
        const double qi = fighter.sharedCurrentQi ? *fighter.sharedCurrentQi : 0.0;
        state << fighter.name << ": HP " << fixed(fighter.physicalHp) << "/" <<
            fixed(fighter.maximumPhysicalHp) << " physical, " << fixed(fighter.soulHp) << "/" <<
            fixed(fighter.maximumSoulHp) << " soul | Stamina " <<
            fixed(fighter.physicalStamina) << "/" << fixed(fighter.maximumPhysicalStamina) <<
            " | Qi " << fixed(qi) << "/" << fixed(maximumQi) << " | Momentum " <<
            fixed(fighter.momentum) << " | Poise " << fighter.consecutiveDefenses <<
            " | Armor " << armorSummary(fighter) << "\n";
    };
    std::ostringstream state;
    state << "State After Exchange (before recovery)\n";
    appendFighter(player_, session.character().cultivation.maximumQi, state);
    appendFighter(opponent_, opponentMaximumQi_, state);
    logVerboseBlock(state.str());
}

void SparringScreen::logExchange(app::GameSession& session) {
    // Raw applied damage from CombatResults (plan v4 §14), not HP-pool deltas.
    const double takenPlayer = rawDealtPhysicalOpponent_;
    const double takenSoulPlayer = rawDealtSoulOpponent_;
    const double takenOpponent = rawDealtPhysicalPlayer_;
    const double takenSoulOpponent = rawDealtSoulPlayer_;

    std::string rawPlayer;
    std::string rawOpponent;
    if (showRawDamage_) {
        rawPlayer = " [raw dealt " + fixed(rawDealtPhysicalPlayer_) + " / " +
            fixed(rawDealtSoulPlayer_) + "]";
        rawOpponent = " [raw dealt " + fixed(rawDealtPhysicalOpponent_) + " / " +
            fixed(rawDealtSoulOpponent_) + "]";
    }

    log(player_.name + ": " + actionDescPlayer_ + " — " + actionResultPlayer_ + ". " +
        opponent_.name + ": " + actionDescOpponent_ + " — " + actionResultOpponent_ + ".");
    log(player_.name + " — dealt " + fixed(takenOpponent) + " physical / " +
        fixed(takenSoulOpponent) + " soul; took " + fixed(takenPlayer) + " physical / " +
        fixed(takenSoulPlayer) + " soul." + rawPlayer);
    log(opponent_.name + " — dealt " + fixed(takenPlayer) + " physical / " +
        fixed(takenSoulPlayer) + " soul; took " + fixed(takenOpponent) + " physical / " +
        fixed(takenSoulOpponent) + " soul." + rawOpponent);
    for (const auto& detail : pendingVerbose_) logVerboseBlock(detail);
    pendingVerbose_.clear();
    logExchangeState(session);
}

void SparringScreen::restoreAfterRound(app::GameSession& session) {
    session.combat().restoreQiAfterRound(player_, session.character().cultivation.maximumQi);
    session.combat().restoreQiAfterRound(opponent_, opponentMaximumQi_);
    const bool defenseVsDefense =
        roundActionPlayer_.kind == ActionKind::DefensiveTechnique &&
        roundActionOpponent_.kind == ActionKind::DefensiveTechnique;
    session.combat().restoreStaminaAfterRound(player_, defenseVsDefense);
    session.combat().restoreStaminaAfterRound(opponent_, defenseVsDefense);
    // Per-round blood tick (v56); practice floor keeps a spar nonlethal:
    // blood loss ends the bout as defeat/yield, never permanent death.
    {
        auto practiceFloor = [&session](core::Combatant& fighter) {
            auto& engine = session.bloodEngine();
            engine.tickCombatant(fighter);
            const auto maximum = fighter.anatomyMaximumHealth.find("blood");
            const auto health = fighter.anatomyHealth.find("blood");
            if (maximum != fighter.anatomyMaximumHealth.end() &&
                health != fighter.anatomyHealth.end() && maximum->second > 0.0) {
                const double floorBlood =
                    (session.balance().blood.deathThreshold + 0.05) * maximum->second;
                if (health->second < floorBlood) {
                    health->second = floorBlood;
                    fighter.alive = fighter.physicalHp > 0.0 && fighter.soulHp > 0.0;
                }
            }
            fighter.bloodFactorAtCreation = engine.combatantBloodFactor(fighter);
        };
        practiceFloor(player_);
        practiceFloor(opponent_);
    }
    if (!player_.pendingArmorDurabilityLossBySlot.empty()) {
        session.equipment().applyDurabilityLoss(session.character(),
            player_.pendingArmorDurabilityLossBySlot);
        player_.pendingArmorDurabilityLossBySlot.clear();
    } else if (player_.pendingArmorDurabilityLoss > 0) {
        session.equipment().applyDurabilityLoss(session.character(),
            player_.pendingArmorDurabilityLoss);
        player_.pendingArmorDurabilityLoss = 0;
    }
    session.injuries().syncFromCombat(session.character(), player_);
    if (duelActive_ && opponentCharacter_ != nullptr) {
        // Keep the duel opponent owner's anatomy live for next round's skills.
        auto* mutableOpponent = const_cast<core::Character*>(opponentCharacter_);
        session.bloodEngine().syncToCharacter(opponent_, *mutableOpponent);
        for (auto& [nodeId, node] : mutableOpponent->anatomy.nodes) {
            if (node.bloodNode) continue;
            if (const auto found = opponent_.anatomyHealth.find(nodeId);
                found != opponent_.anatomyHealth.end()) {
                node.integrity = std::clamp(found->second, 0.0, node.maximumIntegrity);
                if (node.integrity <= 0.0) {
                    if (core::anatomyDismemberableId(nodeId)) node.dismembered = true;
                    else if (!core::anatomyRegionId(nodeId) && !node.soulNode) node.destroyed = true;
                }
            }
        }
    }
}

bool SparringScreen::checkBoutEnd() {
    if (!encounterOver_ && player_.alive && opponent_.alive) return false;
    if (!player_.alive && !opponent_.alive) log("Both fighters are defeated.", true, true);
    else if (!player_.alive) log(opponent_.name + " wins this bout.", true, true);
    else if (!opponent_.alive) log("You win the practice bout.", false, true);
    else log("The bout ends.", false, true);
    encounterOver_ = true;
    active_ = false;
    return true;
}

void SparringScreen::finishExchange(app::GameSession& session) {
    logExchange(session);
    encounterOver_ = encounterOver_ || !player_.alive || !opponent_.alive;
    if (checkBoutEnd()) {
        session.setSparringBoutActive(false);
        // Sync the final round's damage (injuries, anatomy integrity, armor
        // durability) to the persistent character before resolving rewards;
        // skipping this made the killing round's wounds vanish.
        restoreAfterRound(session);
        awardStyleXp(session);
        if (duelActive_) {
            duelFinished_ = true;
            session.resolvePendingBattle(!opponent_.alive, round_);
        }
        return;
    }
    restoreAfterRound(session);
    ++round_;
    phase_ = Phase::Phase1;
    pendingFaster_ = pendingSlower_ = pendingRunner_ = -1;
    chainAttackIndex_ = chainAttackTotal_ = 1;
    log("=== Round " + std::to_string(round_) + " ===", false, true);
    scrollLog_ = true;
}

void SparringScreen::drawPhase2Panel(app::GameSession& session) {
    if (phase_ != Phase::Phase2 || pendingSlower_ < 0) return;
    const auto& slower = pendingSlower_ == 0 ? player_ : opponent_;
    const auto& faster = pendingFaster_ == 0 ? player_ : opponent_;
    ImGui::Separator();
    ImGui::TextColored(tokens::Gold500,
        "Phase 2 — %s must react to %s's pending strike (strike %d of %d).",
        slower.name.c_str(), faster.name.c_str(), chainAttackIndex_, chainAttackTotal_);
    if (chainAttackTotal_ > 1) {
        ImGui::TextDisabled(chainAttackIndex_ >= chainAttackTotal_
            ? "Final strike: Attack Through is available."
            : "Attack Through is only available on the final strike.");
    }
    std::vector<const char*> labels;
    for (const auto& option : phase2Options_) labels.push_back(option.label.c_str());
    phase2Index_ = std::clamp(phase2Index_, 0, static_cast<int>(phase2Options_.size()) - 1);
    ImGui::SetNextItemWidth(340.0f);
    ImGui::Combo("Reaction", &phase2Index_, labels.data(), static_cast<int>(labels.size()));
    const auto& reaction = phase2Options_[static_cast<std::size_t>(phase2Index_)];
    if (reaction.reaction == core::CombatAction::AttackThrough) {
        ImGui::TextDisabled("Take the incoming hit, then perform your selected attack using stagger scaling.");
    } else if (reaction.kind == ActionKind::QuickDefense) {
        ImGui::TextDisabled("Pay the technique's normal cost, then apply half its defenses if your Dexterity "
                            "meets the threshold. Failure falls back to Endure.");
    } else if (reaction.kind == ActionKind::Flee) {
        ImGui::TextDisabled("Attempt to escape. The opponent chooses whether to pursue.");
    } else if ((reaction.reaction == core::CombatAction::Parry ||
                reaction.reaction == core::CombatAction::Evade) && pendingSlower_ == 0) {
        const auto& fasterAction = pendingFaster_ == 0 ? roundActionPlayer_ : roundActionOpponent_;
        const core::Character& defenderCharacter = characterFor(slower)
            ? *characterFor(slower) : session.character();
        const core::Character& attackerCharacter = characterFor(faster)
            ? *characterFor(faster) : session.character();
        double basePhysical = 0.0;
        double baseSoul = 0.0;
        if (fasterAction.kind == ActionKind::OffensiveTechnique && fasterAction.technique) {
            const auto attackSkill = skillFromTechnique(session, attackerCharacter,
                *fasterAction.technique);
            basePhysical = attackSkill.physicalDamage;
            baseSoul = attackSkill.soulDamage;
        } else if (fasterAction.kind == ActionKind::OffensiveTechnique) {
            basePhysical = session.balance().combat.unarmedDamage;
        }
        const std::string kind = reaction.reaction == core::CombatAction::Parry
            ? "parry" : "evade";
        std::optional<core::CombatSkill> chosenReaction;
        double bestRating = -1.0;
        for (const auto& skillId : defenderCharacter.learnedCombatSkills) {
            const auto resolved = session.techniques().resolveTechnique(defenderCharacter, skillId);
            if (!resolved || resolved->defenseKind != kind) continue;
            auto candidate = skillFromTechnique(session, defenderCharacter, *resolved);
            if (!candidate.anatomyUsable) continue;
            const double rating = reaction.reaction == core::CombatAction::Parry
                ? std::max(candidate.physicalParry, candidate.soulParry)
                : std::max(candidate.physicalEvade, candidate.soulEvade);
            if (rating > bestRating) {
                bestRating = rating;
                chosenReaction = candidate;
            }
        }
        const auto preview = session.combat().previewReaction(slower, faster,
            reaction.reaction, basePhysical, baseSoul,
            chosenReaction ? &*chosenReaction : nullptr);
        const std::string label = chosenReaction ? chosenReaction->name
            : (reaction.reaction == core::CombatAction::Parry ? "Untrained parry"
                                                                : "Untrained evade");
        ImGui::TextDisabled("Reaction: %s", label.c_str());
        if (preview.physicalActive)
            ImGui::TextDisabled("Physical: rating %.2f vs pressure %.2f = %.1f%%",
                preview.physicalRating, preview.physicalPressure,
                preview.physicalChance * 100.0);
        if (preview.soulActive)
            ImGui::TextDisabled("Soul: rating %.2f vs pressure %.2f = %.1f%%",
                preview.soulRating, preview.soulPressure,
                preview.soulChance * 100.0);
        if (!chosenReaction)
            ImGui::TextDisabled("No learned %s technique: weak untrained physical fallback only.",
                kind.c_str());
    } else {
        ImGui::TextDisabled("Reactions resolve only the incoming hit and never counterattack.");
    }
    if (ImGui::Button("Resolve Phase 2", ImVec2(180.0f, 0.0f))) resolvePhase2(session);
}

void SparringScreen::drawFleePanel(app::GameSession& session) {
    if (phase_ != Phase::FleePrompt || pendingRunner_ < 0) return;
    auto& runner = pendingRunner_ == 0 ? player_ : opponent_;
    auto& pursuer = pendingRunner_ == 0 ? opponent_ : player_;
    ImGui::Separator();
    ImGui::TextColored(tokens::Gold500,
        "Flee — %s has broken away. %s may pursue.", runner.name.c_str(), pursuer.name.c_str());
    const bool canCatch = session.combat().canCatchFleeing(runner, pursuer);
    if (canCatch) {
        ImGui::TextDisabled("Catch chance: %s. A caught escapee takes a guaranteed critical hit and the "
                            "fight resumes with a new round.",
            percent(session.combat().fleeCatchChance(runner, pursuer)).c_str());
    } else {
        ImGui::TextDisabled("%s is too fast to catch; pursuit will fail.", runner.name.c_str());
    }
    ImGui::BeginDisabled(!canCatch);
    if (ImGui::Button("Pursue", ImVec2(140.0f, 0.0f))) resolveFleePrompt(session, true);
    ImGui::EndDisabled();
    disabledTooltip("You are not fast enough to catch the runner.");
    ImGui::SameLine();
    if (ImGui::Button("Let escape", ImVec2(140.0f, 0.0f))) resolveFleePrompt(session, false);
}

void SparringScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }

    const auto& setup = session.sparringSetup();
    beginMainScreen("Sparring Grounds");
    pageHeader("Sparring", "Read the opponent, choose your intent, and resolve the exchange");
    const auto drawLogLines = [](const std::vector<LogLine>& lines) {
        for (const auto& line : lines) {
            const CombatLogStyle style = line.verboseTitle ? CombatLogStyle::VerboseTitle
                : line.verboseBody ? CombatLogStyle::VerboseBody
                : line.header ? CombatLogStyle::Header
                : line.failure ? CombatLogStyle::Failure : CombatLogStyle::Normal;
            combatLogLine(line.text, style);
        }
    };
    const bool boutActive = session.sparringBoutActive();
    ImGui::BeginDisabled(boutActive);
    const bool returnClicked = ImGui::Button("Return to World");
    const bool returnHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::SameLine();
    const bool menuClicked = ImGui::Button("Main Menu");
    const bool menuHovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    ImGui::EndDisabled();
    bool stopSparringClicked = false;
    if (setup.valid && !setup.duel) {
        ImGui::SameLine();
        stopSparringClicked = ImGui::Button("Stop sparring");
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("End this instructor session immediately and return to the world.");
    }
    if (boutActive && (returnHovered || menuHovered))
        ImGui::SetTooltip("Finish the bout before leaving — or use Stop sparring.");
    if (stopSparringClicked) {
        session.clearSparringSetup();
        initialized_ = false;
        screen = app::AppScreen::World;
        ImGui::End();
        return;
    }
    if (returnClicked || menuClicked) {
        session.clearSparringSetup();
        screen = returnClicked ? app::AppScreen::World : app::AppScreen::MainMenu;
        ImGui::End();
        return;
    }
    ImGui::Separator();
    if (!setup.valid) {
        ImGui::TextDisabled("No arena trainer is selected. Return to the World and visit a training arena.");
        ImGui::End();
        return;
    }
    const auto* style = session.data().combatStyle(setup.styleId);
    ImGui::TextColored(tokens::Gold500, "%s — %s",
        setup.fightingGroup.c_str(), setup.trainerName.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %s | trainer rank %d", style ? style->name.c_str() : setup.styleId.c_str(),
        setup.trainerStyleLevel);
    if (style) {
        const int level = session.combatStyles().levelFor(session.character(), style->id);
        const double experience = session.combatStyles().experienceFor(session.character(), style->id);
        const auto* current = session.combatStyles().levelEntry(*style, level);
        const auto* next = session.combatStyles().levelEntry(*style, level + 1);
        const double currentThreshold = current ? current->experienceRequired : 0.0;
        const double nextThreshold = next ? next->experienceRequired : currentThreshold;
        const float progress = next && nextThreshold > currentThreshold
            ? static_cast<float>(std::clamp((experience - currentThreshold) /
                (nextThreshold - currentThreshold), 0.0, 1.0)) : 1.0f;
        ImGui::Text("Your %s rank: %d — %s", style->name.c_str(), level,
            current ? current->name.c_str() : "Untrained");
        ImGui::SameLine();
        ImGui::ProgressBar(progress, ImVec2(180.0f, 0.0f), "");
        ImGui::SameLine();
        ImGui::TextDisabled("%.0f XP", experience);
    }
    // Encounter depth preview: terrain/weather and formation modifiers come from
    // the same encounter layer used by group battles.
    const auto& worldState = session.state();
    std::string encounterTerrain = "arena";
    if (!worldState.currentLocationId.empty()) {
        if (const auto* location = session.playerLocation()) encounterTerrain = location->kind;
    } else if (worldState.inLocalArea) {
        encounterTerrain = session.localArea().layer == "cave"
            ? "cave" : session.currentBiomeId();
    }
    const std::string encounterWeather = [&] {
        const auto pulse = worldState.townPulse.find(worldState.currentTownId);
        return pulse != worldState.townPulse.end() && !pulse->second.weatherKind.empty()
            ? pulse->second.weatherKind : std::string{"clear"};
    }();
    static const char* formationIds[] = {"none", "phalanx", "wedge", "circle", "skirmish"};
    static const char* formationLabels[] = {"None", "Phalanx (guards backline, x0.95)",
        "Wedge (x1.10 damage)", "Circle (guards backline, x0.90)", "Skirmish (x1.05)"};
    groupFormationIndex_ = std::clamp(groupFormationIndex_, 0, 4);
    const std::string formation = formationIds[groupFormationIndex_];
    const double terrainModifier = systems::EncounterEngine::defaultTerrainModifier(
        encounterTerrain, encounterWeather);
    ImGui::TextDisabled("Encounter conditions: terrain %s, weather %s (x%.2f) | formation x%.2f",
        encounterTerrain.c_str(), encounterWeather.c_str(), terrainModifier,
        systems::EncounterEngine::formationDamageMultiplier(formation));
    ImGui::SetNextItemWidth(300.0f);
    ImGui::Combo("Group formation##sparring-formation", &groupFormationIndex_,
        formationLabels, IM_ARRAYSIZE(formationLabels));
    ImGui::SameLine();
    ImGui::SetNextItemWidth(100.0f);
    ImGui::InputInt("Enemies##sparring-group-count", &groupEnemyCount_);
    groupEnemyCount_ = std::clamp(groupEnemyCount_, 1, 4);
    ImGui::SameLine();
    if (ImGui::Button("Run group sparring drill##sparring-group")) {
        systems::EncounterSetup encounter;
        encounter.archetype = "sparring";
        encounter.terrain = encounterTerrain;
        encounter.weather = encounterWeather;
        encounter.playerFormation = formation;
        encounter.enemyFormation = "none";
        encounter.lethal = false;
        encounter.seed = systems::ItemCatalog::stableHash("group-spar|" +
            setup.trainerId + "|" + std::to_string(worldState.world.day) + "|" +
            std::to_string(groupEnemyCount_) + "|" + formation);
        core::Character base = opponentCharacter_ != nullptr
            ? *opponentCharacter_ : session.character();
        for (int i = 0; i < groupEnemyCount_; ++i) {
            systems::EncounterUnitInput enemy;
            enemy.character = base;
            enemy.character.name = "Sparring Partner " + std::string(1, static_cast<char>('A' + i));
            enemy.archetype = "sparring";
            encounter.enemies.push_back(std::move(enemy));
        }
        const auto outcome = session.resolveGroupEncounter(encounter);
        log("Group sparring drill (" + std::to_string(groupEnemyCount_) + " partners, " +
            std::string(formationIds[groupFormationIndex_]) + ", terrain x" +
            std::to_string(terrainModifier) + ")", false, true);
        for (const auto& line : outcome.log) log(line);
        if (outcome.nonLethalYield || outcome.playerWon)
            log("Drill ended after " + std::to_string(outcome.rounds) +
                " round(s): practice yielded without lethal injury or loot.");
        else
            log("Drill ended after " + std::to_string(outcome.rounds) +
                " round(s): you were overrun and withdrew.", true);
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Nonlethal multi-unit sparring using the real formation, terrain, "
            "boss-phase, and morale rules. No loot or lethal injuries are awarded.");

    const std::string signature = setup.trainerId + "|" + setup.styleId;
    if (!initialized_ || setupSignature_ != signature) {
        initialized_ = true;
        setupSignature_ = signature;
        reset(session);
    }
    if (!duelActive_) {
        if (ImGui::Button("Restart bout")) reset(session);
        ImGui::SameLine();
    }
    ImGui::Checkbox("Show raw post-mitigation damage", &showRawDamage_);
    ImGui::SameLine();
    ImGui::Checkbox("Intent hints", &session.state().showIntentHints);
    ImGui::SameLine();
    ImGui::Checkbox("Verbose combat log", &session.state().verboseCombatLog);
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Show detailed damage, defense, reaction, armor, momentum, and state calculations in the combat log.");

    if (duelActive_ && duelFinished_) {
        session.clearSparringSetup();
        screen = app::AppScreen::World;
        ImGui::End();
        return;
    }
    if (!active_) {
        ImGui::Separator();
        ImGui::TextDisabled("The bout is over. Restart to spar again.");
        ImGui::Separator();
        beginPanel("sparring-log", "Combat log", ImVec2(0.0f, 170.0f), true);
        drawLogLines(log_);
        endPanel();
        ImGui::End();
        return;
    }

    // Everything below scrolls on very short windows so the actions and log can
    // always be reached, even with large text scales.
    ImGui::BeginChild("##sparring-page", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_None, ImGuiWindowFlags_None);


    const auto perception = session.perception().evaluate(session.character(),
        player_.powerRating, opponent_);
    const auto compactBar = [](const char* label, double current, double maximum,
                               const ImVec4& color) {
        const float fraction = maximum > 0.0
            ? static_cast<float>(std::clamp(current / maximum, 0.0, 1.0)) : 0.0f;
        char values[48];
        std::snprintf(values, sizeof(values), "%.0f/%.0f", current, maximum);
        const float valueWidth = ImGui::CalcTextSize(values).x;
        ImGui::TextDisabled("%s", label);
        ImGui::SameLine();
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, color);
        ImGui::ProgressBar(fraction,
            ImVec2(-(valueWidth + ImGui::GetStyle().ItemSpacing.x * 2.0f), 8.0f), "");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextDisabled("%s", values);
    };
    const auto drawInjured = [](const core::Combatant& fighter, bool hideFull) {
        std::string text;
        int shown = 0;
        for (const auto& [id, health] : fighter.anatomyHealth) {
            const double maximum = fighter.anatomyMaximumHealth.contains(id)
                ? std::max(0.001, fighter.anatomyMaximumHealth.at(id)) : 100.0;
            if (hideFull && health >= maximum) continue;
            if (health / maximum >= 0.90) continue;
            if (shown >= 4) break;
            const auto name = fighter.anatomyNames.find(id);
            if (!text.empty()) text += " | ";
            text += (name == fighter.anatomyNames.end() ? id : name->second) + " " +
                std::to_string(static_cast<int>(std::lround(100.0 * health / maximum))) + "%";
            ++shown;
        }
        if (text.empty()) ImGui::TextDisabled("Anatomy: intact");
        else ImGui::TextColored(tokens::Warning, "Injured: %s", text.c_str());
    };
    if (ImGui::BeginTable("sparring-status", 2,
            ImGuiTableFlags_Borders | ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(flashPlayer_ > 0.0f ? tokens::Cinnabar : tokens::Gold300,
            "%s", player_.name.c_str());
        compactBar("Physical", player_.physicalHp, player_.maximumPhysicalHp, tokens::Cinnabar);
        compactBar("Soul", player_.soulHp, player_.maximumSoulHp, tokens::Gold500);
        ImGui::TextDisabled("Stamina %.0f | Qi %.1f | Momentum %.1f",
            player_.physicalStamina, player_.sharedCurrentQi ? *player_.sharedCurrentQi : 0.0,
            player_.momentum);
        if (!player_.armorLayers.empty()) {
            std::string armor;
            for (const auto& layer : player_.armorLayers) {
                if (!armor.empty()) armor += " | ";
                armor += layer.slot + " " + std::to_string(layer.durability) + "/" +
                    std::to_string(layer.maximumDurability);
            }
            ImGui::TextDisabled("Armor: %s", armor.c_str());
        }
        drawInjured(player_, false);
        if (ImGui::TreeNodeEx("Full anatomy##player-anatomy",
                ImGuiTreeNodeFlags_SpanAvailWidth)) {
            if (ImGui::BeginTable("player-anatomy-health", 3,
                    ImGuiTableFlags_SizingStretchSame)) {
                int partIndex = 0;
                for (const auto& [id, health] : player_.anatomyHealth) {
                    if (partIndex % 3 == 0) ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    const double maximum = player_.anatomyMaximumHealth.contains(id)
                        ? std::max(0.001, player_.anatomyMaximumHealth.at(id)) : 100.0;
                    const float fraction = static_cast<float>(
                        std::clamp(health / maximum, 0.0, 1.0));
                    const auto name = player_.anatomyNames.find(id);
                    ImGui::TextDisabled("%s %.0f%%", name == player_.anatomyNames.end()
                        ? id.c_str() : name->second.c_str(), fraction * 100.0);
                    ImGui::ProgressBar(fraction, ImVec2(-1.0f, 5.0f), "");
                    ++partIndex;
                }
                ImGui::EndTable();
            }
            ImGui::TreePop();
        }
        ImGui::TableNextColumn();
        ImGui::TextColored(flashOpponent_ > 0.0f ? tokens::Gold300 : tokens::Cinnabar,
            "%s", opponent_.name.c_str());
        if (perception.seeEnemyHp) {
            compactBar("Physical", opponent_.physicalHp,
                opponent_.maximumPhysicalHp, tokens::Cinnabar);
            compactBar("Soul", opponent_.soulHp,
                opponent_.maximumSoulHp, tokens::Gold500);
        } else {
            ImGui::TextDisabled("Physical: concealed");
            ImGui::TextDisabled("Soul: concealed");
        }
        ImGui::TextDisabled("Stamina %.0f | Momentum %.1f | Qi %s",
            opponent_.physicalStamina, opponent_.momentum,
            perception.seeMagicalDetails ? std::to_string(opponentQi_).c_str() : "concealed");
        if (!opponent_.armorLayers.empty()) {
            std::string armor;
            for (const auto& layer : opponent_.armorLayers) {
                if (!armor.empty()) armor += " | ";
                armor += layer.slot + " " + std::to_string(layer.durability) + "/" +
                    std::to_string(layer.maximumDurability);
            }
            ImGui::TextDisabled("Armor: %s", armor.c_str());
        }
        if (!perception.outclassed) {
            drawInjured(opponent_, true);
            if (!lastHitNode_.empty() &&
                ImGui::GetTime() - lastHitTime_ < 1.5) {
                const auto node = opponent_.anatomyNames.find(lastHitNode_);
                ImGui::SameLine();
                ImGui::TextColored(tokens::Gold300, "Last hit: %s",
                    node == opponent_.anatomyNames.end()
                        ? lastHitNode_.c_str() : node->second.c_str());
            }
            if (ImGui::TreeNodeEx("Full anatomy##opponent-anatomy",
                    ImGuiTreeNodeFlags_SpanAvailWidth)) {
                if (ImGui::BeginTable("opponent-anatomy-health", 3,
                        ImGuiTableFlags_SizingStretchSame)) {
                    int partIndex = 0;
                    for (const auto& [id, health] : opponent_.anatomyHealth) {
                        const bool internal = opponent_.anatomyInternal.contains(id) &&
                            opponent_.anatomyInternal.at(id);
                        if (internal && !perception.seeInternalAnatomy) continue;
                        if (!internal && !perception.seeExternalAnatomy && health >=
                            (opponent_.anatomyMaximumHealth.contains(id)
                                ? opponent_.anatomyMaximumHealth.at(id) : 100.0)) continue;
                        if (partIndex % 3 == 0) ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        const double maximum = opponent_.anatomyMaximumHealth.contains(id)
                            ? std::max(0.001, opponent_.anatomyMaximumHealth.at(id)) : 100.0;
                        const float fraction = static_cast<float>(
                            std::clamp(health / maximum, 0.0, 1.0));
                        const auto name = opponent_.anatomyNames.find(id);
                        ImGui::TextDisabled("%s %.0f%%", name == opponent_.anatomyNames.end()
                            ? id.c_str() : name->second.c_str(), fraction * 100.0);
                        ImGui::ProgressBar(fraction, ImVec2(-1.0f, 5.0f), "");
                        ++partIndex;
                    }
                    ImGui::EndTable();
                }
                ImGui::TreePop();
            }
        }
        ImGui::EndTable();
    }
    {
        const double fasterSpeed = std::max(player_.speed, opponent_.speed);
        const double slowerSpeed = std::max(0.01, std::min(player_.speed, opponent_.speed));
        const int playerExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            player_.speed, opponent_.speed, session.balance().combat.maxExtraTurns);
        const int opponentExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            opponent_.speed, player_.speed, session.balance().combat.maxExtraTurns);
        ImGui::TextDisabled("Round speed: you %.2f | opponent %.2f | ratio %.2fx | "
            "extra attacks: you %d / opponent %d",
            player_.speed, opponent_.speed, fasterSpeed / slowerSpeed,
            playerExtra, opponentExtra);
        if (phase_ == Phase::Phase2 && chainAttackTotal_ > 1) {
            ImGui::TextDisabled("Pending chain: strike %d of %d (Attack Through only on final strike).",
                chainAttackIndex_, chainAttackTotal_);
        }
    }
    drawCombatFeedback();

    // The status strip occupies the left half of the top workspace.  The right
    // side starts at the top of that strip, so the combat-log panel can use
    // the height that the old full-width strip left behind.
    const float remaining = ImGui::GetContentRegionAvail().y;
    const float arenaHeight = std::max(140.0f, remaining - 2.0f);
    const float columnGap = ImGui::GetStyle().ItemSpacing.x;
    const float leftWidth = std::max(180.0f,
        (ImGui::GetContentRegionAvail().x - columnGap) * 0.5f);
    const float panel1Height = 56.0f;

    ImGui::BeginChild("##sparring-left-column", ImVec2(leftWidth, arenaHeight),
        ImGuiChildFlags_None);
    ImGui::BeginChild("##sparring-status-panel", ImVec2(0.0f, panel1Height),
        ImGuiChildFlags_Borders);
    if (session.state().showIntentHints && active_ && phase_ == Phase::Phase1) {
        if (intentHintRound_ != round_) {
            intentHintRound_ = round_;
            intentHintAction_ = aiAction(session, opponent_);
        }
        systems::IntentAction predicted;
        predicted.fleeing = intentHintAction_.kind == ActionKind::Flee;
        predicted.defending = intentHintAction_.kind == ActionKind::DefensiveTechnique ||
            intentHintAction_.reaction == core::CombatAction::Defend;
        predicted.attacking = !predicted.defending && !predicted.fleeing;
        if (intentHintAction_.technique != nullptr) {
            predicted.techniqueName = intentHintAction_.technique->name;
            const core::Character& owner =
                opponentCharacter_ ? *opponentCharacter_ : session.character();
            const auto skill = session.combatSkill(owner, *intentHintAction_.technique);
            predicted.qiCost = skill.qiCost;
            predicted.speed = skill.speed;
        }
        const systems::IntentReadEngine reader(session.balance());
        const auto hint = reader.read(session.character(), opponent_, predicted);
        const std::string text = reader.describe(hint, predicted);
        if (hint.tier >= 3)
            ImGui::PushStyleColor(ImGuiCol_Text, tokens::Gold500);
        ImGui::TextWrapped("%s", text.c_str());
        if (hint.tier >= 3)
            ImGui::PopStyleColor();
    }
    ImGui::EndChild();

    ImGui::BeginChild("##sparring-actions", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_Borders);

    const float pinHeight = ImGui::GetFrameHeightWithSpacing() +
        ImGui::GetStyle().ItemSpacing.y * 2.0f;
    ImGui::BeginChild("##sparring-action-scroll", ImVec2(0.0f, -pinHeight),
        ImGuiChildFlags_None, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if (phase_ == Phase::Phase1) {
        const char* intents[] = {"Attack", "Defend", "Flee"};
        int intentIndex = intent_ == Intent::Attack ? 0 : intent_ == Intent::Defend ? 1 : 2;
        ImGui::SetNextItemWidth(150.0f);
        if (ImGui::Combo("Intent", &intentIndex, intents, IM_ARRAYSIZE(intents))) {
            intent_ = intentIndex == 0 ? Intent::Attack : intentIndex == 1 ? Intent::Defend : Intent::Flee;
        }

        const auto drawOptions = [&session, &perception](const char* label, int& index,
                                                          const std::vector<ActionOption>& options) {
            std::vector<const char*> names;
            names.reserve(options.size());
            for (const auto& option : options) names.push_back(option.label.c_str());
            index = std::clamp(index, 0, static_cast<int>(options.size()) - 1);
            ImGui::SetNextItemWidth(320.0f);
            ImGui::Combo(label, &index, names.data(), static_cast<int>(names.size()));
            const auto& option = options[static_cast<std::size_t>(index)];
            if (!option.technique) {
                ImGui::TextDisabled("Unarmed natural attack/defense.");
                return;
            }
            const auto& technique = *option.technique;
            if (option.unavailable)
                ImGui::TextColored(tokens::Cinnabar, "Unavailable: %s",
                    option.unavailableReason.c_str());
            ImGui::TextWrapped("%s", technique.description.c_str());
            if (!perception.seeTechniqueDetails) {
                ImGui::TextDisabled("%s | analysis requires higher Insight", technique.role.c_str());
                return;
            }
            const auto skill = session.combatSkill(session.character(), technique);
            const auto mastery = session.techniques().masteryFor(session.character(), technique);
            if (perception.seeMagicalDetails)
                ImGui::TextDisabled("%s | Qi %.3f | Stamina %.1f | Speed %.2f | Mastery Lv %d | Rank %d",
                    technique.role.c_str(), skill.qiCost, skill.staminaCost, skill.speed,
                    mastery.masteryLevel, mastery.rank);
            else
                ImGui::TextDisabled("%s | Qi concealed | Stamina %.1f | Speed %.2f | Mastery Lv %d | Rank %d",
                    technique.role.c_str(), skill.staminaCost, skill.speed,
                    mastery.masteryLevel, mastery.rank);
            const double masteryNext = session.techniques().experienceToNextLevel(
                session.character(), mastery, technique.maxLevel);
            if (masteryNext > 0.0)
                ImGui::TextDisabled("Mastery XP %.1f / %.1f", mastery.masteryExperience, masteryNext);
            else
                ImGui::TextDisabled("Mastery: maximum level");
            ImGui::SameLine();
            if (technique.role == "offense")
                ImGui::TextDisabled(" | Effective damage: %.2f physical / %.2f soul", skill.physicalDamage,
                    skill.soulDamage);
            else
                ImGui::TextDisabled(" | Effective defense: %.2f physical / %.2f soul", skill.physicalDefense,
                    skill.soulDefense);
            const double environment = session.skillEnvironmentFactor(technique);
            if (std::abs(environment - 1.0) > 0.01)
                ImGui::TextDisabled("Environment multiplier: x%.2f", environment);
            if (!skill.anatomyUsable)
                ImGui::TextColored(tokens::Cinnabar, "%s",
                    skill.anatomyBlockReason.c_str());
            const auto rates = systems::techniqueXpRatesText(session.data(), technique);
        };

        if (intent_ == Intent::Attack) {
            drawOptions("##", attackIndex_, attackActions_);
            if (!targetNodeIds_.empty()) {
                targetNodeIndex_ = std::clamp(targetNodeIndex_, 0,
                    static_cast<int>(targetNodeIds_.size()) - 1);
                std::vector<const char*> targetNames;
                targetNames.reserve(targetNodeNames_.size());
                for (const auto& name : targetNodeNames_) targetNames.push_back(name.c_str());
                ImGui::SetNextItemWidth(320.0f);
                if (ImGui::Combo("Body part", &targetNodeIndex_, targetNames.data(),
                    static_cast<int>(targetNames.size()))) {
                    player_.targetAnatomy = targetNodeIds_[static_cast<std::size_t>(targetNodeIndex_)];
                }
                ImGui::SameLine();
                if (ImGui::Button("Auto target")) {
                    const auto recommended = session.combat().recommendedAnatomyTarget(opponent_);
                    if (!recommended.empty()) {
                        player_.targetAnatomy = recommended;
                        for (std::size_t i = 0; i < targetNodeIds_.size(); ++i)
                            if (targetNodeIds_[i] == recommended) targetNodeIndex_ = static_cast<int>(i);
                    }
                }
                if (session.combat().isAimableAnatomyTarget(opponent_, player_.targetAnatomy)) {
                    const auto node = opponent_.anatomyNames.find(player_.targetAnatomy);
                    const char* targetName = node == opponent_.anatomyNames.end()
                        ? player_.targetAnatomy.c_str() : node->second.c_str();
                    if (!perception.seeTechniqueDetails) {
                        ImGui::TextDisabled("Target: %s | deeper analysis requires higher Insight",
                            targetName);
                    } else {
                        const double chance = session.combat().targetedHitChance(
                            player_, opponent_, player_.targetAnatomy);
                        const double speed = session.combat().targetingSpeedMultiplier(
                            opponent_, player_.targetAnatomy);
                        const auto damage = opponent_.anatomyTargetDamageMultiplier.find(
                            player_.targetAnatomy);
                        const bool critical = opponent_.anatomyCritical.contains(
                            player_.targetAnatomy) && opponent_.anatomyCritical.at(
                            player_.targetAnatomy);
                        ImGui::TextDisabled("Target: %s | Hit %.1f%% | Speed x%.2f | Damage x%.2f%s",
                            targetName, chance * 100.0, speed,
                            damage == opponent_.anatomyTargetDamageMultiplier.end()
                                ? 1.0 : damage->second,
                            critical ? " | CRITICAL" : "");
                    }
                } else {
                    ImGui::TextDisabled("Choose a physical body part of the opponent.");
                }
            } else {
                ImGui::TextDisabled("The opponent has no physical anatomy targets.");
            }
        } else if (intent_ == Intent::Defend) {
            drawOptions("##", defenseIndex_, defenseActions_);
        } else {
            ImGui::TextDisabled("Speed-based escape. The opponent chooses whether to pursue. A caught escapee "
                                "takes a critical hit and the fight resumes with a new round.");
        }

    } else if (phase_ == Phase::Phase2) {
        drawPhase2Panel(session);
    } else {
        drawFleePanel(session);
    }
    ImGui::EndChild();

    if (phase_ == Phase::Phase1 &&
        ImGui::Button("Resolve exchange", ImVec2(180.0f, 0.0f)))
        resolvePhase1(session);

    ImGui::EndChild();
    ImGui::EndChild();

    ImGui::SameLine(0.0f, columnGap);
    ImGui::BeginChild("##sparring-log-live", ImVec2(0.0f, arenaHeight),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    sectionHeader("Combat log");
    const float logHeight = std::max(60.0f, ImGui::GetContentRegionAvail().y - 8.0f);
    ImGui::BeginChild("##sparring-log-scroll", ImVec2(0.0f, logHeight),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_AlwaysVerticalScrollbar);
    drawLogLines(log_);
    if (scrollLog_) {
        ImGui::SetScrollHereY(1.0f);
        scrollLog_ = false;
    }
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::EndChild();
    ImGui::End();
}

} // namespace terra::ui
