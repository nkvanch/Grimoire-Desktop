#include "core/prototype/Entity.h"

namespace grimoire {

Entity applyGrant(const Entity& entity, const Grant& grant) {
    Entity next = entity;

    std::visit(
        [&next](const auto& g) {
            using T = std::decay_t<decltype(g)>;
            if constexpr (std::is_same_v<T, FeatureGrant>) {
                next.features.push_back(FeatureInstance{g.featureId, g.sourceId});
            } else if constexpr (std::is_same_v<T, ResourceGrant>) {
                next.resources.push_back(ResourceState{
                    g.resource.id,
                    g.resource.capacity,
                    g.resource.capacity,
                });
            }
        },
        grant);

    return next;
}

} // namespace grimoire
