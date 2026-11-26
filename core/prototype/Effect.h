#pragma once

#include <optional>
#include <string>
#include <variant>

namespace grimoire {

// The six 5e ability scores. Hardcoded here deliberately: Phase 1 has one
// ruleset (5e), and MULTI_SYSTEM_VISION.md's own guidance is not to design
// the ruleset-generic stat list before a second real ruleset exists.
enum class Ability {
    Str,
    Dex,
    Con,
    Int,
    Wis,
    Cha,
};

inline constexpr int kAbilityCount = 6;

// +1 Str from a Human's ASI, etc. `delta` is additive; Phase 1 doesn't need
// a "set" operation (no content in this slice replaces a base score).
struct StatModifierEffect {
    Ability stat;
    int delta;
};

// A flat bonus to AC (or, later, another defense) that just adds on top of
// whatever the base formula produced: Defense fighting style (+1), a Shield
// (+2). Kept separate from ArmorFormulaEffect because these stack instead of
// replacing each other.
struct FlatDefenseBonusEffect {
    int value;
    std::string label;
};

// The base-AC-determining formula an equipped armor (or an Unarmored
// Defense-style feature, not implemented this phase) provides: AC = base +
// (Dex modifier, optionally capped). Light armor: addDex=true, no cap.
// Medium: addDex=true, dexCap=2. Heavy: addDex=false.
struct ArmorFormulaEffect {
    int base;
    bool addDex;
    std::optional<int> dexCap;
    std::string label;
};

using Effect = std::variant<StatModifierEffect, FlatDefenseBonusEffect, ArmorFormulaEffect>;

} // namespace grimoire
