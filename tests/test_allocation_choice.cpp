// Point-budget choices (engine gaps, Task 4): a budget of points spent in steps on named entries, each granting its own feature, judged by the
// point-allocation mechanic. The steps bought are the formula variable points.<choice>.<entry>.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using testsupport::hasFeature;

using testsupport::featureValue;

using namespace grimoire;

namespace {

using testsupport::srdItems;

struct Entry {
    std::string id;
    int max;
    bool withPool = false;
};

OrderedJson allocation(const std::string& id, int budget, int cost, bool spendAll, const std::vector<Entry>& entries, bool reallocatable = false) {
    OrderedJson def = OrderedJson::object();
    def["id"] = id;
    def["kind"] = "allocate";
    def["prompt"] = "Spend your points";
    def["budget"] = budget;
    def["costPerStep"] = cost;
    def["spendAll"] = spendAll;
    def["pool"] = OrderedJson::array();
    for (const auto& e : entries) {
        OrderedJson option = OrderedJson{{"id", e.id}, {"label", e.id}, {"max", e.max}, {"value", featureValue("feat_" + e.id)}};
        if (e.withPool) {
            // a limited-use pool of its own, whose size follows the steps bought here
            option["resource"] = OrderedJson{{"resourceId", "pool_" + e.id},
                                             {"name", "Pool " + e.id},
                                             {"maximum", 1},
                                             {"recharge", "long_rest"},
                                             {"maxFormula", "points." + id + "." + e.id + " + 1"}};
        }
        def["pool"].push_back(option);
    }
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = false;
    if (reallocatable) def["replace"] = OrderedJson{{"timing", "level_up"}, {"rule", "test"}};
    return def;
}

void queue(CharacterDocument& doc, const OrderedJson& def) { queueChoice(doc.entity(), def, 1, "", nullptr); }

ChoiceResult spend(CharacterDocument& doc, const std::string& id, const std::vector<std::string>& selections) {
    return applyAllocation(doc, id + "_1", selections, srdItems());
}

const OrderedJson* recordOf(const CharacterDocument& doc, const std::string& id) {
    for (const auto& c : doc.entity()["choices"])
        if (c.value("id", std::string()) == id) return &c;
    return nullptr;
}

int poolMaximum(const CharacterDocument& doc, const std::string& id) {
    for (const auto& r : doc.entity()["resources"]["custom"])
        if (r.value("id", std::string()) == id) return r.value("maximum", -1);
    return -1;
}

} // namespace

TEST_CASE("an allocation within the budget is accepted and grants each entry it spent on", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4}, {"speed", 4}, {"sight", 4}}));
    const ChoiceResult r = spend(doc, "rank", {"power:3", "speed:2"});
    INFO(r.note);
    REQUIRE(r.done);
    CHECK(hasFeature(doc, "feat_power"));
    CHECK(hasFeature(doc, "feat_speed"));
    CHECK_FALSE(hasFeature(doc, "feat_sight"));
    const OrderedJson* record = recordOf(doc, "rank_1");
    REQUIRE(record);
    CHECK(record->value("resolved", false));
    CHECK((*record)["selections"] == OrderedJson::array({"power:3", "speed:2"}));
}

TEST_CASE("an allocation over the budget is refused and changes nothing", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4}, {"speed", 4}}));
    const ChoiceResult r = spend(doc, "rank", {"power:3", "speed:3"});
    CHECK_FALSE(r.done);
    CHECK(r.note.find("budget") != std::string::npos);
    CHECK_FALSE(hasFeature(doc, "feat_power"));
    CHECK_FALSE(recordOf(doc, "rank_1")->value("resolved", false));
}

TEST_CASE("a step past an entry's most is refused and names the entry", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 9, 1, false, {{"power", 2}, {"speed", 5}}));
    const ChoiceResult r = spend(doc, "rank", {"power:3"});
    CHECK_FALSE(r.done);
    CHECK(r.note.find("power") != std::string::npos);
}

TEST_CASE("a selection that is not an entry and a number is refused", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 9, 1, false, {{"power", 4}}));
    for (const char* bad : {"nothing:1", "power", "power:x", "power:-1", "power:1.5", "power:", ":2"}) {
        INFO(bad);
        CHECK_FALSE(spend(doc, "rank", {bad}).done);
    }
    CHECK_FALSE(spend(doc, "rank", {"power:1", "power:2"}).done);   // twice
    CHECK_FALSE(recordOf(doc, "rank_1")->value("resolved", false));
}

TEST_CASE("points left over are allowed unless the choice must be spent in full", "[allocate]") {
    CharacterDocument loose = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(loose, allocation("rank", 5, 1, false, {{"power", 4}}));
    CHECK(spend(loose, "rank", {"power:2"}).done);

    CharacterDocument strict = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(strict, allocation("rank", 5, 1, true, {{"power", 4}, {"speed", 4}}));
    const ChoiceResult short_ = spend(strict, "rank", {"power:2"});
    CHECK_FALSE(short_.done);
    CHECK(short_.note.find("3") != std::string::npos);   // says how many are left
    CHECK(spend(strict, "rank", {"power:3", "speed:2"}).done);
}

TEST_CASE("each step can cost more than one point", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 6, 2, false, {{"power", 5}}));
    CHECK_FALSE(spend(doc, "rank", {"power:4"}).done);   // 8 points of 6
    CHECK(spend(doc, "rank", {"power:3"}).done);          // exactly 6
}

TEST_CASE("an entry given no steps is not granted and is not kept in the selections", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4}, {"speed", 4}}));
    REQUIRE(spend(doc, "rank", {"power:0", "speed:2"}).done);
    CHECK_FALSE(hasFeature(doc, "feat_power"));
    CHECK(hasFeature(doc, "feat_speed"));
    CHECK((*recordOf(doc, "rank_1"))["selections"] == OrderedJson::array({"speed:2"}));
}

TEST_CASE("a trait scales with the points spent on it", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4, true}, {"speed", 4}}));
    REQUIRE(spend(doc, "rank", {"power:3", "speed:1"}).done);
    CHECK(poolMaximum(doc, "pool_power") == 4);   // points.rank.power + 1
}

TEST_CASE("the steps bought are formula variables", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4}, {"speed", 4}}));
    REQUIRE(spend(doc, "rank", {"power:3", "speed:1"}).done);
    const FormulaInputs in = formulaInputsFrom(doc.entity(), OrderedJson::object());
    const auto look = formulaScope(in);
    CHECK(look("points.rank.power") == 3);
    CHECK(look("points.rank.speed") == 1);
    CHECK_FALSE(look("points.rank.sight").has_value());
}

TEST_CASE("an allocation that may be changed is re-granted", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4, true}, {"speed", 4}}, true));
    REQUIRE(spend(doc, "rank", {"power:3", "speed:2"}).done);
    REQUIRE(hasFeature(doc, "feat_speed"));
    REQUIRE(poolMaximum(doc, "pool_power") == 4);

    REQUIRE(spend(doc, "rank", {"power:1", "sight:0"}).done == false);   // an entry that does not exist
    REQUIRE(spend(doc, "rank", {"power:1"}).done);
    CHECK(hasFeature(doc, "feat_power"));
    CHECK_FALSE(hasFeature(doc, "feat_speed"));   // what the first spending gave and the second did not
    CHECK(poolMaximum(doc, "pool_power") == 2);   // follows the new steps
    CHECK((*recordOf(doc, "rank_1"))["selections"] == OrderedJson::array({"power:1"}));
}

TEST_CASE("an allocation that is not marked changeable cannot be spent twice", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4}}));
    REQUIRE(spend(doc, "rank", {"power:1"}).done);
    const ChoiceResult again = spend(doc, "rank", {"power:2"});
    CHECK_FALSE(again.done);
    CHECK(hasFeature(doc, "feat_power"));
}

TEST_CASE("a pending allocation is described for the window", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 2, true, {{"power", 3}, {"speed", 4}}));
    const OrderedJson rows = describePendingChoices(doc, srdItems());
    const OrderedJson* row = nullptr;
    for (const auto& r : rows)
        if (r.value("id", std::string()) == "rank_1") row = &r;
    REQUIRE(row);
    CHECK(row->value("mode", std::string()) == "allocate");
    CHECK(row->value("budget", 0) == 5);
    CHECK(row->value("costPerStep", 0) == 2);
    CHECK(row->value("spendAll", false));
    REQUIRE((*row)["options"].size() == 2);
    CHECK((*row)["options"][0].value("id", std::string()) == "power");
    CHECK((*row)["options"][0].value("max", 0) == 3);
}

TEST_CASE("a point-budget choice is not offered as a pool", "[allocate]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4}}));
    // the pool path refuses it rather than granting an entry for nothing
    const ChoiceResult r = applyPoolChoice(doc, "rank_1", {"power"}, srdItems());
    CHECK_FALSE(r.done);
    CHECK_FALSE(hasFeature(doc, "feat_power"));
}

// ── authoring ────────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

OrderedJson draftBudget(const std::string& localId, const std::string& budget, const std::vector<std::pair<std::string, std::string>>& entries,
                        const std::string& cost = "1", bool spendAll = false) {
    OrderedJson d = OrderedJson::object();
    d["localId"] = localId;
    d["kind"] = "point_budget";
    d["prompt"] = "";
    d["budget"] = budget;
    d["costPerStep"] = cost;
    d["spendAll"] = spendAll;
    d["options"] = OrderedJson::array();
    for (const auto& [name, most] : entries) {
        d["options"].push_back(OrderedJson{{"trait", newDraftTrait(name, "t_" + name)}, {"maxSteps", most}});
    }
    d["replaceTiming"] = "";
    d["replaceRule"] = "";
    return d;
}

} // namespace

TEST_CASE("a point-budget draft compiles to an allocate choice", "[allocate]") {
    const OrderedJson def = draftChoiceToDefinition(draftBudget("rank", "6", {{"Power", "3"}, {"Speed", ""}}, "2", true), "race_choice_");
    CHECK(def.value("kind", std::string()) == "allocate");
    CHECK(def.value("id", std::string()) == "race_choice_rank");
    CHECK(def.value("budget", 0) == 6);
    CHECK(def.value("costPerStep", 0) == 2);
    CHECK(def.value("spendAll", false));
    CHECK(def.value("prompt", std::string()) == "Spend 6 points.");
    REQUIRE(def["pool"].size() == 2);
    CHECK(def["pool"][0].value("label", std::string()) == "Power");
    CHECK(def["pool"][0].value("max", 0) == 3);
    CHECK(def["pool"][1].value("max", 0) == 1);   // none given: one step
    CHECK(def["pool"][0]["value"].value("id", std::string()) == def["pool"][0].value("id", std::string()));
    CHECK_FALSE(def.contains("count"));
}

TEST_CASE("points in an entry's formula stand for the steps bought on it", "[allocate]") {
    OrderedJson draft = draftBudget("rank", "5", {{"Power", "4"}});
    OrderedJson& trait = draft["options"][0]["trait"];
    trait["effectKind"] = "resource_ability";
    trait["uses"] = "1";
    trait["usesScaling"] = "formula";
    trait["usesFormula"] = "points * 2";
    const OrderedJson def = draftChoiceToDefinition(draft, "race_choice_");
    const std::string entryId = def["pool"][0].value("id", std::string());
    REQUIRE(def["pool"][0].contains("resource"));
    CHECK(def["pool"][0]["resource"].value("maxFormula", std::string()) == "points.race_choice_rank." + entryId + " * 2");

    // and it works end to end
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, def);
    REQUIRE(applyAllocation(doc, "race_choice_rank_1", {entryId + ":3"}, srdItems()).done);
    const std::string poolId = def["pool"][0]["resource"].value("resourceId", std::string());
    CHECK(poolMaximum(doc, poolId) == 6);
}

TEST_CASE("a point-budget draft with a mistake says what is wrong", "[allocate]") {
    auto errors = [](const OrderedJson& d) { return validateDraftChoice(d); };
    CHECK(errors(draftBudget("a", "5", {{"Power", "3"}})).empty());
    CHECK_FALSE(errors(draftBudget("a", "0", {{"Power", "3"}})).empty());
    CHECK_FALSE(errors(draftBudget("a", "x", {{"Power", "3"}})).empty());
    CHECK_FALSE(errors(draftBudget("a", "5", {{"Power", "3"}}, "0")).empty());
    CHECK_FALSE(errors(draftBudget("a", "5", {})).empty());
    CHECK_FALSE(errors(draftBudget("a", "5", {{"Power", "3"}, {"power", "2"}})).empty());   // the same name twice
    CHECK_FALSE(errors(draftBudget("a", "5", {{"Power", "0"}})).empty());
    CHECK_FALSE(errors(draftBudget("a", "5", {{"Power", "101"}})).empty());
    CHECK_FALSE(errors(draftBudget("a", "9", {{"Power", "3"}}, "1", true)).empty());       // 3 points at most, 9 to spend
    CHECK(errors(draftBudget("a", "9", {{"Power", "3"}}, "3", true)).empty());              // 3 steps of 3 points
    OrderedJson badFormula = draftBudget("a", "5", {{"Power", "3"}});
    badFormula["options"][0]["trait"]["usesScaling"] = "formula";
    badFormula["options"][0]["trait"]["usesFormula"] = "points +";
    CHECK_FALSE(errors(badFormula).empty());
}

TEST_CASE("a point-budget draft reopens as it was written", "[allocate]") {
    OrderedJson draft = draftBudget("rank", "6", {{"Power", "3"}, {"Speed", "2"}}, "2", true);
    draft["replaceTiming"] = "level_up";
    const OrderedJson def = draftChoiceToDefinition(draft, "race_choice_");
    const auto back = definitionToDraftChoice(def, "race_choice_");
    REQUIRE(back.has_value());
    CHECK(back->value("kind", std::string()) == "point_budget");
    CHECK(back->value("localId", std::string()) == "rank");
    CHECK(back->value("budget", std::string()) == "6");
    CHECK(back->value("costPerStep", std::string()) == "2");
    CHECK(back->value("spendAll", false));
    CHECK(back->value("replaceTiming", std::string()) == "level_up");
    REQUIRE((*back)["options"].size() == 2);
    CHECK((*back)["options"][1].value("maxSteps", std::string()) == "2");
    CHECK((*back)["options"][0]["trait"].value("name", std::string()) == "Power");
}

TEST_CASE("a definition with huge numbers neither hangs nor gets past the budget", "[allocate][review]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    OrderedJson def = allocation("rank", 5, 1000000, false, {{"power", 2000000000}});
    queue(doc, def);
    CHECK_FALSE(spend(doc, "rank", {"power:9999"}).done);   // 9999 steps of 1,000,000 points: far over 5
    CHECK_FALSE(spend(doc, "rank", {"power:1"}).done);      // one step costs more than the budget
    CharacterDocument other = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(other, allocation("rank", 5, 1, false, {{"power", 2000000000}}));
    CHECK(spend(other, "rank", {"power:2"}).done);           // returns at once
}

TEST_CASE("the bare name points is only a formula name inside a point budget", "[allocate][review]") {
    CHECK_FALSE(checkFormulaText("points + 1", false).empty());
    CHECK(checkFormulaText("points + 1", false, true).empty());
    CHECK(checkFormulaText("points.rank.power + 1", false).empty());
}

TEST_CASE("an entry bought in a budget counts as held for another option's prerequisite", "[allocate][review]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4}}));
    OrderedJson def = OrderedJson::object();
    def["id"] = "extra";
    def["kind"] = "feature_pool";
    def["prompt"] = "Pick";
    def["count"] = 1;
    def["pool"] =
        OrderedJson::array({OrderedJson{{"id", "mastery"},
                                        {"label", "Mastery"},
                                        {"value", featureValue("feat_mastery")},
                                        {"requires", OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", "power"}, {"label", "Power"}}})}}});
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = false;
    queue(doc, def);
    CHECK_FALSE(applyPoolChoice(doc, "extra_1", {"mastery"}, srdItems()).done);   // Power not bought yet
    REQUIRE(spend(doc, "rank", {"power:2"}).done);
    CHECK(applyPoolChoice(doc, "extra_1", {"mastery"}, srdItems()).done);
}

TEST_CASE("spending a budget again keeps the uses already spent from a pool", "[allocate][review]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    queue(doc, allocation("rank", 5, 1, false, {{"power", 4, true}}, true));
    REQUIRE(spend(doc, "rank", {"power:3"}).done);
    REQUIRE(poolMaximum(doc, "pool_power") == 4);
    for (auto& r : doc.entity()["resources"]["custom"])
        if (r.value("id", std::string()) == "pool_power") r["current"] = 1;   // three spent
    REQUIRE(spend(doc, "rank", {"power:4"}).done);
    for (const auto& r : doc.entity()["resources"]["custom"]) {
        if (r.value("id", std::string()) != "pool_power") continue;
        CHECK(r.value("maximum", -1) == 5);
        CHECK(r.value("current", -1) == 2);   // the three spent stay spent
    }
}
