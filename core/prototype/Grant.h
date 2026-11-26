#pragma once

#include "core/prototype/Ids.h"
#include "core/prototype/Resource.h"

#include <string>
#include <variant>

namespace grimoire {

// Content (a race, a class level) doesn't mutate an Entity directly — it
// produces Grants, which applyGrant() turns into an Entity -> Entity
// transformation. Phase 1 only needs the two grant kinds its proof-slice
// content actually uses; ProficiencyGrant/ContentGrant/ChoiceGrant/
// EffectGrant from the full design are added when content needs them.
struct FeatureGrant {
    FeatureId featureId;
    std::string sourceId; // e.g. "race:human", "class:fighter:1"
};

struct ResourceGrant {
    ResourceDefinition resource;
    std::string sourceId;
};

using Grant = std::variant<FeatureGrant, ResourceGrant>;

} // namespace grimoire
