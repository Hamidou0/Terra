#include "MainMenuScreen.h"

#include "CharacterCreationScreen.h"
#include "Theme.h"

#include <imgui.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace terra::ui {

void MainMenuScreen::draw(app::GameSession& session, app::AppScreen& screen, bool& quitRequested,
                          CharacterCreationScreen& characterCreation) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::Begin("Terra — Main Menu", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    const float columnWidth = 300.0f;
    const float availWidth = ImGui::GetContentRegionAvail().x;
    const float indent = availWidth > columnWidth ? (availWidth - columnWidth) * 0.5f : 0.0f;
    const float topPad = std::max(10.0f, ImGui::GetContentRegionAvail().y * 0.12f);
    ImGui::Dummy(ImVec2(0.0f, topPad));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    ImGui::SetWindowFontScale(2.2f);
    ImGui::TextColored(ImVec4(0.82f, 0.65f, 0.29f, 1.0f), "T E R R A");
    ImGui::SetWindowFontScale(1.0f);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    ImGui::TextDisabled("A xianxia-inspired sandbox of cultivation, combat, and mortal life.");
    ImGui::Dummy(ImVec2(0.0f, 26.0f));

    const auto menuButton = [&indent, columnWidth](const char* label) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
        return ImGui::Button(label, ImVec2(columnWidth, 42.0f));
    };

    if (menuButton("New Game")) {
        session.resetForNewGame();
        characterCreation.startFresh(false);
        session.setStatus("Choose an origin and background.");
        screen = app::AppScreen::CharacterCreation;
    }
    ImGui::BeginDisabled(!session.saveExists());
    const bool continuePressed = menuButton("Continue");
    ImGui::EndDisabled();
    if (continuePressed) {
        std::string message;
        if (session.load(message)) {
            session.setStatus(message);
            screen = app::AppScreen::CharacterSheet;
        } else {
            session.setStatus(message);
        }
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    ImGui::TextDisabled("Save slot");
    ImGui::SameLine();
    for (int slot = 1; slot <= 3; ++slot) {
        const bool selected = session.saveSlot() == slot;
        if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.31f, 0.13f, 1.0f));
        if (ImGui::SmallButton((std::to_string(slot) + "##slot").c_str()))
            session.setSaveSlot(slot);
        if (selected) ImGui::PopStyleColor();
        if (slot < 3) ImGui::SameLine();
    }
    ImGui::SameLine();
    ImGui::TextDisabled(session.saveExists() ? "(occupied)" : "(empty)");
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    if (menuButton("Quit")) quitRequested = true;

    if (!session.status().empty()) {
        ImGui::Dummy(ImVec2(0.0f, 14.0f));
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
        ImGui::TextWrapped("%s", session.status().c_str());
    }
    ImGui::Dummy(ImVec2(0.0f, 24.0f));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    if (ImGui::CollapsingHeader("Legacy artifacts (past lives)")) {
        std::vector<std::filesystem::path> artifacts;
        const std::filesystem::path saveDir =
            std::filesystem::path(session.savePath()).parent_path();
        std::error_code ignored;
        if (!saveDir.empty() && std::filesystem::exists(saveDir, ignored)) {
            for (const auto& entry : std::filesystem::directory_iterator(saveDir, ignored)) {
                const std::string name = entry.path().filename().string();
                if (name.rfind("legacy_", 0) == 0) artifacts.push_back(entry.path());
            }
        }
        std::sort(artifacts.begin(), artifacts.end());
        if (artifacts.empty()) {
            ImGui::TextDisabled("None recorded yet. Fallen cultivators leave one behind.");
        } else {
            for (const auto& artifact : artifacts) {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
                if (ImGui::CollapsingHeader(artifact.filename().string().c_str())) {
                    std::ifstream input(artifact);
                    std::string content((std::istreambuf_iterator<char>(input)),
                        std::istreambuf_iterator<char>());
                    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
                    ImGui::TextWrapped("%s", content.c_str());
                }
            }
        }
    }
    ImGui::Dummy(ImVec2(0.0f, 12.0f));
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
    if (ImGui::CollapsingHeader("Debug Tools", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
        ImGui::TextDisabled("Test systems without starting a run.");
        if (menuButton("Combat Sandbox")) screen = app::AppScreen::DebugCombat;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
        ImGui::TextDisabled("Edit two fighters, choose each side's action, or let the AI fight.");
        if (menuButton("Master Mode")) {
            session.resetForNewGame();
            characterCreation.startFresh(true);
            session.setStatus("Master Mode: edit attributes, affinities, items, techniques, and methods before starting.");
            screen = app::AppScreen::CharacterCreation;
        }
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() + indent);
        ImGui::TextDisabled("New game setup with editable attributes, characteristics, items, and methods.");
    }
    ImGui::Separator();
    ImGui::TextDisabled("Save slot: %s", session.savePath().c_str());
    ImGui::TextDisabled("Data-driven prototype — external JSON definitions, pure C++ domain, SDL3/ImGui presentation.");
    ImGui::End();
}

} // namespace terra::ui
