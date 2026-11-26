#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <set>
#include <string>
#include <vector>

namespace grimoire {

// Browsing a spell list (CRE-05): a spell in full, what a list can be narrowed by, and the narrowing. Every list of spells in the application (a choice, the
// spells a class prepares, replacing a spell, adding one) shows the same detail and filters the same way.

// A spell told in full, for a drawer: {found, id, name, level, levelText ("3rd-level evocation", "Evocation cantrip"), school, castingTime, range, components
// ("V, S, M (a ball of bat guano and sulfur)"), duration, concentration, ritual, tags ("Ritual, Concentration" or empty), description, upcast, classes
// ("Sorcerer, Wizard")}. `found` is false, with nothing else, for an id the catalog does not have in this ruleset.
// `entity`: the character, whose features may change the spell (core/ruleset/dnd5e/rules/RecordOverlay); `changedBy` then names them.
OrderedJson spellDetail(const std::string& spellId, const std::string& rulesetId, const ItemCatalog& catalog, const OrderedJson* entity = nullptr);

// What a list of spells can be narrowed by, only what the list has, in order: {levels: [{value, label}] ("Cantrip", "1st", ...), schools: ["Abjuration", ...],
// classes: [{id, label}] (by name; the id is the class's own, without a ruleset suffix), castingTimes: ["Action", "Bonus action", "Reaction", "Longer", "Other"]}.
OrderedJson spellFacets(const std::vector<std::string>& spellIds, const std::string& rulesetId, const ItemCatalog& catalog);

// A narrowing of a list. Nothing set keeps every spell. A name matches anywhere in it, whatever the case; any one of the levels, and any one of the schools; for
// concentration and ritual, 1 keeps those that are, 0 those that are not, and -1 (the default) does not ask.
struct SpellFilter {
    std::string text;
    std::set<int> levels;
    std::set<std::string> schools;
    int concentration = -1;
    int ritual = -1;
    std::string classId;   // the spells of one class ("wizard" and "wizard_2024" are the same class)
    std::set<std::string> castingTimes;   // any one of: "Action", "Bonus action", "Reaction", "Longer" (a minute or more), "Other"; see castingTimeKind
};

// The kind of casting time a spell's wording is: "1 action" and "Action" are an action, "1 bonus action" and "Bonus Action, which you take..." a bonus action, a
// reaction with its trigger written after it a reaction, a minute or more "Longer", anything else "Other".
std::string castingTimeKind(const std::string& castingTime);

// The spells of the list that pass, in the list's order; an id that is not a spell of the ruleset is dropped.
std::vector<std::string> filterSpells(const std::vector<std::string>& spellIds, const SpellFilter& filter, const std::string& rulesetId,
                                      const ItemCatalog& catalog);

}   // namespace grimoire
