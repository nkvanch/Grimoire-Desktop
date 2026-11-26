#pragma once

#include "core/io/CharacterDocument.h"
#include "core/schema/Expression.h"

#include <map>
#include <set>
#include <string>

namespace grimoire {

// What a formula may name on a character: `level`, `class.<id>.level`, `proficiency_bonus`, the six scores (`str` ... `cha`) and their
// modifiers (`str_modifier` ...), and `points.<choice>.<entry>` for a point-budget choice.
//
// The scope is taken from the scores and the level as they stand before any formula-valued effect applies, so a formula never depends on
// another formula's result and no cycle can form.
struct FormulaInputs {
    int level = 1;
    std::map<std::string, int> abilityScores;   // "str" ... "cha"
    std::map<std::string, int> classLevels;     // class id -> level
    std::map<std::string, int> points;          // "<choice>.<entry>" -> steps bought
};

VariableLookup formulaScope(const FormulaInputs& inputs);
std::set<std::string> formulaVariableNames(const FormulaInputs& inputs);

// `effectiveScores` is the character's final ability scores as an object ({"str": 16, ...}); a missing score counts as 10.
FormulaInputs formulaInputsFrom(const OrderedJson& entity, const OrderedJson& effectiveScores);

// What is wrong with a formula as written, or nothing: the syntax, a name no character has, dice where only a number fits (`allowDice`
// false), a division by a constant zero. Empty text is not a mistake. `class.<id>.level` and `points.<choice>.<entry>` are accepted for any id.
// `allowPoints`: the bare name `points` (the steps bought on an entry of a point-budget choice) is allowed, as in an entry's own formulas.
std::string checkFormulaText(const std::string& text, bool allowDice, bool allowPoints = false);

// A dice text that is written as a formula ("(proficiency_bonus)d6", "1d8 + con_modifier"), worked out; nothing for plain dice ("2d6"), which
// are shown as they are, and nothing for a formula that cannot be computed.
std::optional<std::string> computedDiceText(const std::string& text, const FormulaInputs& inputs);

// Works a formula text out for a character. The error says what is wrong; nothing here rolls dice.
Result<FormulaValue> evaluateFormula(const std::string& text, const FormulaInputs& inputs);

} // namespace grimoire
