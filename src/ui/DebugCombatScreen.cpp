#include "DebugCombatScreen.h"

#include "Theme.h"
#include "components/CombatWidgets.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include "systems/AnatomyOutput.h"
#include "systems/AttributeProgressionEngine.h"
#include "systems/CombatAIEngine.h"
#include "systems/CombatSpeedRules.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <optional>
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
    return message.find("failed") != std::string::npos ||
        message.find("Failed") != std::string::npos ||
        message.find("unavailable") != std::string::npos ||
        message.find("insufficient") != std::string::npos ||
        message.find("not met") != std::string::npos;
}
} // namespace

void DebugCombatScreen::ensureInitialized(app::GameSession& session) {
    if (initialized_) return;
    initialized_ = true;
    buildActions(session);
    resetFighters(session);
}

void DebugCombatScreen::buildActions(const app::GameSession& session) {
    attackActions_.clear();
    defenseActions_.clear();
    weaponBasics_.clear();
    weaponBasics_.reserve(8);
    if (session.hasCharacter()) {
        for (const auto& basic : session.weaponBasicTechniques(session.character())) {
            weaponBasics_.push_back(basic);
            attackActions_.push_back({"Attack: " + weaponBasics_.back().name,
                ActionKind::OffensiveTechnique, core::CombatAction::Attack,
                &weaponBasics_.back()});
        }
    }

    for (const auto& technique : session.data().techniques()) {
        if (technique.role == "offense") {
            attackActions_.push_back({"Attack: " + technique.name, ActionKind::OffensiveTechnique,
                core::CombatAction::Attack, &technique});
        } else if ((technique.role == "defense" || technique.role == "movement") &&
                   technique.defenseKind != "parry" && technique.defenseKind != "evade") {
            defenseActions_.push_back({(technique.role == "movement" ? "Move: " : "Defend: ") +
                technique.name, ActionKind::DefensiveTechnique,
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

void DebugCombatScreen::resetFighters(app::GameSession& session) {
    session.progression().beginCombatEncounter();
    fighterA_ = core::Combatant{};
    fighterA_.name = "Fighter A";
    fighterA_.physicalHp = fighterA_.maximumPhysicalHp = 100.0;
    fighterA_.soulHp = fighterA_.maximumSoulHp = 100.0;
    fighterA_.bodyDefense = 5.0;
    fighterA_.soulDefense = 5.0;
    fighterA_.strength = 5.0;
    fighterA_.dexterity = 5.0;
    fighterA_.speed = 5.0;
    fighterA_.physicalStamina = fighterA_.maximumPhysicalStamina = 100.0;
    fighterA_.qiRecoveryPerRound = 1.0;
    fighterA_.targetAnatomy = "torso";
    qiA_ = maxQiA_ = 10.0;

    if (session.hasCharacter()) {
        fighterA_ = session.derived().makeCombatant(session.character(), "Fighter A");
        session.equipment().applyArmor(session.character(), fighterA_);
        qiA_ = session.character().cultivation.currentQi;
        maxQiA_ = std::max(1.0, session.character().cultivation.maximumQi);
    }
    fighterA_.alive = true;
    fighterA_.staggeredTurns = 0;
    fighterA_.momentum = 0.0;
    fighterA_.sharedCurrentQi = &qiA_;
    divineSenseA_ = 100.0;
    fighterA_.sharedDivineSense = &divineSenseA_;

    fighterB_ = fighterA_;
    fighterB_.name = "Fighter B";
    qiB_ = qiA_;
    maxQiB_ = maxQiA_;
    fighterB_.sharedCurrentQi = &qiB_;
    divineSenseB_ = 100.0;
    fighterB_.sharedDivineSense = &divineSenseB_;
    if (!session.combat().isAimableAnatomyTarget(fighterA_, fighterA_.targetAnatomy))
        fighterA_.targetAnatomy = session.combat().deterministicAnatomyTarget(fighterA_);
    if (!session.combat().isAimableAnatomyTarget(fighterB_, fighterB_.targetAnatomy))
        fighterB_.targetAnatomy = session.combat().deterministicAnatomyTarget(fighterB_);
    rebuildTargetLists();

    std::snprintf(nameA_, sizeof(nameA_), "%s", fighterA_.name.c_str());
    std::snprintf(nameB_, sizeof(nameB_), "%s", fighterB_.name.c_str());
    std::snprintf(targetA_, sizeof(targetA_), "%s", fighterA_.targetAnatomy.c_str());
    std::snprintf(targetB_, sizeof(targetB_), "%s", fighterB_.targetAnatomy.c_str());
    intentA_ = intentB_ = Intent::Attack;
    attackIndexA_ = attackIndexB_ = 0;
    defenseIndexA_ = defenseIndexB_ = 0;
    phase2Index_ = 0;
    aiTierA_ = static_cast<int>(fighterA_.aiTier);
    aiTierB_ = static_cast<int>(fighterB_.aiTier);
    round_ = 1;
    phase_ = Phase::Phase1;
    pendingFaster_ = pendingSlower_ = pendingRunner_ = -1;
    pendingSlowerAI_ = false;
    chainAttackIndex_ = chainAttackTotal_ = 1;
    encounterOver_ = false;
    scrollLog_ = true;
    logLines_.clear();
    pendingVerbose_.clear();
    log("=== Combat sandbox initialized ===", false, true);
    log("Phase 1: each fighter selects Attack, Defend, or Flee, with separate attack and defense "
        "technique picks. If both attack, the faster side's chain prompts a separate Phase 2 "
        "reaction for every attack.");
}

void DebugCombatScreen::rebuildTargetLists() {
    auto build = [](const core::Combatant& target, std::vector<std::string>& ids,
                    std::vector<std::string>& names) {
        ids.clear();
        names.clear();
        for (const auto& [id, health] : target.anatomyHealth) {
            (void)health;
            if (target.anatomySoulNodes.contains(id) && target.anatomySoulNodes.at(id)) continue;
            ids.push_back(id);
        }
        std::sort(ids.begin(), ids.end());
        for (const auto& id : ids) {
            const auto name = target.anatomyNames.find(id);
            names.push_back(name == target.anatomyNames.end() ? id : name->second);
        }
    };
    build(fighterB_, targetIdsA_, targetNamesA_);
    build(fighterA_, targetIdsB_, targetNamesB_);
    targetIndexA_ = 0;
    targetIndexB_ = 0;
    for (std::size_t i = 0; i < targetIdsA_.size(); ++i)
        if (targetIdsA_[i] == fighterA_.targetAnatomy) targetIndexA_ = static_cast<int>(i);
    for (std::size_t i = 0; i < targetIdsB_.size(); ++i)
        if (targetIdsB_[i] == fighterB_.targetAnatomy) targetIndexB_ = static_cast<int>(i);
}

void DebugCombatScreen::log(const std::string& line, bool failure, bool header) {
    logLines_.push_back({line, failure, header, false, false});
    scrollLog_ = true;
}

void DebugCombatScreen::logVerboseBlock(const std::string& detail) {
    std::istringstream stream(detail);
    std::string line;
    bool first = true;
    while (std::getline(stream, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty()) continue;
        logLines_.push_back({line, false, false, first, !first});
        first = false;
    }
    if (!first) scrollLog_ = true;
}

void DebugCombatScreen::scrollToBottom() {
    scrollLog_ = true;
}

bool DebugCombatScreen::isOffensive(const ActionOption& option) const {
    return option.kind == ActionKind::OffensiveTechnique;
}

std::string DebugCombatScreen::attackOutcome(const core::CombatResult& result) {
    if (result.message.find("unavailable") != std::string::npos ||
        result.message.find("No attack") != std::string::npos)
        return "failed";
    if (result.physicalDamage + result.soulDamage > 0.0) return "landed";
    return "mitigated";
}

core::CombatSkill DebugCombatScreen::skillFrom(const app::GameSession& session,
                                               const registry::TechniqueDefinition& technique) const {
    auto skill = session.combatSkill(session.character(), technique);
    skill.quickDefenseAttributeRequirement = session.balance().combat.quickDefenseDexRatio;
    return skill;
}

DebugCombatScreen::ActionOption DebugCombatScreen::aiAction(app::GameSession& session,
                                                            const core::Combatant& fighter) const {
    std::vector<core::CombatSkill> skills;
    std::vector<ActionOption> options;
    for (const auto* list : {&attackActions_, &defenseActions_}) {
        for (const auto& option : *list) {
            if (!option.technique) continue;
            const auto skill = skillFrom(session, *option.technique);
            if (!session.combat().canAfford(fighter, skill)) continue;
            skills.push_back(skill);
            options.push_back(option);
        }
    }
    if (skills.empty()) return attackActions_.front();
    const double currentQi = fighter.sharedCurrentQi ? *fighter.sharedCurrentQi : 0.0;
    const auto choice = systems::CombatAIEngine::chooseAction(skills, fighter.aiTier, currentQi,
        fighter.physicalStamina);
    if (!choice.valid) return attackActions_.front();
    for (std::size_t i = 0; i < skills.size(); ++i) {
        if (skills[i].id == choice.skill.id) return options[i];
    }
    return attackActions_.front();
}

DebugCombatScreen::ActionOption DebugCombatScreen::actionFor(int fighterIndex) const {
    const Intent intent = fighterIndex == 0 ? intentA_ : intentB_;
    if (intent == Intent::Flee) {
        return {"Flee", ActionKind::Flee, core::CombatAction::Flee, nullptr};
    }
    if (intent == Intent::Defend) {
        const int index = std::clamp(fighterIndex == 0 ? defenseIndexA_ : defenseIndexB_, 0,
            static_cast<int>(defenseActions_.size()) - 1);
        return defenseActions_[static_cast<std::size_t>(index)];
    }
    const int index = std::clamp(fighterIndex == 0 ? attackIndexA_ : attackIndexB_, 0,
        static_cast<int>(attackActions_.size()) - 1);
    return attackActions_[static_cast<std::size_t>(index)];
}

void DebugCombatScreen::drawActionCombo(const char* label, int& actionIndex,
                                        const std::vector<ActionOption>& options) {
    std::vector<const char*> labels;
    labels.reserve(options.size());
    for (const auto& action : options) labels.push_back(action.label.c_str());
    if (actionIndex < 0 || actionIndex >= static_cast<int>(options.size())) actionIndex = 0;
    ImGui::Combo(label, &actionIndex, labels.data(), static_cast<int>(labels.size()));
}

void DebugCombatScreen::drawActionDetails(const app::GameSession& session, const ActionOption& option) const {
    if (option.kind == ActionKind::Flee) {
        ImGui::TextDisabled("Speed-based escape. The opponent chooses whether to pursue. A caught escapee "
                            "takes a critical hit and the fight resumes with a new round.");
        return;
    }
    if (!option.technique) {
        ImGui::TextDisabled("No technique selected.");
        return;
    }

    const auto& technique = *option.technique;
    const auto skill = session.combatSkill(session.character(), technique);
    const auto mastery = session.techniques().masteryFor(session.character(), technique);
    ImGui::TextWrapped("%s", technique.description.c_str());
    ImGui::TextDisabled("%s | Qi %.3f | Stamina %.1f | Speed %.2f | Mastery Lv %d | Rank %d",
        technique.role.c_str(), skill.qiCost, skill.staminaCost, skill.speed,
        mastery.masteryLevel, mastery.rank);
    const double masteryNext = session.techniques().experienceToNextLevel(
        session.character(), mastery, technique.maxLevel);
    if (masteryNext > 0.0)
        ImGui::TextDisabled("Mastery XP %.1f / %.1f", mastery.masteryExperience, masteryNext);
    else
        ImGui::TextDisabled("Mastery: maximum level");
    if (technique.role == "offense")
        ImGui::TextDisabled("Effective damage: %.2f physical / %.2f soul", skill.physicalDamage,
            skill.soulDamage);
    else
        ImGui::TextDisabled("Effective defense: %.2f physical / %.2f soul", skill.physicalDefense,
            skill.soulDefense);
    if (!skill.anatomyUsable)
        ImGui::TextColored(tokens::Cinnabar, "%s",
            skill.anatomyBlockReason.c_str());
    const auto rates = systems::techniqueXpRatesText(session.data(), technique);
    if (!rates.empty())
        ImGui::TextDisabled("Training rates: %s | successful use credits 1 h (cap %g h/attribute).",
            rates.c_str(), session.balance().cultivation.combatTechniqueXpAttributeHourCap);
}

void DebugCombatScreen::drawFighterPanel(const app::GameSession& session, const char* id,
                                         core::Combatant& fighter, Intent& intent,
                                         int& attackIndex, int& defenseIndex, bool& aiControlled,
                                         int& aiTier, char* nameBuffer, char* targetBuffer,
                                         double& qi, double& maximumQi, bool actionsLocked) {
    ImGui::PushID(id);
    ImGui::TextColored(tokens::Gold500, "%s", id);
    if (ImGui::InputText("Name", nameBuffer, 64)) {
        fighter.name = nameBuffer[0] == '\0' ? id : nameBuffer;
    }
    ImGui::Checkbox("AI controls this fighter", &aiControlled);
    const char* tiers[] = {"Novice", "Trained", "Tactical", "Genius"};
    if (ImGui::Combo("AI tier", &aiTier, tiers, IM_ARRAYSIZE(tiers)))
        fighter.aiTier = static_cast<core::CombatAITier>(aiTier);
    if (aiTier != 0)
        ImGui::TextDisabled("Only Novice behavior is implemented; higher tiers fall back to unarmed attack.");

    if (ImGui::CollapsingHeader("Combat stats", ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto drag = [](const char* label, double& value, double speed, double minimum, double maximum,
                             const char* format) {
            ImGui::DragScalar(label, ImGuiDataType_Double, &value, static_cast<float>(speed), &minimum,
                &maximum, format);
        };
        double minimum = 1.0;
        double maximum = 1.0e9;
        drag("Max Physical HP", fighter.maximumPhysicalHp, 5.0, minimum, maximum, "%.1f");
        minimum = 0.0; maximum = std::max(0.0, fighter.maximumPhysicalHp);
        drag("Physical HP", fighter.physicalHp, 5.0, minimum, maximum, "%.1f");
        minimum = 1.0; maximum = 1.0e9;
        drag("Max Soul HP", fighter.maximumSoulHp, 5.0, minimum, maximum, "%.1f");
        minimum = 0.0; maximum = std::max(0.0, fighter.maximumSoulHp);
        drag("Soul HP", fighter.soulHp, 5.0, minimum, maximum, "%.1f");
        minimum = 1.0; maximum = 1.0e9;
        drag("Max Stamina", fighter.maximumPhysicalStamina, 5.0, minimum, maximum, "%.1f");
        minimum = 0.0; maximum = std::max(0.0, fighter.maximumPhysicalStamina);
        drag("Stamina", fighter.physicalStamina, 5.0, minimum, maximum, "%.1f");
        minimum = 1.0; maximum = 1.0e9;
        drag("Max Qi", maximumQi, 1.0, minimum, maximum, "%.2f");
        minimum = 0.0; maximum = std::max(0.0, maximumQi);
        drag("Current Qi", qi, 0.5, minimum, maximum, "%.2f");

        ImGui::Separator();
        minimum = 0.0; maximum = 1.0e9;
        drag("Body Defense", fighter.bodyDefense, 0.5, minimum, maximum, "%.1f");
        drag("Soul Defense", fighter.soulDefense, 0.5, minimum, maximum, "%.1f");
        const double strengthBefore = fighter.strength;
        const double dexterityBefore = fighter.dexterity;
        drag("Strength", fighter.strength, 0.5, minimum, maximum, "%.1f");
        drag("Dexterity", fighter.dexterity, 0.5, minimum, maximum, "%.1f");
        if (fighter.strength != strengthBefore)
            systems::setCombatantMeanOutput(fighter, true, fighter.strength);
        if (fighter.dexterity != dexterityBefore)
            systems::setCombatantMeanOutput(fighter, false, fighter.dexterity);
        drag("Speed", fighter.speed, 0.5, minimum, maximum, "%.1f");
        drag("Momentum", fighter.momentum, 0.1, minimum, 1.0e9, "%.2f");
        drag("Qi Recovery / round", fighter.qiRecoveryPerRound, 0.1, minimum, 1.0e9, "%.3f");
        ImGui::InputInt("Staggered turns", &fighter.staggeredTurns);
        if (fighter.staggeredTurns < 0) fighter.staggeredTurns = 0;
        ImGui::Checkbox("Alive", &fighter.alive);
        if (ImGui::InputText("Target anatomy", targetBuffer, 32))
            fighter.targetAnatomy = targetBuffer[0] == '\0' ? std::string{"torso"} : targetBuffer;
        if (session.combat().isAimableAnatomyTarget(fighter, fighter.targetAnatomy)) {
            ImGui::TextDisabled("Target hit chance %.1f%% | speed x%.2f",
                session.combat().targetedHitChance(fighter, fighter, fighter.targetAnatomy) * 100.0,
                session.combat().targetingSpeedMultiplier(fighter, fighter.targetAnatomy));
        } else {
            ImGui::TextDisabled("Target is invalid; attacks will be rejected.");
        }
        if (ImGui::Button("Restore resources")) {
            fighter.physicalHp = fighter.maximumPhysicalHp;
            fighter.soulHp = fighter.maximumSoulHp;
            fighter.physicalStamina = fighter.maximumPhysicalStamina;
            qi = maximumQi;
            fighter.alive = true;
            fighter.momentum = 0.0;
            fighter.staggeredTurns = 0;
        }
    }

    ImGui::Separator();
    if (aiControlled) {
        ImGui::TextDisabled("Phase 1 action: chosen by AI when the phase resolves.");
    } else {
        ImGui::BeginDisabled(actionsLocked);
        const char* intents[] = {"Attack", "Defend", "Flee"};
        int intentIndex = intent == Intent::Attack ? 0 : intent == Intent::Defend ? 1 : 2;
        ImGui::SetNextItemWidth(150.0f);
        if (ImGui::Combo("Phase 1 intent", &intentIndex, intents, IM_ARRAYSIZE(intents))) {
            intent = intentIndex == 0 ? Intent::Attack : intentIndex == 1 ? Intent::Defend : Intent::Flee;
        }
        if (intent == Intent::Attack) {
            ImGui::PushItemWidth(-1.0f);
            drawActionCombo("Attack technique", attackIndex, attackActions_);
            ImGui::PopItemWidth();
            drawActionDetails(session, attackActions_[static_cast<std::size_t>(std::clamp(attackIndex, 0,
                static_cast<int>(attackActions_.size()) - 1))]);
        } else if (intent == Intent::Defend) {
            ImGui::PushItemWidth(-1.0f);
            drawActionCombo("Defense technique", defenseIndex, defenseActions_);
            ImGui::PopItemWidth();
            drawActionDetails(session, defenseActions_[static_cast<std::size_t>(std::clamp(defenseIndex, 0,
                static_cast<int>(defenseActions_.size()) - 1))]);
        } else {
            drawActionDetails(session, {"Flee", ActionKind::Flee, core::CombatAction::Flee, nullptr});
        }
        ImGui::EndDisabled();
        disabledTooltip("Actions are locked until the current phase resolves.");
    }

    ImGui::Separator();
    ImGui::TextDisabled("HP %.1f / %.1f | Soul %.1f / %.1f", fighter.physicalHp,
        fighter.maximumPhysicalHp, fighter.soulHp, fighter.maximumSoulHp);
    ImGui::TextDisabled("Stamina %.1f / %.1f | Qi %.2f / %.2f | Alive: %s", fighter.physicalStamina,
        fighter.maximumPhysicalStamina, qi, maximumQi, fighter.alive ? "yes" : "no");
    ImGui::TextDisabled("Body Def %.1f | Soul Def %.1f | Str %.1f | Dex %.1f | Speed %.1f | Momentum %.2f",
        fighter.bodyDefense, fighter.soulDefense, fighter.strength, fighter.dexterity, fighter.speed,
        fighter.momentum);
    for (const auto& layer : fighter.armorLayers)
        ImGui::TextDisabled("Armor %s: %d / %d", layer.slot.c_str(), layer.durability,
            layer.maximumDurability);
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, tokens::Gold500);
    for (const auto& [nodeId, health] : fighter.anatomyHealth) {
        const double maximum = fighter.anatomyMaximumHealth.contains(nodeId)
            ? std::max(0.001, fighter.anatomyMaximumHealth.at(nodeId)) : 100.0;
        const float fraction = static_cast<float>(std::clamp(health / maximum, 0.0, 1.0));
        const auto name = fighter.anatomyNames.find(nodeId);
        ImGui::TextDisabled("%s %.0f%%", name == fighter.anatomyNames.end()
            ? nodeId.c_str() : name->second.c_str(), fraction * 100.0);
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::ProgressBar(fraction, ImVec2(88.0f, 0.0f), "");
    }
    ImGui::PopStyleColor();
    ImGui::PopID();
}

void DebugCombatScreen::buildPhase2Options(bool allowAttackThrough) {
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

void DebugCombatScreen::drawPhase2Panel(app::GameSession& session) {
    if (phase_ != Phase::Phase2 || pendingSlower_ < 0) return;
    const auto& slower = pendingSlower_ == 0 ? fighterA_ : fighterB_;
    const auto& faster = pendingFaster_ == 0 ? fighterA_ : fighterB_;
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
        ImGui::TextDisabled("Take the incoming hit, then perform your selected attack using stagger scaling. "
                            "A stagger can fully interrupt it.");
    } else if (reaction.kind == ActionKind::QuickDefense) {
        ImGui::TextDisabled("Pay the technique's normal cost, then apply half its defenses if your Dexterity "
                            "meets the threshold. Failure falls back to Endure.");
    } else if (reaction.kind == ActionKind::Flee) {
        ImGui::TextDisabled("Attempt to escape. The attacker chooses whether to pursue. Failure ends the exchange.");
    } else if ((reaction.reaction == core::CombatAction::Parry ||
                reaction.reaction == core::CombatAction::Evade) && pendingSlower_ == 0) {
        const auto& fasterAction = pendingFaster_ == 0 ? roundActionA_ : roundActionB_;
        double basePhysical = 0.0;
        double baseSoul = 0.0;
        if (fasterAction.kind == ActionKind::OffensiveTechnique && fasterAction.technique) {
            const auto attackSkill = skillFrom(session, *fasterAction.technique);
            basePhysical = attackSkill.physicalDamage;
            baseSoul = attackSkill.soulDamage;
        } else if (fasterAction.kind == ActionKind::OffensiveTechnique) {
            basePhysical = session.balance().combat.unarmedDamage;
        }
        const std::string kind = reaction.reaction == core::CombatAction::Parry
            ? "parry" : "evade";
        std::optional<core::CombatSkill> chosenReaction;
        double bestRating = -1.0;
        if (session.hasCharacter()) {
            for (const auto& skillId : session.character().learnedCombatSkills) {
                const auto* resolved = session.data().technique(skillId);
                if (!resolved || resolved->defenseKind != kind) continue;
                auto candidate = skillFrom(session, *resolved);
                if (!candidate.anatomyUsable) continue;
                const double rating = reaction.reaction == core::CombatAction::Parry
                    ? std::max(candidate.physicalParry, candidate.soulParry)
                    : std::max(candidate.physicalEvade, candidate.soulEvade);
                if (rating > bestRating) {
                    bestRating = rating;
                    chosenReaction = candidate;
                }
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

void DebugCombatScreen::drawFleePanel(app::GameSession& session) {
    if (phase_ != Phase::FleePrompt || pendingRunner_ < 0) return;
    auto& runner = pendingRunner_ == 0 ? fighterA_ : fighterB_;
    auto& pursuer = pendingRunner_ == 0 ? fighterB_ : fighterA_;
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

core::CombatResult DebugCombatScreen::executeAttack(app::GameSession& session, core::Combatant& attacker,
                                                    core::Combatant& defender, const ActionOption& attack,
                                                    const ActionOption* reaction, double damageScale) {
    if (attack.kind != ActionKind::OffensiveTechnique || !attack.technique)
        return {"No attack.", 0, 0, false, false, false};

    const core::CombatSkill attackSkill = skillFrom(session, *attack.technique);
    if (!session.combat().isAimableAnatomyTarget(defender, attacker.targetAnatomy))
        return {"Invalid target: " + attacker.targetAnatomy +
            " is not a physical anatomy node of " + defender.name + ".", 0, 0, false, false, false};
    if (!attackSkill.anatomyUsable)
        return {attackSkill.anatomyBlockReason, 0, 0, false, false, false};
    attacker.activeTargetingBonuses = attackSkill.targetingBonuses;
    const auto finish = [&](core::CombatResult result) {
        recordRaw(attacker, result);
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
        const core::CombatSkill defenseSkill = skillFrom(session, *reaction->technique);
        if (!defenseSkill.anatomyUsable) {
            if (!session.combat().spendSkillCost(attacker, attackSkill))
                return {"Skill unavailable: insufficient Qi or stamina.", 0, 0, false, false, false};
            auto result = session.combat().reactToAttack(defender, attacker,
                core::CombatAction::Endure, attackSkill.physicalDamage, attackSkill.soulDamage);
            result.message = defenseSkill.anatomyBlockReason +
                " Natural defense only. " + result.message;
            return finish(result);
        }
        if (session.combat().canAfford(attacker, attackSkill) &&
            session.combat().canAfford(defender, defenseSkill)) {
            return finish(session.combat().resolveAttackAgainstDefense(attacker, defender, attackSkill,
                defenseSkill, damageScale));
        }
        if (!session.combat().spendSkillCost(attacker, attackSkill))
            return {"Skill unavailable: insufficient Qi or stamina.", 0, 0, false, false, false};
        auto result = session.combat().reactToAttack(defender, attacker, core::CombatAction::Endure,
            attackSkill.physicalDamage, attackSkill.soulDamage);
        result.message = "Defensive technique failed (insufficient Qi/stamina); natural defense only. " +
            result.message;
        return finish(result);
    }

    if (!session.combat().spendSkillCost(attacker, attackSkill))
        return {"Skill unavailable: insufficient Qi or stamina.", 0, 0, false, false, false};

    if (reaction && reaction->kind == ActionKind::QuickDefense && reaction->technique) {
        const core::CombatSkill defenseSkill = skillFrom(session, *reaction->technique);
        if (!defenseSkill.anatomyUsable) {
            auto result = session.combat().reactToAttack(defender, attacker,
                core::CombatAction::Endure, attackSkill.physicalDamage, attackSkill.soulDamage);
            result.message = defenseSkill.anatomyBlockReason +
                " Natural defense only. " + result.message;
            return finish(result);
        }
        if (!session.combat().canAfford(defender, defenseSkill)) {
            auto result = session.combat().reactToAttack(defender, attacker, core::CombatAction::Endure,
                attackSkill.physicalDamage, attackSkill.soulDamage);
            result.message = "Quick Defense failed (insufficient Qi/stamina); natural defense only. " +
                result.message;
            return finish(result);
        }
        return finish(session.combat().useQuickDefense(defender, attacker, defenseSkill,
            attackSkill.physicalDamage, attackSkill.soulDamage));
    }

    if (reaction && reaction->kind == ActionKind::Reaction) {
        core::CombatAction action = reaction->reaction;
        if (action == core::CombatAction::Defend) action = core::CombatAction::Endure;
        if (action == core::CombatAction::AttackThrough) action = core::CombatAction::Endure;
        std::optional<core::CombatSkill> reactionSkill;
        if (session.hasCharacter() &&
            (action == core::CombatAction::Parry || action == core::CombatAction::Evade)) {
            const std::string kind = action == core::CombatAction::Parry ? "parry" : "evade";
            double best = -1.0;
            for (const auto& skillId : session.character().learnedCombatSkills) {
                const auto resolved = session.data().technique(skillId);
                if (!resolved || resolved->defenseKind != kind) continue;
                const auto candidate = session.combatSkill(session.character(), *resolved);
                if (!candidate.anatomyUsable) continue;
                const double rating = action == core::CombatAction::Parry
                    ? std::max(candidate.physicalParry, candidate.soulParry)
                    : std::max(candidate.physicalEvade, candidate.soulEvade);
                if (rating > best) {
                    best = rating;
                    reactionSkill = candidate;
                }
            }
        }
        auto result = session.combat().reactToAttack(defender, attacker, action,
            attackSkill.physicalDamage, attackSkill.soulDamage,
            reactionSkill ? &*reactionSkill : nullptr);
        if (reactionSkill && result.defenseApplied && &defender == &fighterA_ &&
            session.hasCharacter()) {
            const auto award = session.progression().awardCombatTechnique(
                session.character(), reactionSkill->id);
            if (!award.gains.empty()) log(award.message, award.anyCapped);
        }
        return finish(result);
    }

    return finish(session.combat().resolveAttack(attacker, defender, core::CombatAction::Attack,
        attackSkill.physicalDamage, attackSkill.soulDamage, damageScale, attackSkill.elementId));
}

void DebugCombatScreen::awardCombatXp(app::GameSession& session, const core::Combatant& user,
                                      const ActionOption* action, bool connected) {
    if (&user != &fighterA_ || !action || !action->technique || !connected) return;
    const auto award = session.progression().awardCombatTechnique(
        session.character(), action->technique->id);
    if (!award.gains.empty()) log(award.message, award.anyCapped);
}

void DebugCombatScreen::recordRaw(const core::Combatant& attacker, const core::CombatResult& result) {
    if (&attacker == &fighterA_) {
        rawDealtPhysicalA_ += result.physicalDamage;
        rawDealtSoulA_ += result.soulDamage;
    } else if (&attacker == &fighterB_) {
        rawDealtPhysicalB_ += result.physicalDamage;
        rawDealtSoulB_ += result.soulDamage;
    }
}

void DebugCombatScreen::resolveAttackVersusDefense(app::GameSession& session, int attackerIndex,
                                                   int defenderIndex) {
    auto& attacker = attackerIndex == 0 ? fighterA_ : fighterB_;
    auto& defender = defenderIndex == 0 ? fighterA_ : fighterB_;
    const auto& attack = attackerIndex == 0 ? roundActionA_ : roundActionB_;
    const auto& defense = defenderIndex == 0 ? roundActionA_ : roundActionB_;

    const int extraTurns = systems::CombatSpeedRules::extraTurnsForSpeeds(
        attacker.speed, defender.speed, session.balance().combat.maxExtraTurns);
    core::CombatResult result;
    int resolvedAttacks = 0;
    for (int attackIndex = 0; attackIndex < 1 + extraTurns; ++attackIndex) {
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

    if (attackerIndex == 0) {
        actionResultA_ = attackerResult;
        actionResultB_ = defenderResult;
    } else {
        actionResultB_ = attackerResult;
        actionResultA_ = defenderResult;
    }
}

void DebugCombatScreen::beginFleePrompt(app::GameSession& session, int runnerIndex) {
    auto& runner = runnerIndex == 0 ? fighterA_ : fighterB_;
    auto& pursuer = runnerIndex == 0 ? fighterB_ : fighterA_;
    pendingRunner_ = runnerIndex;

    if (!session.combat().canCatchFleeing(runner, pursuer)) {
        if (runnerIndex == 0) {
            actionResultA_ = "escaped; too fast to catch";
            actionResultB_ = "could not catch up";
        } else {
            actionResultB_ = "escaped; too fast to catch";
            actionResultA_ = "could not catch up";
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
        actionResultA_ = "attempting to flee";
        actionResultB_ = "may pursue";
    } else {
        actionResultB_ = "attempting to flee";
        actionResultA_ = "may pursue";
    }
    phase_ = Phase::FleePrompt;
    const int pursuerIndex = 1 - runnerIndex;
    const bool pursuerIsAI = pursuerIndex == 0 ? aiA_ : aiB_;
    if (pursuerIsAI) resolveFleePrompt(session, true);
}

void DebugCombatScreen::resolveFleePrompt(app::GameSession& session, bool pursue) {
    if (phase_ != Phase::FleePrompt || pendingRunner_ < 0) return;
    auto& runner = pendingRunner_ == 0 ? fighterA_ : fighterB_;
    auto& pursuer = pendingRunner_ == 0 ? fighterB_ : fighterA_;
    const int runnerIndex = pendingRunner_;

    if (!pursue) {
        if (runnerIndex == 0) {
            actionResultA_ = "escaped";
            actionResultB_ = "declined pursuit";
        } else {
            actionResultB_ = "escaped";
            actionResultA_ = "declined pursuit";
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
    if (result.playerEscaped) {
        if (runnerIndex == 0) {
            actionResultA_ = "escaped the pursuit";
            actionResultB_ = "pursuit failed";
        } else {
            actionResultB_ = "escaped the pursuit";
            actionResultA_ = "pursuit failed";
        }
        encounterOver_ = true;
        finishExchange(session);
        return;
    }

    if (runnerIndex == 0) {
        actionResultA_ = runner.alive ? "caught and critically struck" : "caught and defeated";
        actionResultB_ = "pursued and landed a critical hit";
    } else {
        actionResultB_ = runner.alive ? "caught and critically struck" : "caught and defeated";
        actionResultA_ = "pursued and landed a critical hit";
    }
    finishExchange(session);
}

void DebugCombatScreen::resolvePhase1(app::GameSession& session, bool forceBothAI) {
    if (encounterOver_ || phase_ != Phase::Phase1 || attackActions_.empty() || defenseActions_.empty())
        return;

    if (round_ > 2 && (round_ % 2) == 1) {
        logLines_.clear();
        pendingVerbose_.clear();
    }
    if (session.state().verboseCombatLog) {
        const double fasterSpeed = std::max(fighterA_.speed, fighterB_.speed);
        const double slowerSpeed = std::max(0.01, std::min(fighterA_.speed, fighterB_.speed));
        const int aExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            fighterA_.speed, fighterB_.speed, session.balance().combat.maxExtraTurns);
        const int bExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            fighterB_.speed, fighterA_.speed, session.balance().combat.maxExtraTurns);
        logVerboseBlock("Speed: " + fighterA_.name + " " + fixed(fighterA_.speed) +
            " | " + fighterB_.name + " " + fixed(fighterB_.speed) +
            "\nRatio: " + fixed(fasterSpeed / slowerSpeed) + "x (cap " +
            std::to_string(session.balance().combat.maxExtraTurns) + ", 0 = uncapped)" +
            "\nPending extra attacks: " + fighterA_.name + " " +
            std::to_string(aExtra) + " | " + fighterB_.name + " " +
            std::to_string(bExtra));
    }

    roundActionA_ = (forceBothAI || aiA_) ? aiAction(session, fighterA_) : actionFor(0);
    roundActionB_ = (forceBothAI || aiB_) ? aiAction(session, fighterB_) : actionFor(1);

    exchangeHpA_ = fighterA_.physicalHp;
    exchangeSoulA_ = fighterA_.soulHp;
    exchangeHpB_ = fighterB_.physicalHp;
    exchangeSoulB_ = fighterB_.soulHp;
    rawDealtPhysicalA_ = rawDealtSoulA_ = rawDealtPhysicalB_ = rawDealtSoulB_ = 0.0;
    actionDescA_ = roundActionA_.label;
    actionDescB_ = roundActionB_.label;
    actionResultA_ = "resolved";
    actionResultB_ = "resolved";

    const bool aFlee = roundActionA_.kind == ActionKind::Flee;
    const bool bFlee = roundActionB_.kind == ActionKind::Flee;
    if (aFlee && bFlee) {
        actionResultA_ = actionResultB_ = "escaped";
        encounterOver_ = true;
        log(fighterA_.name + " and " + fighterB_.name + " both escaped the encounter.", false, true);
        return;
    }
    if (aFlee || bFlee) {
        beginFleePrompt(session, aFlee ? 0 : 1);
        return;
    }

    const bool aAttacks = isOffensive(roundActionA_);
    const bool bAttacks = isOffensive(roundActionB_);

    if (aAttacks && bAttacks) {
        const auto actionSpeed = [&session](const ActionOption& action, const core::Combatant& fighter) {
            double skillSpeed = 1.0;
            if (action.technique) skillSpeed = session.combatSkill(session.character(),
                *action.technique).speed;
            return (fighter.speed + fighter.momentum) * skillSpeed *
                session.combat().targetingSpeedMultiplier(fighter, fighter.targetAnatomy);
        };
        const double speedA = actionSpeed(roundActionA_, fighterA_);
        const double speedB = actionSpeed(roundActionB_, fighterB_);
        pendingFaster_ = speedA >= speedB ? 0 : 1;
        // Extra attacks belong to the faster side by round speed (weapon and
        // movement multipliers only). At 2x+ that side leads the chain.
        const int roundFaster = fighterA_.speed >= fighterB_.speed ? 0 : 1;
        const int extraTurns = systems::CombatSpeedRules::extraTurnsForSpeeds(
            roundFaster == 0 ? fighterA_.speed : fighterB_.speed,
            roundFaster == 0 ? fighterB_.speed : fighterA_.speed,
            session.balance().combat.maxExtraTurns);
        if (extraTurns > 0 && roundFaster != pendingFaster_) pendingFaster_ = roundFaster;
        pendingSlower_ = 1 - pendingFaster_;
        chainAttackTotal_ = 1 + extraTurns;
        chainAttackIndex_ = 1;
        phase_ = Phase::Phase2;
        buildPhase2Options(chainAttackIndex_ >= chainAttackTotal_);
        actionResultA_ = "strike pending";
        actionResultB_ = "strike pending";
        const bool slowerIsAI = forceBothAI || (pendingSlower_ == 0 ? aiA_ : aiB_);
        pendingSlowerAI_ = slowerIsAI;
        if (session.state().verboseCombatLog && extraTurns > 0) {
            logVerboseBlock("Speed chain: " + std::to_string(chainAttackTotal_) +
                " attacks; each attack gets its own Phase 2 reaction (Attack Through on the final attack only).");
        }
        if (slowerIsAI) resolvePhase2(session);
        return;
    }

    if (aAttacks || bAttacks) {
        const int attackerIndex = aAttacks ? 0 : 1;
        const int defenderIndex = 1 - attackerIndex;
        resolveAttackVersusDefense(session, attackerIndex, defenderIndex);
        finishExchange(session);
        return;
    }

    actionResultA_ = "held defense";
    actionResultB_ = "held defense";
    finishExchange(session);
}

void DebugCombatScreen::resolvePhase2(app::GameSession& session) {
    if (phase_ != Phase::Phase2 || pendingFaster_ < 0 || pendingSlower_ < 0) return;
    phase2Index_ = std::clamp(phase2Index_, 0, static_cast<int>(phase2Options_.size()) - 1);
    ActionOption reaction = pendingSlowerAI_
        ? phase2Options_.front() : phase2Options_[static_cast<std::size_t>(phase2Index_)];
    const bool finalAttack = chainAttackIndex_ >= chainAttackTotal_;
    if (!finalAttack && reaction.reaction == core::CombatAction::AttackThrough) {
        reaction = {"Endure", ActionKind::Reaction, core::CombatAction::Endure, nullptr};
    }

    auto& faster = pendingFaster_ == 0 ? fighterA_ : fighterB_;
    auto& slower = pendingSlower_ == 0 ? fighterA_ : fighterB_;
    const auto& fasterAction = pendingFaster_ == 0 ? roundActionA_ : roundActionB_;
    const auto& slowerAction = pendingSlower_ == 0 ? roundActionA_ : roundActionB_;
    const auto setResult = [&](int fighterIndex, const std::string& text) {
        if (fighterIndex == 0) actionResultA_ = text;
        else actionResultB_ = text;
    };
    const auto advanceOrFinish = [&](const core::CombatResult* lastResult) {
        if (!fighterA_.alive || !fighterB_.alive) {
            finishExchange(session);
            return;
        }
        if (lastResult && looksLikeFailure(lastResult->message)) {
            finishExchange(session);
            return;
        }
        if (chainAttackIndex_ < chainAttackTotal_) {
            ++chainAttackIndex_;
            actionResultA_ = "strike pending";
            actionResultB_ = "strike pending";
            buildPhase2Options(chainAttackIndex_ >= chainAttackTotal_);
            if (pendingSlowerAI_) resolvePhase2(session);
            return;
        }
        finishExchange(session);
    };

    if (reaction.kind == ActionKind::Flee) {
        beginFleePrompt(session, pendingSlower_);
        return;
    }

    if (reaction.reaction == core::CombatAction::AttackThrough) {
        // Accepting the hit resolves a normal unanswered strike (no Endure
        // reaction), then attempts the slower attack with stagger scaling.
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

void DebugCombatScreen::logExchangeState(app::GameSession& session) {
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
    appendFighter(fighterA_, maxQiA_, state);
    appendFighter(fighterB_, maxQiB_, state);
    logVerboseBlock(state.str());
}

void DebugCombatScreen::logExchange(app::GameSession& session) {
    const double takenA = std::max(0.0, exchangeHpA_ - fighterA_.physicalHp);
    const double takenSoulA = std::max(0.0, exchangeSoulA_ - fighterA_.soulHp);
    const double takenB = std::max(0.0, exchangeHpB_ - fighterB_.physicalHp);
    const double takenSoulB = std::max(0.0, exchangeSoulB_ - fighterB_.soulHp);

    std::string rawA;
    std::string rawB;
    if (showRawDamage_) {
        rawA = " [raw dealt " + fixed(rawDealtPhysicalA_) + " / " + fixed(rawDealtSoulA_) + "]";
        rawB = " [raw dealt " + fixed(rawDealtPhysicalB_) + " / " + fixed(rawDealtSoulB_) + "]";
    }

    log(fighterA_.name + ": " + actionDescA_ + " — " + actionResultA_ + ". " +
        fighterB_.name + ": " + actionDescB_ + " — " + actionResultB_ + ".");
    log(fighterA_.name + " — dealt " + fixed(takenB) + " physical / " + fixed(takenSoulB) +
        " soul; took " + fixed(takenA) + " physical / " + fixed(takenSoulA) + " soul." + rawA);
    log(fighterB_.name + " — dealt " + fixed(takenA) + " physical / " + fixed(takenSoulA) +
        " soul; took " + fixed(takenB) + " physical / " + fixed(takenSoulB) + " soul." + rawB);
    for (const auto& detail : pendingVerbose_) logVerboseBlock(detail);
    pendingVerbose_.clear();
    logExchangeState(session);
}

void DebugCombatScreen::finishExchange(app::GameSession& session) {
    logExchange(session);
    encounterOver_ = encounterOver_ || !fighterA_.alive || !fighterB_.alive;
    if (encounterOver_ && (!fighterA_.alive || !fighterB_.alive)) {
        if (!fighterA_.alive && !fighterB_.alive) log("Both fighters are defeated.", true, true);
        else if (!fighterA_.alive) log(fighterB_.name + " wins the encounter.", false, true);
        else log(fighterA_.name + " wins the encounter.", false, true);
    } else {
        const bool defenseVsDefense =
            roundActionA_.kind == ActionKind::DefensiveTechnique &&
            roundActionB_.kind == ActionKind::DefensiveTechnique;
        session.combat().restoreStaminaAfterRound(fighterA_, defenseVsDefense);
        session.combat().restoreStaminaAfterRound(fighterB_, defenseVsDefense);
        // Qi recovery parity with Sparring: every exchange type restores Qi.
        session.combat().restoreQiAfterRound(fighterA_, maxQiA_);
        session.combat().restoreQiAfterRound(fighterB_, maxQiB_);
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
        practiceFloor(fighterA_);
        practiceFloor(fighterB_);
    }
    if (session.hasCharacter() && !fighterA_.pendingArmorDurabilityLossBySlot.empty()) {
        session.equipment().applyDurabilityLoss(session.character(),
            fighterA_.pendingArmorDurabilityLossBySlot);
        fighterA_.pendingArmorDurabilityLossBySlot.clear();
    } else if (session.hasCharacter() && fighterA_.pendingArmorDurabilityLoss > 0) {
        session.equipment().applyDurabilityLoss(session.character(),
            fighterA_.pendingArmorDurabilityLoss);
        fighterA_.pendingArmorDurabilityLoss = 0;
    }
    if (session.hasCharacter()) session.injuries().syncFromCombat(session.character(), fighterA_);
    ++round_;
    phase_ = Phase::Phase1;
    pendingFaster_ = pendingSlower_ = pendingRunner_ = -1;
    pendingSlowerAI_ = false;
    chainAttackIndex_ = chainAttackTotal_ = 1;
    scrollToBottom();
}

void DebugCombatScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    ensureInitialized(session);
    beginMainScreen("Combat Sandbox - Debug");
    pageHeader("Combat Sandbox", "Edit both fighters, choose actions, or let the AI run the bout");
    if (ImGui::Button("Back to Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::SameLine();
    if (ImGui::Button("Reset fighters")) resetFighters(session);
    ImGui::SameLine();
    if (ImGui::Button("Clear log")) {
        logLines_.clear();
        pendingVerbose_.clear();
    }
    ImGui::SameLine();
    if (ImGui::Button("Restore both fighters")) {
        fighterA_.physicalHp = fighterA_.maximumPhysicalHp;
        fighterA_.soulHp = fighterA_.maximumSoulHp;
        fighterA_.physicalStamina = fighterA_.maximumPhysicalStamina;
        qiA_ = maxQiA_;
        fighterA_.alive = true;
        fighterA_.momentum = 0.0;
        fighterA_.staggeredTurns = 0;
        fighterB_.physicalHp = fighterB_.maximumPhysicalHp;
        fighterB_.soulHp = fighterB_.maximumSoulHp;
        fighterB_.physicalStamina = fighterB_.maximumPhysicalStamina;
        qiB_ = maxQiB_;
        fighterB_.alive = true;
        fighterB_.momentum = 0.0;
        fighterB_.staggeredTurns = 0;
        encounterOver_ = false;
        phase_ = Phase::Phase1;
        pendingFaster_ = pendingSlower_ = pendingRunner_ = -1;
        pendingSlowerAI_ = false;
        chainAttackIndex_ = chainAttackTotal_ = 1;
    }
    ImGui::SameLine();
    ImGui::Checkbox("Show raw post-mitigation damage", &showRawDamage_);
    ImGui::SameLine();
    ImGui::Checkbox("Verbose combat log", &session.state().verboseCombatLog);

    if (ImGui::BeginTable("fighter-panels", 2,
            ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        drawFighterPanel(session, "Fighter A", fighterA_, intentA_, attackIndexA_, defenseIndexA_, aiA_,
            aiTierA_, nameA_, targetA_, qiA_, maxQiA_, phase_ != Phase::Phase1);
        ImGui::TableNextColumn();
        drawFighterPanel(session, "Fighter B", fighterB_, intentB_, attackIndexB_, defenseIndexB_, aiB_,
            aiTierB_, nameB_, targetB_, qiB_, maxQiB_, phase_ != Phase::Phase1);
        ImGui::EndTable();
    }

    const char* phaseLabel = phase_ == Phase::Phase1 ? "Phase 1"
        : phase_ == Phase::Phase2 ? "Phase 2" : "Flee pursuit";
    initiativeBar("##debug-initiative", round_, phaseLabel, pendingFaster_,
        {nameA_, fighterA_.speed, fighterA_.momentum},
        {nameB_, fighterB_.speed, fighterB_.momentum});
    {
        const double fasterSpeed = std::max(fighterA_.speed, fighterB_.speed);
        const double slowerSpeed = std::max(0.01, std::min(fighterA_.speed, fighterB_.speed));
        const int aExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            fighterA_.speed, fighterB_.speed, session.balance().combat.maxExtraTurns);
        const int bExtra = systems::CombatSpeedRules::extraTurnsForSpeeds(
            fighterB_.speed, fighterA_.speed, session.balance().combat.maxExtraTurns);
        ImGui::TextDisabled("Round speed: A %.2f | B %.2f | ratio %.2fx | extra attacks: A %d / B %d",
            fighterA_.speed, fighterB_.speed, fasterSpeed / slowerSpeed, aExtra, bExtra);
        if (phase_ == Phase::Phase2 && chainAttackTotal_ > 1) {
            ImGui::TextDisabled("Pending chain: strike %d of %d (Attack Through only on final strike).",
                chainAttackIndex_, chainAttackTotal_);
        }
    }

    const float arenaHeight = std::max(320.0f, ImGui::GetContentRegionAvail().y - 2.0f);
    beginSplitPane(combatSplit_, arenaHeight, 420.0f, 320.0f);
    beginSplitPaneFirst(combatSplit_, "debug-combat-actions");
    beginPanel("debug-combat-action-body", "Actions", ImVec2(0.0f, 0.0f), true);

    ImGui::TextWrapped("Phase 1 locks in Attack, Defend, or Flee, with separate attack and defense technique "
                       "picks. If both attack, the faster side's chain resolves one strike at a time; every "
                       "strike prompts a Phase 2 reaction. Attack Through is offered only on the final strike, "
                       "takes that hit, then attempts the Phase 1 attack with stagger scaling.");
    ImGui::Text("Round %d - %s", round_, phaseLabel);

    if (!targetIdsA_.empty() && !targetIdsB_.empty()) {
        std::vector<const char*> namesA;
        std::vector<const char*> namesB;
        for (const auto& name : targetNamesA_) namesA.push_back(name.c_str());
        for (const auto& name : targetNamesB_) namesB.push_back(name.c_str());
        targetIndexA_ = std::clamp(targetIndexA_, 0, static_cast<int>(namesA.size()) - 1);
        targetIndexB_ = std::clamp(targetIndexB_, 0, static_cast<int>(namesB.size()) - 1);
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::Combo("Fighter A target", &targetIndexA_, namesA.data(),
            static_cast<int>(namesA.size())))
            fighterA_.targetAnatomy = targetIdsA_[static_cast<std::size_t>(targetIndexA_)];
        ImGui::SameLine();
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::Combo("Fighter B target", &targetIndexB_, namesB.data(),
            static_cast<int>(namesB.size())))
            fighterB_.targetAnatomy = targetIdsB_[static_cast<std::size_t>(targetIndexB_)];
    }

    ImGui::Separator();
    if (phase_ == Phase::Phase1) {
        if (ImGui::Button("Resolve Phase 1 (manual + AI flags)", ImVec2(280.0f, 0.0f)))
            resolvePhase1(session, false);
        ImGui::SameLine();
        if (ImGui::Button("AI: one exchange", ImVec2(150.0f, 0.0f))) {
            if (phase_ == Phase::Phase1) resolvePhase1(session, true);
            else if (phase_ == Phase::Phase2) resolvePhase2(session);
            else resolveFleePrompt(session, true);
        }
        ImGui::SameLine();
        if (ImGui::Button("AI: fight to finish", ImVec2(170.0f, 0.0f))) {
            int safeRounds = 0;
            while (!encounterOver_ && safeRounds < 200) {
                if (phase_ == Phase::Phase1) resolvePhase1(session, true);
                else if (phase_ == Phase::Phase2) resolvePhase2(session);
                else resolveFleePrompt(session, true);
                ++safeRounds;
            }
            if (!encounterOver_) log("AI loop stopped after 200 exchanges without a decisive result.", true);
        }
    } else if (phase_ == Phase::Phase2) {
        if (ImGui::Button("Resolve Phase 2", ImVec2(180.0f, 0.0f))) resolvePhase2(session);
    } else {
        ImGui::TextDisabled("Choose pursuit for the fleeing fighter below.");
    }
    ImGui::SameLine();
    ImGui::TextDisabled("Phase 2 prompt belongs to the slower fighter when both sides attack.");
    if (encounterOver_) {
        ImGui::SameLine();
        ImGui::TextColored(tokens::Cinnabar, "Encounter over — restore or reset to continue.");
    }

    drawPhase2Panel(session);
    drawFleePanel(session);

    endPanel();
    endSplitPaneFirst();
    splitPaneDivider(combatSplit_, "##combat-splitter");
    beginSplitPaneSecond(combatSplit_, "debug-combat-log-panel");
    {
        CombatForecast forecast;
        forecast.leftName = nameA_;
        forecast.rightName = nameB_;
        forecast.leftSpeed = fighterA_.speed;
        forecast.rightSpeed = fighterB_.speed;
        forecast.leftMomentum = fighterA_.momentum;
        forecast.rightMomentum = fighterB_.momentum;
        forecast.fasterIndex = pendingFaster_;
        forecast.round = round_;
        forecast.phase = phaseLabel;
        if (session.combat().isAimableAnatomyTarget(fighterB_, fighterA_.targetAnatomy)) {
            forecast.hasTarget = true;
            const auto node = fighterB_.anatomyNames.find(fighterA_.targetAnatomy);
            forecast.targetName = node == fighterB_.anatomyNames.end()
                ? fighterA_.targetAnatomy.c_str() : node->second.c_str();
            forecast.hitChance = session.combat().targetedHitChance(
                fighterA_, fighterB_, fighterA_.targetAnatomy);
            forecast.targetSpeedMultiplier = session.combat().targetingSpeedMultiplier(
                fighterB_, fighterA_.targetAnatomy);
        }
        combatForecastPanel("debug-combat-forecast", forecast);
    }
    beginPanel("debug-combat-log-body", "Combat log", ImVec2(0.0f, 0.0f), true);
    ImGui::SameLine();
    ImGui::TextDisabled("(action result | fighter 1 damage | fighter 2 damage; cleared every two rounds)");
    for (const auto& line : logLines_) {
        const CombatLogStyle style = line.verboseTitle ? CombatLogStyle::VerboseTitle
            : line.verboseBody ? CombatLogStyle::VerboseBody
            : line.header ? CombatLogStyle::Header
            : line.failure ? CombatLogStyle::Failure : CombatLogStyle::Normal;
        combatLogLine(line.text, style);
    }
    if (scrollLog_) {
        ImGui::SetScrollHereY(1.0f);
        scrollLog_ = false;
    }
    endPanel();
    endSplitPaneSecond();
    ImGui::End();
}

} // namespace terra::ui
