#include "core/dice/Dice.h"

#include <cctype>
#include <stdexcept>

namespace grimoire {

DiceExpr parseDice(const std::string& typed) {
    // the spaces a person types around the parts are dropped; one inside a number ("1 0d10") is not taken for a smaller number
    std::string expression;
    for (size_t i = 0; i < typed.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(typed[i]);
        if (!std::isspace(c)) {
            expression += typed[i];
            continue;
        }
        size_t next = i;
        while (next < typed.size() && std::isspace(static_cast<unsigned char>(typed[next]))) ++next;
        if (!expression.empty() && next < typed.size() && std::isdigit(static_cast<unsigned char>(expression.back())) &&
            std::isdigit(static_cast<unsigned char>(typed[next]))) {
            throw std::invalid_argument("invalid dice expression: " + typed);
        }
        i = next - 1;
    }
    size_t pos = 0;
    auto readInt = [&](bool allowSign) -> long {
        size_t start = pos;
        if (allowSign && pos < expression.size() && (expression[pos] == '+' || expression[pos] == '-')) {
            ++pos;
        }
        size_t digitsStart = pos;
        while (pos < expression.size() && std::isdigit(static_cast<unsigned char>(expression[pos]))) {
            ++pos;
        }
        if (pos == digitsStart || pos - digitsStart > 6) {   // no digits, or more than any die, count or bonus has (and more than a long holds)
            throw std::invalid_argument("invalid dice expression: " + expression);
        }
        return std::stol(expression.substr(start, pos - start));
    };

    long count = readInt(false);
    if (pos >= expression.size() || (expression[pos] != 'd' && expression[pos] != 'D')) {
        throw std::invalid_argument("invalid dice expression: " + expression);
    }
    ++pos; // consume 'd'
    long sides = readInt(false);

    long flatBonus = 0;
    if (pos < expression.size()) {
        flatBonus = readInt(true);
    }
    if (pos != expression.size()) {
        throw std::invalid_argument("invalid dice expression: " + expression);
    }
    // The text can come from a record someone else wrote (a monster's damage, a pool's recharge). Rolling is a loop over the dice, so the count is held to
    // what a table rolls; the formula language holds the same limits (Expression.cpp).
    if (count <= 0 || sides <= 0 || count > kMaxDice || sides > kMaxDieSides) {
        throw std::invalid_argument("invalid dice expression: " + expression);
    }

    return DiceExpr{static_cast<int>(count), static_cast<int>(sides), static_cast<int>(flatBonus)};
}

int roll(const DiceExpr& expr, Rng& rng) {
    std::uniform_int_distribution<int> die(1, expr.sides);
    int total = expr.flatBonus;
    for (int i = 0; i < expr.count; ++i) {
        total += die(rng);
    }
    return total;
}

} // namespace grimoire
