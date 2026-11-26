#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// The content a character refers to by id, as the phone app lists it (src/engine/packDiagnostics.ts collectTypedContentRefs): its
// species, subrace, each class and subclass, background, every spell it references (cantrips, known, prepared, spell access, spells a
// feature grants or is sourced from), and the items it carries or wears. In that order, spells de-duplicated.
struct ContentRef {
    std::string type;   // race | subrace | class | subclass | background | spell | item
    std::string id;
};

std::vector<ContentRef> contentReferencesOf(const OrderedJson& entity);

// The references the installed content (packs and the person's own homebrew) cannot resolve. The character is left exactly as it is:
// what is missing is reported, never removed, so installing the content again restores the sheet.
std::vector<ContentRef> unresolvedReferences(const OrderedJson& entity, const ItemCatalog& catalog);

} // namespace grimoire
