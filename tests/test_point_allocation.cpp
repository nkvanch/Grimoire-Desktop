// MIG-015: point allocation is a reusable mechanic (layer 2). These cases run it on an invented game, a ship's crew training ranks with a
// 10-point budget and a cost table that shares nothing with D&D's, so a build that kept D&D's numbers or words inside the mechanic fails here.
#include "core/mechanics/PointAllocation.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire::mechanics;

namespace {

AllocationPolicy crew() {
    AllocationPolicy p;
    p.budget = 10;
    p.minimum = 1;
    p.maximum = 4;
    p.costs = {{1, 0}, {2, 1}, {3, 3}, {4, 6}};
    return p;
}

AllocationPolicy fallback() {
    AllocationPolicy p;
    p.budget = 5;
    p.minimum = 0;
    p.maximum = 2;
    p.costs = {{0, 0}, {1, 1}, {2, 3}};
    return p;
}

using Ranks = std::map<std::string, int>;

} // namespace

TEST_CASE("a value costs what the table says, and a value the table does not price is not for sale", "[mechanics][allocation][mig015]") {
    CHECK(allocationCost(3, crew()) == 3);
    CHECK(allocationCost(1, crew()) == 0);
    CHECK_FALSE(allocationCost(5, crew()).has_value());
    CHECK_FALSE(allocationCost(0, crew()).has_value());
}

TEST_CASE("an allocation is valid when every value is priced and in range and the total fits the budget", "[mechanics][allocation][mig015]") {
    const AllocationResult ok = validateAllocation({{"navigation", 4}, {"gunnery", 3}, {"rigging", 1}}, crew());   // 6 + 3 + 0
    CHECK(ok.valid);
    CHECK(ok.spent == 9);
    CHECK(ok.remaining == 1);
    CHECK(ok.failure == AllocationFailure::None);

    const AllocationResult over = validateAllocation({{"navigation", 4}, {"gunnery", 4}}, crew());   // 12
    CHECK_FALSE(over.valid);
    CHECK(over.failure == AllocationFailure::OverBudget);
    CHECK(over.spent == 12);
    CHECK(over.remaining == -2);

    const AllocationResult off = validateAllocation({{"navigation", 5}}, crew());
    CHECK_FALSE(off.valid);
    CHECK(off.failure == AllocationFailure::NotOnTable);

    CHECK_FALSE(validateAllocation({{"navigation", 0}}, crew()).valid);   // below the range
}

TEST_CASE("a step is taken only when it stays on the table and inside the budget", "[mechanics][allocation][mig015]") {
    const Ranks start = {{"navigation", 1}, {"gunnery", 1}};
    const Ranks up = adjustAllocation(start, "navigation", +1, crew());
    CHECK(up.at("navigation") == 2);
    CHECK(adjustAllocation(start, "navigation", -1, crew()) == start);   // below the lowest
    CHECK(adjustAllocation(start, "unknown", +1, crew()) == start);      // not one of the values

    Ranks nearly = {{"navigation", 4}, {"gunnery", 2}};                   // 7 spent, 3 left
    CHECK(adjustAllocation(nearly, "gunnery", +1, crew()).at("gunnery") == 3);   // costs 2 more: fits
    nearly = {{"navigation", 4}, {"gunnery", 3}};                         // 9 spent
    CHECK(adjustAllocation(nearly, "gunnery", +1, crew()) == nearly);     // 4 would cost 6 in all: over
}

TEST_CASE("an allocation starts at the lowest value for every key it is given", "[mechanics][allocation][mig015]") {
    const Ranks low = lowestAllocation({"navigation", "gunnery", "rigging"}, crew());
    CHECK(low.size() == 3);
    for (const auto& [key, value] : low) CHECK(value == 1);
}

TEST_CASE("a policy is made usable, and an unusable one falls back to the policy the ruleset names", "[mechanics][allocation][mig015]") {
    AllocationPolicy messy = crew();
    messy.costs[9] = -4;   // a negative price is dropped
    messy.budget = -3;
    messy.minimum = -10;   // held inside the priced values
    messy.maximum = 99;
    const AllocationPolicy fixed = normalizeAllocation(messy, fallback());
    CHECK(fixed.costs.count(9) == 0);
    CHECK(fixed.budget == 0);
    CHECK(fixed.minimum == 1);
    CHECK(fixed.maximum == 4);

    AllocationPolicy empty;   // nothing priced
    CHECK(normalizeAllocation(empty, fallback()).budget == 5);
    AllocationPolicy backwards = crew();
    backwards.minimum = 4;
    backwards.maximum = 2;   // an empty range
    CHECK(normalizeAllocation(backwards, fallback()).budget == 5);
}

TEST_CASE("a policy is read from the shape a saved rule uses, with the ruleset's fallback for what is missing", "[mechanics][allocation][mig015]") {
    const auto policy = allocationPolicyFromJson(grimoire::OrderedJson::parse(R"({"budget": 8, "costs": {"1": 0, "2": 2, "3": 5, "x": 1}})"), fallback());
    REQUIRE(policy.has_value());
    CHECK(policy->budget == 8);
    CHECK(policy->minimum == 1);   // the lowest priced value
    CHECK(policy->maximum == 3);   // the highest
    CHECK(policy->costs.size() == 3);   // "x" is not a value
    CHECK_FALSE(allocationPolicyFromJson(grimoire::OrderedJson::parse("[1,2]"), fallback()).has_value());
    CHECK(allocationPolicyFromJson(grimoire::OrderedJson::parse(R"({"costs": {}})"), fallback())->budget == 5);   // no price at all: the fallback
}
