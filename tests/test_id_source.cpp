// Ids come from a source the caller owns, never from state a rule keeps between calls (rule A-19, backlog 3/06): the app passes a random
// source, a test a counting one, and the same steps then make the same ids.
#include "core/state/IdSource.h"
#include "core/homebrew/PackageImport.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "tests/TestSupport.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

using namespace grimoire;

TEST_CASE("counting ids count from one, each source on its own", "[ids]") {
    CountingIds a, b;
    CHECK(a.next() == "1");
    CHECK(a.next() == "2");
    CHECK(b.next() == "1");
}

TEST_CASE("random ids are never empty and do not repeat in a burst", "[ids]") {
    RandomIds ids;
    std::set<std::string> seen;
    for (int i = 0; i < 1000; ++i) {
        const std::string id = ids.next();
        CHECK_FALSE(id.empty());
        CHECK(seen.insert(id).second);
    }
}

TEST_CASE("adding gear takes its instance ids from the source it is given", "[ids][sheet]") {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    CountingIds ids;
    REQUIRE(addItem(doc, ids, "dagger", &testsupport::srdItems()).changed);
    REQUIRE(addItem(doc, ids, "dagger", &testsupport::srdItems()).changed);
    const OrderedJson& carried = doc.entity()["inventory"]["carried"];
    REQUIRE(carried.size() >= 2);
    CHECK(carried[carried.size() - 2]["id"] == "item:1");
    CHECK(carried[carried.size() - 1]["id"] == "item:2");
}

TEST_CASE("a starting-equipment choice names its items from the source it is given", "[ids][choices]") {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    const size_t before = doc.entity()["inventory"]["carried"].size();
    CountingIds ids;
    REQUIRE(resolveChoice(doc, ids, "fighter:fighter_equip_c_1", {"handaxes"}, testsupport::srdItems()).done);
    const OrderedJson& carried = doc.entity()["inventory"]["carried"];
    REQUIRE(carried.size() > before);
    for (size_t i = before; i < carried.size(); ++i) CHECK(carried[i]["id"] == "item:" + std::to_string(i - before + 1));
}

TEST_CASE("the same character made twice, each time with a fresh counting source, is the same document", "[ids][creation]") {
    CharacterSpec spec;
    spec.id = "made";
    spec.name = "Made";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "rogue";   // the books' fighter takes its gear by choices; the rogue's record grants starting items
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 8}, {"dex", 15}, {"con", 14}, {"int", 12}, {"wis", 13}, {"cha", 10}};
    spec.level = 3;
    CountingIds first, second;
    const CreationResult a = createCharacter(spec, first, testsupport::srdItems(), LevelRules{});
    const CreationResult b = createCharacter(spec, second, testsupport::srdItems(), LevelRules{});
    REQUIRE(a.character);
    REQUIRE(b.character);
    CHECK(a.character->entity() == b.character->entity());
    // the class's starting gear is there, named by the source
    bool named = false;
    for (const auto& item : a.character->entity()["inventory"]["carried"]) named = named || item["id"] == "item:1";
    CHECK(named);
}

TEST_CASE("two copies of the same record get different ids, even from one burst", "[ids][import]") {
    RandomIds ids;
    const std::string a = copyIdFrom("goblin", ids);
    const std::string b = copyIdFrom("goblin", ids);
    CHECK(a != b);
    CHECK(a.rfind("goblin_copy_", 0) == 0);
    CHECK(a.find(':') == std::string::npos);   // a package keys records "type:id": a copy id has no ':' of its own
    CountingIds counted;
    CHECK(copyIdFrom("goblin", counted) == "goblin_copy_1");
}

TEST_CASE("a subclass that grants a starting item gives it, named from the source it is given", "[ids][choices]") {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew(
        "subclass",
        OrderedJson{{"id", "blade_heir"},
                    {"name", "Blade Heir"},
                    {"classId", "fighter"},
                    {"entries", OrderedJson::array({OrderedJson{
                                    {"level", 3}, {"grants", OrderedJson::array({OrderedJson{{"kind", "starting_item"}, {"value", "dagger"}}})}}})}});
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    CountingIds ids;
    REQUIRE(applySubclass(doc, ids, "fighter:martial_archetype_choice_3", "blade_heir", "", catalog).done);
    bool given = false;
    for (const auto& item : doc.entity()["inventory"]["carried"]) given = given || (item["itemId"] == "dagger" && item["id"] == "item:1");
    CHECK(given);
}
