#include "Economy.h"

#include "Character.h"

#include <algorithm>
#include <climits>

namespace terra::core {

int goldCoinCount(const Character& character) {
    long long total = 0;
    for (const auto& stack : character.inventory.stacks) {
        if (stack.itemId == GoldCoinItemId && stack.quantity > 0)
            total += stack.quantity;
    }
    return static_cast<int>(std::min<long long>(total, INT_MAX));
}

void syncGoldCoinsToInventory(Character& character) {
    character.goldCoins = std::clamp(character.goldCoins, 0, INT_MAX);
    auto& stacks = character.inventory.stacks;
    int remaining = character.goldCoins;
    bool placedFirst = false;
    for (auto it = stacks.begin(); it != stacks.end();) {
        if (it->itemId != GoldCoinItemId) {
            ++it;
            continue;
        }
        if (!placedFirst && remaining > 0) {
            const int quantity = std::min(remaining, GoldCoinStackLimit);
            it->quantity = quantity;
            it->durability = std::max(1, it->durability);
            it->instanceId.clear();
            remaining -= quantity;
            placedFirst = true;
            ++it;
        } else {
            it = stacks.erase(it);
        }
    }
    while (remaining > 0) {
        InventoryStack stack;
        stack.itemId = GoldCoinItemId;
        stack.quantity = std::min(remaining, GoldCoinStackLimit);
        stack.durability = 1;
        remaining -= stack.quantity;
        stacks.push_back(std::move(stack));
    }
}

void syncGoldCoinsFromInventory(Character& character) {
    character.goldCoins = goldCoinCount(character);
}

void setGoldCoins(Character& character, int amount) {
    character.goldCoins = std::max(0, amount);
    syncGoldCoinsToInventory(character);
}

int& purse(Character& character, Currency currency) {
    return currency == Currency::SpiritStones ? character.spiritStones : character.goldCoins;
}

const int& purse(const Character& character, Currency currency) {
    return currency == Currency::SpiritStones ? character.spiritStones : character.goldCoins;
}

bool pay(Character& character, CurrencyAmount amount) {
    if (amount.amount <= 0) return true;
    if (amount.currency == Currency::Gold) {
        if (character.goldCoins < amount.amount) return false;
        character.goldCoins -= amount.amount;
        syncGoldCoinsToInventory(character);
        return true;
    }
    int& balance = character.spiritStones;
    if (balance < amount.amount) return false;
    balance -= amount.amount;
    return true;
}

void credit(Character& character, CurrencyAmount amount) {
    if (amount.amount <= 0) return;
    if (amount.currency == Currency::Gold) {
        const long long next = static_cast<long long>(character.goldCoins) + amount.amount;
        character.goldCoins = static_cast<int>(std::min<long long>(next, INT_MAX));
        syncGoldCoinsToInventory(character);
        return;
    }
    const long long next = static_cast<long long>(character.spiritStones) + amount.amount;
    character.spiritStones = static_cast<int>(std::min<long long>(next, INT_MAX));
}

std::string formatCurrency(CurrencyAmount amount) {
    return std::to_string(amount.amount) + " " + currencyName(amount.currency);
}

std::string formatPrice(Price price) {
    return formatCurrency({price.amount, price.currency});
}

} // namespace terra::core
