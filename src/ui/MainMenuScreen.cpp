#include "MainMenuScreen.h"

#include "CharacterCreationScreen.h"
#include "Theme.h"
#include "components/Widgets.h"
#include "theme/Fonts.h"
#include "theme/Tokens.h"

#include <imgui.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace terra::ui {
namespace {

void brandMark(ImVec2 minimum, ImVec2 maximum) {
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const float width = maximum.x - minimum.x;
    const float height = maximum.y - minimum.y;
    const float centerX = minimum.x + width * 0.5f;
    const float centerY = minimum.y + height * 0.5f;
    const float radius = std::min(width, height) * 0.42f;
    draw->AddCircle(ImVec2(centerX, centerY), radius,
        tokens::toU32(tokens::withAlpha(tokens::Jade500, 0.20f)), 64, 1.0f);
    draw->AddCircle(ImVec2(centerX, centerY), radius * 0.72f,
        tokens::toU32(tokens::withAlpha(tokens::Gold500, 0.16f)), 64, 1.0f);
    drawIcon(draw, Icon::Cultivation, ImVec2(centerX, centerY), radius * 0.55f,
        tokens::toU32(tokens::withAlpha(tokens::Gold300, 0.22f)));
}

} // namespace

void MainMenuScreen::draw(app::GameSession& session, app::AppScreen& screen, bool& quitRequested,
                          CharacterCreationScreen& characterCreation) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, tokens::Ink900);
    ImGui::Begin("##main-menu", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    inkBackdrop(ImGui::GetWindowDrawList(), viewport->WorkPos,
        ImVec2(viewport->WorkPos.x + viewport->WorkSize.x,
               viewport->WorkPos.y + viewport->WorkSize.y));

    const float scale = uiScale();
    const float summaryWidth = 400.0f * scale;
    if (ImGui::BeginTable("##menu-columns", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("brand", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("actions", ImGuiTableColumnFlags_WidthFixed, summaryWidth);
        ImGui::TableNextRow();

        ImGui::TableNextColumn();
        {
            const ImVec2 mark = ImGui::GetCursorScreenPos();
            brandMark(ImVec2(mark.x + 300.0f, mark.y + 60.0f),
                ImVec2(mark.x + 620.0f, mark.y + 380.0f));
            ImGui::Dummy(ImVec2(0.0f, ImGui::GetContentRegionAvail().y * 0.16f));
            sealBadge("ORIGINAL XIANXIA SETTING");
            ImGui::Dummy(ImVec2(0.0f, 18.0f));
            ImGui::PushFont(fonts::loaded().title, ImGui::GetStyle().FontSizeBase * 3.4f);
            ImGui::TextColored(tokens::Gold500, "T E R R A");
            ImGui::PopFont();
            ImGui::Dummy(ImVec2(0.0f, 6.0f));
            ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 520.0f * scale);
            ImGui::TextColored(tokens::Paper300,
                "A xianxia-inspired sandbox of cultivation, combat, crafting, and mortal life.");
            ImGui::PopTextWrapPos();

            const ImVec2 ruleStart = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(520.0f, 16.0f));
            ImDrawList* draw = ImGui::GetWindowDrawList();
            draw->AddLine(ImVec2(ruleStart.x, ruleStart.y + 8.0f),
                ImVec2(ruleStart.x + 330.0f, ruleStart.y + 8.0f),
                tokens::toU32(tokens::withAlpha(tokens::Jade500, 0.55f)), 1.0f);
            draw->AddRectFilled(ImVec2(ruleStart.x + 336.0f, ruleStart.y + 5.0f),
                ImVec2(ruleStart.x + 342.0f, ruleStart.y + 11.0f),
                tokens::toU32(tokens::withAlpha(tokens::Gold500, 0.7f)));

            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            ImGui::TextDisabled("Cultivate. Wander. Craft. Live.");
        }

        ImGui::TableNextColumn();
        {
            ImGui::Dummy(ImVec2(0.0f, ImGui::GetContentRegionAvail().y * 0.10f));
            ImGui::BeginChild("##menu-actions", ImVec2(summaryWidth, 0.0f),
                ImGuiChildFlags_Borders);
            ImGui::Dummy(ImVec2(0.0f, 4.0f));

            if (actionButton("New Game", ActionVariant::Primary, ImVec2(-1.0f, 44.0f))) {
                session.resetForNewGame();
                characterCreation.startFresh(false);
                session.setStatus("Choose an origin and background.");
                screen = app::AppScreen::CharacterCreation;
            }

            const bool hasSave = session.saveExists();
            if (actionButton("Continue", ActionVariant::Secondary, ImVec2(-1.0f, 40.0f),
                    hasSave, "This save slot is empty.")) {
                std::string message;
                if (session.load(message)) {
                    session.setStatus(message);
                    screen = app::AppScreen::CharacterSheet;
                } else {
                    session.setStatus(message);
                }
            }

            ImGui::Dummy(ImVec2(0.0f, 8.0f));
            ImGui::TextDisabled("Save slot");
            const char* roman[] = {"I", "II", "III"};
            const float spacing = ImGui::GetStyle().ItemSpacing.x;
            const float slotWidth = (ImGui::GetContentRegionAvail().x - spacing * 2.0f) / 3.0f;
            for (int slot = 1; slot <= 3; ++slot) {
                if (slot > 1) ImGui::SameLine();
                const bool selected = session.saveSlot() == slot;
                ImGui::PushID(slot);
                if (selected) {
                    ImGui::PushStyleColor(ImGuiCol_Button, tokens::Gold700);
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, tokens::Gold500);
                }
                if (ImGui::Button(roman[slot - 1], ImVec2(slotWidth, 34.0f)))
                    session.setSaveSlot(slot);
                if (selected) ImGui::PopStyleColor(2);
                ImGui::PopID();
            }
            ImGui::TextDisabled("Slot %d | %s", session.saveSlot(),
                hasSave ? "occupied" : "empty");

            ImGui::Dummy(ImVec2(0.0f, 8.0f));
            if (actionButton("Quit", ActionVariant::Secondary, ImVec2(-1.0f, 36.0f)))
                quitRequested = true;

            if (!session.status().empty()) {
                ImGui::Dummy(ImVec2(0.0f, 10.0f));
                ImGui::PushTextWrapPos(0.0f);
                ImGui::TextWrapped("%s", session.status().c_str());
                ImGui::PopTextWrapPos();
            }

            ImGui::Dummy(ImVec2(0.0f, 6.0f));
            ImGui::Separator();
            ImGui::Dummy(ImVec2(0.0f, 6.0f));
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
                        if (ImGui::CollapsingHeader(artifact.filename().string().c_str())) {
                            std::ifstream input(artifact);
                            std::string content((std::istreambuf_iterator<char>(input)),
                                std::istreambuf_iterator<char>());
                            ImGui::TextWrapped("%s", content.c_str());
                        }
                    }
                }
            }

            if (ImGui::CollapsingHeader("Debug Tools")) {
                ImGui::TextDisabled("Test systems without starting a run.");
                if (actionButton("Combat Sandbox", ActionVariant::Secondary, ImVec2(-1.0f, 0.0f)))
                    screen = app::AppScreen::DebugCombat;
                ImGui::TextDisabled("Edit two fighters, choose each side's action, or let the AI fight.");
                if (actionButton("Master Mode", ActionVariant::Secondary, ImVec2(-1.0f, 0.0f))) {
                    session.resetForNewGame();
                    characterCreation.startFresh(true);
                    session.setStatus("Master Mode: edit attributes, affinities, items, techniques, and methods before starting.");
                    screen = app::AppScreen::CharacterCreation;
                }
                ImGui::TextDisabled("New game setup with editable attributes, characteristics, items, and methods.");
                if (actionButton("UI Gallery", ActionVariant::Secondary, ImVec2(-1.0f, 0.0f)))
                    screen = app::AppScreen::UiGallery;
                ImGui::TextDisabled("Design-system reference for tokens, components, and layouts.");
            }

            ImGui::Dummy(ImVec2(0.0f, 10.0f));
            ImGui::Separator();
            ImGui::TextDisabled("%s", session.savePath().c_str());
            ImGui::TextDisabled("Data-driven prototype | SDL3 + Dear ImGui presentation");
            ImGui::EndChild();
        }

        ImGui::EndTable();
    }

    ImGui::End();
    ImGui::PopStyleColor();
}

} // namespace terra::ui
