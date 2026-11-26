#pragma once

#include "core/prototype/Ids.h"
#include <string>

namespace grimoire {

// Every expendable capacity (Second Wind uses, Rage, spell slots, item
// charges, ...) shares this shape. Recharge rules are out of scope for
// Phase 1 (no rest/combat subsystem yet), so only capacity is modeled.
struct ResourceDefinition {
    ResourceId id;
    std::string name;
    int capacity;
};

// The live, per-entity state of a resource.
struct ResourceState {
    ResourceId definitionId;
    int current;
    int maximum;
};

} // namespace grimoire
