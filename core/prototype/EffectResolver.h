#pragma once

#include "core/prototype/ContentRegistry.h"
#include "core/prototype/Effect.h"
#include "core/prototype/Entity.h"

#include <vector>

namespace grimoire {

// Gathers every passive Effect currently active on an entity, by resolving
// each FeatureInstance to its FeatureDefinition and flattening their
// passiveEffects. Mirrors pipeline.ts's collectAllEffects(), minus the
// condition-suppression/equipment-gating logic that subsystem not yet built
// in Phase 1 (Conditions, a real inventory) would require.
std::vector<Effect> collectActiveEffects(const Entity& entity, const ContentRegistry& registry);

} // namespace grimoire
