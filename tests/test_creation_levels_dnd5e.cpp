// CRE-01: a character can be made with more than one class, and on a table that rolls its hit points the rolls are given at creation, one for each level after
// the first. What each level gave is told from the levels actually taken.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

using testsupport::maxHp;

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterSpec fighterThree() {
    CharacterSpec s;
    s.id = "levels";
    s.name = "Levels";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    s.level = 3;
    return s;
}

LevelRules rolledTable(bool floorAtHalf = false) {
    LevelRules r;
    r.hpMode = "rolled";
    r.hpMinHalfDie = floorAtHalf;
    return r;
}

} // namespace

// ── more than one class ──────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a character can be made with a second class", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.extraClasses = {{"wizard", 2, ""}};
    const CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    INFO(made.error);
    REQUIRE(made.character.has_value());
    const OrderedJson& e = made.character->entity();

    CHECK(e["identity"]["level"] == 5);
    REQUIRE(e["identity"]["classes"].size() == 2);
    CHECK(e["identity"]["classes"][0]["classId"] == "fighter");
    CHECK(e["identity"]["classes"][0]["level"] == 3);
    CHECK(e["identity"]["classes"][1]["classId"] == "wizard");
    CHECK(e["identity"]["classes"][1]["level"] == 2);
    CHECK(e["derived"]["proficiencyBonus"] == 3);   // by total level

    // hit points: the whole fighter die at the first level, then the average of each die with Constitution +2: 12 + 2 x 8 + 2 x 6
    CHECK(maxHp(*made.character) == 12 + 2 * 8 + 2 * 6);
    // the wizard's levels give its spells and slots (two wizard levels: three first-level slots); the fighter gives none
    CHECK(e["spellcasting"]["slots"]["1"]["total"] == 3);
    CHECK(e["spellcasting"]["slots"]["2"]["total"] == 0);
}

TEST_CASE("a second class gives only what a later class gives: no starting saving throws", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.level = 1;
    s.extraClasses = {{"wizard", 1, ""}};
    const CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    // the saving throw proficiencies are the first class's alone (str, con), not the wizard's (int, wis)
    const OrderedJson& saves = made.character->entity()["proficiencies"]["savingThrows"];
    std::vector<std::string> have;
    for (const auto& v : saves) have.push_back(v.get<std::string>());
    CHECK(std::find(have.begin(), have.end(), "str") != have.end());
    CHECK(std::find(have.begin(), have.end(), "con") != have.end());
    CHECK(std::find(have.begin(), have.end(), "int") == have.end());
}

TEST_CASE("a subclass is bound to the class it belongs to", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.subclassId = srdItems().subclassesOf("fighter").front()->value("id", std::string());
    s.extraClasses = {{"cleric", 1, srdItems().subclassesOf("cleric").front()->value("id", std::string())}};   // a cleric has its domain at the first level
    const CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    INFO(made.error);
    REQUIRE(made.character.has_value());
    const OrderedJson& classes = made.character->entity()["identity"]["classes"];
    REQUIRE(classes.size() == 2);
    CHECK(classes[0]["subclassId"] == s.subclassId);
    CHECK(classes[1]["subclassId"] == s.extraClasses[0].subclassId);
}

TEST_CASE("a second class that cannot be made is refused with the reason", "[creation][cre-01]") {
    auto refused = [](CharacterSpec s) { return createCharacter(s, testsupport::ids(), srdItems(), LevelRules{}); };
    CharacterSpec s = fighterThree();

    s.extraClasses = {{"fighter", 1, ""}};   // the class it already has
    CHECK_FALSE(refused(s).character.has_value());
    CHECK(refused(s).error.find("already") != std::string::npos);

    s.extraClasses = {{"wizard", 1, ""}, {"wizard", 1, ""}};   // the same extra class twice
    CHECK_FALSE(refused(s).character.has_value());

    s.extraClasses = {{"not-a-class", 1, ""}};
    CHECK_FALSE(refused(s).character.has_value());

    s.extraClasses = {{"wizard", 0, ""}};   // no levels in it
    CHECK_FALSE(refused(s).character.has_value());

    s.extraClasses = {{"wizard", 18, ""}};   // 3 + 18 is more than twenty levels
    const CreationResult tooMany = refused(s);
    CHECK_FALSE(tooMany.character.has_value());
    CHECK(tooMany.error.find("20") != std::string::npos);

    s.extraClasses = {{"wizard", 17, ""}};   // exactly twenty is fine
    CHECK(refused(s).character.has_value());

    s.extraClasses = {{"wizard", 1, "no-such-subclass"}};
    CHECK_FALSE(refused(s).character.has_value());
}

// ── hit points that are rolled ───────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("on a table that rolls, the rolls given are the hit points of the levels after the first", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.hpRolls = {7, 3};   // levels 2 and 3 of a d10 fighter with Constitution +2
    const CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), rolledTable());
    INFO(made.error);
    REQUIRE(made.character.has_value());
    CHECK(maxHp(*made.character) == 12 + (7 + 2) + (3 + 2));

    // a table that floors a roll at half the die gives a d10's 3 as 5
    const CreationResult floored = createCharacter(s, testsupport::ids(), srdItems(), rolledTable(true));
    REQUIRE(floored.character.has_value());
    CHECK(maxHp(*floored.character) == 12 + (7 + 2) + (5 + 2));

    // the rolls run through the classes in the order they are taken: fighter d10 twice, then wizard d6 once
    s.extraClasses = {{"wizard", 1, ""}};
    s.hpRolls = {7, 3, 4};
    const CreationResult both = createCharacter(s, testsupport::ids(), srdItems(), rolledTable());
    REQUIRE(both.character.has_value());
    CHECK(maxHp(*both.character) == 12 + (7 + 2) + (3 + 2) + (4 + 2));
}

TEST_CASE("a table that rolls is refused rolls that are missing or are not on the die", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    auto refused = [&](std::vector<int> rolls) {
        s.hpRolls = rolls;
        return createCharacter(s, testsupport::ids(), srdItems(), rolledTable());
    };
    const CreationResult none = refused({});
    CHECK_FALSE(none.character.has_value());
    CHECK(none.error.find("rolled") != std::string::npos);
    CHECK_FALSE(refused({7}).character.has_value());          // one short
    CHECK_FALSE(refused({7, 3, 4}).character.has_value());    // one too many
    CHECK_FALSE(refused({0, 3}).character.has_value());       // below the die
    CHECK_FALSE(refused({7, 11}).character.has_value());      // above a d10
    CHECK(refused({1, 10}).character.has_value());            // the ends of the die
}

TEST_CASE("rolls on a table that does not roll are ignored, and a character at the first level needs none", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.hpRolls = {10, 10};
    LevelRules average;   // fixed
    const CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), average);
    REQUIRE(made.character.has_value());
    CHECK(maxHp(*made.character) == 12 + 2 * (6 + 2));   // the average, whatever was given

    CharacterSpec first = fighterThree();
    first.level = 1;
    const CreationResult one = createCharacter(first, testsupport::ids(), srdItems(), rolledTable());
    REQUIRE(one.character.has_value());   // no level after the first, so no roll is needed
    CHECK(maxHp(*one.character) == 12);
}

// ── under a table's own rules ────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a rolling table's profile makes the character with the rolls it is given, and with the average when none are", "[creation][cre-01]") {
    RuleProfile p;
    p.id = "rolls";
    p.name = "Rolls";
    p.baseRulesetId = "dnd5e-2014";
    p.rules = OrderedJson::parse(R"({"hpMode": "rolled"})");
    CharacterSpec s = fighterThree();

    s.hpRolls = {9, 9};
    CreationResult rolled = createCharacterUnderProfile(s, testsupport::ids(), "rolls", {p}, "fixed", srdItems());
    REQUIRE(rolled.character.has_value());
    CHECK(maxHp(*rolled.character) == 12 + 2 * (9 + 2));

    // none given: as before this existed, the average (creation asks for no rolls unless they are brought)
    s.hpRolls.clear();
    CreationResult average = createCharacterUnderProfile(s, testsupport::ids(), "rolls", {p}, "fixed", srdItems());
    REQUIRE(average.character.has_value());
    CHECK(maxHp(*average.character) == 12 + 2 * (6 + 2));
}

// ── what each level gave ─────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("the levels of a character are told one at a time: its hit points, features and choices", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.extraClasses = {{"wizard", 1, ""}};
    const OrderedJson plan = describeCreationLevels(s, srdItems(), LevelRules{});
    REQUIRE(plan.is_array());
    REQUIRE(plan.size() == 4);   // fighter 1, 2, 3, then wizard 1

    // the character's levels in the order taken, and the class level each is
    CHECK(plan[0]["level"] == 1);
    CHECK(plan[0]["classId"] == "fighter");
    CHECK(plan[0]["classLevel"] == 1);
    CHECK(plan[3]["level"] == 4);
    CHECK(plan[3]["classId"] == "wizard");
    CHECK(plan[3]["classLevel"] == 1);

    // hit points: the whole die at the first, the average after, with Constitution +2
    CHECK(plan[0]["hitPoints"] == 12);
    CHECK(plan[1]["hitPoints"] == 8);
    CHECK(plan[2]["hitPoints"] == 8);
    CHECK(plan[3]["hitPoints"] == 6);
    int total = 0;
    for (const auto& row : plan) total += row["hitPoints"].get<int>();
    const CreationResult made = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    CHECK(total == maxHp(*made.character));   // what is told adds up to what the character has

    // the first level brings the class's features, and the third its archetype choice
    REQUIRE(plan[0]["features"].is_array());
    CHECK_FALSE(plan[0]["features"].empty());
    bool archetypeAtThree = false;
    for (const auto& c : plan[2]["choices"]) archetypeAtThree = archetypeAtThree || c.get<std::string>().find("Martial Archetype") != std::string::npos;
    CHECK(archetypeAtThree);
    // a level that brings nothing says so with empty lists, not missing ones
    CHECK(plan[1]["features"].is_array());
    CHECK(plan[1]["choices"].is_array());
}

TEST_CASE("the levels of a rolling table are told with the rolls given", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.hpRolls = {7, 3};
    const OrderedJson plan = describeCreationLevels(s, srdItems(), rolledTable());
    REQUIRE(plan.size() == 3);
    CHECK(plan[1]["hitPoints"] == 9);
    CHECK(plan[2]["hitPoints"] == 5);
    // without rolls it is the average, the way the character would be made
    s.hpRolls.clear();
    const OrderedJson average = describeCreationLevels(s, srdItems(), rolledTable());
    REQUIRE(average.size() == 3);
    CHECK(average[1]["hitPoints"] == 8);
}

TEST_CASE("a spec that cannot be made has no levels to tell", "[creation][cre-01]") {
    CharacterSpec s = fighterThree();
    s.extraClasses = {{"fighter", 1, ""}};
    CHECK(describeCreationLevels(s, srdItems(), LevelRules{}).empty());
}

// ── a table that does not allow multiclassing ────────────────────────────────────────────────────────────────────────────

TEST_CASE("a profile can turn multiclassing off, and the book's way is that it is on", "[creation][cre-01][multiclass]") {
    CHECK(EffectiveRules{}.allowMulticlass);
    CHECK(LevelRules{}.allowMulticlass);

    RuleProfile closed;
    closed.id = "closed";
    closed.baseRulesetId = "dnd5e-2014";
    closed.rules = OrderedJson::object();
    closed.rules["allowMulticlass"] = false;
    RuleProfile open = closed;
    open.id = "open";
    open.rules["allowMulticlass"] = true;
    RuleProfile silent = closed;   // says nothing about it: as the book has it
    silent.id = "silent";
    silent.rules = OrderedJson::object();
    const std::vector<RuleProfile> profiles = {closed, open, silent};

    CHECK_FALSE(effectiveRulesFor("closed", "dnd5e-2014", profiles, "fixed").allowMulticlass);
    CHECK(effectiveRulesFor("open", "dnd5e-2014", profiles, "fixed").allowMulticlass);
    CHECK(effectiveRulesFor("silent", "dnd5e-2014", profiles, "fixed").allowMulticlass);
    CHECK_FALSE(toLevelRules(effectiveRulesFor("closed", "dnd5e-2014", profiles, "fixed")).allowMulticlass);

    // the editor writes it, and leaves it alone when it says nothing
    ProfileEdit edit;
    edit.hpMode = "fixed";
    edit.allowMulticlass = false;
    CHECK(editedProfileRules(OrderedJson::object(), edit)["allowMulticlass"] == false);
    ProfileEdit quiet;
    quiet.hpMode = "fixed";
    CHECK_FALSE(editedProfileRules(OrderedJson::object(), quiet).contains("allowMulticlass"));
    OrderedJson had = OrderedJson::object();
    had["allowMulticlass"] = false;
    CHECK(editedProfileRules(had, quiet)["allowMulticlass"] == false);   // as it was
}

TEST_CASE("a table without multiclassing makes a character of one class only", "[creation][cre-01][multiclass]") {
    LevelRules closed;
    closed.allowMulticlass = false;
    CharacterSpec s = fighterThree();
    CHECK(createCharacter(s, testsupport::ids(), srdItems(), closed).character.has_value());   // one class is fine
    s.extraClasses = {{"wizard", 2, ""}};
    const CreationResult refused = createCharacter(s, testsupport::ids(), srdItems(), closed);
    CHECK_FALSE(refused.character.has_value());
    CHECK(refused.error.find("multiclass") != std::string::npos);
    CHECK(createCharacter(s, testsupport::ids(), srdItems(), LevelRules{}).character.has_value());   // the same spec on an open table
}

TEST_CASE("a table without multiclassing does not let a level be taken in a new class", "[creation][cre-01][multiclass]") {
    CreationResult made = createCharacter(fighterThree(), testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    LevelRules closed;
    closed.allowMulticlass = false;

    CharacterDocument doc = *made.character;
    const std::string before = doc.serialize();
    const LevelUpResult refused = levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), closed);
    CHECK_FALSE(refused.done);
    CHECK(refused.note.find("multiclass") != std::string::npos);
    CHECK(doc.serialize() == before);   // nothing was changed

    CHECK(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), closed).done);    // the class it has goes on
    CharacterDocument open = *made.character;
    CHECK(levelUpClass(open, testsupport::ids(), "wizard", srdItems(), LevelRules{}).done);
}
