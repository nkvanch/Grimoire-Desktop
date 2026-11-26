#include "core/ruleset/dnd5e/rules/PointBuy.h"

#include "core/mechanics/PointAllocation.h"

namespace grimoire {

namespace {

const std::vector<std::string> kAbilities = {"str", "dex", "con", "int", "wis", "cha"};

mechanics::AllocationPolicy policyOf(const PointBuyConfig& config) {
    mechanics::AllocationPolicy policy;
    policy.budget = config.budget;
    policy.minimum = config.minimum;
    policy.maximum = config.maximum;
    policy.costs = config.costs;
    return policy;
}

PointBuyConfig configOf(const mechanics::AllocationPolicy& policy) {
    PointBuyConfig config;
    config.budget = policy.budget;
    config.minimum = policy.minimum;
    config.maximum = policy.maximum;
    config.costs = policy.costs;
    return config;
}

// the book's table: what an unusable policy falls back to
const mechanics::AllocationPolicy& standardPolicy() {
    static const mechanics::AllocationPolicy standard = policyOf(PointBuyConfig{});
    return standard;
}

} // namespace

PointBuyConfig standardPointBuy() { return PointBuyConfig{}; }

PointBuyConfig normalizePointBuy(const PointBuyConfig& config) { return configOf(mechanics::normalizeAllocation(policyOf(config), standardPolicy())); }

std::optional<PointBuyConfig> pointBuyFromJson(const OrderedJson& json) {
    const auto policy = mechanics::allocationPolicyFromJson(json, standardPolicy());
    if (!policy) return std::nullopt;
    return configOf(*policy);
}

PointBuyConfig pointBuyFromHouseRules(int budget, int minimum, int maximum) {
    PointBuyConfig raw;
    raw.budget = budget;
    raw.minimum = minimum;
    raw.maximum = maximum;
    return normalizePointBuy(raw);
}

std::optional<int> pointBuyCost(int score, const PointBuyConfig& config) { return mechanics::allocationCost(score, policyOf(config)); }

PointBuyResult validatePointBuy(const std::map<std::string, int>& scores, const PointBuyConfig& config) {
    const mechanics::AllocationResult checked = mechanics::validateAllocation(scores, policyOf(normalizePointBuy(config)));
    PointBuyResult result;
    result.valid = checked.valid;
    result.spent = checked.spent;
    result.remaining = checked.remaining;
    // the wording is the ruleset's
    if (checked.failure == mechanics::AllocationFailure::NotOnTable) {
        result.reason = "Every score must be an allowed cost-table value within range.";
    } else if (checked.failure == mechanics::AllocationFailure::OverBudget) {
        result.reason =
            "The point buy costs " + std::to_string(checked.spent) + " points and this table allows " + std::to_string(normalizePointBuy(config).budget) + ".";
    }
    return result;
}

std::map<std::string, int> adjustPointBuy(const std::map<std::string, int>& scores, const std::string& ability, int delta, const PointBuyConfig& config) {
    return mechanics::adjustAllocation(scores, ability, delta, policyOf(normalizePointBuy(config)));
}

std::map<std::string, int> minimumPointBuyScores(const PointBuyConfig& config) {
    return mechanics::lowestAllocation(kAbilities, policyOf(normalizePointBuy(config)));
}

} // namespace grimoire
