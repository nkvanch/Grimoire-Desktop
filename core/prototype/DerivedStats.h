#pragma once

#include "core/prototype/ContentRegistry.h"
#include "core/prototype/Effect.h"
#include "core/prototype/Entity.h"

#include <array>
#include <string>
#include <vector>

namespace grimoire {

// One line of an explainability trace: a labeled value from a named kind of
// source (base/ability/item/feature/...). ResolvedValue<T> pairs a final
// value with every Contribution that produced it, so the UI (or, for now,
// a test/CLI) never has to reconstruct the computation to explain it.
struct Contribution {
    std::string label;
    int value;
    std::string sourceKind;
};

template <typename T> struct ResolvedValue {
    T value;
    std::vector<Contribution> contributions;
};

struct DerivedStats {
    std::array<int, kAbilityCount> abilityModifiers{};
    int proficiencyBonus = 0;
    ResolvedValue<int> armorClass;
};

// Recomputes every derived stat from scratch given an Entity's base state
// and the current content registry — mirrors pipeline.ts's
// recomputeDerived(), scoped to what the proof slice needs (ability
// modifiers, proficiency bonus, AC with a full contribution trace).
DerivedStats recomputeDerived(const Entity& entity, const ContentRegistry& registry);

} // namespace grimoire
