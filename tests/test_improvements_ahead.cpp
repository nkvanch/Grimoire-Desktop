// MIG-009: whether the Builder's "Feats & improvements" step is offered before the character exists used to be a guess in QML ("any
// level above the first"). Core answers it: how many ability score improvement or feat decisions a character of this class and level
// will have waiting, the same number creating that character would queue.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

// the decisions the finished character is actually waiting on
int queuedImprovements(const std::string& classId, int level, const LevelRules& rules) {
    CharacterSpec spec;
    spec.id = "ahead";
    spec.name = "Ahead";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = classId;
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    spec.level = level;
    const CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), rules);
    REQUIRE(made.character);
    int n = 0;
    const OrderedJson& entity = made.character->entity();
    if (entity.contains("choices") && entity["choices"].is_array()) {
        for (const auto& state : entity["choices"]) {
            if (state.contains("definition") && state["definition"].value("kind", std::string()) == "asi") ++n;
        }
    }
    return n;
}

} // namespace

TEST_CASE("the improvements and feats ahead are the ones creating the character queues", "[leveling][creation][mig009]") {
    LevelRules plain;
    LevelRules both;
    both.asiMode = "both";
    LevelRules bonus;
    bonus.bonusFeatEveryLevel = true;
    LevelRules bonusAndBoth;
    bonusAndBoth.bonusFeatEveryLevel = true;
    bonusAndBoth.asiMode = "both";
    LevelRules noFeats;
    noFeats.featsEnabled = false;
    noFeats.bonusFeatEveryLevel = true;   // no feats: the bonus feat has nothing to give

    for (const std::string classId : {"fighter", "wizard", "rogue"}) {
        for (int level : {1, 3, 4, 5, 6, 8, 10, 14, 19, 20}) {
            INFO(classId << " at level " << level);
            CHECK(improvementChoicesAhead(classId, level, srdItems(), plain) == queuedImprovements(classId, level, plain));
            CHECK(improvementChoicesAhead(classId, level, srdItems(), both) == queuedImprovements(classId, level, both));
            CHECK(improvementChoicesAhead(classId, level, srdItems(), bonus) == queuedImprovements(classId, level, bonus));
            CHECK(improvementChoicesAhead(classId, level, srdItems(), bonusAndBoth) == queuedImprovements(classId, level, bonusAndBoth));
            CHECK(improvementChoicesAhead(classId, level, srdItems(), noFeats) == queuedImprovements(classId, level, noFeats));
        }
    }
}

TEST_CASE("a first level character has none ahead, and the level above it has them only when the class gives one", "[leveling][mig009]") {
    const LevelRules plain;
    CHECK(improvementChoicesAhead("fighter", 1, srdItems(), plain) == 0);
    CHECK(improvementChoicesAhead("fighter", 3, srdItems(), plain) == 0);    // level 2 and 3 give none: the guess "above level 1" was wrong here
    CHECK(improvementChoicesAhead("fighter", 4, srdItems(), plain) == 1);
    CHECK(improvementChoicesAhead("fighter", 6, srdItems(), plain) == 2);    // fighters have an extra at 6
    CHECK(improvementChoicesAhead("wizard", 6, srdItems(), plain) == 1);
}

TEST_CASE("a house rule that gives a bonus feat every level makes every level count", "[leveling][mig009]") {
    LevelRules bonus;
    bonus.bonusFeatEveryLevel = true;
    CHECK(improvementChoicesAhead("wizard", 1, srdItems(), bonus) == 1);
    CHECK(improvementChoicesAhead("wizard", 3, srdItems(), bonus) == 3);
    bonus.featsEnabled = false;
    CHECK(improvementChoicesAhead("wizard", 3, srdItems(), bonus) == 0);
}

TEST_CASE("a class nobody has installed has nothing ahead", "[leveling][mig009]") {
    CHECK(improvementChoicesAhead("no_such_class", 10, srdItems(), LevelRules()) == 0);
    CHECK(improvementChoicesAhead("", 10, srdItems(), LevelRules()) == 0);
}
