// MIG-015: the timed-effects mechanic (core/mechanics/Timed.h) on an invented game: a camp under wards that last a number of watches, or until the dawn, and that
// give the camp gifts while they hold. The lists, the units and the kind of source are the game's.
#include "core/mechanics/Timed.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
namespace m = grimoire::mechanics;

namespace {

const m::TimedLayout kLayout{{"/camp/wards", "/mirror"}, "gifts", "ward"};

OrderedJson ward(const std::string& id, const std::string& unit, int remaining) {
    return OrderedJson{{"id", id}, {"from", "the hermit"}, {"duration", OrderedJson{{"unit", unit}, {"remaining", remaining}}}};
}
OrderedJson endless(const std::string& id) { return OrderedJson{{"id", id}, {"from", "the hermit"}, {"duration", nullptr}}; }
OrderedJson gift(const std::string& id) { return OrderedJson{{"id", id}, {"name", id}}; }

bool hasGift(const OrderedJson& entity, const std::string& id) {
    for (const auto& g : entity["gifts"]) {
        if (g.value("id", std::string()) == id) return true;
    }
    return false;
}

std::vector<std::string> idsIn(const OrderedJson& entity, const char* pointer) {
    std::vector<std::string> out;
    for (const auto& r : entity.at(OrderedJson::json_pointer(pointer))) out.push_back(r.value("id", std::string()));
    return out;
}

}   // namespace

TEST_CASE("a ward begins in every list, and its gifts come with a mark of where they came from", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    REQUIRE(m::begin(camp, kLayout, ward("fog", "watches", 3), OrderedJson::array({gift("hush"), gift("chill")})));
    CHECK(idsIn(camp, "/camp/wards") == std::vector<std::string>({"fog"}));   // the lists were not there: they are made
    CHECK(idsIn(camp, "/mirror") == std::vector<std::string>({"fog"}));
    REQUIRE(camp["gifts"].size() == 2);
    CHECK(camp["gifts"][0]["source"] == OrderedJson({{"kind", "ward"}, {"refId", "fog"}}));
    CHECK(camp["gifts"][0]["isActive"] == true);
    CHECK(camp["gifts"][1]["name"] == "chill");
}

TEST_CASE("a ward that is already running is not begun again, and nothing changes", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    REQUIRE(m::begin(camp, kLayout, ward("fog", "watches", 3), OrderedJson::array({gift("hush")})));
    const OrderedJson before = camp;
    CHECK_FALSE(m::begin(camp, kLayout, ward("fog", "watches", 9), OrderedJson::array({gift("more")})));
    CHECK(camp == before);
}

TEST_CASE("a ward with no end begins, and is never counted down", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    REQUIRE(m::begin(camp, kLayout, endless("oath"), OrderedJson::array()));
    for (int i = 0; i < 5; ++i) CHECK(m::countDown(camp, kLayout, "watches").empty());
    CHECK(idsIn(camp, "/camp/wards") == std::vector<std::string>({"oath"}));
}

TEST_CASE("ending a ward takes it out of every list with the gifts it gave, and no one else's", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    m::begin(camp, kLayout, ward("fog", "watches", 3), OrderedJson::array({gift("hush")}));
    m::begin(camp, kLayout, ward("glow", "watches", 3), OrderedJson::array({gift("light")}));
    // a gift of another kind that happens to name the same thing stays: it is not from a ward
    camp["gifts"].push_back(OrderedJson{{"id", "luck"}, {"source", OrderedJson{{"kind", "charm"}, {"refId", "fog"}}}});
    m::end(camp, kLayout, "fog");
    CHECK(idsIn(camp, "/camp/wards") == std::vector<std::string>({"glow"}));
    CHECK(idsIn(camp, "/mirror") == std::vector<std::string>({"glow"}));
    CHECK_FALSE(hasGift(camp, "hush"));
    CHECK(hasGift(camp, "light"));
    CHECK(hasGift(camp, "luck"));
}

TEST_CASE("ending what is not running changes nothing that matters", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    m::begin(camp, kLayout, ward("fog", "watches", 3), OrderedJson::array({gift("hush")}));
    const OrderedJson before = camp;
    m::end(camp, kLayout, "nothing");
    CHECK(camp == before);
}

TEST_CASE("counting down takes one off the units it is asked for, and ends what reaches nothing, gifts and all", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    m::begin(camp, kLayout, ward("fog", "watches", 1), OrderedJson::array({gift("hush")}));
    m::begin(camp, kLayout, ward("glow", "watches", 3), OrderedJson::array({gift("light")}));
    m::begin(camp, kLayout, ward("frost", "until dawn", 1), OrderedJson::array({gift("chill")}));
    m::begin(camp, kLayout, endless("oath"), OrderedJson::array());

    const auto ended = m::countDown(camp, kLayout, "watches");
    CHECK(ended == std::vector<std::string>({"fog"}));
    CHECK(idsIn(camp, "/camp/wards") == std::vector<std::string>({"glow", "frost", "oath"}));
    CHECK(idsIn(camp, "/mirror") == std::vector<std::string>({"glow", "frost", "oath"}));
    CHECK(camp["camp"]["wards"][0]["duration"]["remaining"] == 2);   // counted
    CHECK(camp["camp"]["wards"][1]["duration"]["remaining"] == 1);   // another unit: left as it was
    CHECK_FALSE(hasGift(camp, "hush"));
    CHECK(hasGift(camp, "light"));
    CHECK(hasGift(camp, "chill"));
    // the second list was counted too
    CHECK(camp["mirror"][0]["duration"]["remaining"] == 2);
}

TEST_CASE("a ward counted down to nothing over several watches ends exactly then", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    m::begin(camp, kLayout, ward("glow", "watches", 3), OrderedJson::array({gift("light")}));
    CHECK(m::countDown(camp, kLayout, "watches").empty());
    CHECK(m::countDown(camp, kLayout, "watches").empty());
    CHECK(hasGift(camp, "light"));
    CHECK(m::countDown(camp, kLayout, "watches") == std::vector<std::string>({"glow"}));
    CHECK_FALSE(hasGift(camp, "light"));
    CHECK(idsIn(camp, "/camp/wards").empty());
    CHECK(m::countDown(camp, kLayout, "watches").empty());   // and nothing is left to end
}

TEST_CASE("a count that is missing, or is not a number, counts as nothing and ends at once", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    OrderedJson broken = OrderedJson{{"id", "odd"}, {"duration", OrderedJson{{"unit", "watches"}}}};
    OrderedJson words = OrderedJson{{"id", "words"}, {"duration", OrderedJson{{"unit", "watches"}, {"remaining", "soon"}}}};
    m::begin(camp, kLayout, broken, OrderedJson::array());
    m::begin(camp, kLayout, words, OrderedJson::array());
    CHECK(m::countDown(camp, kLayout, "watches") == std::vector<std::string>({"odd", "words"}));
}

TEST_CASE("what is running in a unit is listed in the order it runs, and none for a game with no list yet", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson::object();
    CHECK(m::running(camp, kLayout, "until dawn").empty());
    m::begin(camp, kLayout, ward("fog", "watches", 3), OrderedJson::array());
    m::begin(camp, kLayout, ward("frost", "until dawn", 1), OrderedJson::array());
    m::begin(camp, kLayout, ward("mist", "until dawn", 2), OrderedJson::array());
    m::begin(camp, kLayout, endless("oath"), OrderedJson::array());
    CHECK(m::running(camp, kLayout, "until dawn") == std::vector<std::string>({"frost", "mist"}));
    CHECK(m::running(camp, kLayout, "watches") == std::vector<std::string>({"fog"}));
    CHECK(m::running(camp, kLayout, "years").empty());
}

TEST_CASE("when the lists disagree the first one says what ended", "[mechanics][timed]") {
    OrderedJson camp = OrderedJson{{"camp", OrderedJson{{"wards", OrderedJson::array({ward("fog", "watches", 1)})}}},
                                   {"mirror", OrderedJson::array({ward("fog", "watches", 1), ward("stray", "watches", 1)})}};
    CHECK(m::countDown(camp, kLayout, "watches") == std::vector<std::string>({"fog"}));   // "stray" is not running as far as the first list says
    CHECK(idsIn(camp, "/mirror").empty());   // but it is counted down and gone from the list it was in
}
