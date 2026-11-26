#pragma once

#include "core/state/StateService.h"

namespace grimoire {

// D&D 5e's constraints on a character document, for the state service (ADR-009, the ruleset boundary). A step may not leave a character
// with a problem it did not have: hit points between zero and the maximum, temporary hit points and coins and quantities not negative, hit dice
// and spell slots and limited-use resources between zero and their totals, death saves from zero to three, ability scores at least 1 (the upper limit is the table's own house rule), and a
// level of zero to twenty that agrees with the classes. A character that already breaks one of these (it came that way) can still be edited in
// ways that do not add a problem.
void addDnd5eStateRules(state::StateService& service);

// Everything the application validates a character step against: the kernel's invariants and D&D 5e's constraints.
void installStateValidation(state::StateService& service);

}   // namespace grimoire
