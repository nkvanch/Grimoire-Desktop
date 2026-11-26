// MIG-015: the recharge mechanic (core/mechanics/Recharge.h) on an invented game, so that it is shown to depend on nothing of D&D: a "sling" with
// "pebbles" that come back at "sunup", a little at "dusk", and by luck at "tick". The events, the details and the key of the rule are the game's.
#include "core/mechanics/Recharge.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using mechanics::Detail;
using mechanics::RechargePolicy;
using mechanics::recharge;

namespace {

OrderedJson pebbles(int current, int maximum, const std::string& rule) {
    return OrderedJson{{"id", "pebbles"}, {"current", current}, {"maximum", maximum}, {"comes_back", rule}};
}

const RechargePolicy kGame{{{"dusk", Detail::Amount}, {"tick", Detail::Roll}}, 8};   // the die of this game has eight faces

bool back(OrderedJson& pool, std::vector<std::string> happened, Rng* rng = nullptr) { return recharge(pool, happened, kGame, rng, "comes_back"); }

} // namespace

TEST_CASE("a pool refills when the event its rule names happens, and not for another", "[mechanics][recharge]") {
    OrderedJson pool = pebbles(1, 5, "sunup");
    CHECK_FALSE(back(pool, {"dusk"}));
    CHECK(pool["current"] == 1);
    CHECK(back(pool, {"sunup"}));
    CHECK(pool["current"] == 5);
    CHECK_FALSE(back(pool, {"sunup"}));   // already full: nothing came back
}

TEST_CASE("when several events have happened a pool comes back for any of them", "[mechanics][recharge]") {
    // the caller says what happened: a night passing is a dusk and a sunup, and a rule for either is met
    OrderedJson forDusk = pebbles(0, 3, "dusk");
    OrderedJson forSunup = pebbles(0, 3, "sunup");
    OrderedJson forTick = pebbles(0, 3, "sunup:2");   // (a detail on an event that takes none: not met)
    CHECK(back(forDusk, {"sunup", "dusk"}));
    CHECK(forDusk["current"] == 3);
    CHECK(back(forSunup, {"sunup", "dusk"}));
    CHECK(forSunup["current"] == 3);
    CHECK_FALSE(back(forTick, {"sunup", "dusk"}));
    OrderedJson other = pebbles(0, 3, "dusk");
    CHECK_FALSE(back(other, {"sunup"}));   // and for neither of the events that happened, it stays as it was
}

TEST_CASE("a pool with no rule, an empty rule, or one the game does not know never comes back", "[mechanics][recharge]") {
    OrderedJson none = OrderedJson{{"current", 0}, {"maximum", 4}};
    OrderedJson empty = pebbles(0, 4, "");
    OrderedJson strange = pebbles(0, 4, "never");
    for (OrderedJson* p : {&none, &empty, &strange}) {
        CHECK_FALSE(back(*p, {"sunup", "dusk", "tick"}));
        CHECK((*p)["current"] == 0);
    }
}

TEST_CASE("an amount rule gives back that much, never past the maximum, and a bad one gives nothing", "[mechanics][recharge]") {
    Rng rng(7);
    OrderedJson pool = pebbles(0, 3, "dusk:1d1");   // one die of one face: one is always one
    CHECK(back(pool, {"dusk"}, &rng));
    CHECK(pool["current"] == 1);

    OrderedJson nearlyFull = pebbles(2, 3, "dusk: 5d1");   // a leading space is allowed; five would be too many
    CHECK(back(nearlyFull, {"dusk"}, &rng));
    CHECK(nearlyFull["current"] == 3);

    OrderedJson bad = pebbles(1, 3, "dusk:lots");   // and a number that is not dice, which the amount of a rule is, gives nothing too
    OrderedJson number = pebbles(1, 3, "dusk:2");
    CHECK_FALSE(back(number, {"dusk"}, &rng));
    CHECK(number["current"] == 1);
    CHECK_FALSE(back(bad, {"dusk"}, &rng));
    CHECK(bad["current"] == 1);

    OrderedJson dice = pebbles(0, 100, "dusk:2d4");
    CHECK(back(dice, {"dusk"}, &rng));
    CHECK(dice["current"].get<int>() >= 2);   // two dice of four faces
    CHECK(dice["current"].get<int>() <= 8);
}

TEST_CASE("an amount rule with no source of luck gives nothing", "[mechanics][recharge]") {
    OrderedJson pool = pebbles(0, 3, "dusk:2d4");
    CHECK_FALSE(back(pool, {"dusk"}, nullptr));
    CHECK(pool["current"] == 0);
}

TEST_CASE("an event that has an amount takes the amount, not a plain refill, from a rule that gives none", "[mechanics][recharge]") {
    OrderedJson plain = pebbles(0, 3, "dusk");   // no detail: the event simply refills
    CHECK(back(plain, {"dusk"}));
    CHECK(plain["current"] == 3);
}

TEST_CASE("a roll rule refills the pool on a roll of its number or more, on the die of the game", "[mechanics][recharge]") {
    // what the die gives is what a copy of the generator gives: the rule reads the same die the game's own rolls do
    for (unsigned seed = 1; seed <= 40; ++seed) {
        Rng rng(seed), copy(seed);
        const int rolled = std::uniform_int_distribution<int>(1, 8)(copy);
        OrderedJson pool = pebbles(0, 4, "tick:6-8");
        const bool refilled = back(pool, {"tick"}, &rng);
        CHECK(refilled == (rolled >= 6));
        CHECK(pool["current"] == (rolled >= 6 ? 4 : 0));
    }
}

TEST_CASE("a roll rule is clamped to the faces of the die, and read from the low end of a range or from a lone number", "[mechanics][recharge]") {
    for (const char* rule : {"tick:1", "tick:0", "tick:-3"}) {   // too low is as low as there is: any roll refills
        Rng rng(3);
        OrderedJson pool = pebbles(0, 4, rule);
        const bool wasMalformed = std::string(rule) == "tick:-3";   // "-3" is a range with nothing before the dash: not a number
        CHECK(back(pool, {"tick"}, &rng) == !wasMalformed);
    }
    int topFaces = 0;
    for (unsigned seed = 1; seed <= 60; ++seed) {   // too high is the highest face: it refills on exactly that roll
        Rng rng(seed), copy(seed);
        const int rolled = std::uniform_int_distribution<int>(1, 8)(copy);
        OrderedJson high = pebbles(0, 4, "tick:99");
        CHECK(back(high, {"tick"}, &rng) == (rolled == 8));
        topFaces += rolled == 8 ? 1 : 0;
    }
    CHECK(topFaces > 0);   // the seeds did reach the top face
}

TEST_CASE("a roll rule does not roll for a full pool, for a rule it cannot read, or without a source of luck", "[mechanics][recharge]") {
    Rng rng(11), untouched(11);
    OrderedJson full = pebbles(4, 4, "tick:1");
    CHECK_FALSE(back(full, {"tick"}, &rng));
    OrderedJson unreadable = pebbles(0, 4, "tick:soon");
    CHECK_FALSE(back(unreadable, {"tick"}, &rng));
    CHECK(rng() == untouched());   // nothing was rolled for either: the generator is where it was

    OrderedJson noLuck = pebbles(0, 4, "tick:1");
    CHECK_FALSE(back(noLuck, {"tick"}, nullptr));
    CHECK(noLuck["current"] == 0);
}

TEST_CASE("an event that is rolled for does nothing from a rule that does not say what to roll", "[mechanics][recharge]") {
    Rng rng(5);
    OrderedJson pool = pebbles(0, 4, "tick");
    CHECK_FALSE(back(pool, {"tick"}, &rng));
    CHECK(pool["current"] == 0);
}

TEST_CASE("a detail on an event that takes none does nothing", "[mechanics][recharge]") {
    Rng rng(5);
    OrderedJson pool = pebbles(0, 4, "sunup:3");
    CHECK_FALSE(back(pool, {"sunup"}, &rng));
    CHECK(pool["current"] == 0);
}
