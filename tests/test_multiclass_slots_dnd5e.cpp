// A multiclass character's spell slots come from its caster level: each full caster's levels, half of each half caster's, a third of each third
// caster's. SRD 5.2.1 rounds a Paladin's and a Ranger's half up; SRD 5.1 rounds it down (backlog 2/01, part 1, found 2026-11-16). A character
// pinned to level_up before revision 4 keeps rounding down (docs/CONTRACTS.md).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument paladin(bool is2024, int level = 3) {
    CharacterSpec s;
    s.id = "mc-slots";
    s.name = "Half and Whole";
    s.rulesetId = is2024 ? "dnd5e-2024" : "dnd5e-2014";
    s.classId = is2024 ? "paladin_2024" : "paladin";
    s.raceId = is2024 ? "human_2024" : "human";
    s.backgroundId = is2024 ? "acolyte_2024" : "acolyte";
    s.stats = {{"str", 15}, {"dex", 10}, {"con", 13}, {"int", 14}, {"wis", 10}, {"cha", 14}};
    s.level = level;
    CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

int slots(const CharacterDocument& doc, const char* tier) {
    const auto& sc = doc.entity()["spellcasting"]["slots"];
    return sc.contains(tier) ? sc[tier].value("total", 0) : 0;
}

} // namespace

TEST_CASE("a 2024 paladin's half of its levels is rounded up for multiclass spell slots, a 2014 one's down", "[multiclass][slots]") {
    LevelRules rules;
    rules.multiclassPrerequisites = false;
    {
        CharacterDocument doc = paladin(true);
        REQUIRE(levelUpClass(doc, testsupport::ids(), "wizard_2024", srdItems(), rules, std::nullopt).done);
        // caster level 3: two from the paladin's three levels (rounded up) and one from the wizard
        CHECK(slots(doc, "1") == 4);
        CHECK(slots(doc, "2") == 2);
    }
    {
        CharacterDocument doc = paladin(false);
        REQUIRE(levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), rules, std::nullopt).done);
        // caster level 2: one from the paladin (rounded down) and one from the wizard
        CHECK(slots(doc, "1") == 3);
        CHECK(slots(doc, "2") == 0);
    }
    {
        // the rule before revision 4 of level_up: rounded down for both
        LevelRules old = rules;
        old.halfCastersRoundUp = false;
        CharacterDocument doc = paladin(true);
        REQUIRE(levelUpClass(doc, testsupport::ids(), "wizard_2024", srdItems(), old, std::nullopt).done);
        CHECK(slots(doc, "1") == 3);
        CHECK(slots(doc, "2") == 0);
    }
    CHECK(dnd5eOperations().find("dnd5e.level_up")->current >= kHalfCasterRoundUpRevision);
}

// Audit of 2026-12-07, finding 9: the combined table is the rule only when two or more classes cast (SRD 5.1 and 5.2.1, Multiclassing); with one,
// that class's own table at its own level. A 2014 Paladin 5 who took a Fighter level had three 1st-level slots (half of five, rounded down, is two).
TEST_CASE("a multiclass character with one casting class keeps that class's own spell slots", "[multiclass][slots]") {
    LevelRules rules;
    rules.multiclassPrerequisites = false;
    CharacterDocument doc = paladin(false, 5);
    REQUIRE(slots(doc, "1") == 4);
    REQUIRE(slots(doc, "2") == 2);
    REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), rules, std::nullopt).done);
    CHECK(slots(doc, "1") == 4);
    CHECK(slots(doc, "2") == 2);
    REQUIRE(levelUpClass(doc, testsupport::ids(), "paladin", srdItems(), rules, std::nullopt).done);   // the casting class's own sixth level
    CHECK(slots(doc, "1") == 4);
    CHECK(slots(doc, "2") == 2);
    REQUIRE(levelUpClass(doc, testsupport::ids(), "paladin", srdItems(), rules, std::nullopt).done);
    CHECK(slots(doc, "2") == 3);   // Paladin 7: four, three
    {
        // the rule before level_up revision 5: the combined table, half of five rounded down
        LevelRules old = rules;
        old.soleCasterOwnTable = false;
        CharacterDocument earlier = paladin(false, 5);
        REQUIRE(levelUpClass(earlier, testsupport::ids(), "fighter", srdItems(), old, std::nullopt).done);
        CHECK(slots(earlier, "1") == 3);
        CHECK(slots(earlier, "2") == 0);
    }
    CHECK(dnd5eOperations().find("dnd5e.level_up")->current == kSoleCasterOwnTableRevision);
}

// A class counts as casting once it adds to the caster level: a 2014 Ranger 1 has no Spellcasting feature yet, so a Paladin 5 who takes it keeps
// the Paladin's own slots, as the phone app does (its audit of 2026-12-08, 7).
TEST_CASE("a class that has no spellcasting yet leaves the other class's own spell slots", "[multiclass][slots]") {
    LevelRules rules;
    rules.multiclassPrerequisites = false;
    CharacterDocument doc = paladin(false, 5);
    REQUIRE(levelUpClass(doc, testsupport::ids(), "ranger", srdItems(), rules, std::nullopt).done);
    CHECK(slots(doc, "1") == 4);
    CHECK(slots(doc, "2") == 2);
}
