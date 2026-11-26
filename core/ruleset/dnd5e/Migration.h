#pragma once

#include "core/schema/Result.h"
#include "core/schema/Schema.h"

#include <string>

namespace grimoire {

// Moves a shipped (v1) race or class record to the v2 shape (Dnd5eSchemasV2.h) and back. Both directions are explicit and
// total: they either produce a record that means exactly what the input meant, or they refuse with the reason. Nothing is
// guessed, dropped or defaulted silently.
//
// Up (v1 -> v2):
//   class  hitDie (and hpAbility) -> health. startingHp and hpPerLevel are NOT created: the app derives a class's hit points
//          from the die and the campaign's hit-point mode (core/ruleset/dnd5e/rules/Leveling.cpp), so a migrated class must not claim a
//          fixed gain it never had. The flat spellcasting members -> one `casting` entry with the id "primary"; a list of
//          allowed abilities becomes a player choice "primary.ability". startingEquipment (a list of item ids) ->
//          startingEquipment.fixed with quantity 1 each.
//   race   size -> {"fixed": size}; languages -> {"fixed": [...]}.
//   Every other member, known or not, is carried across unchanged and in its place.
//   Refused: a member that would be overwritten by a v2 name, a value outside the v2 vocabulary, and a v1 record that
//   states both a fixed casting ability and a list of allowed ones (which of the two wins is not recorded anywhere).
//
// Down (v2 -> v1) is defined only for content that uses nothing v1 cannot hold: formula or fixed HP members, several casting
// systems or one not named "primary", equipment beyond a plain list, a parent, requirements, player-chosen size or
// languages, creature type, age mechanics. Anything else is refused with a message naming what blocks it.
//
// Only "race" and "class" have a v2.
Result<OrderedJson> migrateToV2(const std::string& recordType, const OrderedJson& v1);
Result<OrderedJson> downgradeToV1(const std::string& recordType, const OrderedJson& v2);

} // namespace grimoire
