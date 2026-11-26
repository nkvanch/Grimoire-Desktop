#pragma once

#include <string>
#include <vector>

namespace grimoire {

// The abilities the SRD asks of a multiclass character (CRE-01): a score of 13 in the key ability of the class a character leaves and of the class it enters. The
// packs do not carry this, so it is a ruleset table, like the spell choices the 5.1 pack leaves out. A class this table does not know (a homebrew class) asks
// for nothing.
struct AbilityNeed {
    std::string ability;   // "str" .. "cha"
    int minimum = 13;
};

// What a class asks: any one of `alternatives` suffices, and each alternative needs all of its abilities (a fighter: Strength or Dexterity; a monk: Dexterity and
// Wisdom).
struct ClassPrerequisite {
    std::vector<std::vector<AbilityNeed>> alternatives;
};

// The requirement of a class, or null for one the table does not know. A ruleset suffix on the id ("wizard_2024") is the same class.
const ClassPrerequisite* dnd5eMulticlassPrerequisite(const std::string& classId);

}   // namespace grimoire
