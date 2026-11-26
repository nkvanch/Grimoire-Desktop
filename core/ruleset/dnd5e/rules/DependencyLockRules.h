#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/schema/RulesetDeclaration.h"
#include "core/state/DependencyLock.h"
#include "core/state/RevisionStore.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <optional>
#include <vector>

namespace grimoire {

// A D&D character's dependency lock (ADR-005): the revision of its ruleset, the versions of the content packs of that ruleset, a fingerprint of each
// homebrew record the character refers to, and the revision of every operation. It is kept in the character's `pins` member, which an app that does not
// know it keeps and writes back. createCharacter does not write it (the phone app's creation is the parity target); the application attaches it when
// a character is kept, or when the person asks to pin one that has none.

// What is installed now, for this character. `definitions` names the revision of every definition the character depends on (DefinitionRevisions.h);
// when `archive` is given the text of each is kept there, which is what makes the lock resolvable later. Pass it only when the lock is being kept.
DependencyLock currentLockFor(const OrderedJson& entity, const ItemCatalog& catalog, const RulesetCatalog& rulesets, const OperationRegistry& operations,
                              int64_t now, RevisionStore* archive = nullptr);

// The lock a character carries, or none (a character from before pinning, or from the phone app, is not pinned). A lock written by the first version
// of pinning kept a fingerprint of each homebrew record in `content` as "homebrew:<type>:<id>"; they are read as definitions, which they equal.
std::optional<DependencyLock> pinnedLockOf(const OrderedJson& entity);

// The rules a character levels up under: the table's own (toLevelRules), with the behavior of the revision of `dnd5e.level_up` the character is pinned
// to. A character that is not pinned, or is pinned to the current revision, gets the current behavior; one pinned to revision 1 goes without the SRD
// spell choices that revision 2 added (SpellProgression.h), until it is upgraded.
LevelRules levelRulesFor(const OrderedJson& entity, const EffectiveRules& rules);
// Whether this character runs `operationId` at `revision` or later: true when it is not pinned, or pinned to that revision or a later one. What a
// revision changed is then switched on (a flat damage reduction before resistance from apply_damage 2, the improvement's limits from
// ability_score_improvement 2, ...); a character pinned to an earlier one keeps what it was made with.
bool operationRevisionAtLeast(const OrderedJson& entity, const std::string& operationId, int revision);
// Moves a pinned character to the current revisions of the operations `operations` knows (the person's decision 1 of 2026-11-25: every character
// plays by the corrected rules; the phone's withCurrentOperations). Only operation revisions change, only upward; the content it was made with
// stays pinned, and the lock is edited in place, so nothing else in it moves. True when something changed.
bool moveToCurrentOperations(OrderedJson& entity, const OperationRegistry& operations);
// Whether damage to this character takes a flat reduction before resistance (and in a beast form): the SRD's order, from revision 2 of the
// operation (`dnd5e.apply_damage` or `dnd5e.wild_shape_damage`); false for a character pinned to revision 1 of it.
bool damageReductionFirst(const OrderedJson& entity, const std::string& operationId);

// Writes the lock to the character. An existing lock is replaced only by the caller's explicit decision; this does no comparing.
void attachLock(CharacterDocument& character, const DependencyLock& lock);

// How the character's lock stands against what is installed: nothing to say when it is not pinned or nothing differs.
std::vector<LockMismatch> lockReport(const OrderedJson& entity, const ItemCatalog& catalog, const RulesetCatalog& rulesets,
                                     const OperationRegistry& operations);

} // namespace grimoire
