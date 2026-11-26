#pragma once

#include "core/prototype/ContentHeader.h"
#include "core/prototype/Effect.h"
#include "core/prototype/Ids.h"
#include "core/prototype/Resource.h"

#include <string>
#include <vector>

namespace grimoire {

// The bridge between content and mechanics: a race trait, class feature, or
// feat all reduce to a bundle of passive effects, abilities it grants
// access to, and resources it introduces. `activeWhen` (conditional
// features) and `choices` from the full design are deferred — nothing in
// the proof slice needs them.
struct FeatureDefinition {
    ContentHeader header;
    std::vector<Effect> passiveEffects;
    std::vector<AbilityId> abilities;
    std::vector<ResourceDefinition> grantedResources;
};

// A feature as it exists on a specific Entity: which definition, and where
// it came from (for audit provenance — e.g. "race:human", "class:fighter:1").
struct FeatureInstance {
    FeatureId definitionId;
    std::string sourceId;
};

} // namespace grimoire
