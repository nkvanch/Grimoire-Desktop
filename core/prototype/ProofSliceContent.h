#pragma once

#include "core/prototype/Effect.h"
#include "core/prototype/Entity.h"
#include "core/prototype/ContentRegistry.h"

namespace grimoire::ProofSlice {

// Content ids for this hand-authored slice: a Human's Ability Score
// Increase, a Fighter's Defense fighting style and Second Wind, and the
// resource Second Wind spends. Exposed so tests can reference them without
// re-deriving id strings.
extern const FeatureId kHumanAbilityScoreIncreaseId;
extern const FeatureId kDefenseFightingStyleId;
extern const FeatureId kSecondWindFeatureId;
extern const AbilityId kSecondWindAbilityId;
extern const ResourceId kSecondWindUsesResourceId;

// Registers every proof-slice feature/ability definition into `registry`.
// Idempotent per registry instance is not guaranteed — call once.
void registerContent(ContentRegistry& registry);

// Studded Leather: base 12, adds full Dex modifier, no cap (light armor).
ArmorFormulaEffect studdedLeather();

// A Shield's flat +2 AC.
FlatDefenseBonusEffect shield();

// Builds the full proof-slice character (registers content as a side
// effect): a Human Fighter, level 1, DEX 14, wearing Studded Leather + a
// Shield, with Defense fighting style and Second Wind. HP is set to an
// arbitrary "already took some damage" state (5/20) so Second Wind's heal
// in demos/tests is never clamped by missing HP, keeping the numbers
// legible rather than chasing exact 5e HP-at-level-1 math.
Entity buildHumanFighterLevel1(ContentRegistry& registry);

} // namespace grimoire::ProofSlice
