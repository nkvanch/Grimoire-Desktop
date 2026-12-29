#pragma once

#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/mechanics/Overrule.h"

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace grimoire {

// Resolving the choices a character has pending (src/engine/leveling.ts): a class or species offers a pick, the character holds it as
// a pending choice, and one of these functions takes the pick. Every function leaves the character untouched when it refuses and
// ends with the same recompute the phone app runs after every change.
//
// Not covered yet (refused with a note): a plain spell pick or pool option can be re-picked after the fact (replaceSpellChoiceSelection,
// replacePoolOption below), but a background or subclass swap, a repeatable feature-pool option taken with a target, and
// picking a tool or language from the full catalog when the choice is not a short list cannot.

// A choice the app makes by itself: its pool holds exactly as many options as it asks for (never an ability score improvement, a feat or a spell).
bool canAutoResolve(const OrderedJson& choice);

struct [[nodiscard]] ChoiceResult {
    bool done = false;
    std::string note;
    std::vector<mechanics::Restriction> blockedBy;   // when nothing was done: what stood in the way that a person may overrule
    std::vector<mechanics::Restriction> overruled;   // when it was done: what was in the way and was overruled
};

// Choices with a literal list of options: skills, starting equipment, the casting ability (resolveChoice). `selections` are option ids.
// An equipment option can itself carry an itemFilter (e.g. "two martial weapons": choose N items matching a constraint rather than a
// fixed id list) — those are NOT resolved here. Mirroring mobile's own split (src/engine/leveling.ts's STARTING-EQUIPMENT-1 comment:
// resolveChoice's `selections: string[]` contract deliberately isn't extended for this, to avoid risking every other choice kind it
// already serves), they go through resolveEquipmentChoice below instead.
// A skill choice whose class list the background has already covered (the table's skillOverlapMode, from EffectiveRules): under
// "replacement" it also takes `repl_<skill>` selections, skills from outside the list that the character does not have, as many as the
// list is short; under "warn" it takes only the list, a pick padded with a skill already held being how fewer picks are accepted.
ChoiceResult resolveChoice(CharacterDocument& character, IdSource& ids, const std::string& choiceId, const std::vector<std::string>& selections,
                           const ItemCatalog& catalog, const std::string& skillOverlapMode = "replacement");

// An equipment option that itself carries an itemFilter (mobile's resolveEquipmentChoice, exact_options/bundle_options style only —
// the top-level filtered_item style, with no pool at all, is not used by any current content and is not implemented). `itemIds` are
// validated against the option's constraint via the catalog regardless of what the caller sent. Stores `selections` on the pending
// choice as `[optionId, ...itemIds]`, matching mobile's exact combined shape.
ChoiceResult resolveEquipmentChoice(CharacterDocument& character, IdSource& ids, const std::string& choiceId, const std::string& optionId,
                                    const std::vector<std::string>& itemIds, const ItemCatalog& catalog);

// Giving an equipment choice up, and taking it back (CRE-10; the phone's "No item / Skip this choice" and its reopen). A skipped choice counts as made with
// nothing granted. Reopening takes away exactly what the choice recorded giving (the items by their instance, wherever they have since been moved, and the gold)
// and leaves it waiting again; it is refused for a choice that is waiting, that is not equipment, or that also granted something other than items.
// skipRemainingEquipment skips every equipment choice still waiting, and is refused when none is.
ChoiceResult skipEquipmentChoice(CharacterDocument& character, const std::string& choiceId, const ItemCatalog& catalog);
ChoiceResult reopenEquipmentChoice(CharacterDocument& character, const std::string& choiceId, const ItemCatalog& catalog);
ChoiceResult skipRemainingEquipment(CharacterDocument& character, const ItemCatalog& catalog);

// A feature pool: each picked option grants its own feature (maneuvers, fighting styles, invocations, ...). An option whose prerequisites are not met is
// refused naming the restriction (blockedBy); overruled, it is taken (core/ruleset/dnd5e/Restrictions.h, kPrerequisites).
ChoiceResult applyPoolChoice(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& selections, const ItemCatalog& catalog,
                             const mechanics::OverruleSet& overrule = {});
// The cap an improvement needs to be taken in full: the highest score it would give (an ability named twice counted once, with both). What
// "Raise the cap to N" offers (decision 1, widened).
int abilityCapNeeded(const CharacterDocument& character, const std::vector<std::pair<std::string, int>>& increases, const ItemCatalog& catalog);

// Every currently-held pool option (from any resolved choice) whose own `requires` names `optionId` via a
// has_option entry, by label — src/engine/leveling.ts's dependentsOf. Used to refuse a swap that would leave
// something else without its prerequisite.
std::vector<std::string> dependentsOf(const OrderedJson& entity, const std::string& optionId);

// A point-budget choice (engine gaps, Task 4): a budget of points spent in steps on named entries, each step costing `costPerStep`, each entry taking at
// most its own `max` steps and granting its feature (and its pool, if it has one) when it has at least one. `selections` are "<entry>:<steps>". The point-allocation
// mechanic judges the budget; `spendAll` also refuses points left over. The steps bought are the formula variables points.<choice id>.<entry id>. A choice
// already made can be spent again only when its definition says it may be changed (a `replace` rule): what the first spending granted is taken back first.
ChoiceResult applyAllocation(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& selections, const ItemCatalog& catalog);

// Swaps a resolved feature_pool choice's already-held option for another from the same choice's pool (G06;
// src/engine/leveling.ts's replacePoolOption) — Fighting Style, Metamagic, Eldritch Invocations and similar.
// Refuses unless: the choice is resolved and its own definition carries a `replace` rule; oldOptionId is one of
// its current selections; newOptionId is in the pool, has a grantable Feature value, and isn't already held
// anywhere; no other held option depends on oldOptionId (dependentsOf); and newOptionId's own prerequisites are
// still met once oldOptionId is gone. A targeted option (taken "for a target", e.g. an Origin-feat pick) is
// refused — applyPoolChoice doesn't grant those yet either, so there's nothing to swap.
// The new option's prerequisites are a restriction a person may overrule; another option that depends on the old one is not (something holds on to it).
ChoiceResult replacePoolOption(CharacterDocument& character, const std::string& choiceId, const std::string& oldOptionId, const std::string& newOptionId,
                               const ItemCatalog& catalog, const mechanics::OverruleSet& overrule = {});

// The swap candidates for a replaceable pool choice's option, for a window: every pool option not already held
// anywhere, each with its own unmet prerequisites by label (empty: pickable right now) -- [{id, label, unmet:[...], blockedBy:[{id, reason}]}].
// blockedBy is present when something is unmet: the restriction a person may overrule to take it anyway.
// Read-only; applies nothing.
OrderedJson poolOptionCandidates(const CharacterDocument& character, const std::string& choiceId, const std::string& oldOptionId, const ItemCatalog& catalog);

// An ability score improvement: `increases` in the order given, each limited by the headroom under `maxAbilityScore`
// (none = no cap). Raising Constitution moves the hit point maximum by one per level for each point of modifier gained.
// `checked` (revision 2): +2 to one or +1 to two, so more than 2 in all or a negative amount is refused; and an improvement that would raise
// nothing (every ability named at the cap) is refused, the choice left open. false is revision 1: both are taken.
// `askPastCap` (revision 3): an increase that would go past the cap is refused naming kAbilityCap (decision 10), and `overrule` holding it takes the
// increase in full; false (revisions 1 and 2, and the phone app before): an increase is trimmed to the cap.
ChoiceResult applyAsi(CharacterDocument& character, const std::string& choiceId, const std::vector<std::pair<std::string, int>>& increases,
                      std::optional<int> maxAbilityScore, const ItemCatalog& catalog, bool checked = true, bool askPastCap = true,
                      const mechanics::OverruleSet& overrule = {});

// A feat taken in place of an improvement. `ability` is the ability a feat with a fixed-amount choice raises; `skills` maps a pick id of
// a skill-granting feat to the skill chosen for it.
struct FeatPick {
    std::string featId;
    std::string ability;
    std::map<std::string, std::string> skills;
};
// `featsEnabled` is the table's rule (EffectiveRules): false refuses a feat from any choice.
ChoiceResult applyFeat(CharacterDocument& character, const std::string& choiceId, const FeatPick& pick, std::optional<int> maxAbilityScore,
                       const ItemCatalog& catalog, bool featsEnabled = true);

// The spells a spell choice offers, as [{id, label, detail}]: a choice with its own pool rules offers what its filter names; any other draws
// on the class's list, the class's chosen source (another class's list, or a spell list the person made), or `activeListId` when the
// player picked a spell list for this choice (empty: none), plus the spells effects add, at the levels the choice and the character's
// slots allow, minus what the character already has (src/content/spellChoiceFilter.ts spellPickerPool).
OrderedJson spellChoiceOptions(const CharacterDocument& character, const std::string& choiceId, const std::string& activeListId, const ItemCatalog& catalog);

// A subclass. `classId` names the class for a multiclass character and is empty for a single-class one.
ChoiceResult applySubclass(CharacterDocument& character, IdSource& ids, const std::string& choiceId, const std::string& subclassId, const std::string& classId,
                           const ItemCatalog& catalog);

// Spells and cantrips learned; each id is filed as a cantrip or a leveled spell by its level in the packs.
ChoiceResult applySpellChoice(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& spellIds, const ItemCatalog& catalog);

// A character made (or levelled) several levels at once is owed one spell choice per level of a class. The class's waiting spell choices that are the same in
// all but how many they ask for (and whether they are made) are one group, taken as one pick. Groups of two or more only, in the order their first choice
// was queued; `ids` are the member choices in queue order, `count` what they ask for together, `prompt` the one question for all of them.
struct SpellChoiceGroup {
    std::vector<std::string> ids;
    int count = 0;
    std::string prompt;
    bool resolved = false;
};
std::vector<SpellChoiceGroup> mergedSpellChoices(const CharacterDocument& character, const ItemCatalog& catalog);
// A group's one id (its members' ids joined), and the members of an id (a plain choice id is its own only member).
std::string choiceGroupId(const std::vector<std::string>& ids);
std::vector<std::string> choiceGroupMembers(const std::string& id);
// The members an id stands for on this character: a choice that has exactly that id is itself (a pack's id may contain a "|"), any other id is split.
std::vector<std::string> choiceGroupMembersIn(const CharacterDocument& character, const std::string& id);
// One pick for a group: the spells are shared out over its choices in order, each taking as many as it asks for, and all of them are made. Fewer than the
// group asks for is taken (a short list), the earlier choices filled first, as each choice alone takes a short pick. Refused, and nothing done, for more
// spells than the group asks for, a spell named twice, or when any member refuses.
ChoiceResult applySpellChoices(CharacterDocument& character, const std::vector<std::string>& ids, const std::vector<std::string>& spellIds,
                               const ItemCatalog& catalog);

// Swaps one spell already granted by an already-resolved spell choice for another (src/engine/leveling.ts's
// replaceSpellChoiceSelection) — a known/prepared spell has no grant to unwind, so this is just an entitlement add/remove plus
// one element swapped in the choice's own `selections`, not a re-resolution. Refuses if `oldSpellId` isn't one of the choice's
// current selections, or if `newSpellId` is already known/prepared. Does not re-check `newSpellId` against the choice's own
// filter (disclosed simplification — see the phase plan).
ChoiceResult replaceSpellChoiceSelection(CharacterDocument& character, const std::string& choiceId, const std::string& oldSpellId,
                                         const std::string& newSpellId, const ItemCatalog& catalog);

// The leveled spells of a class's list that the character can cast with the slots it has, as [{id,label,detail}]: what a class that prepares from its list
// may prepare from (CRE-05). A cantrip is not prepared, so none is listed.
OrderedJson classPreparableSpells(const CharacterDocument& character, const std::string& classId, const ItemCatalog& catalog);

// Prepares exactly these spells from the class's list, replacing what was prepared from it before (what a character prepared by other means, and what a subclass
// always prepares, is left alone). Each is given the character's access to it. Refused, and nothing done: for a class the character does not have or that does
// not prepare from a list, for more than its allowance (preparedAllowances), a spell twice, or one that is not on the list at a level the character can cast.
// Preparing the same set again is not a change.
ChoiceResult setPreparedFromClassList(CharacterDocument& character, const std::string& classId, const std::vector<std::string>& spellIds,
                                      const ItemCatalog& catalog,
                                      const mechanics::OverruleSet& overrule = {});   // more than the allowance: refused naming kPreparedLimit unless overruled

// What the screen that prepares shows for one class: the spells it may be prepared from, as [{id,label,detail,chosen}] by spell level and then name, with the ones
// already prepared from this class marked `chosen` (they stay on the list so the choice can be changed). A wizard's are the spells of its spellbook.
OrderedJson classPreparePicker(const CharacterDocument& character, const std::string& classId, const ItemCatalog& catalog);

// The classes the character prepares for, as [{classId,label,policy,classLevel,limit,prepared,fromList}] in the order taken: `prepared` is how many are prepared
// from that class, `fromList` is true when the class chooses from its whole list rather than from a spellbook.
OrderedJson preparedClassRows(const CharacterDocument& character, const ItemCatalog& catalog);

// Expertise in skills the character is already trained in.
ChoiceResult applyExpertise(CharacterDocument& character, const std::string& choiceId, const std::vector<std::string>& skills, const ItemCatalog& catalog);

// Tool proficiencies or languages (`kind` is "tool" or "language").
ChoiceResult applyProficiencyChoice(CharacterDocument& character, const std::string& choiceId, const std::string& kind, const std::vector<std::string>& ids,
                                    const ItemCatalog& catalog);

// ── describing what is pending, for a window ────────────────────────────────────────────────────────────────────────────────────

// One unresolved choice as a window shows it:
//   {id, prompt, kind, count, mode, options:[{id,label,detail,unmet:[...]}], reason}
// `mode` says how it is taken: "pick" (resolveChoice), "pool" (applyPoolChoice), "asi", "subclass", "spell", "expertise", "tool",
// "language", "infusion" (applyInfusionChoice, rules/Infusions.h), or "unsupported" (with `reason`). Options of a spell choice are the candidates the choice's own filter allows.
// A table without feats (`featsEnabled` false) offers an "asi" choice as the improvement alone, and shows one that was only ever a feat as
// unsupported, with the reason.
// A skill choice's row also says which options are `alreadyTrained`, which are `replacement`s (skillOverlapMode "replacement" and the list
// is short) and how many picks are `achievable`. An option that is a skill (a skill or an expertise choice) names the `ability` it is based on ("dex").
OrderedJson describePendingChoices(const CharacterDocument& character, const ItemCatalog& catalog, bool featsEnabled = true,
                                   const std::string& skillOverlapMode = "replacement");

// The feats a character could take at an improvement, as [{id,name,description,prerequisite,abilityOptions:[...],amount,skillPicks}].
OrderedJson describeFeats(const CharacterDocument& character, const ItemCatalog& catalog);

}   // namespace grimoire
