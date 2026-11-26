#pragma once

#include "core/state/StateService.h"

namespace grimoire::state {

// The invariants that hold of any document whatever the game (ADR-009, the kernel boundary): it has an entity with a usable id, and a step does
// not change what the document is (its id or kind). What a number may be, hit points included, is the ruleset's to say: a game may use negative
// values, so the kernel forbids none.
void addKernelInvariants(StateService& service);

} // namespace grimoire::state
