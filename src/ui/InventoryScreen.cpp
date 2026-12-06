#include "InventoryScreen.h"

#include "Theme.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace terra::ui {

void InventoryScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    auto& character = session.character();
    session.recordEncounteredMaterials();
    const auto& catalog = session.items().items();
    const auto& data = session.data();

    beginMainScreen("Inventory");
    if (ImGui::Button("Character")) screen = app::AppScreen::CharacterSheet;
    ImGui::SameLine();
    if (ImGui::Button("Crafting")) screen = app::AppScreen::Crafting;
    ImGui::SameLine();
    if (ImGui::Button("Cultivation")) screen = app::AppScreen::Cultivation;
    ImGui::SameLine();
    if (ImGui::Button("World")) screen = app::AppScreen::World;
    ImGui::SameLine();
    if (ImGui::Button("Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::Separator();

    ImGui::Text("Carried weight %.1f / %.1f", character.inventory.carriedWeight,
        character.inventory.maximumWeight);
    ImGui::SameLine();
    ImGui::TextDisabled("| %d stack(s) | Gold %d | Spirit Stones %d",
        static_cast<int>(character.inventory.stacks.size()), character.goldCoins,
        character.spiritStones);
    ImGui::Separator();
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float equipmentHeight = std::max(150.0f, available.y * 0.30f);
    const float itemsHeight = std::max(190.0f, available.y * 0.42f);
    beginScrollableContent("inventory-equipment", equipmentHeight);
    ImGui::Text("Equipment");
    if (ImGui::BeginTable("equipment-slots", 3,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Slot");
        ImGui::TableSetupColumn("Item");
        ImGui::TableSetupColumn("Actions");
        ImGui::TableHeadersRow();
        const char* slots[] = {"head", "body", "main_hand", "off_hand", "accessory", "trinket",
            "tool_farming", "tool_harvesting", "tool_mining", "tool_woodcutting", "tool_forging"};
        for (const char* slot : slots) {
            ImGui::TableNextRow();
            ImGui::TableNextColumn(); ImGui::TextUnformatted(slot);
            ImGui::TableNextColumn();
            const auto equipped = character.inventory.equipmentSlots.find(slot);
            if (equipped == character.inventory.equipmentSlots.end()) {
                ImGui::TextDisabled("Empty");
                ImGui::TableNextColumn();
                continue;
            }
            const auto* item = session.equipment().resolveItem(equipped->second, &character);
            int durability = 0;
            for (const auto& stack : character.inventory.stacks)
                if (stack.instanceId == equipped->second ||
                    (stack.instanceId.empty() && stack.itemId == equipped->second)) {
                    durability = stack.durability;
                    break;
                }
            ImGui::Text("%s (%d/%d)", item ? item->name.c_str() : equipped->second.c_str(),
                durability, item ? item->maximumDurability : 0);
            ImGui::TableNextColumn();
            ImGui::PushID(("slot-" + std::string(slot)).c_str());
            if (ImGui::SmallButton("Unequip")) {
                std::string equipError;
                if (session.equipment().unequip(character, slot, equipError))
                    session.setStatus("Unequipped " + equipped->second + ".");
                else
                    session.setStatus(equipError);
            }
            if (item && durability < item->maximumDurability) {
                ImGui::SameLine();
                const int cost = session.equipment().repairCost(character, equipped->second);
                const std::string label = "Repair (" + terra::core::formatCurrency(
                    {cost, item->currency}) + ")";
                if (ImGui::SmallButton(label.c_str())) {
                    std::string repairMessage;
                    session.equipment().repair(character, equipped->second, repairMessage);
                    session.setStatus(repairMessage);
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    endScrollableContent();
    beginScrollableContent("inventory-items", itemsHeight);

    std::string toRemove;
    std::vector<std::string> categories{"All"};
    for (const auto& [id, item] : catalog) {
        (void)id;
        if (std::find(categories.begin(), categories.end(), item.category) == categories.end())
            categories.push_back(item.category);
    }
    std::vector<const char*> categoryNames;
    for (const auto& category : categories) categoryNames.push_back(category.c_str());
    categoryFilter_ = std::clamp(categoryFilter_, 0, static_cast<int>(categoryNames.size()) - 1);
    ImGui::SetNextItemWidth(180.0f);
    ImGui::Combo("Category filter", &categoryFilter_, categoryNames.data(),
        static_cast<int>(categoryNames.size()));
    std::vector<const core::InventoryStack*> sortedStacks;
    for (const auto& stack : character.inventory.stacks) {
        if (categoryFilter_ != 0) {
            const auto item = catalog.find(stack.itemId);
            if (item == catalog.end() || item->second.category != categories[
                static_cast<std::size_t>(categoryFilter_)]) continue;
        }
        sortedStacks.push_back(&stack);
    }
    if (!sortedStacks.empty()) {
        const char* sortModes[] = {"Name", "Category", "Quantity", "Value"};
        ImGui::SameLine();
        ImGui::SetNextItemWidth(180.0f);
        ImGui::Combo("Sort inventory", &inventorySort_, sortModes, IM_ARRAYSIZE(sortModes));
        std::sort(sortedStacks.begin(), sortedStacks.end(), [this, &catalog](const auto* a, const auto* b) {
            const auto itemA = catalog.find(a->itemId);
            const auto itemB = catalog.find(b->itemId);
            const std::string nameA = itemA == catalog.end() ? a->itemId : itemA->second.name;
            const std::string nameB = itemB == catalog.end() ? b->itemId : itemB->second.name;
            switch (inventorySort_) {
            case 1: return itemA == catalog.end() || itemB == catalog.end()
                ? nameA < nameB : itemA->second.category < itemB->second.category;
            case 2: return a->quantity > b->quantity;
            case 3: return itemA == catalog.end() || itemB == catalog.end()
                ? nameA < nameB : itemA->second.value > itemB->second.value;
            default: return nameA < nameB;
            }
        });
    }
    if (character.inventory.stacks.empty()) {
        ImGui::TextDisabled("The pack is empty.");
    } else if (ImGui::BeginTable("inventory-table", 6,
        ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Item");
        ImGui::TableSetupColumn("Category");
        ImGui::TableSetupColumn("Qty");
        ImGui::TableSetupColumn("Weight");
        ImGui::TableSetupColumn("Durability");
        ImGui::TableSetupColumn("Actions");
        ImGui::TableHeadersRow();
        for (const auto* stackPtr : sortedStacks) {
            const auto& stack = *stackPtr;
            const auto found = catalog.find(stack.itemId);
            if (found == catalog.end()) continue;
            const std::string identifier = stack.instanceId.empty() ? stack.itemId : stack.instanceId;
            ImGui::PushID(identifier.c_str());
            const auto* resolved = session.equipment().resolveItem(identifier, &character);
            const auto& item = resolved ? *resolved : found->second;
            const auto* crafted = stack.instanceId.empty()
                ? nullptr : session.craftedItem(stack.instanceId);
            std::string displayName = crafted ? crafted->name : item.name;
            const std::string materialName = session.materialDisplayName(stack.itemId);
            const bool materialUnknown = !materialName.empty() &&
                materialName.rfind("Unknown ", 0) == 0;
            if (!materialName.empty()) displayName = materialName;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(displayName.c_str());
            if ((crafted && crafted->unidentified) || materialUnknown) {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.82f, 0.65f, 0.29f, 1.0f), "(unknown)");
            }
            if (ImGui::IsItemHovered() && ImGui::BeginTooltip()) {
                ImGui::PushTextWrapPos(360.0f);
                if (materialUnknown)
                    ImGui::TextDisabled("You lack the knowledge to identify this material.");
                else
                    ImGui::TextUnformatted(item.description.c_str());
                if (!item.attributeRequirements.empty()) {
                    ImGui::Separator();
                    for (const auto& [attributeId, value] : item.attributeRequirements)
                        ImGui::Text("%s requires %.1f", attributeId.c_str(), value);
                }
                if (item.magical) ImGui::TextDisabled("Magical item: all requirements must be met.");
                ImGui::TextDisabled("Value: %s",
                    terra::core::formatCurrency({item.value, item.currency}).c_str());
                if (!item.toolCategory.empty()) {
                    ImGui::TextDisabled("Tool: %s | power %.2f | wear %d/hour",
                        item.toolCategory.c_str(), item.toolPower, item.toolWearPerHour);
                }
                const auto evaluation = session.equipment().evaluate(character, item);
                if (evaluation.effectiveness != terra::systems::EquipmentEffectiveness::Full)
                    ImGui::TextColored(ImVec4(1.0f, 0.70f, 0.35f, 1.0f), "%s",
                        evaluation.reason.c_str());
                if (item.category == "weapon") {
                    ImGui::Text("Effective weapon: %.2f physical / %.2f soul",
                        session.equipment().effectiveWeaponPhysical(character, item),
                        session.equipment().effectiveWeaponSoul(character, item));
                }
                if (!item.attachedSkillId.empty()) {
                    const auto* technique = data.technique(item.attachedSkillId);
                    ImGui::TextDisabled("Attached skill: %s",
                        technique ? technique->name.c_str() : item.attachedSkillId.c_str());
                }
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
            ImGui::TableNextColumn(); ImGui::TextUnformatted(item.category.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d", stack.quantity);
            ImGui::TableNextColumn(); ImGui::Text("%.2f", item.weight * stack.quantity);
            ImGui::TableNextColumn();
            if (item.category == "weapon" || item.category == "armor" || item.category == "tool")
                ImGui::Text("%d / %d", stack.durability, item.maximumDurability);
            else
                ImGui::TextDisabled("—");
            ImGui::TableNextColumn();
            if (!item.grantedSkillId.empty()) {
                ImGui::BeginDisabled(item.grantedSkillId.empty());
                if (ImGui::Button(("Study##" + stack.itemId).c_str()))
                    toRemove = "study:" + stack.itemId;
                ImGui::EndDisabled();
                ImGui::SameLine();
            }
            if (!item.grantedMethodId.empty()) {
                if (ImGui::Button(("Learn method##" + stack.itemId).c_str()))
                    toRemove = "method:" + stack.itemId;
                ImGui::SameLine();
            }
            if (!stack.customTechniqueId.empty()) {
                if (ImGui::Button(("Study##" + identifier).c_str()))
                    toRemove = "customstudy:" + stack.instanceId;
                ImGui::SameLine();
            }
            if (crafted) {
                if (ImGui::SmallButton(("Rename##" + identifier).c_str())) {
                    renameInstance_ = identifier;
                    std::snprintf(renameBuffer_, sizeof(renameBuffer_), "%s", crafted->name.c_str());
                }
                ImGui::SameLine();
            }
            const auto itemSlots = session.equipment().slotsFor(item);
            bool isEquipped = false;
            for (const auto& [slot, equippedId] : character.inventory.equipmentSlots) {
                (void)slot;
                if (equippedId == identifier) { isEquipped = true; break; }
            }
            if (!itemSlots.empty()) {
                const std::string slot = itemSlots.front();
                const auto occupant = character.inventory.equipmentSlots.find(slot);
                const bool slotOccupied = occupant != character.inventory.equipmentSlots.end() &&
                    occupant->second != identifier;
                const bool broken = stack.durability <= 0;
                if (isEquipped) {
                    if (ImGui::Button(("Unequip##" + identifier).c_str())) {
                        std::string equipError;
                        if (!session.equipment().unequip(character, slot, equipError))
                            session.setStatus(equipError);
                        else
                            session.setStatus(item.name + " unequipped.");
                    }
                } else {
                    ImGui::BeginDisabled(broken);
                    const std::string label = (slotOccupied ? "Swap##" : "Equip##") + identifier;
                    if (ImGui::Button(label.c_str())) {
                        std::string equipError;
                        std::string previous;
                        if (slotOccupied) {
                            previous = occupant->second;
                            session.equipment().unequip(character, slot, equipError);
                        }
                        if (!session.equipment().equip(character, slot, identifier, equipError)) {
                            if (!previous.empty()) {
                                std::string restoreError;
                                session.equipment().equip(character, slot, previous, restoreError);
                            }
                            session.setStatus(equipError);
                        } else {
                            session.setStatus(item.name + " equipped in " + slot + ".");
                        }
                    }
                    ImGui::EndDisabled();
                }
                ImGui::SameLine();
                if (stack.durability < item.maximumDurability) {
                    const int cost = session.equipment().repairCost(character, identifier);
                    const std::string repairLabel = "Repair (" + terra::core::formatCurrency(
                        {cost, item.currency}) + ")##" + identifier;
                    if (ImGui::Button(repairLabel.c_str())) {
                        std::string repairMessage;
                        session.equipment().repair(character, identifier, repairMessage);
                        session.setStatus(repairMessage);
                    }
                    ImGui::SameLine();
                }
            }
            if (ImGui::Button(("Drop##" + identifier).c_str()))
                toRemove = "drop:" + identifier;
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    endScrollableContent();
    beginScrollableContent("inventory-details");

    if (!renameInstance_.empty()) {
        ImGui::Separator();
        ImGui::Text("Rename crafted item");
        ImGui::SetNextItemWidth(320.0f);
        ImGui::InputText("##rename-item", renameBuffer_, sizeof(renameBuffer_));
        ImGui::SameLine();
        if (ImGui::Button("Save name")) {
            core::Command command;
            command.type = core::CommandType::RenameItem;
            command.targetId = renameInstance_;
            command.customName = renameBuffer_;
            const auto result = session.execute(command);
            session.setStatus(result.message);
            if (result.success) renameInstance_.clear();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel")) renameInstance_.clear();
    }

    if (ImGui::CollapsingHeader("Crafting appraisal", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool anyUnknown = false;
        for (const auto& crafted : session.state().crafting.craftedItems) {
            if (!crafted.unidentified) continue;
            const bool owned = std::any_of(character.inventory.stacks.begin(),
                character.inventory.stacks.end(), [&crafted](const auto& stack) {
                    return stack.instanceId == crafted.instanceId;
                });
            if (!owned) continue;
            anyUnknown = true;
            ImGui::PushID(crafted.instanceId.c_str());
            ImGui::Text("%s — fee %d spirit stones", crafted.name.c_str(),
                session.appraisalFee(crafted));
            const std::string domain = session.craftingDomainForItem(crafted);
            bool offered = false;
            for (const auto& npc : session.state().world.npcs) {
                if (!npc.alive || npc.settlementId != session.state().currentTownId) continue;
                if (npc.currentLocationId != npc.workplaceId) continue;
                if (std::find(npc.craftingDomains.begin(), npc.craftingDomains.end(), domain) ==
                    npc.craftingDomains.end()) continue;
                offered = true;
                const std::string label = "Appraise at " + npc.character.name +
                    " (" + npc.occupation + ")##" + npc.persistentId;
                if (ImGui::SmallButton(label.c_str())) {
                    core::Command command;
                    command.type = core::CommandType::AppraiseItem;
                    command.targetId = crafted.instanceId;
                    command.actorId = npc.persistentId;
                    const auto result = session.execute(command);
                    session.setStatus(result.message);
                }
                ImGui::SameLine();
            }
            if (offered) ImGui::NewLine();
            else
                ImGui::TextDisabled("No %s crafter is at their workshop in this town.",
                    domain.c_str());
            ImGui::PopID();
        }
        if (!anyUnknown)
            ImGui::TextDisabled("No unidentified crafted items need appraisal.");
    }

    if (!toRemove.empty()) {
        std::string message;
        if (toRemove.rfind("study:", 0) == 0) {
            core::Command command;
            command.type = core::CommandType::StudyManual;
            command.targetId = toRemove.substr(6);
            const auto result = session.execute(command);
            message = result.message;
        } else if (toRemove.rfind("customstudy:", 0) == 0) {
            core::Command command;
            command.type = core::CommandType::StudyManual;
            command.targetId = toRemove.substr(12);
            const auto result = session.execute(command);
            message = result.message;
        } else if (toRemove.rfind("method:", 0) == 0) {
            const std::string itemId = toRemove.substr(7);
            const auto itemIt = session.items().items().find(itemId);
            core::Command command;
            command.type = core::CommandType::LearnMethod;
            command.targetId = itemIt == session.items().items().end()
                ? std::string{} : itemIt->second.grantedMethodId;
            command.actorId = itemId;
            const auto result = session.execute(command);
            message = result.message;
        } else if (toRemove.rfind("drop:", 0) == 0) {
            core::Command command;
            command.type = core::CommandType::RemoveItem;
            command.targetId = toRemove.substr(5);
            command.amount = 1.0;
            const auto result = session.execute(command);
            message = result.message;
        }
        session.setStatus(message);
    }
    if (!session.status().empty()) {
        ImGui::Separator();
        ImGui::TextWrapped("%s", session.status().c_str());
    }

    ImGui::Separator();
    if (ImGui::CollapsingHeader("Rune socketing", ImGuiTreeNodeFlags_DefaultOpen)) {
        const auto equipped = character.inventory.equipmentSlots.find("main_hand");
        if (equipped == character.inventory.equipmentSlots.end()) {
            ImGui::TextDisabled("Equip a weapon with rune sockets first.");
        } else {
            const auto* weapon = session.equipment().resolveItem(equipped->second, &character);
            core::InventoryStack* weaponStack = nullptr;
            for (auto& stack : character.inventory.stacks)
                if (stack.instanceId == equipped->second ||
                    (stack.instanceId.empty() && stack.itemId == equipped->second)) {
                    weaponStack = &stack;
                    break;
                }
            if (!weapon || !weaponStack || weapon->runeSlots <= 0) {
                ImGui::TextDisabled("The equipped weapon has no rune sockets.");
            } else {
                ImGui::Text("%s — sockets %d / %d", weapon->name.c_str(),
                    static_cast<int>(weaponStack->runes.size()), weapon->runeSlots);
                for (int i = 0; i < static_cast<int>(weaponStack->runes.size()); ++i) {
                    const auto rune = catalog.find(weaponStack->runes[static_cast<std::size_t>(i)]);
                    ImGui::BulletText("%s", rune == catalog.end()
                        ? weaponStack->runes[static_cast<std::size_t>(i)].c_str()
                        : rune->second.name.c_str());
                    ImGui::SameLine();
                    ImGui::PushID(i);
                    if (ImGui::SmallButton("Remove")) {
                        std::string message;
                        session.equipment().unsocketRune(character, weapon->id, i, message);
                        session.setStatus(message);
                    }
                    ImGui::PopID();
                }
                std::vector<const core::ItemDefinition*> runes;
                for (const auto& stack : character.inventory.stacks) {
                    const auto item = catalog.find(stack.itemId);
                    if (item != catalog.end() && item->second.category == "rune")
                        runes.push_back(&item->second);
                }
                if (runes.empty()) {
                    ImGui::TextDisabled("No runes are carried.");
                } else if (static_cast<int>(weaponStack->runes.size()) < weapon->runeSlots) {
                    runeItemIndex_ = std::clamp(runeItemIndex_, 0,
                        static_cast<int>(runes.size()) - 1);
                    std::vector<const char*> names;
                    for (const auto* rune : runes) names.push_back(rune->name.c_str());
                    ImGui::SetNextItemWidth(240.0f);
                    ImGui::Combo("Rune", &runeItemIndex_, names.data(),
                        static_cast<int>(names.size()));
                    if (ImGui::Button("Socket rune")) {
                        std::string message;
                        session.equipment().socketRune(character, weapon->id,
                            runes[static_cast<std::size_t>(runeItemIndex_)]->id, message);
                        session.setStatus(message);
                    }
                }
            }
        }
    }
    if (ImGui::CollapsingHeader("Material codices", ImGuiTreeNodeFlags_DefaultOpen)) {
        bool anyCodex = false;
        for (const auto& [id, item] : catalog) {
            if (item.knowledgeListIds.empty()) continue;
            int owned = 0;
            for (const auto& stack : character.inventory.stacks)
                if (stack.itemId == id) owned += stack.quantity;
            if (owned <= 0) continue;
            anyCodex = true;
            ImGui::PushID(("codex-" + id).c_str());
            ImGui::Text("%s x%d", item.name.c_str(), owned);
            for (const auto& listId : item.knowledgeListIds) {
                const auto* list = session.data().crafting().knowledgeList(listId);
                ImGui::SameLine();
                const bool learned = std::find(
                    session.state().crafting.knowledge.learnedKnowledgeLists.begin(),
                    session.state().crafting.knowledge.learnedKnowledgeLists.end(),
                    listId) !=
                    session.state().crafting.knowledge.learnedKnowledgeLists.end();
                if (learned) {
                    ImGui::TextDisabled("[%s learned]", list ? list->name.c_str() : listId.c_str());
                } else if (ImGui::SmallButton(("Study " +
                        (list ? list->name : listId) + "##" + listId).c_str())) {
                    std::string message;
                    session.beginKnowledgeStudy(listId, "", "", message);
                    session.setStatus(message);
                }
            }
            ImGui::PopID();
        }
        if (!anyCodex) ImGui::TextDisabled("No material codices in the pack.");
        auto& activity = session.state().activity;
        if (activity.active && activity.kind == core::ActivityKind::MaterialStudy) {
            ImGui::Separator();
            ImGui::Text("Studying: %d / %d h", activity.completedHours, activity.totalHours);
            ImGui::BeginDisabled(activity.completedHours >= activity.totalHours);
            if (ImGui::Button("Study 8 h##inventory")) {
                core::Command command;
                command.type = core::CommandType::AdvanceActivity;
                command.amount = 8.0;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::SameLine();
            if (ImGui::Button("Complete study##inventory")) {
                core::Command command;
                command.type = core::CommandType::AdvanceActivity;
                command.amount = 0.0;
                const auto result = session.execute(command);
                session.setStatus(result.message);
            }
            ImGui::EndDisabled();
        }
    }
    if (ImGui::CollapsingHeader("Readable manuals in the world")) {
        for (const auto& [id, item] : catalog) {
            if (item.grantedSkillId.empty()) continue;
            const auto* technique = data.technique(item.grantedSkillId);
            ImGui::BulletText("%s — teaches %s", item.name.c_str(),
                technique ? technique->name.c_str() : item.grantedSkillId.c_str());
        }
    }
    endScrollableContent();
    ImGui::End();
}

} // namespace terra::ui
