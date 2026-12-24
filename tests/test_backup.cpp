// The backup file (phone-parity wave 3, D3): the phone app's .grimoire-pack backup (src/engine/backup.ts), so a backup made on either app restores
// on the other, with the desktop's own parts (campaigns, rule profiles, records of its own categories) in a member the phone ignores.
#include "tests/TestSupport.h"
#include "core/app/Backup.h"
#include "core/homebrew/PackageImport.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/live/Campaign.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

std::string fixtureDocument(const char* path) { return testsupport::readFixture(path); }

HomebrewRecord raceRecord() {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    for (const auto& c : cases["cases"]) {
        if (c["id"].get<std::string>() != "homebrew/race/full") continue;
        const std::string id = c["input"]["id"].get<std::string>();
        HomebrewRecord r;
        r.type = "race";
        r.id = id;
        r.json = compileRaceFields(OrderedJson::parse(c["input"]["draft"].dump()), id);
        r.name = r.json.value("name", std::string());
        return r;
    }
    FAIL("the race fixture is missing");
    return {};
}

BackupInput sampleInput() {
    BackupInput in;
    in.characterDocuments = {fixtureDocument("synthetic/choices-5e-fighter-L1.json"), fixtureDocument("synthetic/choices-5e-wizard-L8.json")};
    in.homebrew.push_back(raceRecord());
    HomebrewRecord playbook;
    playbook.type = "playbook";   // a category of the person's own (a generic definition)
    playbook.id = "the_veteran";
    playbook.name = "The Veteran";
    playbook.json = {{"id", "the_veteran"}, {"name", "The Veteran"}};
    in.homebrew.push_back(playbook);
    CampaignBook book;
    book.create("The Ash Road", 10);
    in.campaigns = book.toJson();
    in.ruleProfiles = {R"({"id":"profile_1","name":"Our table","baseRulesetId":"dnd5e-2014","rules":{}})"};
    in.appVersion = "0.1.0";
    in.nowMs = 1700000000000;
    return in;
}

} // namespace

TEST_CASE("a backup is the phone's backup file, with the desktop's parts where the phone ignores them", "[backup]") {
    const BackupInput in = sampleInput();
    const std::string text = writeBackup(in);
    const OrderedJson pack = OrderedJson::parse(text);
    std::vector<std::string> keys;
    for (const auto& [k, v] : pack.items()) keys.push_back(k);
    CHECK(keys == std::vector<std::string>{"formatVersion", "packType", "createdAt", "appVersion", "deviceId", "characters", "homebrew", "desktop"});
    CHECK(pack["formatVersion"] == 1);
    CHECK(pack["packType"] == "backup");
    CHECK(pack["createdAt"] == in.nowMs);
    CHECK(pack["deviceId"].is_null());
    REQUIRE(pack["characters"].size() == 2);
    CHECK(pack["characters"][0] == OrderedJson::parse(in.characterDocuments[0])["entity"]);
    CHECK(pack["homebrew"]["races"].size() == 1);
    CHECK_FALSE(pack.contains("genericDefinitions"));   // the phone refuses a whole file that has them
    CHECK(pack["desktop"]["genericDefinitions"].size() == 1);
    CHECK(pack["desktop"]["campaigns"]["campaigns"].size() == 1);
    CHECK(pack["desktop"]["ruleProfiles"][0]["name"] == "Our table");

    // the desktop's mirror of the phone's own checks lets it through
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nothingOfficial = [](const std::string&, const std::string&) { return false; };
    CHECK(previewPackage(text, {"dnd5e-2014", "dnd5e-2024"}, nothingLocal, nothingOfficial).blocking.empty());
}

TEST_CASE("a backup reads back whole", "[backup]") {
    const BackupInput in = sampleInput();
    const BackupContents back = readBackup(writeBackup(in));
    REQUIRE(back.error.empty());
    REQUIRE(back.characters.size() == 2);
    CHECK(back.characters[0].id() == OrderedJson::parse(in.characterDocuments[0])["entity"]["id"].get<std::string>());
    CHECK(back.characterProblems.empty());
    CHECK(back.campaigns["campaigns"].size() == 1);
    REQUIRE(back.ruleProfiles.size() == 1);
    CHECK(back.ruleProfiles[0]["id"] == "profile_1");
    CHECK(back.createdAtMs == in.nowMs);
    const OrderedJson pack = OrderedJson::parse(back.homebrewPackText);
    CHECK(pack["genericDefinitions"].size() == 1);
    CHECK(pack["characters"].empty());
    CHECK(pack["homebrew"]["races"].size() == 1);
}

TEST_CASE("a phone backup restores its characters", "[backup]") {
    OrderedJson phone = {{"formatVersion", 1},
                         {"packType", "backup"},
                         {"createdAt", 5},
                         {"appVersion", "1.0.0"},
                         {"deviceId", nullptr},
                         {"characters", OrderedJson::array({OrderedJson::parse(fixtureDocument("synthetic/choices-5e-fighter-L1.json"))["entity"]})},
                         {"homebrew", OrderedJson::object()}};
    const BackupContents back = readBackup(phone.dump());
    REQUIRE(back.error.empty());
    CHECK(back.characters.size() == 1);
    CHECK(back.campaigns.is_null());
    CHECK(back.ruleProfiles.empty());
    CHECK(back.createdAtMs == 5);
}

// The file is one the phone app wrote (its createBackupPack and desktopPartsOut, 2026-12-24); the names are invented.
TEST_CASE("a phone backup's campaigns, prepared fights and house rules are read, and what only the phone keeps is written back", "[backup]") {
    const BackupContents back = readBackup(fixtureDocument("synthetic/phone-backup-with-campaign.json"));
    REQUIRE(back.error.empty());
    REQUIRE(back.ruleProfiles.size() == 1);
    CHECK(back.ruleProfiles[0]["name"] == "Gritty");
    const CampaignBook book = CampaignBook::fromJson(back.campaigns);
    REQUIRE(book.campaigns.size() == 1);
    const Campaign& c = book.campaigns[0];
    CHECK(c.name == "The Ash Road");
    CHECK(c.notes == "The ferryman lies.");
    CHECK(c.party == std::vector<std::string>{"char-a"});
    CHECK(c.rules["maxLevel"] == 5);
    CHECK(c.rules["freeEditAllowed"] == false);
    REQUIRE(c.quests.size() == 1);
    CHECK(c.quests[0].title == "Find the bell");
    REQUIRE(c.sessionLog.size() == 2);
    CHECK(c.sessionLog[0].text == "First");   // this app keeps the log oldest first
    REQUIRE(c.encounters.size() == 1);
    CHECK(c.encounters[0].prepared);
    CHECK(c.encounters[0].data["combatants"].size() == 3);

    const OrderedJson written = book.toJson()["campaigns"][0];
    CHECK(written["phoneCampaign"]["rules"]["hpMode"] == "max");
    CHECK(written["encounters"][0]["phoneEncounter"]["tags"][0] == "marsh");
}

TEST_CASE("a backup's character that lacks members gets them, as an opened file does", "[backup][robustness]") {
    OrderedJson phone = {{"formatVersion", 1},
                         {"packType", "backup"},
                         {"createdAt", 5},
                         {"appVersion", "1.0.0"},
                         {"deviceId", nullptr},
                         {"characters", OrderedJson::array({OrderedJson{{"id", "bare_backup"}}})},
                         {"homebrew", OrderedJson::object()}};
    const BackupContents back = readBackup(phone.dump());
    REQUIRE(back.error.empty());
    REQUIRE(back.characters.size() == 1);
    const OrderedJson& entity = back.characters[0].entity();
    CHECK(entity["id"] == "bare_backup");
    REQUIRE(entity.contains("resources"));
    CHECK(entity["resources"]["hp"]["maximum"] == 0);
}

TEST_CASE("a backup with an unreadable character reads the rest and names it", "[backup]") {
    OrderedJson phone = {{"formatVersion", 1},
                         {"packType", "backup"},
                         {"createdAt", 5},
                         {"appVersion", "1.0.0"},
                         {"deviceId", nullptr},
                         {"characters", OrderedJson::array({OrderedJson::parse(fixtureDocument("synthetic/choices-5e-fighter-L1.json"))["entity"], 42})},
                         {"homebrew", OrderedJson::object()}};
    const BackupContents back = readBackup(phone.dump());
    REQUIRE(back.error.empty());
    CHECK(back.characters.size() == 1);
    REQUIRE(back.characterProblems.size() == 1);
    CHECK(back.characterProblems[0].find("character 2") != std::string::npos);
}

TEST_CASE("files that are not backups are refused with a reason", "[backup]") {
    CHECK(readBackup("not json").error == "That doesn't look like a Grimoire backup.");
    CHECK(readBackup(R"({"formatVersion":1,"packType":"content-pack","characters":[]})").error ==
          "This file is a content pack, not a backup. Import it from Homebrew.");
    CHECK(readBackup(R"({"formatVersion":2,"packType":"backup","characters":[]})").error ==
          "This backup was made by a newer version of Grimoire. Update the app to restore it.");
    CHECK(readBackup(R"({"formatVersion":1,"packType":"backup"})").error == "Missing characters list \xE2\x80\x94 this file may be corrupted.");
}

TEST_CASE("a restored campaign never overwrites a different campaign that has the same id", "[campaign][backup]") {
    // campaign ids are counted per computer ("camp1"), so two computers' first campaigns share one
    CampaignBook mine;
    const std::string a = mine.create("Mine", 10);
    mine.setActive(a);
    CampaignBook theirs;
    const std::string same = theirs.create("From the backup", 20);
    theirs.create("Another", 20);
    REQUIRE(same == a);
    CHECK(mine.merge(theirs) == 2);
    REQUIRE(mine.campaigns.size() == 3);
    CHECK(mine.find(a)->name == "Mine");   // kept
    int fromBackup = 0;
    for (const auto& c : mine.campaigns)
        if (c.name == "From the backup") {
            ++fromBackup;
            CHECK(c.id != a);
        }
    CHECK(fromBackup == 1);
    CHECK(mine.activeId == a);

    // nor is the backup itself restored twice, though its first campaign now has another id here
    CHECK(mine.merge(theirs) == 0);

    // a campaign that changed since the backup gets its copy beside it, told apart by its name
    CampaignBook changed = theirs;
    changed.campaigns[0].notes = "Written after the backup";
    CHECK(changed.merge(theirs) == 1);
    CHECK(changed.campaigns.back().name == "From the backup (copy)");
    CHECK(changed.campaigns.back().notes.empty());
    CHECK(changed.merge(theirs) == 0);

    // the same campaign restored again is not added twice
    CampaignBook again = mine;
    CHECK(again.merge(mine) == 0);
    CHECK(again.campaigns.size() == 3);
    // and an id made afterwards meets none of them
    const std::string next = again.create("New", 40);
    int withId = 0;
    for (const auto& c : again.campaigns)
        if (c.id == next) ++withId;
    CHECK(withId == 1);
}

TEST_CASE("a backup with members of the wrong type is refused or read around, never a crash", "[backup]") {
    CHECK_FALSE(readBackup(R"({"formatVersion":1,"packType":5,"characters":[]})").error.empty());
    CHECK_FALSE(readBackup(R"({"formatVersion":1,"packType":"backup","createdAt":"soon","characters":[]})").error.empty());
    const BackupContents odd = readBackup(R"({"formatVersion":1,"packType":"backup","createdAt":1,"characters":[{"id":"x","identity":{"name":7}}]})");
    CHECK(odd.characters.size() + odd.characterProblems.size() == 1);
}

TEST_CASE("a kept character that cannot be read is counted as left out of the backup, not as backed up", "[backup]") {
    BackupInput in = sampleInput();
    const size_t whole = in.characterDocuments.size();
    in.characterDocuments.push_back("{ this row is damaged");
    int leftOut = -1;
    const OrderedJson pack = OrderedJson::parse(writeBackup(in, &leftOut));
    CHECK(leftOut == 1);
    CHECK(pack["characters"].size() == whole);
}

// The phone writes the records of a person's own categories at the top level of its backup since the phone app (the same place as in a
// package); the desktop keeps its own under `desktop`. Both reach the import review; a desktop list with entries is the one taken.
TEST_CASE("a phone backup's own-category records reach the import review", "[backup]") {
    const OrderedJson record = {{"type", "spellbook_page"}, {"id", "p1"}, {"record", {{"id", "p1"}, {"name", "Page"}}}};
    OrderedJson phone = {{"formatVersion", 1},
                         {"packType", "backup"},
                         {"createdAt", 5},
                         {"appVersion", "1.0.0"},
                         {"deviceId", nullptr},
                         {"characters", OrderedJson::array()},
                         {"homebrew", OrderedJson::object()},
                         {"genericDefinitions", OrderedJson::array({record})}};
    BackupContents back = readBackup(phone.dump());
    REQUIRE(back.error.empty());
    CHECK(OrderedJson::parse(back.homebrewPackText)["genericDefinitions"] == OrderedJson::array({record}));

    // a desktop list with entries is the one taken; an empty one leaves the top-level list alone
    OrderedJson other = record;
    other["id"] = other["record"]["id"] = "p2";
    phone["desktop"] = {{"genericDefinitions", OrderedJson::array({other})}};
    back = readBackup(phone.dump());
    CHECK(OrderedJson::parse(back.homebrewPackText)["genericDefinitions"] == OrderedJson::array({other}));
    phone["desktop"] = {{"genericDefinitions", OrderedJson::array()}};
    back = readBackup(phone.dump());
    CHECK(OrderedJson::parse(back.homebrewPackText)["genericDefinitions"] == OrderedJson::array({record}));
}

// Audit of 2026-12-07, finding 8: a restore read a backup's homebrew with the limits that tell a broken shared package (2,000 records, 25 MB),
// which writing a backup does not have. Only the restore says so: the Homebrew import of the same text, which says it is a backup, keeps them.
TEST_CASE("only a backup being restored is read past the limits of a shared package", "[backup][import]") {
    BackupInput in;
    for (int i = 0; i <= 2000; ++i) {
        HomebrewRecord r;
        r.type = "playbook";
        r.id = "bulk_" + std::to_string(i);
        r.name = r.id;
        r.json = {{"id", r.id}, {"name", r.name}};
        in.homebrew.push_back(r);
    }
    in.appVersion = "0.1.0";
    in.nowMs = 1700000000000;
    const BackupContents contents = readBackup(writeBackup(in));
    REQUIRE(contents.error.empty());
    const LocalLookup none = [](const std::string&, const std::string&) { return std::optional<OrderedJson>(); };
    const OfficialLookup notOfficial = [](const std::string&, const std::string&) { return false; };
    const PackagePreview imported = previewPackage(contents.homebrewPackText, builtInCategories(), {}, none, notOfficial);
    REQUIRE_FALSE(imported.blocking.empty());
    CHECK(imported.blocking.front().find("limit: 2000") != std::string::npos);
    const PackagePreview restored = previewPackage(contents.homebrewPackText, builtInCategories(), {}, none, notOfficial, nullptr, nullptr, true);
    CHECK(restored.blocking.empty());
    CHECK(restored.entries.size() == 2001);
}
