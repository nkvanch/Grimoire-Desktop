// A multiclass character's spell slots come from its caster level: each full caster's levels, half of each half caster's, a third of each third
// caster's. SRD 5.2.1 rounds a Paladin's and a Ranger's half up; SRD 5.1 rounds it down (backlog 2/01, part 1, found 2026-11-16). The phone app
// rounds down for both, so a character pinned to level_up before revision 4 keeps the old rule (docs/CONTRACTS.md).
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

CharacterDocument paladin3(bool is2024) {
    CharacterSpec s;
    s.id = "mc-slots";
    s.name = "Half and Whole";
    s.rulesetId = is2024 ? "dnd5e-2024" : "dnd5e-2014";
    s.classId = is2024 ? "paladin_2024" : "paladin";
    s.raceId = is2024 ? "human_2024" : "human";
    s.backgroundId = is2024 ? "acolyte_2024" : "acolyte";
    s.stats = {{"str", 15}, {"dex", 10}, {"con", 13}, {"int", 14}, {"wis", 10}, {"cha", 14}};
    s.level = 3;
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
        CharacterDocument doc = paladin3(true);
        REQUIRE(levelUpClass(doc, testsupport::ids(), "wizard_2024", srdItems(), rules, std::nullopt).done);
        // caster level 3: two from the paladin's three levels (rounded up) and one from the wizard
        CHECK(slots(doc, "1") == 4);
        CHECK(slots(doc, "2") == 2);
    }
    {
        CharacterDocument doc = paladin3(false);
        REQUIRE(levelUpClass(doc, testsupport::ids(), "wizard", srdItems(), rules, std::nullopt).done);
        // caster level 2: one from the paladin (rounded down) and one from the wizard
        CHECK(slots(doc, "1") == 3);
        CHECK(slots(doc, "2") == 0);
    }
    {
        // the rule before revision 4 of level_up (and the phone app's): rounded down for both
        LevelRules old = rules;
        old.halfCastersRoundUp = false;
        CharacterDocument doc = paladin3(true);
        REQUIRE(levelUpClass(doc, testsupport::ids(), "wizard_2024", srdItems(), old, std::nullopt).done);
        CHECK(slots(doc, "1") == 3);
        CHECK(slots(doc, "2") == 0);
    }
    CHECK(dnd5eOperations().find("dnd5e.level_up")->current == kHalfCasterRoundUpRevision);
}
