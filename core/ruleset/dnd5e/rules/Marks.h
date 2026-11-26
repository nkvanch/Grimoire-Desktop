#pragma once

#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// A lasting mark on a target (engine gaps, Task 3): an ability puts a named effect on a creature ("Marked", "Cursed"). It is kept on the character
// as `trackedEffects`, through fights, rests of the other kind and closing the app, and is never removed except by its stated end or by the player.
// The table says who the target is and what happens; the app only remembers which effect is on whom and, if asked, adds up the damage the target takes.
//
// An end is one of: the end of a turn (the effect comes "due" and waits for the player to end it, as on the phone), a short rest, a long rest
// (`endsOn`), or nothing, the player ends it. A long rest also ends the effects timed by turn, since it starts the turn counter over.

// The marks as the sheet shows them: [{id, name, targetName, status: "active"|"due", endsText, recording, recordedDamage (when it records), note}].
OrderedJson marksOf(const OrderedJson& entity);

bool endMark(CharacterDocument& character, const std::string& id);
// Names (or renames) the target; the name is trimmed. False for an unknown mark.
bool setMarkTarget(CharacterDocument& character, const std::string& id, const std::string& targetName);
// Adds damage the target took to a mark that is adding it up. False when the amount is not above zero, the mark is unknown, does not add up damage,
// or its window for adding has closed.
bool addMarkDamage(CharacterDocument& character, const std::string& id, int amount);

// Ends what a rest ends; the caller recomputes.
void endMarksAtRest(OrderedJson& entity, bool longRest);

} // namespace grimoire
