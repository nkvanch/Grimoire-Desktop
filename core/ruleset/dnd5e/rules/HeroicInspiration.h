#pragma once

#include "core/io/CharacterDocument.h"

namespace grimoire {

// Heroic Inspiration (2024 rules, System Reference Document 5.2.1), as the phone app has it (src/engine/heroicInspiration.ts): a character holds
// it or not (`heroicInspiration`, a bool, never a counted resource), expends it to reroll a die, or gives it to another player's character. A
// character can never hold more than one: gaining it while holding it changes nothing, and that one is lost unless given away.

bool hasHeroicInspiration(const OrderedJson& entity);

struct InspirationGain {
    bool changed = false;    // the character now holds it and did not before
    bool overflow = false;   // it already held one: this one is lost unless given to a player character who lacks it
};
InspirationGain gainHeroicInspiration(CharacterDocument& character);

// Expends it (a reroll, or handed to another player). False, and nothing changes, when there is none.
bool spendHeroicInspiration(CharacterDocument& character);

// The sheet shows the control for a 2024 character, and for anyone who holds it.
bool showsHeroicInspiration(const OrderedJson& entity);

// A feature (Human's Resourceful) restores it on every long rest: an effect targeting "heroic_inspiration_on_long_rest", set, truthy.
bool grantsHeroicInspirationOnLongRest(const OrderedJson& entity);

} // namespace grimoire
