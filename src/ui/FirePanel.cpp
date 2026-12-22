#include "FirePanel.h"

#include "theme/Tokens.h"
#include "systems/FireSystem.h"

#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace terra::ui {
namespace {

std::string itemName(app::GameSession& session, const std::string& itemId) {
    const auto found = session.items().items().find(itemId);
    return found == session.items().items().end() ? itemId : found->second.name;
}

std::string formatMinutes(double minutes) {
    const int total = std::max(0, static_cast<int>(std::ceil(minutes - 1.0e-9)));
    if (total >= 60) {
        const int hours = total / 60;
        const int mins = total % 60;
        return mins == 0 ? std::to_string(hours) + "h"
                         : std::to_string(hours) + "h " + std::to_string(mins) + "m";
    }
    return std::to_string(total) + "m";
}

} // namespace

void FirePanel::draw(app::GameSession& session) {
    if (!open_) return;
    const std::string fireId = session.nearbyFireId();
    if (fireId.empty() || !session.hasCharacter()) {
        // The player left the fire's reach (or there is no character): close
        // the user-opened panel rather than leaving a stale window around.
        open_ = false;
        return;
    }

    const auto& state = session.state();
    const double now = systems::FireSystem::worldMinutes(state.world.day,
                                                         state.hoursIntoDay);
    const core::FireState* liveFire = session.fireState(fireId);
    // Copy before any command so vector reallocation cannot invalidate views.
    core::FireState fire;
    if (liveFire != nullptr) fire = *liveFire;
    else fire.id = fireId;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(ImVec2(
        viewport->WorkPos.x + viewport->WorkSize.x - 440.0f,
        viewport->WorkPos.y + 92.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(420.0f, 0.0f), ImGuiCond_FirstUseEver);
    const std::string title = session.nearbyFireName() + "##fire-panel";
    if (!ImGui::Begin(title.c_str(), &open_,
            ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_AlwaysAutoResize))
        { ImGui::End(); return; }

    const bool locked = session.sparringBoutActive() || state.activity.active;
    ImGui::TextColored(tokens::Gold500, "%s", session.nearbyFireName().c_str());
    ImGui::SameLine();
    ImGui::TextDisabled("| lit");
    ImGui::SameLine();
    if (ImGui::Button("Close##fire-close")) open_ = false;
    ImGui::TextDisabled("Flame-time now: day %lld, %.2f h. Items pull automatically at their chosen time; early removal uses actual elapsed time.",
        static_cast<long long>(state.world.day), state.hoursIntoDay);
    ImGui::Separator();

    // Batches currently in the fire.
    bool anyBatch = false;
    for (const auto& batch : fire.batches) {
        anyBatch = true;
        const auto item = session.items().items().find(batch.itemId);
        const double elapsed = std::max(0.0, now - batch.placedAtMinutes);
        ImGui::PushID(batch.id.c_str());
        if (!batch.resolved) {
            const double remaining = std::max(0.0,
                batch.placedAtMinutes + batch.durationMinutes - now);
            ImGui::Text("%s x%d", itemName(session, batch.itemId).c_str(), batch.quantity);
            ImGui::TextDisabled("In fire %s / planned %s (%s left)",
                formatMinutes(elapsed).c_str(),
                formatMinutes(batch.durationMinutes).c_str(),
                formatMinutes(remaining).c_str());
            if (item != session.items().items().end()) {
                const auto preview = systems::FireSystem::classify(
                    item->second, batch.quantity, elapsed);
                const std::string previewName = itemName(session, preview.resultItemId);
                if (preview.destroyed)
                    ImGui::TextColored(tokens::Warning, "If pulled now: overburned into %s x%d",
                        previewName.c_str(), preview.quantity);
                else if (preview.transformed)
                    ImGui::TextColored(tokens::Success, "If pulled now: %s x%d",
                        previewName.c_str(), preview.quantity);
                else
                    ImGui::TextDisabled("If pulled now: %s x%d (still underdone)",
                        previewName.c_str(), preview.quantity);
            }
            ImGui::BeginDisabled(locked);
            if (ImGui::SmallButton("Take out now")) {
                std::string message;
                session.resolveFireBatchEarly(fireId, batch.id, message);
                session.setStatus(message);
            }
            ImGui::EndDisabled();
        } else {
            const std::string resultName = itemName(session, batch.resultItemId);
            ImGui::Text("%s x%d finished", itemName(session, batch.itemId).c_str(),
                batch.quantity);
            ImGui::SameLine();
            ImGui::TextColored(tokens::Success, "-> %s x%d", resultName.c_str(),
                batch.resultQuantity);
            ImGui::BeginDisabled(locked);
            if (ImGui::SmallButton("Collect")) {
                std::string message;
                session.collectFireBatch(fireId, batch.id, message);
                session.setStatus(message);
            }
            ImGui::EndDisabled();
        }
        ImGui::PopID();
    }
    if (!anyBatch) ImGui::TextDisabled("Nothing is in the fire yet. Choose any carried item and a leave time.");

    ImGui::Separator();
    // Aggregate carried stacks by item id for the picker.
    std::vector<std::pair<std::string, int>> carried;
    std::unordered_map<std::string, std::size_t> indexById;
    for (const auto& stack : session.character().inventory.stacks) {
        if (stack.quantity <= 0 || stack.itemId == core::GoldCoinItemId) continue;
        const auto found = indexById.find(stack.itemId);
        if (found == indexById.end()) {
            indexById[stack.itemId] = carried.size();
            carried.emplace_back(stack.itemId, stack.quantity);
        } else {
            carried[found->second].second += stack.quantity;
        }
    }
    std::sort(carried.begin(), carried.end(),
        [&session](const auto& a, const auto& b) {
            return itemName(session, a.first) < itemName(session, b.first);
        });

    if (carried.empty()) {
        ImGui::TextDisabled("Your pack is empty.");
        ImGui::End();
        return;
    }
    const auto selectedIt = indexById.find(selectedItemId_);
    if (selectedIt == indexById.end()) {
        selectedItemId_ = carried.front().first;
        quantity_ = 1;
        if (const auto item = session.items().items().find(selectedItemId_);
            item != session.items().items().end()) {
            durationMinutes_ = std::clamp(
                (item->second.fireLowerMinutes + item->second.fireUpperMinutes) / 2,
                1, 1440);
        }
    }
    const auto selectedCarried = indexById.find(selectedItemId_);
    const int owned = selectedCarried == indexById.end()
        ? 0 : carried[selectedCarried->second].second;
    quantity_ = std::clamp(quantity_, 1, std::max(1, owned));

    ImGui::TextDisabled("Item to place in the fire:");
    const std::string selectedLabel = itemName(session, selectedItemId_) +
        " (" + std::to_string(owned) + ")";
    if (ImGui::BeginCombo("##fire-item", selectedLabel.c_str())) {
        for (const auto& [itemId, count] : carried) {
            const std::string label = itemName(session, itemId) + " (" +
                std::to_string(count) + ")";
            const bool selected = itemId == selectedItemId_;
            if (ImGui::Selectable(label.c_str(), selected)) {
                selectedItemId_ = itemId;
                quantity_ = 1;
                if (const auto item = session.items().items().find(itemId);
                    item != session.items().items().end()) {
                    durationMinutes_ = std::clamp(
                        (item->second.fireLowerMinutes + item->second.fireUpperMinutes) / 2,
                        1, 1440);
                }
            }
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    const auto item = session.items().items().find(selectedItemId_);
    if (item == session.items().items().end() || owned <= 0) {
        ImGui::TextDisabled("Select a carried item.");
        ImGui::End();
        return;
    }
    const auto& def = item->second;
    ImGui::TextDisabled("Fire profile: safe window %d-%d min -> %s%s",
        def.fireLowerMinutes, def.fireUpperMinutes,
        itemName(session, def.fireResultItemId).c_str(),
        def.qiInfused ? " (Qi-infused)" : "");
    ImGui::TextDisabled("Overburn (%d+ min): destroyed into %s",
        def.fireUpperMinutes + 1,
        itemName(session, systems::FireSystem::scrapItemId(def)).c_str());
    if (owned > 1) {
        ImGui::SetNextItemWidth(110.0f);
        ImGui::InputInt("Quantity", &quantity_, 1, 10);
        quantity_ = std::clamp(quantity_, 1, owned);
        ImGui::SameLine();
    }
    ImGui::SetNextItemWidth(130.0f);
    ImGui::InputInt("Minutes in fire", &durationMinutes_, 1, 5);
    durationMinutes_ = std::clamp(durationMinutes_, 1, 1440);

    const auto outcome = systems::FireSystem::classify(def, quantity_, durationMinutes_);
    const std::string resultName = itemName(session, outcome.resultItemId);
    if (outcome.destroyed) {
        ImGui::TextColored(tokens::Warning, "At %d min: overburned -> %s x%d (item destroyed)",
            durationMinutes_, resultName.c_str(), outcome.quantity);
    } else if (outcome.transformed) {
        ImGui::TextColored(tokens::Success, "At %d min: %s x%d",
            durationMinutes_, resultName.c_str(), outcome.quantity);
    } else {
        ImGui::TextDisabled("At %d min: unchanged -> %s x%d",
            durationMinutes_, resultName.c_str(), outcome.quantity);
    }

    ImGui::BeginDisabled(locked);
    if (ImGui::Button("Put in fire", ImVec2(140.0f, 0.0f))) {
        std::string message;
        session.addItemToFire(fireId, selectedItemId_, quantity_, durationMinutes_, message);
        session.setStatus(message);
        // Keep quantity sane for next frame.
        quantity_ = 1;
    }
    ImGui::EndDisabled();
    if (locked) {
        ImGui::SameLine();
        ImGui::TextDisabled("Finish the current activity/bout first.");
    }

    ImGui::Separator();
    ImGui::TextDisabled("Pass time by the fire:");
    ImGui::BeginDisabled(locked);
    for (const auto& [label, hours] : std::vector<std::pair<const char*, double>>{
             {"Wait 10m", 10.0 / 60.0}, {"Wait 30m", 0.5}, {"Wait 1h", 1.0}}) {
        ImGui::PushID(label);
        if (ImGui::SmallButton(label)) {
            session.advanceHours(hours, false);
            session.setStatus("Waited by the fire.");
        }
        ImGui::PopID();
        ImGui::SameLine();
    }
    ImGui::EndDisabled();
    ImGui::NewLine();
    ImGui::End();
}

} // namespace terra::ui
