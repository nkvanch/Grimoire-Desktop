#pragma once

#include "core/io/CharacterDocument.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace grimoire::mechanics {

// Point allocation, a reusable mechanic (layer 2): a budget is spent on a set of named values, each value has a price from a cost table, and
// only values the table prices (and that lie between the lowest and highest allowed) can be bought. Nothing here knows what the values are
// or what a ruleset's table looks like; the ruleset passes its policy in, and a fallback policy for input that cannot be used.
struct AllocationPolicy {
    int budget = 0;
    int minimum = 0;
    int maximum = 0;
    std::map<int, int> costs;   // value -> price; a value with no price is not for sale
};

enum class AllocationFailure {
    None,
    NotOnTable,
    OverBudget,
};

struct [[nodiscard]] AllocationResult {
    bool valid = false;
    int spent = 0;
    int remaining = 0;
    AllocationFailure failure = AllocationFailure::None;   // why it is not valid
};

// Makes any policy usable: prices below zero are dropped, no usable price at all gives `fallback`, and the lowest and highest allowed are held
// inside the values the table prices. A range that ends up empty gives `fallback` as well.
AllocationPolicy normalizeAllocation(const AllocationPolicy& policy, const AllocationPolicy& fallback);

// A policy read from `{budget, minimum, maximum, costs: {"<value>": <price>, ...}}` (a saved rule's shape), made usable; empty when `json` is not
// an object. A missing budget is `fallback`'s, a missing minimum or maximum the lowest or highest priced value.
std::optional<AllocationPolicy> allocationPolicyFromJson(const OrderedJson& json, const AllocationPolicy& fallback);

std::optional<int> allocationCost(int value, const AllocationPolicy& policy);

// Every value on the table and inside the range, and the total within the budget. `policy` is used as given (normalize it first).
AllocationResult validateAllocation(const std::map<std::string, int>& values, const AllocationPolicy& policy);

// One step on one value; unchanged when the step leaves the range, has no price, or would spend more than the budget.
std::map<std::string, int> adjustAllocation(const std::map<std::string, int>& values, const std::string& key, int delta, const AllocationPolicy& policy);

// Where an allocation starts: every key at the lowest allowed value.
std::map<std::string, int> lowestAllocation(const std::vector<std::string>& keys, const AllocationPolicy& policy);

} // namespace grimoire::mechanics
