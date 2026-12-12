// A campaign's rules version (MIG-018 step 6, ADR-005): the campaign records the ruleset it plays and its revision. By the person's decision of
// 2026-11-25 it is a notice, not a lock: a character of another ruleset may join, and the party and the DM are told.
#include "core/ruleset/dnd5e/live/Campaign.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {
RulesetCatalog twoEditions() {
    RulesetCatalog catalog;
    RulesetDeclaration older;
    older.id = "dnd5e-2014";
    older.label = "5e (2014 rules)";
    older.gameId = "dnd";
    older.gameLabel = "D&D";
    RulesetDeclaration newer = older;
    newer.id = "dnd5e-2024";
    newer.label = "5e (2024 rules)";
    REQUIRE(catalog.add(older));
    REQUIRE(catalog.add(newer));
    return catalog;
}
} // namespace

TEST_CASE("a character on the campaign's rules version, or where either names none, gets no notice", "[campaign][lock][mig018]") {
    const RulesetCatalog rulesets = twoEditions();
    CHECK(campaignRulesetNotice("", "dnd5e-2024", rulesets).empty());   // the campaign plays no particular version
    CHECK(campaignRulesetNotice("dnd5e-2014", "", rulesets).empty());   // nothing to compare
    CHECK(campaignRulesetNotice("dnd5e-2014", "dnd5e-2014", rulesets).empty());
}

TEST_CASE("a character on another rules version is told so, by the rulesets' names", "[campaign][lock][mig018]") {
    const RulesetCatalog rulesets = twoEditions();
    CHECK(campaignRulesetNotice("dnd5e-2014", "dnd5e-2024", rulesets) ==
          "Another rules version: the campaign plays 5e (2014 rules), this character 5e (2024 rules).");
    // a ruleset this app does not know is named by its id
    CHECK(campaignRulesetNotice("dnd5e-2014", "pf2e", rulesets) == "Another rules version: the campaign plays 5e (2014 rules), this character pf2e.");
}

TEST_CASE("a campaign keeps the rules version it plays and its revision", "[campaign][lock][mig018]") {
    CampaignBook book;
    const std::string id = book.create("Ash Road", 1);
    REQUIRE(book.setRulesetLock(id, "dnd5e-2014", "1", 2));
    const Campaign& c = *book.find(id);
    CHECK(c.lockedRulesetId == "dnd5e-2014");
    CHECK(c.lockedRulesetRevision == "1");
    CHECK_FALSE(book.setRulesetLock("nope", "dnd5e-2014", "1", 3));
}

TEST_CASE("the lock is kept, cleared with an empty ruleset, and an older file without one reads as unlocked", "[campaign][lock][mig018]") {
    CampaignBook book;
    const std::string id = book.create("Kept", 1);
    CHECK(book.toJson()["campaigns"][0].contains("rulesetLock") == false);   // nothing written until there is one
    book.setRulesetLock(id, "dnd5e-2024", "3", 2);
    const CampaignBook again = CampaignBook::fromJson(OrderedJson::parse(book.toJson().dump()));
    CHECK(again.find(id)->lockedRulesetId == "dnd5e-2024");
    CHECK(again.find(id)->lockedRulesetRevision == "3");
    CHECK(book.toJson().dump() == again.toJson().dump());   // nothing lost on the way round
    book.setRulesetLock(id, "", "", 3);
    CHECK(book.find(id)->lockedRulesetId.empty());
    CHECK(book.toJson()["campaigns"][0].contains("rulesetLock") == false);
}

// Decision 2 of 2026-11-25, D7 Task 1: a campaign remembers its DM's device (the phone's field, dmDeviceId), written only when set.
TEST_CASE("a campaign remembers its DM device", "[campaign][decision2]") {
    CampaignBook book;
    const std::string id = book.create("Ash Road", 1);
    CHECK(book.toJson()["campaigns"][0].contains("dmDeviceId") == false);   // nothing written until there is one
    REQUIRE(book.setDmDevice(id, "dev-dm", "", 2));
    CHECK(book.find(id)->dmDeviceId == "dev-dm");
    CHECK(book.toJson()["campaigns"][0].contains("dmDeviceKey") == false);   // a device that gave no key: none kept
    const CampaignBook again = CampaignBook::fromJson(OrderedJson::parse(book.toJson().dump()));
    CHECK(again.find(id)->dmDeviceId == "dev-dm");
    CHECK(again.toJson().dump() == book.toJson().dump());
    CHECK_FALSE(book.setDmDevice("nope", "dev-dm", "", 3));
    // with its key (CONTRACTS.md "The campaign's DM device": the proof), kept through a round trip, and replaced by the next seating
    REQUIRE(book.setDmDevice(id, "dev-dm", "a2V5LW9uZQ==", 4));
    const CampaignBook keyed = CampaignBook::fromJson(OrderedJson::parse(book.toJson().dump()));
    CHECK(keyed.find(id)->dmDeviceKey == "a2V5LW9uZQ==");
    CHECK(keyed.toJson().dump() == book.toJson().dump());
    REQUIRE(book.setDmDevice(id, "dev-dm", "a2V5LXR3bw==", 5));   // the same device, set up again
    CHECK(book.find(id)->dmDeviceKey == "a2V5LXR3bw==");
}
