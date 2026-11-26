#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/dice/Dice.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// What the phone app does at the end of every change (recomputeDerived), as far as it alters the character itself: resource maxima
// follow their upgrades and formulas, maximum hit points follow max-HP effects, proficiency lists and skill flags follow
// entitlements and effects, and the `derived` block is rewritten. Action cards are not regenerated here; the phone app rebuilds them
// the next time it loads or changes the character.
void reconcileEntity(CharacterDocument& character, const ItemCatalog* items = nullptr);
// Maximum hit points follow the character's own Constitution modifier, whatever changed it (an improvement, a feat, an item, a condition, a
// feature, an override; never a Wild Shape beast's): the book's rule, so by the change times the level, and current hit points by the same
// amount. The modifier the maximum reflects is kept as hp.conModApplied, the phone app's field (pipeline.ts followConModifier). A character
// saved without it is taken to reflect its base scores, own features and overrides, so an item it already wore is counted now.
// reconcileEntity calls this, so an old save is put right at its next change (the interface changes a document only through the state service).
void followConModifier(CharacterDocument& character, const ItemCatalog* items = nullptr);
// The Constitution modifier that counts toward hit points: the character's own, with a Wild Shape beast's set aside (and, for `withGear` false, without worn
// items and conditions). Every place that puts Constitution into hit points asks this, so a level taken or a recount made in a beast form agrees with the rest.
int ownConModifier(const CharacterDocument& character, const ItemCatalog* items, bool withGear = true);
// Ends the concentration the character holds, if any: the features the spell gave go, and the spell and its duration are cleared. The one place it is
// done (a long rest, casting another concentration spell, ending it by hand, a 2024 incapacitating condition).
void dropConcentration(OrderedJson& entity);

// Entitlement bookkeeping the leveling and choice code shares with the recompute.
// A character saved before entitlements existed is migrated once (its proficiency and spell lists become "manual" records), then a
// manually granted spell is attributed to the one class that has it on its list.
void initializeEntitlementInputs(OrderedJson& entity, const ItemCatalog* items);
// Rebuilds every resource maximum from its base value plus the active upgrade records; a spent amount is kept, never a recharge.
void recomputeResourceMaximums(OrderedJson& entity);

enum class RestKind {
    Short,
    Long,
};

struct HitDiceRecovery {
    int dieSize = 0;
    int recover = 0;
};

struct RestResult {
    bool changed = false;
    bool refused = false;   // a long rest needs a hit dice choice that was not supplied or was not legal
    std::string note;
};

// Half the character level (at least 1), or every die under the "restore all hit dice" house rule.
int hitDiceRecoveryBudget(const CharacterDocument& character, bool restoreAll = false);
// True only when 2 or more die sizes have expended dice and the budget cannot cover them all: a real choice.
bool hitDiceRecoveryNeedsAllocation(const CharacterDocument& character, bool restoreAll = false);

// The dice that can be spent right now, largest first, as the die sizes stored on the character.
std::vector<int> spendableHitDieSizes(const CharacterDocument& character);
// The faces a spend of this pool rolls, after any hit-die-tier effect.
int hitDieFaces(const CharacterDocument& character, std::optional<int> dieSize = std::nullopt, const ItemCatalog* items = nullptr);

RestResult takeRest(CharacterDocument& character, RestKind kind, const ItemCatalog* items = nullptr,
                    const std::optional<std::vector<HitDiceRecovery>>& allocation = std::nullopt, bool restoreAllHitDice = false);

// Spends one hit die with the number rolled at the table: heals roll + Constitution modifier (at least 1). `dieSize` is required
// when two or more sizes are spendable. Refuses (changed = false) when nothing can be spent, naming the restriction (blockedBy) when a person may overrule
// it: with none left of the die, overruled, the heal is rolled and what is left stays at none (it never goes below).
// `ownConstitution` (short_rest revision 2): the Constitution modifier is the character's own, as its hit point maximum reads it (ownConModifier, a
// DM's override included); false is revision 1 and the phone app's, the effects alone.
HpChange spendHitDie(CharacterDocument& character, int roll, std::optional<int> dieSize = std::nullopt, const ItemCatalog* items = nullptr,
                     const mechanics::OverruleSet& overrule = {}, bool ownConstitution = true);
// Spends one hit die without healing, for a player who applies the healing from physical dice.
HpChange discardHitDie(CharacterDocument& character, std::optional<int> dieSize = std::nullopt, const ItemCatalog* items = nullptr);

// "A new day begins": refills resources that recharge at dawn; "dawn:1d3" regains that many.
RestResult takeDawn(CharacterDocument& character, Rng& rng, const ItemCatalog* items = nullptr);

// A per-turn roll-based recharge, the classic "Recharge 5-6" convention: "turn:5-6" rolls a d6 at the start of a
// declared turn, and fully recharges the pool on a result in that inclusive range. Called alongside tickDurations
// from CharacterViewModel::endTurn() -- not merged into it, since this one needs an Rng and tickDurations doesn't.
RestResult tickTurnRecharge(CharacterDocument& character, Rng& rng, const ItemCatalog* items = nullptr);

}   // namespace grimoire
