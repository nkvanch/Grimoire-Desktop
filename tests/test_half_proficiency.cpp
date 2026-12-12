// Jack of All Trades and Remarkable Athlete add half the proficiency bonus to a check that does not already use it (the phone's audit of
// 2026-12-08, 9, and its halfProficiency.test.ts): both were text only, so a level 9 Bard showed +0 on untrained Athletics, not +2.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace grimoire;

namespace {

CharacterDocument make(const std::string& rulesetId, const std::string& classId, int level, const std::string& subclassId = std::string()) {
    const bool v2024 = rulesetId == "dnd5e-2024";
    CharacterSpec s;
    s.id = "half-" + classId + "-" + std::to_string(level);
    s.name = "Probe";
    s.rulesetId = rulesetId;
    s.classId = classId;
    s.raceId = v2024 ? "human_2024" : "human";
    s.backgroundId = v2024 ? "acolyte_2024" : "acolyte";
    s.subclassId = subclassId;
    s.stats = {{"str", 10}, {"dex", 14}, {"con", 12}, {"int", 10}, {"wis", 10}, {"cha", 16}};
    s.level = level;
    const CreationResult r = createCharacter(s, testsupport::ids(), testsupport::srdItems(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    return *r.character;
}

CharacterDocument without(CharacterDocument doc, const std::string& featureId) {
    OrderedJson kept = OrderedJson::array();
    for (const auto& f : doc.entity()["features"])
        if (f.value("id", std::string()) != featureId) kept.push_back(f);
    doc.entity()["features"] = kept;
    return doc;
}

NativeDerived derived(const CharacterDocument& doc) { return recomputeDerived(doc, &testsupport::srdItems()); }

// a skill the character is not trained in, by the ability it uses
std::string untrained(const NativeDerived& d, const std::string& ability) {
    for (const auto& [skill, check] : d.skillChecks.items()) {
        const OrderedJson& flags = d.skillFlags[skill];
        if (check.value("ability", std::string()) == ability && !flags.value("trained", false) && !flags.value("expertise", false)) return skill;
    }
    FAIL("no untrained " << ability << " skill");
    return {};
}

int bonus(const NativeDerived& d, const std::string& skill) { return d.skillChecks[skill].value("bonus", 0); }
int number(const NativeDerived& d, const char* stat) { return static_cast<int>(d.derived[stat].get<double>()); }

int sum(const std::optional<std::vector<ValuePart>>& parts) {
    REQUIRE(parts.has_value());
    int total = 0;
    for (const auto& p : *parts) total += p.value;
    return total;
}

} // namespace

TEST_CASE("5e Jack of All Trades adds half the bonus to an untrained skill, the passive scores and initiative", "[half-proficiency]") {
    const CharacterDocument bard = make("dnd5e-2014", "bard", 9);   // proficiency bonus +4
    const NativeDerived with = derived(bard), plain = derived(without(bard, "jack_of_all_trades"));
    const std::string athletics = untrained(with, "str");
    CHECK(bonus(with, athletics) == bonus(plain, athletics) + 2);
    CHECK(number(with, "initiative") == number(plain, "initiative") + 2);
    CHECK(number(with, "passiveInvestigation") == number(plain, "passiveInvestigation") + 2);
    const NativeDerived five = derived(make("dnd5e-2014", "bard", 5));   // +3: half is 1
    const std::string fiveAthletics = untrained(five, "str");
    CHECK(bonus(five, fiveAthletics) == bonus(derived(without(make("dnd5e-2014", "bard", 5), "jack_of_all_trades")), fiveAthletics) + 1);
}

TEST_CASE("5.5e Jack of All Trades adds it to an untrained skill, not to initiative", "[half-proficiency]") {
    const CharacterDocument bard = make("dnd5e-2024", "bard_2024", 9);
    const NativeDerived with = derived(bard), plain = derived(without(bard, "bard_2024_jack_of_all_trades"));
    const std::string athletics = untrained(with, "str");
    CHECK(bonus(with, athletics) == bonus(plain, athletics) + 2);
    CHECK(number(with, "initiative") == number(plain, "initiative"));
}

TEST_CASE("the breakdowns name Jack of All Trades and add up to the number shown", "[half-proficiency]") {
    const CharacterDocument bard = make("dnd5e-2014", "bard", 9);
    const NativeDerived d = derived(bard);
    const std::string athletics = untrained(d, "str");
    const auto parts = explainStat(bard, athletics, &testsupport::srdItems());
    CHECK(sum(parts) == bonus(d, athletics));
    bool named = false;
    for (const auto& p : *parts) named = named || p.label == "Jack of All Trades (half proficiency)";
    CHECK(named);
    CHECK(sum(explainStat(bard, "initiative", &testsupport::srdItems())) == number(d, "initiative"));
}

TEST_CASE("Remarkable Athlete adds half the bonus, rounded up, to Strength, Dexterity and Constitution checks and initiative only", "[half-proficiency]") {
    const CharacterDocument champion = make("dnd5e-2014", "fighter", 7, "champion");   // proficiency bonus +3: half rounded up is 2
    const NativeDerived with = derived(champion), plain = derived(without(champion, "remarkable_athlete"));
    const std::string dexSkill = untrained(with, "dex"), intSkill = untrained(with, "int");
    CHECK(bonus(with, dexSkill) == bonus(plain, dexSkill) + 2);
    CHECK(number(with, "initiative") == number(plain, "initiative") + 2);
    CHECK(bonus(with, intSkill) == bonus(plain, intSkill));
}
