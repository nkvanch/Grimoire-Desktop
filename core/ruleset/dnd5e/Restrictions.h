#pragma once

namespace grimoire {

// The restrictions of the 5e rules that a person may overrule (core/mechanics/Overrule.h): each is a hard stop with a meaning for "go ahead anyway". What going
// ahead costs is stated with each. A stop that has no such meaning (a character who is dead, a spell that is not there, a resource that does not exist) is not
// one of these: there is nothing to go ahead with.
namespace restriction {

// the turn's action, bonus action or reaction is already spent (or the one an ability also needs): the ability is used, the slot stays spent
constexpr const char* kActionEconomy = "dnd5e.action_economy";
// no spell slot of the level is left: the spell is cast and no slot is spent
constexpr const char* kNoSpellSlot = "dnd5e.no_spell_slot";
// not enough of an ability's resource (an Action Surge, a rage, a ki point): the ability is used and what is left is spent, never below none
constexpr const char* kNoResource = "dnd5e.no_resource";
// no way of paying for any of an ability's options is left
constexpr const char* kNoPayment = "dnd5e.no_payment";
// at 0 hit points or otherwise unable to act: the ability is used
constexpr const char* kIncapacitated = "dnd5e.incapacitated";
// a spell the character has but has not prepared: it is cast
constexpr const char* kNotPrepared = "dnd5e.not_prepared";
// already attuned to as many items as a character may be: one more is attuned
constexpr const char* kAttunementFull = "dnd5e.attunement_full";
// the abilities a new class asks for are short: the class is taken
constexpr const char* kMulticlassRequirements = "dnd5e.multiclass_requirements";
// the Attack action has no attacks left: one more is made
constexpr const char* kNoAttacksLeft = "dnd5e.no_attacks_left";
// a pool option's prerequisites are not met: the option is taken
constexpr const char* kPrerequisites = "dnd5e.prerequisites";
// already in a beast form: the new form replaces the one being worn, and the use is spent as for any form
constexpr const char* kAlreadyInForm = "dnd5e.already_in_form";
// no hit die of the kind is left: the die is spent anyway, the heal is rolled, and what is left stays at none
constexpr const char* kNoHitDice = "dnd5e.no_hit_dice";
// an improvement would take an ability past the table's cap (decision 10 of 2026-11-25): the improvement is taken in full, past the cap, for it
// alone; the +2 in all still holds
constexpr const char* kAbilityCap = "dnd5e.ability_cap";
// a beast form past a Druid's limits (its Challenge Rating, a swimming or flying speed the level does not yet allow; decision 10 of 2026-11-25): the form
// is taken and the use spent as usual. Only the limits: what is not a 2014 beast form is still refused
constexpr const char* kBeastFormLimit = "dnd5e.beast_form_limit";
// more spells prepared from a class's list than its allowance (2026-11-15, the person's "Prepare anyway"): they are all prepared, and the count shows over
constexpr const char* kPreparedLimit = "dnd5e.prepared_limit";

}   // namespace restriction
}   // namespace grimoire
