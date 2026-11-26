#pragma once
// Monster recharge (phone features, Task 5; the phone's engine/combat.ts parseRechargeThreshold, resolveFeatureRechargeTag, rollRecharge and
// findRechargeableFeatures): the "Recharge 5-6" a stat block prints on an ability, read strictly, and the d6 that restores it.
#include "core/dice/Dice.h"
#include "core/io/CharacterDocument.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// "Recharge N" or "Recharge N-6" (a hyphen or an en dash, spaces allowed around it), whole text, any case, N from 2 to 6; anything else is not a recharge.
std::optional<int> rechargeThreshold(const std::string& tag);

// The tag a feature carries: a "(Recharge N[-6])" at the end of its name, else a "Recharge N[-6]." that opens its description; "" for neither. Not found
// in the middle of prose, and "Recharges after a rest" is not one. The tag is returned as printed ("Recharge 5-6").
std::string rechargeTagOf(const std::string& name, const std::string& description);

struct RechargeAbility {
    std::string name;       // the feature's name, as printed: the mark that it is spent is kept under it
    std::string tag;        // "Recharge 5-6"
    int threshold = 0;      // 2 to 6
};
// the rechargeable abilities of a monster record, in the order of its features
std::vector<RechargeAbility> rechargeAbilitiesOf(const OrderedJson& monster);

struct RechargeRoll {
    int roll = 0;           // the d6
    bool recharged = false; // at or above the threshold
};
RechargeRoll rollRecharge(int threshold, Rng& rng);

} // namespace grimoire
