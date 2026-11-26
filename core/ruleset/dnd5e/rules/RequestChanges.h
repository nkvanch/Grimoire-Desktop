#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

namespace grimoire {

// Applying a DM's change request once a joined player has accepted or modified it (G21 part 2a; src/session/
// entityAdapter.ts's applyChangesToEntity). `changes` is the wire's CharacterChange[] -- SessionHost's own
// validChanges already checked its shape before the request was ever created, so this does not re-validate it,
// only applies what it finds. Each entry is one of:
//   {kind:"hp", delta}                         resources.hp.current += delta, clamped to [0, maximum]
//   {kind:"max_hp", delta}                      resources.hp.maximum += delta (floor 1), current re-clamped
//   {kind:"temp_hp", amount}                    resources.hp.temp = max(existing, amount) -- 5e temp HP never stacks
//   {kind:"ability", ability, delta}            stats[ability] += delta, floor 1
//   {kind:"exhaustion", delta}                  conditionMonitor.exhaustion += delta, clamped to [0, 6]
//   {kind:"condition_add", conditionId}         applyCondition (Sheet.h)
//   {kind:"condition_remove", conditionId}      removeCondition (Sheet.h)
//   {kind:"concentration_break"}                endConcentration (Cards.h)
//   {kind:"stabilize"}                          resources.deathSaves reset, stable
//   {kind:"heroic_inspiration"}                 entity.heroicInspiration = true (the same field Rest.cpp's long-rest grant sets)
// Deliberately raw clamps with no resistance math and no override record -- these changes are already DM-resolved,
// not incoming damage to route through applyDamage/applyHealing/applyTempHp (Hitpoints.h), which is the wrong
// pipeline for a request that already says exactly what happens. Finishes with reconcileEntity, like every other
// mutator.
void applyRequestedChanges(CharacterDocument& character, const OrderedJson& changes, const ItemCatalog* items);

} // namespace grimoire
