// EffectiveRules growth (plan Section 7): the resolved, read-only rules context a character is played under.
// Source read for the phone app's behaviour: src/engine/houseRules.ts (accessors and their fallbacks), src/engine/rest.ts
// (fullHitDiceOnLongRest), src/engine/combat.ts (deathSavesPersist, applyHealing).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <functional>
#include <map>
#include <set>

using namespace grimoire;

namespace {

using testsupport::loadCharacter;

using testsupport::srdItems;

// a profile for a 5e character whose house rules are exactly `customRules`
struct Profiled {
    std::vector<RuleProfile> profiles;
    OrderedJson entity = OrderedJson{{"rulesetId", "dnd5e-2014"}, {"customRuleProfileId", "p"}};
    explicit Profiled(const OrderedJson& customRules) {
        RuleProfile p;
        p.id = "p";
        p.baseRulesetId = "dnd5e-2014";
        p.rules = OrderedJson{{"customRules", customRules}};
        profiles.push_back(p);
    }
    EffectiveRules resolve() const { return resolveEffectiveRules(entity, profiles, "fixed"); }
};

// the value a field of EffectiveRules holds, as the catalog would write it (choices as strings, like the phone app stores them)
struct FieldView {
    const char* key;
    std::function<OrderedJson(const EffectiveRules&)> get;
};

const std::vector<FieldView>& allFieldViews() {
    static const std::vector<FieldView> views = {
        {"hpMinHalfDie", [](const EffectiveRules& r) { return OrderedJson(r.hpMinHalfDie); }},
        {"bonusFeatEveryLevel", [](const EffectiveRules& r) { return OrderedJson(r.bonusFeatEveryLevel); }},
        {"skillOverlapMode", [](const EffectiveRules& r) { return OrderedJson(r.skillOverlapMode); }},
        {"asiMode", [](const EffectiveRules& r) { return OrderedJson(r.asiMode); }},
        {"featsEnabled", [](const EffectiveRules& r) { return OrderedJson(r.featsEnabled); }},
        {"featAtCreation", [](const EffectiveRules& r) { return OrderedJson(r.featAtCreation); }},
        {"pointBuyPoints", [](const EffectiveRules& r) { return OrderedJson(r.pointBuy.budget); }},
        {"pointBuyMax", [](const EffectiveRules& r) { return OrderedJson(r.pointBuy.maximum); }},
        {"pointBuyMin", [](const EffectiveRules& r) { return OrderedJson(r.pointBuy.minimum); }},
        {"flankingMode", [](const EffectiveRules& r) { return OrderedJson(r.flankingMode); }},
        {"largeCreatureWeaponDice", [](const EffectiveRules& r) { return OrderedJson(r.largeCreatureWeaponDice); }},
        {"shortRestMinutes", [](const EffectiveRules& r) { return OrderedJson(std::to_string(r.shortRestMinutes)); }},
        {"longRestHours", [](const EffectiveRules& r) { return OrderedJson(std::to_string(r.longRestHours)); }},
        {"fullHitDiceOnLongRest", [](const EffectiveRules& r) { return OrderedJson(r.fullHitDiceOnLongRest); }},
        {"deathSavesPersist", [](const EffectiveRules& r) { return OrderedJson(r.deathSavesPersist); }},
        {"dmFullStatVisibility", [](const EffectiveRules& r) { return OrderedJson(r.dmFullStatVisibility); }},
        {"monsterHpDisplay", [](const EffectiveRules& r) { return OrderedJson(r.monsterHpDisplay); }},
        {"revealMonsterAc", [](const EffectiveRules& r) { return OrderedJson(r.revealMonsterAc); }},
        {"allowHomebrew", [](const EffectiveRules& r) { return OrderedJson(r.allowHomebrew); }},
        {"homebrewNeedsApproval", [](const EffectiveRules& r) { return OrderedJson(r.homebrewNeedsApproval); }},
        {"lockPlayerFreeEdit", [](const EffectiveRules& r) { return OrderedJson(r.lockPlayerFreeEdit); }},
    };
    return views;
}

// a fighter several levels in whose hit dice are all spent
CharacterDocument spentFighter(int levels) {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    for (int i = 1; i < levels; ++i) {
        const LevelUpResult r = levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), LevelRules{}, std::nullopt);
        REQUIRE(r.done);
    }
    doc.entity()["resources"]["hitDice"]["remaining"] = 0;
    return doc;
}

int remainingHitDice(const CharacterDocument& doc) { return doc.entity()["resources"]["hitDice"].value("remaining", -1); }

} // namespace

TEST_CASE("EffectiveRules defaults are the catalog's defaults, so an unprofiled character is played as written", "[effectiverules]") {
    const EffectiveRules defaults = resolveEffectiveRules(OrderedJson::object(), {}, "fixed");
    for (const auto& view : allFieldViews()) {
        INFO(view.key);
        const HouseRuleDef* def = nullptr;
        for (const auto& d : houseRuleCatalog()) {
            if (d.key == view.key) def = &d;
        }
        REQUIRE(def != nullptr);
        const OrderedJson got = view.get(defaults);
        if (def->kind == "number" || def->defaultValue.is_boolean() || def->defaultValue.is_string()) {
            // a catalog default stored as a string and a struct field holding a number (the rest lengths) compare by text
            CHECK(got.dump() == def->defaultValue.dump());
        }
    }
    CHECK(defaults.bloodiedThreshold == 0.5);   // the one number the catalog writes as the string "0.5"
}

TEST_CASE("every enforceable catalog setting has a field, and only the reminder-only ones are left out", "[effectiverules]") {
    for (const auto& def : houseRuleCatalog()) {
        INFO(def.key);
        if (def.reminderOnly) continue;
        if (def.key == "bloodiedThreshold") continue;   // a double, checked above
        bool covered = false;
        for (const auto& view : allFieldViews()) covered = covered || def.key == view.key;
        CHECK(covered);
    }
}

TEST_CASE("a profile's house rules are read into the resolved rules", "[effectiverules]") {
    Profiled p(OrderedJson{{"skillOverlapMode", "warn"},
                           {"asiMode", "both"},
                           {"featsEnabled", false},
                           {"featAtCreation", true},
                           {"pointBuyPoints", 30},
                           {"pointBuyMax", 14},
                           {"pointBuyMin", 9},
                           {"flankingMode", "plus_two"},
                           {"largeCreatureWeaponDice", true},
                           {"shortRestMinutes", "10"},
                           {"longRestHours", "24"},
                           {"fullHitDiceOnLongRest", true},
                           {"deathSavesPersist", true},
                           {"dmFullStatVisibility", true},
                           {"monsterHpDisplay", "percent"},
                           {"bloodiedThreshold", "0.25"},
                           {"revealMonsterAc", "after_hit"},
                           {"allowHomebrew", "global"},
                           {"homebrewNeedsApproval", true},
                           {"lockPlayerFreeEdit", true}});
    const EffectiveRules r = p.resolve();
    CHECK(r.skillOverlapMode == "warn");
    CHECK(r.asiMode == "both");
    CHECK_FALSE(r.featsEnabled);
    CHECK(r.featAtCreation);
    CHECK(r.pointBuy.budget == 30);
    CHECK(r.pointBuy.maximum == 14);
    CHECK(r.pointBuy.minimum == 9);
    CHECK(r.flankingMode == "plus_two");
    CHECK(r.largeCreatureWeaponDice);
    CHECK(r.shortRestMinutes == 10);
    CHECK(r.longRestHours == 24);
    CHECK(r.fullHitDiceOnLongRest);
    CHECK(r.deathSavesPersist);
    CHECK(r.dmFullStatVisibility);
    CHECK(r.monsterHpDisplay == "percent");
    CHECK(r.bloodiedThreshold == 0.25);
    CHECK(r.revealMonsterAc == "after_hit");
    CHECK(r.allowHomebrew == "global");
    CHECK(r.homebrewNeedsApproval);
    CHECK(r.lockPlayerFreeEdit);
}

TEST_CASE("a value of the wrong type or outside the vocabulary falls back to the default, as the phone app's accessors do", "[effectiverules]") {
    Profiled p(OrderedJson{{"asiMode", "everything"},
                           {"skillOverlapMode", 3},
                           {"flankingMode", "sideways"},
                           {"featsEnabled", "yes"},
                           {"deathSavesPersist", 1},
                           {"pointBuyPoints", "lots"},
                           {"pointBuyMax", 0},
                           {"shortRestMinutes", "soon"},
                           {"longRestHours", ""},
                           {"bloodiedThreshold", "abc"},
                           {"monsterHpDisplay", "all"},
                           {"revealMonsterAc", false},
                           {"allowHomebrew", 7}});
    const EffectiveRules r = p.resolve();
    CHECK(r.asiMode == "asi_or_feat");
    CHECK(r.skillOverlapMode == "replacement");
    CHECK(r.flankingMode == "off");
    CHECK(r.featsEnabled);               // default true, a string is not a boolean
    CHECK_FALSE(r.deathSavesPersist);
    CHECK(r.pointBuy.budget == 27);
    CHECK(r.pointBuy.maximum == 15);         // zero is "unset" there too
    CHECK(r.shortRestMinutes == 60);
    CHECK(r.longRestHours == 8);
    CHECK(r.bloodiedThreshold == 0.5);
    CHECK(r.monsterHpDisplay == "off");
    CHECK(r.revealMonsterAc == "never");
    CHECK(r.allowHomebrew == "campaign");
}

TEST_CASE("the long rest hit dice house rule restores the whole spent pool, and without it only half", "[effectiverules][rest]") {
    SECTION("off: half the character's level, rounded down") {
        CharacterDocument doc = spentFighter(6);
        REQUIRE(remainingHitDice(doc) == 0);
        const EffectiveRules rules = resolveEffectiveRules(doc.entity(), {}, "fixed");
        takeRest(doc, RestKind::Long, &srdItems(), std::nullopt, rules.fullHitDiceOnLongRest);
        CHECK(remainingHitDice(doc) == 3);
    }
    SECTION("on: every spent die comes back") {
        CharacterDocument doc = spentFighter(6);
        Profiled p(OrderedJson{{"fullHitDiceOnLongRest", true}});
        const EffectiveRules rules = p.resolve();
        REQUIRE(rules.fullHitDiceOnLongRest);
        const RestResult result = takeRest(doc, RestKind::Long, &srdItems(), std::nullopt, rules.fullHitDiceOnLongRest);
        CHECK_FALSE(result.refused);
        CHECK(remainingHitDice(doc) == 6);
    }
}

// Audit of 2026-12-07, finding 10: SRD 5.2.1 gives back every spent Hit Point Die on a long rest, SRD 5.1 half the level. A character pinned to
// long_rest revision 1, as one made before, keeps the half it was resolved with.
TEST_CASE("a 2024 character's long rest gives back every spent hit die, unless it is pinned to the earlier rest", "[effectiverules][rest]") {
    auto restedDice = [](bool pinnedToFirst) {
        CharacterDocument doc = spentFighter(8);
        doc.entity()["rulesetId"] = "dnd5e-2024";
        if (pinnedToFirst) {
            doc.entity()["pins"] = OrderedJson{{"ruleset", {{"id", "dnd5e-2024"}, {"revision", "1"}}},
                                               {"content", OrderedJson::object()},
                                               {"definitions", OrderedJson::object()},
                                               {"operations", {{"dnd5e.long_rest", 1}}},
                                               {"lockedAt", 5}};
        }
        const EffectiveRules rules = resolveEffectiveRules(doc.entity(), {}, "fixed");
        takeRest(doc, RestKind::Long, &srdItems(), std::nullopt, rules.fullHitDiceOnLongRest);
        return remainingHitDice(doc);
    };
    CHECK(restedDice(false) == 8);
    CHECK(restedDice(true) == 4);
}

TEST_CASE("the death save house rule keeps earlier failures when a character drops to zero again", "[effectiverules][hitpoints]") {
    auto dyingFighter = [] {
        CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
        OrderedJson& res = doc.entity()["resources"];
        res["hp"]["current"] = 10;
        res["hp"]["temp"] = 0;
        res["deathSaves"]["failures"] = 2;
        res["deathSaves"]["successes"] = 1;
        return doc;
    };
    const auto failures = [](const CharacterDocument& d) { return d.entity()["resources"]["deathSaves"].value("failures", -1); };
    const auto successes = [](const CharacterDocument& d) { return d.entity()["resources"]["deathSaves"].value("successes", -1); };

    SECTION("off: a fresh drop starts a fresh count") {
        CharacterDocument doc = dyingFighter();
        applyDamage(doc, 50, "", &srdItems(), false);
        CHECK(doc.entity()["resources"]["hp"].value("current", -1) == 0);
        CHECK(failures(doc) == 0);
        CHECK(successes(doc) == 0);
    }
    SECTION("on: the failures carry over, the successes still start again") {
        CharacterDocument doc = dyingFighter();
        applyDamage(doc, 50, "", &srdItems(), true);
        CHECK(failures(doc) == 2);
        CHECK(successes(doc) == 0);
        CHECK_FALSE(doc.entity()["resources"]["deathSaves"].value("stable", true));
    }
    SECTION("on: damage taken while already at zero is still one more failure, never reset") {
        CharacterDocument doc = dyingFighter();
        applyDamage(doc, 50, "", &srdItems(), true);
        applyDamage(doc, 3, "", &srdItems(), true);
        CHECK(failures(doc) == 3);
    }
    SECTION("off: healing above zero clears the failures, as the book and the phone app have it") {
        CharacterDocument doc = dyingFighter();
        applyDamage(doc, 50, "", &srdItems(), false);
        applyHealing(doc, 5, false);
        CHECK(failures(doc) == 0);
    }
    SECTION("on: healing keeps the failures, so dying again resumes the old count (interaction 6 of the benchmark)") {
        CharacterDocument doc = dyingFighter();
        applyDamage(doc, 50, "", &srdItems(), true);
        REQUIRE(failures(doc) == 2);
        applyHealing(doc, 5, true);
        CHECK(doc.entity()["resources"]["hp"].value("current", -1) == 5);
        CHECK(failures(doc) == 2);
        CHECK(successes(doc) == 0);
        applyDamage(doc, 9, "", &srdItems(), true);   // back to zero
        CHECK(failures(doc) == 2);
        applyDamage(doc, 1, "", &srdItems(), true);   // and one more while down
        CHECK(failures(doc) == 3);
    }
    SECTION("on: a long rest still clears them: that is the only thing that does") {
        CharacterDocument doc = dyingFighter();
        applyDamage(doc, 50, "", &srdItems(), true);
        takeRest(doc, RestKind::Long, &srdItems(), std::nullopt, false);
        CHECK(failures(doc) == 0);
    }
}

TEST_CASE("the rule reaches a damage taken by a beast form that spills over to the character", "[effectiverules][hitpoints]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    OrderedJson& entity = doc.entity();
    entity["resources"]["hp"]["current"] = 4;
    entity["resources"]["hp"]["temp"] = 0;
    entity["resources"]["deathSaves"]["failures"] = 2;
    entity["wildShapeState"] = OrderedJson{{"active", true}, {"formId", "none"}, {"beastHp", 3}};
    applyWildShapeDamage(doc, 20, "", false, &srdItems(), true);
    CHECK(entity["resources"]["hp"].value("current", -1) == 0);
    CHECK(entity["resources"]["deathSaves"].value("failures", -1) == 2);
}

// ── asiMode: what a class's ability score improvement level offers ───────────────────────────────────────────────────────────

namespace {

// a fighter taken to level 4 (the first ASI level) under the given rules
CharacterDocument fighterAtFour(const std::string& asiMode, bool bonusFeat = false) {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    LevelRules rules;
    rules.asiMode = asiMode;
    rules.bonusFeatEveryLevel = bonusFeat;
    for (int level = 2; level <= 4; ++level) {
        const LevelUpResult r = levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), rules, std::nullopt);
        REQUIRE(r.done);
    }
    return doc;
}

// the unresolved choices of kind "asi" that exist at level 4, by id
std::vector<std::pair<std::string, std::string>> asiChoicesAtFour(const CharacterDocument& doc) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& c : doc.entity()["choices"]) {
        if (c.value("resolved", false) || c.value("grantedAt", 0) != 4) continue;
        const OrderedJson& def = c["definition"];
        if (def.value("kind", std::string()) != "asi") continue;
        out.emplace_back(c.value("id", std::string()), def.value("allow", std::string()));
    }
    return out;
}

} // namespace

TEST_CASE("asiMode decides what an ability score improvement level offers", "[effectiverules][asi]") {
    SECTION("asi or feat (the default): the level offers both, exactly as before the setting was read") {
        const auto choices = asiChoicesAtFour(fighterAtFour("asi_or_feat"));
        REQUIRE(choices.size() == 1);
        CHECK(choices[0].second.empty());   // no restriction written: either
    }
    SECTION("asi only") {
        const auto choices = asiChoicesAtFour(fighterAtFour("asi_only"));
        REQUIRE(choices.size() == 1);
        CHECK(choices[0].second == "asi");
    }
    SECTION("feat only") {
        const auto choices = asiChoicesAtFour(fighterAtFour("feat_only"));
        REQUIRE(choices.size() == 1);
        CHECK(choices[0].second == "feat");
    }
    SECTION("both: the class's choice becomes the ability score improvement and a second, feat-only choice opens beside it") {
        const auto choices = asiChoicesAtFour(fighterAtFour("both"));
        REQUIRE(choices.size() == 2);
        int asiOnly = 0, featOnly = 0;
        for (const auto& c : choices) {
            if (c.second == "asi") ++asiOnly;
            if (c.second == "feat") ++featOnly;
        }
        CHECK(asiOnly == 1);
        CHECK(featOnly == 1);
    }
    SECTION("an unrecognised mode is the default") { CHECK(asiChoicesAtFour(fighterAtFour("whatever")).size() == 1); }
}

TEST_CASE("both with the bonus feat house rule is one improvement and two feats, never a second improvement", "[effectiverules][asi]") {
    const auto choices = asiChoicesAtFour(fighterAtFour("both", true));
    int asiOnly = 0, featOnly = 0, either = 0;
    for (const auto& c : choices) {
        if (c.second == "asi") ++asiOnly;
        else if (c.second == "feat") ++featOnly;
        else ++either;
    }
    CHECK(asiOnly == 1);
    CHECK(featOnly == 2);   // the pair's feat, and the bonus feat
    CHECK(either == 0);
}

TEST_CASE("a choice that allows only one path refuses the other", "[effectiverules][asi]") {
    FeatPick grappler;
    grappler.featId = "grappler";

    SECTION("an asi-only choice will not take a feat, and takes the improvement") {
        CharacterDocument doc = fighterAtFour("asi_only");
        const std::string id = asiChoicesAtFour(doc).front().first;
        const ChoiceResult feat = applyFeat(doc, id, grappler, 20, srdItems());
        CHECK_FALSE(feat.done);
        CHECK(feat.note.find("ability score") != std::string::npos);
        const ChoiceResult asi = applyAsi(doc, id, {{"str", 2}}, 20, srdItems());
        CHECK(asi.done);
    }
    SECTION("a feat-only choice will not take an improvement, and takes the feat") {
        CharacterDocument doc = fighterAtFour("feat_only");
        const std::string id = asiChoicesAtFour(doc).front().first;
        const ChoiceResult asi = applyAsi(doc, id, {{"str", 2}}, 20, srdItems());
        CHECK_FALSE(asi.done);
        CHECK(asi.note.find("feat") != std::string::npos);
        const ChoiceResult feat = applyFeat(doc, id, grappler, 20, srdItems());
        CHECK(feat.done);
    }
    SECTION("both: the improvement and the feat are two separate decisions, each on its own choice") {
        CharacterDocument doc = fighterAtFour("both");
        std::string asiId, featId;
        for (const auto& [id, allow] : asiChoicesAtFour(doc)) (allow == "asi" ? asiId : featId) = id;
        REQUIRE_FALSE(asiId.empty());
        REQUIRE_FALSE(featId.empty());
        const int strBefore = doc.entity()["stats"].value("str", 0);
        CHECK(applyAsi(doc, asiId, {{"str", 2}}, 20, srdItems()).done);
        CHECK(doc.entity()["stats"].value("str", 0) == strBefore + 2);
        CHECK_FALSE(applyAsi(doc, featId, {{"str", 2}}, 20, srdItems()).done);   // the feat's slot is not a second improvement
        CHECK(applyFeat(doc, featId, grappler, 20, srdItems()).done);
        CHECK(asiChoicesAtFour(doc).empty());
    }
}

TEST_CASE("the pending choice row tells the window which paths it may offer", "[effectiverules][asi]") {
    CharacterDocument doc = fighterAtFour("both");
    int asiRows = 0, featRows = 0;
    for (const auto& row : describePendingChoices(doc, srdItems())) {
        if (row.value("kind", std::string()) != "asi") continue;
        const std::string allow = row.value("allow", std::string());
        if (allow == "asi") ++asiRows;
        if (allow == "feat") ++featRows;
    }
    CHECK(asiRows == 1);
    CHECK(featRows == 1);

    CharacterDocument plain = fighterAtFour("asi_or_feat");
    for (const auto& row : describePendingChoices(plain, srdItems())) {
        if (row.value("kind", std::string()) == "asi") CHECK(row.value("allow", std::string()) == "either");
    }
}

// ── featsEnabled: a table that does not use feats ────────────────────────────────────────────────────────────────────────────

namespace {

CharacterDocument fighterAtFourWithoutFeats(const std::string& asiMode, bool bonusFeat = false) {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    LevelRules rules;
    rules.asiMode = asiMode;
    rules.bonusFeatEveryLevel = bonusFeat;
    rules.featsEnabled = false;
    for (int level = 2; level <= 4; ++level) REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), rules, std::nullopt).done);
    return doc;
}

} // namespace

TEST_CASE("with feats off an improvement level offers only the improvement, whatever asiMode says", "[effectiverules][feats]") {
    for (const char* mode : {"asi_or_feat", "asi_only", "feat_only", "both"}) {
        INFO(mode);
        const auto choices = asiChoicesAtFour(fighterAtFourWithoutFeats(mode));
        REQUIRE(choices.size() == 1);        // "both" opens no second, feat choice
        CHECK(choices[0].second == "asi");
    }
}

TEST_CASE("with feats off the bonus feat house rule opens nothing", "[effectiverules][feats]") {
    const CharacterDocument doc = fighterAtFourWithoutFeats("asi_or_feat", true);
    for (const auto& c : doc.entity()["choices"]) CHECK(c.value("id", std::string()).rfind("bonus_feat_lvl", 0) != 0);
}

TEST_CASE("with feats off no choice will take a feat", "[effectiverules][feats]") {
    FeatPick grappler;
    grappler.featId = "grappler";

    SECTION("a choice that allowed either, written before the rule changed") {
        CharacterDocument doc = fighterAtFour("asi_or_feat");
        const std::string id = asiChoicesAtFour(doc).front().first;
        const ChoiceResult r = applyFeat(doc, id, grappler, 20, srdItems(), false);
        CHECK_FALSE(r.done);
        CHECK(r.note.find("Feats are not allowed") != std::string::npos);
        CHECK(applyFeat(doc, id, grappler, 20, srdItems(), true).done);   // and with feats on, the same choice takes it
    }
    SECTION("the window is told: such a row offers only the improvement") {
        const CharacterDocument doc = fighterAtFour("asi_or_feat");
        for (const auto& row : describePendingChoices(doc, srdItems(), false)) {
            if (row.value("kind", std::string()) == "asi") CHECK(row.value("allow", std::string()) == "asi");
        }
    }
    SECTION("a choice that was only ever a feat cannot be taken, and says so") {
        const CharacterDocument doc = fighterAtFour("both");   // one improvement, one feat-only choice
        int unavailable = 0;
        for (const auto& row : describePendingChoices(doc, srdItems(), false)) {
            if (row.value("kind", std::string()) != "asi" || row.value("mode", std::string()) != "unsupported") continue;
            ++unavailable;
            CHECK(row.value("reason", std::string()).find("Feats are not allowed") != std::string::npos);
        }
        CHECK(unavailable == 1);
    }
}

// ── skillOverlapMode: a class's skill picks that the background already covers ────────────────────────────────────────────────

namespace {

struct SkillChoiceSetup {
    CharacterDocument doc;
    std::string choiceId;
};

// An acolyte fighter (the background trains insight and religion) whose class skill choice is reshaped into a pool of three skills, two of
// them already trained, with two picks to make: one pick can be made from the class list, so one is short.
SkillChoiceSetup shortfallCharacter(int count = 2) {
    CharacterSpec spec;
    spec.id = "overlap-test";
    spec.name = "Test";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    SkillChoiceSetup out{*made.character, ""};
    OrderedJson& entity = out.doc.entity();
    REQUIRE(entity["skills"]["skills"]["insight"].value("trained", false));
    REQUIRE(entity["skills"]["skills"]["religion"].value("trained", false));
    REQUIRE_FALSE(entity["skills"]["skills"]["history"].value("trained", false));
    for (auto& c : entity["choices"]) {
        if (c.value("resolved", false) || c["definition"].value("kind", std::string()) != "skill") continue;
        OrderedJson pool = OrderedJson::array();
        for (const char* skill : {"insight", "religion", "history"}) {
            pool.push_back(OrderedJson{{"id", skill}, {"label", skill}, {"value", skill}});
        }
        c["definition"]["pool"] = pool;
        c["definition"]["count"] = count;
        out.choiceId = c.value("id", std::string());
        break;
    }
    REQUIRE_FALSE(out.choiceId.empty());
    return out;
}

OrderedJson skillRow(const CharacterDocument& doc, const std::string& id, const std::string& mode) {
    for (const auto& row : describePendingChoices(doc, srdItems(), true, mode)) {
        if (row.value("id", std::string()) == id) return row;
    }
    FAIL("the skill choice is not listed");
    return OrderedJson();
}

std::vector<std::string> optionIds(const OrderedJson& row, const char* flag = nullptr) {
    std::vector<std::string> out;
    for (const auto& o : row["options"]) {
        if (!flag || o.value(flag, false)) out.push_back(o.value("id", std::string()));
    }
    return out;
}

bool trainedIn(const CharacterDocument& doc, const char* skill) { return doc.entity()["skills"]["skills"][skill].value("trained", false); }

} // namespace

TEST_CASE("replacement mode opens extra skills when the background leaves the class list short, and loses no pick", "[effectiverules][skills]") {
    const SkillChoiceSetup s = shortfallCharacter();
    const OrderedJson row = skillRow(s.doc, s.choiceId, "replacement");
    CHECK(row.value("achievable", -1) == 2);
    // the class list is still shown, with the skills the background already gave marked
    const auto trained = optionIds(row, "alreadyTrained");
    CHECK(trained == std::vector<std::string>{"insight", "religion"});
    // and skills from outside it are offered in their place, none of them one the character already has
    const auto replacements = optionIds(row, "replacement");
    REQUIRE_FALSE(replacements.empty());
    for (const auto& id : replacements) {
        INFO(id);
        CHECK(id.rfind("repl_", 0) == 0);
        CHECK_FALSE(trainedIn(s.doc, id.substr(5).c_str()));
        CHECK(id != "repl_history");   // history is in the class list, not a replacement
    }
}

TEST_CASE("every skill offered names the ability it is based on", "[effectiverules][skills]") {
    SkillChoiceSetup s = shortfallCharacter();
    const auto abilityOf = [](const OrderedJson& row, const std::string& id) {
        for (const auto& o : row["options"])
            if (o.value("id", std::string()) == id) return o.value("ability", std::string());
        return std::string("not offered");
    };
    const OrderedJson row = skillRow(s.doc, s.choiceId, "replacement");
    CHECK(abilityOf(row, "history") == "int");
    CHECK(abilityOf(row, "insight") == "wis");
    CHECK(abilityOf(row, "repl_stealth") == "dex");   // a replacement from outside the list
    for (auto& c : s.doc.entity()["choices"])
        if (c.value("id", std::string()) == s.choiceId) c["definition"]["kind"] = "expertise";
    CHECK(abilityOf(skillRow(s.doc, s.choiceId, "replacement"), "religion") == "int");
}

TEST_CASE("warn mode keeps the class list and says how many picks the overlap costs", "[effectiverules][skills]") {
    const SkillChoiceSetup s = shortfallCharacter();
    const OrderedJson row = skillRow(s.doc, s.choiceId, "warn");
    CHECK(row.value("achievable", -1) == 1);
    CHECK(optionIds(row, "replacement").empty());
    CHECK(optionIds(row).size() == 3);
}

TEST_CASE("when the background leaves enough of the class list, neither mode changes anything", "[effectiverules][skills]") {
    const SkillChoiceSetup s = shortfallCharacter(1);   // one pick, and history is free
    for (const char* mode : {"replacement", "warn"}) {
        INFO(mode);
        const OrderedJson row = skillRow(s.doc, s.choiceId, mode);
        CHECK(row.value("achievable", -1) == 1);
        CHECK(optionIds(row, "replacement").empty());
    }
}

TEST_CASE("a replacement pick is taken, validated, and only where the table allows it", "[effectiverules][skills]") {
    SECTION("replacement mode: a class skill and a skill from outside the list") {
        SkillChoiceSetup s = shortfallCharacter();
        const ChoiceResult r = resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history", "repl_stealth"}, srdItems(), "replacement");
        CHECK(r.done);
        CHECK(trainedIn(s.doc, "history"));
        CHECK(trainedIn(s.doc, "stealth"));
    }
    SECTION("replacement mode: two replacements are fine too, the class list was not enough on its own") {
        SkillChoiceSetup s = shortfallCharacter();
        CHECK(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"repl_stealth", "repl_arcana"}, srdItems(), "replacement").done);
    }
    SECTION("warn mode refuses a replacement") {
        SkillChoiceSetup s = shortfallCharacter();
        const ChoiceResult r = resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history", "repl_stealth"}, srdItems(), "warn");
        CHECK_FALSE(r.done);
        CHECK_FALSE(trainedIn(s.doc, "stealth"));
    }
    SECTION("warn mode takes the pick padded with a skill already held, which is what the loss means") {
        SkillChoiceSetup s = shortfallCharacter();
        CHECK(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history", "insight"}, srdItems(), "warn").done);
        CHECK(trainedIn(s.doc, "history"));
    }
    SECTION("a replacement is refused when the class list was enough") {
        SkillChoiceSetup s = shortfallCharacter(1);
        CHECK_FALSE(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"repl_stealth"}, srdItems(), "replacement").done);
    }
    SECTION("a replacement must name a skill the character does not have") {
        SkillChoiceSetup s = shortfallCharacter();
        CHECK_FALSE(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history", "repl_insight"}, srdItems(), "replacement").done);   // already trained
        CHECK_FALSE(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history", "repl_bogus"}, srdItems(), "replacement").done);     // not a skill
        CHECK_FALSE(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"repl_stealth", "repl_stealth"}, srdItems(), "replacement").done);   // twice
    }
}

// ── shortRestMinutes / longRestHours: how long a rest takes in the fiction ────────────────────────────────────────────────────

TEST_CASE("a rest's length is told the way a table would say it", "[effectiverules][rest]") {
    CHECK(restLengthText(1) == "1 min");
    CHECK(restLengthText(10) == "10 min");
    CHECK(restLengthText(60) == "1 hour");
    CHECK(restLengthText(120) == "2 hours");
    CHECK(restLengthText(8 * 60) == "8 hours");
    CHECK(restLengthText(24 * 60) == "24 hours");
    CHECK(restLengthText(90) == "90 min");   // not a whole number of hours
}

TEST_CASE("a profile's rest lengths are read, in minutes, and drive the text", "[effectiverules][rest]") {
    Profiled p(OrderedJson{{"shortRestMinutes", "10"}, {"longRestHours", "24"}});
    const EffectiveRules r = p.resolve();
    CHECK(r.shortRestMinutes == 10);
    CHECK(r.longRestHours == 24);
    CHECK(restLengthText(r.shortRestMinutes) == "10 min");
    CHECK(restLengthText(r.longRestHours * 60) == "24 hours");
}

// ── flankingMode: a table rule about attacks, told on the attacks ─────────────────────────────────────────────────────────────

TEST_CASE("a flanking house rule is told as a table rule, and the book's is silent", "[effectiverules][flanking]") {
    CHECK(flankingNote("off").empty());
    CHECK(flankingNote("").empty());
    CHECK(flankingNote("sideways").empty());
    CHECK(flankingNote("advantage") == "Flanking: advantage on melee attacks (table rule)");
    CHECK(flankingNote("plus_two") == "Flanking: +2 to hit (table rule)");
}

// ── largeCreatureWeaponDice: a Large creature rolls double weapon dice ────────────────────────────────────────────────────────

namespace {

// the SRD plus three homebrew species (one Large, one Huge, one Small) and a sword with no authored attack, which is the case that gets the
// basic weapon attack card
const ItemCatalog& sizedItems() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c;
        for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
            c.addPack(OrderedJson::parse(testsupport::readFixture(file)));
        }
        c.addPack(OrderedJson::parse(
            R"({"formatVersion":1,"packType":"content-pack","homebrew":{"races":[
                 {"id":"ogre_kin","name":"Ogre-kin","size":"Large","features":[]},
                 {"id":"hill_giant","name":"Hill giant","size":"Huge","features":[]},
                 {"id":"sprite","name":"Sprite","size":"Small","features":[]}],
                "items":[{"id":"plain_sword","name":"Plain sword","weight":3,"features":[{"id":"plain_sword_dmg","name":"Plain sword","description":"1d8 slashing.","source":{"kind":"item","refId":"plain_sword"},"level":null,"effects":[],"actions":[],"choices":[],"passive":false,"abilityEffects":[{"type":"damage","dice":"1d8","damageType":"slashing"}]}]}]}})"));
        return c;
    }();
    return catalog;
}

[[maybe_unused]] OrderedJson entityOfRace(const std::string& raceId) { return OrderedJson{{"identity", OrderedJson{{"raceId", raceId}}}, {"features", OrderedJson::array()}}; }

// a human fighter with a plain sword in hand, optionally of another species
CharacterDocument armedFighter(const std::string& raceId = "human") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    REQUIRE(addItem(doc, testsupport::ids(), "plain_sword", &sizedItems()).changed);
    REQUIRE(equipItem(doc, testsupport::ids(), "plain_sword", "", &sizedItems()).changed);
    doc.entity()["identity"]["raceId"] = raceId;
    return doc;
}

std::string swordCardText(const CharacterDocument& doc, bool rule) {
    for (const auto& card : generateActionCards(doc, &sizedItems(), rule).cards) {
        if (card.value("featureId", std::string()).find("_basic_weapon_attack") != std::string::npos) return card.value("layer2", std::string());
    }
    return std::string();
}

} // namespace

TEST_CASE("dice are doubled by their count, and nothing else in the text moves", "[effectiverules][dice]") {
    CHECK(doubleDice("1d8") == "2d8");
    CHECK(doubleDice("2d6") == "4d6");
    CHECK(doubleDice("1d12") == "2d12");
    CHECK(doubleDice("1d6 + 1d4") == "2d6 + 2d4");   // each group, as the phone app does
    CHECK(doubleDice("1") == "1");                    // an unarmed strike's flat damage is not dice
    CHECK(doubleDice("") == "");
}

TEST_CASE("only a Large creature at a table with the rule gets double weapon dice on the weapon card", "[effectiverules][dice]") {
    SECTION("rule on, Large: doubled") {
        const CharacterDocument doc = armedFighter("ogre_kin");
        CHECK(swordCardText(doc, true).find("2d8") != std::string::npos);
    }
    SECTION("rule on, not Large: as printed") {
        const CharacterDocument doc = armedFighter("human");
        const std::string text = swordCardText(doc, true);
        CHECK(text.find("1d8") != std::string::npos);
        CHECK(text.find("2d8") == std::string::npos);
    }
    SECTION("rule off, Large: as printed") {
        const CharacterDocument doc = armedFighter("ogre_kin");
        CHECK(swordCardText(doc, false).find("1d8") != std::string::npos);
    }
    SECTION("the unarmed strike is not a weapon: its damage is left alone") {
        const CharacterDocument doc = armedFighter("ogre_kin");
        for (const auto& card : generateActionCards(doc, &sizedItems(), true).cards) {
            if (card.value("featureId", std::string()) == "unarmed_strike") CHECK(card.value("layer2", std::string()).find("2d") == std::string::npos);
        }
    }
}

TEST_CASE("the double dice rule is for weapons: an unarmed strike's die is left alone", "[effectiverules][dice]") {
    const OrderedJson sword = OrderedJson{{"id", "longsword"}, {"damageDice", "1d8"}};
    const OrderedJson fist = OrderedJson{{"id", "unarmed_strike"}, {"damageDice", "1d4"}};   // a Monk's martial arts die, say
    CHECK(attackDiceFor(sword, true) == "2d8");
    CHECK(attackDiceFor(sword, false) == "1d8");
    CHECK(attackDiceFor(fist, true) == "1d4");
    CHECK(attackDiceFor(fist, false) == "1d4");
}

// ── MIG-008: healing is one policy, whatever heals ────────────────────────────────────────────────────────────────────────────

namespace {

// a fighter at 0 hit points with two failed death saves and a regeneration feature that heals what was lost recently
CharacterDocument regeneratingFighter() {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    OrderedJson& entity = doc.entity();
    entity["resources"]["hp"]["current"] = 0;
    entity["resources"]["hp"]["temp"] = 0;
    entity["resources"]["deathSaves"]["failures"] = 2;
    entity["resources"]["deathSaves"]["successes"] = 1;
    entity["turnCounter"] = 3;
    entity["damageLog"] = OrderedJson::array({OrderedJson{{"turn", 3}, {"amount", 6}, {"type", "slashing"}}});
    entity["features"].push_back(OrderedJson{
        {"id", "regeneration"},
        {"name", "Regeneration"},
        {"isActive", true},
        {"level", nullptr},
        {"passive", false},
        {"effects", OrderedJson::array()},
        {"actions", OrderedJson::array()},
        {"choices", OrderedJson::array()},
        {"activation", OrderedJson{{"actionType", "action"}, {"resourceCost", nullptr}, {"range", "self"}, {"target", "self"}, {"requiresSave", nullptr}}},
        {"abilityEffects", OrderedJson::array({OrderedJson{{"type", "heal_from_damage_taken"}, {"turnsBack", 3}, {"fraction", 1.0}}})}});
    return doc;
}

CardUse useRegeneration(bool persist) {
    CardUse use;
    use.featureId = "regeneration";
    use.bypassIncapacitated = true;   // the character is at 0 hit points
    use.deathSavesPersist = persist;
    return use;
}

} // namespace

TEST_CASE("regeneration heals the same way every other healing does under the death save rule", "[effectiverules][hitpoints][mig008]") {
    SECTION("the book's rule: healing above zero clears the failures") {
        CharacterDocument doc = regeneratingFighter();
        const CardUseResult r = useActionCard(doc, useRegeneration(false), &srdItems());
        REQUIRE(r.used);
        CHECK(doc.entity()["resources"]["hp"].value("current", -1) == 6);
        CHECK(doc.entity()["resources"]["deathSaves"].value("failures", -1) == 0);
    }
    SECTION("the persist rule: the failures stay, as they do when healing is applied any other way") {
        CharacterDocument doc = regeneratingFighter();
        const CardUseResult r = useActionCard(doc, useRegeneration(true), &srdItems());
        REQUIRE(r.used);
        CHECK(doc.entity()["resources"]["hp"].value("current", -1) == 6);
        CHECK(doc.entity()["resources"]["deathSaves"].value("failures", -1) == 2);
        CHECK(doc.entity()["resources"]["deathSaves"].value("successes", -1) == 0);   // successes still start again
    }
}

// ── MIG-007: which skills fill a smaller pick is core's decision, not the dialog's ───────────────────────────────────────────────

TEST_CASE("under a warn table core fills a short skill pick with the skills already held", "[effectiverules][skills][mig007]") {
    SECTION("the person's picks alone are enough") {
        SkillChoiceSetup s = shortfallCharacter();   // two picks, one of which the background already covers twice over
        const ChoiceResult r = resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history"}, srdItems(), "warn");
        REQUIRE(r.done);
        CHECK(trainedIn(s.doc, "history"));
        // stored as the phone app stores it: the picks, then the held skills that fill the count, in the list's order
        for (const auto& c : s.doc.entity()["choices"]) {
            if (c.value("id", std::string()) != s.choiceId) continue;
            const OrderedJson& taken = c["selections"];
            REQUIRE(taken.size() == 2);
            CHECK(taken[0].get<std::string>() == "history");
            CHECK(taken[1].get<std::string>() == "insight");
        }
    }
    SECTION("the full, padded list is still accepted, as before") {
        SkillChoiceSetup s = shortfallCharacter();
        CHECK(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history", "insight"}, srdItems(), "warn").done);
    }
    SECTION("fewer picks than the table lets you take are refused") {
        SkillChoiceSetup s = shortfallCharacter();
        CHECK_FALSE(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {}, srdItems(), "warn").done);
    }
    SECTION("a short pick is not padded when the class list was long enough") {
        SkillChoiceSetup s = shortfallCharacter(1);   // one pick, history is free
        CHECK_FALSE(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {}, srdItems(), "warn").done);
    }
    SECTION("a replacement table never pads: it asks for every pick") {
        SkillChoiceSetup s = shortfallCharacter();
        CHECK_FALSE(resolveChoice(s.doc, testsupport::ids(), s.choiceId, {"history"}, srdItems(), "replacement").done);
    }
}

TEST_CASE("the pending skill row tells the dialog how many skills are held and how many replacements are open", "[effectiverules][skills][mig007]") {
    const SkillChoiceSetup s = shortfallCharacter();
    const OrderedJson replacement = skillRow(s.doc, s.choiceId, "replacement");
    CHECK(replacement.value("held", -1) == 2);
    CHECK(replacement.value("replacements", -1) == static_cast<int>(optionIds(replacement, "replacement").size()));
    CHECK(replacement.value("replacements", -1) > 0);
    const OrderedJson warn = skillRow(s.doc, s.choiceId, "warn");
    CHECK(warn.value("held", -1) == 2);
    CHECK(warn.value("replacements", -1) == 0);
}

// ── MIG-020 (constitution item 4): every house-rule setting has a recorded mode ─────────────────────────────────────────────────

namespace {

enum class Mode {
    Automatic,        // the app enforces it
    Assisted,         // the app does part of it and says what the table does
    ManualDisclosed,  // the table resolves it; the sheet says so
    Unconsumed        // saved and read nowhere yet; the audit says so (MIG-023, MIG-027)
};

// the mode of each setting as docs/architecture/CONFORMANCE_AUDIT.md records it: a new setting cannot be added without choosing one here
const std::map<std::string, Mode>& recordedModes() {
    static const std::map<std::string, Mode> modes = {
        {"skillOverlapMode", Mode::Assisted},
        {"asiMode", Mode::Automatic},
        {"featsEnabled", Mode::Automatic},
        {"bonusFeatEveryLevel", Mode::Automatic},
        {"featAtCreation", Mode::Automatic},
        {"pointBuyPoints", Mode::Automatic},
        {"pointBuyMax", Mode::Automatic},
        {"pointBuyMin", Mode::Automatic},
        {"flankingMode", Mode::ManualDisclosed},
        {"hpMinHalfDie", Mode::Automatic},
        {"largeCreatureWeaponDice", Mode::Assisted},
        {"critMaxPlusRoll", Mode::ManualDisclosed},
        {"shortRestMinutes", Mode::ManualDisclosed},
        {"longRestHours", Mode::ManualDisclosed},
        {"fullHitDiceOnLongRest", Mode::Automatic},
        {"deathSavesPersist", Mode::Automatic},
        {"dmFullStatVisibility", Mode::Unconsumed},
        {"monsterHpDisplay", Mode::Unconsumed},
        {"bloodiedThreshold", Mode::Unconsumed},
        {"revealMonsterAc", Mode::Unconsumed},
        {"allowHomebrew", Mode::Unconsumed},
        {"homebrewNeedsApproval", Mode::Unconsumed},
        {"lockPlayerFreeEdit", Mode::Automatic},
        {"reminderPotionsBonusAction", Mode::ManualDisclosed},
        {"reminderBonusActionSpellFree", Mode::ManualDisclosed},
        {"reminderUnlimitedRituals", Mode::ManualDisclosed},
        {"reminderOaForcedMovement", Mode::ManualDisclosed},
    };
    return modes;
}

} // namespace

TEST_CASE("every house-rule setting has a recorded mode, and the mode agrees with what the catalog and EffectiveRules say",
          "[effectiverules][mig020][conformance]") {
    std::set<std::string> catalogKeys;
    for (const auto& def : houseRuleCatalog()) {
        INFO(def.key);
        catalogKeys.insert(def.key);
        const auto it = recordedModes().find(def.key);
        REQUIRE(it != recordedModes().end());   // a setting added without a mode fails here
        // a reminder-only setting is table-resolved (and so are three more that the sheet words itself: flanking and the two rest lengths)
        if (def.reminderOnly) CHECK(it->second == Mode::ManualDisclosed);
        if (it->second == Mode::ManualDisclosed && !def.reminderOnly)
            CHECK((def.key == "flankingMode" || def.key == "shortRestMinutes" || def.key == "longRestHours"));
        // what the app enforces or assists is read into EffectiveRules (the bloodied threshold is a double kept apart, and is unconsumed anyway)
        if (it->second == Mode::Automatic || it->second == Mode::Assisted) {
            bool read = false;
            for (const auto& view : allFieldViews()) read = read || view.key == def.key;
            CHECK(read);
        }
    }
    for (const auto& [key, mode] : recordedModes()) {
        INFO(key);
        CHECK(catalogKeys.count(key) == 1);   // a recorded mode for a setting that no longer exists is stale
    }
    // the settings saved and read nowhere are exactly the ones the audit lists: wiring one means updating this, and the audit with it
    std::set<std::string> unconsumed;
    for (const auto& [key, mode] : recordedModes())
        if (mode == Mode::Unconsumed) unconsumed.insert(key);
    CHECK(unconsumed ==
          std::set<std::string>{"dmFullStatVisibility", "monsterHpDisplay", "bloodiedThreshold", "revealMonsterAc", "allowHomebrew", "homebrewNeedsApproval"});
}
