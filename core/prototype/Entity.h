#pragma once

#include "core/prototype/Effect.h"
#include "core/prototype/Feature.h"
#include "core/prototype/Grant.h"
#include "core/prototype/Ids.h"
#include "core/prototype/Resource.h"

#include <array>
#include <optional>
#include <vector>

namespace grimoire {

// The runtime truth for a character (and, in the full design, monsters/
// NPCs/companions/summons — Phase 1 only needs a player character).
struct Entity {
    EntityId id;
    std::array<int, kAbilityCount> abilityScores{};
    std::vector<FeatureInstance> features;
    std::vector<ResourceState> resources;

    // Simplification for Phase 1: one armor slot and a flat list of other
    // defense bonuses (e.g. a Shield), instead of a full inventory/equip
    // system. Revisit once Items/inventory become an actual phase.
    std::optional<ArmorFormulaEffect> equippedArmor;
    std::vector<FlatDefenseBonusEffect> equippedBonuses;

    int level = 1;
    int currentHp = 0;
    int maxHp = 0;
};

// Applies a single Grant to an Entity, returning a new Entity rather than
// mutating in place — the "Entity -> Entity" purity MUTATION_UNDO_TIMELINE.md
// settled on, so undo/history can later be built entirely at the
// application layer without the core ever needing to know about it.
Entity applyGrant(const Entity& entity, const Grant& grant);

} // namespace grimoire
