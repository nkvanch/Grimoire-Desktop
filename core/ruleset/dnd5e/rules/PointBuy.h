#pragma once

#include "core/io/CharacterDocument.h"

#include <map>
#include <optional>
#include <string>

namespace grimoire {

// Point buy as a rule the table sets, ported from the phone app (src/engine/pointBuy.ts): a budget, the lowest and highest score that can
// be bought, and what each buyable score costs. The cost table is what makes a score buyable at all: a score with no cost is not offered.
struct PointBuyConfig {
    int budget = 27;
    int minimum = 8;
    int maximum = 15;
    std::map<int, int> costs = {{8, 0}, {9, 1}, {10, 2}, {11, 3}, {12, 4}, {13, 5}, {14, 7}, {15, 9}};
};

struct [[nodiscard]] PointBuyResult {
    bool valid = false;
    int spent = 0;
    int remaining = 0;
    std::string reason;   // why not valid
};

// The book's: 27 points, scores 8 to 15.
PointBuyConfig standardPointBuy();

// Makes any config usable, as the phone app does: costs below zero are dropped, no usable cost at all is the standard table, and the
// minimum and maximum are held inside the scores the table prices. A range that ends up empty is the standard table as well.
PointBuyConfig normalizePointBuy(const PointBuyConfig& config);

// The phone app's own shape, `{budget, minimum, maximum, costs: {"8": 0, ...}}` (a profile's `pointBuy`); empty when `json` is not an object.
std::optional<PointBuyConfig> pointBuyFromJson(const OrderedJson& json);

// The catalog's three settings (pointBuyPoints/Max/Min) over the standard cost table: they can narrow the range but not widen it, since
// the standard table has no price for a score outside 8 to 15.
PointBuyConfig pointBuyFromHouseRules(int budget, int minimum, int maximum);

std::optional<int> pointBuyCost(int score, const PointBuyConfig& config);

// Every score on the table and inside the range, and the total within the budget.
PointBuyResult validatePointBuy(const std::map<std::string, int>& scores, const PointBuyConfig& config);

// One step on one score; unchanged when the step leaves the range, has no cost, or would spend more than the budget.
std::map<std::string, int> adjustPointBuy(const std::map<std::string, int>& scores, const std::string& ability, int delta, const PointBuyConfig& config);

// Every ability at the lowest score: where a point buy starts.
std::map<std::string, int> minimumPointBuyScores(const PointBuyConfig& config);

} // namespace grimoire
