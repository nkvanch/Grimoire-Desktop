#pragma once

#include "core/schema/RulesetDeclaration.h"

#include <vector>

namespace grimoire {

// The application's composition root for rulesets: the D&D 5e editions it ships, the other games a record can be tagged with, then any
// declared as data (`userDeclarations`, JSON documents). A declaration that cannot be used, or that repeats a shipped id, is left out; a
// shipped ruleset cannot be replaced by data.
// The kind of record that declares a ruleset: stored in the library and carried in a package's genericDefinitions. Its JSON is a RulesetDeclaration.
inline const char* const kRulesetRecordType = "ruleset";

RulesetCatalog buildAppRulesetCatalog(const std::vector<OrderedJson>& userDeclarations);

} // namespace grimoire
