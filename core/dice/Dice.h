#pragma once

#include <random>
#include <string>

namespace grimoire {

// A random source threaded explicitly through every roll, rather than a
// hidden global generator, so tests can seed it deterministically.
using Rng = std::mt19937;

// e.g. "2d6+3" -> {count: 2, sides: 6, flatBonus: 3}.
struct DiceExpr {
    int count;
    int sides;
    int flatBonus = 0;
};

constexpr int kMaxDice = 1000;       // the most dice one expression rolls
constexpr int kMaxDieSides = 1000;   // and the most sides a die has

// Parses expressions of the form "NdM", "NdM+K", or "NdM-K", with any spaces around the parts ("10d10 + 20") and d or D. Throws
// std::invalid_argument on malformed input, and on more dice or sides
// than the two limits above.
DiceExpr parseDice(const std::string& expression);

// Rolls `expr.count` dice of `expr.sides` sides, sums them, and adds
// `expr.flatBonus`.
int roll(const DiceExpr& expr, Rng& rng);

} // namespace grimoire
