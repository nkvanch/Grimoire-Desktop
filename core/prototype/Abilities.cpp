#include "core/prototype/Abilities.h"

#include <algorithm>

namespace grimoire {

std::pair<Entity, AbilityUsedEvent> useAbility(const Entity& entity, const AbilityId& abilityId, const ContentRegistry& registry, Rng& rng) {
    const AbilityDefinition& definition = registry.ability(abilityId);
    Entity next = entity;

    if (definition.resourceCost) {
        const ResourceCost& cost = *definition.resourceCost;
        auto resourceIt = std::find_if(next.resources.begin(), next.resources.end(), [&](const ResourceState& r) { return r.definitionId == cost.resourceId; });
        if (resourceIt == next.resources.end() || resourceIt->current < cost.amount) {
            return {entity, AbilityUsedEvent{abilityId, 0}};
        }
        resourceIt->current -= cost.amount;
    }

    int healedAmount = 0;
    for (const AbilityEffect& effect : definition.effects) {
        if (const auto* heal = std::get_if<HealEffect>(&effect)) {
            // Second Wind's "+ fighter level" bonus is hardcoded here, not
            // modeled as a generic flat-bonus source (see Ability.h).
            const int rollTotal = roll(heal->dice, rng) + next.level;
            const int missingHp = next.maxHp - next.currentHp;
            const int applied = std::min(rollTotal, missingHp);
            next.currentHp += applied;
            healedAmount += applied;
        }
    }

    return {next, AbilityUsedEvent{abilityId, healedAmount}};
}

} // namespace grimoire
