#include "core/mechanics/PointAllocation.h"

#include <algorithm>
#include <cmath>

namespace grimoire::mechanics {

AllocationPolicy normalizeAllocation(const AllocationPolicy& policy, const AllocationPolicy& fallback) {
    AllocationPolicy out;
    for (const auto& [value, cost] : policy.costs) {
        if (cost >= 0) out.costs[value] = cost;
    }
    if (out.costs.empty()) return fallback;
    out.budget = std::max(0, policy.budget);
    out.minimum = std::max(out.costs.begin()->first, policy.minimum);
    out.maximum = std::min(out.costs.rbegin()->first, policy.maximum);
    if (out.minimum > out.maximum) return fallback;
    return out;
}

std::optional<AllocationPolicy> allocationPolicyFromJson(const OrderedJson& json, const AllocationPolicy& fallback) {
    if (!json.is_object()) return std::nullopt;
    AllocationPolicy raw;
    const auto costs = json.find("costs");
    if (costs != json.end() && costs->is_object()) {
        for (const auto& [key, value] : costs->items()) {
            if (!value.is_number()) continue;
            try {
                std::size_t used = 0;
                const int at = std::stoi(key, &used);
                if (used == key.size()) raw.costs[at] = static_cast<int>(std::floor(value.get<double>()));
            } catch (const std::exception&) {
                // a key that is not a value is not a price
            }
        }
    }
    // normalizeAllocation drops negative prices, so the ends a missing minimum or maximum falls back to come from the prices that survive
    std::map<int, int> usable;
    for (const auto& [value, cost] : raw.costs) {
        if (cost >= 0) usable[value] = cost;
    }
    if (usable.empty()) return fallback;
    const auto number = [&](const char* key, int otherwise) {
        const auto it = json.find(key);
        return it != json.end() && it->is_number() ? static_cast<int>(std::floor(it->get<double>())) : otherwise;
    };
    raw.budget = number("budget", fallback.budget);
    raw.minimum = number("minimum", usable.begin()->first);
    raw.maximum = number("maximum", usable.rbegin()->first);
    return normalizeAllocation(raw, fallback);
}

std::optional<int> allocationCost(int value, const AllocationPolicy& policy) {
    const auto it = policy.costs.find(value);
    if (it == policy.costs.end()) return std::nullopt;
    return it->second;
}

AllocationResult validateAllocation(const std::map<std::string, int>& values, const AllocationPolicy& policy) {
    AllocationResult result;
    int spent = 0;
    for (const auto& [key, value] : values) {
        const auto cost = allocationCost(value, policy);
        if (value < policy.minimum || value > policy.maximum || !cost) {
            result.failure = AllocationFailure::NotOnTable;
            return result;
        }
        spent += *cost;
    }
    result.spent = spent;
    result.remaining = policy.budget - spent;
    result.valid = spent <= policy.budget;
    if (!result.valid) result.failure = AllocationFailure::OverBudget;
    return result;
}

std::map<std::string, int> adjustAllocation(const std::map<std::string, int>& values, const std::string& key, int delta, const AllocationPolicy& policy) {
    const auto at = values.find(key);
    if (at == values.end()) return values;
    const int next = at->second + delta;
    if (next < policy.minimum || next > policy.maximum || !allocationCost(next, policy)) return values;
    std::map<std::string, int> candidate = values;
    candidate[key] = next;
    return validateAllocation(candidate, policy).valid ? candidate : values;
}

std::map<std::string, int> lowestAllocation(const std::vector<std::string>& keys, const AllocationPolicy& policy) {
    std::map<std::string, int> out;
    for (const auto& key : keys) out[key] = policy.minimum;
    return out;
}

} // namespace grimoire::mechanics
