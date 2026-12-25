#include "CharacterSheetScreen.h"

#include "Theme.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include "theme/Fonts.h"
#include "theme/Tokens.h"
#include "systems/AnatomyOutput.h"
#include "systems/AttributeProgressionEngine.h"
#include "systems/DerivedStatsEngine.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <vector>

namespace terra::ui {

void CharacterSheetScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    auto& character = session.character();
    systems::refreshEffectiveMaximumQi(character);
    const auto& data = session.data();
    const auto derived = session.derived().compute(character);
    const auto* stage = session.cultivation().currentStage(character.cultivation);
    const auto* realm = session.cultivation().currentRealm(character.cultivation);

    beginMainScreen("Character Sheet");
    pageHeader("Character", "Identity, cultivation, techniques, condition, and society");
    if (session.state().deathPending) {
        sectionHeading("An heir is named");
        const std::string heirName = session.pendingHeirName();
        ImGui::TextWrapped("%s has died (%s). %s stands ready to inherit the "
            "estate, properties, and half the coin.",
            character.name.c_str(), session.state().deathCause.c_str(),
            heirName.c_str());
        if (ImGui::Button(("Continue as " + heirName).c_str())) {
            if (session.continueAsHeir())
                session.setStatus("The estate passes to " + heirName + ".");
        }
        ImGui::SameLine();
        if (ImGui::Button("Restore checkpoint instead")) {
            if (session.restoreCheckpoint())
                session.setStatus("You wake at the last settlement checkpoint.");
        }
        ImGui::Separator();
    }
    ImGui::Separator();

    if (beginPanel("sheet-identity", nullptr,
            ImVec2(0.0f, std::max(108.0f, ImGui::GetTextLineHeightWithSpacing() * 3.5f)))) {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        ImDrawList* identity = ImGui::GetWindowDrawList();
        identity->AddCircle(ImVec2(origin.x + 28.0f, origin.y + 28.0f), 24.0f,
            tokens::toU32(tokens::withAlpha(tokens::Gold500, 0.80f)), 32, 1.5f);
        drawIcon(identity, Icon::Cultivation, ImVec2(origin.x + 28.0f, origin.y + 28.0f), 20.0f,
            tokens::toU32(tokens::Gold300));

        ImGui::SetCursorPos(ImVec2(64.0f, 6.0f));
        ImGui::PushFont(fonts::loaded().heading, ImGui::GetStyle().FontSizeBase * 1.45f);
        ImGui::TextColored(tokens::Gold500, "%s", character.name.c_str());
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("%s / %s | %s | Age %d / %d | %s",
            character.raceName.c_str(), character.subraceName.c_str(),
            character.backgroundName.c_str(), character.age, character.maximumLifespan,
            character.lifeStage.c_str());

        ImGui::SetCursorPosX(64.0f);
        ImGui::Text("Realm: %s — %s",
            realm ? realm->name.c_str() : character.cultivation.realmId.c_str(),
            stage ? stage->name.c_str() : "Unknown stage");
        ImGui::SameLine();
        if (realm) ImGui::TextDisabled("(%s)", realm->realmGroup.c_str());

        ImGui::SetCursorPosX(64.0f);
        ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x);
        statBar("Qi", character.cultivation.currentQi, character.cultivation.maximumQi,
            nullptr, tokens::Jade500);
        ImGui::PopItemWidth();
        ImGui::TextDisabled("Recovery %.3f/day", character.cultivation.qiRecoveryPerDay);
    }
    endPanel();

    if (ImGui::BeginTabBar("sheet-tabs")) {
        if (ImGui::BeginTabItem("Overview")) {
            beginPanel("sheet-overview-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            const float line = ImGui::GetTextLineHeightWithSpacing();
            if (ImGui::BeginTable("overview-grid", 2, ImGuiTableFlags_SizingStretchSame)) {
                ImGui::TableNextRow();
                ImGui::TableNextColumn();

                beginPanel("overview-vitals", "Vitals", ImVec2(0.0f, line * 9.0f), true);
                statBar("Physical HP",
                    derived.maximumPhysicalHp * character.anatomy.physicalHealthFraction(),
                    derived.maximumPhysicalHp, nullptr, tokens::Jade500);
                statBar("Soul HP", derived.maximumSoulHp, derived.maximumSoulHp,
                    nullptr, tokens::Jade300);
                statBar("Stamina", derived.physicalStamina, derived.physicalStamina,
                    nullptr, tokens::Warning);
                {
                    const auto bloodIt = character.anatomy.nodes.find("blood");
                    const double bloodMax = bloodIt == character.anatomy.nodes.end()
                        ? 0.0 : bloodIt->second.maximumIntegrity;
                    const double bloodNow = bloodIt == character.anatomy.nodes.end()
                        ? 0.0 : bloodIt->second.integrity;
                    if (bloodMax > 0.0) {
                        statBar("Blood", bloodNow, bloodMax, nullptr, tokens::Gold500);
                        ImGui::TextDisabled("Toxicity %.2f | Bleeding %.2f",
                            character.bloodState.totalToxicity(),
                            character.bloodState.totalBleed());
                        for (const auto& [part, loads] : character.bloodState.toxinsByPart) {
                            for (const auto& [type, amount] : loads) {
                                if (amount > 0.01)
                                    ImGui::TextDisabled("  %s: %s %.2f",
                                        part.c_str(), type.c_str(), amount);
                            }
                        }
                        const double aging = terra::core::agingPhysicalFactor(
                            character, terra::core::CharacterModifierParams{});
                        if (aging < 0.999)
                            ImGui::TextDisabled("Age slows the body (x%.2f)", aging);
                    }
                }
                ImGui::Separator();
                ImGui::TextDisabled("Travel mode");
                {
                    std::vector<std::string> travelIds{""};
                    std::vector<std::string> travelLabelStrings{"Walking pace"};
                    for (const auto& skillId : character.learnedCombatSkills) {
                        const auto resolved =
                            session.progression().resolveTechnique(character, skillId);
                        if (!resolved.has_value()) continue;
                        if (!resolved->travelCapable &&
                            resolved->travelSpeedFactor >= 1.0)
                            continue;
                        travelIds.push_back(skillId);
                        travelLabelStrings.push_back(resolved->name);
                    }
                    std::vector<const char*> travelLabels;
                    for (const auto& label : travelLabelStrings)
                        travelLabels.push_back(label.c_str());
                    int travelIndex = 0;
                    for (int i = 0; i < static_cast<int>(travelIds.size()); ++i)
                        if (travelIds[static_cast<std::size_t>(i)] ==
                            character.selectedTravelSkillId)
                            travelIndex = i;
                    ImGui::SetNextItemWidth(200.0f);
                    if (ImGui::Combo("##travel-skill", &travelIndex,
                                     travelLabels.data(),
                                     static_cast<int>(travelLabels.size()))) {
                        std::string message;
                        session.setSelectedTravelSkill(
                            travelIds[static_cast<std::size_t>(travelIndex)], message);
                        session.setStatus(message);
                    }
                    ImGui::TextDisabled("Travel factor x%.2f%s",
                        session.movementTravelFactor(),
                        session.hasMount() ? " (mount overrides)" : "");
                }
                ImGui::Spacing();
                if (ImGui::BeginTable("overview-combat", 4,
                        ImGuiTableFlags_SizingStretchProp)) {
                    ImGui::TableSetupColumn("Left");
                    ImGui::TableSetupColumn("Value");
                    ImGui::TableSetupColumn("Right");
                    ImGui::TableSetupColumn("Value");
                    struct Row {
                        const char* leftLabel;
                        double leftValue;
                        const char* leftFormat;
                        const char* rightLabel;
                        double rightValue;
                        const char* rightFormat;
                    };
                    const Row rows[] = {
                        {"Body Defense (avg)", derived.bodyDefense, "%.1f",
                         "Attack Speed", derived.attackSpeed, "%.2f"},
                        {"Soul Defense", derived.soulDefense, "%.1f",
                         "Movement", derived.movementSpeed, "%.2f"},
                        {"Qi Power", derived.qiPower, "%.1f",
                         "Soul Power", derived.soulPower, "%.1f"},
                        {"Qi Recovery / round", derived.qiRecoveryPerRound, "%.3f",
                         "Anatomy efficiency", derived.anatomyEfficiency, "%.2f"},
                    };
                    for (const auto& row : rows) {
                        ImGui::TableNextRow();
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", row.leftLabel);
                        ImGui::TableNextColumn();
                        ImGui::Text(row.leftFormat, row.leftValue);
                        ImGui::TableNextColumn();
                        ImGui::TextDisabled("%s", row.rightLabel);
                        ImGui::TableNextColumn();
                        ImGui::Text(row.rightFormat, row.rightValue);
                    }
                    ImGui::EndTable();
                }
                endPanel();

                beginPanel("overview-condition", "Condition", ImVec2(0.0f, line * 8.0f), true);
                char hungerOverlay[32];
                std::snprintf(hungerOverlay, sizeof(hungerOverlay), "Fed %.0f",
                    character.needs.satiationPercent());
                ImGui::TextDisabled("Fed");
                ImGui::ProgressBar(static_cast<float>(
                        character.needs.satiationPercent() / 100.0),
                    ImVec2(-1.0f, 9.0f), hungerOverlay);
                char fatigueOverlay[48];
                std::snprintf(fatigueOverlay, sizeof(fatigueOverlay), "Energy %.0f",
                    character.needs.limitingFatigue());
                ImGui::TextDisabled("Energy");
                ImGui::ProgressBar(static_cast<float>(std::clamp(
                        character.needs.limitingFatigue() / 100.0, 0.0, 1.0)),
                    ImVec2(-1.0f, 9.0f), fatigueOverlay);
                ImGui::Text("Injuries: %d", static_cast<int>(character.injuries.size()));
                ImGui::SameLine();
                ImGui::TextDisabled("| Fame %.0f | Notoriety %.0f",
                    static_cast<double>(character.fame),
                    static_cast<double>(character.notoriety));
                endPanel();

                ImGui::TableNextColumn();

                beginPanel("overview-cultivation", "Cultivation", ImVec2(0.0f, line * 8.5f), true);
                ImGui::TextColored(tokens::Gold500, "%s",
                    realm ? realm->name.c_str() : character.cultivation.realmId.c_str());
                ImGui::SameLine();
                ImGui::TextDisabled("- %s", stage ? stage->name.c_str() : "Unknown stage");
                if (realm) ImGui::TextDisabled("%s", realm->realmGroup.c_str());
                statBar("Qi", character.cultivation.currentQi,
                    character.cultivation.maximumQi, nullptr, tokens::Jade500);
                ImGui::TextDisabled("Recovery %.3f/day | growth %.2fx | Meridian %.3fx (quality %.3f)",
                    character.cultivation.qiRecoveryPerDay,
                    session.cultivation().currentQiGrowthMultiplier(character.cultivation),
                    systems::meridianMultiplier(character),
                    systems::meridianQuality(character));
                ImGui::TextDisabled("Max Qi %.2f (base %.2f)",
                    character.cultivation.maximumQi,
                    character.cultivation.baseMaximumQi);
                endPanel();

                beginPanel("overview-ancestry", "Ancestry", ImVec2(0.0f, line * 7.0f), true);
                if (character.ancestry.summary.empty()) {
                    ImGui::TextDisabled("No recorded ancestry.");
                } else {
                    ImGui::TextWrapped("%s", character.ancestry.summary.c_str());
                }
                if (character.ancestry.parentRoll) {
                    ImGui::Separator();
                    ImGui::TextDisabled("Mother: %s (%s)",
                        character.ancestry.mother.name.c_str(),
                        character.ancestry.mother.subraceName.c_str());
                    ImGui::TextDisabled("Father: %s (%s)",
                        character.ancestry.father.name.c_str(),
                        character.ancestry.father.subraceName.c_str());
                    ImGui::TextDisabled("Outlier: %s | Mixed ancestry: %s",
                        core::outlierTierName(character.ancestry.outlierTier),
                        character.ancestry.mixedAncestry ? "yes" : "no");
                }
                endPanel();

                beginPanel("overview-story", "Story so far", ImVec2(0.0f, line * 7.0f), true);
                if (character.history.empty())
                    ImGui::TextDisabled("No history recorded yet.");
                else
                    ImGui::TextWrapped("%s", character.history.c_str());
                endPanel();

                ImGui::EndTable();
            }
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Attributes")) {
            beginPanel("sheet-attributes-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            ImGui::TextDisabled("Values show effective (base): condition penalties apply to the effective number. Potential grades are birth-fixed.");
            sectionHeader("Core attributes");
            if (ImGui::BeginTable("character-attributes", 4,
                ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                    ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Attribute");
                ImGui::TableSetupColumn("Value");
                ImGui::TableSetupColumn("Potential", ImGuiTableColumnFlags_WidthFixed, 90.0f);
                ImGui::TableSetupColumn("Experience", ImGuiTableColumnFlags_WidthFixed, 110.0f);
                ImGui::TableHeadersRow();
                for (const auto& definition : data.attributes()) {
                    const auto found = character.attributes.find(definition.id);
                    if (found == character.attributes.end()) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(definition.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%.1f", core::effectiveAttributeValue(character, definition.id));
                    ImGui::SameLine();
                    ImGui::TextDisabled("(%.1f)", found->second.value);
                    ImGui::TableNextColumn();
                    ImGui::TextColored(gradeColor(found->second.potentialGrade.c_str()), "%s",
                        found->second.potentialGrade.c_str());
                    ImGui::TableNextColumn();
                    ImGui::Text("%.1f", found->second.experience);
                }
                ImGui::EndTable();
            }
            sectionHeader("Cultivation resources");
            ImGui::Text("Divine Sense pool: %.0f / %.0f", character.divineSense.current,
                character.divineSense.maximum);
            ImGui::Text("Qi Recovery profile: grade %s, value %.1f",
                character.cultivation.qiRecoveryGrade.c_str(),
                character.cultivation.qiRecoveryValue);
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Condition")) {
            beginPanel("sheet-condition-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            const double sleepThreshold =
                session.needs().sleepDebtThresholdHours(character);
            const double hungerMultiplier =
                session.needs().hungerAttributeMultiplier(character);
            const double fatigueMultiplier =
                session.needs().fatigueAttributeMultiplier(character);
            const double sleepMultiplier =
                session.needs().sleepAttributeMultiplier(character);
            const double conditionMultiplier =
                session.needs().attributeMultiplier(character);
            sectionHeader("Needs");
            statBar("Fed", character.needs.satiationPercent(), 100.0, nullptr, tokens::Jade300);
            statBar("Rested", character.needs.restedPercent(), 100.0, nullptr, tokens::Jade300);
            statBar("Physical energy", character.needs.physicalFatigue, 100.0, nullptr,
                tokens::Jade500);
            statBar("Mental energy", character.needs.mentalFatigue, 100.0, nullptr,
                tokens::Jade500);
            statBar("Limiting energy", character.needs.limitingFatigue(), 100.0, nullptr,
                tokens::Gold500);
            ImGui::Text("Endurance: ~%.0f h of exertion (sleep-deprivation drain x%.1f)",
                session.needs().enduranceHours(character),
                session.needs().sleepDebtFatigueMultiplier(character));
            if (session.state().exhaustionStrikes > 0)
                ImGui::TextColored(tokens::Cinnabar,
                    "Exhaustion strikes: %d / 3 - eat and sleep properly, or die.",
                    session.state().exhaustionStrikes);
            sectionHeader("Condition penalties");
            ImGui::TextColored(tokens::Gold500,
                "Attribute condition: %.2fx (hunger -%.0f%%, fatigue -%.0f%%, sleep debt -%.0f%%)",
                conditionMultiplier, (1.0 - hungerMultiplier) * 100.0,
                (1.0 - fatigueMultiplier) * 100.0, (1.0 - sleepMultiplier) * 100.0);
            if (hungerMultiplier < 1.0 && character.needs.hunger < 80.0)
                ImGui::TextColored(tokens::Warning,
                    "Hunger is weakening core attributes, job speed, and combat.");
            if (character.needs.hunger >= 80.0)
                ImGui::TextColored(tokens::Cinnabar,
                    "Severe hunger. Eat soon to avoid collapse.");
            if (fatigueMultiplier < 1.0)
                ImGui::TextColored(tokens::Warning,
                    "Fatigue is weakening core attributes, job speed, and combat.");
            if (character.needs.hoursAwake > sleepThreshold &&
                sleepThreshold < 1.0e6)
                ImGui::TextColored(tokens::Cinnabar,
                    "Sleep deprivation is weakening core attributes.");

            if (ImGui::Button("Eat Travel Ration")) {
                core::Command command;
                command.type = core::CommandType::Eat;
                command.targetId = "travel_ration";
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            sectionHeader("Rest and recovery");
            auto& rest = session.state().activity;
            if (rest.active && rest.kind == core::ActivityKind::Sleep) {
                ImGui::TextColored(tokens::Gold500,
                    "Sleeping (%d / %d h, %s)", rest.completedHours, rest.totalHours,
                    rest.sleepRecoveryMultiplier < 0.999 ? "outside" : "sheltered");
                const int remaining = std::max(0, rest.totalHours - rest.completedHours);
                ImGui::BeginDisabled(remaining <= 0);
                if (ImGui::Button("Sleep 1 more hour")) {
                    core::Command command;
                    command.type = core::CommandType::AdvanceActivity;
                    command.amount = 1.0;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::EndDisabled();
                disabledTooltip("Nothing remains to advance.");
                ImGui::SameLine();
                ImGui::BeginDisabled(remaining <= 0);
                if (ImGui::Button("Finish sleep")) {
                    core::Command command;
                    command.type = core::CommandType::AdvanceActivity;
                    command.amount = static_cast<double>(remaining);
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::EndDisabled();
                disabledTooltip("Nothing remains to advance.");
                ImGui::SameLine();
                if (ImGui::Button("Wake up")) {
                    core::Command command;
                    command.type = core::CommandType::StopActivity;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
            } else if (rest.active) {
                ImGui::TextDisabled("Another activity is in progress (%s).",
                    core::activityKindId(rest.kind));
            } else if (ImGui::Button("Sleep outside for 8 hours (1/3 recovery)")) {
                core::Command command;
                command.type = core::CommandType::BeginActivity;
                command.activityKind = core::ActivityKind::Sleep;
                command.amount = 8.0;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Techniques")) {
            beginPanel("sheet-techniques-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            std::vector<registry::TechniqueDefinition> knownStorage;
            for (const auto& skillId : character.learnedCombatSkills) {
                if (const auto resolved = session.techniques().resolveTechnique(character, skillId))
                    knownStorage.push_back(*resolved);
            }
            std::vector<const registry::TechniqueDefinition*> known;
            for (const auto& technique : knownStorage) known.push_back(&technique);
            ImGui::BeginTabBar("technique-workshop");
            if (ImGui::BeginTabItem("Grimoire")) {
            if (known.empty()) {
                ImGui::TextDisabled("No techniques are known.");
            } else {
                for (const auto* technique : known) {
                    if (!ImGui::CollapsingHeader(technique->name.c_str())) continue;
                    ImGui::TextDisabled("Role: %s | Qi %.3f | Stamina %.1f | Speed %.2f",
                        technique->role.c_str(), technique->qiCost, technique->staminaCost, technique->speed);
                    if (!technique->combatStyleId.empty()) {
                        const auto* style = data.combatStyle(technique->combatStyleId);
                        ImGui::TextDisabled("Style: %s%s", style ? style->name.c_str()
                                                                 : technique->combatStyleId.c_str(),
                            technique->requiredStyleLevel > 0
                                ? (" (rank " + std::to_string(technique->requiredStyleLevel) + ")").c_str()
                                : "");
                    }
                    ImGui::TextWrapped("%s", technique->description.c_str());
                    const auto mastery = session.techniques().masteryFor(character, *technique);
                    const double masteryNext = session.techniques().experienceToNextLevel(
                        character, mastery, technique->maxLevel);
                    if (masteryNext > 0.0)
                        ImGui::Text("Mastery Lv %d/%d (%.1f / %.1f XP) | Rank %d",
                            mastery.masteryLevel, technique->maxLevel, mastery.masteryExperience,
                            masteryNext, mastery.rank);
                    else
                        ImGui::Text("Mastery Lv %d/%d (maximum) | Rank %d",
                            mastery.masteryLevel, technique->maxLevel, mastery.rank);
                    if (mastery.sourceRank != mastery.rank)
                        ImGui::TextDisabled("Observed form: learned at rank %d from a rank %d source (penalty applies).",
                            mastery.rank, mastery.sourceRank);
                    if (mastery.flawed)
                        ImGui::TextDisabled(mastery.flawRevealed
                            ? "Flawed form: stats reduced until corrected by better instruction."
                            : "Form feels flawed, though the flaw is not yet understood.");
                    {
                        const bool inDeck = std::find(session.state().techniqueDeck.begin(),
                            session.state().techniqueDeck.end(), technique->id) !=
                            session.state().techniqueDeck.end();
                        if (ImGui::SmallButton(inDeck ? "Deck -" : "Deck +")) {
                            core::Command command;
                            command.type = core::CommandType::SetDeckTechnique;
                            command.targetId = technique->id;
                            command.amount = inDeck ? 0.0 : 1.0;
                            const auto result = session.execute(command);
                            session.setStatus(result.message);
                        }
                        ImGui::SameLine();
                        ImGui::TextDisabled("Deck %d/6", static_cast<int>(session.state().techniqueDeck.size()));
                    }
                    const auto rates = systems::techniqueXpRatesText(data, *technique);
                    if (!rates.empty())
                        ImGui::Text("Training rates: %s", rates.c_str());
                    else
                        ImGui::TextDisabled("No attribute XP rates are configured.");
                    if (technique->role == "offense")
                        ImGui::TextDisabled("Combat XP: 1 credited hour on a successful hit; "
                            "%.0f h cap per attribute per encounter.",
                            session.balance().cultivation.combatTechniqueXpAttributeHourCap);
                    else if (technique->role == "defense")
                        ImGui::TextDisabled("Combat XP: 1 credited hour when the defense meets an attack; "
                            "%.0f h cap per attribute per encounter.",
                            session.balance().cultivation.combatTechniqueXpAttributeHourCap);
                    if (technique->id.rfind("custom_", 0) == 0 &&
                        ImGui::SmallButton(("Write manual##" + technique->id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::WriteTechniqueManual;
                        command.targetId = technique->id;
                        command.amount = 1.0;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    if (mastery.masteryLevel >= technique->maxLevel &&
                        mastery.rank < session.balance().technique.maxRankFromRefinement) {
                        ImGui::SameLine();
                        if (ImGui::SmallButton(("Refine##" + technique->id).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::RefineTechnique;
                            command.targetId = technique->id;
                            session.setStatus(session.execute(command).message);
                        }
                    }
                    if (mastery.masteryLevel >= technique->maxLevel && mastery.rank >= 2) {
                        ImGui::SameLine();
                        if (ImGui::SmallButton(("Derive##" + technique->id).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::DeriveTechnique;
                            command.targetId = technique->id;
                            command.customName = creationName_[0] != '\0'
                                ? creationName_ : technique->name + " Variant";
                            command.specPhysical = creationPhysical_;
                            command.specSoul = creationSoul_;
                            command.specPhysicalDefense = creationDefenseP_;
                            command.specSoulDefense = creationDefenseS_;
                            command.specSpeed = creationSpeed_;
                            command.specQiCost = creationQiCost_;
                            command.specStaminaCost = creationStaminaCost_;
                            command.amount = 1.0;
                            const auto result = session.execute(command);
                            session.setStatus(result.message);
                        }
                    }
                }
            }

                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Observation")) {
            ImGui::Text("Observation");
            ImGui::TextDisabled("Only techniques you have seen in combat or been shown can be "
                "observed. The first watch recognizes the form; the second learns it at a rank penalty.");
            int observable = 0;
            for (const auto& [techniqueId, source] : session.state().encounteredTechniques) {
                const auto* technique = data.technique(techniqueId);
                if (!technique) continue;
                const bool learned = std::find(character.learnedCombatSkills.begin(),
                    character.learnedCombatSkills.end(), techniqueId) !=
                    character.learnedCombatSkills.end();
                if (learned) continue;
                ++observable;
                const bool recognized = std::find(session.state().observedTechniques.begin(),
                    session.state().observedTechniques.end(), techniqueId) !=
                    session.state().observedTechniques.end();
                ImGui::PushID(techniqueId.c_str());
                if (ImGui::CollapsingHeader(technique->name.c_str())) {
                    ImGui::TextDisabled("Source: %s", source.c_str());
                    ImGui::TextDisabled("Role: %s | Base rank %d | Speed %.2f",
                        technique->role.c_str(), technique->rank, technique->speed);
                    ImGui::Text("Progress: %s", recognized
                        ? "recognized - one more watch reconstructs it"
                        : "unrecognized - the first watch");
                    ImGui::ProgressBar(recognized ? 0.5f : 0.0f, ImVec2(240.0f, 0.0f));
                    if (ImGui::Button(recognized ? "Reconstruct (2h)" : "Recognize (2h)")) {
                        core::Command command;
                        command.type = core::CommandType::ObserveTechnique;
                        command.targetId = techniqueId;
                        command.amount = 2.0;
                        session.setStatus(session.execute(command).message);
                    }
                }
                ImGui::PopID();
            }
            if (observable == 0)
                ImGui::TextDisabled("Nothing new to observe. Fight or train beside technique users to see more.");

                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Training")) {
            ImGui::Text("Deliberate training");
            std::vector<const registry::TechniqueDefinition*> training;
            for (const auto* technique : known) {
                if (!technique->attributeXpPerHour.empty())
                    training.push_back(technique);
            }
            auto& activity = session.state().activity;
            if (training.empty()) {
                ImGui::TextDisabled("Learn a technique to practise it here. Pure conditioning and combat arts are both supported.");
            } else {
                const registry::TechniqueDefinition* activeTraining = nullptr;
                if (activity.active && activity.kind == core::ActivityKind::TechniqueTraining) {
                    for (const auto* technique : training) {
                        if (technique->id == activity.targetId) { activeTraining = technique; break; }
                    }
                }

                if (activeTraining) {
                    ImGui::TextColored(tokens::Gold500,
                        "Training in progress: %s (%d / %d h)", activeTraining->name.c_str(),
                        activity.completedHours, activity.totalHours);
                    ImGui::Text("Rates: %s", systems::techniqueXpRatesText(data, *activeTraining).c_str());
                    const int remaining = std::max(0, activity.totalHours - activity.completedHours);
                    if (remaining > 0) {
                        const auto projection = session.progression().estimateTechniqueTraining(
                            character, activeTraining->id, static_cast<double>(remaining),
                            activity.trainingXpMultiplier);
                        if (projection.success)
                            ImGui::Text("Projected for remaining %d h: %s", remaining,
                                systems::AttributeProgressionEngine::formatGains(projection).c_str());
                        if (!activity.buildingId.empty()) {
                            const auto* activeProperty = session.data().property(activity.buildingId);
                            ImGui::TextDisabled("Place: %s%s | place factor x%.2f%s",
                                activeProperty ? activeProperty->name.c_str()
                                               : activity.buildingId.c_str(),
                                activeProperty ? " - Training Room" : "",
                                activity.trainingXpMultiplier,
                                activity.trainingCostPerHour > 0
                                    ? (" | " + std::to_string(activity.trainingCostPerHour) +
                                       " " + core::currencyName(activity.trainingCurrency) +
                                       "/h").c_str() : "");
                        }
                    }
                    ImGui::BeginDisabled(remaining <= 0);
                    if (ImGui::Button("Advance 1 hour")) {
                        core::Command command;
                        command.type = core::CommandType::AdvanceActivity;
                        command.amount = 1.0;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    ImGui::EndDisabled();
                    disabledTooltip("Nothing remains to advance.");
                    ImGui::SameLine();
                    ImGui::BeginDisabled(remaining <= 0);
                    if (ImGui::Button("Advance remaining")) {
                        core::Command command;
                        command.type = core::CommandType::AdvanceActivity;
                        command.amount = static_cast<double>(remaining);
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    ImGui::EndDisabled();
                    disabledTooltip("Nothing remains to advance.");
                    ImGui::SameLine();
                    if (ImGui::Button("Stop training")) {
                        core::Command command;
                        command.type = core::CommandType::StopActivity;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    if (!activity.lastMessage.empty())
                        ImGui::TextWrapped("%s", activity.lastMessage.c_str());
                } else if (activity.active) {
                    ImGui::TextDisabled("Another activity is in progress (%s, %d / %d h).",
                        core::activityKindId(activity.kind), activity.completedHours, activity.totalHours);
                    if (ImGui::Button("Stop current activity")) {
                        core::Command command;
                        command.type = core::CommandType::StopActivity;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                } else {
                    trainingTechniqueIndex_ = std::clamp(trainingTechniqueIndex_, 0,
                        static_cast<int>(training.size()) - 1);
                    std::vector<const char*> names;
                    names.reserve(training.size());
                    for (const auto* technique : training) names.push_back(technique->name.c_str());
                    ImGui::SetNextItemWidth(260.0f);
                    ImGui::Combo("Training technique", &trainingTechniqueIndex_, names.data(),
                        static_cast<int>(names.size()));
                    const auto* selected = training[static_cast<std::size_t>(trainingTechniqueIndex_)];
                    ImGui::TextWrapped("%s", selected->description.c_str());
                    ImGui::Text("Rates: %s", systems::techniqueXpRatesText(data, *selected).c_str());
                    struct TrainingPlaceOption {
                        std::string label;
                        std::string propertyId;
                        std::string townId;
                        double multiplier{0.75};
                        int costPerHour{0};
                        bool present{true};
                    };
                    std::vector<TrainingPlaceOption> places;
                    places.push_back({"Open ground (solo, x0.75)", "", "", 0.75, 0, true});
                    for (const auto& [ownedId, ownedState] : session.state().ownedProperties) {
                        if (ownedState.readyFacilityGrade("training_room",
                                session.state().world.day) <= 0)
                            continue;
                        const auto* prop = session.data().property(ownedId);
                        if (!prop) continue;
                        const auto info = session.trainingFacilityInfo("physical_training",
                            ownedId, prop->townId);
                        TrainingPlaceOption option;
                        char label[220];
                        std::snprintf(label, sizeof(label),
                            "%s - Training Room (x%.2f, %d %s/h)%s",
                            prop->name.c_str(), info.xpMultiplier, info.costPerHour,
                            core::currencyName(info.currency),
                            session.atProperty(ownedId) ? "" : " [enter property]");
                        option.label = label;
                        option.propertyId = ownedId;
                        option.townId = prop->townId;
                        option.multiplier = info.xpMultiplier;
                        option.costPerHour = info.costPerHour;
                        option.present = session.atProperty(ownedId);
                        places.push_back(std::move(option));
                    }
                    trainingContextIndex_ = std::clamp(trainingContextIndex_, 0,
                        static_cast<int>(places.size()) - 1);
                    std::vector<const char*> placeNames;
                    for (const auto& place : places) placeNames.push_back(place.label.c_str());
                    ImGui::SetNextItemWidth(420.0f);
                    ImGui::Combo("Training place", &trainingContextIndex_, placeNames.data(),
                        static_cast<int>(placeNames.size()));
                    const auto& chosenPlace = places[static_cast<std::size_t>(
                        trainingContextIndex_)];
                    ImGui::TextDisabled("Insight practice factor x%.2f | place factor x%.2f%s",
                        session.progression().deliberateTrainingInsightFactor(character,
                            *selected),
                        chosenPlace.multiplier,
                        selected->role == "training" ? " | conditioning exempt" : "");
                    ImGui::SetNextItemWidth(160.0f);
                    ImGui::InputInt("Duration (whole hours)", &trainingHours_);
                    trainingHours_ = std::clamp(trainingHours_, 1, 168);
                    const auto projection = session.progression().estimateTechniqueTraining(
                        character, selected->id, static_cast<double>(trainingHours_),
                        chosenPlace.multiplier);
                    if (projection.success) {
                        ImGui::Text("Projected for %d h: %s", trainingHours_,
                            systems::AttributeProgressionEngine::formatGains(projection).c_str());
                    } else {
                        ImGui::TextDisabled("%s", projection.message.c_str());
                    }
                    ImGui::BeginDisabled(!chosenPlace.present);
                    if (ImGui::Button("Begin training")) {
                        core::Command command;
                        command.type = core::CommandType::BeginActivity;
                        command.activityKind = core::ActivityKind::TechniqueTraining;
                        command.targetId = selected->id;
                        command.buildingId = chosenPlace.propertyId;
                        command.locationId = chosenPlace.propertyId.empty()
                            ? "" : chosenPlace.townId;
                        command.amount = static_cast<double>(trainingHours_);
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    ImGui::EndDisabled();
                    if (!chosenPlace.present)
                        ImGui::TextDisabled("Enter that owned property (Civic > Enter / manage) to use its Training Room.");
                }
            }

                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Creation")) {
            ImGui::Text("Create technique");
            {
                double totalCreationXp = 0.0;
                for (const auto& [id, xp] : character.attributeCreationXp) { (void)id; totalCreationXp += xp; }
                for (const auto& [id, xp] : character.affinityCreationXp) { (void)id; totalCreationXp += xp; }
                ImGui::TextDisabled("Creation level %d | stat budget %.0f",
                    session.techniques().creationLevel(totalCreationXp),
                    session.techniques().creationBudget(character));
                ImGui::SetNextItemWidth(260.0f);
                ImGui::InputText("Name", creationName_, sizeof(creationName_));
                const char* roles[] = {"offense", "defense", "training"};
                ImGui::SetNextItemWidth(160.0f);
                ImGui::Combo("Role", &creationRoleIndex_, roles, IM_ARRAYSIZE(roles));
                std::vector<std::string> elementIds{""};
                std::vector<const char*> elementNames{"(none)"};
                for (const auto& element : data.elements()) {
                    elementIds.push_back(element.id);
                    elementNames.push_back(element.name.c_str());
                }
                creationElementIndex_ = std::clamp(creationElementIndex_, 0,
                    static_cast<int>(elementNames.size()) - 1);
                ImGui::SetNextItemWidth(200.0f);
                ImGui::Combo("Element", &creationElementIndex_, elementNames.data(),
                    static_cast<int>(elementNames.size()));
                ImGui::DragFloat("Physical damage", &creationPhysical_, 0.1f, 0.0f, 100.0f);
                ImGui::DragFloat("Soul damage", &creationSoul_, 0.1f, 0.0f, 100.0f);
                ImGui::DragFloat("Physical defense", &creationDefenseP_, 0.1f, 0.0f, 100.0f);
                ImGui::DragFloat("Soul defense", &creationDefenseS_, 0.1f, 0.0f, 100.0f);
                ImGui::DragFloat("Speed", &creationSpeed_, 0.05f, 0.1f, 5.0f);
                ImGui::DragFloat("Qi cost", &creationQiCost_, 0.1f, 0.0f, 100.0f);
                ImGui::DragFloat("Stamina cost", &creationStaminaCost_, 0.1f, 0.0f, 100.0f);
                const double allocation = static_cast<double>(creationPhysical_ +
                    creationSoul_ + creationDefenseP_ + creationDefenseS_);
                const double budget = session.techniques().creationBudget(character);
                ImGui::ProgressBar(budget > 0.0
                        ? static_cast<float>(std::clamp(allocation / budget, 0.0, 1.0))
                        : 0.0f,
                    ImVec2(260.0f, 0.0f), "");
                ImGui::SameLine();
                ImGui::TextDisabled("%.0f / %.0f allocated", allocation, budget);
                if (allocation > budget + 1.0e-9)
                    ImGui::TextColored(tokens::Cinnabar,
                        "Over budget: the formation will reject this allocation.");
                else if (allocation > budget * 0.75)
                    ImGui::TextColored(tokens::Warning,
                        "Above 75%% of budget: a flawed form is much more likely.");
                const bool canCreate = allocation > 0.0 && allocation <= budget + 1.0e-9 &&
                    creationName_[0] != '\0';
                ImGui::BeginDisabled(!canCreate);
                if (ImGui::Button("Create technique")) {
                    core::Command command;
                    command.type = core::CommandType::CreateTechnique;
                    command.targetId = roles[creationRoleIndex_];
                    command.customName = creationName_;
                    command.specElementId =
                        elementIds[static_cast<std::size_t>(creationElementIndex_)];
                    command.specPhysical = creationPhysical_;
                    command.specSoul = creationSoul_;
                    command.specPhysicalDefense = creationDefenseP_;
                    command.specSoulDefense = creationDefenseS_;
                    command.specSpeed = creationSpeed_;
                    command.specQiCost = creationQiCost_;
                    command.specStaminaCost = creationStaminaCost_;
                    command.amount = 1.0;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::TextDisabled("Write manuals from the Inventory after creating.");
            }
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Styles")) {
            beginPanel("sheet-styles-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            if (data.combatStyles().empty()) {
                ImGui::TextDisabled("No combat styles are configured.");
            } else {
                for (const auto& style : data.combatStyles()) {
                    if (!ImGui::CollapsingHeader(style.name.c_str())) continue;
                    const int level = session.combatStyles().levelFor(character, style.id);
                    const double experience = session.combatStyles().experienceFor(character, style.id);
                    const auto* current = session.combatStyles().levelEntry(style, level);
                    const auto* next = session.combatStyles().levelEntry(style, level + 1);
                    const double currentThreshold = current ? current->experienceRequired : 0.0;
                    const double nextThreshold = next ? next->experienceRequired : currentThreshold;
                    const float progress = next && nextThreshold > currentThreshold
                        ? static_cast<float>(std::clamp((experience - currentThreshold) /
                            (nextThreshold - currentThreshold), 0.0, 1.0)) : 1.0f;
                    ImGui::TextDisabled("%s | Rank %d — %s", style.category.c_str(), level,
                        current ? current->name.c_str() : "Untrained");
                    ImGui::TextWrapped("%s", style.description.c_str());
                    ImGui::ProgressBar(progress, ImVec2(260.0f, 0.0f), "");
                    ImGui::TextDisabled("%.0f / %.0f XP%s", experience,
                        next ? nextThreshold : experience,
                        next ? "" : " (maximum)");
                    ImGui::Text("Passive: +%.1f%% damage, +%.1f%% speed, +%.1f%% defense, "
                        "-%.1f%% stamina, -%.1f%% Qi",
                        style.bonusPerLevel.damage * level * 100.0,
                        style.bonusPerLevel.speed * level * 100.0,
                        style.bonusPerLevel.physicalDefense * level * 100.0,
                        style.bonusPerLevel.staminaCostReduction * level * 100.0,
                        style.bonusPerLevel.qiCostReduction * level * 100.0);
                    for (const auto& unlock : style.unlocks) {
                        const auto* technique = data.technique(unlock.techniqueId);
                        if (!technique) continue;
                        const bool known = std::find(character.learnedCombatSkills.begin(),
                            character.learnedCombatSkills.end(), technique->id) !=
                            character.learnedCombatSkills.end();
                        if (known)
                            ImGui::BulletText("%s — learned", technique->name.c_str());
                        else if (level >= unlock.level)
                            ImGui::BulletText("%s — unlocked, learn from a trainer (%d stones)",
                                technique->name.c_str(), unlock.learnCost);
                        else
                            ImGui::BulletText("%s — requires rank %d", technique->name.c_str(),
                                unlock.level);
                    }
                }
            }
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Codex")) {
            beginPanel("sheet-codex-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            if (ImGui::CollapsingHeader("Attributes"))
                ImGui::TextWrapped("Nine core attributes: Strength, Dexterity, Constitution, "
                    "Spiritual Essence, Divine Sense, Qi Control, Physical Stamina, Qi Stamina, "
                    "and Insight. Grades D-S set growth. Insight speeds learning and sharpens "
                    "perception; Divine Sense fuels discovery and soul arts; Dexterity and "
                    "Strength shape speed, parry, and carrying capacity.");
            if (ImGui::CollapsingHeader("Realms"))
                ImGui::TextWrapped("Realms run from Mortal/Body Tempering through Qi Condensation, "
                    "Foundation Establishment, Golden Core, Nascent Soul, Deity Transformation, "
                    "Spatial Tempering, Body Integration, Grand Ascension, and the Immortal "
                    "realms up to Dao Ancestor. Each major realm multiplies core attributes "
                    "(3x, then 10x from Body Integration on), which also speeds travel and "
                    "gathering. Breakthroughs cost Qi scaled from the last success and can fail.");
            if (ImGui::CollapsingHeader("Combat"))
                ImGui::TextWrapped("Each round you choose an intent (attack, defend, flee) and a "
                    "technique. If both attack, the slower fighter reacts in Phase 2. Intent "
                    "hints are a read check: your Insight, Divine Sense, Dexterity, Qi Control, "
                    "and Spiritual Essence against the enemy's concealment. Fights are manual by "
                    "default; you can auto-resolve them from the World header or settings.");
            if (ImGui::CollapsingHeader("Crafting"))
                ImGui::TextWrapped("Alchemy and forging need a station, materials, and an ordered "
                    "process plan. Amounts matter as much as the plan. The minigame sets your "
                    "control, and recipes improve with practice. Materials are hidden until you "
                    "learn the matching knowledge list.");
            if (ImGui::CollapsingHeader("Society and favor"))
                ImGui::TextWrapped("Talking, gifts, errands, and shared work raise favor: "
                    "Stranger, Acquaintance, Friendly, Trusted, then Kin. Favor unlocks topics, "
                    "teachers, and services. Organization membership carries rank, reputation, "
                    "and relations with other organizations.");
            if (ImGui::CollapsingHeader("Time and travel"))
                ImGui::TextWrapped("The world clock advances in 10-minute ticks during timed "
                    "activities and travel. Roads are measured in minutes and days; weather, "
                    "mounts, movement arts, body speed, and realm speed all change the pace. "
                    "Camping and waystations keep long journeys sustainable.");
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Spiritual Root")) {
            beginPanel("sheet-spiritual-root-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            ImGui::TextUnformatted("Spiritual Root:");
            ImGui::SameLine();
            ImGui::TextColored(gradeColor(character.spiritualRoot.grade.c_str()), "%s grade",
                character.spiritualRoot.grade.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("| value %.2f | %s (birth-fixed; rare elixirs may mutate it)",
                character.spiritualRoot.currentValue,
                character.spiritualRoot.neutral ? "Neutral" : "Elementally aligned");
            ImGui::Text("Qi Recovery profile: grade %s | value %.1f (grows with passive recovery)",
                character.cultivation.qiRecoveryGrade.c_str(),
                character.cultivation.qiRecoveryValue);
            ImGui::Separator();
            ImGui::Text("Law comprehension (transcendent realm gates):");
            {
                bool anyLaw = false;
                for (const auto& element : data.elements()) {
                    if (element.category != "elemental_law" &&
                        element.category != "supreme_edict" &&
                        element.id != "space" && element.id != "time")
                        continue;
                    const auto track = character.lawComprehension.find(element.id);
                    const double value = track == character.lawComprehension.end()
                        ? 0.0 : track->second;
                    if (value <= 0.0) continue;
                    anyLaw = true;
                    ImGui::Text("  %s: %.0f / 100", element.name.c_str(), value);
                }
                if (!anyLaw) ImGui::TextDisabled("  No laws comprehended yet.");
            }
            if (!character.spiritualRoot.elementalLeanings.empty()) {
                ImGui::Text("Leanings:");
                for (const auto& elementId : character.spiritualRoot.elementalLeanings) {
                    ImGui::SameLine();
                    if (const auto* element = data.element(elementId))
                        ImGui::Text("[%s]", element->name.c_str());
                    else
                        ImGui::Text("[%s]", elementId.c_str());
                }
            }
            ImGui::Separator();
            if (ImGui::BeginTable("root-affinities", 6, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                ImGui::TableSetupColumn("Element");
                ImGui::TableSetupColumn("Grade");
                ImGui::TableSetupColumn("Value");
                ImGui::TableSetupColumn("XP");
                ImGui::TableSetupColumn("Learning");
                ImGui::TableSetupColumn("Resist / Comp.");
                ImGui::TableHeadersRow();
                for (const auto& element : data.elements()) {
                    const auto found = character.affinities.find(element.id);
                    if (found == character.affinities.end()) continue;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(element.name.c_str());
                    ImGui::TableNextColumn();
                    ImGui::TextColored(gradeColor(found->second.grade.c_str()), "%s",
                        found->second.grade.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", found->second.currentValue);
                    ImGui::TableNextColumn();
                    const double nextValue = session.affinities().experienceToNextValue(found->second);
                    if (nextValue > 0.0)
                        ImGui::Text("%.1f / %.1f", found->second.experience, nextValue);
                    else
                        ImGui::TextDisabled("%.1f / max", found->second.experience);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f", found->second.learningSpeed);
                    ImGui::TableNextColumn(); ImGui::Text("%.2f / %.2f",
                        found->second.resistance, found->second.comprehension);
                }
                ImGui::EndTable();
            }

            ImGui::Separator();
            ImGui::Text("Deliberate affinity study");
            std::vector<const registry::ElementDefinition*> affinityElements;
            for (const auto& element : data.elements()) {
                if (character.affinities.contains(element.id)) affinityElements.push_back(&element);
            }
            auto& affinityActivity = session.state().activity;
            if (affinityElements.empty()) {
                ImGui::TextDisabled("No affinity profiles are available.");
            } else if (affinityActivity.active &&
                       affinityActivity.kind == core::ActivityKind::AffinityStudy) {
                const auto* element = data.element(affinityActivity.targetId);
                ImGui::TextColored(tokens::Gold500,
                    "Studying %s (%d / %d h)", element ? element->name.c_str() : affinityActivity.targetId.c_str(),
                    affinityActivity.completedHours, affinityActivity.totalHours);
                const int remaining = std::max(0,
                    affinityActivity.totalHours - affinityActivity.completedHours);
                if (remaining > 0) {
                    const auto projection = session.affinities().estimateStudy(character,
                        affinityActivity.targetId, static_cast<double>(remaining));
                    if (projection.success)
                        ImGui::Text("Projected: %s", projection.message.c_str());
                }
                ImGui::BeginDisabled(remaining <= 0);
                if (ImGui::Button("Advance study 1 hour")) {
                    core::Command command;
                    command.type = core::CommandType::AdvanceActivity;
                    command.amount = 1.0;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::EndDisabled();
                disabledTooltip("Nothing remains to advance.");
                ImGui::SameLine();
                ImGui::BeginDisabled(remaining <= 0);
                if (ImGui::Button("Advance remaining")) {
                    core::Command command;
                    command.type = core::CommandType::AdvanceActivity;
                    command.amount = static_cast<double>(remaining);
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::EndDisabled();
                disabledTooltip("Nothing remains to advance.");
                ImGui::SameLine();
                if (ImGui::Button("Stop study")) {
                    core::Command command;
                    command.type = core::CommandType::StopActivity;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                if (!affinityActivity.lastMessage.empty())
                    ImGui::TextWrapped("%s", affinityActivity.lastMessage.c_str());
            } else if (affinityActivity.active) {
                ImGui::TextDisabled("Another activity is in progress (%s, %d / %d h).",
                    core::activityKindId(affinityActivity.kind), affinityActivity.completedHours,
                    affinityActivity.totalHours);
                if (ImGui::Button("Stop current activity")) {
                    core::Command command;
                    command.type = core::CommandType::StopActivity;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
            } else {
                affinityStudyIndex_ = std::clamp(affinityStudyIndex_, 0,
                    static_cast<int>(affinityElements.size()) - 1);
                std::vector<const char*> names;
                names.reserve(affinityElements.size());
                for (const auto* element : affinityElements) names.push_back(element->name.c_str());
                ImGui::SetNextItemWidth(240.0f);
                ImGui::Combo("Affinity", &affinityStudyIndex_, names.data(),
                    static_cast<int>(names.size()));
                const auto* element = affinityElements[static_cast<std::size_t>(affinityStudyIndex_)];
                ImGui::SetNextItemWidth(160.0f);
                ImGui::InputInt("Study hours", &affinityStudyHours_);
                affinityStudyHours_ = std::clamp(affinityStudyHours_, 1, 168);
                const auto projection = session.affinities().estimateStudy(character, element->id,
                    static_cast<double>(affinityStudyHours_));
                if (projection.success)
                    ImGui::Text("Projected: %s", projection.message.c_str());
                if (ImGui::Button("Begin affinity study")) {
                    core::Command command;
                    command.type = core::CommandType::BeginActivity;
                    command.activityKind = core::ActivityKind::AffinityStudy;
                    command.targetId = element->id;
                    command.amount = static_cast<double>(affinityStudyHours_);
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
            }
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Anatomy")) {
            beginPanel("sheet-anatomy-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            if (ImGui::BeginTable("character-anatomy", 5,
                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Node");
                ImGui::TableSetupColumn("Category");
                ImGui::TableSetupColumn("Integrity");
                ImGui::TableSetupColumn("Str / Dex output");
                ImGui::TableSetupColumn("Status");
                ImGui::TableHeadersRow();
                for (const auto& [id, node] : character.anatomy.nodes) {
                    (void)id;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(node.category.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.0f / %.0f", node.integrity, node.maximumIntegrity);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f / %.1f",
                        node.strengthOutput, node.dexterityOutput);
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(
                        node.soulNode ? "soul"
                            : (node.dismembered ? "dismembered"
                                : (node.destroyed ? "destroyed" : "-")));
                }
                ImGui::EndTable();
            }
            ImGui::Separator();
            ImGui::Text("Injuries");
            if (character.injuries.empty()) {
                ImGui::TextDisabled("No active injuries.");
            } else {
                int healingPills = 0;
                for (const auto& stack : character.inventory.stacks)
                    if (stack.itemId == "healing_pill") healingPills += stack.quantity;
                const auto clinics = session.currentTownClinics();
                for (const auto& injury : character.injuries) {
                    ImGui::PushID(injury.id.c_str());
                    const auto node = character.anatomy.nodes.find(injury.anatomyNode);
                    const double condition = node == character.anatomy.nodes.end()
                        ? 0.0
                        : std::clamp(node->second.integrity /
                            std::max(0.001, node->second.maximumIntegrity), 0.0, 1.0);
                    ImGui::Text("%s — %s (%s)", injury.description.c_str(),
                        core::injurySeverityId(injury.severity),
                        node == character.anatomy.nodes.end() ? injury.anatomyNode.c_str()
                                                              : node->second.name.c_str());
                    ImGui::TextDisabled("Recovery: %.1f / %.1f h | anatomy at %.0f%%%s",
                        injury.healingHoursRemaining, injury.totalHealingHours, condition * 100.0,
                        injury.requiresTreatment && !injury.treated ? " | treatment required" : "");
                    if (injury.requiresTreatment && !injury.treated) {
                        ImGui::TextDisabled("Treatment consumes 1 Minor Healing Pill (%d available).",
                            healingPills);
                        ImGui::BeginDisabled(healingPills <= 0);
                        if (ImGui::Button("Treat injury")) {
                            core::Command command;
                            command.type = core::CommandType::TreatInjury;
                            command.targetId = injury.id;
                            const auto result = session.execute(command);
                            session.setStatus(result.message);
                        }
                        ImGui::EndDisabled();
                        disabledTooltip("You have no Minor Healing Pill.");
                    }
                    {
                        const app::GameSession::ClinicInfo* eligible = nullptr;
                        std::string blockedReason;
                        for (const auto& clinic : clinics) {
                            if (!clinic.open) continue;
                            std::string reason;
                            if (session.injuryTreatableAtClinic(injury, clinic, reason)) {
                                eligible = &clinic;
                                break;
                            }
                            if (blockedReason.empty()) blockedReason = reason;
                        }
                        if (eligible != nullptr) {
                            const bool inside = session.isInsideClinic(eligible->buildingId);
                            ImGui::BeginDisabled(!inside);
                            if (ImGui::Button(("Clinic care (" + std::to_string(eligible->fee) +
                                    "g)##" + injury.id).c_str())) {
                                core::Command command;
                                command.type = core::CommandType::ClinicTreat;
                                command.targetId = injury.id;
                                command.buildingId = eligible->buildingId;
                                const auto result = session.execute(command);
                                session.setStatus(result.message);
                            }
                            ImGui::EndDisabled();
                            ImGui::SameLine();
                            ImGui::TextDisabled("%s, %s — %s", eligible->name.c_str(),
                                eligible->doctorName.c_str(),
                                inside ? "ready" : "enter the clinic");
                            disabledTooltip("Enter that clinic to receive treatment.");
                        } else {
                            ImGui::TextDisabled("Clinic care unavailable: %s",
                                blockedReason.empty() ? "no open clinic here"
                                                      : blockedReason.c_str());
                        }
                    }
                    ImGui::PopID();
                }
            }
            ImGui::Separator();
            ImGui::Text("Ailments");
            if (character.ailments.empty()) {
                ImGui::TextDisabled("No active ailments.");
            } else {
                for (const auto& ailment : character.ailments) {
                    ImGui::PushID(ailment.id.c_str());
                    ImGui::Text("%s (%s, %s)", ailment.description.c_str(),
                        ailment.kind.c_str(), core::injurySeverityId(ailment.severity));
                    if (ailment.hoursRemaining < 0.0)
                        ImGui::TextDisabled("Permanent until cured (%s).", ailment.cureTag.c_str());
                    else
                        ImGui::TextDisabled("%.1f / %.1f h remaining.", ailment.hoursRemaining,
                            ailment.totalHours);
                    if (ailment.kind != "curse") {
                        const auto clinics = session.currentTownClinics();
                        const app::GameSession::ClinicInfo* openClinic = nullptr;
                        for (const auto& clinic : clinics)
                            if (clinic.open) { openClinic = &clinic; break; }
                        ImGui::BeginDisabled(openClinic == nullptr);
                        if (ImGui::Button(("Treat at clinic##" + ailment.id).c_str()) &&
                            openClinic != nullptr) {
                            core::Command command;
                            command.type = core::CommandType::ClinicTreat;
                            command.targetId = ailment.id;
                            command.buildingId = openClinic->buildingId;
                            const auto result = session.execute(command);
                            session.setStatus(result.message);
                        }
                        ImGui::EndDisabled();
                        if (openClinic != nullptr) {
                            ImGui::SameLine();
                            ImGui::TextDisabled("%s, %s — %dg", openClinic->name.c_str(),
                                openClinic->doctorName.c_str(), openClinic->fee);
                        } else {
                            ImGui::TextDisabled("No doctor is on duty in a clinic here.");
                        }
                    } else {
                        ImGui::TextDisabled("Only Heavenly Medicine can cleanse this curse.");
                    }
                    ImGui::PopID();
                }
            }
            endPanel();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Society")) {
            beginPanel("sheet-society-panel", nullptr, ImVec2(0.0f, 0.0f), true);
            sectionHeader("Organizations");
            if (character.society.memberships.empty()) {
                emptyState("No organizational membership.");
            } else if (ImGui::BeginTable("society-memberships", 6,
                    ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                        ImGuiTableFlags_SizingStretchProp)) {
                ImGui::TableSetupColumn("Organization");
                ImGui::TableSetupColumn("Rank");
                ImGui::TableSetupColumn("Service");
                ImGui::TableSetupColumn("Reputation");
                ImGui::TableSetupColumn("Contribution");
                ImGui::TableSetupColumn("Loyalty");
                ImGui::TableHeadersRow();
                for (const auto& membership : character.society.memberships) {
                    const auto found = std::find_if(data.organizations().begin(),
                        data.organizations().end(), [&membership](const auto& organization) {
                            return organization.id == membership.organizationId;
                        });
                    const std::string name = found == data.organizations().end()
                        ? membership.organizationId : found->name;
                    ImGui::TableNextRow();
                    ImGui::TableNextColumn();
                    ImGui::TextUnformatted(name.c_str());
                    ImGui::TableNextColumn(); ImGui::TextUnformatted(membership.rankId.c_str());
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", membership.service);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", membership.reputation);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", membership.contribution);
                    ImGui::TableNextColumn(); ImGui::Text("%.1f", membership.loyalty);
                }
                ImGui::EndTable();
            }
            sectionHeader("Family and will");
            {
                const auto npcName = [&session](const std::string& persistentId) {
                    for (const auto& npc : session.state().world.npcs)
                        if (npc.persistentId == persistentId) return npc.character.name;
                    return persistentId;
                };
                if (character.spouseId.empty())
                    ImGui::TextDisabled("Unmarried. Use the Marry button in the World screen people panel.");
                else
                    ImGui::Text("Spouse: %s", npcName(character.spouseId).c_str());
                if (character.childIds.empty()) {
                    ImGui::TextDisabled("No children recorded.");
                } else {
                    std::string children;
                    for (const auto& childId : character.childIds) {
                        if (!children.empty()) children += ", ";
                        children += npcName(childId);
                    }
                    ImGui::TextWrapped("Children: %s", children.c_str());
                }
                int totalPercent = 0;
                for (const auto& [heirId, pct] : character.willPercent) {
                    (void)heirId;
                    totalPercent += pct;
                }
                ImGui::TextDisabled("Editable will — allocations total %d%% (max 100%%).",
                    totalPercent);
                // Eligible heirs: spouse, children, and living family members.
                std::vector<const core::Npc*> heirs;
                for (const auto& npc : session.state().world.npcs) {
                    if (!npc.alive) continue;
                    const bool isChild = std::find(character.childIds.begin(),
                        character.childIds.end(), npc.persistentId) !=
                        character.childIds.end();
                    const bool isSpouse = character.spouseId == npc.persistentId;
                    const bool isFamily = !character.familyId.empty() &&
                        npc.character.familyId == character.familyId;
                    if (isChild || isSpouse || isFamily) heirs.push_back(&npc);
                }
                if (heirs.empty()) {
                    ImGui::TextDisabled("No living spouse, children, or family can inherit yet.");
                }
                for (const auto* npc : heirs) {
                    ImGui::PushID(npc->persistentId.c_str());
                    const auto willIt = character.willPercent.find(npc->persistentId);
                    int percent = willIt == character.willPercent.end() ? 0 : willIt->second;
                    ImGui::TextUnformatted(npc->character.name.c_str());
                    ImGui::SameLine();
                    ImGui::SetNextItemWidth(90.0f);
                    if (ImGui::InputInt("##will-percent", &percent, 5, 25)) {
                        percent = std::clamp(percent, 0, 100);
                        core::Command command;
                        command.type = core::CommandType::WriteWill;
                        command.targetId = npc->persistentId;
                        command.amount = static_cast<double>(percent);
                        session.setStatus(session.execute(command).message);
                    }
                    ImGui::SameLine();
                    if (ImGui::SmallButton(percent > 0 ? "Update will" : "Clear will")) {
                        core::Command command;
                        command.type = core::CommandType::WriteWill;
                        command.targetId = npc->persistentId;
                        command.amount = static_cast<double>(percent);
                        session.setStatus(session.execute(command).message);
                    }
                    if (percent == 0) {
                        ImGui::SameLine();
                        ImGui::TextDisabled("no bequest");
                    } else {
                        ImGui::SameLine();
                        ImGui::TextDisabled("%d%% bequest", percent);
                    }
                    ImGui::PopID();
                }
                if (totalPercent > 0 && totalPercent <= 100) {
                    ImGui::TextDisabled("At succession, named kin receive their bequests; "
                        "siblings left out or given less than the heir react accordingly.");
                }
            }
            sectionHeader("Known techniques");
            for (const auto& skillId : character.learnedCombatSkills) {
                const auto* technique = data.technique(skillId);
                ImGui::BulletText("%s", technique ? technique->name.c_str() : skillId.c_str());
            }
            endPanel();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace terra::ui
