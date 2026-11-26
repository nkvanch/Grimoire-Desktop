#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// What a character lacks to hold the classes it holds, with the one being added if there is one (CRE-01). Every class involved is held to its own requirement
// (the ruleset table, dnd5eMulticlassPrerequisite) at the character's own scores, species and effects included: the class left as much as the class entered.
// A character with fewer than two classes in all is asked nothing.
struct MulticlassLack {
    std::string classId;
    std::string text;   // "Wizard needs Intelligence 13", "Fighter needs Strength 13 or Dexterity 13"
};
std::vector<MulticlassLack> multiclassLacks(const CharacterDocument& character, const std::string& addingClassId, const ItemCatalog& catalog);

} // namespace grimoire
