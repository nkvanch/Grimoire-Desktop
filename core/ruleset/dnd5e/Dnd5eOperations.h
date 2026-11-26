#pragma once

#include "core/state/DependencyLock.h"

namespace grimoire {

// The executable operations of D&D 5e that a character's outcome depends on, each with a stable identifier and a revision (ADR-005). A change in
// what one of them does is a new revision, and tests/test_pinning_dnd5e.cpp holds a fingerprint of each pure one's results so that a change cannot
// pass unnoticed. The revisions stand in Dnd5eOperations.cpp (some are past 1), and docs/architecture/REVISION_PINNING.md says when one is raised.
OperationRegistry dnd5eOperations();

} // namespace grimoire
