// The active campaign (phone-parity wave 3, D1): one marked by the person, else the most recently changed one.
#include "core/ruleset/dnd5e/live/Campaign.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

TEST_CASE("the active campaign is the marked one, else the most recently changed", "[campaign][active]") {
    CampaignBook book;
    CHECK(book.activeOrRecent() == nullptr);
    const std::string a = book.create("A", 10);
    const std::string b = book.create("B", 20);
    REQUIRE(book.activeOrRecent() != nullptr);
    CHECK(book.activeOrRecent()->id == b);
    CHECK(book.setActive(a));
    CHECK(book.activeOrRecent()->id == a);
    CHECK_FALSE(book.setActive("nope"));
    CHECK(book.activeOrRecent()->id == a);
    CHECK(book.setActive(""));
    CHECK(book.activeOrRecent()->id == b);
}

TEST_CASE("the active campaign survives a save and a load", "[campaign][active]") {
    CampaignBook book;
    const std::string a = book.create("A", 10);
    book.create("B", 20);
    CHECK_FALSE(book.toJson().contains("activeCampaignId"));
    book.setActive(a);
    CHECK(CampaignBook::fromJson(book.toJson()).activeId == a);
}

TEST_CASE("removing the active campaign falls back to the most recent one", "[campaign][active]") {
    CampaignBook book;
    const std::string a = book.create("A", 10);
    const std::string b = book.create("B", 20);
    book.setActive(a);
    REQUIRE(book.remove(a));
    CHECK(book.activeId.empty());
    CHECK(book.activeOrRecent()->id == b);
    CHECK_FALSE(book.toJson().contains("activeCampaignId"));
}
