#pragma once

#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// The revision of `dnd5e.level_up` and `dnd5e.character_creation` from which these choices are filled in. A character pinned to revision 1 of
// level_up goes on without them until it is upgraded (ADR-005: what a character was resolved with is not changed under it).
constexpr int kSpellGapFillRevision = 2;
// The revision of `dnd5e.character_creation` from which a new character has no hit points before its first level, so that it is not given ten it should not
// have. Revisions 1 and 2 are still run, with the phone app's placeholder of 10, for what was made so (and to compare with that app).
constexpr int kHitPointStartRevision = 3;
// The revision of `dnd5e.level_up` from which a character begins a new class only when its abilities meet the requirement of every class it would then hold
// (MulticlassRules, CRE-01). A character pinned to revision 1 or 2 goes on without the requirement until it is upgraded.
constexpr int kMulticlassPrerequisiteRevision = 3;
// The revision of `dnd5e.level_up` from which a 2024 half caster's (Paladin, Ranger) levels count half rounded up toward multiclass spell slots, as SRD
// 5.2.1 says; before it they round down as SRD 5.1's do. A character pinned to an earlier revision keeps rounding down.
constexpr int kHalfCasterRoundUpRevision = 4;
// The revision of `dnd5e.level_up` from which a multiclass character with only one class that casts (Pact Magic aside) has that class's own spell slots at
// its own level, as SRD 5.1 and 5.2.1 say (Multiclassing, Spell Slots); before it the combined table was used for any two classes.
constexpr int kSoleCasterOwnTableRevision = 5;
// The revision of `dnd5e.apply_damage` and `dnd5e.wild_shape_damage` from which a flat reduction is taken before resistance or vulnerability, and in a
// beast form too, as the SRD orders it. Before it (and in the phone app) the reduction came after the halving, and a form took none.
constexpr int kDamageReductionFirstRevision = 2;
// The revision of `dnd5e.ability_score_improvement` from which an improvement is held to the SRD's +2 to one or +1 to two (more in all, or a negative
// amount, is refused) and one that would raise nothing is refused instead of being used up. Before it, and in the phone app, both were taken.
constexpr int kAsiCheckedRevision = 2;
// The revision of `dnd5e.ability_score_improvement` from which an increase that would go past the ability cap is asked about (refused naming the cap,
// which a person may overrule for that improvement: decision 10 of 2026-11-25), not trimmed to the cap as revision 2 and the phone app before did.
constexpr int kAsiCapAskedRevision = 3;
// The revision of `dnd5e.short_rest` from which a spent hit die heals with the character's own Constitution modifier as the hit point maximum counts it
// (a DM's override of Constitution included; hp.conModApplied). Before it the effects alone were read, overrides left out.
constexpr int kHitDieOwnConRevision = 2;
// The revision of `dnd5e.long_rest` from which a long rest gives back every spent Hit Point Die where the edition says so (SRD 5.2.1; the 2024 rules
// block's `longRestRestoresAllHitDice`); before it half the level, as SRD 5.1 has it, unless a house rule said all.
constexpr int kLongRestAllHitDiceRevision = 2;

// The spell choices a 2014 (SRD 5.1) class gives at a class level that its content record does not carry (CRE-05).
//
// Why this exists: the shipped SRD 5.1 pack leaves some of these out, so that a cleric or a druid is never offered a cantrip, a wizard gets no new
// cantrip at the fourth and tenth level, and a warlock gets no new spell known from the eleventh level on. The phone app, which makes the pack, has
// the same holes and covers the first level with a constant of its own (SPELLS_AT_L1). The packs are signed and made there, so this is a stop-gap
// held in the ruleset (docs/architecture/DECISIONS.md, ADR-011), not a second source of truth: a level is filled only when the class record has no
// spell choice of that kind at that level, so a pack that is corrected takes over with nothing to remove here, and a record is never overridden.
//
// `entry` is the class's own progression entry for `classLevel` (choices as the record carries them). Returns the choices to add, in the same
// shape the record uses (`id`, `prompt`, `kind` "spell", `count`, `pool` "all", `required`, `resolved`), or an empty array. Only the seven 2014 SRD
// spellcasting classes are covered, and only for the spells they pick: cantrips, spells known, the wizard's spellbook. A class that prepares from its
// whole list (cleric, druid, paladin) picks no spells, only cantrips.
OrderedJson dnd5eMissingSpellChoices(const std::string& classId, int classLevel, const OrderedJson& entry);

} // namespace grimoire
