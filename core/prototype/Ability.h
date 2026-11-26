#pragma once

#include "core/prototype/ContentHeader.h"
#include "core/prototype/Ids.h"
#include "core/dice/Dice.h"

#include <optional>
#include <variant>
#include <vector>

namespace grimoire {

enum class ActionCost {
    Action,
    BonusAction,
    Reaction,
    Free,
};

struct ResourceCost {
    ResourceId resourceId;
    int amount;
};

// Heals `dice` worth of HP. The "+ fighter level" part of Second Wind's
// heal formula is intentionally NOT modeled here as a generic "flat bonus
// source" — useAbility() hardcodes it for this one ability. Generalizing
// that before a second ability needs a different flat-bonus source would be
// exactly the kind of premature abstraction the design notes warn against.
struct HealEffect {
    DiceExpr dice;
};

using AbilityEffect = std::variant<HealEffect>;

// Unifies weapon attacks, spells, and class/racial abilities into one
// shape. Phase 1 only exercises the Second Wind case (a resource-gated
// self-heal), so target/resolution fields from the full design
// (ARCHITECTURE.md) are omitted until an ability needs them.
struct AbilityDefinition {
    ContentHeader header;
    ActionCost cost;
    std::optional<ResourceCost> resourceCost;
    std::vector<AbilityEffect> effects;
};

} // namespace grimoire
