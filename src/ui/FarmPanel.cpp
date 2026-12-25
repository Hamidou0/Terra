#include "FarmPanel.h"

#include "Theme.h"
#include "components/Widgets.h"
#include "systems/FarmSystem.h"
#include "theme/Assets.h"
#include "theme/Tokens.h"
#include "visuals/Visuals.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_set>
#include <vector>

namespace terra::ui {
namespace {

int seasonForDay(long long day) {
    const long long dayOfYear = ((day % 360) + 360) % 360;
    return static_cast<int>(dayOfYear / 90);
}

const char* seasonName(int season) {
    static const char* names[] = {"Spring", "Summer", "Autumn", "Winter"};
    return names[std::clamp(season, 0, 3)];
}

const char* weatherFor(const app::GameSession& session) {
    const auto& state = session.state();
    const auto found = state.townPulse.find(state.currentTownId);
    if (found == state.townPulse.end() || found->second.weatherKind.empty())
        return "clear";
    return found->second.weatherKind.c_str();
}

int itemCount(const app::GameSession& session, const std::string& itemId) {
    int count = 0;
    for (const auto& stack : session.character().inventory.stacks)
        if (stack.itemId == itemId) count += stack.quantity;
    return count;
}

ImU32 stageColor(core::FarmStage stage) {
    switch (stage) {
    case core::FarmStage::Untilled: return IM_COL32(74, 62, 48, 255);
    case core::FarmStage::Tilled: return IM_COL32(92, 70, 48, 255);
    case core::FarmStage::Seeded: return IM_COL32(66, 92, 58, 255);
    case core::FarmStage::Sprout: return IM_COL32(76, 124, 66, 255);
    case core::FarmStage::Growing: return IM_COL32(62, 142, 70, 255);
    case core::FarmStage::Ripening: return IM_COL32(142, 139, 64, 255);
    case core::FarmStage::Ready: return IM_COL32(186, 151, 58, 255);
    case core::FarmStage::Stubble: return IM_COL32(111, 94, 63, 255);
    case core::FarmStage::Dead: return IM_COL32(78, 62, 62, 255);
    }
    return IM_COL32(74, 62, 48, 255);
}

const char* actionLabel(core::FarmActionType action) {
    switch (action) {
    case core::FarmActionType::Plow: return "Plow";
    case core::FarmActionType::Plant: return "Plant";
    case core::FarmActionType::Water: return "Water";
    case core::FarmActionType::Fertilize: return "Fertilize";
    case core::FarmActionType::Tend: return "Tend";
    case core::FarmActionType::Harvest: return "Harvest";
    case core::FarmActionType::Clear: return "Clear";
    default: return "Work";
    }
}

} // namespace

void FarmPanel::open(const std::string& targetId) {
    const bool changed = !open_ || targetId_ != targetId;
    if (targetId_ != targetId) {
        selected_.clear();
        lastClickedIndex_ = -1;
        selectedSeedId_.clear();
        selectedFertilizerId_.clear();
        confirmOpen_ = false;
    }
    targetId_ = targetId;
    open_ = true;
    centerNext_ = changed;
    focusNext_ = true;
}

void FarmPanel::close() {
    open_ = false;
    confirmOpen_ = false;
}

void FarmPanel::resetSelection(std::size_t cellCount) {
    selected_.assign(cellCount, 0);
    lastClickedIndex_ = -1;
}

int FarmPanel::selectedCount() const {
    return static_cast<int>(std::count(selected_.begin(), selected_.end(), 1));
}

std::vector<int> FarmPanel::selectedIndices() const {
    std::vector<int> indices;
    for (std::size_t i = 0; i < selected_.size(); ++i)
        if (selected_[i]) indices.push_back(static_cast<int>(i));
    return indices;
}

void FarmPanel::selectRange(int fromIndex, int toIndex, core::FarmState& farm) {
    if (fromIndex < 0 || toIndex < 0 || farm.width <= 0) return;
    const int fromX = fromIndex % farm.width;
    const int fromY = fromIndex / farm.width;
    const int toX = toIndex % farm.width;
    const int toY = toIndex / farm.width;
    const int minX = std::min(fromX, toX);
    const int maxX = std::max(fromX, toX);
    const int minY = std::min(fromY, toY);
    const int maxY = std::max(fromY, toY);
    selected_.assign(farm.cells.size(), 0);
    for (int y = minY; y <= maxY; ++y)
        for (int x = minX; x <= maxX; ++x) {
            const int index = y * farm.width + x;
            if (index >= 0 && static_cast<std::size_t>(index) < selected_.size())
                selected_[static_cast<std::size_t>(index)] = 1;
        }
}

bool FarmPanel::actionPreview(app::GameSession& session, core::FarmActionType action,
                              core::Command& command,
                              systems::FarmActionPreview& preview) const {
    command = core::Command{};
    command.type = core::CommandType::FarmAction;
    command.buildingId = targetId_;
    command.farmAction = action;
    command.farmCellIndices = selectedIndices();
    if (action == core::FarmActionType::Plant)
        command.targetId = selectedSeedId_;
    else if (action == core::FarmActionType::Fertilize)
        command.targetId = selectedFertilizerId_;
    preview = session.previewFarmAction(command);
    return !command.farmCellIndices.empty();
}

void FarmPanel::queueAction(app::GameSession& session, core::FarmActionType action) {
    core::Command command;
    systems::FarmActionPreview preview;
    if (!actionPreview(session, action, command, preview)) {
        session.setStatus("Select at least one bed.");
        return;
    }
    if (!preview.valid) {
        session.setStatus(preview.error);
        return;
    }
    if (preview.validCells.size() > 1 ||
        preview.hours > session.balance().farm.batchConfirmationHours) {
        pendingCommand_ = command;
        pendingPreview_ = preview;
        confirmOpen_ = true;
        ImGui::OpenPopup("Confirm farm work##farm");
        return;
    }
    session.setStatus(session.execute(command).message);
}

void FarmPanel::draw(app::GameSession& session, const Assets* assets) {
    assets_ = assets;
    if (!open_) return;
    const auto& state = session.state();
    if (!session.canWorkFarm(targetId_)) {
        open_ = false;
        confirmOpen_ = false;
        return;
    }
    core::FarmState* farm = session.farmForTarget(targetId_);
    const std::string targetName = session.farmTargetName(targetId_);
    if (farm == nullptr || targetName.empty()) {
        open_ = false;
        confirmOpen_ = false;
        return;
    }
    if (selected_.size() != farm->cells.size())
        resetSelection(farm->cells.size());

    if (selectedSeedId_.empty()) {
        for (const auto& crop : session.data().farmCrops())
            if (itemCount(session, crop.seedItemId) > 0) {
                selectedSeedId_ = crop.id;
                break;
            }
        if (selectedSeedId_.empty() && !session.data().farmCrops().empty())
            selectedSeedId_ = session.data().farmCrops().front().id;
    }
    if (selectedFertilizerId_.empty()) {
        for (const auto& stack : session.character().inventory.stacks) {
            const auto item = session.items().items().find(stack.itemId);
            if (item == session.items().items().end()) continue;
            if (item->second.stats.contains("fertility") &&
                item->second.stats.at("fertility") > 0.0) {
                selectedFertilizerId_ = stack.itemId;
                break;
            }
        }
    }

    const int season = seasonForDay(state.world.day);
    const char* weather = weatherFor(session);
    int ready = 0;
    int growing = 0;
    int empty = 0;
    double soil = 0.0;
    for (const auto& cell : farm->cells) {
        soil += cell.fertility;
        if (cell.stage == core::FarmStage::Ready) ++ready;
        else if (cell.cropItemId.empty()) ++empty;
        else ++growing;
    }
    if (!farm->cells.empty()) soil /= static_cast<double>(farm->cells.size());

    ImGui::SetNextWindowSize(ImVec2(780.0f, 470.0f), ImGuiCond_FirstUseEver);
    if (centerNext_) {
        const ImGuiViewport* viewport = ImGui::GetMainViewport();
        ImGui::SetNextWindowPos(ImVec2(viewport->WorkPos.x + viewport->WorkSize.x * 0.5f,
            viewport->WorkPos.y + viewport->WorkSize.y * 0.5f),
            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        centerNext_ = false;
    }
    if (focusNext_) {
        ImGui::SetNextWindowFocus();
        focusNext_ = false;
    }
    bool windowOpen = open_;
    if (!ImGui::Begin(("Farm##" + targetId_).c_str(), &windowOpen,
            ImGuiWindowFlags_NoCollapse)) {
        ImGui::End();
        if (!windowOpen) open_ = false;
        return;
    }
    if (!windowOpen) {
        open_ = false;
        confirmOpen_ = false;
        ImGui::End();
        return;
    }

    ImGui::TextColored(tokens::Gold500, "%s", targetName.c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| %d x %d beds", farm->width, farm->height);
    ImGui::SameLine();
    ImGui::TextDisabled("| %s - %s - soil %.0f - speed %.2fx", seasonName(season),
        weather, soil, session.physicalLaborSpeed());
    ImGui::SameLine();
    ImGui::TextColored(tokens::Success, "| %d ready | %d growing | %d empty",
        ready, growing, empty);
    ImGui::Separator();

    if (ImGui::BeginTable("##farm-layout", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Beds", ImGuiTableColumnFlags_WidthFixed,
            560.0f * uiScale());
        ImGui::TableSetupColumn("Work", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        drawGrid(session, *farm);
        ImGui::TableNextColumn();
        drawDetails(session, *farm);
        ImGui::EndTable();
    }

    if (confirmOpen_ && !ImGui::IsPopupOpen("Confirm farm work##farm"))
        ImGui::OpenPopup("Confirm farm work##farm");
    if (ImGui::BeginPopupModal("Confirm farm work##farm", nullptr,
            ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextColored(tokens::Gold500, "%s", actionLabel(pendingCommand_.farmAction));
        ImGui::Text("%d bed%s - %s", static_cast<int>(pendingPreview_.validCells.size()),
            pendingPreview_.validCells.size() == 1 ? "" : "s",
            formatDuration(pendingPreview_.hours).c_str());
        ImGui::TextDisabled("Per-bed speed %.2fx%s", pendingPreview_.perBedSpeed,
            pendingPreview_.perBedSpeed < 1.0 ? " (overextended)" : "");
        if (pendingPreview_.seedCost > 0)
            ImGui::TextDisabled("Seeds: %d", pendingPreview_.seedCost);
        if (pendingPreview_.fertilizerCost > 0)
            ImGui::TextDisabled("Fertilizer: %d", pendingPreview_.fertilizerCost);
        if (pendingPreview_.skipped > 0)
            ImGui::TextColored(tokens::Warning, "%d selected bed%s will be skipped.",
                pendingPreview_.skipped, pendingPreview_.skipped == 1 ? "" : "s");
        ImGui::Separator();
        if (ImGui::Button("Confirm", ImVec2(120.0f, 0.0f))) {
            session.setStatus(session.execute(pendingCommand_).message);
            confirmOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120.0f, 0.0f))) {
            confirmOpen_ = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    ImGui::End();
}

void FarmPanel::drawGrid(app::GameSession& session, core::FarmState& farm) {
    ImGui::BeginChild("##farm-grid-child",
        ImVec2(548.0f * uiScale(), 330.0f * uiScale()),
        ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar);
    const float cellWidth = 64.0f * uiScale();
    const float cellHeight = 54.0f * uiScale();
    for (int y = 0; y < farm.height; ++y) {
        for (int x = 0; x < farm.width; ++x) {
            if (x > 0) ImGui::SameLine();
            const int index = y * farm.width + x;
            drawCell(session, farm, index, x, y);
        }
    }
    ImGui::EndChild();
    (void)cellWidth;
    (void)cellHeight;

    if (ImGui::Button("Select all")) selected_.assign(farm.cells.size(), 1);
    ImGui::SameLine();
    if (ImGui::Button("Select ready")) {
        selected_.assign(farm.cells.size(), 0);
        for (std::size_t i = 0; i < farm.cells.size(); ++i)
            if (farm.cells[i].stage == core::FarmStage::Ready) selected_[i] = 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Select dry")) {
        selected_.assign(farm.cells.size(), 0);
        for (std::size_t i = 0; i < farm.cells.size(); ++i)
            if (!farm.cells[i].cropItemId.empty() && farm.cells[i].moisture < 25.0)
                selected_[i] = 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Needs care")) {
        selected_.assign(farm.cells.size(), 0);
        for (std::size_t i = 0; i < farm.cells.size(); ++i) {
            const auto& bed = farm.cells[i];
            if (bed.cropItemId.empty() || bed.stage == core::FarmStage::Ready ||
                bed.stage == core::FarmStage::Dead || bed.stage == core::FarmStage::Stubble)
                continue;
            const bool dry = bed.moisture < session.balance().farm.moistureGrowthThreshold;
            const bool weedy = bed.weeds >= session.balance().farm.heavyWeedThreshold;
            const bool pests = bed.pests > 0.0;
            if (dry || weedy || pests) selected_[i] = 1;
        }
    }
    if (ImGui::IsItemHovered())
        ImGui::SetTooltip("Select every growing bed that is dry, heavily weeded, or pest-infested.");
    ImGui::SameLine();
    if (ImGui::Button("Select empty")) {
        selected_.assign(farm.cells.size(), 0);
        for (std::size_t i = 0; i < farm.cells.size(); ++i)
            if (farm.cells[i].cropItemId.empty()) selected_[i] = 1;
    }
    ImGui::SameLine();
    if (ImGui::Button("Clear selection")) resetSelection(farm.cells.size());
}

void FarmPanel::drawCell(app::GameSession& session, core::FarmState& farm,
                         int index, int x, int y) {
    if (index < 0 || static_cast<std::size_t>(index) >= farm.cells.size()) return;
    core::FarmCellState& cell = farm.cells[static_cast<std::size_t>(index)];
    ImGui::PushID(index);
    const float cellWidth = 64.0f * uiScale();
    const float cellHeight = 54.0f * uiScale();
    ImGui::InvisibleButton("##bed", ImVec2(cellWidth, cellHeight));
    const ImVec2 p0 = ImGui::GetItemRectMin();
    const ImVec2 p1 = ImGui::GetItemRectMax();
    ImDrawList* draw = ImGui::GetWindowDrawList();
    const bool selected = static_cast<std::size_t>(index) < selected_.size() &&
        selected_[static_cast<std::size_t>(index)] != 0;
    const ImU32 fill = stageColor(cell.stage);
    const ImTextureID soil = assets_ != nullptr ? assets_->texture("farm_soil") : 0;
    if (soil != 0)
        draw->AddImage(soil, p0, p1, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), fill);
    else
        draw->AddRectFilled(p0, p1, fill, 4.0f);
    draw->AddRect(p0, p1, selected ? tokens::toU32(tokens::Gold300)
                                  : tokens::toU32(tokens::withAlpha(tokens::Ink900, 0.8f)),
        4.0f, 0, selected ? 2.0f : 1.0f);

    const auto* crop = cell.cropItemId.empty() ? nullptr
        : session.data().farmCrop(cell.cropItemId);
    std::string title;
    if (cell.stage == core::FarmStage::Stubble) title = "Stubble";
    else if (cell.stage == core::FarmStage::Dead) title = "Dead";
    else if (crop != nullptr) title = crop->name;
    else if (cell.stage == core::FarmStage::Tilled) title = "Tilled";
    else title = "Empty";
    draw->AddText(ImVec2(p0.x + 4.0f, p0.y + 3.0f), IM_COL32(240, 232, 210, 255),
        title.c_str());

    std::string sub;
    if (cell.stage == core::FarmStage::Stubble) {
        sub = "stubble";
    } else if (cell.stage == core::FarmStage::Dead) {
        sub = "dead";
    } else if (crop != nullptr) {
        if (cell.stage == core::FarmStage::Ready) {
            sub = "ready";
        } else {
            sub = std::to_string(static_cast<int>(std::round(cell.growth * 100.0))) + "%";
            if (cell.moisture < session.balance().farm.moistureGrowthThreshold)
                sub += " dry";
        }
    } else if (cell.weeds >= session.balance().farm.heavyWeedThreshold) {
        sub = "weeds";
    } else {
        sub = std::to_string(static_cast<int>(cell.fertility)) + "f";
    }
    draw->AddText(ImVec2(p0.x + 4.0f, p0.y + 20.0f), IM_COL32(210, 205, 190, 220),
        sub.c_str());

    if (crop != nullptr && cell.stage != core::FarmStage::Dead &&
        cell.stage != core::FarmStage::Stubble) {
        const float growth = cell.stage == core::FarmStage::Ready
            ? 1.0f : static_cast<float>(cell.growth);
        visuals::crop(draw, ImVec2(p0.x + 2.0f, p0.y + 26.0f),
            ImVec2(p1.x - 2.0f, p1.y - 12.0f), crop->id, growth,
            cell.stage == core::FarmStage::Ready,
            static_cast<float>(ImGui::GetTime()),
            static_cast<float>(cell.moisture / 100.0));
    }

    const float barX = p0.x + 4.0f;
    const float barWidth = cellWidth - 8.0f;
    const float barY = p1.y - 9.0f;
    draw->AddRectFilled(ImVec2(barX, barY), ImVec2(barX + barWidth, barY + 2.0f),
        IM_COL32(20, 24, 22, 180));
    draw->AddRectFilled(ImVec2(barX, barY),
        ImVec2(barX + barWidth * static_cast<float>(cell.moisture / 100.0), barY + 2.0f),
        IM_COL32(86, 150, 210, 255));
    const float fertY = p1.y - 5.0f;
    draw->AddRectFilled(ImVec2(barX, fertY), ImVec2(barX + barWidth, fertY + 2.0f),
        IM_COL32(20, 24, 22, 180));
    draw->AddRectFilled(ImVec2(barX, fertY),
        ImVec2(barX + barWidth * static_cast<float>(cell.fertility / 100.0), fertY + 2.0f),
        IM_COL32(108, 176, 92, 255));
    if (cell.weeds > 5.0 || cell.pests > 0.0) {
        char marks[32];
        std::snprintf(marks, sizeof(marks), "%s%s", cell.weeds > 5.0 ? "w" : "",
            cell.pests > 0.0 ? "p" : "");
        draw->AddText(ImVec2(p1.x - 18.0f, p0.y + 3.0f), IM_COL32(220, 150, 120, 230),
            marks);
    }
    if (cell.stage == core::FarmStage::Ready)
        draw->AddRect(p0, p1, IM_COL32(245, 205, 100, 255), 4.0f, 0, 2.0f);

    if (ImGui::IsItemClicked()) {
        if (ImGui::GetIO().KeyCtrl) {
            if (static_cast<std::size_t>(index) < selected_.size())
                selected_[static_cast<std::size_t>(index)] =
                    selected_[static_cast<std::size_t>(index)] ? 0 : 1;
        } else if (ImGui::GetIO().KeyShift && lastClickedIndex_ >= 0) {
            selectRange(lastClickedIndex_, index, farm);
        } else {
            resetSelection(farm.cells.size());
            if (static_cast<std::size_t>(index) < selected_.size())
                selected_[static_cast<std::size_t>(index)] = 1;
        }
        lastClickedIndex_ = index;
    }
    if (ImGui::IsItemHovered()) {
        ImGui::BeginTooltip();
        ImGui::Text("%s (%d,%d)", title.c_str(), x, y);
        ImGui::TextDisabled("Stage: %s", systems::FarmSystem::stageName(cell.stage));
        ImGui::TextDisabled("Moisture %.0f | fertility %.0f", cell.moisture, cell.fertility);
        ImGui::TextDisabled("Weeds %.0f | pests %.0f", cell.weeds, cell.pests);
        if (crop != nullptr) {
            ImGui::Separator();
            ImGui::Text("Growth %.0f%%", cell.growth * 100.0);
            ImGui::Text("Projected yield %d", static_cast<int>(
                session.projectedFarmYield(cell, *crop)));
            if (cell.stage != core::FarmStage::Ready &&
                cell.stage != core::FarmStage::Dead &&
                cell.stage != core::FarmStage::Stubble) {
                const systems::FarmSystem rules(session.data(), session.items(),
                    session.balance());
                const std::string weather = [&] {
                    const auto pulse = session.state().townPulse.find(farm.townId);
                    return pulse != session.state().townPulse.end() &&
                        !pulse->second.weatherKind.empty()
                        ? pulse->second.weatherKind : std::string{"clear"};
                }();
                const double eta = rules.estimatedDaysRemaining(cell, *crop,
                    seasonForDay(session.state().world.day), weather);
                if (eta >= 0.0)
                    ImGui::TextDisabled("Estimated %s harvest: %.1f day(s) (%s, %s)",
                        crop->name.c_str(), eta,
                        seasonName(seasonForDay(session.state().world.day)),
                        weather.c_str());
                else
                    ImGui::TextDisabled("Estimated harvest: stalled in current conditions");
            }
        }
        ImGui::EndTooltip();
    }
    ImGui::PopID();
}

void FarmPanel::drawDetails(app::GameSession& session, core::FarmState& farm) {
    (void)farm;
    const int count = selectedCount();
    ImGui::Text("Selected: %d", count);
    ImGui::TextDisabled("Labor speed: %.2fx", session.physicalLaborSpeed());
    ImGui::Separator();

    ImGui::TextDisabled("Seed");
    ImGui::Checkbox("Show all seeds", &showAllSeeds_);
    std::string seedLabel = "No seed";
    for (const auto& crop : session.data().farmCrops())
        if (crop.id == selectedSeedId_)
            seedLabel = crop.name + " x" + std::to_string(itemCount(session, crop.seedItemId));
    if (ImGui::BeginCombo("##seed", seedLabel.c_str())) {
        for (const auto& crop : session.data().farmCrops()) {
            if (!showAllSeeds_ && itemCount(session, crop.seedItemId) <= 0 &&
                crop.id != selectedSeedId_)
                continue;
            const std::string label = crop.name + " x" +
                std::to_string(itemCount(session, crop.seedItemId));
            if (ImGui::Selectable(label.c_str(), crop.id == selectedSeedId_))
                selectedSeedId_ = crop.id;
        }
        ImGui::EndCombo();
    }

    ImGui::TextDisabled("Fertilizer");
    std::unordered_set<std::string> seen;
    std::string fertLabel = "No fertilizer";
    if (!selectedFertilizerId_.empty()) {
        const auto item = session.items().items().find(selectedFertilizerId_);
        if (item != session.items().items().end())
            fertLabel = item->second.name + " x" +
                std::to_string(itemCount(session, selectedFertilizerId_));
    }
    if (ImGui::BeginCombo("##fertilizer", fertLabel.c_str())) {
        for (const auto& stack : session.character().inventory.stacks) {
            if (!seen.insert(stack.itemId).second) continue;
            const auto item = session.items().items().find(stack.itemId);
            if (item == session.items().items().end()) continue;
            if (!item->second.stats.contains("fertility") ||
                item->second.stats.at("fertility") <= 0.0)
                continue;
            const std::string label = item->second.name + " x" +
                std::to_string(itemCount(session, stack.itemId)) +
                " (+" + std::to_string(static_cast<int>(
                    item->second.stats.at("fertility"))) + ")";
            if (ImGui::Selectable(label.c_str(), stack.itemId == selectedFertilizerId_))
                selectedFertilizerId_ = stack.itemId;
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();

    const auto drawAction = [&](core::FarmActionType action, const char* label) {
        core::Command command;
        systems::FarmActionPreview preview;
        actionPreview(session, action, command, preview);
        const bool busy = session.state().activity.active ||
            session.state().transit.active;
        const std::string text = std::string(label) + " " +
            std::to_string(preview.validCells.size());
        const std::string suffix = preview.valid ? " (" +
            formatDuration(preview.hours) + ")" : "";
        ImGui::BeginDisabled(!preview.valid || busy);
        if (ImGui::Button((text + suffix + "##farm-" +
                std::to_string(static_cast<int>(action))).c_str(),
                ImVec2(122.0f * uiScale(), 0.0f))) {
            queueAction(session, action);
        }
        ImGui::EndDisabled();
        if (busy && ImGui::IsItemHovered())
            ImGui::SetTooltip("Stop the current activity or journey first.");
        else if (!preview.valid && !preview.error.empty() && ImGui::IsItemHovered())
            ImGui::SetTooltip("%s", preview.error.c_str());
        else if (preview.valid && preview.perBedSpeed < 1.0 && ImGui::IsItemHovered())
            ImGui::SetTooltip("Overextended: per-bed speed %.2fx", preview.perBedSpeed);
    };

    drawAction(core::FarmActionType::Plow, "Plow");
    ImGui::SameLine();
    drawAction(core::FarmActionType::Plant, "Plant");
    drawAction(core::FarmActionType::Water, "Water");
    ImGui::SameLine();
    drawAction(core::FarmActionType::Fertilize, "Fertilize");
    drawAction(core::FarmActionType::Tend, "Tend");
    ImGui::SameLine();
    drawAction(core::FarmActionType::Harvest, "Harvest");
    drawAction(core::FarmActionType::Clear, "Clear");
    ImGui::Separator();
    ImGui::TextDisabled("Click a bed to select. Shift-click selects a rectangle.");
    ImGui::TextDisabled("Ctrl-click toggles. Batch speed is divided across beds.");
}

} // namespace terra::ui
