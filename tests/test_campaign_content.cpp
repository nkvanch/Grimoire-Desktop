// MIG-025: the campaign's package policy is consulted when a character newly takes content (ADR-007; CMP-001, CMP-003). Invented packages.
#include "core/app/CampaignContent.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

InstalledPackage package(const char* id, std::initializer_list<std::pair<const char*, const char*>> records, const char* version = "1.0.0") {
    InstalledPackage p;
    p.id = id;
    p.name = std::string("Pack ") + id;
    p.packageVersion = version;
    p.author = "someone";
    for (const auto& [type, rid] : records) p.itemRefs.push_back(OrderedJson{{"type", type}, {"id", rid}, {"included", "selected"}});
    return p;
}

Campaign campaignWith(const PackagePolicy& policy) {
    Campaign c;
    c.id = "c1";
    c.name = "Ash Road";
    c.party = {"hero"};
    writePackagePolicyToCampaignRules(policy, c.rules);
    return c;
}

PackagePolicy policyOf(PackageMode mode) {
    PackagePolicy p;
    p.mode = mode;
    return p;
}

const std::vector<InstalledPackage> kInstalled = {package("lore", {{"spell", "moonbeam2"}, {"item", "moon_blade"}}),
                                                  package("gear", {{"item", "moon_blade"}, {"item", "rope2"}})};

} // namespace

TEST_CASE("a record is carried by the installed packages that list it", "[campaign][packages][mig025]") {
    CHECK(packagesCarrying(kInstalled, "spell", "moonbeam2") == std::vector<std::string>{"lore"});
    CHECK(packagesCarrying(kInstalled, "item", "moon_blade") == std::vector<std::string>{"lore", "gear"});
    CHECK(packagesCarrying(kInstalled, "item", "dagger").empty());
    CHECK(packagesCarrying(kInstalled, "feat", "moon_blade").empty());   // the type counts
}

TEST_CASE("a campaign with no package policy lets everything in, and content from no package is outside every policy", "[campaign][packages][mig025]") {
    Campaign plain;
    plain.name = "Open";
    CHECK(contentPermission(plain, kInstalled, "spell", "moonbeam2", "hero").allowed);
    const Campaign locked = campaignWith(policyOf(PackageMode::CoreOnly));
    CHECK(contentPermission(locked, kInstalled, "item", "dagger", "hero").allowed);   // ships with the app, or the person's own
}

TEST_CASE("each policy admits exactly the packages its mode says, and says why not", "[campaign][packages][mig025]") {
    PackagePolicy block = policyOf(PackageMode::Blocklist);
    block.blocked = {{"lore", ""}};
    const ContentPermission blocked = contentPermission(campaignWith(block), kInstalled, "spell", "moonbeam2", "hero");
    CHECK_FALSE(blocked.allowed);
    CHECK(blocked.message.find("Ash Road") != std::string::npos);   // names the campaign
    CHECK(contentPermission(campaignWith(block), kInstalled, "item", "rope2", "hero").allowed);   // the other package is not blocked

    PackagePolicy allow = policyOf(PackageMode::Allowlist);
    allow.allowed = {{"gear", ""}};
    CHECK_FALSE(contentPermission(campaignWith(allow), kInstalled, "spell", "moonbeam2", "hero").allowed);
    CHECK(contentPermission(campaignWith(allow), kInstalled, "item", "rope2", "hero").allowed);

    PackagePolicy core = policyOf(PackageMode::CoreOnly);
    core.core = {{"lore", ""}};
    CHECK(contentPermission(campaignWith(core), kInstalled, "spell", "moonbeam2", "hero").allowed);
    CHECK_FALSE(contentPermission(campaignWith(core), kInstalled, "item", "rope2", "hero").allowed);
}

TEST_CASE("under approval, a package waits for the DM's answer, and an approval covers one version", "[campaign][packages][mig025]") {
    PackagePolicy policy = policyOf(PackageMode::Approval);
    CHECK_FALSE(contentPermission(campaignWith(policy), kInstalled, "spell", "moonbeam2", "hero").allowed);   // nobody has asked

    PackageInfo lore;
    lore.id = "lore";
    lore.version = "1.0.0";
    requestApproval(policy, lore, "hero", 1);
    CHECK_FALSE(contentPermission(campaignWith(policy), kInstalled, "spell", "moonbeam2", "hero").allowed);   // asked, undecided
    REQUIRE(decideApproval(policy, "lore", "1.0.0", "hero", true, 2));
    CHECK(contentPermission(campaignWith(policy), kInstalled, "spell", "moonbeam2", "hero").allowed);
    CHECK_FALSE(contentPermission(campaignWith(policy), kInstalled, "spell", "moonbeam2", "someone-else").allowed);   // for that character only

    const std::vector<InstalledPackage> newer = {package("lore", {{"spell", "moonbeam2"}}, "1.1.0")};
    CHECK_FALSE(contentPermission(campaignWith(policy), newer, "spell", "moonbeam2", "hero").allowed);   // a newer version is asked about again
}

TEST_CASE("content two packages carry is allowed when either is", "[campaign][packages][mig025]") {
    PackagePolicy block = policyOf(PackageMode::Blocklist);
    block.blocked = {{"lore", ""}};
    CHECK(contentPermission(campaignWith(block), kInstalled, "item", "moon_blade", "hero").allowed);   // gear carries it too
    block.blocked.push_back({"gear", ""});
    CHECK_FALSE(contentPermission(campaignWith(block), kInstalled, "item", "moon_blade", "hero").allowed);
}

TEST_CASE("only the campaigns a character is in are asked, and one refusal is enough", "[campaign][packages][mig025]") {
    PackagePolicy block = policyOf(PackageMode::Blocklist);
    block.blocked = {{"lore", ""}};
    CampaignBook book;
    book.campaigns.push_back(campaignWith(policyOf(PackageMode::AllowAll)));
    Campaign strict = campaignWith(block);
    strict.id = "c2";
    strict.name = "Strict";
    book.campaigns.push_back(strict);

    CHECK_FALSE(contentPermissionFor(book, kInstalled, "hero", "spell", "moonbeam2").allowed);
    CHECK(contentPermissionFor(book, kInstalled, "bystander", "spell", "moonbeam2").allowed);   // in neither party
    book.campaigns[1].party = {"another"};
    CHECK(contentPermissionFor(book, kInstalled, "hero", "spell", "moonbeam2").allowed);   // out of the strict one
}

TEST_CASE("every campaign a character is in that does not allow a piece of content is named, so each can be told", "[campaign][packages][mig025]") {
    PackagePolicy block = policyOf(PackageMode::Blocklist);
    block.blocked = {{"lore", ""}};
    CampaignBook book;
    for (const char* id : {"c1", "c2", "c3"}) {
        Campaign c = campaignWith(id == std::string("c2") ? policyOf(PackageMode::AllowAll) : block);
        c.id = id;
        book.campaigns.push_back(c);
    }
    const ContentPermission refused = contentPermissionFor(book, kInstalled, "hero", "spell", "moonbeam2");
    CHECK_FALSE(refused.allowed);
    CHECK(refused.campaignIds == std::vector<std::string>{"c1", "c3"});
    CHECK(contentPermissionFor(book, kInstalled, "hero", "spell", "fireball").campaignIds.empty());   // in no package
    CHECK(contentPermissionInCampaign(book, kInstalled, "c1", "spell", "moonbeam2").campaignIds == std::vector<std::string>{"c1"});
}

// ── the rule wherever content is newly taken (choices, the Builder, level-up) ─────────────────────────────────────────────────────

namespace {
CampaignBook bookBlocking(const char* packageId) {
    PackagePolicy block = policyOf(PackageMode::Blocklist);
    block.blocked = {{packageId, ""}};
    CampaignBook book;
    book.campaigns.push_back(campaignWith(block));
    return book;
}
std::function<ContentPermission(const std::string&, const std::string&)> askBlocking(const char* packageId) {
    return [book = bookBlocking(packageId)](const std::string& type, const std::string& id) {
        return contentPermissionInCampaign(book, kInstalled, "c1", type, id);
    };
}
} // namespace

TEST_CASE("a draft is held to the rule of the campaign it is made for", "[campaign][packages][cleanup5]") {
    const CampaignBook book = bookBlocking("lore");
    const ContentPermission refused = contentPermissionInCampaign(book, kInstalled, "c1", "spell", "moonbeam2");
    CHECK_FALSE(refused.allowed);
    CHECK(refused.message.find("Ash Road") != std::string::npos);
    CHECK(contentPermissionInCampaign(book, kInstalled, "nope", "spell", "moonbeam2").allowed);   // no such campaign: nothing to keep to
    CHECK(contentPermissionInCampaign(book, kInstalled, "c1", "spell", "fireball").allowed);       // in no package
}

TEST_CASE("the options a campaign refuses are marked, the rest are not", "[campaign][packages][cleanup5]") {
    OrderedJson choices = OrderedJson::parse(R"([
        {"id":"spells","mode":"spell","options":[{"id":"moonbeam2","label":"Moonbeam","unmet":[]},{"id":"fireball","label":"Fireball","unmet":[]}]},
        {"id":"gear","mode":"pick","options":[{"id":"moon_blade","label":"Moon blade","unmet":[]}]},
        {"id":"asi","mode":"asi","options":[{"id":"moonbeam2","label":"not a record","unmet":[]}]}
    ])");
    markCampaignRefusals(choices, askBlocking("lore"));
    CHECK(choices[0]["options"][0].contains("campaignRefusal"));
    CHECK(choices[0]["options"][0]["campaignIds"] == OrderedJson::array({"c1"}));   // which campaigns to tell when it is taken
    CHECK_FALSE(choices[0]["options"][1].contains("campaignRefusal"));
    CHECK_FALSE(choices[1]["options"][0].contains("campaignRefusal"));   // the blade is in lore and in gear, which is not blocked: allowed when any allows
    OrderedJson rope = OrderedJson::parse(R"([{"id":"gear","mode":"pick","options":[{"id":"kit","label":"Kit","items":["rope2"],"unmet":[]}]}])");
    markCampaignRefusals(rope, askBlocking("gear"));
    CHECK(rope[0]["options"][0].contains("campaignRefusal"));   // an option that gives an item only a blocked package carries
    CHECK_FALSE(choices[2]["options"][0].contains("campaignRefusal"));
}

TEST_CASE("feats a campaign refuses are marked", "[campaign][packages][cleanup5]") {
    const std::vector<InstalledPackage> installed = {package("feats", {{"feat", "moon_touched"}})};
    PackagePolicy block = policyOf(PackageMode::Blocklist);
    block.blocked = {{"feats", ""}};
    CampaignBook book;
    book.campaigns.push_back(campaignWith(block));
    OrderedJson feats = OrderedJson::parse(R"([{"id":"moon_touched","name":"Moon-touched"},{"id":"alert","name":"Alert"}])");
    markCampaignRefusedFeats(feats,
                             [&](const std::string& type, const std::string& id) { return contentPermissionInCampaign(book, installed, "c1", type, id); });
    CHECK(feats[0].contains("campaignRefusal"));
    CHECK_FALSE(feats[1].contains("campaignRefusal"));
}

TEST_CASE("a room's campaign rules name what a character holds that they do not allow", "[campaign][packages][cleanup5]") {
    const OrderedJson character = OrderedJson::parse(R"({
        "identity":{"raceId":"human","backgroundId":"acolyte","classes":[{"classId":"wizard","subclassId":"school_of_moon","level":3}]},
        "spellcasting":{"cantrips":["fire_bolt"],"known":["moonbeam2","shield"],"prepared":[]},
        "inventory":{"equipped":[{"itemId":"rope2","instanceId":"i1"}],"carried":[{"itemId":"dagger","instanceId":"i2"}]}
    })");
    const OrderedJson policy = OrderedJson::parse(
        R"({"campaignId":"c1","name":"Ash Road","bannedPackIds":["lore","gear"],"bannedSubclassIds":["school_of_moon"],"requiredPacks":[]})");
    const OrderedJson issues = roomPolicyIssues(character, policy, kInstalled);
    std::vector<std::string> ids;
    for (const auto& i : issues) ids.push_back(i.value("type", std::string()) + ":" + i.value("id", std::string()));
    CHECK(ids == std::vector<std::string>{"subclass:school_of_moon", "spell:moonbeam2", "item:rope2"});
    for (const auto& i : issues) CHECK_FALSE(i.value("why", std::string()).empty());
    CHECK(roomPolicyIssues(character, nullptr, kInstalled).empty());   // no campaign linked
    CHECK(roomPolicyIssues(character, OrderedJson::parse(R"({"bannedPackIds":[],"bannedSubclassIds":[]})"), kInstalled).empty());
}

// Backlog 2/07: a campaign's banned subclasses count wherever its banned packages count (decision 8), with the room check's words, so the pickers,
// the session log and the party list agree.
TEST_CASE("a subclass the campaign bans is not allowed, in the pickers as in the party list", "[campaign][packages][backlog207]") {
    Campaign c;
    c.id = "c1";
    c.name = "Ash Road";
    c.party = {"hero"};
    c.rules["bannedSubclassIds"] = OrderedJson::array({"school_of_moon"});
    CampaignBook book;
    book.campaigns.push_back(c);

    const ContentPermission banned = contentPermissionFor(book, kInstalled, "hero", "subclass", "school_of_moon");
    CHECK_FALSE(banned.allowed);
    CHECK(banned.message == "\"Ash Road\": Ash Road does not allow this subclass");
    CHECK(banned.campaignIds == std::vector<std::string>{"c1"});   // the campaign the log line goes to
    CHECK(contentPermissionInCampaign(book, kInstalled, "c1", "subclass", "school_of_moon").campaignIds == std::vector<std::string>{"c1"});
    CHECK(contentPermissionFor(book, kInstalled, "hero", "subclass", "school_of_stars").allowed);   // another subclass
    CHECK(contentPermissionFor(book, kInstalled, "hero", "class", "school_of_moon").allowed);      // the ban is on subclasses only

    OrderedJson choices = OrderedJson::parse(
        R"([{"id":"sub","mode":"subclass","options":[{"id":"school_of_moon","label":"Moon","unmet":[]},{"id":"school_of_stars","label":"Stars","unmet":[]}]}])");
    markCampaignRefusals(choices, [&](const std::string& type, const std::string& id) { return contentPermissionFor(book, kInstalled, "hero", type, id); });
    CHECK(choices[0]["options"][0]["campaignRefusal"] == banned.message);
    CHECK_FALSE(choices[0]["options"][1].contains("campaignRefusal"));

    // the party list in a room says the same of the same subclass
    const OrderedJson character = OrderedJson::parse(R"({"identity":{"classes":[{"classId":"wizard","subclassId":"school_of_moon","level":3}]}})");
    const OrderedJson issues =
        roomPolicyIssues(character, OrderedJson::parse(R"({"name":"Ash Road","bannedPackIds":[],"bannedSubclassIds":["school_of_moon"]})"), kInstalled);
    REQUIRE(issues.size() == 1);
    CHECK(banned.message == "\"Ash Road\": " + issues[0]["why"].get<std::string>());
}
