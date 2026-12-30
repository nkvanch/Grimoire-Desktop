#pragma once
// What a player's device tells the DM of its character besides name, hit points and AC: the list the phone app sends (src/session/characterVitals.ts).
// The shared parity cases compare the two.
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/content/Items.h"

namespace grimoire {

OrderedJson characterVitals(const OrderedJson& entity, const OrderedJson& derived, const ItemCatalog* items);

}   // namespace grimoire
