#pragma once

#include "core/prototype/Ability.h"
#include "core/prototype/Feature.h"
#include "core/prototype/Ids.h"

#include <unordered_map>

namespace grimoire {

// Minimal Definition/Instance lookup: a FeatureInstance/AbilityId on an
// Entity is just a reference; this is where the actual definition lives.
// The full design's RulesetRegistry + pack-loading machinery is deferred
// until there's enough content volume to justify it — Phase 1 has four
// hand-authored content pieces (ProofSliceContent.cpp), not thousands.
class ContentRegistry {
public:
    void addFeature(const FeatureId& id, FeatureDefinition definition);
    void addAbility(const AbilityId& id, AbilityDefinition definition);

    const FeatureDefinition& feature(const FeatureId& id) const;
    const AbilityDefinition& ability(const AbilityId& id) const;

private:
    std::unordered_map<FeatureId, FeatureDefinition> features_;
    std::unordered_map<AbilityId, AbilityDefinition> abilities_;
};

} // namespace grimoire
