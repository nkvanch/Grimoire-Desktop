#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/mechanics/Overrule.h"
#include "core/ruleset/dnd5e/rules/SpellSlots.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// ── casting contexts (src/engine/actionCards.ts) ───────────────────────────────────────────────────────────────────────────
// Where a character's access to a spell comes from, with that source's own preparation policy, ability and legality. A cast is
// always made through exactly one of them.
struct CastingContext {
    std::string contextKey;
    std::string sourceKind;    // class, subclass, race, feat, feature, item, manual, ...
    std::string sourceId;      // empty when absent
    std::string classId;       // empty when absent
    std::string preparationPolicy;
    std::string castingAbility;
    bool legal = false;
    bool hasRitualFlags = false;
    bool ritualEligible = false;
    bool ritualLegal = false;
    bool unresolvedLegacy = false;
    bool explicitAbility = false;
    bool fromGrantEffect = false;   // a grant_spell effect on a feature (those carry explicitAbility in the stored shape)

    OrderedJson toJson() const;   // the shape the phone app stores on a card
};

std::vector<CastingContext> resolveSpellCastingContexts(const OrderedJson& entity, const std::string& spellId, const ItemCatalog* catalog);
std::vector<CastingContext> collapseDistinctCastingContexts(const std::vector<CastingContext>& contexts);
CastingContext selectSpellCastingContext(const OrderedJson& entity, const std::string& spellId, const ItemCatalog* catalog);
bool isSpellPreparationLegal(const OrderedJson& entity, const std::string& spellId, const ItemCatalog* catalog);

// ── cards ───────────────────────────────────────────────────────────────────────────────────────────────────────────────
// One entry per thing a character can do: an ability, an item's attack, an unarmed strike, a spell. The members mirror the phone
// app's ActionCard (featureId, name, cardType, activation, resourceCost, available, unavailableReason, the overridable flags, the
// selected casting context and the distinct alternatives, sourceKind/sourceId, isWeaponAttack), plus a short `summary` and the
// content `description` for display. A card whose effect the native app does not do yet (a transform) is refused when it is used,
// before anything is spent, not half applied.
struct CardSet {
    std::vector<OrderedJson> cards;
    std::vector<std::string> notes;   // things that could not be reflected (the character's own caveats)
};

// `largeWeaponDiceRule` is the table's house rule (EffectiveRules::largeCreatureWeaponDice): on, a Large or bigger creature's weapon attack
// cards show double the dice, as the phone app's do. Weapon attacks only: never a spell, a feature's damage or an unarmed strike.
CardSet generateActionCards(const CharacterDocument& character, const ItemCatalog* catalog, bool largeWeaponDiceRule = false);

// "1d8" -> "2d8": every dice group in the text has its count doubled and nothing else changes (actionCards.ts doubleDice).
std::string doubleDice(const std::string& text);

// The dice an attack is shown with: doubled for a weapon when the rule applies, never for the unarmed strike (whose die, a Monk's say, is
// not a weapon's). `attack` is one entry of a character's derived attack bonuses.
std::string attackDiceFor(const OrderedJson& attack, bool doubleWeaponDice);
// What an attack's damageDieRule ("reroll_1_2", "min_3": Great Weapon Fighting, 2014 and 2024) tells the person rolling; empty for no rule. The app
// rolls no dice, so the attack list and the weapon's card say this instead of doing it.
std::string damageDieRuleNote(const std::string& rule);

// Large or bigger, by the subspecies' size, else the species', else the one feature that says so (the phone app's isLargeCreature, which
// reads only "Large"; the house rule says "Large or bigger", so Huge and Gargantuan count here). No content to look in means no.
bool isLargeCreature(const OrderedJson& entity, const ItemCatalog* catalog);

// ── using a card (src/engine/actionUse.ts applyActionCardUse) ──────────────────────────────────────────────────────────────

struct CardUse {
    std::string featureId;
    std::string sourceId;                       // the item instance for an item card, empty otherwise
    std::optional<std::string> optionId;        // one of activation.options
    std::optional<SlotOption> payment;          // which slot pays, when more than one could
    std::optional<std::string> contextKey;      // "cast as": the casting context to use
    // what the person chose to go ahead past (core/mechanics/Overrule.h, the ids in core/ruleset/dnd5e/Restrictions.h): cast with no slot, use what is spent, use at
    // 0 hit points, cast what is not prepared, use a turn's action twice. Nothing is overruled that is not named.
    mechanics::OverruleSet overrule;
    bool bypassSpellPreparation = false;   // "Cast anyway"; the same as overruling dnd5e.not_prepared (kept for the phone comparisons)
    bool bypassIncapacitated = false;   // "Use anyway"; the same as overruling dnd5e.incapacitated
    bool ritual = false;
    std::optional<std::string> attackSequenceId;
    // the table's death save rule (EffectiveRules::deathSavesPersist): healing done by the card keeps the failures, like any other healing
    bool deathSavesPersist = false;
};

struct [[nodiscard]] CardUseResult {
    bool used = false;
    std::string note;
    // when it was not used: every restriction that stands and that could be overruled (empty when something stands that cannot be, or nothing did)
    std::vector<mechanics::Restriction> blockedBy;
    // when it was used: the restrictions that were in the way and were overruled
    std::vector<mechanics::Restriction> overruled;
};

CardUseResult useActionCard(CharacterDocument& character, const CardUse& use, const ItemCatalog* catalog);

// Clears every action-economy slot for a new turn: the 3 standard ones (actionUsed/bonusActionUsed/reactionUsed)
// and every author-named one under turnState.custom (Ainz's Staff, a legendary-action-style ability, ...) --
// whichever exist, not a fixed list of 3. Called from CharacterViewModel::endTurn() alongside tickDurations/
// tickTurnRecharge; nothing reset this before, so a used action/bonus action/reaction stayed used forever.
void resetTurnEconomy(OrderedJson& entity);

// Starts, ticks and ends concentration on a spell by hand (combat.ts).
bool endConcentration(CharacterDocument& character, const ItemCatalog* catalog);

// conditions.ts applyCondition / removeCondition on the bare entity (no recompute: the caller reconciles). `features` are the condition's
// own mechanical features; `duration` is null or {unit, remaining}.
void applyConditionTo(OrderedJson& entity, const std::string& conditionId, const std::string& sourceId, const OrderedJson& features,
                      const OrderedJson& duration);
void removeConditionFrom(OrderedJson& entity, const std::string& conditionId);

}   // namespace grimoire
