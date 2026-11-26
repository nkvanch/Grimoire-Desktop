#pragma once

#include "core/dice/Dice.h"
#include "core/io/CharacterDocument.h"

#include <map>
#include <string>
#include <vector>

namespace grimoire::mechanics {

// Recharge, a reusable mechanic (layer 2): how a pool of uses {current, maximum} comes back. A pool carries its rule as text, under a key of its own:
//   "<event>"           refills the pool when that event happens
//   "<event>:<detail>"  the same, with a detail the event gives a meaning to (see RechargePolicy): an amount that comes back, or a roll that must succeed
// Anything else, and a rule for an event that did not happen, leaves the pool as it is. Which events there are, which of them also count as others having
// happened (a long rest counts as the short rest in it), and how a detail reads is the ruleset's, and is the policy given to the call.
enum class Detail {
    Amount,   // "<event>:<dice>": what comes back, as dice ("dawn:2d4"), never past the maximum
    Roll,   // "<event>:<n>" or "<event>:<n>-<m>": a die is rolled, and a roll of <n> or more refills the pool; only a pool that is not full is rolled for,
    // and an event that is rolled for does nothing without its <n>
};

struct RechargePolicy {
    std::map<std::string, Detail> details;   // the events whose rule may carry a detail, and how it reads; an event not here takes none
    int faces = 6;   // the die a Roll rule is rolled on
};

// Applies the events that have happened to one pool. `rng` is for the rules that roll: with none, they do nothing. True when the pool was refilled or given
// something back. A rule that reads wrongly (dice that do not parse, a roll that is not a number) gives nothing and, for a roll, rolls nothing.
bool recharge(OrderedJson& pool, const std::vector<std::string>& happened, const RechargePolicy& policy, Rng* rng, const char* ruleKey = "recharge");

}   // namespace grimoire::mechanics
