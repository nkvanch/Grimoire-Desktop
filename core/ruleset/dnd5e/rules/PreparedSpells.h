#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// The spells a class that prepares its spells may have prepared at a time (CRE-05). A class that knows a fixed list (a bard, a sorcerer, a warlock, a ranger),
// and one the pack asks its prepared spells of as ordinary choices, has none of this; the allowance is for a class whose record says it prepares from its
// whole list ("full_list_prepared": cleric, druid, and the 2014 paladin) or from a spellbook ("spellbook_prepared": the wizard).
//
// 2014: the casting ability's modifier plus the class level (the paladin's half, rounded down, and none before it casts at the second level), at least one.
// 2024: the Prepared Spells column of the class table, whatever the scores (the cleric's, the druid's and the wizard's are the same column). A class that is
// not one of those gets the 2014 sum, since nothing else is known of it.
struct PreparedAllowance {
    std::string classId;
    std::string policy;      // "full_list_prepared" | "spellbook_prepared"
    int classLevel = 0;
    int limit = 0;
};

// One for each class the character has that prepares, in the order taken.
std::vector<PreparedAllowance> preparedAllowances(const CharacterDocument& character, const ItemCatalog& catalog);

// What is prepared against what may be, over every class that prepares: `applies` is false for a character with none. A spell a subclass always prepares (a
// domain spell) does not count against the allowance, nor does a cantrip.
struct PreparedStatus {
    bool applies = false;
    int prepared = 0;
    int limit = 0;
};
PreparedStatus preparedStatus(const CharacterDocument& character, const ItemCatalog& catalog);

} // namespace grimoire
