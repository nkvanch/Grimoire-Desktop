#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// Granting and swapping a character's background (src/engine/leveling.ts's swapBackground, src/engine/originFeat.ts).
// The "grant" half is shared between a brand-new character (Creation.cpp) and a live swap below, since both need the
// exact same pendingChoices/features/Origin-feat/skill-training sequence.

// Queues `background`'s pendingChoices, grants its features, applies `originFeat` (if any — its feature, resources
// and pending choices, all tagged source.kind=="background"), applies a flexible-ASI pick (if the background offers
// one via a "flexibleAsi" field and `flexAsiPicks` names 2 abilities for +2/+1 or 3 for +1 each — the only mode this
// phase compiles, "two_one_or_three_one", the one real content exercises; any other mode is left ungranted, not
// guessed at), clamped against each ability's current BASE score (not the fully-effective one recomputeDerived would
// give — a deliberate simplification: this runs mid-grant-sequence, before the entity has a settled derived state to
// clamp against, unlike applyAsi's own clamp which runs on an already-stable character), then marks the skills its
// features grant as trained.
void applyBackgroundGrants(OrderedJson& entity, const OrderedJson& background, const OrderedJson* originFeat, const std::vector<std::string>& flexAsiPicks,
                           std::optional<int> maxAbilityScore, const ItemCatalog& catalog);

// Every skill the character's CURRENT background's own features grant via grant_proficiency that is not ALSO
// granted by some other currently-active, non-background feature -- the untrain suggestion a caller shows as an
// editable checklist (leveling.ts:841-858's documented heuristic). Its one named blind spot: a class-driven skill
// CHOICE sets skills.skills[X].trained directly with no backing Effect, so a skill trained only that way is never
// suggested here even if the background also lists it -- the caller's skillRetrainOverrides corrects that case.
std::vector<std::string> backgroundSkillRetrainSuggestions(const OrderedJson& entity);

struct [[nodiscard]] BackgroundSwapResult {
    bool done = false;
    std::string note;
};

// Swaps the character's background for `newBackgroundId`. Strips every feature/entitlement/resource tagged
// source.kind=="background" (the old Origin feat included, since applyOriginFeat tags it the same way) and sweeps
// its own unresolved pending choices; a RESOLVED one is left as history. Applies the retrain checklist
// (skillRetrainOverrides[skill]==true keeps a flagged skill trained; ==false untrains one the scan couldn't see;
// anything absent follows backgroundSkillRetrainSuggestions' own computed answer). Grants the new background via
// applyBackgroundGrants. Refuses (character untouched) only when the new background, or its own Origin feat, is
// not in the catalog.
BackgroundSwapResult swapBackground(CharacterDocument& character, const std::string& newBackgroundId, const std::vector<std::string>& flexAsiPicks,
                                    const std::map<std::string, bool>& skillRetrainOverrides, std::optional<int> maxAbilityScore, const ItemCatalog& catalog);

} // namespace grimoire
