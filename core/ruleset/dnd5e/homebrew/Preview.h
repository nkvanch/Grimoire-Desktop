#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// The "Test" of a homebrew builder: the thing being built is applied to a throwaway level 1 character and what it changes is listed. A
// port of the phone app's per-builder Test (simulate() + buildFeatSummaryRows / buildEquipmentSummaryRows), done the same way for
// every kind: apply, recompute, diff. Nothing is saved and no real character is touched.
struct [[nodiscard]] PreviewResult {
    bool ok = false;
    std::string error;                  // set when ok is false
    std::vector<std::string> rows;      // what changes, one line each; empty means "no mechanical change"
    std::vector<std::string> notes;     // what this test could not show, or how it was framed
    OrderedJson after = nullptr;        // the scratch character's entity once the thing was applied and recomputed
};

// An empty level 1 character, the same one the phone app's makeEmptyEntity('homebrew-test') plus level 1 gives (the parity fixtures hold
// the two equal). Wrapped as a character file so the engine can run on it.
OrderedJson scratchCharacter();

// What a character from outside (a file, a backup) lacks of the members every character has, added from scratchCharacter(): the sheet and the
// rules read those without checking for them. What it has, and members this app does not know, stay as they are; its id is never made up.
void completeCharacterShape(OrderedJson& entity);

// `type` is "feat", "item", "class", "subclass", "race" or "background"; `record` is the compiled record the builder would save.
// `catalog` supplies item definitions; the record itself is laid over it for the test (an unsaved item is not in the library).
// `level` is the level of the scratch character, 1 to 20: a class or subclass then contributes its levels up to it, and what depends on the
// level (proficiency bonus, features gated by level) is read at it. 0 is the phone app's Test: a level 1 character with every authored
// level of a class or subclass combined.
PreviewResult previewHomebrew(const std::string& type, const OrderedJson& record, const ItemCatalog& catalog, int level = 0);

} // namespace grimoire
