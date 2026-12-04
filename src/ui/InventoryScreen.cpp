#include "InventoryScreen.h"

#include <imgui.h>

namespace terra::ui {

void InventoryScreen::draw(app::GameSession& session, app::AppScreen& screen) {
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    auto& character = session.character();
    const auto& catalog = session.items().items();
    const auto& data = session.data();

    ImGui::SetNextWindowSize(ImVec2(1000, 720), ImGuiCond_FirstUseEver);
    ImGui::Begin("Inventory");
    if (ImGui::Button("Character")) screen = app::AppScreen::CharacterSheet;
    ImGui::SameLine();
    if (ImGui::Button("Cultivation")) screen = app::AppScreen::Cultivation;
    ImGui::SameLine();
    if (ImGui::Button("Sparring")) screen = app::AppScreen::Sparring;
    ImGui::SameLine();
    if (ImGui::Button("World")) screen = app::AppScreen::World;
    ImGui::SameLine();
    if (ImGui::Button("Main Menu")) screen = app::AppScreen::MainMenu;
    ImGui::Separator();

    ImGui::Text("Carried weight %.1f / %.1f", character.inventory.carriedWeight,
        character.inventory.maximumWeight);
    ImGui::SameLine();
    ImGui::TextDisabled("| %d stack(s)", static_cast<int>(character.inventory.stacks.size()));
    ImGui::Separator();

    std::string toRemove;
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
        for (const auto& stack : character.inventory.stacks) {
            const auto found = catalog.find(stack.itemId);
            if (found == catalog.end()) continue;
            const auto& item = found->second;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            ImGui::TextUnformatted(item.name.c_str());
            if (ImGui::IsItemHovered() && ImGui::BeginTooltip()) {
                ImGui::PushTextWrapPos(360.0f);
                ImGui::TextUnformatted(item.description.c_str());
                if (!item.attributeRequirements.empty()) {
                    ImGui::Separator();
                    for (const auto& [attributeId, value] : item.attributeRequirements)
                        ImGui::Text("%s requires %.1f", attributeId.c_str(), value);
                }
                if (item.magical) ImGui::TextDisabled("Magical item: all requirements must be met.");
                ImGui::PopTextWrapPos();
                ImGui::EndTooltip();
            }
            ImGui::TableNextColumn(); ImGui::TextUnformatted(item.category.c_str());
            ImGui::TableNextColumn(); ImGui::Text("%d", stack.quantity);
            ImGui::TableNextColumn(); ImGui::Text("%.2f", item.weight * stack.quantity);
            ImGui::TableNextColumn();
            if (item.category == "weapon" || item.category == "armor")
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
            const auto itemSlots = session.equipment().slotsFor(item);
            bool isEquipped = false;
            for (const auto& [slot, equippedId] : character.inventory.equipmentSlots) {
                (void)slot;
                if (equippedId == item.id) { isEquipped = true; break; }
            }
            if (!itemSlots.empty()) {
                if (isEquipped) {
                    if (ImGui::Button(("Unequip##" + stack.itemId).c_str())) {
                        const auto slot = character.inventory.equipmentSlots.find(itemSlots.front());
                        if (slot != character.inventory.equipmentSlots.end()) {
                            std::string equipError;
                            if (!session.equipment().unequip(character, itemSlots.front(), equipError))
                                session.setStatus(equipError);
                            else
                                session.setStatus(item.name + " unequipped.");
                        }
                    }
                } else {
                    if (ImGui::Button(("Equip##" + stack.itemId).c_str())) {
                        std::string equipError;
                        if (session.equipment().equip(character, itemSlots.front(), item.id, equipError))
                            session.setStatus(item.name + " equipped in " + itemSlots.front() + ".");
                        else
                            session.setStatus(equipError);
                    }
                }
                ImGui::SameLine();
            }
            if (ImGui::Button(("Drop##" + stack.itemId).c_str()))
                toRemove = "drop:" + stack.itemId;
        }
        ImGui::EndTable();
    }

    if (!toRemove.empty()) {
        std::string message;
        if (toRemove.rfind("study:", 0) == 0) {
            core::Command command;
            command.type = core::CommandType::StudyManual;
            command.targetId = toRemove.substr(6);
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
    if (ImGui::CollapsingHeader("Equipment slots")) {
        if (character.inventory.equipmentSlots.empty()) ImGui::TextDisabled("Nothing equipped.");
        for (const auto& [slot, itemId] : character.inventory.equipmentSlots) {
            const auto item = catalog.find(itemId);
            int durability = 0;
            for (const auto& stack : character.inventory.stacks)
                if (stack.itemId == itemId) { durability = stack.durability; break; }
            ImGui::PushID(("equipped-" + slot).c_str());
            ImGui::Text("%s: %s (durability %d)", slot.c_str(),
                item == catalog.end() ? itemId.c_str() : item->second.name.c_str(), durability);
            ImGui::SameLine();
            if (ImGui::Button("Unequip")) {
                std::string equipError;
                if (session.equipment().unequip(character, slot, equipError))
                    session.setStatus("Unequipped " + itemId + ".");
                else
                    session.setStatus(equipError);
            }
            ImGui::PopID();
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
    ImGui::End();
}

} // namespace terra::ui
