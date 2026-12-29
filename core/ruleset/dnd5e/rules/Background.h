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
// and pending choices, all tagged source.kind=="background"), raises the abilities in `flexAsiPicks` when they are a whole answer to what the
// background lets the player raise (OriginPicks.h), each no further than `maxAbilityScore`, then marks the skills its features grant as trained.
void applyBackgroundGrants(OrderedJson& entity, const OrderedJson& background, const OrderedJson* originFeat, const std::vector<std::string>& flexAsiPicks,
                           std::optional<int> maxAbilityScore, const ItemCatalog& catalog);

// The 2014 rules let a character who gets the same tool from two sources choose another one instead. Asks for it when the background gives a tool the
// character has from elsewhere, whichever came first, and takes the question and its answer back once the tool is had only once. A tool added by hand
// does not count: it may stand for the background's own. Called when a background or a class is taken.
void offerToolsInstead(OrderedJson& entity, const ItemCatalog& catalog);

// What the character's background gives now and did not when they were made (tools, languages and picks of them), in words, one line each; empty when
// they have it all or said no. The person takes it or says no: nothing is added by itself. False: there was nothing to give or decline.
std::vector<std::string> backgroundMisses(const OrderedJson& entity, const ItemCatalog& catalog);
bool giveBackgroundMisses(CharacterDocument& character, const ItemCatalog& catalog);
bool declineBackgroundMisses(CharacterDocument& character, const ItemCatalog& catalog);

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
