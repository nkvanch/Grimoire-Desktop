// A class's casting is read from its record (spellcastingStyle) before the books' list of class ids (backlog 3/06, contract HB-001): a
// class that exists only in a pack casts like the books' classes with no change to the engine.
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "tests/TestSupport.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

// a class no book has, as a pack would carry it: its record says how it casts
ItemCatalog catalogWithClass(const std::string& id, const std::string& style) {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("class", OrderedJson{{"id", id}, {"name", "Pack Class"}, {"hitDie", 8}, {"spellcastingAbility", "cha"}, {"spellcastingStyle", style}});
    return catalog;
}

// a level 1 character of that class, its first slot spent
CharacterDocument characterOf(const std::string& classId) {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-bard-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& identity = doc.entity()["identity"];
    identity["classId"] = classId;
    identity["classes"] = OrderedJson::array({OrderedJson{{"classId", classId}, {"subclassId", nullptr}, {"level", 1}}});
    doc.entity()["spellcasting"]["slots"]["1"] = OrderedJson{{"total", 1}, {"used", 1}};
    return doc;
}

} // namespace

TEST_CASE("a pact-magic class that exists only in a pack gets its slots back on a short rest", "[rest][casting][hb-001]") {
    const ItemCatalog catalog = catalogWithClass("hex_knight", "pact");
    CharacterDocument doc = characterOf("hex_knight");
    takeRest(doc, RestKind::Short, &catalog);
    CHECK(doc.entity()["spellcasting"]["slots"]["1"]["used"] == 0);
}

TEST_CASE("a class whose record casts in full, or by halves, but not by pact keeps its spent slots through a short rest", "[rest][casting][hb-001]") {
    for (const char* style : {"full", "half"}) {
        INFO(style);
        const ItemCatalog catalog = catalogWithClass("pack_caster", style);
        CharacterDocument doc = characterOf("pack_caster");
        takeRest(doc, RestKind::Short, &catalog);
        CHECK(doc.entity()["spellcasting"]["slots"]["1"]["used"] == 1);
    }
}

TEST_CASE("the slots a class gives at a level come from its record's casting style, the books' classes from their table", "[leveling][casting][hb-001]") {
    const ItemCatalog full = catalogWithClass("pack_caster", "full");
    CHECK(classSpellSlotsAtLevel("pack_caster", 1, &full) == std::vector<int>{2, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(classSpellSlotsAtLevel("pack_caster", 5, &full) == std::vector<int>{4, 3, 2, 0, 0, 0, 0, 0, 0});
    const ItemCatalog pact = catalogWithClass("hex_knight", "pact");
    CHECK(classSpellSlotsAtLevel("hex_knight", 3, &pact) == std::vector<int>{0, 2, 0, 0, 0, 0, 0, 0, 0});
    // a class the books name reads its own table, with or without the catalog; one that says nothing gives nothing
    CHECK(classSpellSlotsAtLevel("wizard", 1, &full) == std::vector<int>{2, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(classSpellSlotsAtLevel("wizard", 1, nullptr) == std::vector<int>{2, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(classSpellSlotsAtLevel("unknown_class", 1, &full).empty());
}

TEST_CASE("whether a class casts by pact: its record first, the books' list when the record does not say", "[leveling][casting][hb-001]") {
    const ItemCatalog pact = catalogWithClass("hex_knight", "pact");
    CHECK(isPactClass("hex_knight", "", &pact));
    CHECK_FALSE(isPactClass("hex_knight", "", nullptr));   // no record at hand: the list, which does not know it
    CHECK(isPactClass("warlock", "", &pact));
    const ItemCatalog full = catalogWithClass("pack_caster", "full");
    CHECK_FALSE(isPactClass("pack_caster", "", &full));
}
