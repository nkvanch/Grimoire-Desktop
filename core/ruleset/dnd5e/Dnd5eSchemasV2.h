#pragma once

#include "core/schema/Mechanics.h"

#include <string>
#include <vector>

namespace grimoire {

// The target shapes ("v2") for races and classes, reached from the shipped v1 records by migration (Migration.h), never
// by editing a v1 record in place. What v2 changes, and nothing else:
//
//   class   health{hitDie, hpAbility?, startingHp?, hpPerLevel?}: the two HP members are a number or a formula
//           (`8 + con_modifier`), fixed by the author or supplied by a player choice; absent = the app's own HP rule applies.
//           casting[]: one entry per casting system, each with a stable id; its ability may be fixed or a player choice.
//           startingEquipment{fixed:[{item,qty}], packages, alternatives, wealth}. parentClass, entryRequirements and
//           multiclassEntryRequirements (a std.requirement tree). choices[]: the player choices the fields above point at.
//   race    size and languages are fixed-or-choice; parentRace, creatureType, ageMechanics, choices[].
//
// Everything v2 does not redesign (features, progression, drafts, provenance) is carried across unchanged as `opaque`,
// exactly as in v1, and unknown members are preserved.
//
// Reusable parts live under `std.` (an optional standard library, not the kernel): value_contract, choice, requirement.
//
//   std.value_contract  std.choice  std.requirement
//   dnd5e.class.v2 (+ .health .equipment .equipment_entry .equipment_package .equipment_alternative .casting)
//   dnd5e.race.v2
std::vector<SchemaDefinition> dnd5eV2Schemas();
Result<void> addDnd5eV2Schemas(SchemaRegistry& registry);

// "class" -> "dnd5e.class.v2"; empty for a type v2 does not cover (only race and class have a v2)
std::string dnd5eV2SchemaIdFor(const std::string& recordType);

// The requirement predicates the dnd5e schemas name (ability_score_at_least, level_at_least, has_feature, has_proficiency).
// The application has no evaluator for any of them yet, so each is registered ManualOnly: a person confirms it at the table,
// and none is ever run. A predicate that is not registered at all is refused (see Requirements.h).
Result<void> addDnd5eRequirementPredicates(MechanicRegistry& registry);

} // namespace grimoire
