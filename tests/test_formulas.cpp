// Formulas that compute: the evaluator, a character's variables, and what reads them.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/schema/Expression.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

FormulaInputs fighterFive() {
    FormulaInputs in;
    in.level = 5;
    in.abilityScores = {{"str", 16}, {"dex", 12}, {"con", 14}, {"int", 10}, {"wis", 8}, {"cha", 9}};
    in.classLevels = {{"fighter", 5}};
    return in;
}

Result<FormulaValue> evaluated(const std::string& text, const FormulaInputs& in = fighterFive()) {
    auto e = Expression::parse(text);
    REQUIRE(e.has_value());
    return e->evaluate(formulaScope(in));
}

std::string textOf(const std::string& formula, const FormulaInputs& in = fighterFive()) {
    auto v = evaluated(formula, in);
    REQUIRE(v.has_value());
    return v->text();
}

} // namespace

TEST_CASE("evaluates arithmetic and functions", "[formulas]") {
    CHECK(textOf("max(1, 8 + con_modifier)") == "10");
    CHECK(textOf("level * 2 + 1") == "11");
    CHECK(textOf("floor(level / 2)") == "2");
    CHECK(textOf("ceil(level / 2)") == "3");
    CHECK(textOf("min(wis_modifier, 0)") == "-1");
    CHECK(textOf("-(str_modifier - 1)") == "-2");
    CHECK(textOf("class.fighter.level") == "5");
}

TEST_CASE("keeps dice as text", "[formulas]") {
    CHECK(textOf("2d6 + proficiency_bonus") == "2d6+3");
    CHECK(textOf("d8") == "1d8");
    CHECK(textOf("2d6 + 1d6") == "3d6");
    CHECK(textOf("1d8 - 1") == "1d8-1");
    CHECK(textOf("2d6 - 1d4 + 2") == "2d6-1d4+2");
    auto v = evaluated("2d6 + proficiency_bonus");
    REQUIRE(v.has_value());
    CHECK(v->flat == 3);
    CHECK_FALSE(v->isPlainNumber());
    CHECK(evaluated("level + 1")->isPlainNumber());
}

TEST_CASE("a count can be a formula", "[formulas]") {
    CHECK(textOf("(proficiency_bonus)d6") == "3d6");
    CHECK(textOf("(level - 2)d8 + con_modifier") == "3d8+2");
    CHECK(textOf("(0)d6") == "0");
    CHECK(Expression::parse("(proficiency_bonus)d6")->canonical() == "(proficiency_bonus)d6");
    CHECK(Expression::parse("(2 + 1)d6").has_value());
    // a dice count that itself rolls, or is negative, cannot be computed
    CHECK_FALSE(evaluated("(1d4)d6").has_value());
    CHECK_FALSE(evaluated("(0 - 1)d6").has_value());
    CHECK_FALSE(evaluated("(2000)d6").has_value());
    CHECK_FALSE(Expression::parse("(1d4)d6")->check(nullptr, true).empty());
}

TEST_CASE("refuses what cannot be computed", "[formulas]") {
    FormulaInputs zero = fighterFive();
    zero.level = 0;
    auto divided = evaluated("10 / level", zero);
    REQUIRE_FALSE(divided.has_value());
    CHECK(divided.error().message.find("division by zero") != std::string::npos);
    CHECK_FALSE(evaluated("2d6 * level").has_value());
    CHECK_FALSE(evaluated("level * 2d6").has_value());
    CHECK_FALSE(evaluated("2d6 / 2").has_value());
    CHECK_FALSE(evaluated("max(2d6, 3)").has_value());
    CHECK_FALSE(evaluated("1 / 0").has_value());
}

TEST_CASE("an unknown variable is named in the error", "[formulas]") {
    auto v = evaluated("level + mana");
    REQUIRE_FALSE(v.has_value());
    CHECK(v.error().message.find("mana") != std::string::npos);
}

TEST_CASE("scope reads the character", "[formulas]") {
    const auto look = formulaScope(fighterFive());
    CHECK(look("level") == 5);
    CHECK(look("proficiency_bonus") == 3);
    CHECK(look("str") == 16);
    CHECK(look("str_modifier") == 3);
    CHECK(look("wis_modifier") == -1);
    CHECK(look("class.fighter.level") == 5);
    CHECK_FALSE(look("class.wizard.level").has_value());
    CHECK_FALSE(look("mana").has_value());
}

TEST_CASE("the scope's variable names are what formulas may use", "[formulas]") {
    const auto names = formulaVariableNames(fighterFive());
    CHECK(names.count("level"));
    CHECK(names.count("proficiency_bonus"));
    CHECK(names.count("cha_modifier"));
    CHECK(names.count("class.fighter.level"));
    CHECK_FALSE(names.count("class.wizard.level"));
}

TEST_CASE("inputs are read from a character's JSON", "[formulas]") {
    const OrderedJson entity = OrderedJson::parse(R"({
        "identity": {"level": 7, "classes": [{"classId": "fighter", "level": 4}, {"classId": "wizard", "level": 3}]}
    })");
    const OrderedJson scores = OrderedJson::parse(R"({"str": 10, "dex": 14, "con": 12, "int": 18, "wis": 10, "cha": 8})");
    const FormulaInputs in = formulaInputsFrom(entity, scores);
    CHECK(in.level == 7);
    CHECK(in.classLevels.at("wizard") == 3);
    CHECK(in.abilityScores.at("int") == 18);
    CHECK(formulaScope(in)("int_modifier") == 4);
}

TEST_CASE("a single-class character is read from its class id", "[formulas]") {
    const OrderedJson entity = OrderedJson::parse(R"({"identity": {"level": 3, "classId": "rogue"}})");
    const FormulaInputs in = formulaInputsFrom(entity, OrderedJson::object());
    CHECK(in.classLevels.at("rogue") == 3);
    // a score that is missing counts as 10
    CHECK(formulaScope(in)("con_modifier") == 0);
}

// ── what reads formulas ───────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

using testsupport::srdItems;

CharacterDocument fighter(int level) {
    CharacterSpec spec;
    spec.id = "formula-fighter";
    spec.name = "Formula Fighter";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = level;
    spec.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 8}, {"wis", 10}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

OrderedJson formulaPool(const std::string& formula) {
    OrderedJson t = newDraftTrait("Surge", "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = "1";
    t["usesScaling"] = "formula";
    t["usesFormula"] = formula;
    return t;
}

OrderedJson* poolOf(CharacterDocument& doc, const std::string& featureId) {
    for (auto& r : doc.entity()["resources"]["custom"]) {
        if (r.value("sourceId", std::string()) == featureId) return &r;
    }
    return nullptr;
}

} // namespace

TEST_CASE("a resource maximum can be a formula", "[formulas]") {
    CharacterDocument doc = fighter(5);
    const std::string id = addCustomFeature(doc, formulaPool("level + 1"), "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    OrderedJson* pool = poolOf(doc, id);
    REQUIRE(pool);
    CHECK((*pool)["maximum"] == 6);
    (*pool)["current"] = 5;   // one use spent

    REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), LevelRules{}).done);
    pool = poolOf(doc, id);
    REQUIRE(pool);
    CHECK((*pool)["maximum"] == 7);
    CHECK((*pool)["current"] == 6);   // the spent use stays spent
}

TEST_CASE("a resource formula can use an ability modifier", "[formulas]") {
    CharacterDocument doc = fighter(3);
    const std::string id = addCustomFeature(doc, formulaPool("2 + str_modifier"), "player", 1, &srdItems());
    const int strength = recomputeDerived(doc, &srdItems()).abilityScores["str"].get<int>();
    OrderedJson* pool = poolOf(doc, id);
    REQUIRE(pool);
    CHECK((*pool)["maximum"] == 2 + abilityModifier(strength));
}

TEST_CASE("a formula that cannot be computed keeps the last maximum", "[formulas]") {
    CharacterDocument doc = fighter(5);
    const std::string id = addCustomFeature(doc, formulaPool("level + 1"), "player", 1, &srdItems());
    OrderedJson* pool = poolOf(doc, id);
    REQUIRE(pool);
    (*pool)["maxFormula"] = "level / 0";
    reconcileEntity(doc, &srdItems());
    pool = poolOf(doc, id);
    REQUIRE(pool);
    CHECK((*pool)["maximum"] == 6);
    (*pool)["maxFormula"] = "level + mana";
    reconcileEntity(doc, &srdItems());
    CHECK((*poolOf(doc, id))["maximum"] == 6);
}

TEST_CASE("a condition the hit points turn on does not strand the pools the reconcile is still working on", "[formulas][reconcile]") {
    CharacterDocument doc = fighter(5);
    const std::string id = addCustomFeature(doc, formulaPool("level + 1"), "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    OrderedJson& entity = doc.entity();
    // a feature that turns a condition on at or below half the hit point maximum
    entity["features"].push_back(OrderedJson{{"id", "blood_rage"},
                                             {"name", "Blood Rage"},
                                             {"description", ""},
                                             {"source", {{"kind", "custom"}, {"refId", "blood_rage"}}},
                                             {"level", nullptr},
                                             {"passive", true},
                                             {"actions", OrderedJson::array()},
                                             {"choices", OrderedJson::array()},
                                             {"effects", OrderedJson::array()},
                                             {"activationHpThreshold", {{"conditionId", "frightened"}, {"percent", 50}, {"direction", "at_or_below"}}}});
    reconcileEntity(doc, &srdItems());   // at full hit points: nothing fires, and the next reconcile adds nothing before it reads the pools
    for (const char* member : {"conditionMonitor", "trackedEffects", "conditions"}) entity.erase(member);
    entity["resources"]["hp"]["current"] = 1;
    OrderedJson* pool = poolOf(doc, id);
    REQUIRE(pool);
    (*pool)["maximum"] = 99;
    (*pool)["baseMaximum"] = 99;   // only the formula's pass, after the condition's, puts it back to level + 1
    // no room to spare among the character's members, so the first one the condition adds moves them all
    entity.get_ref<OrderedJson::object_t&>().shrink_to_fit();
    const OrderedJson* resourcesBefore = &entity["resources"];

    reconcileEntity(doc, &srdItems());

    REQUIRE(&entity["resources"] != resourcesBefore);   // the members did move: the case this test is for
    bool frightened = false;
    for (const auto& c : entity["conditionMonitor"]["active"]) frightened = frightened || c.value("id", std::string()) == "frightened";
    CHECK(frightened);
    pool = poolOf(doc, id);
    REQUIRE(pool);
    CHECK((*pool)["maximum"] == 6);
}

TEST_CASE("a trait without a formula compiles exactly as before", "[formulas]") {
    OrderedJson t = newDraftTrait("Surge", "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = "2";
    CharacterDocument doc = fighter(2);
    const std::string id = addCustomFeature(doc, t, "player", 1, &srdItems());
    OrderedJson* pool = poolOf(doc, id);
    REQUIRE(pool);
    CHECK_FALSE(pool->contains("maxFormula"));
    CHECK((*pool)["maximum"] == 2);
}

TEST_CASE("a formula is checked as it is written", "[formulas]") {
    CHECK(checkFormulaText("level + 1", false).empty());
    CHECK(checkFormulaText("(proficiency_bonus)d6", true).empty());
    CHECK(checkFormulaText("class.fighter.level / 2", false).empty());
    CHECK(checkFormulaText("points.mark.rank + 1", false).empty());
    CHECK(checkFormulaText("2d6 + 1", false).find("dice") != std::string::npos);   // dice where only a number fits
    CHECK(checkFormulaText("level +", false).find("position") != std::string::npos);
    CHECK(checkFormulaText("level + mana", false).find("mana") != std::string::npos);
    CHECK(checkFormulaText("1 / 0", false).find("zero") != std::string::npos);
    CHECK(checkFormulaText("", false).empty());   // nothing written is not a mistake
}

TEST_CASE("dice written as a formula show what they come to on the card", "[formulas]") {
    CharacterDocument doc = fighter(5);   // proficiency bonus 3
    OrderedJson t = newDraftTrait("Second Wind Plus", "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = "1";
    t["tempHpDice"] = "(proficiency_bonus)d6";
    const std::string id = addCustomFeature(doc, t, "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    const CardSet set = generateActionCards(doc, &srdItems());
    const OrderedJson* card = nullptr;
    for (const auto& c : set.cards)
        if (c.value("featureId", std::string()) == id) card = &c;
    REQUIRE(card);
    CHECK(card->value("layer2", std::string()).find("Temporary hit points 3d6") != std::string::npos);
}

TEST_CASE("plain dice on a card are left as they were", "[formulas]") {
    CharacterDocument doc = fighter(5);
    OrderedJson t = newDraftTrait("Second Wind Plus", "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = "1";
    t["tempHpDice"] = "2d6";
    const std::string id = addCustomFeature(doc, t, "player", 1, &srdItems());
    const CardSet set = generateActionCards(doc, &srdItems());
    for (const auto& c : set.cards) {
        if (c.value("featureId", std::string()) == id) CHECK_FALSE(c.contains("layer2"));
    }
}

TEST_CASE("a huge number in a formula is an error, never a crash", "[formulas][review]") {
    const std::string longRun(400, '9');
    for (const std::string& text : {std::string("(level)d99999999999"), std::string("2d99999999999"), std::string("d99999999999"), longRun,
                                    std::string("level + ") + longRun, std::string("(1)d") + longRun}) {
        INFO(text.substr(0, 40));
        CHECK_FALSE(Expression::parse(text).has_value());
        CHECK_FALSE(checkFormulaText(text, true).empty());
    }
}

TEST_CASE("a formula that comes to far too many uses leaves the maximum alone", "[formulas][review]") {
    CharacterDocument doc = fighter(5);
    const std::string id = addCustomFeature(doc, formulaPool("level + 1"), "player", 1, &srdItems());
    OrderedJson* pool = poolOf(doc, id);
    REQUIRE(pool);
    for (const char* huge : {"level * 1000000000", "level * 100000"}) {
        INFO(huge);
        (*pool)["maxFormula"] = huge;
        reconcileEntity(doc, &srdItems());
        pool = poolOf(doc, id);
        REQUIRE(pool);
        CHECK((*pool)["maximum"] == 6);
    }
}

TEST_CASE("a pool with a formula is not also pulled to the proficiency bonus", "[formulas][review]") {
    CharacterDocument doc = fighter(5);   // proficiency bonus 3
    const std::string id = addCustomFeature(doc, formulaPool("10"), "player", 1, &srdItems());
    OrderedJson* pool = poolOf(doc, id);
    REQUIRE(pool);
    (*pool)["perProficiencyBonus"] = true;   // only a hand-written record can carry both
    (*pool)["current"] = 2;
    for (int i = 0; i < 3; ++i) reconcileEntity(doc, &srdItems());
    pool = poolOf(doc, id);
    REQUIRE(pool);
    CHECK((*pool)["maximum"] == 10);
    CHECK((*pool)["current"] == 2);   // eight spent stay spent
}

TEST_CASE("dice text with a fraction is rounded down", "[formulas][review]") {
    FormulaInputs in = fighterFive();
    in.level = 3;
    const auto text = computedDiceText("1d8 + level / 2", in);
    REQUIRE(text.has_value());
    CHECK(*text == "1d8+1");
}
