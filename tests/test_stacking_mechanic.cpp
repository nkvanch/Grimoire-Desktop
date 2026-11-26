// MIG-015: the stacking mechanic (core/mechanics/Stacking.h) on an invented game: how much a pack-mule can carry, which straps and charms and a blessing change.
// Nothing here is a D&D value; the operations are the four the mechanic knows, and the rest is the game's.
#include "core/mechanics/Stacking.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire::mechanics;

namespace {

using Mods = std::vector<Modifier>;

Modifier mod(const std::string& op, double value, const std::string& source = "", int at = 0, bool floor = false) {
    return Modifier{op, value, source, at, floor};
}
Modifier valueless(const std::string& op) { return Modifier{op, std::nullopt, "", 0, false}; }

}   // namespace

// ── combine ────────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("nothing to combine is nothing", "[mechanics][stacking]") { CHECK(combine({}) == 0); }

TEST_CASE("add modifiers are summed", "[mechanics][stacking]") { CHECK(combine({mod("add", 2), mod("add", 3), mod("add", -1)}) == 4); }

TEST_CASE("of several set modifiers the highest is the value, and the adds go on top", "[mechanics][stacking]") {
    CHECK(combine({mod("set", 5), mod("set", 9), mod("set", 7)}) == 9);
    CHECK(combine({mod("set", 5), mod("set", 9), mod("add", 2)}) == 11);
    CHECK(combine({mod("set", -4), mod("set", -9)}) == -4);   // the highest, also when all are below nothing
}

TEST_CASE("multiply works on everything set and added, and several multiply together", "[mechanics][stacking]") {
    CHECK(combine({mod("set", 4), mod("add", 2), mod("multiply", 2)}) == 12);   // (4 + 2) * 2, not 4 * 2 + 2
    CHECK(combine({mod("add", 3), mod("multiply", 2), mod("multiply", 3)}) == 18);
}

TEST_CASE("a modifier without a value, or with an operation the mechanic does not know, does nothing", "[mechanics][stacking]") {
    CHECK(combine({valueless("add"), valueless("set"), valueless("multiply"), mod("fiddle", 99), mod("add", 1)}) == 1);
}

// ── scale ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("scale factors multiply, and with none the factor is one", "[mechanics][stacking]") {
    CHECK(scaleFactor({}) == 1);
    CHECK(scaleFactor({mod("add", 5)}) == 1);
    CHECK(scaleFactor({mod("scale", 2), mod("scale", 0.5), mod("scale", 3)}) == 3);
    CHECK(scaleFactor({valueless("scale")}) == 1);
}

TEST_CASE("a scaled value is rounded down, and a factor of one leaves it exactly as it was", "[mechanics][stacking]") {
    CHECK(scaled(7, 0.5) == 3);
    CHECK(scaled(7, 2) == 14);
    CHECK(scaled(-7, 0.5) == -4);   // down is down
    CHECK(scaled(2.5, 1) == 2.5);
}

// ── a whole stat ───────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a stat with no modifiers is its base", "[mechanics][stacking]") { CHECK(stat(10, {}) == 10); }

TEST_CASE("adds go on the base, and a set replaces it, even by a lower value", "[mechanics][stacking]") {
    CHECK(stat(10, {mod("add", 2), mod("add", 1)}) == 13);
    CHECK(stat(10, {mod("set", 14)}) == 14);
    CHECK(stat(10, {mod("set", 6)}) == 6);
    CHECK(stat(10, {mod("set", 14), mod("add", 2)}) == 16);
}

// A game may say that a "set" is the final value (an ability score a belt sets to 21 is 21, whatever else is added to it): the game passes that as a policy.
TEST_CASE("when a set is final, it is the stat, and what is added or multiplied beside it is not", "[mechanics][stacking]") {
    CHECK(stat(10, {mod("set", 14), mod("add", 2)}, true) == 14);   // the same modifiers give 16 when a set is not final
    CHECK(stat(10, {mod("set", 14), mod("add", 2)}) == 16);
    CHECK(stat(10, {mod("set", 14), mod("add", 2), mod("multiply", 2)}, true) == 14);
    CHECK(stat(10, {mod("set", 9), mod("set", 14), mod("add", 5)}, true) == 14);   // of several sets, the highest
    CHECK(stat(10, {mod("set", 6)}, true) == 6);   // a set still replaces the base, even by a lower value
}

TEST_CASE("a final set is still scaled and still raised by a floor, since those are about the finished stat", "[mechanics][stacking]") {
    CHECK(stat(10, {mod("set", 14), mod("add", 2), mod("scale", 2)}, true) == 28);
    CHECK(stat(10, {mod("set", 14), mod("set", 19, "", 0, true)}, true) == 19);
    CHECK(stat(10, {mod("set", 20), mod("set", 19, "", 0, true)}, true) == 20);
}

TEST_CASE("when a set is final but nothing sets the stat, it is made up as it always was", "[mechanics][stacking]") {
    CHECK(stat(10, {mod("add", 2), mod("add", 1)}, true) == 13);
    CHECK(stat(10, {mod("add", 2), mod("multiply", 2)}, true) == stat(10, {mod("add", 2), mod("multiply", 2)}));
    CHECK(stat(10, {}, true) == 10);
}

TEST_CASE("a set that says nothing still sets the stat to nothing, final or not", "[mechanics][stacking]") {
    CHECK(stat(10, {valueless("set"), mod("add", 4)}, true) == 0);
}

TEST_CASE("a stat is scaled after it is made up, and rounded down", "[mechanics][stacking]") {
    CHECK(stat(10, {mod("add", 1), mod("scale", 0.5)}) == 5);   // 11 * 0.5 = 5.5, down
    CHECK(stat(10, {mod("scale", 2)}) == 20);
}

TEST_CASE("a floor raises a stat that is below it, and never lowers one above it", "[mechanics][stacking]") {
    CHECK(stat(8, {mod("set", 19, "", 0, true)}) == 19);
    CHECK(stat(21, {mod("set", 19, "", 0, true)}) == 21);
    CHECK(stat(8, {mod("add", 4), mod("set", 19, "", 0, true)}) == 19);   // after the adds
    CHECK(stat(8, {mod("add", 20), mod("set", 19, "", 0, true)}) == 28);
    CHECK(stat(8, {mod("set", 19, "", 0, true), mod("set", 23, "", 0, true)}) == 23);   // the highest floor
}

TEST_CASE("a floor is not a set: it does not make the other modifiers replace the base", "[mechanics][stacking]") {
    CHECK(stat(10, {mod("add", 2), mod("set", 5, "", 0, true)}) == 12);   // 10 + 2 = 12, which the floor of 5 leaves alone
}

TEST_CASE("a floor with no value is not a floor, but a set that says nothing still sets the stat to nothing, as the engine has always had it",
          "[mechanics][stacking]") {
    Modifier noValue = valueless("set");
    noValue.atLeast = true;
    CHECK(stat(10, {noValue}) == 0);   // not a floor (it has no value to raise to), so it is a set, and a set of nothing is nothing
    CHECK(stat(10, {noValue, mod("add", 4)}) == 4);
}

// ── the highest, and one per source ────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("the highest is the highest, nothing for none, and below nothing it is still the highest", "[mechanics][stacking]") {
    CHECK(highest({}) == 0);
    CHECK(highest({mod("set", 5), mod("add", 9), mod("set", 7)}) == 9);   // whatever the operation: it is the value that counts
    CHECK(highest({mod("add", -3), mod("add", -1)}) == -1);
    CHECK(highest({valueless("add"), mod("add", -2)}) == 0);   // one without a value counts as nothing
}

TEST_CASE("one modifier per source: the best of each, and the sources add up", "[mechanics][stacking]") {
    CHECK(bestPerSource({}) == 0);
    CHECK(bestPerSource({mod("add", 2, "ring"), mod("add", 3, "ring"), mod("add", 1, "ring")}) == 3);   // the same ring three times is the best of it
    CHECK(bestPerSource({mod("add", 2, "ring"), mod("add", 3, "charm")}) == 5);   // two sources both count
    CHECK(bestPerSource({mod("set", 4, "ring"), mod("add", 2, "ring")}) == 4);
}

TEST_CASE("of equal modifiers from one source the later one is the one", "[mechanics][stacking]") {
    // for operations that rank at nothing the value of the winner still counts, so which wins shows
    CHECK(bestPerSource({mod("multiply", 2, "ring", 1), mod("multiply", 5, "ring", 2)}) == 5);
    CHECK(bestPerSource({mod("multiply", 2, "ring", 2), mod("multiply", 5, "ring", 1)}) == 2);
}

TEST_CASE("an add beats a multiply from the same source, whatever the value of the multiply", "[mechanics][stacking]") {
    CHECK(bestPerSource({mod("multiply", 10, "ring", 5), mod("add", 1, "ring", 1)}) == 1);
}

// ── two kinds that cancel ──────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("one kind leans one way, both lean neither, however many there are of each", "[mechanics][stacking]") {
    CHECK(leaning({}, "boost", "hinder") == 0);
    CHECK(leaning({mod("boost", 0)}, "boost", "hinder") == 1);
    CHECK(leaning({mod("hinder", 0)}, "boost", "hinder") == -1);
    CHECK(leaning({mod("boost", 0), mod("boost", 0), mod("hinder", 0)}, "boost", "hinder") == 0);
    CHECK(leaning({mod("boost", 0), mod("boost", 0), mod("boost", 0)}, "boost", "hinder") == 1);
    CHECK(leaning({mod("add", 3)}, "boost", "hinder") == 0);   // other operations do not lean
}
