#pragma once
// A feature added by hand (D9): authored on the spot with the trait editor, owned by the source {kind: "custom", id}, so it is shown as added by
// hand, can be removed alone, and is never touched by a level-up.
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/ItemCustomize.h"
#include "core/io/CharacterDocument.h"

#include <cstdint>
#include <string>
#include <vector>

namespace grimoire {

// adds one feature built from a draft trait (Homebrew's newDraftTrait shape); `addedBy`/`addedAt` go on the feature. `modes`, when given, are the
// ways it can work (core FeatureModes): the first is in force until another is picked on the sheet. Returns its id, "" when the draft has no name.
std::string addCustomFeature(CharacterDocument& character, const OrderedJson& draftTrait, const std::string& addedBy, int64_t addedAt, const ItemCatalog* items,
                             const std::vector<ModeEdits>& modes = {});
// Another language, added by hand (asked 2026-11-19, beside another skill and another tool when making a character): a feature added by hand named
// "Extra language: <name>" whose source grants the language, so removing the feature takes the language away. One of the languages a choice can
// offer (not a secret one), and not one the character already speaks. Returns the feature's id, "" when the language was not added.
std::string addExtraLanguage(CharacterDocument& character, const std::string& languageId, int64_t addedAt, const ItemCatalog* items);
// The languages addExtraLanguage would take for this character, in the registry's order: [{id, name}]
std::vector<std::pair<std::string, std::string>> languagesToAdd(const CharacterDocument& character, const ItemCatalog* items);
// false: no hand-added feature has that id
bool removeCustomFeature(CharacterDocument& character, const std::string& id, const ItemCatalog* items = nullptr);
// the features whose source kind is "custom"
std::vector<OrderedJson> customFeaturesOf(const OrderedJson& entity);

// A DM's ruling (phone features, Task 4): a feature added by hand, marked addedBy "dm".
struct RulingDuration {
    std::string unit = "permanent";   // "permanent" | "until_rest" | "rounds"
    int remaining = 0;                // the rounds, for "rounds" (1 or more)
};
// Permanent: a hand-added feature (removeCustomFeature takes it away). Until a rest or for N rounds: put on as a timed condition with the feature's own id, so
// the end of a turn counts it down and a rest ends it (removeCondition ends it by hand), as on the phone. Any resource it grants is kept as a permanent one
// (timed pools are not modelled). Returns its id; "" (and nothing changes) for a draft with no name or a duration that is not one of the three.
std::string addRuling(CharacterDocument& character, const OrderedJson& draftTrait, const RulingDuration& duration, int64_t at, const ItemCatalog* items);

} // namespace grimoire
