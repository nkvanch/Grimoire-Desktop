// Raising the ability cap during an improvement (the person's decision 1 of 2026-11-25, widened; the phone's engine/capRaise.ts, same words).
// The cap is read from the character's rules each time. Raising it never edits a preset or rules another character uses: a character on its
// own profile has that profile's cap raised; any other moves to a new profile with the same rules and the higher cap.
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {
OrderedJson character(const std::string& profileId) {
    OrderedJson e = {{"id", "c1"}, {"rulesetId", "dnd5e-2014"}};
    if (!profileId.empty()) e["customRuleProfileId"] = profileId;
    return e;
}
RuleProfile saved(const std::string& id, const std::string& name, int cap) {
    RuleProfile p;
    p.id = id;
    p.name = name;
    p.baseRulesetId = "dnd5e-2014";
    p.rules = {{"hpMode", "max"}, {"maxAbilityScore", cap}, {"customRules", {{"hpMinHalfDie", true}}}};
    return p;
}
std::vector<RuleProfile> profilesWith(const RuleProfile& p) {
    std::vector<RuleProfile> out = builtinRuleProfiles();
    out.push_back(p);
    return out;
}
} // namespace

TEST_CASE("a character on its own profile has that profile's cap raised", "[caps][decision1]") {
    const auto plan = planCapRaise(character("mine"), "Aster", 22, profilesWith(saved("mine", "Our table", 20)), false);
    REQUIRE(plan);
    CHECK_FALSE(plan->movesOut);
    CHECK(plan->profile.id == "mine");
    CHECK(plan->profile.name == "Our table");
    CHECK(plan->profile.rules["maxAbilityScore"] == 22);
    CHECK(plan->profile.rules["hpMode"] == "max");   // the rest as it was
    CHECK(plan->title == "Raise the cap");
    CHECK(plan->warning == "This raises the ability cap of \"Our table\" from 20 to 22. Only Aster plays by these rules, so no one else changes.");
    CHECK(plan->historyLabel == "Ability cap raised from 20 to 22 (\"Our table\"); ability scores raised");
}

TEST_CASE("a character on the rules as written moves to rules of its own with the higher cap", "[caps][decision1]") {
    const auto plan = planCapRaise(character(""), "Aster", 22, builtinRuleProfiles(), false);
    REQUIRE(plan);
    CHECK(plan->movesOut);
    CHECK(plan->profile.id.empty());   // new: the caller names it
    CHECK(plan->profile.name == "D&D 5e (2014), ability cap 22");
    CHECK(plan->profile.baseRulesetId == "dnd5e-2014");
    CHECK(plan->profile.rules["maxAbilityScore"] == 22);
    CHECK(plan->title == "Raise the cap: rules of its own");
    CHECK(plan->warning == "This raises Aster's ability cap from 20 to 22. D&D 5e (2014) caps abilities at 20, so Aster moves out of those preset rules onto "
                           "rules of its own, \"D&D 5e (2014), ability cap 22\": the same rules with the higher cap. No other character changes.");
    CHECK(plan->historyLabel == "Ability cap raised from 20 to 22, moving to \"D&D 5e (2014), ability cap 22\"; ability scores raised");
}

TEST_CASE("a preset, or a profile other characters share, is never edited: the character moves out", "[caps][decision1]") {
    const auto onPreset = planCapRaise(character("preset-dnd5e-2014"), "Aster", 21, builtinRuleProfiles(), false);
    REQUIRE(onPreset);
    CHECK(onPreset->movesOut);
    CHECK(onPreset->profile.name == "D&D 5e (2014), as written, ability cap 21");

    const auto shared = planCapRaise(character("ours"), "", 24, profilesWith(saved("ours", "Our table", 20)), true);
    REQUIRE(shared);
    CHECK(shared->movesOut);
    CHECK(shared->profile.id.empty());
    CHECK(shared->profile.name == "Our table, ability cap 24");
    CHECK(shared->profile.rules["hpMode"] == "max");   // the same rules
    CHECK(shared->profile.rules["customRules"]["hpMinHalfDie"] == true);
    CHECK(shared->warning == "This raises This character's ability cap from 20 to 24. Our table caps abilities at 20, so This character moves out of the rules "
                             "it shares with other characters onto rules of its own, \"Our table, ability cap 24\": the same rules with the higher cap. No "
                             "other character changes.");
}

TEST_CASE("nothing to raise for an uncapped character, or to a cap no higher than the one it has", "[caps][decision1]") {
    RuleProfile uncapped = saved("free", "Free", 20);
    uncapped.rules["maxAbilityScore"] = nullptr;
    CHECK_FALSE(planCapRaise(character("free"), "Aster", 22, profilesWith(uncapped), false));
    CHECK_FALSE(planCapRaise(character(""), "Aster", 20, builtinRuleProfiles(), false));
}
