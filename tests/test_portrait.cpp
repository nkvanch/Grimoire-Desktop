// A character's optional portrait (photos plan, Task 5): identity.portraitUri, a data: URI the phone keeps as an unknown member.
#include "tests/TestSupport.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Portrait.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

TEST_CASE("a portrait is set and removed on the character's identity", "[portrait]") {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.document.has_value());
    CharacterDocument doc = std::move(*parsed.document);
    const OrderedJson before = doc.entity()["identity"];

    CHECK(setPortrait(doc, "data:image/png;base64,AAAA"));
    CHECK(doc.entity()["identity"]["portraitUri"] == "data:image/png;base64,AAAA");
    OrderedJson others = doc.entity()["identity"];
    others.erase("portraitUri");
    CHECK(others == before);   // nothing else on the identity changes

    auto again = CharacterDocument::parse(doc.serialize());
    REQUIRE(again.document.has_value());
    CHECK(again.document->entity()["identity"]["portraitUri"] == "data:image/png;base64,AAAA");

    CHECK(setPortrait(doc, ""));
    CHECK_FALSE(doc.entity()["identity"].contains("portraitUri"));
    CHECK(doc.entity()["identity"] == before);
    CHECK_FALSE(setPortrait(doc, ""));   // nothing to remove: no change
    CHECK_FALSE(setPortrait(doc, "not a picture"));   // only a picture is kept
}
