#pragma once

#include "core/ruleset/dnd5e/content/Items.h"

#include <string>
#include <vector>

namespace grimoire {

// The lists of named options a class or subclass picks from (maneuvers, invocations, fighting styles), and the options people or packs add to them: records of
// type kOptionRecord, {id, name, description, minLevel, lists: [ids of the choices they are offered in], feature}. A port of the phone app's
// content/homebrewOptions.ts; homebrew/Homebrew.h compiles the records (compileOptionFields).

// Whether options can be added to this list: a class's or subclass's, but not a Beast form (a beast is made in the monster builder).
bool takesOwnOptions(const OrderedJson& list);

// What a list offers: its own options, then the added ones (marked `homebrew`), which are granted by the same class or subclass as the list's own.
OrderedJson optionsOf(const OrderedJson& list, const ItemCatalog& catalog);

// The list as the character keeps it: of the added options only the picked ones, which so stay with the character wherever it goes.
OrderedJson listWithPicks(const OrderedJson& list, const std::vector<std::string>& selections, const ItemCatalog& catalog);

// Every list the given classes and subclasses ask from, once each: the choices of several levels that offer the same options are one list (a warlock's
// invocations). Sorted by label, "<class or subclass>: <list>".
struct OptionList {
    std::string label;
    std::vector<std::string> ids;   // of the choices
};
struct OptionListOwner {
    std::string name;
    OrderedJson from;   // the record the choices are in
};
std::vector<OptionList> optionListsOf(const std::vector<OptionListOwner>& owners);

}   // namespace grimoire
