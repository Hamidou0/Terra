#include "CombatWidgets.h"

#include "Panel.h"
#include "Widgets.h"
#include "theme/Tokens.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace terra::ui {
namespace {

const char* fasterLabel(int fasterIndex, const char* left, const char* right) {
    if (fasterIndex == 0) return left;
    if (fasterIndex == 1) return right;
    return "unresolved";
}

void rightAlignedText(const char* text) {
    const float width = ImGui::CalcTextSize(text).x;
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
        std::max(0.0f, ImGui::GetContentRegionAvail().x - width));
    ImGui::TextUnformatted(text);
}

} // namespace

void initiativeBar(const char* id, int round, const char* phase, int fasterIndex,
                   const InitiativeSide& left, const InitiativeSide& right) {
    if (ImGui::BeginTable(id, 3,
            ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingStretchSame)) {
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(tokens::Jade300, "%s", left.name);
        ImGui::TextDisabled("speed %.2f | momentum %.2f", left.speed, left.momentum);

        ImGui::TableNextColumn();
        const std::string center = "Round " + std::to_string(round) + " | " +
            (phase ? phase : "") + " | faster: " +
            fasterLabel(fasterIndex, left.name, right.name);
        const float centerWidth = ImGui::CalcTextSize(center.c_str()).x;
        ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
            std::max(0.0f, (ImGui::GetContentRegionAvail().x - centerWidth) * 0.5f));
        ImGui::TextColored(tokens::Gold500, "%s", center.c_str());

        ImGui::TableNextColumn();
        {
            const float width = ImGui::CalcTextSize(right.name).x;
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() +
                std::max(0.0f, ImGui::GetContentRegionAvail().x - width));
            ImGui::TextColored(tokens::Cinnabar, "%s", right.name);
        }
        char rightStats[96];
        std::snprintf(rightStats, sizeof(rightStats), "speed %.2f | momentum %.2f",
            right.speed, right.momentum);
        rightAlignedText(rightStats);
        ImGui::EndTable();
    }
}

void combatForecastPanel(const char* id, const CombatForecast& forecast) {
    const float lineHeight = ImGui::GetTextLineHeightWithSpacing();
    const float height = lineHeight * (forecast.hasTarget ? 6.5f : 5.5f);
    beginPanel(id, "Forecast", ImVec2(0.0f, height), false);
    ImGui::TextDisabled("Round %d | %s", forecast.round,
        forecast.phase ? forecast.phase : "");
    ImGui::Text("%s: speed %.2f | momentum %.2f", forecast.leftName,
        forecast.leftSpeed, forecast.leftMomentum);
    ImGui::Text("%s: speed %.2f | momentum %.2f", forecast.rightName,
        forecast.rightSpeed, forecast.rightMomentum);
    const double edge = forecast.leftSpeed - forecast.rightSpeed;
    if (std::abs(edge) < 0.005) {
        ImGui::TextDisabled("Raw speed: even");
    } else if (edge > 0.0) {
        ImGui::TextColored(tokens::Jade300, "Raw speed edge: %s +%.2f",
            forecast.leftName, edge);
    } else {
        ImGui::TextColored(tokens::Cinnabar, "Raw speed edge: %s +%.2f",
            forecast.rightName, -edge);
    }
    ImGui::TextDisabled("Pending faster strike: %s",
        fasterLabel(forecast.fasterIndex, forecast.leftName, forecast.rightName));
    if (forecast.hasTarget) {
        ImGui::TextColored(tokens::Gold500, "Target %s", forecast.targetName);
        ImGui::TextDisabled("Hit %.1f%% | target speed x%.2f",
            forecast.hitChance * 100.0, forecast.targetSpeedMultiplier);
    } else {
        ImGui::TextDisabled("No target selected.");
    }
    endPanel();
}

void combatLogLine(const std::string& text, CombatLogStyle style) {
    switch (style) {
    case CombatLogStyle::Header:
        ImGui::TextColored(tokens::Gold500, "%s", text.c_str());
        break;
    case CombatLogStyle::Failure:
        ImGui::TextColored(tokens::Cinnabar, "%s", text.c_str());
        break;
    case CombatLogStyle::VerboseTitle:
        ImGui::Spacing();
        ImGui::TextColored(tokens::Gold300, "%s", text.c_str());
        break;
    case CombatLogStyle::VerboseBody:
        ImGui::Indent(14.0f);
        ImGui::PushStyleColor(ImGuiCol_Text, tokens::Paper300);
        ImGui::TextWrapped("%s", text.c_str());
        ImGui::PopStyleColor();
        ImGui::Unindent(14.0f);
        break;
    case CombatLogStyle::Normal:
    default:
        ImGui::TextWrapped("%s", text.c_str());
        break;
    }
}

} // namespace terra::ui
