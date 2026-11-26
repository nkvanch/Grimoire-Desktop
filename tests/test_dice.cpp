#include "core/dice/Dice.h"

#include <catch2/catch_test_macros.hpp>
#include <stdexcept>

using namespace grimoire;

TEST_CASE("parseDice parses NdM, NdM+K and NdM-K forms", "[dice]") {
    auto simple = parseDice("1d10");
    CHECK(simple.count == 1);
    CHECK(simple.sides == 10);
    CHECK(simple.flatBonus == 0);

    auto withBonus = parseDice("2d6+3");
    CHECK(withBonus.count == 2);
    CHECK(withBonus.sides == 6);
    CHECK(withBonus.flatBonus == 3);

    auto withPenalty = parseDice("1d4-1");
    CHECK(withPenalty.flatBonus == -1);
}

TEST_CASE("parseDice rejects malformed expressions", "[dice]") {
    CHECK_THROWS_AS(parseDice("d6"), std::invalid_argument);
    CHECK_THROWS_AS(parseDice("2x6"), std::invalid_argument);
    CHECK_THROWS_AS(parseDice("2d6extra"), std::invalid_argument);
    CHECK_THROWS_AS(parseDice("0d6"), std::invalid_argument);
}

TEST_CASE("roll stays within [count*1+bonus, count*sides+bonus]", "[dice]") {
    Rng rng{12345};
    DiceExpr expr{2, 6, 3};
    for (int i = 0; i < 200; ++i) {
        const int result = roll(expr, rng);
        CHECK(result >= 2 + 3);
        CHECK(result <= 12 + 3);
    }
}

TEST_CASE("parseDice refuses more dice or sides than a table rolls, and numbers too long to be either", "[dice]") {
    CHECK_THROWS_AS(parseDice("2147483647d6"), std::invalid_argument);
    CHECK_THROWS_AS(parseDice("1001d6"), std::invalid_argument);
    CHECK_THROWS_AS(parseDice("1d1001"), std::invalid_argument);
    CHECK_THROWS_AS(parseDice("99999999999999999999d6"), std::invalid_argument);   // was std::out_of_range, which the header never promised
    CHECK_THROWS_AS(parseDice("1d6+99999999999999999999"), std::invalid_argument);
    CHECK(parseDice("1000d1000").count == 1000);
}

// backlog "a monster's average hit points are worked out in QML" (found 2026-11-16): dice as a person types them, with spaces and capitals
TEST_CASE("parseDice takes spaces and a capital D", "[dice]") {
    const DiceExpr spaced = parseDice(" 10d10 + 20 ");
    CHECK(spaced.count == 10);
    CHECK(spaced.sides == 10);
    CHECK(spaced.flatBonus == 20);
    CHECK(parseDice("10D10+20").flatBonus == 20);
    CHECK(parseDice("2 d 8 - 1").flatBonus == -1);
    CHECK_THROWS_AS(parseDice("1 0d10"), std::invalid_argument);   // a space inside a number is not a smaller number
    CHECK_THROWS_AS(parseDice("   "), std::invalid_argument);
}
