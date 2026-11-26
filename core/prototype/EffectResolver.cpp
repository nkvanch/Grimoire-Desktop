#include "core/prototype/EffectResolver.h"

namespace grimoire {

std::vector<Effect> collectActiveEffects(const Entity& entity, const ContentRegistry& registry) {
    std::vector<Effect> effects;
    for (const FeatureInstance& instance : entity.features) {
        const FeatureDefinition& definition = registry.feature(instance.definitionId);
        for (const Effect& effect : definition.passiveEffects) {
            effects.push_back(effect);
        }
    }
    return effects;
}

} // namespace grimoire
