#include "CultivationScreen.h"

#include <imgui.h>
#include <string>

namespace terra::ui {

void CultivationScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    auto& character = session.character();
    const auto& data = session.data();
    const auto* stage = session.cultivation().currentStage(character.cultivation);
    const auto* next = session.cultivation().nextStage(character.cultivation);

    ImGui::SetNextWindowSize(ImVec2(1000, 720), ImGuiCond_FirstUseEver);
    ImGui::Begin("Cultivation");
    if (ImGui::Button("Character")) screen = app::AppScreen::CharacterSheet;
    ImGui::SameLine();
    if (ImGui::Button("Inventory")) screen = app::AppScreen::Inventory;
    ImGui::SameLine();
    if (ImGui::Button("Sparring")) screen = app::AppScreen::Sparring;
    ImGui::SameLine();
    if (ImGui::Button("World")) screen = app::AppScreen::World;
    ImGui::SameLine();
    if (ImGui::Button("Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::Separator();

    ImGui::Text("Current realm: %s", stage ? stage->name.c_str() : character.cultivation.realmId.c_str());
    ImGui::Text("Qi: %.3f / %.3f", character.cultivation.currentQi, character.cultivation.maximumQi);
    ImGui::Text("Qi experience: %.3f | Recovery: %.4f / day", character.cultivation.qiExperience,
        character.cultivation.qiRecoveryPerDay);
    if (next)
        ImGui::TextDisabled("Next stage: %s | Cost %.2f Qi | Base success %.0f%%", next->name.c_str(),
            next->breakthroughQiCost, next->baseSuccessChance * 100.0);
    else
        ImGui::TextDisabled("No further configured stage.");

    ImGui::Separator();
    ImGui::Text("Active method");
    const registry::MethodDefinition* active = nullptr;
    for (const auto& method : character.cultivation.methods) {
        if (method.activelyCultivated) {
            active = data.method(method.id);
            break;
        }
    }
    if (active) ImGui::Text("%s (%s grade)", active->name.c_str(), active->grade.c_str());
    else ImGui::TextDisabled("No method is actively cultivated.");
    if (active && !active->description.empty()) ImGui::TextWrapped("%s", active->description.c_str());

    const auto& methods = character.cultivation.methods;
    if (methods.empty()) {
        ImGui::TextDisabled("The character has not learned a cultivation method yet.");
    } else if (ImGui::BeginTable("methods-table", 4,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Method");
        ImGui::TableSetupColumn("Grade");
        ImGui::TableSetupColumn("Mastery");
        ImGui::TableSetupColumn("Active");
        ImGui::TableHeadersRow();
        for (const auto& method : methods) {
            const auto* definition = data.method(method.id);
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(definition ? definition->name.c_str() : method.name.c_str());
            ImGui::TableNextColumn(); ImGui::TextUnformatted(definition ? definition->grade.c_str() : "—");
            ImGui::TableNextColumn(); ImGui::Text("%d", method.masteryRank);
            ImGui::TableNextColumn();
            ImGui::BeginDisabled(method.activelyCultivated);
            if (ImGui::Button(("Cultivate##" + method.id).c_str())) {
                core::Command command;
                command.type = core::CommandType::SwitchMethod;
                command.targetId = method.id;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::EndDisabled();
        }
        ImGui::EndTable();
    }

    ImGui::Separator();
    ImGui::Text("Meditation");
    ImGui::SliderFloat("Hours", &meditationHours_, 1.0f, 72.0f, "%.0f h");
    if (ImGui::Button("Meditate")) {
        core::Command command;
        command.type = core::CommandType::Meditate;
        command.amount = meditationHours_;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Restore Qi (24h)")) {
        const double restored = session.cultivation().restoreQi(character, 24.0, false);
        session.setStatus("Restored " + std::to_string(restored) + " Qi over a day of rest.");
    }

    ImGui::Separator();
    ImGui::Text("Progression");
    ImGui::BeginDisabled(!next || character.cultivation.currentQi < next->breakthroughQiCost);
    if (ImGui::Button("Attempt breakthrough")) {
        core::Command command;
        command.type = core::CommandType::AttemptBreakthrough;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Advance one day")) {
        core::Command command;
        command.type = core::CommandType::AdvanceDay;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }

    if (!session.status().empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", session.status().c_str());
    }

    ImGui::Separator();
    ImGui::Text("Recent events");
    const auto& events = session.events();
    const int begin = events.size() > 12 ? static_cast<int>(events.size()) - 12 : 0;
    for (int index = static_cast<int>(events.size()) - 1; index >= begin; --index) {
        ImGui::BulletText("Day %lld — %s", events[static_cast<std::size_t>(index)].day,
            events[static_cast<std::size_t>(index)].message.c_str());
    }
    ImGui::End();
}

} // namespace terra::ui
