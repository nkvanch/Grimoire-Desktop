#pragma once

#include "core/schema/Result.h"

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// A small arithmetic language for values a ruleset computes: `8 + con_modifier`, `2d6 + focus`, `max(1, proficiency_bonus)`,
// `class.level * 2`. Numbers, + - * /, parentheses, unary minus, named variables (letters, digits, underscores, dots), dice
// terms (`2d6`, `d8`, and `(level)d6` where the count is a parenthesised formula) and the functions min, max, floor, ceil.
//
// A formula is validated when it is saved (check: syntax, unknown variables, dice where none are allowed, wrong argument counts,
// an unknown function, a division by a constant zero) and worked out against a character's values when it is read (evaluate).
// Nothing here rolls dice.
struct ExprNode;

// What a formula comes to once its variables have values: a number, plus any dice it adds or subtracts. The app never rolls them;
// text() gives what the sheet shows (`2d6+3`) and the table rolls.
struct DiceTerm {
    int count = 0;
    int sides = 0;
    int sign = 1;   // +1 or -1
};
struct FormulaValue {
    double flat = 0;
    std::vector<DiceTerm> dice;   // like terms are merged: 2d6 + 1d6 is 3d6

    bool isPlainNumber() const { return dice.empty(); }
    std::string text() const;
};
// The value of a variable by name, or nothing when the name is not known.
using VariableLookup = std::function<std::optional<double>(const std::string&)>;

class Expression {
public:
    static constexpr size_t kMaxLength = 500;
    static constexpr int kMaxDepth = 64;

    static Result<Expression> parse(const std::string& text);

    // The same expression written the one standard way; parsing it again gives the same text.
    std::string canonical() const;
    std::set<std::string> variables() const;
    bool hasDice() const;

    // Checks that need no values. `knownVariables` null = any name is allowed.
    ValidationReport check(const std::set<std::string>* knownVariables, bool allowDice) const;

    // Works the expression out. Dice can only be added or subtracted (2d6 + 3, (level)d6); a product, a quotient or a function of dice, an
    // unknown variable, a division by zero and a result that is not a finite number are errors that name the problem.
    Result<FormulaValue> evaluate(const VariableLookup& variables) const;

private:
    std::shared_ptr<const ExprNode> root_;
};

} // namespace grimoire
