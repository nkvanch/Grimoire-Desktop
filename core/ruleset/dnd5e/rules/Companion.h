#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"

#include <string>
#include <vector>

namespace grimoire {

// A player-owned companion (a creature a class feature lets a character summon) — src/content/companions/index.ts,
// src/engine/companion.ts. Mobile models a companion as a second linked Entity; this native port deliberately models it as an
// EMBEDDED OVERLAY on the owner's own entity instead (entity["companionState"]), the same way Wild Shape already overlays a beast
// form onto one entity rather than creating a second one (core/ruleset/dnd5e/rules/WildShape.h). See the Phase 6 plan for why, and for the
// disclosed consequences (no standalone companion sheet, no independent turn entry, single companion slot).
//
// Mobile's own companion.ts says plainly that neither companion attack has a real to-hit/save-DC mechanism behind it — the dice are
// real, the to-hit/DC math is added by hand at the table. That is ported as-is, not "fixed": this struct has no to-hit field at all.
struct CompanionAttack {
    std::string name;
    std::string damageDice;
    std::string damageType;
};

struct CompanionTemplate {
    std::string id;
    std::string grantFeatureId;  // the owner feature id that unlocks summoning it
    std::string name;
    int ac = 0;
    std::vector<std::string> immunities;   // damage types the companion takes no damage from
    int hpBase = 0;
    int hpPerOwnerLevel = 0;
    int speed = 0;
    std::vector<CompanionAttack> attacks;
};

const std::vector<CompanionTemplate>& companionTemplates();

// The one template the character's active features unlock, or nullptr. At most one of the three ever applies to a real
// character (no class grants two of these features), so this is singular, not a list.
const CompanionTemplate* eligibleCompanionTemplate(const OrderedJson& entity);

// Creates entity["companionState"]; refuses (false, untouched) when there is no eligible template or one is already active.
bool summonCompanion(CharacterDocument& character, const ItemCatalog* items);
// Nulls companionState (never erases it — every reader here guards is_object() first, matching wildShapeState's convention).
// Refuses (false) when no companion is active.
bool dismissCompanion(CharacterDocument& character, const ItemCatalog* items);

// Called from reconcileEntity, unconditionally, a no-op when no companion is active: recomputes hpMax from the OWNER's current
// level and rescales current hp down to it if it shrank, never a free heal when it grows (companion.ts:61-90's syncCompanionFromOwner).
void syncCompanionFromOwner(OrderedJson& entity, int ownerLevel);

// A companion takes damage and falls (is destroyed) at 0 hit points -- no overflow onto the owner's own hit points and no death
// saves, since none of the 3 templates define any: it is a separate creature, not the owner's own body (contrast Wild Shape,
// where overflow damage lands on the character underneath). Immune damage types are refused outright (note set, nothing changes).
HpChange applyCompanionDamage(CharacterDocument& character, int amount, const std::string& damageType, const ItemCatalog* items);
HpChange healCompanion(CharacterDocument& character, int amount);

} // namespace grimoire
