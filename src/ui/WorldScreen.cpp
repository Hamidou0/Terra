#include "WorldScreen.h"

#include "Theme.h"
#include <imgui.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace terra::ui {

void WorldScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    const auto& data = session.data();
    const auto& state = session.state();
    const auto& character = session.character();

    beginMainScreen("The World");
    if (ImGui::Button("Character")) screen = app::AppScreen::CharacterSheet;
    ImGui::SameLine();
    if (ImGui::Button("Inventory")) screen = app::AppScreen::Inventory;
    ImGui::SameLine();
    if (ImGui::Button("Crafting")) screen = app::AppScreen::Crafting;
    ImGui::SameLine();
    if (ImGui::Button("Cultivation")) screen = app::AppScreen::Cultivation;
    ImGui::SameLine();
    if (ImGui::Button("Sparring")) screen = app::AppScreen::Sparring;
    ImGui::SameLine();
    if (ImGui::Button("Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::SameLine();
    if (ImGui::Button("Advance one day")) {
        core::Command command;
        command.type = core::CommandType::AdvanceDay;
        const auto result = session.execute(command);
        session.setStatus(result.message);
    }
    ImGui::Separator();

    const auto templateEntry = std::find_if(data.worldTemplates().begin(), data.worldTemplates().end(),
        [&state](const auto& entry) { return entry.id == state.worldTemplateId; });
    if (templateEntry != data.worldTemplates().end()) {
        ImGui::Text("%s", templateEntry->name.c_str());
        ImGui::TextWrapped("%s", templateEntry->description.c_str());
        ImGui::TextDisabled("Settlements: %d | Races present: %d", templateEntry->settlementCount,
            static_cast<int>(templateEntry->raceIds.size()));
    } else {
        ImGui::Text("World template: %s", state.worldTemplateId.c_str());
    }
    const double clockHourValue = std::fmod(state.hoursIntoDay, 24.0);
    const int clockHour = static_cast<int>(std::floor(clockHourValue));
    const int clockMinute = static_cast<int>((clockHourValue - clockHour) * 60.0);
    ImGui::Text("Day %lld %02d:%02d | Character age %d | %d simulated NPCs | Gold %d | Spirit Stones %d",
        state.world.day, clockHour, clockMinute, character.age,
        static_cast<int>(state.world.npcs.size()), character.goldCoins,
        character.spiritStones);
    if (!session.status().empty()) {
        ImGui::TextWrapped("%s", session.status().c_str());
    }

    if (ImGui::BeginTabBar("world-tabs")) {
        if (ImGui::BeginTabItem("Events")) {
            beginScrollableContent("world-events");
            const auto& events = session.events();
            if (events.empty()) ImGui::TextDisabled("No events recorded yet.");
            for (auto iterator = events.rbegin(); iterator != events.rend(); ++iterator) {
                ImGui::BulletText("Day %lld — %s", iterator->day, iterator->message.c_str());
            }
            endScrollableContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Organizations")) {
            beginScrollableContent("world-organizations");
            for (const auto& organization : data.organizations()) {
                if (!ImGui::CollapsingHeader(organization.name.c_str())) continue;
                ImGui::TextWrapped("%s", organization.description.c_str());
                if (!organization.ranks.empty()) {
                    ImGui::Text("Ranks:");
                    for (const auto& rank : organization.ranks)
                        ImGui::BulletText("%s (contribution %.0f)", rank.name.c_str(), rank.minimumContribution);
                }
                if (!organization.tasks.empty()) {
                    ImGui::Text("Tasks:");
                    for (const auto& task : organization.tasks) {
                        ImGui::BulletText("%s — service %.1f, reputation %.1f, contribution %.1f",
                            task.name.c_str(), task.service, task.reputation, task.contribution);
                        if (!task.description.empty()) ImGui::TextDisabled("  %s", task.description.c_str());
                    }
                }
                const auto membership = std::find_if(character.society.memberships.begin(),
                    character.society.memberships.end(),
                    [&organization](const auto& entry) { return entry.organizationId == organization.id; });
                if (membership != character.society.memberships.end())
                    ImGui::TextColored(ImVec4(0.55f, 0.85f, 0.6f, 1.0f), "Member — rank %s",
                        membership->rankId.c_str());
                else
                    ImGui::TextDisabled("Not a member.");
            }
            endScrollableContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Activities")) {
            beginScrollableContent("world-activities");
            auto& active = session.state().activity;
            if (data.activities().empty()) {
                ImGui::TextDisabled("No activities are configured.");
            } else {
                activityIndex_ = std::clamp(activityIndex_, 0,
                    static_cast<int>(data.activities().size()) - 1);
                if (active.active && active.kind == core::ActivityKind::Activity) {
                    const auto definition = std::find_if(data.activities().begin(),
                        data.activities().end(), [&active](const auto& entry) {
                            return entry.id == active.targetId;
                        });
                    ImGui::TextColored(ImVec4(0.82f, 0.65f, 0.29f, 1.0f),
                        "Activity in progress: %s (%d / %d h)",
                        definition == data.activities().end() ? active.targetId.c_str()
                                                              : definition->name.c_str(),
                        active.completedHours, active.totalHours);
                    const int remaining = std::max(0, active.totalHours - active.completedHours);
                    if (definition != data.activities().end() && remaining > 0) {
                        const auto projection = session.progression().estimateRates(character,
                            definition->attributeXpPerHour, static_cast<double>(remaining));
                        if (projection.success)
                            ImGui::Text("Projected for remaining %d h: %s", remaining,
                                systems::AttributeProgressionEngine::formatGains(projection).c_str());
                    }
                    ImGui::BeginDisabled(remaining <= 0);
                    if (ImGui::Button("Advance 1 hour")) {
                        core::Command command;
                        command.type = core::CommandType::AdvanceActivity;
                        command.amount = 1.0;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    ImGui::BeginDisabled(remaining <= 0);
                    if (ImGui::Button("Advance remaining")) {
                        core::Command command;
                        command.type = core::CommandType::AdvanceActivity;
                        command.amount = static_cast<double>(remaining);
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::Button("Stop activity")) {
                        core::Command command;
                        command.type = core::CommandType::StopActivity;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                    if (!active.lastMessage.empty())
                        ImGui::TextWrapped("%s", active.lastMessage.c_str());
                } else if (active.active) {
                    ImGui::TextDisabled("Another activity is in progress (%s, %d / %d h).",
                        core::activityKindId(active.kind), active.completedHours, active.totalHours);
                    if (ImGui::Button("Stop current activity")) {
                        core::Command command;
                        command.type = core::CommandType::StopActivity;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                } else {
                    std::vector<const char*> names;
                    names.reserve(data.activities().size());
                    for (const auto& activity : data.activities()) names.push_back(activity.name.c_str());
                    ImGui::SetNextItemWidth(300.0f);
                    ImGui::Combo("Activity", &activityIndex_, names.data(),
                        static_cast<int>(names.size()));
                    const auto& selected = data.activities()[static_cast<std::size_t>(activityIndex_)];
                    ImGui::TextWrapped("%s", selected.description.c_str());
                    ImGui::TextDisabled("Category: %s | Base %.0f h", selected.category.c_str(),
                        selected.baseHours);
                    if (!selected.attributeXpPerHour.empty()) {
                        std::string rateText;
                        for (const auto& [attributeId, rate] : selected.attributeXpPerHour) {
                            if (!rateText.empty()) rateText += ", ";
                            rateText += attributeId + " " + std::to_string(rate) + " XP/h";
                        }
                        ImGui::Text("Attribute XP: %s", rateText.c_str());
                    }
                    if (selected.spiritStoneRewardPerHour > 0.0)
                        ImGui::Text("Spirit stones: %.0f / hour", selected.spiritStoneRewardPerHour);
                    if (!selected.organizationId.empty())
                        ImGui::TextDisabled("Credits organization: %s", selected.organizationId.c_str());
                    ImGui::SetNextItemWidth(160.0f);
                    ImGui::InputInt("Duration (whole hours)", &activityHours_);
                    activityHours_ = std::clamp(activityHours_, 1, 168);
                    const auto projection = session.progression().estimateRates(character,
                        selected.attributeXpPerHour, static_cast<double>(activityHours_));
                    if (projection.success)
                        ImGui::Text("Projected for %d h: %s", activityHours_,
                            systems::AttributeProgressionEngine::formatGains(projection).c_str());
                    if (ImGui::Button("Begin activity")) {
                        core::Command command;
                        command.type = core::CommandType::BeginActivity;
                        command.activityKind = core::ActivityKind::Activity;
                        command.targetId = selected.id;
                        command.amount = static_cast<double>(activityHours_);
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                }
            }
            ImGui::Separator();
            for (const auto& activity : data.activities()) {
                ImGui::BulletText("%s (%s) — base %.0f h", activity.name.c_str(), activity.category.c_str(),
                    activity.baseHours);
                ImGui::TextDisabled("  %s", activity.description.c_str());
            }
            endScrollableContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Towns")) {
            beginScrollableContent("world-towns");
            if (data.towns().empty()) {
                ImGui::TextDisabled("No towns are configured.");
            } else {
                if (lastTownId_ != state.currentTownId) {
                    lastTownId_ = state.currentTownId;
                    for (std::size_t i = 0; i < data.towns().size(); ++i)
                        if (data.towns()[i].id == state.currentTownId)
                            townIndex_ = static_cast<int>(i);
                }
                townIndex_ = std::clamp(townIndex_, 0, static_cast<int>(data.towns().size()) - 1);
                std::vector<const char*> townNames;
                for (const auto& town : data.towns()) townNames.push_back(town.name.c_str());
                ImGui::SetNextItemWidth(300.0f);
                ImGui::Combo("Town", &townIndex_, townNames.data(), static_cast<int>(townNames.size()));
                const auto& town = data.towns()[static_cast<std::size_t>(townIndex_)];
                ImGui::TextWrapped("%s", town.description.c_str());
                const auto currentTown = std::find_if(data.towns().begin(), data.towns().end(),
                    [&state](const auto& entry) { return entry.id == state.currentTownId; });
                ImGui::Text("Current town: %s", currentTown == data.towns().end()
                    ? state.currentTownId.c_str() : currentTown->name.c_str());
                if (town.id != state.currentTownId) {
                    ImGui::SameLine();
                    if (ImGui::Button(("Travel here (4h)##" + town.id).c_str())) {
                        core::Command command;
                        command.type = core::CommandType::TravelToTown;
                        command.locationId = town.id;
                        const auto result = session.execute(command);
                        session.setStatus(result.message);
                    }
                }
                ImGui::Text("Local hour: %02d:00 | Gold: %d | Spirit stones: %d",
                    session.towns().currentHour(state), character.goldCoins,
                    character.spiritStones);
                bool merchantFound = false;
                for (const auto& building : town.buildings)
                    if (building.id == selectedMerchantBuildingId_) merchantFound = true;
                if (!merchantFound)
                    selectedMerchantBuildingId_ = town.buildings.empty() ? "" : town.buildings.front().id;
                if (!town.buildings.empty()) {
                    std::vector<const char*> merchantNames;
                    int merchantIndex = 0;
                    for (std::size_t i = 0; i < town.buildings.size(); ++i) {
                        merchantNames.push_back(town.buildings[i].name.c_str());
                        if (town.buildings[i].id == selectedMerchantBuildingId_)
                            merchantIndex = static_cast<int>(i);
                    }
                    ImGui::SetNextItemWidth(320.0f);
                    if (ImGui::Combo("Select merchant / service", &merchantIndex,
                        merchantNames.data(), static_cast<int>(merchantNames.size())))
                        selectedMerchantBuildingId_ = town.buildings[
                            static_cast<std::size_t>(merchantIndex)].id;
                }
                for (const auto& building : town.buildings) {
                    if (building.id != selectedMerchantBuildingId_) continue;
                    ImGui::Separator();
                    std::string availability;
                    const bool available = session.towns().serviceAvailable(state, town,
                        building.id, availability);
                    ImGui::TextColored(available ? ImVec4(0.55f, 0.85f, 0.60f, 1.0f)
                                                 : ImVec4(0.90f, 0.55f, 0.35f, 1.0f),
                        "%s — %s", building.name.c_str(), building.serviceType.c_str());
                    if (!available) {
                        ImGui::SameLine();
                        ImGui::TextDisabled("(%s)", availability.c_str());
                    }
                    if (building.serviceType == "tavern") {
                        ImGui::TextDisabled("Meal: %.0f stones, hunger -%.0f | Lodging: %.0f stones / %d h",
                            building.mealPrice, building.mealHungerReduction, building.lodgingPrice,
                            building.lodgingHours);
                        ImGui::BeginDisabled(!available);
                        if (ImGui::Button(("Buy meal##" + building.id).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::TavernMeal;
                            command.locationId = town.id;
                            command.buildingId = building.id;
                            const auto result = session.execute(command);
                            session.setStatus(result.message);
                        }
                        ImGui::SameLine();
                        if (ImGui::Button(("Rent room##" + building.id).c_str())) {
                            core::Command command;
                            command.type = core::CommandType::TavernLodge;
                            command.locationId = town.id;
                            command.buildingId = building.id;
                            command.amount = building.lodgingHours;
                            const auto result = session.execute(command);
                            session.setStatus(result.message);
                        }
                        ImGui::EndDisabled();
                        continue;
                    }
                    if (!building.stockItemIds.empty()) {
                        std::vector<std::string> stockCategories{"All"};
                        for (const auto& itemId : building.stockItemIds) {
                            const auto item = session.items().items().find(itemId);
                            if (item != session.items().items().end() &&
                                std::find(stockCategories.begin(), stockCategories.end(),
                                    item->second.category) == stockCategories.end())
                                stockCategories.push_back(item->second.category);
                        }
                        std::vector<const char*> stockCategoryNames;
                        for (const auto& category : stockCategories)
                            stockCategoryNames.push_back(category.c_str());
                        stockCategoryFilter_ = std::clamp(stockCategoryFilter_, 0,
                            static_cast<int>(stockCategoryNames.size()) - 1);
                        ImGui::SetNextItemWidth(180.0f);
                        ImGui::Combo(("Category##stock" + building.id).c_str(),
                            &stockCategoryFilter_, stockCategoryNames.data(),
                            static_cast<int>(stockCategoryNames.size()));
                        ImGui::SameLine();
                        const char* sortModes[] = {"Name", "Price", "Stock"};
                        ImGui::SetNextItemWidth(180.0f);
                        ImGui::Combo(("Sort stock##" + building.id).c_str(), &stockSort_,
                            sortModes, IM_ARRAYSIZE(sortModes));
                        std::vector<std::string> stockIds;
                        for (const auto& itemId : building.stockItemIds) {
                            const auto item = session.items().items().find(itemId);
                            if (stockCategoryFilter_ != 0 &&
                                (item == session.items().items().end() ||
                                 item->second.category != stockCategories[
                                    static_cast<std::size_t>(stockCategoryFilter_)])) continue;
                            stockIds.push_back(itemId);
                        }
                        std::sort(stockIds.begin(), stockIds.end(), [&](const auto& a, const auto& b) {
                            const auto itemA = session.items().items().find(a);
                            const auto itemB = session.items().items().find(b);
                            const std::string nameA = itemA == session.items().items().end()
                                ? a : itemA->second.name;
                            const std::string nameB = itemB == session.items().items().end()
                                ? b : itemB->second.name;
                            if (stockSort_ == 1)
                                return itemA != session.items().items().end() &&
                                    itemB != session.items().items().end() &&
                                    itemA->second.value < itemB->second.value;
                            if (stockSort_ == 2) {
                                const auto stockTown = state.townStock.find(town.id);
                                int ra = 0, rb = 0;
                                if (stockTown != state.townStock.end()) {
                                    const auto sa = stockTown->second.find(building.id + ":" + a);
                                    const auto sb = stockTown->second.find(building.id + ":" + b);
                                    if (sa != stockTown->second.end()) ra = sa->second;
                                    if (sb != stockTown->second.end()) rb = sb->second;
                                }
                                return ra < rb;
                            }
                            return nameA < nameB;
                        });
                        if (ImGui::BeginTable(("stock-" + building.id).c_str(), 4,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg)) {
                            ImGui::TableSetupColumn("Stock");
                            ImGui::TableSetupColumn("Price");
                            ImGui::TableSetupColumn("Remaining");
                            ImGui::TableSetupColumn("Action");
                            ImGui::TableHeadersRow();
                            for (const auto& itemId : stockIds) {
                                const auto item = session.items().items().find(itemId);
                                if (item == session.items().items().end()) continue;
                                const auto stockTown = state.townStock.find(town.id);
                                int remaining = 0;
                                if (stockTown != state.townStock.end()) {
                                    const auto stock = stockTown->second.find(building.id + ":" + itemId);
                                    if (stock != stockTown->second.end()) remaining = stock->second;
                                }
                                ImGui::TableNextRow();
                                ImGui::TableNextColumn();
                                const std::string stockName = session.materialDisplayName(itemId);
                                ImGui::TextUnformatted(stockName.empty()
                                    ? item->second.name.c_str() : stockName.c_str());
                                ImGui::TableNextColumn(); ImGui::Text("%d",
                                    session.towns().buyPrice(character, item->second, remaining,
                                        session.balance().town.restockQuantity));
                                ImGui::TableNextColumn(); ImGui::Text("%d", remaining);
                                ImGui::TableNextColumn();
                                ImGui::BeginDisabled(!available || remaining <= 0);
                                if (ImGui::Button(("Buy##" + building.id + itemId).c_str())) {
                                    core::Command command;
                                    command.type = core::CommandType::BuyItem;
                                    command.locationId = town.id;
                                    command.buildingId = building.id;
                                    command.targetId = itemId;
                                    const auto result = session.execute(command);
                                    session.setStatus(result.message);
                                }
                                ImGui::EndDisabled();
                            }
                            ImGui::EndTable();
                        }
                    }
                }

                ImGui::Separator();
                const registry::TownBuildingDefinition* selectedBuilding = nullptr;
                for (const auto& building : town.buildings)
                    if (building.id == selectedMerchantBuildingId_) selectedBuilding = &building;
                if (!selectedBuilding || selectedBuilding->serviceType == "tavern") {
                    ImGui::TextDisabled("Select a shop or library merchant before selling items.");
                } else {
                    ImGui::Text("Sell to %s", selectedBuilding->name.c_str());
                    if (character.inventory.stacks.empty()) {
                        ImGui::TextDisabled("Nothing to sell.");
                    } else {
                        std::vector<std::string> sellCategories{"All"};
                        for (const auto& stack : character.inventory.stacks) {
                            const auto item = session.items().items().find(stack.itemId);
                            if (item != session.items().items().end() &&
                                std::find(sellCategories.begin(), sellCategories.end(),
                                    item->second.category) == sellCategories.end())
                                sellCategories.push_back(item->second.category);
                        }
                        std::vector<const char*> sellCategoryNames;
                        for (const auto& category : sellCategories)
                            sellCategoryNames.push_back(category.c_str());
                        sellCategoryFilter_ = std::clamp(sellCategoryFilter_, 0,
                            static_cast<int>(sellCategoryNames.size()) - 1);
                        ImGui::SetNextItemWidth(180.0f);
                        ImGui::Combo("Category##sell", &sellCategoryFilter_,
                            sellCategoryNames.data(),
                            static_cast<int>(sellCategoryNames.size()));
                        ImGui::SameLine();
                        const char* sellSortModes[] = {"Name", "Quantity", "Value"};
                        ImGui::SetNextItemWidth(180.0f);
                        ImGui::Combo("Sort sell list", &sellSort_, sellSortModes,
                            IM_ARRAYSIZE(sellSortModes));
                        ImGui::SameLine();
                        ImGui::SetNextItemWidth(100.0f);
                        ImGui::InputInt("Sell amount", &sellAmount_);
                        sellAmount_ = std::clamp(sellAmount_, 1, 999);
                        std::vector<const core::InventoryStack*> stacks;
                        for (const auto& stack : character.inventory.stacks) {
                            const auto item = session.items().items().find(stack.itemId);
                            if (sellCategoryFilter_ != 0 &&
                                (item == session.items().items().end() ||
                                 item->second.category != sellCategories[
                                    static_cast<std::size_t>(sellCategoryFilter_)])) continue;
                            stacks.push_back(&stack);
                        }
                        std::sort(stacks.begin(), stacks.end(), [&](const auto* a, const auto* b) {
                            const auto itemA = session.items().items().find(a->itemId);
                            const auto itemB = session.items().items().find(b->itemId);
                            const std::string nameA = itemA == session.items().items().end()
                                ? a->itemId : itemA->second.name;
                            const std::string nameB = itemB == session.items().items().end()
                                ? b->itemId : itemB->second.name;
                            if (sellSort_ == 1) return a->quantity > b->quantity;
                            if (sellSort_ == 2)
                                return itemA != session.items().items().end() &&
                                    itemB != session.items().items().end() &&
                                    itemA->second.value > itemB->second.value;
                            return nameA < nameB;
                        });
                        for (const auto* stack : stacks) {
                            const auto item = session.items().items().find(stack->itemId);
                            if (item == session.items().items().end()) continue;
                            const std::string identifier = stack->instanceId.empty()
                                ? stack->itemId : stack->instanceId;
                            ImGui::PushID(identifier.c_str());
                            const int availableQuantity = stack->instanceId.empty()
                                ? stack->quantity : 1;
                            const std::string sellName = session.materialDisplayName(stack->itemId);
                            ImGui::Text("%s x%d — %d stones each", sellName.empty()
                                ? item->second.name.c_str() : sellName.c_str(),
                                availableQuantity, session.towns().sellPrice(character, item->second));
                            ImGui::SameLine();
                            if (ImGui::Button("Sell")) {
                                core::Command command;
                                command.type = core::CommandType::SellItem;
                                command.targetId = identifier;
                                command.amount = static_cast<double>(
                                    std::min(sellAmount_, availableQuantity));
                                const auto result = session.execute(command);
                                session.setStatus(result.message);
                            }
                            ImGui::PopID();
                        }
                    }
                }

                ImGui::Separator();
                ImGui::Text("People");
                for (const auto& npc : state.world.npcs) {
                    if (npc.settlementId != town.id) continue;
                    const bool working = npc.workStartHour <= npc.workEndHour
                        ? session.towns().currentHour(state) >= npc.workStartHour &&
                          session.towns().currentHour(state) < npc.workEndHour
                        : session.towns().currentHour(state) >= npc.workStartHour ||
                          session.towns().currentHour(state) < npc.workEndHour;
                    ImGui::BulletText("%s — %s (%s)", npc.character.name.c_str(),
                        npc.occupation.c_str(), working ? "working" : "away");
                    if (!npc.craftingDomains.empty()) {
                        std::string domains;
                        for (const auto& domain : npc.craftingDomains) {
                            if (!domains.empty()) domains += "/";
                            domains += domain;
                        }
                        ImGui::SameLine();
                        ImGui::TextDisabled("[appraises %s]", domains.c_str());
                    }
                    if (!npc.dialogue.empty()) ImGui::TextDisabled("  \"%s\"", npc.dialogue.c_str());
                    if (npc.settlementId == state.currentTownId && working &&
                        !npc.teachingKnowledgeLists.empty()) {
                        ImGui::Indent();
                        for (const auto& listId : npc.teachingKnowledgeLists) {
                            const bool learned = std::find(
                                session.state().crafting.knowledge.learnedKnowledgeLists.begin(),
                                session.state().crafting.knowledge.learnedKnowledgeLists.end(),
                                listId) !=
                                session.state().crafting.knowledge.learnedKnowledgeLists.end();
                            if (learned) continue;
                            const auto* list = session.data().crafting().knowledgeList(listId);
                            if (!list) continue;
                            const std::string label = "Study " + list->name + "##teach-" +
                                npc.persistentId + "-" + listId;
                            if (ImGui::SmallButton(label.c_str())) {
                                std::string message;
                                session.beginKnowledgeStudy(listId, "", npc.persistentId, message);
                                session.setStatus(message);
                            }
                            ImGui::SameLine();
                        }
                        ImGui::NewLine();
                        ImGui::Unindent();
                    }
                }
            }
            endScrollableContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Buildings")) {
            beginScrollableContent("world-buildings");
            for (const auto& building : data.buildings()) {
                ImGui::BulletText("%s (%s)", building.name.c_str(), building.facilityType.c_str());
                ImGui::TextDisabled("  %s", building.description.c_str());
            }
            endScrollableContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Crafting")) {
            beginScrollableContent("world-crafting");
            for (const auto& recipe : data.recipes()) {
                if (!ImGui::CollapsingHeader(recipe.name.c_str())) continue;
                ImGui::TextDisabled("Category: %s | Difficulty %.1f | Output x%d", recipe.category.c_str(),
                    recipe.difficulty, recipe.outputQuantity);
                for (const auto& ingredient : recipe.ingredients) {
                    const auto item = session.items().items().find(ingredient.itemId);
                    ImGui::BulletText("%s x%d", item == session.items().items().end()
                        ? ingredient.itemId.c_str() : item->second.name.c_str(), ingredient.quantity);
                }
            }
            endScrollableContent();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("People")) {
            beginScrollableContent("world-people");
            if (state.world.npcs.empty()) {
                ImGui::TextDisabled("The simulation has not spawned any NPCs yet.");
            } else {
                for (std::size_t index = 0; index < state.world.npcs.size() && index < 100; ++index) {
                    const auto& npc = state.world.npcs[index];
                    ImGui::BulletText("%s — %s in %s", npc.character.name.c_str(), npc.occupation.c_str(),
                        npc.settlementId.c_str());
                    if (!npc.craftingDomains.empty()) {
                        std::string domains;
                        for (const auto& domain : npc.craftingDomains) {
                            if (!domains.empty()) domains += "/";
                            domains += domain;
                        }
                        ImGui::SameLine();
                        ImGui::TextDisabled("[appraises %s]", domains.c_str());
                    }
                }
            }
            endScrollableContent();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}

} // namespace terra::ui
