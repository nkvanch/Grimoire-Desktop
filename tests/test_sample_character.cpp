// The welcome's sample character (phone-parity wave 3, D5; the phone's src/engine/demoCharacter.ts): a level-3 Human Fighter built by the engine,
// with its skills and gear picked and the judgement calls (subclass, fighting style) left for the player.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/SampleCharacter.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

} // namespace

TEST_CASE("the sample character is a level-3 fighter built by the engine, with its skills and gear picked", "[sample]") {
    const CreationResult made = buildSampleCharacter(testsupport::ids(), srdItems(), LevelRules{}, 1700000000000);
    INFO(made.error);
    REQUIRE(made.character.has_value());
    const CharacterDocument& doc = *made.character;
    CHECK(doc.id().rfind("demo-", 0) == 0);
    CHECK(doc.name() == "Aria Stonewall");
    CHECK(doc.level() == 3);
    const OrderedJson& identity = doc.entity()["identity"];
    CHECK(identity["classes"][0]["classId"] == "fighter");
    CHECK(identity["raceId"] == "human");
    CHECK(identity["backgroundId"] == "acolyte");
    CHECK(identity["alignment"] == "Lawful Neutral");
    CHECK(doc.entity()["stats"]["str"] == 15);
    CHECK(doc.entity()["stats"]["cha"] == 8);
    for (const auto& c : doc.entity()["choices"]) {
        if (c.value("resolved", false)) continue;
        const std::string kind = c["definition"].value("kind", std::string());
        INFO(c.value("id", std::string()));
        CHECK(kind != "skill");
        CHECK(kind != "equipment");
    }
}

TEST_CASE("the sample character says what is missing when the SRD 5.1 pack is not there", "[sample]") {
    const CreationResult made = buildSampleCharacter(testsupport::ids(), ItemCatalog{}, LevelRules{}, 1);
    CHECK_FALSE(made.character.has_value());
    CHECK(made.error == "The sample character needs the SRD 5.1 content pack to be installed.");
}
