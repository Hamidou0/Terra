#pragma once

#include <string>

namespace terra::core {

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
std::string formatCurrency(CurrencyAmount amount);
std::string formatPrice(Price price);

} // namespace terra::core
