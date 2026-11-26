#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"

#include <optional>
#include <string>

namespace grimoire {

// A monster template (a stat block record) as a live character the engine can run on (src/engine/monsterFactory.ts spawnMonster):
// hit points at the printed average, its features switched on, a "Recharge N-6" clause turned into a pool with a cost, printed skill
// bonuses folded in, then the end-of-change recompute.
CharacterDocument spawnMonster(const OrderedJson& monster, const ItemCatalog* catalog, const std::string& id = "monster");

} // namespace grimoire
