#include "InventoryScreen.h"

#include "ItemFilter.h"
#include "ItemListWidget.h"
#include "Theme.h"
#include "components/Panel.h"
#include "components/SplitPane.h"
#include "components/Widgets.h"
#include "theme/Assets.h"
#include "theme/Fonts.h"
#include "theme/Tokens.h"
#include "visuals/BiomeLook.h"
#include "systems/FireSystem.h"

#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <vector>

namespace terra::ui {

void InventoryScreen::draw(app::GameSession& session, app::AppScreen& screen,
                           const Assets* assets) {
    assets_ = assets;
    if (loadedGeneration_ != session.sessionGeneration()) {
        loadedGeneration_ = session.sessionGeneration();
        loadItemFilter(session.state(), "inventory", filter_);
        inventorySort_ = filter_.sort;
    }
    if (!session.hasCharacter()) {
        screen = app::AppScreen::MainMenu;
        return;
    }
    auto& character = session.character();
    session.recordEncounteredMaterials();
    const auto& catalog = session.items().items();
    const auto& data = session.data();

    beginMainScreen("Inventory");
    pageHeader("Inventory", "Equipment, pack, and item details");

    ImGui::TextColored(tokens::Gold500, "%d stack(s)", static_cast<int>(character.inventory.stacks.size()));
    ImGui::SameLine();
    ImGui::TextDisabled("| carried %.1f / %.1f | gold %d | spirit stones %d",
        character.inventory.carriedWeight, character.inventory.maximumWeight,
        character.goldCoins, character.spiritStones);
    ImGui::Separator();

    const float paneHeight = std::max(240.0f, ImGui::GetContentRegionAvail().y - 4.0f);
    std::string toRemove;

    if (ImGui::BeginTable("inventory-layout", 2, ImGuiTableFlags_SizingStretchProp)) {
        ImGui::TableSetupColumn("Equipment", ImGuiTableColumnFlags_WidthFixed, 282.0f * uiScale());
        ImGui::TableSetupColumn("Pack", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableNextRow();
        ImGui::TableNextColumn();

        // ---------------------------------------------------------------
        // Equipment doll
        // ---------------------------------------------------------------
        beginPanel("equipment-pane", "Equipment", ImVec2(0.0f, paneHeight), true);
        const char* slots[] = {"head", "body", "main_hand", "off_hand", "accessory", "trinket",
            "tool_farming", "tool_harvesting", "tool_mining", "tool_woodcutting", "tool_forging",
            "tool_fishing", "tool_light", "tool_butchery", "tool_climbing", "back"};
        for (const char* slot : slots) {
            if (std::string(slot) == "tool_farming") sectionHeader("Tools");
            if (std::string(slot) == "back") sectionHeader("Back");
            ImGui::PushID(slot);
            ImGui::TextDisabled("%s", slot);
            const auto equipped = character.inventory.equipmentSlots.find(slot);
            if (equipped == character.inventory.equipmentSlots.end()) {
                ImGui::SameLine();
                ImGui::TextDisabled("Empty");
                ImGui::PopID();
                continue;
            }
            const auto* item = session.equipment().resolveItem(equipped->second, &character);
            int durability = 0;
            for (const auto& stack : character.inventory.stacks) {
                if (stack.instanceId == equipped->second ||
                    (stack.instanceId.empty() && stack.itemId == equipped->second)) {
                    durability = stack.durability;
                    break;
                }
            }
            ImGui::SameLine();
            ImGui::Text("%s", item ? item->name.c_str() : equipped->second.c_str());
            ImGui::SameLine();
            ImGui::TextDisabled("%d / %d", durability, item ? item->maximumDurability : 0);
            if (ImGui::SmallButton("Unequip")) {
                std::string equipError;
                if (session.equipment().unequip(character, slot, equipError))
                    session.setStatus("Unequipped " + equipped->second + ".");
                else
                    session.setStatus(equipError);
            }
            if (item != nullptr && durability < item->maximumDurability) {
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
        endPanel();

        ImGui::TableNextColumn();

        // ---------------------------------------------------------------
        // Pack table + inspector
        // ---------------------------------------------------------------
        beginSplitPane(split_, paneHeight, 320.0f, 340.0f);

        beginSplitPaneFirst(split_, "inventory-items");
        filter_.sort = inventorySort_;
        drawItemFilterBar(filter_, catalog, "inv");
        drawPowerBandLegendButton("inv");
        inventorySort_ = filter_.sort;
        saveItemFilter(session.state(), "inventory", filter_);

        std::vector<const core::InventoryStack*> sortedStacks;
        for (const auto& stack : character.inventory.stacks) {
            const auto item = catalog.find(stack.itemId);
            if (item == catalog.end() ||
                !itemMatchesFilter(filter_, item->second,
                    session.itemPowerInfo(stack.itemId) ?
                        session.itemPowerInfo(stack.itemId)->powerBand : std::string{})) continue;
            sortedStacks.push_back(&stack);
        }
        std::sort(sortedStacks.begin(), sortedStacks.end(),
            [this, &catalog, &session](const core::InventoryStack* a, const core::InventoryStack* b) {
                const auto itemA = catalog.find(a->itemId);
                const auto itemB = catalog.find(b->itemId);
                const std::string nameA = itemA == catalog.end() ? a->itemId : itemA->second.name;
                const std::string nameB = itemB == catalog.end() ? b->itemId : itemB->second.name;
                int compare = 0;
                switch (filter_.sort) {
                case 1: compare = itemA == catalog.end() || itemB == catalog.end()
                    ? (nameA < nameB ? -1 : nameA > nameB ? 1 : 0)
                    : (itemA->second.category < itemB->second.category ? -1
                        : itemA->second.category > itemB->second.category ? 1 : 0); break;
                case 2: compare = itemA == catalog.end() || itemB == catalog.end()
                    ? (nameA < nameB ? -1 : nameA > nameB ? 1 : 0)
                    : (itemA->second.tier < itemB->second.tier ? -1
                        : itemA->second.tier > itemB->second.tier ? 1 : 0); break;
                case 3: compare = itemA == catalog.end() || itemB == catalog.end()
                    ? (nameA < nameB ? -1 : nameA > nameB ? 1 : 0)
                    : (itemA->second.value < itemB->second.value ? -1
                        : itemA->second.value > itemB->second.value ? 1 : 0); break;
                case 4: {
                    const double wa = session.itemDefinitionForStack(a->itemId, a->instanceId)
                        ? session.itemDefinitionForStack(a->itemId, a->instanceId)->weight : 0.0;
                    const double wb = session.itemDefinitionForStack(b->itemId, b->instanceId)
                        ? session.itemDefinitionForStack(b->itemId, b->instanceId)->weight : 0.0;
                    compare = wa < wb ? -1 : wa > wb ? 1 : 0;
                    break;
                }
                case 5: compare = a->quantity < b->quantity ? -1 : a->quantity > b->quantity ? 1 : 0; break;
                case 6: {
                    const double va = session.itemNormalizedValue(a->itemId, a->instanceId);
                    const double vb = session.itemNormalizedValue(b->itemId, b->instanceId);
                    compare = va < vb ? -1 : va > vb ? 1 : 0;
                    break;
                }
                case 7: {
                    const auto ia = session.powerInfoForStack(a->itemId, a->instanceId);
                    const auto ib = session.powerInfoForStack(b->itemId, b->instanceId);
                    const int ra = ia ? terra::systems::powerBandRank(ia->powerBand) : 1;
                    const int rb = ib ? terra::systems::powerBandRank(ib->powerBand) : 1;
                    compare = ra < rb ? -1 : ra > rb ? 1 : 0;
                    break;
                }
                default: compare = nameA < nameB ? -1 : nameA > nameB ? 1 : 0; break;
                }
                if (compare == 0) compare = a->itemId < b->itemId ? -1 : a->itemId > b->itemId ? 1 : 0;
                return filter_.ascending ? compare < 0 : compare > 0;
            });

        if (character.inventory.stacks.empty()) {
            emptyState("The pack is empty.");
        } else if (ImGui::BeginTable("inventory-table", 4,
                       ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_RowBg |
                           ImGuiTableFlags_SizingStretchProp)) {
            const auto displayNameFor = [&session, &catalog](const core::InventoryStack& stack) {
                const auto found = catalog.find(stack.itemId);
                if (found == catalog.end()) return stack.itemId;
                const auto* crafted = stack.instanceId.empty()
                    ? nullptr : session.craftedItem(stack.instanceId);
                std::string name = crafted ? crafted->name : found->second.name;
                const std::string materialName = session.materialDisplayName(stack.itemId);
                if (!materialName.empty()) name = materialName;
                return name;
            };
            std::unordered_map<std::string, int> nameCounts;
            for (const auto* stack : sortedStacks) ++nameCounts[displayNameFor(*stack)];
            std::unordered_map<std::string, int> identifierSeen;
            std::vector<std::string> rowKeys(sortedStacks.size());
            std::vector<std::string> rowNames(sortedStacks.size());
            std::vector<std::string> rowIdentifiers(sortedStacks.size());
            for (std::size_t index = 0; index < sortedStacks.size(); ++index) {
                const auto& stack = *sortedStacks[index];
                const std::string identifier = itemRowIdentifier(
                    itemRowKey(stack.itemId, stack.instanceId));
                rowIdentifiers[index] = identifier;
                const int occurrence = identifierSeen[identifier]++;
                rowKeys[index] = identifier + "#" + std::to_string(occurrence);
                rowNames[index] = displayNameFor(stack);
                if (nameCounts[rowNames[index]] > 1)
                    rowNames[index] += "  [" + identifier + "]";
            }
            ImGui::TableSetupColumn("Item");
            ImGui::TableSetupColumn("Qty", ImGuiTableColumnFlags_WidthFixed, 44.0f);
            ImGui::TableSetupColumn("Weight", ImGuiTableColumnFlags_WidthFixed, 62.0f);
            ImGui::TableSetupColumn("Durability", ImGuiTableColumnFlags_WidthFixed, 90.0f);
            ImGui::TableHeadersRow();
            ImGuiListClipper clipper;
            clipper.Begin(static_cast<int>(sortedStacks.size()));
            while (clipper.Step()) {
            for (int row = clipper.DisplayStart; row < clipper.DisplayEnd; ++row) {
                const auto* stackPtr = sortedStacks[static_cast<std::size_t>(row)];
                const auto& stack = *stackPtr;
                const auto found = catalog.find(stack.itemId);
                if (found == catalog.end()) continue;
                const std::string& identifier = rowIdentifiers[static_cast<std::size_t>(row)];
                const std::string& rowKey = rowKeys[static_cast<std::size_t>(row)];
                ImGui::PushID(rowKey.c_str());
                const auto* resolved = session.equipment().resolveItem(identifier, &character);
                const auto& item = resolved ? *resolved : found->second;
                const auto* crafted = stack.instanceId.empty()
                    ? nullptr : session.craftedItem(stack.instanceId);
                const std::string& displayName = rowNames[static_cast<std::size_t>(row)];
                const std::string materialName = session.materialDisplayName(stack.itemId);
                const bool materialUnknown = !materialName.empty() &&
                    materialName.rfind("Unknown ", 0) == 0;

                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                ItemListRowView rowView;
                rowView.itemId = stack.itemId;
                rowView.instanceId = stack.instanceId;
                rowView.key = rowKey;
                rowView.displayName = displayName;
                rowView.rarity = itemListRarity(session, item, stack.instanceId);
                rowView.category = item.category;
                rowView.description = item.description;
                rowView.quantity = stack.quantity;
                rowView.durability = stack.durability;
                rowView.maximumDurability = item.maximumDurability;
                rowView.value = item.value;
                rowView.weight = item.weight;
                rowView.unidentified = (crafted && crafted->unidentified) || materialUnknown;
                if (drawItemListIdentityCell(rowView, assets_, rowKey == selectedStackId_))
                    selectedStackId_ = rowKey;
                const bool rowHovered = ImGui::IsItemHovered();
                if ((crafted && crafted->unidentified) || materialUnknown) {
                    ImGui::SameLine();
                    ImGui::TextColored(tokens::Gold500, "(unknown)");
                }
                if (rowHovered && ImGui::BeginTooltip()) {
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
                    if (item.magical)
                        ImGui::TextDisabled("Magical item: all requirements must be met.");
                    ImGui::TextDisabled("Value: %s",
                        terra::core::formatCurrency({item.value, item.currency}).c_str());
                    const std::string powerSummary = stack.instanceId.empty()
                        ? session.itemPowerSummary(item.id)
                        : session.itemPowerSummaryForStack(item.id, stack.instanceId);
                    if (!powerSummary.empty())
                        ImGui::TextDisabled("Power band: %s", powerSummary.c_str());
                    if (!item.toolCategory.empty()) {
                        ImGui::TextDisabled("Tool: %s | power %.2f | wear %d/hour",
                            item.toolCategory.c_str(), item.toolPower, item.toolWearPerHour);
                    }
                    const auto evaluation = session.equipment().evaluate(character, item);
                    if (evaluation.effectiveness != terra::systems::EquipmentEffectiveness::Full)
                        ImGui::TextColored(tokens::Warning, "%s", evaluation.reason.c_str());
                    if (item.category == "weapon") {
                        ImGui::Text("Effective weapon: %.2f physical / %.2f soul",
                            session.equipment().effectiveWeaponPhysical(character, item),
                            session.equipment().effectiveWeaponSoul(character, item));
                    }
                    if (!item.equipmentSlots.empty()) {
                        for (const auto& slot : item.equipmentSlots) {
                            const auto equippedIt = character.inventory.equipmentSlots.find(slot);
                            if (equippedIt == character.inventory.equipmentSlots.end()) continue;
                            const auto* equippedStack =
                                character.inventory.stackFor(equippedIt->second);
                            if (equippedStack == nullptr || equippedStack->itemId == item.id)
                                continue;
                            const auto equippedDef =
                                session.items().items().find(equippedStack->itemId);
                            if (equippedDef == session.items().items().end()) continue;
                            const auto& old = equippedDef->second;
                            ImGui::Separator();
                            ImGui::TextDisabled("Equipped %s (%s)", old.name.c_str(),
                                slot.c_str());
                            if (item.category == "weapon" || old.category == "weapon")
                                ImGui::Text("Weapon: %+.2f physical, %+.2f soul",
                                    session.equipment().effectiveWeaponPhysical(character, item) -
                                        session.equipment().effectiveWeaponPhysical(character, old),
                                    session.equipment().effectiveWeaponSoul(character, item) -
                                        session.equipment().effectiveWeaponSoul(character, old));
                            ImGui::Text("Value %+d | Weight %+.2f",
                                item.value - old.value, item.weight - old.weight);
                            break;
                        }
                    }
                    if (!item.attachedSkillId.empty()) {
                        const auto* technique = data.technique(item.attachedSkillId);
                        ImGui::TextDisabled("Attached skill: %s",
                            technique ? technique->name.c_str() : item.attachedSkillId.c_str());
                    }
                    drawItemComparison(session, item, stack.instanceId);
                    ImGui::PopTextWrapPos();
                    ImGui::EndTooltip();
                }
                ImGui::TableNextColumn();
                ImGui::Text("%d", stack.quantity);
                ImGui::TableNextColumn();
                ImGui::Text("%.2f", item.weight * stack.quantity);
                ImGui::TableNextColumn();
                if (item.category == "weapon" || item.category == "armor" || item.category == "tool")
                    ImGui::Text("%d / %d", stack.durability, item.maximumDurability);
                else
                    ImGui::TextDisabled("-");
                ImGui::PopID();
            }
            }
            ImGui::EndTable();
        }
        endSplitPaneFirst();

        splitPaneDivider(split_, "##inventory-splitter");

        beginSplitPaneSecond(split_, "inventory-inspector");

        const core::InventoryStack* selected = nullptr;
        {
            std::unordered_map<std::string, int> identifierSeen;
            for (const auto& stack : character.inventory.stacks) {
                const std::string identifier = itemRowIdentifier(
                    itemRowKey(stack.itemId, stack.instanceId));
                const int occurrence = identifierSeen[identifier]++;
                const std::string rowKey = identifier + "#" + std::to_string(occurrence);
                if (rowKey == selectedStackId_) {
                    selected = &stack;
                    break;
                }
            }
        }
        const core::ItemDefinition* selectedItem = nullptr;
        const core::CraftedItemInstance* selectedCrafted = nullptr;
        std::string selectedName;
        std::string selectedIdentifier;
        bool selectedMaterialUnknown = false;
        if (selected != nullptr) {
            const auto found = catalog.find(selected->itemId);
            if (found != catalog.end()) {
                selectedIdentifier = itemRowIdentifier(
                    itemRowKey(selected->itemId, selected->instanceId));
                const auto* resolved =
                    session.equipment().resolveItem(selectedIdentifier, &character);
                selectedItem = resolved ? resolved : &found->second;
                selectedCrafted = selected->instanceId.empty()
                    ? nullptr : session.craftedItem(selected->instanceId);
                selectedName = selectedCrafted ? selectedCrafted->name : selectedItem->name;
                const std::string materialName = session.materialDisplayName(selected->itemId);
                selectedMaterialUnknown = !materialName.empty() &&
                    materialName.rfind("Unknown ", 0) == 0;
                if (!materialName.empty()) selectedName = materialName;
            }
        }

        if (selected == nullptr || selectedItem == nullptr) {
            emptyState("Select an item in the pack to inspect it.");
        } else {
            ImGui::PushID(selectedIdentifier.c_str());
            const std::string& rarityName = selectedCrafted
                ? selectedCrafted->rarity : selectedItem->rarity;
            const auto rc = rarityColor(rarityName.c_str());
            ImGui::PushFont(fonts::loaded().heading, ImGui::GetStyle().FontSizeBase * 1.30f);
            ImGui::TextColored(ImVec4(rc.r, rc.g, rc.b, 1.0f), "%s", selectedName.c_str());
            ImGui::PopFont();
            ImGui::SameLine();
            ImGui::TextDisabled("x%d", selected->quantity);
            ImGui::TextDisabled("%s | value %s", selectedItem->category.c_str(),
                terra::core::formatCurrency(
                    {selectedItem->value, selectedItem->currency}).c_str());
            const std::string selectedPower = session.itemPowerSummary(selected->itemId);
            if (!selectedPower.empty())
                ImGui::TextDisabled("Power band: %s", selectedPower.c_str());
            ImGui::TextDisabled("Item ID: %s", selected->itemId.c_str());
            if (!selected->instanceId.empty())
                ImGui::TextDisabled("Instance: %s", selected->instanceId.c_str());
            if ((selectedCrafted && selectedCrafted->unidentified) || selectedMaterialUnknown)
                ImGui::TextColored(tokens::Gold500,
                    "Unidentified - study a sample or pay for appraisal to identify it.");
            ImGui::Separator();

            if (ImGui::BeginTabBar("##inspector-tabs")) {
                if (ImGui::BeginTabItem("Item")) {
                    if (!selectedItem->description.empty())
                        ImGui::TextWrapped("%s", selectedItem->description.c_str());
                    if (selectedItem->hungerReduction > 0.0)
                        ImGui::TextDisabled("Food: hunger -%.0f", selectedItem->hungerReduction);
                    const auto rawFood = session.rawFoodProfile(selected->itemId);
                    if (rawFood.organic) {
                        ImGui::TextDisabled("Organic: edible raw; hunger -%.0f%s",
                            rawFood.hungerReduction,
                            rawFood.risk.empty() ? "" : (" | " + rawFood.risk).c_str());
                        if (rawFood.qiRecoveryPercent > 0.0)
                            ImGui::TextDisabled("Raw Qi recovery: up to %.1f%% of maximum Qi",
                                rawFood.qiRecoveryPercent);
                    }
                    if (selectedItem->meridianQualityGain > 0.0)
                        ImGui::TextDisabled("Meridian quality +%.3f", selectedItem->meridianQualityGain);
                    if (selectedItem->qiRecoveryPercent > 0.0)
                        ImGui::TextDisabled("Qi recovery: %.1f%% of maximum Qi",
                            selectedItem->qiRecoveryPercent);
                    if (!selectedItem->foodXp.empty()) {
                        std::string xpText;
                        for (const auto& [attributeId, amount] : selectedItem->foodXp) {
                            if (!xpText.empty()) xpText += ", ";
                            xpText += attributeId + " " + std::to_string(amount);
                        }
                        ImGui::TextDisabled("Nourishment XP: %s", xpText.c_str());
                    }
                    if (!selectedItem->fireResultItemId.empty()) {
                        const auto fireResult = catalog.find(selectedItem->fireResultItemId);
                        ImGui::TextDisabled("Fire: %d-%d min -> %s | overburn -> %s",
                            selectedItem->fireLowerMinutes, selectedItem->fireUpperMinutes,
                            fireResult == catalog.end()
                                ? selectedItem->fireResultItemId.c_str()
                                : fireResult->second.name.c_str(),
                            terra::systems::FireSystem::scrapItemId(*selectedItem).c_str());
                    }
                    if (!selectedItem->attributeRequirements.empty()) {
                        for (const auto& [attributeId, value] : selectedItem->attributeRequirements)
                            ImGui::TextDisabled("%s requires %.1f", attributeId.c_str(), value);
                    }
                    if (selectedItem->magical)
                        ImGui::TextDisabled("Magical item: all requirements must be met.");
                    if (!selectedItem->toolCategory.empty()) {
                        ImGui::TextDisabled("Tool: %s | power %.2f | wear %d/hour",
                            selectedItem->toolCategory.c_str(), selectedItem->toolPower,
                            selectedItem->toolWearPerHour);
                    }
                    const auto evaluation =
                        session.equipment().evaluate(character, *selectedItem);
                    if (evaluation.effectiveness !=
                        terra::systems::EquipmentEffectiveness::Full)
                        ImGui::TextColored(tokens::Warning, "%s", evaluation.reason.c_str());
                    if (selectedItem->category == "weapon") {
                        ImGui::Text("Effective weapon: %.2f physical / %.2f soul",
                            session.equipment().effectiveWeaponPhysical(character,
                                *selectedItem),
                            session.equipment().effectiveWeaponSoul(character,
                                *selectedItem));
                    }
                    if (!selectedItem->attachedSkillId.empty()) {
                        const auto* technique = data.technique(selectedItem->attachedSkillId);
                        ImGui::TextDisabled("Attached skill: %s",
                            technique ? technique->name.c_str()
                                      : selectedItem->attachedSkillId.c_str());
                    }
                    if (selectedItem->category == "weapon" ||
                        selectedItem->category == "armor" ||
                        selectedItem->category == "tool") {
                        statBar("Durability", selected->durability,
                            selectedItem->maximumDurability, nullptr, tokens::Jade500);
                    }

                    std::string equippedSlot;
                    for (const auto& [slot, equippedId] :
                        character.inventory.equipmentSlots) {
                        if (equippedId == selectedIdentifier) {
                            equippedSlot = slot;
                            break;
                        }
                    }
                    if (!equippedSlot.empty())
                        ImGui::TextDisabled("Equipped in %s", equippedSlot.c_str());

                    ImGui::Separator();
                    if (selectedItem->hungerReduction > 0.0 ||
                        selectedItem->meridianQualityGain > 0.0 || rawFood.organic) {
                        if (actionButton(selectedItem->hungerReduction > 0.0 || rawFood.organic
                                ? "Eat" : "Use", ActionVariant::Primary))
                            toRemove = "eat:" + selected->itemId;
                        ImGui::SameLine();
                    }
                    if (selectedItem->category == "pill" ||
                        !selectedItem->attributeGain.empty() ||
                        selectedItem->qiRestorePercent > 0.0 ||
                        selectedItem->bloodRestorePercent > 0.0 ||
                        selectedItem->baseMaximumQiGain > 0.0 ||
                        selectedItem->bodyTemperingGain > 0.0 ||
                        selectedItem->bloodTemperingGain > 0.0 ||
                        !selectedItem->toxinCures.empty() ||
                        selectedItem->cultivationBuffHours > 0.0) {
                        if (actionButton("Use pill", ActionVariant::Primary))
                            toRemove = "use:" + selected->itemId;
                        ImGui::SameLine();
                    }
                    if (!selectedItem->grantedSkillId.empty()) {
                        if (actionButton("Study manual", ActionVariant::Primary))
                            toRemove = "study:" + selected->itemId;
                        ImGui::SameLine();
                    }
                    if (!selectedItem->grantedMethodId.empty()) {
                        if (actionButton("Learn method", ActionVariant::Primary))
                            toRemove = "method:" + selected->itemId;
                        ImGui::SameLine();
                    }
                    if (!selected->customTechniqueId.empty()) {
                        if (actionButton("Study technique", ActionVariant::Primary))
                            toRemove = "customstudy:" + selected->instanceId;
                        ImGui::SameLine();
                    }
                    if (selectedCrafted != nullptr) {
                        if (actionButton("Rename")) {
                            renameInstance_ = selectedIdentifier;
                            std::snprintf(renameBuffer_, sizeof(renameBuffer_), "%s",
                                selectedCrafted->name.c_str());
                        }
                        ImGui::SameLine();
                    }

                    const auto itemSlots = session.equipment().slotsFor(*selectedItem);
                    if (!itemSlots.empty()) {
                        const std::string slot = itemSlots.front();
                        const auto occupant =
                            character.inventory.equipmentSlots.find(slot);
                        const bool slotOccupied = occupant !=
                                character.inventory.equipmentSlots.end() &&
                            occupant->second != selectedIdentifier;
                        const bool broken = selected->durability <= 0;
                        if (!equippedSlot.empty()) {
                            if (actionButton("Unequip")) {
                                std::string equipError;
                                if (!session.equipment().unequip(character, slot,
                                        equipError))
                                    session.setStatus(equipError);
                                else
                                    session.setStatus(selectedItem->name +
                                        " unequipped.");
                            }
                        } else {
                            if (actionButton(slotOccupied ? "Swap" : "Equip",
                                    ActionVariant::Secondary, ImVec2(0.0f, 0.0f),
                                    !broken,
                                    "Broken gear must be repaired before it can be equipped.")) {
                                std::string equipError;
                                std::string previous;
                                if (slotOccupied) {
                                    previous = occupant->second;
                                    session.equipment().unequip(character, slot,
                                        equipError);
                                }
                                if (!session.equipment().equip(character, slot,
                                        selectedIdentifier, equipError)) {
                                    if (!previous.empty()) {
                                        std::string restoreError;
                                        session.equipment().equip(character, slot,
                                            previous, restoreError);
                                    }
                                    session.setStatus(equipError);
                                } else {
                                    session.setStatus(selectedItem->name +
                                        " equipped in " + slot + ".");
                                }
                            }
                        }
                        ImGui::SameLine();
                        if (selected->durability < selectedItem->maximumDurability) {
                            const int cost = session.equipment().repairCost(character,
                                selectedIdentifier);
                            const std::string repairLabel = "Repair (" +
                                terra::core::formatCurrency({cost,
                                    selectedItem->currency}) + ")";
                            if (actionButton(repairLabel.c_str())) {
                                std::string repairMessage;
                                session.equipment().repair(character,
                                    selectedIdentifier, repairMessage);
                                session.setStatus(repairMessage);
                            }
                            if (!session.state().currentLocationId.empty()) {
                                ImGui::SameLine();
                                if (actionButton("Field repair")) {
                                    core::Command command;
                                    command.type = core::CommandType::FieldRepair;
                                    command.targetId = selectedIdentifier;
                                    session.setStatus(
                                        session.execute(command).message);
                                }
                            }
                        }
                    }
                    if (selected->quantity > 1 && selected->instanceId.empty()) {
                        ImGui::TextDisabled("Amount");
                        ImGui::SameLine();
                        amountInput("drop-amount", dropAmount_, selected->quantity, true, 130.0f);
                        ImGui::SameLine();
                    } else {
                        dropAmount_ = 1;
                    }
                    if (actionButton("Drop", ActionVariant::Danger))
                        toRemove = "drop:" + selectedIdentifier;
                    if (selected->quantity > 1 && selected->instanceId.empty()) {
                        if (actionButton("Drop all", ActionVariant::Danger)) {
                            dropAmount_ = selected->quantity;
                            toRemove = "drop:" + selectedIdentifier;
                        }
                    }

                    if (renameInstance_ == selectedIdentifier) {
                        ImGui::Separator();
                        ImGui::Text("Rename crafted item");
                        ImGui::SetNextItemWidth(280.0f);
                        ImGui::InputText("##rename-item", renameBuffer_,
                            sizeof(renameBuffer_));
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
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Appraisal")) {
                    bool anyUnknown = false;
                    for (const auto& crafted : session.state().crafting.craftedItems) {
                        if (!crafted.unidentified) continue;
                        const bool owned = std::any_of(
                            character.inventory.stacks.begin(),
                            character.inventory.stacks.end(),
                            [&crafted](const auto& stack) {
                                return stack.instanceId == crafted.instanceId;
                            });
                        if (!owned) continue;
                        anyUnknown = true;
                        ImGui::PushID(crafted.instanceId.c_str());
                        ImGui::Text("%s - fee %d spirit stones", crafted.name.c_str(),
                            session.appraisalFee(crafted));
                        const std::string domain =
                            session.craftingDomainForItem(crafted);
                        bool offered = false;
                        for (const auto& npc : session.state().world.npcs) {
                            if (!npc.alive ||
                                npc.settlementId != session.state().currentTownId) continue;
                            if (npc.currentLocationId != npc.workplaceId) continue;
                            if (std::find(npc.craftingDomains.begin(),
                                    npc.craftingDomains.end(), domain) ==
                                npc.craftingDomains.end()) continue;
                            offered = true;
                            const std::string label = "Appraise at " +
                                npc.character.name + " (" + npc.occupation + ")";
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
                            ImGui::TextDisabled(
                                "No %s crafter is at their workshop in this town.",
                                domain.c_str());
                        ImGui::PopID();
                    }
                    // Raw materials: expert appraisal fully identifies a sample.
                    {
                        std::vector<std::string> seenMaterials;
                        for (const auto& stack : character.inventory.stacks) {
                            if (stack.quantity <= 0) continue;
                            if (std::find(seenMaterials.begin(), seenMaterials.end(),
                                    stack.itemId) != seenMaterials.end())
                                continue;
                            seenMaterials.push_back(stack.itemId);
                            const auto* material =
                                session.data().crafting().material(stack.itemId);
                            if (!material) continue;
                            if (session.isMaterialFullyIdentified(material->id)) continue;
                            anyUnknown = true;
                            ImGui::PushID(("mat-appraise-" + material->id).c_str());
                            ImGui::Text("%s - fee %d spirit stones",
                                session.materialDisplayName(material->id).c_str(),
                                session.appraisalFeeForMaterial(material->id));
                            const std::string domain =
                                session.craftingDomainForMaterial(material->category);
                            bool offered = false;
                            for (const auto& npc : session.state().world.npcs) {
                                if (!npc.alive ||
                                    npc.settlementId != session.state().currentTownId) continue;
                                if (npc.currentLocationId != npc.workplaceId) continue;
                                if (std::find(npc.craftingDomains.begin(),
                                        npc.craftingDomains.end(), domain) ==
                                    npc.craftingDomains.end()) continue;
                                offered = true;
                                const std::string label = "Appraise at " +
                                    npc.character.name + " (" + npc.occupation + ")";
                                if (ImGui::SmallButton(label.c_str())) {
                                    core::Command command;
                                    command.type = core::CommandType::AppraiseItem;
                                    command.targetId = material->id;
                                    command.actorId = npc.persistentId;
                                    const auto result = session.execute(command);
                                    session.setStatus(result.message);
                                }
                                ImGui::SameLine();
                            }
                            if (offered) ImGui::NewLine();
                            else
                                ImGui::TextDisabled(
                                    "No %s crafter is at their workshop in this town.",
                                    domain.c_str());
                            ImGui::PopID();
                        }
                    }
                    if (!anyUnknown)
                        ImGui::TextDisabled("No unidentified items need appraisal.");
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Runes")) {
                    const auto equipped =
                        character.inventory.equipmentSlots.find("main_hand");
                    if (equipped == character.inventory.equipmentSlots.end()) {
                        emptyState("Equip a weapon with rune sockets first.");
                    } else {
                        const auto* weapon =
                            session.equipment().resolveItem(equipped->second,
                                &character);
                        core::InventoryStack* weaponStack = nullptr;
                        for (auto& stack : character.inventory.stacks) {
                            if (stack.instanceId == equipped->second ||
                                (stack.instanceId.empty() &&
                                 stack.itemId == equipped->second)) {
                                weaponStack = &stack;
                                break;
                            }
                        }
                        if (weapon == nullptr || weaponStack == nullptr ||
                            weapon->runeSlots <= 0) {
                            emptyState("The equipped weapon has no rune sockets.");
                        } else {
                            ImGui::Text("%s - sockets %d / %d", weapon->name.c_str(),
                                static_cast<int>(weaponStack->runes.size()),
                                weapon->runeSlots);
                            for (int i = 0;
                                 i < static_cast<int>(weaponStack->runes.size()); ++i) {
                                const auto rune = catalog.find(
                                    weaponStack->runes[static_cast<std::size_t>(i)]);
                                ImGui::BulletText("%s",
                                    rune == catalog.end()
                                        ? weaponStack->runes[
                                              static_cast<std::size_t>(i)].c_str()
                                        : rune->second.name.c_str());
                                ImGui::SameLine();
                                ImGui::PushID(i);
                                if (ImGui::SmallButton("Remove")) {
                                    std::string message;
                                    session.equipment().unsocketRune(character,
                                        weapon->id, i, message);
                                    session.setStatus(message);
                                }
                                ImGui::PopID();
                            }
                            std::vector<const core::ItemDefinition*> runes;
                            for (const auto& stack : character.inventory.stacks) {
                                const auto item = catalog.find(stack.itemId);
                                if (item != catalog.end() &&
                                    item->second.category == "rune")
                                    runes.push_back(&item->second);
                            }
                            if (runes.empty()) {
                                ImGui::TextDisabled("No runes are carried.");
                            } else if (static_cast<int>(weaponStack->runes.size()) <
                                weapon->runeSlots) {
                                runeItemIndex_ = std::clamp(runeItemIndex_, 0,
                                    static_cast<int>(runes.size()) - 1);
                                std::vector<const char*> names;
                                for (const auto* rune : runes)
                                    names.push_back(rune->name.c_str());
                                ImGui::SetNextItemWidth(240.0f);
                                ImGui::Combo("Rune", &runeItemIndex_, names.data(),
                                    static_cast<int>(names.size()));
                                if (ImGui::Button("Socket rune")) {
                                    std::string message;
                                    session.equipment().socketRune(character,
                                        weapon->id,
                                        runes[static_cast<std::size_t>(
                                            runeItemIndex_)]->id,
                                        message);
                                    session.setStatus(message);
                                }
                            }
                        }
                    }
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Codices")) {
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
                            const auto* list =
                                session.data().crafting().knowledgeList(listId);
                            ImGui::SameLine();
                            const bool learned = std::find(
                                session.state().crafting.knowledge
                                    .learnedKnowledgeLists.begin(),
                                session.state().crafting.knowledge
                                    .learnedKnowledgeLists.end(),
                                listId) !=
                                session.state().crafting.knowledge
                                    .learnedKnowledgeLists.end();
                            if (learned) {
                                ImGui::TextDisabled("[%s learned]",
                                    list ? list->name.c_str() : listId.c_str());
                            } else if (ImGui::SmallButton(("Study " +
                                    (list ? list->name : listId) + "##" + listId)
                                    .c_str())) {
                                std::string message;
                                session.beginKnowledgeStudy(listId, "", "", message);
                                session.setStatus(message);
                            }
                        }
                        ImGui::PopID();
                    }
                    if (!anyCodex) ImGui::TextDisabled("No material codices in the pack.");
                    auto& activity = session.state().activity;
                    if (activity.active &&
                        activity.kind == core::ActivityKind::MaterialStudy) {
                        ImGui::Separator();
                        ImGui::Text("Studying: %d / %d h", activity.completedHours,
                            activity.totalHours);
                        ImGui::BeginDisabled(activity.completedHours >=
                            activity.totalHours);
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
                        disabledTooltip("The study has no hours remaining.");
                    }
                    ImGui::EndTabItem();
                }

                if (ImGui::BeginTabItem("Manuals")) {
                    bool anyManual = false;
                    for (const auto& [id, item] : catalog) {
                        if (item.grantedSkillId.empty()) continue;
                        anyManual = true;
                        const auto* technique = data.technique(item.grantedSkillId);
                        ImGui::BulletText("%s - teaches %s", item.name.c_str(),
                            technique ? technique->name.c_str()
                                      : item.grantedSkillId.c_str());
                    }
                    if (!anyManual) emptyState("No readable manuals are defined.");
                    ImGui::EndTabItem();
                }
                ImGui::EndTabBar();
            }
            ImGui::PopID();
        }
        endSplitPaneSecond();
        ImGui::EndTable();
    }

    // Deferred inventory actions keep row/stack pointers valid while drawing.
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
        } else if (toRemove.rfind("use:", 0) == 0) {
            core::Command command;
            command.type = core::CommandType::UseConsumable;
            command.targetId = toRemove.substr(4);
            const auto result = session.execute(command);
            message = result.message;
        } else if (toRemove.rfind("eat:", 0) == 0) {
            core::Command command;
            command.type = core::CommandType::Eat;
            command.targetId = toRemove.substr(4);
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
            command.amount = static_cast<double>(std::max(1, dropAmount_));
            const auto result = session.execute(command);
            message = result.message;
            dropAmount_ = 1;
        }
        session.setStatus(message);
    }

    ImGui::End();
}

} // namespace terra::ui
