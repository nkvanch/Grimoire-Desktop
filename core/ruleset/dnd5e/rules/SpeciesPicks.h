#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// The answers to what a species, or the subrace in its place, asks (OriginPicks.h): given while a character is made, or later by one made before the
// application asked.
struct SpeciesPicks {
    std::string ancestryId;   // empty when none is picked
    std::vector<std::string> abilities;   // in the order they are raised
};

// The ancestry with this id among those the species offers; null when it offers no such one.
const OrderedJson* ancestryOf(const OrderedJson& species, const OrderedJson* subrace, const std::string& ancestryId);

// Gives what the picks bring: the ancestry's features or its own question, and the abilities raised, each no further than `maxAbilityScore`. The picks
// are ones the species offers.
void applySpeciesPicks(OrderedJson& entity, const OrderedJson& species, const OrderedJson* subrace, const SpeciesPicks& picks,
                       std::optional<int> maxAbilityScore, const ItemCatalog& catalog);

// What the character's species asks and they never answered, nor said no to.
struct SpeciesMisses {
    bool ancestry = false, abilities = false;
};
SpeciesMisses speciesMisses(const OrderedJson& entity, const ItemCatalog& catalog);
// Answers all of it, or says no for good. False, and nothing changed: the picks are not a whole answer, or there was nothing to answer.
bool giveSpeciesMisses(CharacterDocument& character, const SpeciesPicks& picks, std::optional<int> maxAbilityScore, const ItemCatalog& catalog);
bool declineSpeciesMisses(CharacterDocument& character, const ItemCatalog& catalog);

}   // namespace grimoire
