#pragma once

#include "core/prototype/ContentRegistry.h"
#include "core/dice/Dice.h"
#include "core/prototype/Entity.h"
#include "core/prototype/Ids.h"

#include <utility>

namespace grimoire {

// One domain event, in the "Command -> Core operation -> State change +
// DomainEvent" shape Events.md describes — not full event sourcing, just
// enough to report what happened (for a combat log, UI notification, or
// test assertion) alongside the new Entity. `healedAmount == 0` doubles as
// the "the ability could not be used" signal for Phase 1 (e.g. the
// resource was already exhausted); a real error type is deferred until a
// second ability needs to fail for a different reason.
struct AbilityUsedEvent {
    AbilityId abilityId;
    int healedAmount;
};

// Applies an ability's resource cost and effects, returning the resulting
// Entity (never mutated in place) and the event describing what happened.
std::pair<Entity, AbilityUsedEvent> useAbility(const Entity& entity, const AbilityId& abilityId, const ContentRegistry& registry, Rng& rng);

} // namespace grimoire
