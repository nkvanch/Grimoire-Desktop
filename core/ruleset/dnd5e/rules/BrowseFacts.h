#pragma once

#include "core/io/JsonMembers.h"

#include <string>
#include <vector>

namespace grimoire {

// What the lists of species, subraces and subclasses are filtered by, read from the effects and grants of a record and never from names, so that homebrew
// is found as well. A port of the phone app's raceBrowse.ts, subraceBrowse.ts and subclassBrowse.ts; the ids are the phone's.

bool givesDarkvision(const OrderedJson& record);

// "fly", "swim", "climb", "burrow"
std::vector<std::string> movementTypesOf(const OrderedJson& record);

// what the records together give (a species and its subraces), the kinds of dragon a species asks for included: "resistances", "proficiencies", "spells"
std::vector<std::string> speciesGives(const std::vector<OrderedJson>& records);

// what a subrace changes by itself: "size_override", "movement", "senses", "asi", "proficiency", "spellcasting", "defensive"
std::vector<std::string> subraceOwnTraits(const OrderedJson& subrace);

// what a subclass adds: "spellcasting", "expands_spell_list", "armor_prof", "weapon_prof", "skill_prof", "tool_prof"
std::vector<std::string> subclassAdditions(const OrderedJson& subclass);

}   // namespace grimoire
