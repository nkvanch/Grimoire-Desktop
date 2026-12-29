#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <optional>
#include <set>
#include <string>
#include <vector>

namespace grimoire {

// One line of the explanation of a number: where a part of it comes from.
struct ValuePart {
    std::string label;
    int value = 0;
};

// The derived statistics of a character, computed natively from the effects its features carry: a port of recomputeDerived() from
// the TypeScript app's src/engine/pipeline.ts.
//
// `derived` has the same members and meaning as the TypeScript `entity.derived` block, so a result is compared with the phone app's
// by plain JSON equality.
//
// `unsupported` lists what on this character could not be worked out in full: equipped items when no item catalog was given (they are
// then read from the details saved on the character), a Wild Shape form that is not in the installed content, an active override of a
// statistic the port does not know. When it is not empty the numbers may differ from the phone app's, and callers must say so
// instead of presenting them as exact.
struct NativeDerived {
    OrderedJson derived = OrderedJson::object();
    OrderedJson abilityScores = OrderedJson::object();   // str..cha after every effect and override
    std::vector<ValuePart> armorClassBreakdown;      // the parts of derived.ac; they add up to it
    std::vector<std::string> unsupported;

    // What recomputing the character also writes back into it (src/engine/pipeline.ts): proficiency lists, granted spells, skill
    // flags, and the maximum-hit-point bonus the effects currently add. Used by the rest and hit point operations.
    OrderedJson armorProficiencies = OrderedJson::array();
    OrderedJson weaponProficiencies = OrderedJson::array();
    OrderedJson toolProficiencies = OrderedJson::array();
    OrderedJson languages = OrderedJson::array();
    OrderedJson grantedSpells = OrderedJson::array();
    OrderedJson grantedCantrips = OrderedJson::array();
    OrderedJson skillFlags = OrderedJson::object();   // skill -> {trained, expertise}
    // every skill as the sheet states a check of it: {ability, bonus, state, expression, sources} (engine/skillCheck.ts)
    OrderedJson skillChecks = OrderedJson::object();
    int maxHpBonus = 0;                               // the "max_hp" effects plus the hit-die-tier bonus
    int hitDieTier = 0;                               // die-size steps the effects grant

    bool exact() const { return unsupported.empty(); }
};

// `items` supplies the definitions of equipped items; without it (nullptr) an equipped item is read from the facts saved on the
// character, and the result says so in `unsupported`.
NativeDerived recomputeDerived(const CharacterDocument& character, const ItemCatalog* items = nullptr);
// An ability's name from its id: "str" is "Strength"; an id that is not one of the six is its own name.
std::string abilityName(const std::string& abilityId);

// One effect that is in force right now (collectAllEffects), with where it comes from: what a "what does this do" preview lists.
struct ActiveEffectView {
    OrderedJson effect;
    std::string sourceName;
    std::string sourceKind;   // "feature" | "item" | "condition" | "race" | ...
};
std::vector<ActiveEffectView> activeEffectsOf(const CharacterDocument& character, const ItemCatalog* items = nullptr);
std::vector<ActiveEffectView> activeEffectsOfEntity(const OrderedJson& entity, const ItemCatalog* items = nullptr);

// Like the private resolveCombine the pipeline itself uses, but keeps one labeled ValuePart per contributing effect instead of
// only the final number — the primitive "why is this X" panels (explainStat below) are built from. Guaranteed to sum to what
// resolveCombine(target, effects) would produce, since it replicates the same set/add/multiply combination rule.
std::vector<ValuePart> resolveTargetBreakdown(const std::string& target, const std::vector<ActiveEffectView>& effects);

// A labeled breakdown of one derived stat (src/engine/audit.ts's explainValue, native scope): an ability score (str..cha),
// a saving throw (save_<ability>), a skill id, "initiative", "ac", "speed", a passive score, spellSaveDC/spellAttackBonus, or kiSaveDC.
// nullopt for a stat this doesn't explain or
// that doesn't apply to this character (spell DC/attack with no spellcasting, ki DC without Martial Arts).
std::optional<std::vector<ValuePart>> explainStat(const CharacterDocument& character, const std::string& stat, const ItemCatalog* items = nullptr);

// How the character's active effects change damage of one type (resolveResistance plus the flat per-hit reduction of applyDamage).
enum class DamageResponse {
    None,
    Resistance,
    Immunity,
    Vulnerability,
};
struct DamageModifiers {
    DamageResponse response = DamageResponse::None;
    int flatReduction = 0;
    std::vector<std::string> unsupported;   // same meaning as NativeDerived::unsupported
};
DamageModifiers damageModifiersFor(const CharacterDocument& character, const std::string& damageType, const ItemCatalog* items = nullptr);

// Pieces other modules (and the tests) need.
int proficiencyBonusForLevel(int level);   // ceil(1 + level / 4), as the phone app

// Constitution modifier from the effects alone (applyStatModifiers over collectAllEffects), as hit dice use it.
int abilityModifierFromEffects(const CharacterDocument& character, const std::string& ability, const ItemCatalog* items = nullptr);
// The die-size steps hit_die_tier effects grant (0 for nearly everyone).
int hitDieTierOf(const CharacterDocument& character, const ItemCatalog* items = nullptr);
int abilityModifier(int score);            // floor((score - 10) / 2)
// The character's level (identity.level), the one reader of it. `whenMissing` is what a character without one counts as, which depends on what
// is asked: 0 for "how many levels does it have" (a character being made has none), 1 where a rule needs at least a first level (the proficiency
// bonus, the level shown). Backlog "constitution and level are read in more than one way" (found 2026-11-16): each place read it its own way.
int characterLevel(const OrderedJson& entity, int whenMissing = 0);
// The level something a class or subclass gives is measured by ("at 5th level" in its text): that class's own. Anything else goes by the character's.
int sourceLevel(const OrderedJson& entity, const std::string& sourceKind, const std::string& sourceId);
// The saving throws a character is proficient in: its class's own, and what a feature adds (Slippery Mind).
std::set<std::string> proficientSaves(const OrderedJson& entity, const ItemCatalog* items = nullptr);

} // namespace grimoire
