#include "CultivationScreen.h"

#include "Theme.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include "theme/Tokens.h"
#include "systems/AnatomyOutput.h"

#include <imgui.h>
#include <algorithm>
#include <string>

namespace terra::ui {

void CultivationScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    (void)screen;
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    auto& character = session.character();
    systems::refreshEffectiveMaximumQi(character);
    const auto& data = session.data();
    auto& engine = session.cultivation();
    const auto* stage = engine.currentStage(character.cultivation);
    const auto* realm = engine.currentRealm(character.cultivation);
    std::string nextRealmId;
    const auto* next = engine.nextStage(character.cultivation, &nextRealmId);
    const auto* nextRealm = next ? engine.realmFor(nextRealmId) : nullptr;
    const double nextCost = engine.nextBreakthroughCost(character.cultivation);
    const double difficulty = engine.effectiveBreakthroughDifficulty(character.cultivation);
    const double chance = engine.breakthroughChance(character, character.cultivation);
    const double ambientQi = session.currentAmbientDensity();
    const double elementalFactor = session.currentElementalFactor();
    const auto perHour = engine.estimateMeditation(character, character.cultivation,
        1.0, ambientQi, elementalFactor);

    beginMainScreen("Cultivation");
    pageHeader("Cultivation", "Methods, meditation, and breakthroughs");

    // ---------------------------------------------------------------
    // Realm summary
    // ---------------------------------------------------------------
    beginPanel("cultivation-summary", nullptr,
        ImVec2(0.0f, std::max(108.0f, ImGui::GetTextLineHeightWithSpacing() * 4.6f)));
    ImGui::TextColored(tokens::Gold500, "%s",
        realm ? realm->name.c_str() : character.cultivation.realmId.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("- %s%s%s", stage ? stage->name.c_str() : "Unknown stage",
        realm ? " | " : "", realm ? realm->realmGroup.c_str() : "");
    ImGui::PushItemWidth(ImGui::GetContentRegionAvail().x * 0.55f);
    statBar("Qi", character.cultivation.currentQi, character.cultivation.maximumQi,
        nullptr, tokens::Jade500);
    ImGui::PopItemWidth();
    ImGui::TextDisabled("Recovery %.4f/day | realm growth %.2fx | meditation per hour: "
        "Qi +%.4f potential, max Qi +%.4f",
        character.cultivation.qiRecoveryPerDay,
        engine.currentQiGrowthMultiplier(character.cultivation),
        perHour.qiPotential, perHour.maximumQiGained);
    ImGui::TextDisabled("Meridian quality %.3f | live multiplier %.3fx | max Qi %.2f (base %.2f)",
        systems::meridianQuality(character), systems::meridianMultiplier(character),
        character.cultivation.maximumQi, character.cultivation.baseMaximumQi);
    ImGui::TextDisabled("Environment: %s", session.environmentSummary().c_str());
    endPanel();

    const float bodyHeight = std::max(320.0f, ImGui::GetContentRegionAvail().y - 2.0f);
    const float leftHeight = bodyHeight * 0.62f;
    const float rightTopHeight = bodyHeight * 0.42f;

    if (ImGui::BeginTable("cultivation-columns", 2, ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();

        // -----------------------------------------------------------
        // Methods
        // -----------------------------------------------------------
        beginPanel("cultivation-methods", "Methods", ImVec2(0.0f, leftHeight), true);

        const core::CultivationMethodState* activeState = nullptr;
        for (const auto& method : character.cultivation.methods) {
            if (method.activelyCultivated) {
                activeState = &method;
                break;
            }
        }
        const registry::MethodDefinition* activeDefinition =
            activeState ? data.method(activeState->id) : nullptr;

        sectionHeader("Active method");
        if (activeState != nullptr) {
            const char* grade = activeDefinition ? activeDefinition->grade.c_str() : "?";
            ImGui::TextColored(tokens::Gold500, "%s",
                activeDefinition ? activeDefinition->name.c_str()
                                 : activeState->name.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("(%s grade)", grade);
            ImGui::TextDisabled("Mastery %s | %.1f XP | %s%s",
                activeState->masteryRank >= 3 ? "Master" :
                activeState->masteryRank >= 2 ? "Initiate" : "Novice",
                activeState->methodExperience,
                activeState->compatibilityTier >= 3 ? "Compatible" :
                activeState->compatibilityTier == 2 ? "Stable" :
                activeState->compatibilityTier == 1 ? "Straining" : "Incompatible",
                activeState->flawed && activeState->flawRevealed ? " | flawed" : "");
            if (activeState->revealed || session.state().masterMode) {
                ImGui::Text("Talent %.2fx | recovery spec %.2fx | capacity spec %.2fx",
                    activeState->talentMultiplier, activeState->qiRecoveryMultiplier,
                    activeState->qiCapacityMultiplier);
            } else {
                ImGui::TextDisabled("Method properties are hidden until studied or appraised.");
            }
            if (activeDefinition != nullptr && !activeDefinition->description.empty())
                ImGui::TextWrapped("%s", activeDefinition->description.c_str());
        } else {
            ImGui::TextDisabled("No method is actively cultivated. Cultivation is only %.0f%% effective.",
                session.balance().cultivation.noActiveMethodCultivationMultiplier * 100.0);
        }

        const auto& methods = character.cultivation.methods;
        sectionHeader("Method library");
        if (methods.empty()) {
            emptyState("The character has not learned a cultivation method yet.");
        } else if (ImGui::BeginTable("methods-table", 5,
                       ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_SizingStretchProp)) {
            ImGui::TableSetupColumn("Method");
            ImGui::TableSetupColumn("Grade", ImGuiTableColumnFlags_WidthFixed, 52.0f);
            ImGui::TableSetupColumn("Talent", ImGuiTableColumnFlags_WidthFixed, 62.0f);
            ImGui::TableSetupColumn("Mastery");
            ImGui::TableSetupColumn("##active", ImGuiTableColumnFlags_WidthFixed, 78.0f);
            ImGui::TableHeadersRow();
            for (const auto& method : methods) {
                const auto* definition = data.method(method.id);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(definition ? definition->name.c_str()
                                                 : method.name.c_str());
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(definition ? definition->grade.c_str() : "-");
                ImGui::TableNextColumn();
                if (method.revealed || session.state().masterMode) {
                    if (method.talentMultiplier > 0.0) ImGui::Text("%.2fx", method.talentMultiplier);
                    else ImGui::TextDisabled("-");
                } else {
                    ImGui::TextDisabled("hidden");
                }
                ImGui::TableNextColumn();
                ImGui::Text("%s %.0f XP%s",
                    method.masteryRank >= 3 ? "Master" :
                    method.masteryRank >= 2 ? "Initiate" : "Novice",
                    method.methodExperience,
                    method.flawed && method.flawRevealed ? " | flawed" : "");
                ImGui::TableNextColumn();
                ImGui::BeginDisabled(method.activelyCultivated);
                if (ImGui::SmallButton(("Cultivate##" + method.id).c_str())) {
                    core::Command command;
                    command.type = core::CommandType::SwitchMethod;
                    command.targetId = method.id;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::EndDisabled();
                disabledTooltip("This method is already active.");
            }
            ImGui::EndTable();
        }
        endPanel();

        // -----------------------------------------------------------
        // Create method
        // -----------------------------------------------------------
        beginPanel("cultivation-create-method", "Create Method", ImVec2(0.0f, 0.0f));
        ImGui::SetNextItemWidth(240.0f);
        ImGui::InputText("Name", methodName_, sizeof(methodName_));
        {
            std::vector<const char*> elementNames;
            for (const auto& element : data.elements()) elementNames.push_back(element.name.c_str());
            methodElementIndex_ = std::clamp(methodElementIndex_, 0,
                static_cast<int>(elementNames.size()) - 1);
            ImGui::SetNextItemWidth(180.0f);
            ImGui::Combo("Element", &methodElementIndex_, elementNames.data(),
                static_cast<int>(elementNames.size()));
        }
        if (actionButton("Create method", ActionVariant::Primary)) {
            core::Command command;
            command.type = core::CommandType::CreateMethod;
            command.customName = methodName_;
            command.targetId = "C";
            command.specElementId = data.elements().empty() ? std::string{}
                : data.elements()[static_cast<std::size_t>(methodElementIndex_)].id;
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }
        ImGui::SameLine();
        ImGui::TextDisabled("Needs creation insight from training and study.");
        endPanel();

        ImGui::TableNextColumn();

        // -----------------------------------------------------------
        // Meditation
        // -----------------------------------------------------------
        beginPanel("cultivation-meditation", "Meditation", ImVec2(0.0f, rightTopHeight), true);
        auto& meditationActivity = session.state().activity;
        if (meditationActivity.active &&
            meditationActivity.kind == core::ActivityKind::Meditation) {
            ImGui::TextColored(tokens::Gold500, "Meditating (%d / %d h)",
                meditationActivity.completedHours, meditationActivity.totalHours);
            const int remaining = std::max(0,
                meditationActivity.totalHours - meditationActivity.completedHours);
            if (remaining > 0) {
                const auto remainingPreview = engine.estimateMeditation(character,
                    character.cultivation, static_cast<double>(remaining),
                    ambientQi, elementalFactor);
                ImGui::Text("Projected for remaining %d h: Qi +%.3f | max Qi +%.3f",
                    remaining, remainingPreview.qiGained, remainingPreview.maximumQiGained);
            }
            if (actionButton("Advance 1 hour", ActionVariant::Secondary, ImVec2(0.0f, 0.0f),
                    remaining > 0, "The meditation is already complete.")) {
                core::Command command;
                command.type = core::CommandType::AdvanceActivity;
                command.amount = 1.0;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::SameLine();
            if (actionButton("Complete", ActionVariant::Primary, ImVec2(0.0f, 0.0f),
                    remaining > 0, "The meditation is already complete.")) {
                core::Command command;
                command.type = core::CommandType::AdvanceActivity;
                command.amount = static_cast<double>(remaining);
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::SameLine();
            if (ImGui::Button("Stop")) {
                core::Command command;
                command.type = core::CommandType::StopActivity;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            if (!meditationActivity.lastMessage.empty())
                ImGui::TextWrapped("%s", meditationActivity.lastMessage.c_str());
        } else if (meditationActivity.active) {
            ImGui::TextDisabled("Another activity is in progress (%s, %d / %d h).",
                core::activityKindId(meditationActivity.kind),
                meditationActivity.completedHours, meditationActivity.totalHours);
            if (ImGui::Button("Stop current activity")) {
                core::Command command;
                command.type = core::CommandType::StopActivity;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
        } else {
            ImGui::SliderFloat("Hours", &meditationHours_, 1.0f, 72.0f, "%.0f h");
            const auto preview = engine.estimateMeditation(character,
                character.cultivation, meditationHours_, ambientQi, elementalFactor);
            ImGui::Text("Expected: Qi +%.3f (potential %.3f) | max Qi +%.3f",
                preview.qiGained, preview.qiPotential, preview.maximumQiGained);
            if (actionButton("Begin meditation", ActionVariant::Primary)) {
                core::Command command;
                command.type = core::CommandType::BeginActivity;
                command.activityKind = core::ActivityKind::Meditation;
                command.amount = meditationHours_;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::SameLine();
            if (actionButton("Meditate now", ActionVariant::Secondary)) {
                core::Command command;
                command.type = core::CommandType::Meditate;
                command.amount = meditationHours_;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
        }
        if (ImGui::Button("Restore Qi (24h)")) {
            const double restored = engine.restoreQi(character, 24.0, false);
            session.setStatus("Restored " + std::to_string(restored) + " Qi over a day of rest.");
            session.advanceHours(24.0);
        }
        endPanel();

        // -----------------------------------------------------------
        // Breakthrough, aids, sandbox, progression, events
        // -----------------------------------------------------------
        beginPanel("cultivation-breakthrough", "Breakthrough", ImVec2(0.0f, 0.0f), true);
        if (next != nullptr) {
            ImGui::Text("Next: %s - %s",
                nextRealm ? nextRealm->name.c_str() : nextRealmId.c_str(),
                next->name.c_str());
            ImGui::Text("Qi cost: %.2f | difficulty: %.1f / 100", nextCost, difficulty);
            const bool majorNext = nextRealmId != character.cultivation.realmId;
            ImGui::Text("Qi growth after success: %.2fx%s",
                engine.nextQiGrowthMultiplier(character.cultivation),
                majorNext ? "" : " (current realm retained)");
            ImGui::Text("Core-attribute multiplier after success: %.2fx%s",
                engine.nextCoreAttributeMultiplier(character.cultivation),
                majorNext ? "" : " (minor stage: no realm-wide multiplication)");
            if (character.cultivation.pendingBreakthroughReduction > 0.0) {
                ImGui::TextColored(tokens::Success,
                    "Pending pill/treasure reduction: -%.1f difficulty",
                    character.cultivation.pendingBreakthroughReduction);
            }
            if (difficulty >= 100.0) {
                ImGui::TextColored(tokens::Cinnabar,
                    "This breakthrough is impossible until difficulty is reduced.");
            } else if (difficulty <= 0.0) {
                ImGui::TextColored(tokens::Success, "Success chance: 100.0%%");
            } else {
                ImGui::Text("Success chance: %.1f%%", chance * 100.0);
            }
            ImGui::TextDisabled("Chance uses (1 - difficulty/100)^%.1f, then Insight, "
                "Spiritual Root, and method talent.",
                session.balance().cultivation.breakthroughDifficultyExponent);
            if (character.cultivation.breakthroughDifficulty > 0.0) {
                ImGui::TextDisabled("Accumulated failure penalty: +%.1f difficulty",
                    character.cultivation.breakthroughDifficulty);
            }
            const bool canAttempt = character.cultivation.currentQi >= nextCost;
            if (actionButton("Attempt breakthrough", ActionVariant::Primary,
                    ImVec2(180.0f, 0.0f), canAttempt, "Not enough current Qi.")) {
                core::Command command;
                command.type = core::CommandType::AttemptBreakthrough;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            if (!canAttempt) {
                ImGui::SameLine();
                ImGui::TextDisabled("Not enough current Qi.");
            }
            if (nextCost > character.cultivation.maximumQi) {
                ImGui::TextDisabled("This breakthrough costs more than your current maximum Qi; "
                    "meditate to deepen your Dantian first.");
            }
            if (!session.data().realms().empty() &&
                character.cultivation.realmId == session.data().realms().back().id) {
                ImGui::Separator();
                ImGui::TextColored(tokens::Gold500, "The summit");
                ImGui::TextDisabled("You stand at the final realm. Ascending begins a new "
                    "cycle with a permanent cultivation bonus (legacy %d).",
                    character.legacyCount);
                if (ImGui::Button("Ascend (begin a new cycle)")) {
                    core::Command command;
                    command.type = core::CommandType::Ascend;
                    session.setStatus(session.execute(command).message);
                }
            }
            if (character.cultivation.breakthroughEncounterPhase > 0) {
                sectionHeader("Major breakthrough tribulation");
                const char* phaseName = character.cultivation.breakthroughEncounterPhase == 1
                    ? "Dantian stability" : character.cultivation.breakthroughEncounterPhase == 2
                        ? "Soul baptism" : "Heart demon";
                ImGui::TextColored(tokens::Warning, "%s", phaseName);
                const char* choices[] = {"cautious", "push", "withdraw"};
                const char* labels[] = {"Face cautiously", "Push through", "Withdraw"};
                for (int i = 0; i < 3; ++i) {
                    if (i > 0) ImGui::SameLine();
                    if (ImGui::Button(labels[i])) {
                        core::Command command;
                        command.type = core::CommandType::BreakthroughChoice;
                        command.encounterChoice = choices[i];
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                }
            }
            if (character.cultivation.pendingActionLockTurns > 0) {
                ImGui::TextColored(tokens::Cinnabar,
                    "Realm regression: actions locked for %d turn(s).",
                    character.cultivation.pendingActionLockTurns);
            }
        } else {
            ImGui::TextDisabled("No further configured stage.");
        }

        sectionHeader("Breakthrough aids");
        bool listedAid = false;
        for (const auto& stack : character.inventory.stacks) {
            const auto found = session.items().items().find(stack.itemId);
            if (found == session.items().items().end() ||
                (found->second.breakthroughDifficultyReduction <= 0.0 &&
                 found->second.rootMutation.empty() &&
                 found->second.meridianQualityGain <= 0.0) ||
                stack.quantity <= 0) continue;
            listedAid = true;
            ImGui::PushID(("aid-" + stack.itemId).c_str());
            if (!found->second.rootMutation.empty())
                ImGui::Text("%s x%d - Spiritual Root mutation",
                    found->second.name.c_str(), stack.quantity);
            else if (found->second.breakthroughDifficultyReduction > 0.0)
                ImGui::Text("%s x%d - difficulty -%.1f", found->second.name.c_str(),
                    stack.quantity, found->second.breakthroughDifficultyReduction);
            else
                ImGui::Text("%s x%d - Meridian quality +%.3f", found->second.name.c_str(),
                    stack.quantity, found->second.meridianQualityGain);
            ImGui::SameLine();
            if (ImGui::SmallButton("Use")) {
                core::Command command;
                command.type = core::CommandType::UseBreakthroughItem;
                command.targetId = stack.itemId;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::PopID();
        }
        if (!listedAid)
            ImGui::TextDisabled("No breakthrough pills or treasures in the pack.");

        if (session.state().masterMode) {
            sectionHeader("Master Mode - Qi sandbox");
            ImGui::TextDisabled("Add an arbitrary amount to both current and maximum Qi.");
            ImGui::SetNextItemWidth(240.0f);
            ImGui::InputDouble("Amount", &masterQiAmount_, 100.0, 10000.0, "%.3f");
            if (ImGui::Button("Add to Qi & max Qi")) {
                core::Command command;
                command.type = core::CommandType::MasterAdjustQi;
                command.amount = masterQiAmount_;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::SameLine();
            ImGui::TextDisabled("Current: %.3f / %.3f", character.cultivation.currentQi,
                character.cultivation.maximumQi);
        }

        sectionHeader("Progression");
        if (ImGui::Button("Advance one day")) {
            core::Command command;
            command.type = core::CommandType::AdvanceDay;
            const auto result = session.execute(command);
            session.setStatus(result.message);
        }

        sectionHeader("Recent events");
        const auto& events = session.events();
        const int begin = events.size() > 12 ? static_cast<int>(events.size()) - 12 : 0;
        for (int index = static_cast<int>(events.size()) - 1; index >= begin; --index) {
            ImGui::BulletText("Day %lld - %s", events[static_cast<std::size_t>(index)].day,
                events[static_cast<std::size_t>(index)].message.c_str());
        }
        endPanel();

        ImGui::EndTable();
    }

    ImGui::End();
}

} // namespace terra::ui
