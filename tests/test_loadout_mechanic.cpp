// MIG-015: the loadout mechanic (core/mechanics/Loadout.h) on an invented game: a camp where lanterns are lit and songs are sung, and a named "night
// watch" is what was lit and sung that night. The lists, the keys of the groups and the ids are the game's.
#include "core/mechanics/Loadout.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
namespace m = grimoire::mechanics;

namespace {

OrderedJson camp() { return OrderedJson{{"id", "camp"}}; }

} // namespace

TEST_CASE("a snapshot is kept as a record with the id, the name, each group under its own key, and when", "[mechanics][loadout]") {
    OrderedJson entity = camp();
    m::captureLoadout(entity, "watches", "w1", "Night watch", 1234, {{"litLanterns", {"north", "gate"}}, {"songsSung", {"lullaby"}}});
    REQUIRE(entity["watches"].size() == 1);
    const OrderedJson& record = entity["watches"][0];
    CHECK(record["id"] == "w1");
    CHECK(record["name"] == "Night watch");
    CHECK(record["litLanterns"] == OrderedJson::array({"north", "gate"}));
    CHECK(record["songsSung"] == OrderedJson::array({"lullaby"}));
    CHECK(record["createdAt"] == 1234);
    // the record's members come in the order they were given: id, name, the groups in the order given, then when
    std::vector<std::string> keys;
    for (auto it = record.begin(); it != record.end(); ++it) keys.push_back(it.key());
    CHECK(keys == std::vector<std::string>({"id", "name", "litLanterns", "songsSung", "createdAt"}));
}

TEST_CASE("a second snapshot is kept beside the first, and one of nothing is a record with empty groups", "[mechanics][loadout]") {
    OrderedJson entity = camp();
    m::captureLoadout(entity, "watches", "w1", "A", 1, {{"litLanterns", {"north"}}});
    m::captureLoadout(entity, "watches", "w2", "B", 2, {{"litLanterns", {}}});
    REQUIRE(entity["watches"].size() == 2);
    CHECK(entity["watches"][1]["litLanterns"].empty());
}

TEST_CASE("a record is found by its id, and only by its id", "[mechanics][loadout]") {
    OrderedJson entity = camp();
    CHECK(m::findLoadout(entity, "watches", "w1") == nullptr);   // there is no list yet
    m::captureLoadout(entity, "watches", "w1", "A", 1, {{"litLanterns", {"north"}}});
    m::captureLoadout(entity, "watches", "w2", "B", 2, {{"litLanterns", {"gate"}}});
    const OrderedJson* found = m::findLoadout(entity, "watches", "w2");
    REQUIRE(found != nullptr);
    CHECK((*found)["name"] == "B");
    CHECK(m::findLoadout(entity, "watches", "B") == nullptr);   // not by its name
    CHECK(m::findLoadout(entity, "other", "w1") == nullptr);    // and not in another list
}

TEST_CASE("the members of a group come back in order, strings only, and none for a group the record does not have", "[mechanics][loadout]") {
    const OrderedJson record = OrderedJson::parse(R"({"id":"w","litLanterns":["b","a",7,null,"c"],"songsSung":"not a list"})");
    CHECK(m::membersOf(record, "litLanterns") == std::vector<std::string>({"b", "a", "c"}));
    CHECK(m::membersOf(record, "songsSung").empty());
    CHECK(m::membersOf(record, "nothingHere").empty());
}

TEST_CASE("a record is deleted by its id and the others stay, and a missing one is not an error", "[mechanics][loadout]") {
    OrderedJson entity = camp();
    m::captureLoadout(entity, "watches", "w1", "A", 1, {});
    m::captureLoadout(entity, "watches", "w2", "B", 2, {});
    m::captureLoadout(entity, "watches", "w3", "C", 3, {});
    CHECK(m::deleteLoadout(entity, "watches", "w2"));
    REQUIRE(entity["watches"].size() == 2);
    CHECK(entity["watches"][0]["id"] == "w1");
    CHECK(entity["watches"][1]["id"] == "w3");
    CHECK_FALSE(m::deleteLoadout(entity, "watches", "w2"));
    CHECK_FALSE(m::deleteLoadout(entity, "no list", "w1"));
}

TEST_CASE("what to switch is what is on and not wanted, and what is wanted and not on", "[mechanics][loadout]") {
    const m::Switches s = m::switchesFor({"north", "gate", "well"}, {"gate", "attic", "barn"});
    CHECK(s.off == std::vector<std::string>({"north", "well"}));   // in the order they are on
    CHECK(s.on == std::vector<std::string>({"attic", "barn"}));    // sorted
}

TEST_CASE("when what is on is what is wanted there is nothing to switch, and from nothing everything is switched on", "[mechanics][loadout]") {
    const m::Switches same = m::switchesFor({"north", "gate"}, {"gate", "north"});
    CHECK(same.off.empty());
    CHECK(same.on.empty());
    const m::Switches fromNothing = m::switchesFor({}, {"b", "a"});
    CHECK(fromNothing.off.empty());
    CHECK(fromNothing.on == std::vector<std::string>({"a", "b"}));
    const m::Switches toNothing = m::switchesFor({"b", "a"}, {});
    CHECK(toNothing.off == std::vector<std::string>({"b", "a"}));
    CHECK(toNothing.on.empty());
}
