#pragma once

#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"   // LevelRules
#include "core/ruleset/dnd5e/rules/PointBuy.h"

#include <optional>
#include <string>
#include <vector>

namespace grimoire {

// Custom rule profiles (G03): a named, saveable bundle of campaign-level toggles — src/engine/customRuleProfiles.ts,
// src/engine/houseRules.ts, src/content/rulePresets.ts. A character names its profile by id
// (entity["customRuleProfileId"]) and resolution is always LIVE, never copied onto the character — editing a saved
// profile retroactively changes every character pointing at it, which is the entire "retroactive application"
// mechanism; there is no separate code path for it. A missing, deleted or incompatible profile id falls back to
// defaults rather than erroring.
struct RuleProfile {
    std::string id;
    std::string name;
    std::string baseRulesetId;             // e.g. "dnd5e-2014" | "dnd5e-2024"
    std::string sourceKind = "local";      // "local" | "preset" (native never imports one yet)
    OrderedJson rules = OrderedJson::object();   // CampaignRules-shaped, see houseRuleCatalog() for the customRules vocabulary
    int64_t createdAt = 0;
    int64_t updatedAt = 0;
    OrderedJson changes = OrderedJson::array();   // what each edit changed, oldest first (recordProfileEdit)
};

// A profile's change record (ADR-001, MIG-022): house-rule values stay live and apply going forward, so every edit of one leaves a record of
// who changed what and when. `before` is the profile as it was (null for a new one); `after` is the profile as saved, and gets the record appended
// to its `changes`, which carry over from `before` first. Saving without changing anything adds nothing. Only the newest 100 records are kept.
// `by` is whoever made the edit; with no accounts on this device that is "this device".
void recordProfileEdit(const RuleProfile* before, RuleProfile& after, int64_t at, const std::string& by);

// What a character's rule profile means for it right now, so that a missing or unusable one is shown instead of silently playing under the
// book's rules. `message` is empty unless the character is being played under other rules than the one it names.
struct RuleProfileStatus {
    enum class Kind {
        None,
        InUse,
        Missing,
        Incompatible,
    };
    Kind kind = Kind::None;
    std::string profileId;
    std::string profileName;
    std::string message;
};
RuleProfileStatus ruleProfileStatus(const OrderedJson& entity, const std::vector<RuleProfile>& profiles);

// The two built-in, undeletable "as written" presets. Synthesized, never persisted; stable ids so a character can
// reference one the same way it references a saved profile.
std::vector<RuleProfile> builtinRuleProfiles();
bool isPresetProfileId(const std::string& id);

// "dnd5e-2014"/"dnd5e-2024" -> "dnd"; an unrecognized ruleset id is its own singleton family (never matches another).
std::string gameFamilyOf(const std::string& rulesetId);
bool isRuleProfileCompatible(const RuleProfile& profile, const std::string& characterRulesetId);

// The rules a character is played under, resolved once and handed down read-only: the core never looks a profile up
// itself. Every setting houseRuleCatalog() lists is a field here (the five reminder-only entries stay catalog-only, as on
// the phone app: a table note, never enforced), and each default is the catalog's default, which a test pins. Whether a
// field has a consumer yet is a separate matter: the ones the engine reads today are marked below; the rest are carried so a
// consumer added later has the value waiting. Whatever else a profile holds stays in RuleProfile::rules untouched.
struct EffectiveRules {
    // read by levelUpClass through toLevelRules
    std::string hpMode = "fixed";
    bool hpMinHalfDie = false;
    bool bonusFeatEveryLevel = false;
    std::optional<int> maxAbilityScore = 20;
    bool allowMulticlass = true;          // the profile's own top-level `allowMulticlass`; false is a table of single-class characters
    bool multiclassPrerequisites = true;  // the profile's own top-level `multiclassPrerequisites`; false lets a character take any class

    // read by the rest and damage rules
    bool fullHitDiceOnLongRest = false;   // a long rest restores every spent hit die, not half the level
    bool deathSavesPersist = false;       // dropping to 0 again keeps the failures of the last dying episode

    // character build
    std::string skillOverlapMode = "replacement";   // replacement | warn
    std::string asiMode = "asi_or_feat";            // asi_or_feat | asi_only | feat_only | both
    bool featsEnabled = true;
    bool featAtCreation = false;
    // how the table has its characters' scores made: the method the Builder starts on, "standard" | "pointbuy" | "manual" | "roll" (the profile's own
    // top-level `abilityGenerationMode`, as the phone app keeps it; anything else is the book's way, "standard")
    std::string abilityGenerationMode = "standard";
    PointBuyConfig pointBuy;                        // read by the Builder and by createCharacter; the profile's `pointBuy` object, else the catalog keys

    // combat
    std::string flankingMode = "off";               // off | advantage | plus_two
    bool largeCreatureWeaponDice = false;

    // resting
    int shortRestMinutes = 60;
    int longRestHours = 8;

    // table and campaign
    bool dmFullStatVisibility = false;
    std::string monsterHpDisplay = "off";           // off | bloodied | percent | exact
    double bloodiedThreshold = 0.5;
    std::string revealMonsterAc = "never";          // never | after_hit | always
    std::string allowHomebrew = "campaign";         // off | campaign | global
    bool homebrewNeedsApproval = false;
    bool lockPlayerFreeEdit = false;

    // the table notes the profile has turned on (the catalog's reminder-only rules): told on the sheet, never enforced or counted, since the
    // app resolves no attacks and keeps no action economy for them. Each is the rule's label without its "Reminder: " lead.
    std::vector<std::string> reminders;
};

// Resolves by-reference: looks up entity["customRuleProfileId"] in `profiles`, applying it only when compatible with
// entity["rulesetId"]; falls back to `fallbackHpMode` (the device-wide default) plus all-else-default otherwise.
EffectiveRules resolveEffectiveRules(const OrderedJson& entity, const std::vector<RuleProfile>& profiles, const std::string& fallbackHpMode);
LevelRules toLevelRules(const EffectiveRules& rules);

// The rules a character that is about to be made plays under: the profile it will name (empty: as written) in the ruleset it will be made
// in, resolved exactly as for a finished character. What the Builder asks while the character does not exist yet.
EffectiveRules effectiveRulesFor(const std::string& profileId, const std::string& rulesetId, const std::vector<RuleProfile>& profiles,
                                 const std::string& fallbackHpMode);

// How long a rest takes, as a table would say it: "10 min", "1 hour", "8 hours". Only told, never counted: the app keeps no clock.
std::string restLengthText(int minutes);

// What a table's flanking rule says, to put under the attacks; empty for the book's (no bonus). The app rolls no attacks and keeps no
// positions, so this is only told, never applied.
std::string flankingNote(const std::string& flankingMode);

// Writer: sets/clears entity["customRuleProfileId"]. Refuses (character untouched, false returned) an id that is not
// in `profiles` or is incompatible with the character's current ruleset.
bool setCharacterRuleProfile(CharacterDocument& character, const std::string& profileId, const std::vector<RuleProfile>& profiles);

// Raising a character's ability cap during an improvement (decision 1 of 2026-11-25, widened; the phone's capRaise.ts, same words). A preset,
// or rules other characters share, is never edited: a character on a saved profile no other character names has that profile's cap raised;
// any other moves to a new profile with the same rules and the higher cap. Nothing (nullopt) when the character is uncapped or `newCap` is not
// higher than its cap. `characterName` empty reads "This character".
struct CapRaise {
    bool movesOut = false;    // true: `profile` is new (its id empty, for the caller to give) and the character moves to it
    RuleProfile profile;      // the profile to save: the character's own with the cap raised, or the new one
    int fromCap = 0;
    int toCap = 0;
    std::string title;          // the warning asked before anything changes ("Raise the cap" / "Raise the cap: rules of its own")
    std::string warning;
    std::string historyLabel;   // the improvement's step
};
std::optional<CapRaise> planCapRaise(const OrderedJson& entity, const std::string& characterName, int newCap, const std::vector<RuleProfile>& profiles,
                                     bool profileSharedWithOthers);
void clearCharacterRuleProfile(CharacterDocument& character);

// The full HOUSE_RULES catalog (src/engine/houseRules.ts), as data, for the editor to render generically and for a
// saved profile to store losslessly even where native does not yet enforce the setting.
struct HouseRuleOption {
    std::string value;
    std::string label;
};
struct HouseRuleDef {
    std::string key;
    std::string label;
    std::string section;
    std::string kind;              // "boolean" | "choice" | "number"
    std::vector<HouseRuleOption> options;   // "choice" only
    OrderedJson defaultValue;
    bool reminderOnly = false;     // shown as a table note on mobile, never mechanically enforced there either
};
const std::vector<HouseRuleDef>& houseRuleCatalog();

// What the profile editor changes about a profile (the rest of a profile's rules it does not show).
struct ProfileEdit {
    std::string hpMode;                        // "fixed" | "rolled" | "max"; anything else is "fixed"
    std::optional<int> maxAbilityScore;        // none: no limit
    std::optional<bool> allowMulticlass;       // none: the profile's own value stays as it was
    std::optional<bool> multiclassPrerequisites;   // likewise
    std::string abilityGenerationMode;         // "standard" | "pointbuy" | "manual" | "roll"; anything else is not written
    OrderedJson customRules;                   // already reduced to the catalog's settings
};
// The rules a profile has after the editor saves it: the previous rules with the editor's members set, and every other member as it was. A saved profile
// can carry members the editor does not show (the phone app's own point-buy table, anything a later build adds), and an edit must not lose them.
// `abilityGenerationMode` is written only when it says something: when chosen, or when the profile already named it.
OrderedJson editedProfileRules(const OrderedJson& previousRules, const ProfileEdit& edit);

} // namespace grimoire
