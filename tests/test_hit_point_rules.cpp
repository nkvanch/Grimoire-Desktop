// Hit points gained at a level: one implementation (hitPointGain), used by level-up and by the Builder's preview (estimateHitPoints).
// Architecture migration MIG-006: the Builder used to carry its own copy of this arithmetic in QML.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

LevelRules rulesWith(const std::string& mode, bool minHalfDie = false) {
    LevelRules r;
    r.hpMode = mode;
    r.hpMinHalfDie = minHalfDie;
    return r;
}

} // namespace

TEST_CASE("the first level takes the whole die, later levels the table's mode, and a level never gives less than one", "[hitpoints][mig006]") {
    SECTION("the first level") {
        CHECK(hitPointGain(10, 2, true, rulesWith("fixed")) == 12);
        CHECK(hitPointGain(10, 2, true, rulesWith("max")) == 12);
        CHECK(hitPointGain(10, 2, true, rulesWith("rolled"), 3) == 12);   // not rolled: the first level is always the die
    }
    SECTION("later levels, by mode") {
        CHECK(hitPointGain(10, 2, false, rulesWith("fixed")) == 8);      // die / 2 + 1 = 6, plus 2
        CHECK(hitPointGain(10, 2, false, rulesWith("max")) == 12);
        CHECK(hitPointGain(10, 2, false, rulesWith("rolled"), 3) == 5);  // what was rolled, plus 2
        CHECK(hitPointGain(8, 1, false, rulesWith("fixed")) == 6);       // 5 + 1
    }
    SECTION("rolled hit points raised to half the die when the table says so") {
        CHECK(hitPointGain(10, 0, false, rulesWith("rolled", true), 2) == 5);    // half of d10 is 5
        CHECK(hitPointGain(10, 0, false, rulesWith("rolled", false), 2) == 2);
        CHECK(hitPointGain(10, 0, false, rulesWith("rolled", true), 8) == 8);    // a good roll is left alone
    }
    SECTION("never less than one") {
        CHECK(hitPointGain(6, -3, false, rulesWith("fixed")) == 1);     // 4 - 3
        CHECK(hitPointGain(6, -5, false, rulesWith("fixed")) == 1);
        CHECK(hitPointGain(6, -9, true, rulesWith("fixed")) == 1);
    }
}

TEST_CASE("a new character's hit points are the first level's die and each later level's gain", "[hitpoints][mig006]") {
    CHECK(estimateHitPoints(10, 1, 2, "fixed") == 12);
    CHECK(estimateHitPoints(10, 3, 2, "fixed") == 28);   // 12 + 8 + 8
    CHECK(estimateHitPoints(10, 3, 2, "max") == 36);     // 12 + 12 + 12
    CHECK(estimateHitPoints(10, 3, 2, "rolled") == 28);  // an estimate cannot roll: it takes the average
    CHECK(estimateHitPoints(6, 5, -4, "fixed") == 6);    // 2 (a whole d6, less 4) + 1 + 1 + 1 + 1
    CHECK(estimateHitPoints(10, 0, 2, "fixed") == 0);    // no level, no hit points
}

TEST_CASE("level-up gains exactly what the shared rule says", "[hitpoints][mig006]") {
    for (const char* mode : {"fixed", "max"}) {
        INFO(mode);
        auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
        REQUIRE(parsed.ok());
        CharacterDocument doc = *parsed.document;
        const int before = doc.entity()["resources"]["hp"]["maximum"].get<int>();
        const int conMod = abilityModifierFromEffects(doc, "con", &srdItems());
        REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), rulesWith(mode), std::nullopt).done);
        const int after = doc.entity()["resources"]["hp"]["maximum"].get<int>();
        CHECK(after - before == hitPointGain(10, conMod, false, rulesWith(mode)));
    }
}
