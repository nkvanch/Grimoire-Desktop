// CRE-09: rolling ability scores. Four six-sided dice, the lowest dropped, six times; the player then gives each result to an ability. The rolling and
// the check that the scores are the rolled ones live in core; the Builder only asks.
#include "core/dice/Dice.h"
#include "core/ruleset/dnd5e/rules/AbilityGeneration.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <numeric>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

// the same four dice, drawn the same way from a copy of the generator, so the expectation does not use the function under test
int expectedScore(Rng rng) {
    std::vector<int> dice;
    for (int i = 0; i < 4; ++i) dice.push_back(roll(parseDice("1d6"), rng));
    std::sort(dice.begin(), dice.end());
    return dice[1] + dice[2] + dice[3];
}

std::map<std::string, int> scoresOf(const std::vector<int>& values) {
    static const char* abilities[] = {"str", "dex", "con", "int", "wis", "cha"};
    std::map<std::string, int> out;
    for (size_t i = 0; i < 6 && i < values.size(); ++i) out[abilities[i]] = values[i];
    return out;
}

} // namespace

TEST_CASE("an ability score is four dice with the lowest dropped", "[abilities][cre-09]") {
    for (unsigned seed = 1; seed <= 300; ++seed) {
        Rng rng(seed);
        const Rng replay = rng;
        CHECK(rollAbilityScore(rng) == expectedScore(replay));
    }
}

TEST_CASE("rolled scores fall between 3 and 18 and average about 12.2", "[abilities][cre-09]") {
    Rng rng(20261102);
    long total = 0;
    int low = 99, high = 0;
    const int n = 40000;
    for (int i = 0; i < n; ++i) {
        const int s = rollAbilityScore(rng);
        total += s;
        low = std::min(low, s);
        high = std::max(high, s);
    }
    CHECK(low >= 3);
    CHECK(high <= 18);
    CHECK(low <= 4);     // the bottom of the range is reachable
    CHECK(high >= 17);   // and the top
    const double mean = static_cast<double>(total) / n;
    CHECK(mean > 12.1);   // 4d6 drop lowest has a mean of 12.2446
    CHECK(mean < 12.4);
}

TEST_CASE("a set is six rolled scores, each drawn in turn", "[abilities][cre-09]") {
    Rng rng(7);
    Rng replay = rng;
    const std::vector<int> set = rollAbilityScoreSet(rng);
    REQUIRE(set.size() == 6);
    for (int value : set) {
        CHECK(value == expectedScore(replay));
        // advance the replay by the four dice that score used
        for (int i = 0; i < 4; ++i) roll(parseDice("1d6"), replay);
    }
}

TEST_CASE("the scores are valid exactly when they are the rolled ones, in any order", "[abilities][cre-09]") {
    const std::vector<int> rolled = {15, 14, 14, 11, 9, 8};
    // in the order rolled, and in another
    CHECK(rolledScoresMatch(scoresOf({15, 14, 14, 11, 9, 8}), rolled));
    CHECK(rolledScoresMatch(scoresOf({8, 9, 11, 14, 14, 15}), rolled));
    CHECK(rolledScoresMatch(scoresOf({14, 15, 8, 14, 9, 11}), rolled));
    // a value changed, a value used twice that was rolled once, a value not rolled
    CHECK_FALSE(rolledScoresMatch(scoresOf({15, 14, 14, 11, 9, 9}), rolled));
    CHECK_FALSE(rolledScoresMatch(scoresOf({15, 15, 14, 11, 9, 8}), rolled));
    CHECK_FALSE(rolledScoresMatch(scoresOf({16, 14, 14, 11, 9, 8}), rolled));
    // an ability missing, an extra one, nothing rolled yet
    std::map<std::string, int> missing = scoresOf({15, 14, 14, 11, 9, 8});
    missing.erase("cha");
    CHECK_FALSE(rolledScoresMatch(missing, rolled));
    CHECK_FALSE(rolledScoresMatch(scoresOf({15, 14, 14, 11, 9, 8}), {}));
    CHECK_FALSE(rolledScoresMatch(scoresOf({15, 14, 14, 11, 9, 8}), {15, 14, 14, 11, 9}));   // a set of five is not a set
}

TEST_CASE("a table names how its characters' scores are made, and the book's way is the standard array", "[abilities][cre-09][effectiverules]") {
    const EffectiveRules plain = effectiveRulesFor("", "dnd5e-2014", {}, "fixed");
    CHECK(plain.abilityGenerationMode == "standard");

    auto modeOf = [](const char* json) {
        RuleProfile p;
        p.id = "p";
        p.name = "p";
        p.baseRulesetId = "dnd5e-2014";
        p.rules = OrderedJson::parse(json);
        return effectiveRulesFor("p", "dnd5e-2014", {p}, "fixed").abilityGenerationMode;
    };
    CHECK(modeOf(R"({"abilityGenerationMode": "roll"})") == "roll");
    CHECK(modeOf(R"({"abilityGenerationMode": "pointbuy"})") == "pointbuy");
    CHECK(modeOf(R"({"abilityGenerationMode": "manual"})") == "manual");
    CHECK(modeOf(R"({"abilityGenerationMode": "standard"})") == "standard");
    // a value this build does not know is the book's way, as the phone app reads it
    CHECK(modeOf(R"({"abilityGenerationMode": "dice-tower"})") == "standard");
    CHECK(modeOf(R"({"abilityGenerationMode": 3})") == "standard");
}

// ── saving an edited profile keeps what the editor does not show ─────────────────────────────────────────────────────────────

TEST_CASE("an edited profile keeps the members the editor does not touch", "[abilities][cre-09][effectiverules]") {
    // a profile the phone app made: its own point-buy table, a member this build does not know, and the hit point mode
    const OrderedJson previous = OrderedJson::parse(R"({
        "hpMode": "rolled", "maxAbilityScore": 22, "abilityGenerationMode": "roll",
        "pointBuy": {"budget": 30, "minimum": 8, "maximum": 15},
        "somethingNew": {"kept": true},
        "customRules": {"hpMinHalfDie": true}
    })");
    ProfileEdit edit;
    edit.hpMode = "max";
    edit.maxAbilityScore = 20;
    edit.abilityGenerationMode = "pointbuy";
    edit.customRules = OrderedJson::parse(R"({"asiMode": "both"})");
    const OrderedJson saved = editedProfileRules(previous, edit);
    CHECK(saved["hpMode"] == "max");
    CHECK(saved["maxAbilityScore"] == 20);
    CHECK(saved["abilityGenerationMode"] == "pointbuy");
    CHECK(saved["customRules"] == edit.customRules);          // the catalog's settings are the editor's, written as it has them
    CHECK(saved["pointBuy"] == previous["pointBuy"]);         // not the editor's: kept
    CHECK(saved["somethingNew"] == previous["somethingNew"]); // not known to this build: kept
}

TEST_CASE("the way scores are made is written only when it says something", "[abilities][cre-09][effectiverules]") {
    ProfileEdit edit;
    edit.hpMode = "fixed";
    edit.abilityGenerationMode = "standard";
    edit.customRules = OrderedJson::object();
    // a new profile, or one that never named it, is not given the member for the book's way
    CHECK_FALSE(editedProfileRules(OrderedJson::object(), edit).contains("abilityGenerationMode"));
    CHECK_FALSE(editedProfileRules(OrderedJson::parse(R"({"hpMode": "fixed"})"), edit).contains("abilityGenerationMode"));
    // one that named it keeps naming it, even when it is changed back to the book's way
    CHECK(editedProfileRules(OrderedJson::parse(R"({"abilityGenerationMode": "roll"})"), edit)["abilityGenerationMode"] == "standard");
    // a way is written when chosen, and an unknown one is not written
    edit.abilityGenerationMode = "roll";
    CHECK(editedProfileRules(OrderedJson::object(), edit)["abilityGenerationMode"] == "roll");
    edit.abilityGenerationMode = "dice-tower";
    CHECK_FALSE(editedProfileRules(OrderedJson::object(), edit).contains("abilityGenerationMode"));
    // the hit point mode is one of the three, and a score limit may be none
    edit.hpMode = "whatever";
    edit.maxAbilityScore = std::nullopt;
    const OrderedJson saved = editedProfileRules(OrderedJson::object(), edit);
    CHECK(saved["hpMode"] == "fixed");
    CHECK(saved["maxAbilityScore"].is_null());
}
