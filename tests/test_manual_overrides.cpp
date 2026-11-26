// MIG-015b: a manual override is a reusable mechanic (layer 2): a labeled, cancelable correction layered over a calculated value, at most one
// active per stat per layer. These cases run it on an invented game (a starship's morale and shields, with a captain's and an admiral's layer).
#include "core/mechanics/ManualOverrides.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using namespace grimoire::mechanics;

namespace {

int counter = 0;
const MakeId nextId = [] { return "ov" + std::to_string(++counter); };

OverrideSpec spec(const std::string& stat, const std::string& op, double value, const std::string& label) {
    OverrideSpec s;
    s.stat = stat;
    s.operation = op;
    s.value = value;
    s.label = label;
    return s;
}

OrderedJson ship() { return OrderedJson{{"id", "ship-1"}, {"name", "Resolute"}}; }

} // namespace

TEST_CASE("an override is kept as an active, labeled record on the layer it was made in", "[mechanics][overrides][mig015]") {
    OrderedJson entity = ship();
    applyOverride(entity, "captainOrders", spec("morale", "set", 9, "Rally"), nextId);

    const auto active = activeOverrides(entity, "captainOrders");
    REQUIRE(active.size() == 1);
    CHECK(active[0]["stat"] == "morale");
    CHECK(active[0]["operation"] == "set");
    CHECK(active[0]["value"] == 9);
    CHECK(active[0]["label"] == "Rally");
    CHECK(active[0]["active"] == true);
    CHECK(active[0]["entityId"] == "ship-1");
    CHECK(active[0]["cancelledAt"].is_null());
    CHECK(active[0]["id"].is_string());
    CHECK(activeOverrides(entity, "admiralOrders").empty());   // another layer is untouched
}

TEST_CASE("a second override on the same stat replaces the first; another stat does not", "[mechanics][overrides][mig015]") {
    OrderedJson entity = ship();
    applyOverride(entity, "captainOrders", spec("morale", "set", 9, "Rally"), nextId);
    applyOverride(entity, "captainOrders", spec("shields", "add", 2, "Reroute power"), nextId);
    applyOverride(entity, "captainOrders", spec("morale", "add", -1, "Bad news"), nextId);

    const auto active = activeOverrides(entity, "captainOrders");
    REQUIRE(active.size() == 2);
    CHECK(active[0]["label"] == "Bad news");   // newest first
    CHECK(active[1]["label"] == "Reroute power");
    // the replaced one is kept as history, no longer active, with the time it was set aside
    int history = 0;
    for (const auto& record : entity["captainOrders"]) {
        if (record["label"] == "Rally") {
            ++history;
            CHECK(record["active"] == false);
            CHECK(record["cancelledAt"].is_number());
        }
    }
    CHECK(history == 1);
}

TEST_CASE("cancelling an override ends it once, and an unknown or already ended one reports so", "[mechanics][overrides][mig015]") {
    OrderedJson entity = ship();
    applyOverride(entity, "captainOrders", spec("morale", "set", 9, "Rally"), nextId);
    const std::string id = activeOverrides(entity, "captainOrders")[0]["id"];

    CHECK_FALSE(cancelOverride(entity, "captainOrders", "no-such-id"));
    CHECK_FALSE(cancelOverride(entity, "admiralOrders", id));   // the wrong layer
    CHECK(cancelOverride(entity, "captainOrders", id));
    CHECK(activeOverrides(entity, "captainOrders").empty());
    CHECK_FALSE(cancelOverride(entity, "captainOrders", id));   // already ended
}

TEST_CASE("an entity with no overrides, or a damaged layer, has none active", "[mechanics][overrides][mig015]") {
    OrderedJson entity = ship();
    CHECK(activeOverrides(entity, "captainOrders").empty());
    CHECK_FALSE(cancelOverride(entity, "captainOrders", "x"));
    entity["captainOrders"] = "not a list";
    CHECK(activeOverrides(entity, "captainOrders").empty());
    applyOverride(entity, "captainOrders", spec("morale", "set", 1, "Repair"), nextId);   // a damaged layer is replaced by a list
    CHECK(activeOverrides(entity, "captainOrders").size() == 1);
}
