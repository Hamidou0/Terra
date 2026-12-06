#include "Economy.h"

#include "Character.h"

#include <algorithm>

namespace terra::core {

int& purse(Character& character, Currency currency) {
    return currency == Currency::SpiritStones ? character.spiritStones : character.goldCoins;
}

const int& purse(const Character& character, Currency currency) {
    return currency == Currency::SpiritStones ? character.spiritStones : character.goldCoins;
}

bool pay(Character& character, CurrencyAmount amount) {
    if (amount.amount <= 0) return true;
    int& balance = purse(character, amount.currency);
    if (balance < amount.amount) return false;
    balance -= amount.amount;
    return true;
}

void credit(Character& character, CurrencyAmount amount) {
    if (amount.amount <= 0) return;
    purse(character, amount.currency) += amount.amount;
}

std::string formatCurrency(CurrencyAmount amount) {
    return std::to_string(amount.amount) + " " + currencyName(amount.currency);
}

std::string formatPrice(Price price) {
    return formatCurrency({price.amount, price.currency});
}

} // namespace terra::core
