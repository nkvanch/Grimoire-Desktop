#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Background.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/OriginPicks.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/ToolsAndLanguages.h"

#include <algorithm>
#include <cctype>
#include <functional>
#include <optional>
#include <set>
#include "core/ruleset/dnd5e/homebrew/Preview.h"

namespace grimoire {

namespace {

CreationResult fail(const std::string& what) {
    CreationResult r;
    r.error = what;
    return r;
}

// a feature as the engine applies it: switched on
OrderedJson active(const OrderedJson& feature) {
    OrderedJson copy = feature;
    copy["isActive"] = true;
    return copy;
}

int levelOf(const OrderedJson& feature) {
    const auto it = feature.find("level");
    return it != feature.end() && it->is_number() ? static_cast<int>(it->get<double>()) : 0;
}

// leveling.ts queueChoice
void queue(OrderedJson& entity, const OrderedJson& choice, int atLevel, const GrantSource* source) { queueChoice(entity, choice, atLevel, "", source); }

} // namespace

int subclassUnlockLevel(const OrderedJson& classRecord) {
    const OrderedJson progression = classProgression(classRecord);
    int level = 0;
    if (!progression.is_object() || !progression.contains("entries") || !progression["entries"].is_array()) return 0;
    for (const auto& entry : progression["entries"]) {
        const int at = intMember(entry, "level", 0);
        if (at <= 0 || (level != 0 && at >= level)) continue;
        bool unlocks = false;
        if (entry.contains("grants") && entry["grants"].is_array()) {
            for (const auto& g : entry["grants"]) unlocks = unlocks || textMember(g, "kind") == "subclass_unlock";
        }
        if (entry.contains("choices") && entry["choices"].is_array()) {
            for (const auto& c : entry["choices"]) unlocks = unlocks || textMember(c, "kind") == "subclass";
        }
        if (unlocks) level = at;
    }
    return level;
}

namespace {

// told after each level is taken: the character before it and after it, the class and the class level
using LevelObserver = std::function<void(const CharacterDocument& before, const CharacterDocument& after, const std::string& classId, int classLevel)>;

CreationResult build(const CharacterSpec& spec, IdSource& ids, const ItemCatalog& catalog, const LevelRules& rules, const std::string& exportedAt,
                     const LevelObserver* observer);

} // namespace

CreationResult createCharacter(const CharacterSpec& spec, IdSource& ids, const ItemCatalog& catalog, const LevelRules& rules, const std::string& exportedAt) {
    return build(spec, ids, catalog, rules, exportedAt, nullptr);
}

namespace {

CreationResult build(const CharacterSpec& spec, IdSource& ids, const ItemCatalog& catalog, const LevelRules& rules, const std::string& exportedAt,
                     const LevelObserver* observer) {
    // a request that cannot be a character is refused with the reason; nothing is corrected silently (CREATE-016)
    if (spec.id.empty()) return fail("A character needs an id to be kept under.");
    if (spec.level < 1 || spec.level > 20) return fail("The level must be from 1 to 20.");
    // creation tells what a second class lacks (multiclassLacks) and makes the character: the requirement is held to when a level is taken later
    LevelRules creationRules = rules;
    creationRules.multiclassPrerequisites = false;
    if (!spec.extraClasses.empty() && !rules.allowMulticlass) return fail("This table does not allow multiclassing, so a character begins with one class.");
    // further classes: each one that exists, once, with levels, and twenty levels in all
    int totalLevels = spec.level;
    {
        std::set<std::string> taken = {spec.classId};
        for (const auto& extra : spec.extraClasses) {
            if (!catalog.findClass(extra.classId)) return fail("The class \"" + extra.classId + "\" is not in the installed content.");
            if (!taken.insert(extra.classId).second)
                return fail("The class \"" + extra.classId + "\" is already taken: a class is taken once, with all its levels.");
            if (extra.level < 1) return fail("A class taken at creation needs at least one level.");
            if (!extra.subclassId.empty() && !catalog.findSubclass(extra.classId, extra.subclassId)) {
                return fail("The subclass \"" + extra.subclassId + "\" is not in the installed content.");
            }
            totalLevels += extra.level;
        }
    }
    if (totalLevels > 20) return fail("A character has at most 20 levels in all; this one would have " + std::to_string(totalLevels) + ".");
    // a table that rolls its hit points: one roll for each level after the first, each on its die
    if (rules.hpMode == "rolled") {
        if (static_cast<int>(spec.hpRolls.size()) != totalLevels - 1) {
            return fail("Hit points are rolled at this table: give the die result for each of the " + std::to_string(totalLevels - 1) +
                        " levels after the first.");
        }
    }
    for (const char* ability : {"str", "dex", "con", "int", "wis", "cha"}) {
        const auto score = spec.stats.find(ability);
        if (score == spec.stats.end()) return fail(std::string("The score for ") + ability + " is missing.");
        if (score->second < 1 || score->second > 30) return fail(std::string("The score for ") + ability + " must be from 1 to 30.");
    }
    // a point buy is held to the table's budget, range and prices, not only by the window that offers it
    if (spec.scoreMethod == "pointbuy") {
        const PointBuyResult bought = validatePointBuy(spec.stats, spec.pointBuy);
        if (!bought.valid) return fail(bought.reason);
    }
    const OrderedJson* cls = catalog.findClass(spec.classId);
    if (!cls) return fail("The class \"" + spec.classId + "\" is not in the installed content.");
    const OrderedJson* race = catalog.findRecord("race", spec.raceId);
    if (!race) return fail("The species \"" + spec.raceId + "\" is not in the installed content.");
    const OrderedJson* background = catalog.findRecord("background", spec.backgroundId);
    if (!background) return fail("The background \"" + spec.backgroundId + "\" is not in the installed content.");
    const std::string originFeatId = textMember(*background, "originFeat");
    const OrderedJson* originFeat = nullptr;
    if (!originFeatId.empty()) {
        originFeat = catalog.findFeat(originFeatId, spec.rulesetId);
        if (!originFeat) return fail("The Origin feat \"" + originFeatId + "\" is not in the installed content.");
    }
    const OrderedJson* subrace = nullptr;
    if (!spec.subraceId.empty()) {
        for (const OrderedJson* sr : catalog.subracesOf(spec.raceId)) {
            if (textMember(*sr, "id") == spec.subraceId) subrace = sr;
        }
        if (!subrace) return fail("The subrace \"" + spec.subraceId + "\" is not offered by that species.");
    }
    const OrderedJson* ancestry = nullptr;
    if (!spec.ancestryId.empty()) {
        if (const OrderedJson* asked = objectMember(speciesAsking(*race, subrace, "ancestryChoice"), "ancestryChoice")) {
            for (const auto& option : arrayOrEmpty(*asked, "options")) {
                if (textMember(option, "id") == spec.ancestryId) ancestry = &option;
            }
        }
        if (!ancestry) return fail("The ancestry \"" + spec.ancestryId + "\" is not offered by that species.");
    }
    const auto speciesRaises = flexibleBonusOf(speciesAsking(*race, subrace, "flexibleAsi")), backgroundRaises = flexibleBonusOf(*background);
    const auto fits = [](const std::optional<FlexibleBonus>& asked, const std::vector<std::string>& picks) {
        return picks.empty() || (asked && isWholeAnswer(*asked, picks));
    };
    if (!fits(speciesRaises, spec.speciesAbilities)) return fail("The abilities picked are not ones that species raises.");
    if (!fits(backgroundRaises, spec.backgroundAbilities)) return fail("The abilities picked are not ones that background raises.");
    const OrderedJson* subclass = nullptr;
    if (!spec.subclassId.empty()) {
        subclass = catalog.findSubclass(spec.classId, spec.subclassId);
        if (!subclass) return fail("The subclass \"" + spec.subclassId + "\" is not in the installed content.");
    }

    OrderedJson envelope = scratchCharacter();
    envelope["exportedAt"] = exportedAt;
    OrderedJson& entity = envelope["entity"];
    entity["id"] = spec.id;
    entity["rulesetId"] = spec.rulesetId;
    OrderedJson& identity = entity["identity"];
    identity["name"] = spec.name;
    identity["raceId"] = spec.raceId;
    identity["subRaceId"] = subrace ? OrderedJson(spec.subraceId) : OrderedJson(nullptr);
    identity["backgroundId"] = spec.backgroundId;
    identity["classId"] = "";
    identity["level"] = 0;
    for (const char* ability : {"str", "dex", "con", "int", "wis", "cha"}) {
        const auto it = spec.stats.find(ability);
        entity["stats"][ability] = it != spec.stats.end() ? it->second : 10;
    }
    entity["resources"]["hp"] = OrderedJson{{"current", rules.startingHitPoints}, {"maximum", rules.startingHitPoints}, {"temp", 0}};

    // species: its features, resource pools and queued picks
    // a subrace can replace base features of the species (a variant's own score increase for the flat one)
    std::set<std::string> replaced;
    if (subrace) {
        for (const auto& id : arrayOrEmpty(*subrace, "replacesBaseFeatureIds")) {
            if (id.is_string()) replaced.insert(id.get<std::string>());
        }
    }
    for (const auto& feature : arrayOrEmpty(*race, "features")) {
        if (replaced.count(textMember(feature, "id"))) continue;
        applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, levelOf(feature), "", nullptr, &catalog);
    }
    for (const auto& resource : arrayOrEmpty(*race, "resources")) {
        const GrantSource source{"race", spec.raceId, ""};
        applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", resource}}, 0, "", &source, &catalog);
    }
    if (subrace) {
        for (const auto& feature : arrayOrEmpty(*subrace, "features")) {
            applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, levelOf(feature), "", nullptr, &catalog);
        }
        for (const auto& resource : arrayOrEmpty(*subrace, "resources")) {
            const GrantSource source{"subrace", spec.subraceId, ""};
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", resource}}, 0, "", &source, &catalog);
        }
    }
    // the ancestry picked, with its feature or a question of its own, and the abilities the player raises
    if (ancestry) {
        const OrderedJson feature = objectOrEmpty(*ancestry, "feature"), question = objectOrEmpty(*ancestry, "pendingChoice");
        if (!feature.empty()) applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", active(feature)}}, levelOf(feature), "", nullptr, &catalog);
        if (!question.empty()) queue(entity, question, 0, nullptr);
    }
    if (!spec.speciesAbilities.empty()) {
        const OrderedJson raised = flexibleBonusFeature(entity, "race", spec.raceId, *speciesRaises, spec.speciesAbilities, rules.maxAbilityScore);
        applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", raised}}, 0, "", nullptr, &catalog);
    }
    // the languages the species speaks, or its subrace when that names its own, and the picks both ask for
    const SpokenLanguages speaks = spokenLanguagesOf(*race, subrace);
    if (const auto spoken = spokenLanguageIds(speaks.names, vocabularyFor(&catalog)); !spoken.empty()) {
        const GrantSource source{"race", spec.raceId, ""};
        applyGrant(entity, OrderedJson{{"kind", "proficiency"}, {"value", OrderedJson{{"languages", spoken}}}}, 0, "", &source, &catalog);
    }
    for (const auto& choice : speaks.pendingChoices) queue(entity, choice, 0, nullptr);

    // background: its picks, features, Origin feat, the abilities the player raises, and the skills it trains
    applyBackgroundGrants(entity, *background, originFeat, spec.backgroundAbilities, rules.maxAbilityScore, catalog);

    CharacterDocument doc = *CharacterDocument::parse(envelope.dump()).document;
    reconcileEntity(doc, &catalog);

    // the class and its levels; a subclass is bound when the class offers it
    doc.entity()["identity"]["classId"] = spec.classId;
    // binds a subclass to its class once the class offers it (the choice of it is waiting on that class)
    // Returns why the subclass could not be taken, or nothing: a refusal is not swallowed, or the character would be made without it and nobody told.
    const auto bindSubclassFor = [&](const std::string& classId, const std::string& subclassId) -> std::string {
        if (subclassId.empty()) return {};
        for (const auto& choice : arrayOrEmpty(doc.entity(), "choices")) {
            if (flagMember(choice, "resolved", false)) continue;
            const OrderedJson& definition = choice.contains("definition") ? choice["definition"] : OrderedJson::object();
            if (textMember(definition, "kind") != "subclass") continue;
            if (!textMember(definition, "forClassId").empty() && textMember(definition, "forClassId") != classId) continue;
            // a character with more than one class names the class the subclass belongs to
            const bool several = !spec.extraClasses.empty();
            const ChoiceResult taken = applySubclass(doc, ids, textMember(choice, "id"), subclassId, several ? classId : std::string(), catalog);
            return taken.done ? std::string() : taken.note;
        }
        return {};
    };
    // every level in the order taken: the first class's, then each extra class's
    struct Take {
        std::string classId;
        int levels;
        std::string subclassId;
    };
    std::vector<Take> takes = {{spec.classId, spec.level, spec.subclassId}};
    for (const auto& extra : spec.extraClasses) takes.push_back({extra.classId, extra.level, extra.subclassId});
    size_t nextRoll = 0;
    int taken = 0;
    for (const auto& take : takes) {
        const OrderedJson* record = catalog.findClass(take.classId);
        const int die = record ? intMember(*record, "hitDie") : 0;
        for (int classLevel = 1; classLevel <= take.levels; ++classLevel) {
            std::optional<int> roll;
            if (rules.hpMode == "rolled" && taken > 0) {
                const int rolled = spec.hpRolls[nextRoll++];
                if (rolled < 1 || (die > 0 && rolled > die)) {
                    return fail("The hit point roll for level " + std::to_string(taken + 1) + " must be from 1 to " + std::to_string(die) + ", the die of " +
                                take.classId + ".");
                }
                roll = rolled;
            }
            const CharacterDocument before = doc;
            const LevelUpResult step = levelUpClass(doc, ids, take.classId, catalog, creationRules, roll);
            if (!step.done) return fail("Level " + std::to_string(taken + 1) + " could not be taken: " + step.note);
            if (const std::string problem = bindSubclassFor(take.classId, take.subclassId); !problem.empty()) return fail(problem);
            ++taken;
            if (observer) (*observer)(before, doc, take.classId, classLevel);
        }
    }
    reconcileEntity(doc, &catalog);

    CreationResult out;
    out.character = std::move(doc);
    return out;
}

} // namespace

OrderedJson describeCreationLevels(const CharacterSpec& spec, const ItemCatalog& catalog, const LevelRules& rules) {
    // a rolling table asked without its rolls is told with the average, the way such a character is made
    LevelRules told = rules;
    if (told.hpMode == "rolled" && spec.hpRolls.empty()) told.hpMode = "fixed";
    OrderedJson plan = OrderedJson::array();
    int number = 0;
    const LevelObserver observer = [&](const CharacterDocument& before, const CharacterDocument& after, const std::string& classId, int classLevel) {
        const auto idsOf = [](const OrderedJson& entity, const char* key, const char* idKey) {
            std::set<std::string> ids;
            if (entity.contains(key) && entity[key].is_array()) {
                for (const auto& row : entity[key]) {
                    if (row.is_object() && row.contains(idKey) && row[idKey].is_string()) ids.insert(row[idKey].get<std::string>());
                }
            }
            return ids;
        };
        const std::set<std::string> hadFeatures = idsOf(before.entity(), "features", "id");
        const std::set<std::string> hadChoices = idsOf(before.entity(), "choices", "id");
        OrderedJson row = OrderedJson::object();
        row["level"] = ++number;
        row["classId"] = classId;
        row["classLevel"] = classLevel;
        row["hitPoints"] = intMember(after.entity()["resources"]["hp"], "maximum", 0) - intMember(before.entity()["resources"]["hp"], "maximum", 0);
        OrderedJson features = OrderedJson::array();
        if (after.entity().contains("features") && after.entity()["features"].is_array()) {
            for (const auto& f : after.entity()["features"]) {
                if (f.is_object() && !hadFeatures.count(textMember(f, "id")) && !textMember(f, "name").empty()) features.push_back(textMember(f, "name"));
            }
        }
        OrderedJson choices = OrderedJson::array();
        if (after.entity().contains("choices") && after.entity()["choices"].is_array()) {
            for (const auto& c : after.entity()["choices"]) {
                if (!c.is_object() || hadChoices.count(textMember(c, "id")) || !c.contains("definition")) continue;
                choices.push_back(textMember(c["definition"], "prompt"));
            }
        }
        row["features"] = features;
        row["choices"] = choices;
        plan.push_back(row);
    };
    CountingIds previewIds;   // the described character is thrown away: its ids are never kept
    const CreationResult made = build(spec, previewIds, catalog, told, "1970-01-01T00:00:00.000Z", &observer);
    if (!made.character) return OrderedJson::array();
    return plan;
}

namespace {

// the rules a character is made under at a table: its own, with the hit points taken the table's way (a table that rolls is made with the rolls it is brought,
// and with the average when there are none)
LevelRules creationRules(const EffectiveRules& effective, const CharacterSpec& spec) {
    LevelRules rules = toLevelRules(effective);
    rules.hpMode = effective.hpMode == "max" ? "max" : (effective.hpMode == "rolled" && !spec.hpRolls.empty() ? "rolled" : "fixed");
    return rules;
}

} // namespace

OrderedJson describeCreationLevelsUnderProfile(CharacterSpec spec, const std::string& profileId, const std::vector<RuleProfile>& profiles,
                                               const std::string& fallbackHpMode, const ItemCatalog& catalog) {
    const bool known = profileId.empty() || std::any_of(profiles.begin(), profiles.end(),
                                                        [&](const RuleProfile& p) { return p.id == profileId && isRuleProfileCompatible(p, spec.rulesetId); });
    if (!known) return OrderedJson::array();
    const EffectiveRules effective = effectiveRulesFor(profileId, spec.rulesetId, profiles, fallbackHpMode);
    if (spec.id.empty()) spec.id = "levels";
    for (const char* ability : {"str", "dex", "con", "int", "wis", "cha"}) {
        if (!spec.stats.count(ability)) spec.stats[ability] = 10;
    }
    return describeCreationLevels(spec, catalog, creationRules(effective, spec));
}

CreationResult createCharacterUnderProfile(CharacterSpec spec, IdSource& ids, const std::string& profileId, const std::vector<RuleProfile>& profiles,
                                           const std::string& fallbackHpMode, const ItemCatalog& catalog, const std::string& exportedAt) {
    auto refuse = [](const std::string& why) {
        CreationResult out;
        out.error = why;
        return out;
    };
    const auto blank = std::all_of(spec.name.begin(), spec.name.end(), [](unsigned char c) { return std::isspace(c) != 0; });
    if (blank) return refuse("Give the character a name.");

    // a profile named in the request must exist and fit the ruleset, never be skipped
    if (!profileId.empty()) {
        const auto found = std::find_if(profiles.begin(), profiles.end(), [&](const RuleProfile& p) { return p.id == profileId; });
        if (found == profiles.end()) return refuse("That set of house rules is no longer saved.");
        if (!isRuleProfileCompatible(*found, spec.rulesetId)) return refuse("Those house rules are for a different game than this character.");
    }
    const EffectiveRules effective = effectiveRulesFor(profileId, spec.rulesetId, profiles, fallbackHpMode);
    spec.pointBuy = effective.pointBuy;

    // a character is made with the average hit points (or the maximum), so no rolls are asked for at creation
    LevelRules rules = creationRules(effective, spec);
    CreationResult made = createCharacter(spec, ids, catalog, rules, exportedAt);
    if (made.character && !profileId.empty()) setCharacterRuleProfile(*made.character, profileId, profiles);
    return made;
}

CreationResult setDraftScores(CharacterDocument& draft, const CharacterSpec& spec, const std::map<std::string, int>& previous, const ItemCatalog& catalog,
                              const LevelRules& rules) {
    CreationResult out;
    // checked by making the character the spec describes (and throwing it away): one set of rules for a new character and for a changed draft
    CountingIds previewIds;   // the check's character is thrown away: its ids are never kept
    CreationResult check = createCharacter(spec, previewIds, catalog, rules);
    if (!check.character) {
        out.error = check.error;
        return out;
    }
    std::map<std::string, int> next;
    for (const char* ability : {"str", "dex", "con", "int", "wis", "cha"}) {
        const auto was = previous.find(ability);
        if (was == previous.end()) {
            out.error = std::string("The score the character was made with for ") + ability + " is missing.";
            return out;
        }
        next[ability] = intMember(draft.entity()["stats"], ability, was->second) + spec.stats.at(ability) - was->second;
        if (next[ability] < 1 || next[ability] > 30) {
            out.error = std::string("With what was already chosen, the score for ") + ability + " would be " + std::to_string(next[ability]) +
                        ": it must be from 1 to 30.";
            return out;
        }
    }
    for (const auto& [ability, score] : next) draft.entity()["stats"][ability] = score;
    // what the species and the background raise is held to the cap from the new scores
    for (auto& feature : draft.entity()["features"]) {
        for (const auto& now : check.character->entity()["features"]) {
            const std::string id = textMember(now, "id");
            if (id == textMember(feature, "id") && (id == spec.raceId + "_flexible_asi" || id == spec.backgroundId + "_flexible_asi"))
                feature["effects"] = now["effects"];
        }
    }
    reconcileEntity(draft, &catalog);
    return out;
}

CreationResult setDraftScoresUnderProfile(CharacterDocument& draft, CharacterSpec spec, const std::map<std::string, int>& previous,
                                          const std::string& profileId, const std::vector<RuleProfile>& profiles, const std::string& fallbackHpMode,
                                          const ItemCatalog& catalog) {
    if (!profileId.empty()) {
        const auto found = std::find_if(profiles.begin(), profiles.end(), [&](const RuleProfile& p) { return p.id == profileId; });
        if (found == profiles.end() || !isRuleProfileCompatible(*found, spec.rulesetId)) {
            CreationResult out;
            out.error = "Those house rules are no longer saved, or are for a different game.";
            return out;
        }
    }
    const EffectiveRules effective = effectiveRulesFor(profileId, spec.rulesetId, profiles, fallbackHpMode);
    spec.pointBuy = effective.pointBuy;
    return setDraftScores(draft, spec, previous, catalog, creationRules(effective, spec));
}

} // namespace grimoire
