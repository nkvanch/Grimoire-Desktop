#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/mechanics/Overrule.h"

#include <string>
#include <vector>

namespace grimoire {

struct HpChange {
    bool changed = false;     // anything on the character was altered
    int applied = 0;          // damage that actually landed (after resistance), or hit points restored
    std::string note;         // plain-language summary for the window
    std::string reminder;     // what the hit leaves for the table to do: the concentration save and its DC. Empty: nothing
    std::vector<mechanics::Restriction> blockedBy;   // when nothing was changed: what stood in the way that a person may overrule
    std::vector<mechanics::Restriction> overruled;   // when it was changed: what was in the way and was overruled
};

// Damage, as the phone app applies it (combat.ts applyDamage): resistance, immunity and vulnerability by damage type, a flat
// per-hit reduction, temporary hit points first, the death-save bookkeeping at 0, the damage log and features that switch off on
// damage of a type. Updates the character document in place. `damageType` may be empty ("unspecified").
// A character who still concentrates owes a save against the damage taken: `reminder` says so, here and for a form, so no caller works it out.
// `deathSavesPersist` is the campaign's house rule (EffectiveRules): a drop to 0 then keeps the failures already counted instead of
// starting the count again (successes always start again, and healing still clears both, as combat.ts does).
// `reductionFirst`: a flat reduction is taken before resistance or vulnerability, as the SRD orders it; false is the order before revision 2 of the
// operation (halved first, then reduced).
HpChange applyDamage(CharacterDocument& character, int amount, const std::string& damageType = {}, const ItemCatalog* items = nullptr,
                     bool deathSavesPersist = false, bool reductionFirst = true);

// What the Constitution save to keep concentrating is against: half the damage taken, at least 10, and at most 30 where the edition says so.
int concentrationSaveDc(int damageTaken, const std::string& rulesetId);

// Damage to a character in a Wild Shape form (combat.ts applyWildShapeDamage): defenses once, temporary hit points, then the form's own
// pool; what is left over reverts the form and lands on the character as ordinary damage. `nonmagicalAttack` is the table's answer for
// a form that resists nonmagical weapon damage. Does nothing when the character is not transformed.
// `reductionFirst` as for applyDamage; false is also no reduction at all in a form (revision 1).
HpChange applyWildShapeDamage(CharacterDocument& character, int amount, const std::string& damageType, bool nonmagicalAttack, const ItemCatalog* items,
                              bool deathSavesPersist = false, bool reductionFirst = true);

// Healing, capped at the maximum; anything above 0 clears the death saves (applyHealing). Under the `deathSavesPersist` house rule the
// failures are kept (only the successes and the stable mark clear): that is the rule's whole meaning, "failures last until a long rest".
// This differs from the phone app, whose applyHealing clears them unconditionally, which leaves its house rule with almost nothing to do.
HpChange applyHealing(CharacterDocument& character, int amount, bool deathSavesPersist = false);

// Temporary hit points: only a larger pool replaces the current one (applyTempHP).
HpChange applyTempHp(CharacterDocument& character, int amount);

} // namespace grimoire
