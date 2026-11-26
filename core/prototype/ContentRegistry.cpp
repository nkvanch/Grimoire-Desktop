#include "core/prototype/ContentRegistry.h"

namespace grimoire {

void ContentRegistry::addFeature(const FeatureId& id, FeatureDefinition definition) { features_.emplace(id, std::move(definition)); }

void ContentRegistry::addAbility(const AbilityId& id, AbilityDefinition definition) { abilities_.emplace(id, std::move(definition)); }

const FeatureDefinition& ContentRegistry::feature(const FeatureId& id) const { return features_.at(id); }

const AbilityDefinition& ContentRegistry::ability(const AbilityId& id) const { return abilities_.at(id); }

} // namespace grimoire
