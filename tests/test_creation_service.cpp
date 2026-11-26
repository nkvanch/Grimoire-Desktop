// MIG-011: making a character under a table's rules is one core service. The view model used to check the profile, resolve the table's
// rules, map the hit point mode and attach the profile itself; each refusal and each mapping is a core case now.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterSpec fighter(int level = 1) {
    CharacterSpec s;
    s.id = "made";
    s.name = "Made";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    s.level = level;
    return s;
}

RuleProfile profile(const std::string& id, const std::string& baseRuleset, const OrderedJson& rules) {
    RuleProfile p;
    p.id = id;
    p.name = id;
    p.baseRulesetId = baseRuleset;
    p.rules = rules;
    return p;
}

int maxHp(const CreationResult& r) { return r.character->entity()["resources"]["hp"].value("maximum", 0); }

} // namespace

TEST_CASE("a character needs a name", "[creation][mig011]") {
    CharacterSpec spec = fighter();
    spec.name = "   ";
    const CreationResult r = createCharacterUnderProfile(spec, testsupport::ids(), "", {}, "fixed", srdItems());
    CHECK_FALSE(r.character);
    CHECK(r.error == "Give the character a name.");
}

TEST_CASE("the house rules a character is made under must be saved and for the same game", "[creation][mig011]") {
    const std::vector<RuleProfile> profiles = {profile("mine", "dnd5e-2014", OrderedJson::object()), profile("other", "pf2e", OrderedJson::object())};

    const CreationResult gone = createCharacterUnderProfile(fighter(), testsupport::ids(), "deleted", profiles, "fixed", srdItems());
    CHECK_FALSE(gone.character);
    CHECK(gone.error == "That set of house rules is no longer saved.");

    const CreationResult wrongGame = createCharacterUnderProfile(fighter(), testsupport::ids(), "other", profiles, "fixed", srdItems());
    CHECK_FALSE(wrongGame.character);
    CHECK(wrongGame.error == "Those house rules are for a different game than this character.");

    const CreationResult fine = createCharacterUnderProfile(fighter(), testsupport::ids(), "mine", profiles, "fixed", srdItems());
    REQUIRE(fine.character);
    CHECK(fine.character->entity().value("customRuleProfileId", std::string()) == "mine");   // the character names its table

    const CreationResult asWritten = createCharacterUnderProfile(fighter(), testsupport::ids(), "", profiles, "fixed", srdItems());
    REQUIRE(asWritten.character);
    CHECK_FALSE(asWritten.character->entity().contains("customRuleProfileId"));
}

TEST_CASE("the hit points follow the table's mode, and a rolling table is made with the average", "[creation][mig011]") {
    const std::vector<RuleProfile> profiles = {profile("max", "dnd5e-2014", OrderedJson{{"hpMode", "max"}}),
                                               profile("rolled", "dnd5e-2014", OrderedJson{{"hpMode", "rolled"}})};
    // a d10 fighter of level 3: the first level is the whole die either way; each later one is the average (6) or the whole die (10)
    const CreationResult fixed = createCharacterUnderProfile(fighter(3), testsupport::ids(), "", profiles, "fixed", srdItems());
    const CreationResult full = createCharacterUnderProfile(fighter(3), testsupport::ids(), "max", profiles, "fixed", srdItems());
    const CreationResult rolled = createCharacterUnderProfile(fighter(3), testsupport::ids(), "rolled", profiles, "fixed", srdItems());
    REQUIRE(fixed.character);
    REQUIRE(full.character);
    REQUIRE(rolled.character);
    CHECK(maxHp(full) - maxHp(fixed) == 2 * (10 - 6));
    CHECK(maxHp(rolled) == maxHp(fixed));    // no rolls are asked for at creation
    // with no profile the device-wide default decides
    const CreationResult deviceMax = createCharacterUnderProfile(fighter(3), testsupport::ids(), "", profiles, "max", srdItems());
    REQUIRE(deviceMax.character);
    CHECK(maxHp(deviceMax) == maxHp(full));
}

TEST_CASE("a point buy is held to the table's own budget", "[creation][mig011]") {
    const std::vector<RuleProfile> profiles = {profile("tight", "dnd5e-2014", OrderedJson{{"customRules", OrderedJson{{"pointBuyPoints", 20}}}})};
    CharacterSpec spec = fighter();
    spec.scoreMethod = "pointbuy";   // 15 14 13 12 10 8 costs 27

    CHECK(createCharacterUnderProfile(spec, testsupport::ids(), "", profiles, "fixed", srdItems()).character);      // the book's 27
    const CreationResult tight = createCharacterUnderProfile(spec, testsupport::ids(), "tight", profiles, "fixed", srdItems());
    CHECK_FALSE(tight.character);
    CHECK(tight.error.find("20") != std::string::npos);
}

TEST_CASE("the rules for a character about to be made are resolved as for a finished one", "[creation][mig011]") {
    const std::vector<RuleProfile> profiles = {profile("heroic", "dnd5e-2014", OrderedJson{{"customRules", OrderedJson{{"featAtCreation", true}}}})};
    CHECK(effectiveRulesFor("heroic", "dnd5e-2014", profiles, "fixed").featAtCreation);
    CHECK_FALSE(effectiveRulesFor("", "dnd5e-2014", profiles, "fixed").featAtCreation);
    CHECK_FALSE(effectiveRulesFor("heroic", "pf2e", profiles, "fixed").featAtCreation);   // another game: the profile does not apply
    CHECK(effectiveRulesFor("", "dnd5e-2014", profiles, "max").hpMode == "max");          // the device default
}

// ── the level a class unlocks its subclass at (CRE-08) ───────────────────────────────────────────────────────────────────────

TEST_CASE("the level a class offers its subclass at is read from its record, for the SRD classes and a homebrew one", "[creation][cre-08]") {
    // the SRD classes carry a pending subclass choice at that level (2014: cleric, sorcerer and warlock at 1, wizard and druid at 2, the rest at 3;
    // 2024: all at 3). None carries a "subclass_unlock" grant, which is how the homebrew builder writes it.
    const std::map<std::string, int> expected = {{"cleric", 1},      {"sorcerer", 1},     {"warlock", 1},      {"wizard", 2},        {"druid", 2},
                                                 {"fighter", 3},     {"rogue", 3},        {"barbarian", 3},    {"ranger", 3},        {"paladin", 3},
                                                 {"bard", 3},        {"monk", 3},         {"cleric_2024", 3},  {"sorcerer_2024", 3}, {"warlock_2024", 3},
                                                 {"wizard_2024", 3}, {"druid_2024", 3},   {"fighter_2024", 3}, {"rogue_2024", 3},    {"barbarian_2024", 3},
                                                 {"ranger_2024", 3}, {"paladin_2024", 3}, {"bard_2024", 3},    {"monk_2024", 3}};
    for (const auto& [classId, level] : expected) {
        const OrderedJson* record = srdItems().findClass(classId);
        INFO(classId);
        REQUIRE(record != nullptr);
        CHECK(subclassUnlockLevel(*record) == level);
    }

    auto classWith = [](const OrderedJson& entries) {
        OrderedJson c = OrderedJson::object();
        c["id"] = "invented";
        c["name"] = "Invented";
        c["hitDie"] = 8;
        c["rawProgression"] = OrderedJson{{"classId", "invented"}, {"entries", entries}};
        return c;
    };
    auto entry = [](int level, const OrderedJson& grants, const OrderedJson& choices) {
        return OrderedJson{{"level", level}, {"hpDie", 8}, {"grants", grants}, {"choices", choices}};
    };
    const OrderedJson unlockGrant = OrderedJson::array({OrderedJson{{"kind", "subclass_unlock"}, {"value", OrderedJson::object()}}});
    const OrderedJson subclassChoice = OrderedJson::array({OrderedJson{{"id", "pick"}, {"kind", "subclass"}, {"count", 1}}});
    const OrderedJson none = OrderedJson::array();

    CHECK(subclassUnlockLevel(classWith(OrderedJson::array({entry(1, none, none), entry(2, none, none)}))) == 0);              // no subclass at all
    CHECK(subclassUnlockLevel(classWith(OrderedJson::array({entry(1, none, none), entry(5, unlockGrant, none)}))) == 5);       // the homebrew form
    CHECK(subclassUnlockLevel(classWith(OrderedJson::array({entry(1, none, none), entry(2, none, subclassChoice)}))) == 2);    // the SRD form
    CHECK(subclassUnlockLevel(classWith(OrderedJson::array({entry(4, none, subclassChoice), entry(2, unlockGrant, none)}))) ==
          2);   // the earlier level counts, in any order
    CHECK(subclassUnlockLevel(OrderedJson::object()) == 0);   // a record with no progression
}
