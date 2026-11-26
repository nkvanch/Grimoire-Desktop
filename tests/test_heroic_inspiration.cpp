// Heroic Inspiration on the sheet (phone features, Task 1): one at most, gained, spent or given away; the phone's own rules
// (src/engine/heroicInspiration.ts).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/HeroicInspiration.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

CharacterDocument character(const std::string& ruleset) {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["rulesetId"] = ruleset;
    doc.entity().erase("heroicInspiration");
    return doc;
}

} // namespace

TEST_CASE("gaining Heroic Inspiration sets it, and a second is an overflow that changes nothing", "[heroic]") {
    CharacterDocument doc = character("dnd5e-2024");
    CHECK_FALSE(hasHeroicInspiration(doc.entity()));
    const InspirationGain first = gainHeroicInspiration(doc);
    CHECK_FALSE(first.overflow);
    CHECK(first.changed);
    CHECK(hasHeroicInspiration(doc.entity()));
    const OrderedJson before = doc.entity();
    const InspirationGain second = gainHeroicInspiration(doc);
    CHECK(second.overflow);
    CHECK_FALSE(second.changed);
    CHECK(doc.entity() == before);
}

TEST_CASE("spending clears it, and spending none changes nothing", "[heroic]") {
    CharacterDocument doc = character("dnd5e-2024");
    CHECK_FALSE(spendHeroicInspiration(doc));
    REQUIRE(gainHeroicInspiration(doc).changed);
    CHECK(spendHeroicInspiration(doc));
    CHECK_FALSE(hasHeroicInspiration(doc.entity()));
    CHECK(doc.entity()["heroicInspiration"] == false);
}

TEST_CASE("the panel shows for a 2024 character and for anyone holding it", "[heroic]") {
    CharacterDocument modern = character("dnd5e-2024");
    CHECK(showsHeroicInspiration(modern.entity()));
    CharacterDocument old = character("dnd5e-2014");
    CHECK_FALSE(showsHeroicInspiration(old.entity()));
    old.entity()["heroicInspiration"] = true;   // given by the table
    CHECK(showsHeroicInspiration(old.entity()));
}

TEST_CASE("a Resourceful character gains it on a long rest, others do not", "[heroic]") {
    CharacterDocument doc = character("dnd5e-2024");
    CHECK_FALSE(grantsHeroicInspirationOnLongRest(doc.entity()));
    doc.entity()["features"].push_back(OrderedJson::parse(R"({"id":"resourceful","name":"Resourceful","source":{"kind":"race","refId":"human"},
        "level":null,"isActive":true,"actions":[],"choices":[],
        "effects":[{"type":"flag","target":"heroic_inspiration_on_long_rest","operation":"set","value":true}]})"));
    CHECK(grantsHeroicInspirationOnLongRest(doc.entity()));
    REQUIRE(takeRest(doc, RestKind::Long, nullptr).changed);
    CHECK(hasHeroicInspiration(doc.entity()));
}
