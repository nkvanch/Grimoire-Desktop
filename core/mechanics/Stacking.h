#pragma once

#include <optional>
#include <string>
#include <vector>

namespace grimoire::mechanics {

// Stacking, a reusable mechanic (layer 2): how several modifiers to one value combine into it. A modifier says what it does (`operation`) and by how much; this
// mechanic knows four operations, and a ruleset names which values stack how (what "armor class" or "temporary hit points" is, and which rule it uses):
//   set       the value is this; of several, the highest
//   add       added to the value
//   multiply  the value (with what was added) is multiplied; several multiply together
//   scale     the result is multiplied and rounded down; several multiply together
// and two more rules for values that do not stack that way: the highest of the modifiers, and one modifier per source (the best of each).
struct Modifier {
    std::string operation;
    std::optional<double> value;   // a modifier without a value does nothing
    std::string source;   // who gives it (the same-source rule groups by this)
    int appliedAt = 0;   // when (the later one wins a tie)
    bool atLeast = false;   // a "set" that is a floor: the value is raised to it, not set to it
};

// set (the highest) and add (summed), then multiply: (set + adds) * product.
double combine(const std::vector<Modifier>& modifiers);

// The product of the "scale" modifiers (1 when there are none), and a value taken by it: rounded down, and untouched by a factor of 1.
double scaleFactor(const std::vector<Modifier>& modifiers);
double scaled(double value, double factor);

// A whole stat: `base` with the modifiers on it. "set" replaces the base (the highest of them), the others are added to it, the result is scaled, and a floor
// (an "atLeast" set) raises what is left to it, never lowers it.
// `setIsFinal` is the game's policy for what a "set" means: when it is true, a set IS the stat: the highest set is the value and what is added or multiplied beside it
// is not (a score a belt sets to 21 is 21, whatever else gives it a bonus). The scale and the floors still apply, being about the finished stat. With no set, nothing differs.
double stat(double base, const std::vector<Modifier>& modifiers, bool setIsFinal = false);

// The highest value among the modifiers, and nothing (0) when there are none: what does not add up, as temporary points do not.
double highest(const std::vector<Modifier>& modifiers);

// One modifier per source: the best of each source's (the greatest set or add; the later when equal), and those added up: what the same source cannot give twice.
double bestPerSource(const std::vector<Modifier>& modifiers);

// Two kinds of modifier that cancel each other: +1 when only `positive` operations are present, -1 when only `negative`, and 0 when both or neither are.
int leaning(const std::vector<Modifier>& modifiers, const std::string& positive, const std::string& negative);

}   // namespace grimoire::mechanics
