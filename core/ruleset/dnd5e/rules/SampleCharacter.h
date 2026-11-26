#pragma once
// The welcome's sample character (D5; the phone's src/engine/demoCharacter.ts): built by the engine, never written by hand, so it stays valid
// as the rules change.
#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/rules/Creation.h"

#include <cstdint>

namespace grimoire {

// A level-3 Human Fighter with the Acolyte background, "Aria Stonewall", id "demo-" + nowMs in base 36, ruleset dnd5e-2014, scores
// str 15 dex 14 con 14 int 10 wis 12 cha 8, alignment "Lawful Neutral". Each unresolved skill or equipment choice with a pool of at least `count`
// options gets the first `count`; the rest (subclass, fighting style, ...) stay for the player. Without the SRD 5.1 content: an error.
CreationResult buildSampleCharacter(IdSource& ids, const ItemCatalog& catalog, const LevelRules& rules, int64_t nowMs);

} // namespace grimoire
