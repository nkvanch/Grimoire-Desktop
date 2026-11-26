#pragma once

#include "core/schema/Mechanics.h"

#include <string>
#include <vector>

namespace grimoire {

// A requirement is a tree (std.requirement): a node names a predicate, or combines its children, or both. Nothing here
// runs a predicate the engine has not registered: the whole tree is vetted first, and a predicate that is unknown, malformed
// or given bad parameters refuses the evaluation before any predicate has run. A predicate registered as manual is never
// run: it comes back as something a person has to confirm.
//
// The place a predicate may appear is the mechanic kind "requirement_predicate"; an Automatic predicate is trusted C++
// registered with the mechanic registry and reports its answer as trace["met"] (true or false) in a Completed outcome.
inline const char* const kRequirementPredicateKind = "requirement_predicate";

enum class RequirementStatus {
    Met,
    NotMet,
    NeedsConfirmation,   // at least one predicate is table-resolved and nothing else decides the result
};

struct [[nodiscard]] RequirementResult {
    RequirementStatus status = RequirementStatus::Met;
    std::vector<std::string> pending;   // what a person has to confirm: "entry.children[1]: Must have met the baron"
};

Result<RequirementResult> evaluateRequirement(const OrderedJson& tree, const MechanicRegistry& mechanics, const MechanicContext& context);

} // namespace grimoire
