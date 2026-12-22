#pragma once

#include <string>

namespace terra::core {

// Gold is both a purse balance (used by every existing shop/payment path) and
// a real stackable inventory item. Both representations are kept in lockstep.
inline constexpr const char* GoldCoinItemId = "gold_coin";
inline constexpr int GoldCoinStackLimit = 1000000000;

struct Character;

enum class Currency {
    Gold,
    SpiritStones
};

struct CurrencyAmount {
    int amount{0};
    Currency currency{Currency::Gold};
};

struct Price {
    int amount{0};
    Currency currency{Currency::Gold};
};

inline const char* currencyId(Currency currency) {
    return currency == Currency::SpiritStones ? "spirit_stones" : "gold";
}

inline const char* currencyName(Currency currency) {
    return currency == Currency::SpiritStones ? "spirit stones" : "gold";
}

inline Currency currencyFromId(const std::string& id) {
    return id == "spirit_stones" ? Currency::SpiritStones : Currency::Gold;
}

int& purse(Character& character, Currency currency);
const int& purse(const Character& character, Currency currency);
bool pay(Character& character, CurrencyAmount amount);
void credit(Character& character, CurrencyAmount amount);
// Gold item synchronization. The purse field stays authoritative for gameplay;
// these helpers materialize/refresh the `gold_coin` inventory stack after any
// gold change, and reconcile the cache after direct inventory edits.
int goldCoinCount(const Character& character);
void syncGoldCoinsToInventory(Character& character);
void syncGoldCoinsFromInventory(Character& character);
void setGoldCoins(Character& character, int amount);
std::string formatCurrency(CurrencyAmount amount);
std::string formatPrice(Price price);

} // namespace terra::core
