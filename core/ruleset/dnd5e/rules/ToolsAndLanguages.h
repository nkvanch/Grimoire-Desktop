#pragma once

#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/content/Items.h"

#include <string>
#include <vector>

namespace grimoire {

// The tools and languages a record gives by name, under the ids a pick stores (the phone app's vocabulary.ts, derivedStats.ts and spokenLanguages.ts).

// The books' and, with a catalog, the installed packs' too.
dnd5e::Vocabulary vocabularyFor(const ItemCatalog* catalog);

// A tool as an effect or a class names it ("thieves_tools", "Smith's Tools") by its id; one that is not in the vocabulary keeps its words.
std::string toolKey(const std::string& named, const dnd5e::Vocabulary& vocabulary);
// The tools an effect gives: `tool:smiths_tools`, or `tools` with a list of names (what the background builder writes).
std::vector<std::string> toolsOf(const OrderedJson& effect, const dnd5e::Vocabulary& vocabulary);

// The name to show for a tool or a language; one that is not in the vocabulary in capitals ("Old Gearish").
std::string toolName(const std::string& key, const dnd5e::Vocabulary& vocabulary);
std::string languageName(const std::string& id, const dnd5e::Vocabulary& vocabulary);

// The ids of the languages named (a list of names). One the vocabulary does not know is given under its own name; "One extra language of your
// choice" is no language: the record asks for it with a choice.
std::vector<std::string> spokenLanguageIds(const OrderedJson& names, const dnd5e::Vocabulary& vocabulary);

struct SpokenLanguages {
    OrderedJson names = OrderedJson::array();
    OrderedJson pendingChoices = OrderedJson::array();
};
// What a race and its chosen subrace (or null) speak and ask for. A subrace that names its languages names all of them: they stand in place of
// the race's, its free pick included.
SpokenLanguages spokenLanguagesOf(const OrderedJson& race, const OrderedJson* subrace);
// A background made in the builder before languages were given has them only in its saved draft.
OrderedJson backgroundLanguages(const OrderedJson& background);

}   // namespace grimoire
