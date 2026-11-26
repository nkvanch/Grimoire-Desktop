#include "core/mechanics/Recharge.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <stdexcept>

namespace grimoire::mechanics {

namespace {} // namespace

bool recharge(OrderedJson& pool, const std::vector<std::string>& happened, const RechargePolicy& policy, Rng* rng, const char* ruleKey) {
    const std::string rule = textMember(pool, ruleKey);
    const size_t colon = rule.find(':');
    const std::string event = rule.substr(0, colon);
    if (std::find(happened.begin(), happened.end(), event) == happened.end()) return false;
    const int before = intMember(pool, "current");

    const auto kind = policy.details.find(event);
    if (colon == std::string::npos) {
        if (kind != policy.details.end() && kind->second == Detail::Roll) return false;   // an event that is rolled for has to say what must be rolled
        pool["current"] = pool["maximum"];
        return intMember(pool, "current") != before;
    }
    if (kind == policy.details.end()) return false;
    const std::string detail = rule.substr(colon + 1);

    if (kind->second == Detail::Amount) {
        int regained = 0;
        if (rng) {
            try {
                std::string dice = detail;
                dice.erase(0, dice.find_first_not_of(' '));
                regained = std::max(0, roll(parseDice(dice), *rng));
            } catch (const std::exception&) {
                regained = 0;
            }
        }
        pool["current"] = std::min(intMember(pool, "maximum"), before + regained);
        return intMember(pool, "current") != before;
    }

    // a roll: a pool that is full is not rolled for
    if (before >= intMember(pool, "maximum") || !rng) return false;
    const size_t dash = detail.find('-');
    int needs = 0;
    try {
        needs = std::max(1, std::min(policy.faces, std::stoi(dash != std::string::npos ? detail.substr(0, dash) : detail)));
    } catch (const std::exception&) {
        return false;
    }
    if (std::uniform_int_distribution<int>(1, policy.faces)(*rng) < needs) return false;
    pool["current"] = pool["maximum"];
    return true;
}

} // namespace grimoire::mechanics
