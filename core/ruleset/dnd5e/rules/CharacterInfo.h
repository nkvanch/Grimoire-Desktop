#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

namespace grimoire {

// What a character has chosen, laid out to read on an info page: the species and subrace, the background, each class and its subclass, the feats taken, the
// choices made (skills, expertise, tools, languages, and the picks a feature asked for, such as a Fighting Style) and the choices still waiting.
// {sections: [{title, rows: [{label, value, kind, id}]}]}. `kind` is "species", "class" or "background" on a row whose record can be read in full (with `id`
// the record's id), and "" on the others. A species, class, subclass or background the content does not know is named by its id made readable.
OrderedJson characterInfo(const CharacterDocument& character, const ItemCatalog& catalog);

} // namespace grimoire
