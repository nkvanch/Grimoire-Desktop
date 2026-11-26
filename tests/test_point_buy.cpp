// Point buy as a rule the table sets: the cost table, the budget and the bounds come from the character's rule profile.
// Phone app source read: src/engine/pointBuy.ts (the rules), src/engine/customRuleProfiles.ts (the profile's `pointBuy` shape),
// app/creation/scores.tsx (what creation uses), src/engine/houseRules.ts (the catalog keys pointBuyPoints/Max/Min).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/PointBuy.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using Scores = std::map<std::string, int>;

Scores scores(int str, int dex, int con, int in, int wis, int cha) {
    return {{"str", str}, {"dex", dex}, {"con", con}, {"int", in}, {"wis", wis}, {"cha", cha}};
}

using testsupport::srdItems;

// resolved rules for a 5e character under a profile holding `rules`
EffectiveRules resolvedUnder(const OrderedJson& rules) {
    RuleProfile p;
    p.id = "p";
    p.baseRulesetId = "dnd5e-2014";
    p.rules = rules;
    return resolveEffectiveRules(OrderedJson{{"rulesetId", "dnd5e-2014"}, {"customRuleProfileId", "p"}}, {p}, "fixed");
}

} // namespace

TEST_CASE("the standard point buy is 27 points over 8 to 15 at the book's costs", "[pointbuy]") {
    const PointBuyConfig std5e = standardPointBuy();
    CHECK(std5e.budget == 27);
    CHECK(std5e.minimum == 8);
    CHECK(std5e.maximum == 15);
    CHECK(pointBuyCost(8, std5e) == 0);
    CHECK(pointBuyCost(13, std5e) == 5);
    CHECK(pointBuyCost(14, std5e) == 7);
    CHECK(pointBuyCost(15, std5e) == 9);
    CHECK_FALSE(pointBuyCost(16, std5e).has_value());
    CHECK_FALSE(pointBuyCost(7, std5e).has_value());
}

TEST_CASE("a spread is valid when every score is on the table and the total fits the budget", "[pointbuy]") {
    const PointBuyConfig std5e = standardPointBuy();
    SECTION("the classic spreads") {
        const PointBuyResult r = validatePointBuy(scores(15, 14, 13, 12, 10, 8), std5e);   // 9+7+5+4+2+0 = 27
        CHECK(r.valid);
        CHECK(r.spent == 27);
        CHECK(r.remaining == 0);
        CHECK(validatePointBuy(scores(8, 8, 8, 8, 8, 8), std5e).spent == 0);
    }
    SECTION("a score off the table or over the budget is refused, with the reason") {
        const PointBuyResult off = validatePointBuy(scores(16, 8, 8, 8, 8, 8), std5e);
        CHECK_FALSE(off.valid);
        CHECK_FALSE(off.reason.empty());
        const PointBuyResult over = validatePointBuy(scores(15, 15, 15, 15, 15, 15), std5e);
        CHECK_FALSE(over.valid);
        CHECK(over.spent == 54);
        CHECK(over.remaining == -27);
    }
}

TEST_CASE("a table that sets 32 points allows the spread a 27-point table refuses", "[pointbuy]") {
    // 15 15 14 12 11 8 = 9+9+7+4+3+0 = 32: the Crucible benchmark's own example
    const Scores spread = scores(15, 15, 14, 12, 11, 8);
    CHECK_FALSE(validatePointBuy(spread, standardPointBuy()).valid);

    const EffectiveRules rules = resolvedUnder(OrderedJson{{"customRules", OrderedJson{{"pointBuyPoints", 32}}}});
    CHECK(rules.pointBuy.budget == 32);
    const PointBuyResult r = validatePointBuy(spread, rules.pointBuy);
    CHECK(r.valid);
    CHECK(r.spent == 32);
    // and 33 is one too many, even there
    CHECK_FALSE(validatePointBuy(scores(15, 15, 14, 12, 12, 8), rules.pointBuy).valid);
}

TEST_CASE("adjusting one score refuses a step off the table, out of range, or past the budget", "[pointbuy]") {
    const PointBuyConfig std5e = standardPointBuy();
    const Scores floor = minimumPointBuyScores(std5e);
    CHECK(floor == scores(8, 8, 8, 8, 8, 8));
    CHECK(adjustPointBuy(floor, "str", 1, std5e)["str"] == 9);
    CHECK(adjustPointBuy(floor, "str", -1, std5e)["str"] == 8);        // below the minimum: unchanged
    Scores maxed = scores(15, 15, 8, 8, 8, 8);                         // 18 points
    CHECK(adjustPointBuy(maxed, "con", 1, std5e)["con"] == 9);
    Scores nearly = scores(15, 15, 15, 8, 8, 8);                       // 27 points, none left
    CHECK(adjustPointBuy(nearly, "int", 1, std5e)["int"] == 8);        // past the budget: unchanged
    CHECK(adjustPointBuy(nearly, "str", 1, std5e)["str"] == 15);       // above the maximum: unchanged
}

TEST_CASE("the profile's point buy: the catalog keys narrow the standard table, a `pointBuy` object replaces it", "[pointbuy][effectiverules]") {
    SECTION("no profile: the standard table") {
        const EffectiveRules r = resolveEffectiveRules(OrderedJson::object(), {}, "fixed");
        CHECK(r.pointBuy.budget == 27);
        CHECK(r.pointBuy.minimum == 8);
        CHECK(r.pointBuy.maximum == 15);
        CHECK(r.pointBuy.costs == standardPointBuy().costs);
    }
    SECTION("catalog keys: a smaller range and a different budget") {
        const EffectiveRules r = resolvedUnder(OrderedJson{{"customRules", OrderedJson{{"pointBuyPoints", 30}, {"pointBuyMax", 14}, {"pointBuyMin", 9}}}});
        CHECK(r.pointBuy.budget == 30);
        CHECK(r.pointBuy.minimum == 9);
        CHECK(r.pointBuy.maximum == 14);
        CHECK_FALSE(validatePointBuy(scores(15, 9, 9, 9, 9, 9), r.pointBuy).valid);   // 15 is priced, but outside the range
        CHECK(validatePointBuy(scores(14, 9, 9, 9, 9, 9), r.pointBuy).valid);
        CHECK_FALSE(validatePointBuy(scores(8, 9, 9, 9, 9, 9), r.pointBuy).valid);    // 8 is below the minimum
        CHECK(pointBuyCost(9, r.pointBuy) == 1);
    }
    SECTION("catalog keys cannot reach past the standard table: it has no cost for those scores") {
        const EffectiveRules r = resolvedUnder(OrderedJson{{"customRules", OrderedJson{{"pointBuyMax", 18}, {"pointBuyMin", 6}}}});
        CHECK(r.pointBuy.minimum == 8);
        CHECK(r.pointBuy.maximum == 15);
    }
    SECTION("a `pointBuy` object (the phone app's own shape) carries its own cost table and wins over the catalog keys") {
        OrderedJson rules = OrderedJson::object();
        rules["pointBuy"] = OrderedJson{{"budget", 20}, {"minimum", 6}, {"maximum", 12}, {"costs", OrderedJson{{"6", 0}, {"8", 1}, {"10", 2}, {"12", 4}}}};
        rules["customRules"] = OrderedJson{{"pointBuyPoints", 99}};
        const EffectiveRules r = resolvedUnder(rules);
        CHECK(r.pointBuy.budget == 20);
        CHECK(r.pointBuy.minimum == 6);
        CHECK(r.pointBuy.maximum == 12);
        CHECK(pointBuyCost(8, r.pointBuy) == 1);
        CHECK_FALSE(pointBuyCost(9, r.pointBuy).has_value());    // only the listed scores are buyable
    }
    SECTION("a `pointBuy` object with no usable cost is the standard table, as the phone app does") {
        OrderedJson rules = OrderedJson::object();
        rules["pointBuy"] = OrderedJson{{"budget", 20}, {"costs", OrderedJson{{"x", 1}, {"9", -3}}}};
        const EffectiveRules r = resolvedUnder(rules);
        CHECK(r.pointBuy.budget == 27);
        CHECK(r.pointBuy.costs == standardPointBuy().costs);
    }
}

TEST_CASE("a character built by point buy is refused when its spread breaks the table's rule", "[pointbuy][creation]") {
    auto spec = [](const Scores& stats, const std::string& method, const PointBuyConfig& config) {
        CharacterSpec s;
        s.id = "pb-test";
        s.name = "Test";
        s.rulesetId = "dnd5e-2014";
        s.classId = "fighter";
        s.raceId = "human";
        s.backgroundId = "acolyte";
        s.stats = stats;
        s.scoreMethod = method;
        s.pointBuy = config;
        return s;
    };
    const Scores thirtyTwo = scores(15, 15, 14, 12, 11, 8);

    SECTION("over the budget, with the reason and the numbers") {
        const CreationResult r = createCharacter(spec(thirtyTwo, "pointbuy", standardPointBuy()), testsupport::ids(), srdItems(), LevelRules{});
        CHECK_FALSE(r.character.has_value());
        CHECK(r.error.find("32") != std::string::npos);
        CHECK(r.error.find("27") != std::string::npos);
    }
    SECTION("within a table that allows it") {
        PointBuyConfig big = standardPointBuy();
        big.budget = 32;
        CHECK(createCharacter(spec(thirtyTwo, "pointbuy", big), testsupport::ids(), srdItems(), LevelRules{}).character.has_value());
    }
    SECTION("the other methods are not held to the table") {
        CHECK(createCharacter(spec(thirtyTwo, "manual", standardPointBuy()), testsupport::ids(), srdItems(), LevelRules{}).character.has_value());
        CHECK(createCharacter(spec(thirtyTwo, "", standardPointBuy()), testsupport::ids(), srdItems(), LevelRules{}).character.has_value());
    }
}
