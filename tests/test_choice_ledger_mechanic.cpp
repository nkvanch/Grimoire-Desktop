// MIG-015: the ledger of choices (core/mechanics/ChoiceLedger.h) on an invented game: a quartermaster gives out requisitions, and each one is a choice of what
// to draw from the stores. What a requisition offers is the game's; the ledger only keeps them.
#include "core/mechanics/ChoiceLedger.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
namespace m = grimoire::mechanics;

namespace {

OrderedJson requisition(const std::string& id, int draw) {
    return OrderedJson{{"id", id}, {"draw", draw}, {"from", OrderedJson::array({"rope", "lamp", "tent"})}};
}

} // namespace

TEST_CASE("a waiting choice is a record with its definition, when it was given, nothing made yet, and an id from the definition and the stage",
          "[mechanics][choiceledger]") {
    OrderedJson camp = OrderedJson::object();
    m::queueChoice(camp, "requisitions", requisition("supplies", 2), 3, "", nullptr);
    REQUIRE(camp["requisitions"].size() == 1);
    const OrderedJson& record = camp["requisitions"][0];
    CHECK(record["id"] == "supplies_3");
    CHECK(record["definition"] == requisition("supplies", 2));
    CHECK(record["grantedAt"] == 3);
    CHECK(record["resolved"] == false);
    CHECK(record["selections"] == OrderedJson::array());
    CHECK_FALSE(record.contains("sourceKind"));
    CHECK_FALSE(record.contains("sourceId"));
    std::vector<std::string> keys;
    for (auto it = record.begin(); it != record.end(); ++it) keys.push_back(it.key());
    CHECK(keys == std::vector<std::string>({"id", "definition", "grantedAt", "resolved", "selections"}));
}

TEST_CASE("the id of a choice that came from something starts with where from, and the source is kept in the parts that say something",
          "[mechanics][choiceledger]") {
    OrderedJson camp = OrderedJson::object();
    const m::Origin both{"guild", "masons"};
    const m::Origin onlyKind{"guild", ""};
    const m::Origin nothing{"", ""};
    m::queueChoice(camp, "requisitions", requisition("tools", 1), 2, "masons-hall", &both);
    m::queueChoice(camp, "requisitions", requisition("tools", 1), 2, "", &onlyKind);
    m::queueChoice(camp, "requisitions", requisition("tools", 1), 2, "", &nothing);
    CHECK(camp["requisitions"][0]["id"] == "masons-hall:tools_2");
    CHECK(camp["requisitions"][0]["sourceKind"] == "guild");
    CHECK(camp["requisitions"][0]["sourceId"] == "masons");
    CHECK(camp["requisitions"][1]["sourceKind"] == "guild");
    CHECK_FALSE(camp["requisitions"][1].contains("sourceId"));
    CHECK_FALSE(camp["requisitions"][2].contains("sourceKind"));
    CHECK_FALSE(camp["requisitions"][2].contains("sourceId"));
}

TEST_CASE("the same requisition given at different stages is two choices", "[mechanics][choiceledger]") {
    OrderedJson camp = OrderedJson::object();
    m::queueChoice(camp, "requisitions", requisition("supplies", 1), 1, "", nullptr);
    m::queueChoice(camp, "requisitions", requisition("supplies", 1), 2, "", nullptr);
    REQUIRE(camp["requisitions"].size() == 2);
    CHECK(camp["requisitions"][0]["id"] != camp["requisitions"][1]["id"]);
    CHECK(m::findChoice(camp, "requisitions", "supplies_1") != nullptr);
    CHECK(m::findChoice(camp, "requisitions", "supplies_2") != nullptr);
}

TEST_CASE("a list that is not an array is replaced by one when a choice is queued", "[mechanics][choiceledger]") {
    OrderedJson camp = OrderedJson{{"requisitions", "not a list"}};
    m::queueChoice(camp, "requisitions", requisition("supplies", 1), 1, "", nullptr);
    REQUIRE(camp["requisitions"].is_array());
    CHECK(camp["requisitions"].size() == 1);
}

TEST_CASE("a choice is found by its id, only by its id, and only in its own list", "[mechanics][choiceledger]") {
    OrderedJson camp = OrderedJson::object();
    CHECK(m::findChoice(camp, "requisitions", "supplies_1") == nullptr);   // no list yet
    m::queueChoice(camp, "requisitions", requisition("supplies", 1), 1, "", nullptr);
    m::queueChoice(camp, "requisitions", requisition("tools", 1), 1, "", nullptr);
    OrderedJson* found = m::findChoice(camp, "requisitions", "tools_1");
    REQUIRE(found != nullptr);
    CHECK((*found)["definition"]["id"] == "tools");
    CHECK(m::findChoice(camp, "requisitions", "tools") == nullptr);
    CHECK(m::findChoice(camp, "elsewhere", "tools_1") == nullptr);
    const OrderedJson& view = camp;
    CHECK(m::findChoice(view, "requisitions", "supplies_1") != nullptr);   // and read-only, too
    // a record found can be changed in place
    (*found)["note"] = "seen";
    CHECK(camp["requisitions"][1]["note"] == "seen");
}

TEST_CASE("making a choice records what was picked, leaves the others alone, and says when there was no such choice", "[mechanics][choiceledger]") {
    OrderedJson camp = OrderedJson::object();
    m::queueChoice(camp, "requisitions", requisition("supplies", 2), 1, "", nullptr);
    m::queueChoice(camp, "requisitions", requisition("tools", 1), 1, "", nullptr);
    CHECK(m::markChoiceMade(camp, "requisitions", "supplies_1", OrderedJson::array({"rope", "lamp"})));
    CHECK(camp["requisitions"][0]["resolved"] == true);
    CHECK(camp["requisitions"][0]["selections"] == OrderedJson::array({"rope", "lamp"}));
    CHECK(camp["requisitions"][1]["resolved"] == false);   // the other is still waiting
    CHECK(camp["requisitions"][1]["selections"] == OrderedJson::array());
    CHECK_FALSE(m::markChoiceMade(camp, "requisitions", "nothing_9", OrderedJson::array({"x"})));
    CHECK_FALSE(m::markChoiceMade(camp, "no list", "supplies_1", OrderedJson::array()));
    // the definition it was given as is kept as it was
    CHECK(camp["requisitions"][0]["definition"] == requisition("supplies", 2));
}
