#include "core/ruleset/dnd5e/rules/RuleProfiles.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/Dnd5eRulesets.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"

#include <algorithm>
#include <map>

namespace grimoire {

namespace {

OrderedJson emptyCustomRules() { return OrderedJson::object(); }

RuleProfile preset(const std::string& rulesetId, const std::string& name) {
    RuleProfile p;
    p.id = "preset-" + rulesetId;
    p.name = name;
    p.baseRulesetId = rulesetId;
    p.sourceKind = "preset";
    p.rules["hpMode"] = "fixed";
    p.rules["allowMulticlass"] = true;
    p.rules["useXP"] = true;
    p.rules["maxLevel"] = nullptr;
    p.rules["maxAbilityScore"] = 20;
    p.rules["customRules"] = emptyCustomRules();
    return p;
}

bool boolAt(const OrderedJson& customRules, const std::string& key, bool fallback) {
    if (!customRules.is_object()) return fallback;
    auto it = customRules.find(key);
    return (it != customRules.end() && it->is_boolean()) ? it->get<bool>() : fallback;
}

// a choice setting: only one of the listed values counts, anything else is the default (getHouseChoice plus each accessor's own check)
std::string choiceAt(const OrderedJson& customRules, const std::string& key, const std::vector<std::string>& allowed, const std::string& fallback) {
    if (!customRules.is_object()) return fallback;
    auto it = customRules.find(key);
    if (it == customRules.end() || !it->is_string()) return fallback;
    const std::string v = it->get<std::string>();
    return std::find(allowed.begin(), allowed.end(), v) != allowed.end() ? v : fallback;
}

// a number the phone app stores as a choice string and reads with parseInt/parseFloat, 0 or unparseable meaning "unset"
double numberChoiceAt(const OrderedJson& customRules, const std::string& key, double fallback) {
    if (!customRules.is_object()) return fallback;
    auto it = customRules.find(key);
    if (it == customRules.end() || !it->is_string()) return fallback;
    try {
        const double v = std::stod(it->get<std::string>());
        return v > 0 ? v : fallback;
    } catch (const std::exception&) {
        return fallback;
    }
}

// a plain number setting; 0 reads as unset (getHouseNumber(...) || default)
int numberAt(const OrderedJson& customRules, const std::string& key, int fallback) {
    if (!customRules.is_object()) return fallback;
    auto it = customRules.find(key);
    if (it == customRules.end() || !it->is_number()) return fallback;
    const int v = static_cast<int>(it->get<double>());
    return v != 0 ? v : fallback;
}

} // namespace

std::vector<RuleProfile> builtinRuleProfiles() {
    // one preset for each edition this build declares, its rules as written; the declarations are compiled in, so they are read once
    static const std::vector<RuleProfile> presets = [] {
        std::vector<RuleProfile> out;
        for (const OrderedJson& doc : dnd5eRulesetDocuments()) out.push_back(preset(textMember(doc, "id"), textMember(doc, "label") + ", as written"));
        return out;
    }();
    return presets;
}

bool isPresetProfileId(const std::string& id) { return id.rfind("preset-", 0) == 0; }

std::optional<CapRaise> planCapRaise(const OrderedJson& entity, const std::string& characterName, int newCap, const std::vector<RuleProfile>& profiles,
                                     bool profileSharedWithOthers) {
    const std::optional<int> cap = resolveEffectiveRules(entity, profiles, "fixed").maxAbilityScore;
    if (!cap || newCap <= *cap) return std::nullopt;
    const std::string ruleset = dnd5e::rulesetOrDefault(textMember(entity, "rulesetId"));
    // the profile the character plays by: one it names that is there and fits its ruleset (anything else falls back to the rules as written)
    const std::string profileId = textMember(entity, "customRuleProfileId");
    const auto it = std::find_if(profiles.begin(), profiles.end(), [&](const RuleProfile& p) { return p.id == profileId; });
    const RuleProfile* current = it != profiles.end() && isRuleProfileCompatible(*it, ruleset) ? &*it : nullptr;
    std::string playedBy = current ? current->name : std::string();
    if (playedBy.empty())
        for (const OrderedJson& doc : dnd5eRulesetDocuments())
            if (textMember(doc, "id") == ruleset) playedBy = textMember(doc, "label");
    if (playedBy.empty()) playedBy = ruleset;
    const std::string name = characterName.empty() ? "This character" : characterName;
    const std::string from = std::to_string(*cap), to = std::to_string(newCap);

    CapRaise out;
    out.fromCap = *cap;
    out.toCap = newCap;
    out.movesOut = !current || isPresetProfileId(current->id) || profileSharedWithOthers;
    if (!out.movesOut) {
        out.profile = *current;
        out.profile.rules["maxAbilityScore"] = newCap;
        out.title = "Raise the cap";
        out.warning = "This raises the ability cap of \"" + current->name + "\" from " + from + " to " + to + ". Only " + name +
                      " plays by these rules, so no one else changes.";
        out.historyLabel = "Ability cap raised from " + from + " to " + to + " (\"" + current->name + "\"); ability scores raised";
        return out;
    }
    out.profile.name = playedBy + ", ability cap " + to;
    out.profile.baseRulesetId = current ? current->baseRulesetId : ruleset;
    out.profile.sourceKind = "local";
    out.profile.rules = current ? current->rules : OrderedJson::object();
    out.profile.rules["maxAbilityScore"] = newCap;
    const std::string fromWhat =
        current && !isPresetProfileId(current->id) && profileSharedWithOthers ? "the rules it shares with other characters" : "those preset rules";
    out.title = "Raise the cap: rules of its own";
    out.warning = "This raises " + name + "'s ability cap from " + from + " to " + to + ". " + playedBy + " caps abilities at " + from + ", so " + name +
                  " moves out of " + fromWhat + " onto rules of its own, \"" + out.profile.name +
                  "\": the same rules with the higher cap. No other character changes.";
    out.historyLabel = "Ability cap raised from " + from + " to " + to + ", moving to \"" + out.profile.name + "\"; ability scores raised";
    return out;
}

std::string gameFamilyOf(const std::string& rulesetId) {
    if (rulesetId.rfind("dnd5e-", 0) == 0) return "dnd";
    return rulesetId;
}

bool isRuleProfileCompatible(const RuleProfile& profile, const std::string& characterRulesetId) {
    const std::string ruleset = dnd5e::rulesetOrDefault(characterRulesetId);
    return gameFamilyOf(profile.baseRulesetId) == gameFamilyOf(ruleset);
}

EffectiveRules resolveEffectiveRules(const OrderedJson& entity, const std::vector<RuleProfile>& profiles, const std::string& fallbackHpMode) {
    EffectiveRules out;
    out.hpMode = fallbackHpMode.empty() ? "fixed" : fallbackHpMode;
    // the edition's own long rest (a house rule can only add to it); a character pinned to an earlier long rest keeps the half it was resolved with
    out.fullHitDiceOnLongRest = dnd5e::editionRule(textMember(entity, "rulesetId"), "longRestRestoresAllHitDice") &&
                                operationRevisionAtLeast(entity, "dnd5e.long_rest", kLongRestAllHitDiceRevision);

    const std::string profileId = textMember(entity, "customRuleProfileId");
    if (profileId.empty()) return out;

    const auto it = std::find_if(profiles.begin(), profiles.end(), [&](const RuleProfile& p) { return p.id == profileId; });
    if (it == profiles.end()) return out;   // deleted/unknown profile: fall back silently, matching mobile

    const std::string characterRuleset = textMember(entity, "rulesetId");
    if (!isRuleProfileCompatible(*it, characterRuleset)) return out;   // wrong game family: fall back silently

    const OrderedJson& rules = it->rules;
    if (rules.contains("hpMode") && rules["hpMode"].is_string()) out.hpMode = rules["hpMode"].get<std::string>();
    if (rules.contains("maxAbilityScore")) {
        if (rules["maxAbilityScore"].is_null()) out.maxAbilityScore = std::nullopt;
        else if (rules["maxAbilityScore"].is_number()) out.maxAbilityScore = rules["maxAbilityScore"].get<int>();
    }
    if (rules.contains("allowMulticlass") && rules["allowMulticlass"].is_boolean()) out.allowMulticlass = rules["allowMulticlass"].get<bool>();
    if (rules.contains("multiclassPrerequisites") && rules["multiclassPrerequisites"].is_boolean())
        out.multiclassPrerequisites = rules["multiclassPrerequisites"].get<bool>();
    if (rules.contains("abilityGenerationMode") && rules["abilityGenerationMode"].is_string()) {
        const std::string mode = rules["abilityGenerationMode"].get<std::string>();
        if (mode == "standard" || mode == "pointbuy" || mode == "manual" || mode == "roll") out.abilityGenerationMode = mode;
    }
    const OrderedJson customRules = rules.contains("customRules") ? rules["customRules"] : emptyCustomRules();
    out.hpMinHalfDie = boolAt(customRules, "hpMinHalfDie", false);
    out.bonusFeatEveryLevel = boolAt(customRules, "bonusFeatEveryLevel", false);

    // every other setting lives under customRules too, and a missing or malformed value is the catalog default
    out.fullHitDiceOnLongRest = out.fullHitDiceOnLongRest || boolAt(customRules, "fullHitDiceOnLongRest", false);
    out.deathSavesPersist = boolAt(customRules, "deathSavesPersist", false);
    out.skillOverlapMode = choiceAt(customRules, "skillOverlapMode", {"replacement", "warn"}, "replacement");
    out.asiMode = choiceAt(customRules, "asiMode", {"asi_or_feat", "asi_only", "feat_only", "both"}, "asi_or_feat");
    out.featsEnabled = boolAt(customRules, "featsEnabled", true);
    out.featAtCreation = boolAt(customRules, "featAtCreation", false);
    // the phone app's creation reads a `pointBuy` object (with its own prices) on the profile; the catalog's three keys are what this
    // app's profile editor writes. The object, when there, is the table; otherwise the keys narrow the standard one.
    const auto ownTable = rules.contains("pointBuy") ? pointBuyFromJson(rules["pointBuy"]) : std::nullopt;
    out.pointBuy = ownTable ? *ownTable
                            : pointBuyFromHouseRules(numberAt(customRules, "pointBuyPoints", 27), numberAt(customRules, "pointBuyMin", 8),
                                                     numberAt(customRules, "pointBuyMax", 15));
    out.flankingMode = choiceAt(customRules, "flankingMode", {"off", "advantage", "plus_two"}, "off");
    out.largeCreatureWeaponDice = boolAt(customRules, "largeCreatureWeaponDice", false);
    out.shortRestMinutes = static_cast<int>(numberChoiceAt(customRules, "shortRestMinutes", 60));
    out.longRestHours = static_cast<int>(numberChoiceAt(customRules, "longRestHours", 8));
    out.dmFullStatVisibility = boolAt(customRules, "dmFullStatVisibility", false);
    out.monsterHpDisplay = choiceAt(customRules, "monsterHpDisplay", {"off", "bloodied", "percent", "exact"}, "off");
    out.bloodiedThreshold = numberChoiceAt(customRules, "bloodiedThreshold", 0.5);
    out.revealMonsterAc = choiceAt(customRules, "revealMonsterAc", {"never", "after_hit", "always"}, "never");
    out.allowHomebrew = choiceAt(customRules, "allowHomebrew", {"off", "campaign", "global"}, "campaign");
    out.homebrewNeedsApproval = boolAt(customRules, "homebrewNeedsApproval", false);
    out.lockPlayerFreeEdit = boolAt(customRules, "lockPlayerFreeEdit", false);
    for (const auto& def : houseRuleCatalog()) {
        if (!def.reminderOnly || !boolAt(customRules, def.key, false)) continue;
        const std::string lead = "Reminder: ";
        out.reminders.push_back(def.label.rfind(lead, 0) == 0 ? def.label.substr(lead.size()) : def.label);
    }
    return out;
}

namespace {

constexpr size_t kMaxProfileChanges = 100;

// every setting of a profile as one flat map, so two versions can be compared setting by setting
std::map<std::string, OrderedJson> settingsOf(const RuleProfile& p) {
    std::map<std::string, OrderedJson> out;
    out["name"] = p.name;
    out["baseRulesetId"] = p.baseRulesetId;
    if (p.rules.is_object()) {
        for (const auto& [key, value] : p.rules.items()) {
            if (key == "customRules") continue;
            out[key] = value;
        }
        if (p.rules.contains("customRules") && p.rules["customRules"].is_object()) {
            for (const auto& [key, value] : p.rules["customRules"].items()) out[key] = value;
        }
    }
    return out;
}

} // namespace

void recordProfileEdit(const RuleProfile* before, RuleProfile& after, int64_t at, const std::string& by) {
    OrderedJson history = before && before->changes.is_array() ? before->changes : OrderedJson::array();
    OrderedJson record = OrderedJson::object();
    record["at"] = at;
    record["by"] = by;
    if (!before) {
        record["summary"] = "Created";
    } else {
        const auto was = settingsOf(*before);
        const auto now = settingsOf(after);
        OrderedJson changed = OrderedJson::array();
        std::vector<std::string> keys;
        for (const auto& [key, value] : was) keys.push_back(key);
        for (const auto& [key, value] : now) {
            if (!was.count(key)) keys.push_back(key);
        }
        for (const auto& key : keys) {
            const OrderedJson from = was.count(key) ? was.at(key) : OrderedJson(nullptr);
            const OrderedJson to = now.count(key) ? now.at(key) : OrderedJson(nullptr);
            if (from == to) continue;
            changed.push_back(OrderedJson{{"setting", key}, {"from", from}, {"to", to}});
        }
        if (changed.empty()) {
            after.changes = history;   // nothing to record, but the history is not lost
            return;
        }
        record["changes"] = changed;
        record["summary"] =
            changed.size() == 1 ? "Changed " + changed[0]["setting"].get<std::string>() : "Changed " + std::to_string(changed.size()) + " settings";
    }
    history.push_back(record);
    while (history.size() > kMaxProfileChanges) history.erase(history.begin());
    after.changes = history;
}

RuleProfileStatus ruleProfileStatus(const OrderedJson& entity, const std::vector<RuleProfile>& profiles) {
    RuleProfileStatus status;
    status.profileId = entity.is_object() ? textMember(entity, "customRuleProfileId") : std::string();
    if (status.profileId.empty()) return status;
    const std::string rulesetId = textMember(entity, "rulesetId");
    for (const auto& p : profiles) {
        if (p.id != status.profileId) continue;
        status.profileName = p.name;
        if (isRuleProfileCompatible(p, rulesetId)) {
            status.kind = RuleProfileStatus::Kind::InUse;
        } else {
            status.kind = RuleProfileStatus::Kind::Incompatible;
            status.message = "The house rules \"" + p.name + "\" are for a different game than this character, so the book's rules are used instead.";
        }
        return status;
    }
    status.kind = RuleProfileStatus::Kind::Missing;
    status.message = "The house rules this character follows are no longer saved, so the book's rules are used instead.";
    return status;
}

EffectiveRules effectiveRulesFor(const std::string& profileId, const std::string& rulesetId, const std::vector<RuleProfile>& profiles,
                                 const std::string& fallbackHpMode) {
    OrderedJson entity = OrderedJson::object();
    entity["rulesetId"] = rulesetId;
    if (!profileId.empty()) entity["customRuleProfileId"] = profileId;
    return resolveEffectiveRules(entity, profiles, fallbackHpMode);
}

OrderedJson editedProfileRules(const OrderedJson& previousRules, const ProfileEdit& edit) {
    OrderedJson rules = previousRules.is_object() ? previousRules : OrderedJson::object();
    rules["hpMode"] = (edit.hpMode == "max" || edit.hpMode == "rolled") ? edit.hpMode : std::string("fixed");
    rules["maxAbilityScore"] = edit.maxAbilityScore ? OrderedJson(*edit.maxAbilityScore) : OrderedJson(nullptr);
    if (edit.allowMulticlass) rules["allowMulticlass"] = *edit.allowMulticlass;
    if (edit.multiclassPrerequisites) rules["multiclassPrerequisites"] = *edit.multiclassPrerequisites;
    const bool known = edit.abilityGenerationMode == "standard" || edit.abilityGenerationMode == "pointbuy" || edit.abilityGenerationMode == "manual" ||
                       edit.abilityGenerationMode == "roll";
    if (known && (edit.abilityGenerationMode != "standard" || rules.contains("abilityGenerationMode")))
        rules["abilityGenerationMode"] = edit.abilityGenerationMode;
    rules["customRules"] = edit.customRules.is_object() ? edit.customRules : OrderedJson::object();
    return rules;
}

LevelRules toLevelRules(const EffectiveRules& rules) {
    LevelRules out;
    out.hpMode = rules.hpMode;
    out.hpMinHalfDie = rules.hpMinHalfDie;
    out.bonusFeatEveryLevel = rules.bonusFeatEveryLevel;
    out.asiMode = rules.asiMode;
    out.featsEnabled = rules.featsEnabled;
    out.maxAbilityScore = rules.maxAbilityScore;
    out.allowMulticlass = rules.allowMulticlass;
    out.multiclassPrerequisites = rules.multiclassPrerequisites;
    return out;
}

std::string restLengthText(int minutes) {
    if (minutes >= 60 && minutes % 60 == 0) {
        const int hours = minutes / 60;
        return std::to_string(hours) + (hours == 1 ? " hour" : " hours");
    }
    return std::to_string(minutes) + " min";
}

std::string flankingNote(const std::string& flankingMode) {
    if (flankingMode == "advantage") return "Flanking: advantage on melee attacks (table rule)";
    if (flankingMode == "plus_two") return "Flanking: +2 to hit (table rule)";
    return std::string();
}

bool setCharacterRuleProfile(CharacterDocument& character, const std::string& profileId, const std::vector<RuleProfile>& profiles) {
    OrderedJson& entity = character.entity();
    const auto it = std::find_if(profiles.begin(), profiles.end(), [&](const RuleProfile& p) { return p.id == profileId; });
    if (it == profiles.end()) return false;
    if (!isRuleProfileCompatible(*it, textMember(entity, "rulesetId"))) return false;
    entity["customRuleProfileId"] = profileId;
    return true;
}

void clearCharacterRuleProfile(CharacterDocument& character) {
    // erased, not nulled: every reader treats "absent" as "no profile selected" (textMember(entity, "customRuleProfileId", "")),
    // matching mobile's own optional (not nullable) Entity.customRuleProfileId field
    character.entity().erase("customRuleProfileId");
}

const std::vector<HouseRuleDef>& houseRuleCatalog() {
    static const std::vector<HouseRuleDef> catalog = {
        {"skillOverlapMode",
         "Overlapping skill proficiency",
         "Character Build",
         "choice",
         {{"replacement", "Replace with expertise"}, {"warn", "Warn, no change"}},
         "replacement",
         false},
        {"asiMode",
         "Ability score improvements",
         "Character Build",
         "choice",
         {{"asi_or_feat", "ASI or feat"}, {"asi_only", "ASI only"}, {"feat_only", "Feat only"}, {"both", "Both"}},
         "asi_or_feat",
         false},
        {"featsEnabled", "Feats allowed", "Character Build", "boolean", {}, true, false},
        {"bonusFeatEveryLevel", "Bonus feat every level", "Character Build", "boolean", {}, false, false},
        {"featAtCreation", "Free feat at creation", "Character Build", "boolean", {}, false, false},
        {"pointBuyPoints", "Point-buy budget", "Character Build", "number", {}, 27, false},
        {"pointBuyMax", "Point-buy maximum score", "Character Build", "number", {}, 15, false},
        {"pointBuyMin", "Point-buy minimum score", "Character Build", "number", {}, 8, false},
        {"flankingMode", "Flanking", "Combat", "choice", {{"off", "Off"}, {"advantage", "Advantage"}, {"plus_two", "+2 to hit"}}, "off", false},
        {"hpMinHalfDie", "Rolled HP floors at half the die", "Combat", "boolean", {}, false, false},
        {"largeCreatureWeaponDice", "Large creatures double weapon dice", "Combat", "boolean", {}, false, false},
        {"critMaxPlusRoll", "Critical hits: max damage plus a roll", "Combat", "boolean", {}, false, true},
        {"shortRestMinutes", "Short rest length", "Resting", "choice", {{"1", "1 minute"}, {"10", "10 minutes"}, {"60", "60 minutes"}}, "60", false},
        {"longRestHours", "Long rest length", "Resting", "choice", {{"8", "8 hours"}, {"24", "24 hours"}}, "8", false},
        {"fullHitDiceOnLongRest", "Recover all hit dice on a long rest", "Resting", "boolean", {}, false, false},
        {"deathSavesPersist", "Death saves persist between turns", "Death & Recovery", "boolean", {}, false, false},
        {"dmFullStatVisibility", "DM sees full stats by default", "DM Visibility", "boolean", {}, false, false},
        {"monsterHpDisplay",
         "Monster HP shown to players",
         "Monster Info",
         "choice",
         {{"off", "Off"}, {"bloodied", "Bloodied only"}, {"percent", "Percent"}, {"exact", "Exact"}},
         "off",
         false},
        {"bloodiedThreshold", "Bloodied threshold", "Monster Info", "choice", {{"0.5", "Half"}, {"0.33", "One third"}, {"0.25", "One quarter"}}, "0.5", false},
        {"revealMonsterAc",
         "Reveal monster AC",
         "Monster Info",
         "choice",
         {{"never", "Never"}, {"after_hit", "After a hit"}, {"always", "Always"}},
         "never",
         false},
        {"allowHomebrew",
         "Homebrew content allowed",
         "Homebrew",
         "choice",
         {{"off", "Off"}, {"campaign", "Campaign only"}, {"global", "Any"}},
         "campaign",
         false},
        {"homebrewNeedsApproval", "Homebrew needs DM approval", "Homebrew", "boolean", {}, false, false},
        {"lockPlayerFreeEdit", "Lock players out of Free Edit", "Homebrew", "boolean", {}, false, false},
        {"reminderPotionsBonusAction", "Reminder: potions cost a bonus action", "Table Reminders", "boolean", {}, false, true},
        {"reminderBonusActionSpellFree", "Reminder: a bonus-action spell frees the action", "Table Reminders", "boolean", {}, false, true},
        {"reminderUnlimitedRituals", "Reminder: rituals do not use a slot", "Table Reminders", "boolean", {}, false, true},
        {"reminderOaForcedMovement", "Reminder: forced movement can provoke an opportunity attack", "Table Reminders", "boolean", {}, false, true},
    };
    return catalog;
}

} // namespace grimoire
