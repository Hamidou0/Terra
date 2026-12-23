#include "WorldScreen.h"
#include "WorldScreenInternal.h"

#include "ItemFilter.h"
#include "Theme.h"
#include "components/Modal.h"
#include "components/Panel.h"
#include "components/Widgets.h"
#include "theme/Fonts.h"
#include "theme/Tokens.h"
#include "systems/OrganizationSystem.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace terra::ui {

void WorldScreen::appendConversation(app::GameSession& session, const std::string& topic,
                                     const std::string& subjectId) {
    if (conversationNpcId_.empty()) return;
    const core::Npc* npc = session.findNpc(conversationNpcId_);
    const std::string name = npc ? npc->character.name : "Them";
    conversationLog_.push_back("You: " + std::string(topicLabel(topic)));
    conversationLog_.push_back(name + ": " + session.talkToNpc(
        conversationNpcId_, topic, subjectId));
    if (conversationLog_.size() > 60)
        conversationLog_.erase(conversationLog_.begin(),
            conversationLog_.begin() + 20);
}

void WorldScreen::drawExamineControl(app::GameSession& session,
                                     const std::string& actorId) {
    if (ImGui::Button(("Examine (Discover)##examine-" + actorId).c_str())) {
        core::Command command;
        command.type = core::CommandType::Discover;
        command.discoverTargetKind = "npc";
        command.targetId = actorId;
        session.setStatus(session.execute(command).message);
    }
    if (ImGui::IsItemHovered()) {
        ImGui::SetTooltip("Uses your Discover score (Insight + Divine Sense), costs Divine "
            "Sense if your discover skill requires it, and can only be attempted once per day. "
            "Strong targets may notice.");
    }
}

void WorldScreen::drawObservedFacts(app::GameSession& session,
                                    const std::string& actorId) {
    const auto* observed = session.npcObservation(actorId);
    ImGui::Separator();
    sectionHeader("Observed");
    if (observed == nullptr) {
        ImGui::TextDisabled("Not yet examined. Only facts revealed through Discover appear here; "
            "their live gear and techniques are never shown directly.");
        return;
    }
    const bool stale = session.npcObservationStale(actorId);
    const char* tierName = observed->tier >= 2 ? "broad"
        : observed->tier == 1 ? "partial" : "fragmentary";
    if (stale) {
        ImGui::TextColored(tokens::Warning,
            "Last examined day %lld (%s); may have changed since then.",
            observed->observedDay, tierName);
    } else {
        ImGui::TextColored(tokens::Success,
            "Last examined day %lld (%s).", observed->observedDay, tierName);
    }
    for (const auto& fact : observed->facts)
        ImGui::BulletText("%s", fact.c_str());
    if (!observed->observedItemIds.empty()) {
        ImGui::TextDisabled("Observed gear (recomputed relative bands):");
        for (const auto& itemId : observed->observedItemIds) {
            const auto item = session.items().items().find(itemId);
            const std::string name = item == session.items().items().end()
                ? itemId : item->second.name;
            const std::string summary = session.itemPowerSummary(itemId);
            ImGui::BulletText("%s%s%s", name.c_str(), summary.empty() ? "" : " — ",
                summary.c_str());
        }
    }
    if (!observed->observedTechniqueIds.empty()) {
        ImGui::TextDisabled("Observed techniques (recomputed relative bands):");
        for (const auto& techniqueId : observed->observedTechniqueIds) {
            const auto* technique = session.data().technique(techniqueId);
            const std::string name = technique ? technique->name : techniqueId;
            const std::string summary = session.techniquePowerSummary(techniqueId);
            ImGui::BulletText("%s%s%s", name.c_str(), summary.empty() ? "" : " — ",
                summary.c_str());
        }
    }
    if (stale)
        ImGui::TextDisabled("Examine again with Discover to refresh these notes.");
}

void WorldScreen::drawNpcDetail(app::GameSession& session) {
    if (!npcDetailOpen_) return;
    const core::Npc* npc = session.findNpc(selectedNpcId_);
    if (npc == nullptr || !npc->alive) {
        npcDetailOpen_ = false;
        return;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 modalSize(std::min(860.0f, viewport->WorkSize.x - 48.0f),
        std::min(640.0f, viewport->WorkSize.y - 72.0f));
    if (!beginModal("Conversation##npc-detail", npcDetailOpen_, modalSize))
        return;
    const std::string npcId = npc->persistentId;
    const int favor = [&session, &npcId] {
        const auto it = session.state().npcFavor.find(npcId);
        return it == session.state().npcFavor.end() ? 0 : it->second;
    }();
    const int tier = session.favorTier(npcId);
    ImGui::TextColored(tokens::Gold500, "%s", npc->character.name.c_str());
    {
        const float closeWidth = ImGui::CalcTextSize("Close").x +
            ImGui::GetStyle().FramePadding.x * 2.0f;
        const float rightX = ImGui::GetWindowWidth() - closeWidth -
            ImGui::GetStyle().WindowPadding.x;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), rightX));
        if (ImGui::Button("Close##npc-close-top")) npcDetailOpen_ = false;
    }
    ImGui::TextDisabled("%s | %s | %s", npc->occupation.c_str(),
        session.npcPresence(*npc).c_str(), session.npcMood(*npc).c_str());
    ImGui::TextDisabled("Drive: %s | Favor: %d (%s)", npc->drive.c_str(), favor,
        session.favorTierName(tier).c_str());
    ImGui::ProgressBar(std::clamp(static_cast<float>(favor) / 100.0f, 0.0f, 1.0f),
        ImVec2(-1.0f, 6.0f));
    ImGui::TextDisabled("Courtship: %d / 5", npc->courtship);
    {
        std::string schedule = "Day:";
        for (const auto& [start, end] : session.npcScheduleBlocks(*npc)) {
            const bool work = end > start && start == npc->workStartHour &&
                end == npc->workEndHour;
            schedule += " " + std::to_string(start) + "-" + std::to_string(end) +
                (work ? " work" : " rest");
        }
        ImGui::TextDisabled("%s", schedule.c_str());
    }
    if (npc->plan.active()) {
        const auto& step = npc->plan.steps[npc->plan.current];
        ImGui::TextDisabled("Plan: %s - next %s (day %lld %02d:00, %s)",
            npc->plan.goal.c_str(), step.action.c_str(), step.dueDay, step.dueHour,
            npc->plan.reason.c_str());
    }
    if (!npc->knownFacts.empty()) {
        ImGui::TextDisabled("They have heard:");
        int shown = 0;
        for (auto it = npc->knownFacts.rbegin();
             it != npc->knownFacts.rend() && shown < 3; ++it, ++shown)
            ImGui::BulletText("%s (%.0f%% sure)", it->text.c_str(), it->confidence * 100.0);
    }
    {
        const auto summary = session.npcSocialSummary(*npc);
        if (!summary.empty()) {
            ImGui::TextDisabled("Ties:");
            ImGui::TextWrapped("%s", summary.c_str());
        }
    }
    for (const auto& rel : npc->character.society.relationships) {
        if (rel.otherCharacterId != "player") continue;
        ImGui::TextDisabled("They know you as: %s", rel.namedState.c_str());
        for (const auto& event : rel.rememberedEvents)
            ImGui::BulletText("%s", event.c_str());
        break;
    }
    if (!npc->rememberedEvents.empty()) {
        ImGui::TextDisabled("Their memories of you:");
        for (auto it = npc->rememberedEvents.rbegin(); it != npc->rememberedEvents.rend(); ++it)
            ImGui::BulletText("%s", it->c_str());
    }
    if (npc->request.active) {
        ImGui::Separator();
        ImGui::TextColored(tokens::Gold500, "Errand");
        ImGui::TextWrapped("%s", npc->request.text.c_str());
        if (!npc->request.accepted) {
            if (ImGui::Button("Accept")) {
                std::string message;
                session.acceptNpcRequest(npcId, message);
                session.setStatus(message);
            }
            ImGui::SameLine();
            if (ImGui::Button("Decline")) {
                std::string message;
                session.declineNpcRequest(npcId, message);
                session.setStatus(message);
            }
        } else if (ImGui::Button(npc->request.kind == "deliver"
                       ? "Turn in items" : "Spend an hour helping")) {
            std::string message;
            session.fulfillNpcRequest(npcId, message);
            session.setStatus(message);
        }
    }
    ImGui::Separator();
    drawExamineControl(session, npcId);
    drawObservedFacts(session, npcId);
    ImGui::Separator();
    if (ImGui::Button("Gift")) {
        pendingGiftNpcId_ = npcId;
        giftPickerOpen_ = true;
        // Close the detail so the gift modal is not stacked inside it.
        npcDetailOpen_ = false;
    }
    ImGui::SameLine();
    if (ImGui::Button("Lend 10g")) {
        core::Command command;
        command.type = core::CommandType::LendCoin;
        command.targetId = npcId;
        command.amount = 10.0;
        session.setStatus(session.execute(command).message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Read mood")) {
        std::string message;
        session.readNpcMood(npcId, message);
        session.setStatus(message);
        conversationLog_.push_back("You: Read mood");
        conversationLog_.push_back(npc->character.name + ": " + message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Charm")) {
        std::string message;
        session.charmNpc(npcId, message);
        session.setStatus(message);
        conversationLog_.push_back("You: Charm");
        conversationLog_.push_back(npc->character.name + ": " + message);
    }
    ImGui::SameLine();
    if (ImGui::Button("Hire")) {
        core::Command command;
        command.type = core::CommandType::HireNpc;
        command.targetId = npcId;
        command.amount = static_cast<double>(session.hirePrice(npcId));
        session.setStatus(session.execute(command).message);
    }
    if (npc->spouseId.empty() && session.character().spouseId.empty() &&
        npc->character.age >= 16 && session.character().age >= 16) {
        ImGui::SameLine();
        if (ImGui::Button("Court (1h)")) {
            std::string message;
            session.courtNpc(npcId, message);
            session.setStatus(message);
        }
        ImGui::SameLine();
        const bool marriageReady = tier >= 2 && npc->courtship >= 3;
        ImGui::BeginDisabled(!marriageReady);
        if (ImGui::Button("Marry")) {
            core::Command command;
            command.type = core::CommandType::MarryNpc;
            command.targetId = npcId;
            session.setStatus(session.execute(command).message);
        }
        ImGui::EndDisabled();
        disabledTooltip("Needs Friendly favor and courtship 3.");
    }
    for (const auto& stack : npc->character.inventory.stacks) {
        if (stack.itemId.rfind("teleport_token", 0) != 0 || stack.quantity <= 0) continue;
        ImGui::SameLine();
        if (ImGui::Button("Buy token")) {
            core::Command command;
            command.type = core::CommandType::BuyNpcItem;
            command.actorId = npcId;
            command.targetId = stack.itemId;
            session.setStatus(session.execute(command).message);
        }
        break;
    }
    ImGui::SameLine();
    if (!confirmAttack_) {
        if (ImGui::Button("Attack...")) confirmAttack_ = true;
    } else {
        ImGui::TextColored(tokens::Cinnabar,
            "Attack %s? This may kill them, raise notoriety, and turn their kin hostile.",
            npc->character.name.c_str());
        ImGui::TextDisabled("%d other people are in town and may witness this.",
            std::max(0, session.witnessCount() - 1));
        if (ImGui::Button("Confirm attack")) {
            core::Command command;
            command.type = core::CommandType::AttackNpc;
            command.targetId = npcId;
            const auto attackResult = session.execute(command);
            session.setStatus(attackResult.message);
            if (attackResult.success) npcDetailOpen_ = false;
            confirmAttack_ = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) confirmAttack_ = false;
    }
    ImGui::Separator();
    ImGui::Text("Conversation");
    {
        // Wrap topic buttons to the panel width instead of spilling out of it.
        const float availableWidth = ImGui::GetContentRegionAvail().x;
        const float spacing = ImGui::GetStyle().ItemSpacing.x;
        const float framePadding = ImGui::GetStyle().FramePadding.x * 2.0f;
        float used = 0.0f;
        for (const auto& topic : session.availableTalkTopics(npcId)) {
            const char* label = topicLabel(topic);
            const float width = ImGui::CalcTextSize(label).x + framePadding;
            if (used > 0.0f && used + spacing + width <= availableWidth) {
                ImGui::SameLine();
                used += spacing + width;
            } else {
                used = width;
            }
            if (ImGui::SmallButton(label)) appendConversation(session, topic);
        }
    }
    {
        std::vector<const core::Npc*> others;
        for (const auto& other : session.state().world.npcs)
            if (other.alive && other.persistentId != npcId &&
                other.settlementId == session.state().currentTownId)
                others.push_back(&other);
        if (!others.empty()) {
            aboutPersonIndex_ = std::clamp(aboutPersonIndex_, 0,
                static_cast<int>(others.size()) - 1);
            std::vector<const char*> names;
            for (const auto* other : others) names.push_back(other->character.name.c_str());
            ImGui::SetNextItemWidth(240.0f);
            ImGui::Combo("##about-person", &aboutPersonIndex_, names.data(),
                static_cast<int>(names.size()));
            ImGui::SameLine();
            if (ImGui::SmallButton("Ask about them"))
                appendConversation(session, "about_someone",
                    others[static_cast<std::size_t>(aboutPersonIndex_)]->persistentId);
        }
    }
    ImGui::BeginChild("npc-transcript", ImVec2(0.0f, 180.0f), ImGuiChildFlags_Borders,
        ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if (conversationLog_.empty())
        ImGui::TextDisabled("Say something to %s.", npc->character.name.c_str());
    for (const auto& line : conversationLog_) ImGui::TextWrapped("%s", line.c_str());
    ImGui::EndChild();
    ImGui::Separator();
    if (ImGui::Button("Close", ImVec2(140.0f, 0.0f))) npcDetailOpen_ = false;
    ImGui::SameLine();
    ImGui::TextDisabled("Press Escape to close.");
    endModal();
}

void WorldScreen::drawGiftPicker(app::GameSession& session) {
    if (!giftPickerOpen_) return;
    const core::Npc* npc = session.findNpc(pendingGiftNpcId_);
    if (npc == nullptr || !npc->alive) {
        giftPickerOpen_ = false;
        return;
    }
    if (!beginModal("Gift##modal", giftPickerOpen_, ImVec2(720.0f, 480.0f))) return;
    ImGui::Text("Gift to %s", npc->character.name.c_str());
    ImGui::Separator();
    drawItemFilterBar(giftFilter_, session.items().items(), "gift");
    ImGui::SameLine();
    ImGui::Checkbox("Ascending##gift-sort", &giftSortAsc_);
    struct Row {
        std::string itemId;
        const core::ItemDefinition* definition{};
        int quantity{0};
    };
    std::vector<Row> rows;
    {
        std::unordered_map<std::string, int> quantities;
        for (const auto& stack : session.character().inventory.stacks)
            if (stack.quantity > 0) quantities[stack.itemId] += stack.quantity;
        for (const auto& [itemId, quantity] : quantities) {
            const auto defIt = session.items().items().find(itemId);
            if (defIt == session.items().items().end()) continue;
            if (!itemMatchesFilter(giftFilter_, defIt->second,
                    session.itemPowerInfo(itemId) ?
                        session.itemPowerInfo(itemId)->powerBand : std::string{})) continue;
            rows.push_back({itemId, &defIt->second, quantity});
        }
    }
    const auto lessBy = [this](const Row& a, const Row& b) {
        bool less = false;
        switch (giftFilter_.sort) {
        case 1: less = a.definition->category < b.definition->category; break;
        case 2: less = a.definition->tier < b.definition->tier; break;
        case 3: less = a.definition->value < b.definition->value; break;
        case 4: less = a.definition->weight < b.definition->weight; break;
        case 5: less = a.quantity < b.quantity; break;
        default: less = a.definition->name < b.definition->name; break;
        }
        return giftSortAsc_ ? less : !less;
    };
    std::sort(rows.begin(), rows.end(), lessBy);
    ImGui::BeginChild("gift-rows", ImVec2(0.0f, 300.0f), ImGuiChildFlags_Borders,
        ImGuiWindowFlags_AlwaysVerticalScrollbar);
    if (rows.empty()) {
        ImGui::TextDisabled("Nothing matches. Clear the filter or pack more first.");
    } else if (ImGui::BeginTable("gift-table", 5,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Item");
        ImGui::TableSetupColumn("Qty");
        ImGui::TableSetupColumn("Value");
        ImGui::TableSetupColumn("Weight");
        ImGui::TableSetupColumn("");
        ImGui::TableHeadersRow();
        for (const auto& row : rows) {
            ImGui::PushID(row.itemId.c_str());
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::Text("%s", row.definition->name.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d", row.quantity);
            ImGui::TableNextColumn(); ImGui::Text("%d", row.definition->value);
            ImGui::TableNextColumn(); ImGui::Text("%.2f", row.definition->weight);
            ImGui::TableNextColumn();
            if (ImGui::SmallButton("Gift")) {
                std::string message;
                session.giftToNpc(pendingGiftNpcId_, row.itemId, message);
                session.setStatus(message);
                giftPickerOpen_ = false;
                ImGui::CloseCurrentPopup();
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::EndChild();
    if (ImGui::Button("Cancel")) {
        giftPickerOpen_ = false;
        ImGui::CloseCurrentPopup();
    }
    endModal();
}

void WorldScreen::drawBackgroundNpcDetail(app::GameSession& session) {
    if (!backgroundDetailOpen_) return;
    const auto bg = session.findBackgroundNpc(selectedActorId_);
    bool alive = false;
    if (bg.has_value())
        for (const auto& entry : session.backgroundNpcs(bg->townId))
            if (entry.id == bg->id) alive = true;
    if (!bg.has_value() || !alive) {
        backgroundDetailOpen_ = false;
        return;
    }
    const auto* town = session.towns().town(bg->townId);
    const int hour = session.towns().currentHour(session.state());
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 modalSize(std::min(640.0f, viewport->WorkSize.x - 48.0f),
        std::min(480.0f, viewport->WorkSize.y - 72.0f));
    if (!beginModal("Conversation##bg-detail", backgroundDetailOpen_, modalSize))
        return;
    ImGui::TextColored(tokens::Gold500, "%s", bg->name.c_str());
    {
        const float closeWidth = ImGui::CalcTextSize("Close").x +
            ImGui::GetStyle().FramePadding.x * 2.0f;
        const float rightX = ImGui::GetWindowWidth() - closeWidth -
            ImGui::GetStyle().WindowPadding.x;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), rightX));
        if (ImGui::Button("Close##bg-close-top")) backgroundDetailOpen_ = false;
    }
    std::string organizationName;
    if (!bg->organizationId.empty())
        for (const auto& org : session.data().organizations())
            if (org.id == bg->organizationId) organizationName = org.name;
    ImGui::TextDisabled("%s | %s%s", bg->occupation.c_str(),
        organizationName.empty() ? "" : (organizationName + " | ").c_str(),
        [&]() {
            if (town == nullptr) return std::string{"in town"};
            const std::string loc = systems::PopulaceEngine::locationAt(*bg, hour, *town);
            for (const auto& building : town->buildings)
                if (building.id == loc) return "at " + building.name;
            return systems::PopulaceEngine::anchorKindAt(*bg, hour) == "gate"
                ? std::string{"at the gate"}
                : std::string{"in the square"};
        }().c_str());
    if (!organizationName.empty())
        ImGui::TextDisabled("Organization: %s", organizationName.c_str());
    ImGui::Separator();
    if (!bg->flavorLine.empty()) ImGui::TextWrapped("%s", bg->flavorLine.c_str());
    if (ImGui::SmallButton("Greet##bg-topic")) bgTopicIndex_ = 0;
    ImGui::SameLine();
    if (ImGui::SmallButton("Ask about this place##bg-topic")) bgTopicIndex_ = 1;
    if (!organizationName.empty()) {
        ImGui::SameLine();
        if (ImGui::SmallButton(("Ask about " + organizationName + "##bg-topic").c_str()))
            bgTopicIndex_ = 2;
    }
    if (!bg->dialogueLines.empty())
        ImGui::TextWrapped("%s", bg->dialogueLines[
            static_cast<std::size_t>(bgTopicIndex_) % bg->dialogueLines.size()].c_str());
    ImGui::Separator();
    if (!bgConfirmAttack_) {
        if (ImGui::Button("Attack...")) bgConfirmAttack_ = true;
    } else {
        ImGui::TextColored(tokens::Warning, "Attack %s? They will fight back.",
            bg->name.c_str());
        if (ImGui::Button("Attack for real")) {
            core::Command command;
            command.type = core::CommandType::AttackNpc;
            command.targetId = bg->id;
            session.setStatus(session.execute(command).message);
            backgroundDetailOpen_ = false;
            bgConfirmAttack_ = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel##bg-attack")) bgConfirmAttack_ = false;
    }
    ImGui::Separator();
    drawExamineControl(session, bg->id);
    drawObservedFacts(session, bg->id);
    ImGui::Separator();
    if (ImGui::Button("Close", ImVec2(140.0f, 0.0f))) backgroundDetailOpen_ = false;
    endModal();
}

void WorldScreen::drawBeastDetail(app::GameSession& session) {
    if (!beastDetailOpen_) return;
    const auto beast = session.findWildBeast(selectedActorId_);
    bool alive = false;
    if (beast.has_value())
        for (const auto& entry : session.wildBeastsAt(beast->placeId))
            if (entry.actorId == beast->actorId) alive = true;
    if (!beast.has_value() || !alive) {
        beastDetailOpen_ = false;
        return;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const ImVec2 modalSize(std::min(560.0f, viewport->WorkSize.x - 48.0f),
        std::min(420.0f, viewport->WorkSize.y - 72.0f));
    if (!beginModal("Beast##beast-detail", beastDetailOpen_, modalSize)) return;
    ImGui::TextColored(tokens::Gold500, "%s", beast->name.c_str());
    {
        const float closeWidth = ImGui::CalcTextSize("Close").x +
            ImGui::GetStyle().FramePadding.x * 2.0f;
        const float rightX = ImGui::GetWindowWidth() - closeWidth -
            ImGui::GetStyle().WindowPadding.x;
        ImGui::SameLine(std::max(ImGui::GetCursorPosX(), rightX));
        if (ImGui::Button("Close##beast-close-top")) beastDetailOpen_ = false;
    }
    const std::string kindLabel =
        beast->kind == "prey" ? "Prey" :
        beast->kind == "spirit_beast" ? "Spirit Beast" : "Beast";
    ImGui::TextDisabled("%s | Tier %d", kindLabel.c_str(), beast->tier);
    if (!beast->description.empty()) ImGui::TextWrapped("%s", beast->description.c_str());
    int packCount = 0;
    for (const auto& entry : session.wildBeastsAt(beast->placeId))
        if (entry.packId == beast->packId) ++packCount;
    if (packCount > 1)
        ImGui::TextDisabled("One of a pack of %d.", packCount);
    if (beast->fleeChance >= 0.4f)
        ImGui::TextDisabled("Skittish - it may bolt before a fight starts.");
    else if (beast->aggression >= 0.7f)
        ImGui::TextDisabled("It looks ready to charge.");
    ImGui::Separator();
    if (!beastConfirmAttack_) {
        if (ImGui::Button("Attack")) beastConfirmAttack_ = true;
    } else {
        ImGui::TextColored(tokens::Warning, "Attack the %s?", beast->name.c_str());
        if (ImGui::Button("Attack for real##beast")) {
            core::Command command;
            command.type = core::CommandType::AttackNpc;
            command.targetId = beast->actorId;
            session.setStatus(session.execute(command).message);
            beastDetailOpen_ = false;
            beastConfirmAttack_ = false;
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel##beast-attack")) beastConfirmAttack_ = false;
    }
    ImGui::Separator();
    if (ImGui::Button("Leave", ImVec2(140.0f, 0.0f))) beastDetailOpen_ = false;
    endModal();
}


} // namespace terra::ui
