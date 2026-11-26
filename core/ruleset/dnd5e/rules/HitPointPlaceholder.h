#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <string>

namespace grimoire {

// Until revision 3 of character creation, a new character began from a placeholder of ten hit points and its levels were added to that, so every character made
// so (by this application, or by the phone app, which still does) has ten more than its levels and Constitution give. This finds such a character, and lets the
// ten be taken off or kept (CRE-01).
//
// A character is taken to carry the placeholder only when its maximum, less any bonus an effect gives it, is exactly what its classes' levels give at its present
// Constitution (the whole die at the first level, then the table's average or maximum for each level after) plus ten. A table that rolls its hit points, a
// maximum that differs for any other reason, and a character already settled are never claimed.

// 10 when the character appears to carry the placeholder, otherwise 0. `rules` is the table the character plays under (its hit point mode).
int hitPointPlaceholderExcess(const CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules);

struct HitPointFix {
    bool done = false;
    std::string note;
};

// Lowers the maximum by ten, and what is current to within it, and records that the question is settled. Refused when the character does not carry the
// placeholder.
HitPointFix removeHitPointPlaceholder(CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules);

// Leaves the hit points as they are and records that the question is settled, so that it is not asked again.
HitPointFix keepHitPoints(CharacterDocument& character);

// On request (CRE-01): what the character's levels give at its present Constitution, against the maximum it has. The finding above is exact on purpose and leaves
// alone a maximum that differs for any other reason (a homebrew
// class; a maximum set by hand). This is for a person who asks: it claims nothing, it says what the levels give and by how much the maximum is off.
struct HitPointCheck {
    bool known = false;   // false: the levels cannot tell (a table that rolls, a class that is not installed, a class with no hit die); see `note`
    std::string note;
    int fromLevels = 0;   // what the levels give: the whole die at the first level, then the table's average or maximum, each with the Constitution modifier
    int current = 0;   // the maximum less any bonus an effect gives
    int difference = 0;   // current - fromLevels: positive is more than the levels give
};
HitPointCheck checkHitPoints(const CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules);

// Sets the maximum to what the levels give (plus the bonus an effect gives). What is current rises with it when it was full, and is held within it when it falls;
// it is not healed otherwise. Settles the question of the placeholder too. Refused, and nothing done: when the levels cannot tell (see checkHitPoints), or when
// the maximum is already what they give.
HitPointFix recalculateHitPoints(CharacterDocument& character, const ItemCatalog& catalog, const LevelRules& rules);

}   // namespace grimoire
