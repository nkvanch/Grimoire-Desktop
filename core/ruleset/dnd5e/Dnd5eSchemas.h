#pragma once

#include "core/schema/SchemaRegistry.h"

#include <string>
#include <vector>

namespace grimoire {

// The shipped record shapes of the built-in content types, written down as schemas ("v1"). They describe what the app
// already produces and reads today -- homebrew drafts compiled by core/homebrew and the official packs alike -- so that
// every existing record validates unchanged. The compiled parts this work does not redesign (feature records, progression
// entries, drafts) are `opaque`: kept exactly, never interpreted. Every v1 schema preserves members it does not list.
//
// Built from the key sets actually present in tests/fixtures/parity/cases.json and both SRD packs: only a few keys are
// required, and homebrew and official records use different optional ones.
//
//   dnd5e.race.v1  dnd5e.subrace.v1  dnd5e.class.v1  dnd5e.subclass.v1  dnd5e.background.v1
//   dnd5e.item.v1  dnd5e.spell.v1  dnd5e.feat.v1  dnd5e.feature.v1  dnd5e.monster.v1  dnd5e.condition.v1  dnd5e.spellList.v1
// (MIG-016: all twelve built-in categories are described as data; a standalone feature is a bare feat, so its schema is the feat's). The first five were
// measured on the phone app's compiled records and both SRD packs, and the other seven on the same.
std::vector<SchemaDefinition> dnd5eV1Schemas();
Result<void> addDnd5eV1Schemas(SchemaRegistry& registry);

// "race" -> "dnd5e.race.v1"; empty for a type this set does not cover
std::string dnd5eV1SchemaIdFor(const std::string& recordType);

} // namespace grimoire
