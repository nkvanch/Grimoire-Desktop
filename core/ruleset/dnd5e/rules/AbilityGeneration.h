#pragma once

#include "core/dice/Dice.h"

#include <map>
#include <string>
#include <vector>

namespace grimoire {

// Rolling ability scores (CRE-09): the usual way, four six-sided dice with the lowest dropped, for each of six scores. The roll is core's; the player then
// gives each result to an ability, and the Builder asks `rolledScoresMatch` whether what stands is still the rolled set.

// One score: roll four six-sided dice and keep the three highest. The generator is the caller's, so that a roll can be reproduced.
int rollAbilityScore(Rng& rng);

// Six scores, each rolled in turn, in the order rolled.
std::vector<int> rollAbilityScoreSet(Rng& rng);

// Whether `scores` (the six abilities, by key) are exactly the rolled values, each used once, in any order. False for a set of anything but six
// results (nothing rolled yet, or a short set) and for any ability that is missing or any value that was not rolled.
bool rolledScoresMatch(const std::map<std::string, int>& scores, const std::vector<int>& rolled);

} // namespace grimoire
