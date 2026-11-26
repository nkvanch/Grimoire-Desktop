#pragma once

#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"
#include "core/mechanics/ManualOverrides.h"

#include <string>
#include <vector>

namespace grimoire {

// Free Edit / DM Override (G02): a manual correction layered on top of the normal calculation, tracked as its own labeled,
// cancelable record rather than silently editing raw data — src/engine/characterOverride.ts / dmOverride.ts. Mirrors the
// storage shape EffectPipeline already reads (entity.characterOverrides / entity.dmOverrides, {id, entityId, stat,
// operation, value, label, active, appliedAt, cancelledAt}), which native already applies for ability scores, AC, saves,
// speed, initiative and passive Perception — exactly the stats mobile's own FreeEditModal offers, no more.
using OverrideSpec = mechanics::OverrideSpec;   // the stat is an ability letter, "ac", "speed", "initiative", "passivePerception" or "savingThrows.<ability>"

// Adds a new override, deactivating any prior active one on the same stat in the same layer first (so at most one override
// per stat is ever active per layer — the same invariant mobile's apply functions keep).
void applyCharacterOverride(CharacterDocument& character, IdSource& ids, const OverrideSpec& spec, const ItemCatalog* items = nullptr);
void applyDmOverride(CharacterDocument& character, IdSource& ids, const OverrideSpec& spec, const ItemCatalog* items = nullptr);

bool cancelCharacterOverride(CharacterDocument& character, const std::string& overrideId, const ItemCatalog* items = nullptr);
bool cancelDmOverride(CharacterDocument& character, const std::string& overrideId, const ItemCatalog* items = nullptr);

// A player's Free Edit is what the table's "lock players out of Free Edit" setting governs; the DM's override is not. Whether it is allowed is
// this one question, and applyFreeEdit / cancelFreeEdit refuse (leaving the sheet exactly as it was) when it is not, so no caller can get
// around the lock by skipping a check of its own.
struct [[nodiscard]] OverrideResult {
    bool done = false;
    std::string note;   // why nothing was done
};
inline const char* const kFreeEditLockedNote = "Free Edit is locked at this table.";
bool freeEditAllowed(const EffectiveRules& rules);
OverrideResult applyFreeEdit(CharacterDocument& character, IdSource& ids, const OverrideSpec& spec, const EffectiveRules& rules,
                             const ItemCatalog* items = nullptr);
OverrideResult cancelFreeEdit(CharacterDocument& character, const std::string& overrideId, const EffectiveRules& rules, const ItemCatalog* items = nullptr);

// The currently-active overrides of one layer, newest first — for a "what's overridden right now" list.
std::vector<OrderedJson> activeCharacterOverrides(const OrderedJson& entity);
std::vector<OrderedJson> activeDmOverrides(const OrderedJson& entity);

}   // namespace grimoire
