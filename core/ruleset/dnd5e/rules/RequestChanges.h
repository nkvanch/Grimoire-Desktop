#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// Applying a DM's change request once a joined player has accepted or modified it (G21 part 2a; src/session/
// entityAdapter.ts's applyChangesToEntity). `changes` is the wire's CharacterChange[] -- SessionHost's own
// validChanges already checked its shape before the request was ever created, so this does not re-validate it,
// only applies what it finds. Each entry is one of:
//   {kind:"hp", delta}                         a hit or a heal as on the sheet (Hitpoints.h): temporary hit points and a beast form go
//                                              first, damage at 0 fails a death save, healing ends the saves
//   {kind:"max_hp", delta}                      resources.hp.maximum += delta (floor 1), current re-clamped
//   {kind:"temp_hp", amount}                    resources.hp.temp = max(existing, amount) -- 5e temp HP never stacks
//   {kind:"ability", ability, delta}            stats[ability] += delta, floor 1
//   {kind:"exhaustion", delta}                  conditionMonitor.exhaustion += delta, clamped to [0, 6]
//   {kind:"condition_add", conditionId}         applyCondition (Sheet.h)
//   {kind:"condition_remove", conditionId}      removeCondition (Sheet.h)
//   {kind:"concentration_break"}                endConcentration (Cards.h)
//   {kind:"stabilize"}                          resources.deathSaves reset, stable
//   {kind:"heroic_inspiration"}                 entity.heroicInspiration = true (the same field Rest.cpp's long-rest grant sets)
// No resistance math and no override record: the DM's side has already taken the defenses off, so a hit carries no damage type.
// Finishes with reconcileEntity, like every other mutator. Returns what a hit leaves for the table to do (HpChange::reminder); empty: nothing.
std::string applyRequestedChanges(CharacterDocument& character, const OrderedJson& changes, const ItemCatalog* items, bool deathSavesPersist = false);

} // namespace grimoire
