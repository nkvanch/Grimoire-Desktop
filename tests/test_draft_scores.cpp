// Changing the scores of a character being built keeps what was already chosen for it (found 2026-11-19: the Builder threw the whole draft away,
// skill and proficiency picks with it, whenever a score changed). The draft takes the new scores in place: its hit points follow the Constitution
// modifier, and scores the creation rules would refuse are refused here too.
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

using namespace grimoire;

namespace {

using testsupport::srd51Items;

CharacterSpec fighterSpec(int con, int level = 3) {
    CharacterSpec s;
    s.id = "draft";
    s.name = "Draft";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", con}, {"int", 9}, {"wis", 9}, {"cha", 7}};
    s.level = level;
    return s;
}

// the skills the character is trained in, as the sheet works them out
std::set<std::string> skillsOf(const CharacterDocument& doc) {
    const NativeDerived native = recomputeDerived(doc, &srd51Items());
    std::set<std::string> out;
    for (const auto& [skill, flags] : native.skillFlags.items())
        if (flagMember(flags, "trained", false)) out.insert(skill);
    return out;
}

} // namespace

TEST_CASE("a draft given new scores keeps its picks, and its hit points follow the Constitution modifier", "[creation][draft-scores]") {
    const CreationResult made = createCharacter(fighterSpec(13), testsupport::ids(), srd51Items(), LevelRules{});   // CON 14 with the human's +1: +2
    REQUIRE(made.character.has_value());
    CharacterDocument doc = *made.character;

    // the fighter's two skills
    std::string choiceId;
    for (const auto& c : describePendingChoices(doc, srd51Items()))
        if (textMember(c, "kind") == "skill") choiceId = textMember(c, "id");
    REQUIRE_FALSE(choiceId.empty());
    REQUIRE(resolveChoice(doc, testsupport::ids(), choiceId, {"athletics", "perception"}, srd51Items()).done);
    const std::set<std::string> skills = skillsOf(doc);
    REQUIRE(skills.count("athletics") == 1);
    const int maxBefore = intMember(doc.entity()["resources"]["hp"], "maximum");

    CharacterSpec changed = fighterSpec(15);   // CON 16: +3, one more per level
    const CreationResult r = setDraftScores(doc, changed, fighterSpec(13).stats, srd51Items(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.error.empty());
    CHECK(intMember(doc.entity()["stats"], "con") == 15);
    CHECK(skillsOf(doc) == skills);   // the picks are kept
    CHECK(intMember(doc.entity()["resources"]["hp"], "maximum") == maxBefore + 3);   // +1 for each of the three levels
    for (const auto& c : describePendingChoices(doc, srd51Items())) CHECK(textMember(c, "id") != choiceId);   // and still made
}

TEST_CASE("scores the creation rules refuse are refused for a draft, and the draft is left as it was", "[creation][draft-scores]") {
    const CreationResult made = createCharacter(fighterSpec(13), testsupport::ids(), srd51Items(), LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument doc = *made.character;
    const OrderedJson before = doc.entity();
    CharacterSpec bad = fighterSpec(31);
    const CreationResult r = setDraftScores(doc, bad, fighterSpec(13).stats, srd51Items(), LevelRules{});
    CHECK_FALSE(r.error.empty());
    CHECK(doc.entity() == before);
}

TEST_CASE("an ability score improvement taken on a draft stays on top of its new scores", "[creation][draft-scores]") {
    const CreationResult made = createCharacter(fighterSpec(13, 4), testsupport::ids(), srd51Items(), LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument doc = *made.character;
    std::string asiId;
    for (const auto& c : describePendingChoices(doc, srd51Items()))
        if (textMember(c, "mode") == "asi") asiId = textMember(c, "id");
    REQUIRE_FALSE(asiId.empty());
    REQUIRE(applyAsi(doc, asiId, {{"str", 2}}, std::nullopt, srd51Items()).done);
    REQUIRE(intMember(doc.entity()["stats"], "str") == 17);   // 15 and the +2 (the human's +1 is not in the base)

    CharacterSpec changed = fighterSpec(13, 4);
    changed.stats["str"] = 12;
    REQUIRE(setDraftScores(doc, changed, fighterSpec(13, 4).stats, srd51Items(), LevelRules{}).error.empty());
    CHECK(intMember(doc.entity()["stats"], "str") == 14);   // the new 12, and the improvement's +2 still on it
    for (const auto& c : describePendingChoices(doc, srd51Items())) CHECK(textMember(c, "id") != asiId);
}
