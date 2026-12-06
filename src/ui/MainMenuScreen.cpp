#include "MainMenuScreen.h"

#include "CharacterCreationScreen.h"

#include <imgui.h>
#include <string>

namespace terra::ui {

void MainMenuScreen::draw(app::GameSession& session, app::AppScreen& screen, bool& quitRequested,
                          CharacterCreationScreen& characterCreation) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Terra — Main Menu", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    ImGui::Dummy(ImVec2(0.0f, 90.0f));
    ImGui::TextColored(ImVec4(0.82f, 0.65f, 0.29f, 1.0f), "T E R R A");
    ImGui::TextDisabled("A xianxia-inspired sandbox of cultivation, combat, and mortal life.");
    ImGui::Dummy(ImVec2(0.0f, 30.0f));

    if (ImGui::Button("New Game", ImVec2(240.0f, 38.0f))) {
        session.resetForNewGame();
        characterCreation.startFresh(false);
        session.setStatus("Choose an origin and background.");
        screen = app::AppScreen::CharacterCreation;
    }
    ImGui::BeginDisabled(!session.saveExists());
    if (ImGui::Button("Continue", ImVec2(240.0f, 38.0f))) {
        std::string message;
        if (session.load(message)) {
            session.setStatus(message);
            screen = app::AppScreen::CharacterSheet;
        } else {
            session.setStatus(message);
        }
    }
    ImGui::EndDisabled();
    for (int slot = 1; slot <= 3; ++slot) {
        if (ImGui::SmallButton(("Slot " + std::to_string(slot)).c_str())) {
            session.setSaveSlot(slot);
            session.setStatus("Save slot " + std::to_string(slot) + " selected: " +
                session.savePath() + (session.saveExists() ? " (occupied)" : " (empty)"));
        }
        if (slot < 3) ImGui::SameLine();
    }
    if (ImGui::Button("Quit", ImVec2(240.0f, 38.0f))) quitRequested = true;

    if (!session.status().empty()) {
        ImGui::Dummy(ImVec2(0.0f, 18.0f));
        ImGui::TextWrapped("%s", session.status().c_str());
    }
    ImGui::Dummy(ImVec2(0.0f, 30.0f));
    ImGui::Separator();
    if (ImGui::CollapsingHeader("Debug Tools", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::TextDisabled("Test systems without starting a run.");
        if (ImGui::Button("Combat Sandbox", ImVec2(240.0f, 32.0f)))
            screen = app::AppScreen::DebugCombat;
        ImGui::TextDisabled("Edit two fighters, choose each side's action, or let the AI fight.");
        if (ImGui::Button("Master Mode", ImVec2(240.0f, 32.0f))) {
            session.resetForNewGame();
            characterCreation.startFresh(true);
            session.setStatus("Master Mode: edit attributes, affinities, items, techniques, and methods before starting.");
            screen = app::AppScreen::CharacterCreation;
        }
        ImGui::TextDisabled("New game setup with editable attributes, characteristics, items, and methods.");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Save slot: %s", session.savePath().c_str());
    ImGui::TextDisabled("Data-driven prototype — external JSON definitions, pure C++ domain, SDL3/ImGui presentation.");
    ImGui::End();
}

} // namespace terra::ui
