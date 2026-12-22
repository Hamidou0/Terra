#include "AppShell.h"

#include "components/Widgets.h"
#include "theme/Assets.h"
#include "theme/Tokens.h"
#include "Theme.h"

#include "app/GameSession.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace terra::ui {
namespace {

using namespace tokens;

ImU32 u32(const ImVec4& color) {
    return tokens::toU32(color);
}

bool isCombatScreen(app::AppScreen screen) {
    return screen == app::AppScreen::Sparring || screen == app::AppScreen::DebugCombat;
}

std::string ellipsize(std::string text, std::size_t maximum) {
    if (text.size() <= maximum) return text;
    if (maximum <= 3) return text.substr(0, maximum);
    return text.substr(0, maximum - 3) + "...";
}

std::string activityLabel(app::GameSession& session, const core::ActivityState& activity) {
    if (activity.kind == core::ActivityKind::Activity) {
        for (const auto& definition : session.data().activities()) {
            if (definition.id == activity.targetId) return definition.name;
        }
    }
    if (activity.kind == core::ActivityKind::CombatStyleTraining) {
        if (const auto* style = session.data().combatStyle(activity.targetId)) return style->name + " training";
    }
    if (activity.kind == core::ActivityKind::MaterialStudy) return "Material study";
    if (activity.kind == core::ActivityKind::TechniqueTraining) return "Technique training";
    if (activity.kind == core::ActivityKind::AffinityStudy) return "Affinity study";
    if (activity.kind == core::ActivityKind::Meditation) return "Meditation";
    if (activity.kind == core::ActivityKind::Sleep) return "Sleep";
    if (activity.kind == core::ActivityKind::Wait) return "Wait";
    return core::activityKindId(activity.kind);
}

void drawDayNightDial(ImDrawList* draw, ImVec2 center, float radius, int hour) {
    const bool day = hour >= 6 && hour < 18;
    draw->AddCircle(center, radius, u32(Jade300), 20, 1.2f);
    if (day) {
        draw->AddCircleFilled(center, radius * 0.48f, u32(Gold300));
        for (int i = 0; i < 8; ++i) {
            const float angle = static_cast<float>(i) * 0.7853982f;
            draw->AddLine(ImVec2(center.x + std::cos(angle) * radius * 0.68f,
                                center.y + std::sin(angle) * radius * 0.68f),
                ImVec2(center.x + std::cos(angle) * radius * 0.92f,
                       center.y + std::sin(angle) * radius * 0.92f),
                u32(Gold300), 1.0f);
        }
    } else {
        draw->AddCircleFilled(center, radius * 0.62f, u32(Paper300));
        draw->AddCircleFilled(ImVec2(center.x + radius * 0.28f, center.y - radius * 0.16f),
            radius * 0.55f, u32(Ink800));
    }
}

bool railItem(const char* id, Icon icon, const char* label, bool selected, int badge,
              bool collapsed) {
    ImGui::PushID(id);
    const float rowHeight = RailRowHeight;
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float width = ImGui::GetContentRegionAvail().x;
    ImGui::InvisibleButton("##row", ImVec2(width, rowHeight));
    const bool hovered = ImGui::IsItemHovered();
    const bool clicked = ImGui::IsItemClicked();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    if (selected || hovered) {
        draw->AddRectFilled(start, ImVec2(start.x + width, start.y + rowHeight),
            u32(selected ? withAlpha(Jade500, 0.45f) : withAlpha(Jade500, 0.16f)), RadiusSmall);
    }
    if (selected) {
        draw->AddRectFilled(ImVec2(start.x, start.y + 8.0f),
            ImVec2(start.x + 3.0f, start.y + rowHeight - 8.0f), u32(Gold500), 2.0f);
    }
    const float iconX = collapsed ? start.x + width * 0.5f : start.x + 20.0f;
    drawIcon(draw, icon, ImVec2(iconX, start.y + rowHeight * 0.5f), 16.0f,
        u32(selected ? Gold300 : Paper300));
    if (!collapsed) {
        draw->AddText(ImVec2(start.x + 38.0f,
                         start.y + (rowHeight - ImGui::GetTextLineHeight()) * 0.5f),
            u32(selected ? Paper100 : Paper300), label);
        if (badge > 0) {
            char buffer[16];
            std::snprintf(buffer, sizeof(buffer), "%d", badge);
            const ImVec2 badgeSize = ImGui::CalcTextSize(buffer);
            const float badgeX = start.x + width - badgeSize.x - 14.0f;
            draw->AddCircleFilled(ImVec2(badgeX + badgeSize.x * 0.5f,
                                        start.y + rowHeight * 0.5f),
                8.0f, u32(Cinnabar));
            draw->AddText(ImVec2(badgeX, start.y + (rowHeight - badgeSize.y) * 0.5f),
                u32(Paper100), buffer);
        }
    } else if (badge > 0) {
        draw->AddCircleFilled(ImVec2(start.x + width - 12.0f, start.y + 10.0f), 4.0f,
            u32(Cinnabar));
    }
    if (hovered) ImGui::SetTooltip("%s", label);
    ImGui::PopID();
    return clicked;
}

void railGroupLabel(const char* label, bool collapsed) {
    if (collapsed) {
        ImGui::Dummy(ImVec2(0.0f, 6.0f));
        return;
    }
    ImGui::Spacing();
    ImGui::TextDisabled("%s", label);
}

} // namespace

void AppShell::begin(app::GameSession& session, app::AppScreen& screen, UiState& state,
                     const Assets& assets) {
    state_ = &state;
    assets_ = &assets;
    combat_ = isCombatScreen(screen);
    chrome_ = session.hasCharacter() && screen != app::AppScreen::MainMenu &&
        screen != app::AppScreen::CharacterCreation &&
        screen != app::AppScreen::UiGallery;
    if (combat_) state.railCollapsed = true;
    railWidth_ = chrome_ ? (state.railCollapsed ? RailWidthCollapsed : RailWidthExpanded) : 0.0f;
    setContentInset(railWidth_, chrome_ ? TopBarHeight : 0.0f);
    if (!chrome_) return;
    drawRail(session, screen, state);
    drawTopBar(session, screen, state);
}

void AppShell::drawRail(app::GameSession& session, app::AppScreen& screen, UiState& state) {
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(ImVec2(railWidth_, viewport->WorkSize.y));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, Ink900);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 10.0f));
    ImGui::Begin("##left-rail", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    const bool collapsed = railWidth_ <= RailWidthCollapsed + 0.5f;
    const auto& character = session.character();
    const auto* realm = session.cultivation().currentRealm(character.cultivation);
    const auto* stage = session.cultivation().currentStage(character.cultivation);
    ImDrawList* draw = ImGui::GetWindowDrawList();

    const ImVec2 crest = ImGui::GetCursorScreenPos();
    const float crestX = collapsed ? railWidth_ * 0.5f - 10.0f : 22.0f;
    draw->AddCircle(ImVec2(crest.x + crestX, crest.y + 20.0f), 17.0f, u32(withAlpha(Gold500, 0.85f)),
        24, 1.5f);
    drawIcon(draw, Icon::Cultivation, ImVec2(crest.x + crestX, crest.y + 20.0f), 15.0f,
        u32(Gold300));
    if (!collapsed) {
        draw->AddText(ImVec2(crest.x + 48.0f, crest.y + 8.0f), u32(Paper100),
            ellipsize(character.name, 16).c_str());
        std::string realmLine = realm ? realm->name : character.cultivation.realmId;
        if (stage != nullptr) realmLine += " | " + stage->name;
        draw->AddText(ImVec2(crest.x + 48.0f, crest.y + 26.0f), u32(Paper500),
            ellipsize(realmLine, 22).c_str());
        const float barWidth = railWidth_ - 44.0f;
        const float fraction = character.cultivation.maximumQi > 0.0
            ? static_cast<float>(std::clamp(character.cultivation.currentQi /
                character.cultivation.maximumQi, 0.0, 1.0)) : 0.0f;
        const ImVec2 barStart(crest.x + 12.0f, crest.y + 50.0f);
        draw->AddRectFilled(barStart, ImVec2(barStart.x + barWidth, barStart.y + 5.0f),
            u32(Ink700), 2.0f);
        draw->AddRectFilled(barStart, ImVec2(barStart.x + barWidth * fraction, barStart.y + 5.0f),
            u32(Jade500), 2.0f);
    }
    ImGui::Dummy(ImVec2(0.0f, collapsed ? 52.0f : 64.0f));
    ImGui::Separator();

    const int unreadEvents = session.unreadWorldEvents();
    const int lootBadge = session.state().pendingLoot.active ? 1 : 0;
    const bool boutLocked = session.sparringBoutActive();
    const auto navItem = [&](const char* id, Icon icon, const char* label,
                             bool selected, int badge) {
        if (!boutLocked)
            return railItem(id, icon, label, selected, badge, collapsed);
        ImGui::BeginDisabled(true);
        railItem(id, icon, label, selected, badge, collapsed);
        ImGui::EndDisabled();
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
            ImGui::SetTooltip("Finish the bout before leaving.");
        return false;
    };

    railGroupLabel("SELF", collapsed);
    if (navItem("character", Icon::Character, "Character",
            screen == app::AppScreen::CharacterSheet, 0))
        screen = app::AppScreen::CharacterSheet;
    if (navItem("inventory", Icon::Inventory, "Inventory",
            screen == app::AppScreen::Inventory, lootBadge))
        screen = app::AppScreen::Inventory;
    if (navItem("cultivation", Icon::Cultivation, "Cultivation",
            screen == app::AppScreen::Cultivation, 0))
        screen = app::AppScreen::Cultivation;

    railGroupLabel("CRAFT", collapsed);
    if (navItem("crafting", Icon::Crafting, "Crafting",
            screen == app::AppScreen::Crafting, 0))
        screen = app::AppScreen::Crafting;

    railGroupLabel("WORLD", collapsed);
    if (navItem("world", Icon::World, "World", screen == app::AppScreen::World, unreadEvents))
        screen = app::AppScreen::World;

    const float bottomHeight = RailRowHeight * 3.0f + 28.0f;
    ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY(),
        ImGui::GetWindowHeight() - bottomHeight));
    ImGui::Separator();
    if (!combat_) {
        if (ImGui::SmallButton(collapsed ? ">>" : "<<")) state.railCollapsed = !state.railCollapsed;
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Collapse or expand the rail");
        ImGui::Spacing();
    }

    draw->AddLine(ImVec2(railWidth_ - 1.0f, 0.0f),
        ImVec2(railWidth_ - 1.0f, viewport->WorkSize.y), u32(withAlpha(Jade500, 0.35f)));
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void AppShell::drawTopBar(app::GameSession& session, app::AppScreen& screen, UiState& state) {
    const auto& game = session.state();
    const auto& character = session.character();
    const auto* town = session.towns().town(game.currentTownId);
    const auto* here = session.playerLocation();

    double hourValue = std::fmod(game.hoursIntoDay, 24.0);
    if (hourValue < 0.0) hourValue += 24.0;
    const int hour = static_cast<int>(std::floor(hourValue));
    const int minute = static_cast<int>((hourValue - hour) * 60.0);
    const char* phase = hour < 5 ? "Night" : hour < 8 ? "Dawn" : hour < 17 ? "Day" :
        hour < 20 ? "Dusk" : "Night";

    ImGui::SetNextWindowPos(ImVec2(railWidth_, 0.0f));
    ImGui::SetNextWindowSize(ImVec2(ImGui::GetMainViewport()->WorkSize.x - railWidth_, TopBarHeight));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, Ink800);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 6.0f));
    ImGui::Begin("##top-bar", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 windowPos = ImGui::GetWindowPos();
    const float windowWidth = ImGui::GetWindowWidth();
    draw->AddLine(ImVec2(windowPos.x, windowPos.y + TopBarHeight - 1.0f),
        ImVec2(windowPos.x + windowWidth, windowPos.y + TopBarHeight - 1.0f),
        u32(withAlpha(Jade500, 0.45f)));

    const bool compact = ImGui::GetContentRegionAvail().x < 1050.0f;
    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(Gold500, "%s", town ? town->name.c_str() : game.currentTownId.c_str());
    if (ImGui::IsItemHovered() && here != nullptr) ImGui::SetTooltip("%s", here->name.c_str());

    ImGui::SameLine(0.0f, 16.0f);
    {
        const ImVec2 dial = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(18.0f, 18.0f));
        drawDayNightDial(draw, ImVec2(dial.x + 9.0f, dial.y + 9.0f), 8.0f, hour);
    }
    ImGui::SameLine();
    ImGui::Text("%02d:%02d", hour, minute);
    ImGui::SameLine();
    ImGui::TextDisabled("%s", phase);

    ImGui::SameLine(0.0f, 18.0f);
    if (game.activity.active) {
        const std::string label = activityLabel(session, game.activity);
        ImGui::TextColored(Jade300, "%s %d/%d h", ellipsize(label, 18).c_str(),
            game.activity.completedHours, game.activity.totalHours);
        ImGui::SameLine();
        if (ImGui::SmallButton("Stop##activity")) {
            core::Command command;
            command.type = core::CommandType::StopActivity;
            session.setStatus(session.execute(command).message);
        }
    } else if (game.activity.kind != core::ActivityKind::None &&
               game.activity.kind != core::ActivityKind::MaterialStudy &&
               game.activity.totalHours > 0) {
        if (ImGui::SmallButton("Repeat##activity")) {
            core::Command repeat;
            repeat.type = core::CommandType::BeginActivity;
            repeat.activityKind = game.activity.kind;
            repeat.targetId = game.activity.targetId;
            repeat.locationId = game.activity.locationId;
            repeat.buildingId = game.activity.buildingId;
            repeat.actorId = game.activity.actorId;
            repeat.amount = static_cast<double>(game.activity.totalHours);
            session.setStatus(session.execute(repeat).message);
        }
    }

    const float menuReservation = 48.0f;
    const float rightWidth = (compact ? 300.0f : 430.0f) + menuReservation;
    ImGui::SameLine(std::max(ImGui::GetCursorPosX(), windowWidth - rightWidth));
    ImGui::TextColored(Gold500, "G %d", character.goldCoins);
    ImGui::SameLine();
    ImGui::TextColored(Jade300, "S %d", character.spiritStones);
    if (!compact) {
        ImGui::SameLine();
        ImGui::TextDisabled("W %.0f/%.0f", character.inventory.carriedWeight,
            character.inventory.maximumWeight);
    }
    const double limiting = character.needs.limitingFatigue();
    const char* condition = limiting > 70.0 ? "Fresh" : limiting > 40.0 ? "Tired" :
        limiting > 15.0 ? "Exhausted" : "Collapse risk";
    const ImVec4 conditionColor = limiting > 40.0 ? (limiting > 15.0 ? Cinnabar : Warning)
        : Success;
    ImGui::SameLine();
    ImGui::TextColored(conditionColor, "%s", condition);
    if (!compact) {
        const char* hungerWord = character.needs.hunger < 25.0 ? "Full" :
            character.needs.hunger < 60.0 ? "Peckish" :
            character.needs.hunger < 85.0 ? "Hungry" : "Starving";
        ImGui::SameLine();
        ImGui::TextDisabled("%s", hungerWord);
    }

    ImGui::SetCursorPos(ImVec2(windowWidth - 50.0f, 15.0f));
    if (ImGui::Button("##global-actions", ImVec2(20.0f, 15.0f)))
        ImGui::OpenPopup("Global actions##topbar");
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Open global actions");
    {
        const ImVec2 boundsMin = ImGui::GetItemRectMin();
        const ImVec2 boundsMax = ImGui::GetItemRectMax();
        const float centerX = (boundsMin.x + boundsMax.x) * 0.5f;
        const float centerY = (boundsMin.y + boundsMax.y) * 0.5f;
        const ImU32 bars = u32(Paper100);
        draw->AddLine(ImVec2(centerX - 8.0f, centerY - 6.0f),
            ImVec2(centerX + 8.0f, centerY - 6.0f), bars, 2.0f);
        draw->AddLine(ImVec2(centerX - 8.0f, centerY),
            ImVec2(centerX + 8.0f, centerY), bars, 2.0f);
        draw->AddLine(ImVec2(centerX - 8.0f, centerY + 6.0f),
            ImVec2(centerX + 8.0f, centerY + 6.0f), bars, 2.0f);
    }

    if (ImGui::IsPopupOpen("Global actions##topbar")) {
        ImGui::SetNextWindowPos(ImVec2(ImGui::GetItemRectMax().x,
            ImGui::GetItemRectMax().y), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
    }
    if (ImGui::BeginPopup("Global actions##topbar")) {
        if (ImGui::Selectable("Settings")) {
            state.settingsOpen = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::Separator();
        const bool boutLocked = session.sparringBoutActive();
        ImGui::BeginDisabled(boutLocked);
        if (ImGui::Selectable("Save")) {
            std::string message;
            session.save(message);
            session.setStatus(message);
            ImGui::CloseCurrentPopup();
        }
        if (ImGui::Selectable("Main Menu")) {
            screen = app::AppScreen::MainMenu;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
        if (boutLocked && ImGui::IsWindowHovered())
            ImGui::SetTooltip("Finish the bout before saving or leaving.");
        ImGui::EndPopup();
    }

    drawSettings(session, state);
    ImGui::End();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor();
}

void AppShell::drawSettings(app::GameSession& session, UiState& state) {
    if (!state.settingsOpen) return;
    if (!ImGui::IsPopupOpen("Settings##terra")) ImGui::OpenPopup("Settings##terra");
    ImGui::SetNextWindowSize(ImVec2(440.0f, 0.0f), ImGuiCond_Appearing);
    if (!ImGui::BeginPopupModal("Settings##terra", nullptr, ImGuiWindowFlags_AlwaysAutoResize)) {
        state.settingsOpen = false;
        return;
    }

    sectionHeader("Presentation");
    const char* scales[] = {"0.85x", "1.0x", "1.15x", "1.30x", "1.50x"};
    state.textScaleIndex = std::clamp(state.textScaleIndex, 0, 4);
    ImGui::SetNextItemWidth(160.0f);
    ImGui::Combo("Text scale", &state.textScaleIndex, scales, IM_ARRAYSIZE(scales));
    ImGui::Checkbox("Collapse left rail", &state.railCollapsed);
    ImGui::Checkbox("Autosave each day", &state.autosaveEnabled);

    ImGui::Spacing();
    ImGui::TextUnformatted("Time speed");
    const double speeds[] = {0.25, 0.5, 1.0, 2.0, 4.0};
    const char* speedLabels[] = {"0.25x", "0.5x", "1x", "2x", "4x"};
    for (int index = 0; index < 5; ++index) {
        if (index > 0) ImGui::SameLine();
        const bool selected = std::abs(session.worldClockSpeedMultiplier() - speeds[index]) < 1.0e-6;
        if (ImGui::RadioButton((std::string(speedLabels[index]) + "##clock").c_str(), selected)) {
            session.setWorldClockSpeedMultiplier(speeds[index]);
            state.clockSpeedChanged = true;
        }
    }

    ImGui::Spacing();
    ImGui::Checkbox("Verbose combat log", &session.state().verboseCombatLog);

    ImGui::Spacing();
    sectionHeader("Actions");
    if (actionButton("Save now", ActionVariant::Secondary, ImVec2(140.0f, 0.0f))) {
        std::string message;
        session.save(message);
        session.setStatus(message);
    }
    ImGui::SameLine();
    const bool activityActive = session.state().activity.active;
    if (actionButton("Pass a day", ActionVariant::Secondary, ImVec2(140.0f, 0.0f),
            !activityActive, "Finish or stop the active activity first.")) {
        core::Command command;
        command.type = core::CommandType::AdvanceDay;
        session.setStatus(session.execute(command).message);
    }

    ImGui::Spacing();
    ImGui::Separator();
    if (ImGui::Button("Close", ImVec2(120.0f, 0.0f)) ||
        ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
        state.settingsOpen = false;
        ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
}

void AppShell::drawToasts(app::GameSession& session) {
    const std::string& status = session.status();
    if (status != lastStatus_) {
        lastStatus_ = status;
        statusShownAt_ = ImGui::GetTime();
    }
    if (status.empty()) return;
    const double elapsed = ImGui::GetTime() - statusShownAt_;
    if (elapsed > 6.0) return;
    const float alpha = elapsed < 4.5 ? 1.0f
        : static_cast<float>(std::clamp(1.0 - (elapsed - 4.5) / 1.5, 0.0, 1.0));

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x - 24.0f,
        viewport->WorkPos.y + viewport->WorkSize.y - 24.0f), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    ImGui::SetNextWindowSizeConstraints(ImVec2(220.0f, 0.0f), ImVec2(360.0f, 400.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, withAlpha(Ink800, 0.94f * alpha));
    ImGui::PushStyleColor(ImGuiCol_Border, withAlpha(Gold500, 0.55f * alpha));
    ImGui::PushStyleColor(ImGuiCol_Text, withAlpha(Paper100, alpha));
    ImGui::Begin("##status-toast", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav |
        ImGuiWindowFlags_NoMove);
    ImGui::TextWrapped("%s", status.c_str());
    ImGui::End();
    ImGui::PopStyleColor(3);
}

void AppShell::end(app::GameSession& session, UiState& state) {
    // Autosave once per world day. A new run resets by going back in time.
    if (session.hasCharacter() && session.state().world.day < lastAutosaveDay_)
        lastAutosaveDay_ = -1;
    if (state.autosaveEnabled && session.hasCharacter() &&
        !session.state().hardcoreMode && !session.savePath().empty() &&
        !session.hasPendingBattle() && lastAutosaveDay_ >= 0 &&
        session.state().world.day != lastAutosaveDay_) {
        lastAutosaveDay_ = session.state().world.day;
        std::string message;
        session.save(message);
    } else if (lastAutosaveDay_ < 0 && session.hasCharacter()) {
        // Adopt the current day without writing on load or first entry.
        lastAutosaveDay_ = session.state().world.day;
    }
    drawToasts(session);
}

} // namespace terra::ui
