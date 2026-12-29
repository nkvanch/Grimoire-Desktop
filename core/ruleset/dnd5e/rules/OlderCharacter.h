#pragma once

#include "core/ruleset/dnd5e/content/Items.h"

#include <string>

namespace grimoire {

// A character carries its own copy of what its class and species gave it. When the rules are corrected, the characters made before get the
// correction here, when they are opened: a count's formula, the choices of a second class, the later spells of a species, the spells of a
// subclass, and today's version of a trait whose old one spoke about the program or did not do what its text says. Each step changes only what
// is behind, so a second time changes nothing, and what the player took off (`takenOff`) stays off. The phone app's engine/olderCharacter.ts.
// True when something was changed; the caller reconciles.
bool correctOlderCharacter(OrderedJson& entity, const ItemCatalog& catalog);

// Whether a rules text holds words only a note about this program uses ("not modeled", "no engine hook"). A rules text is for the player, so
// none of the shipped ones may (tests/test_texts_are_rules.cpp).
bool speaksOfTheProgram(const std::string& text);

}   // namespace grimoire
