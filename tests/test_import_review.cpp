// The whole flow behind "Import homebrew", from reading a file to committing it (compliance row IMPORT-002, contract DEC-005 and ARCH-031):
// reviewed, explicitly authorized, committed once and atomically. The pack files and what is already installed come from the generated
// package scenarios (tests/fixtures/parity/cases.json, kind "package-import").
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/app/PackManagement.h"
#include "core/homebrew/ImportReview.h"
#include "core/storage/HomebrewStoreRegistry.h"
#include "core/homebrew/PackageImport.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <map>
#include <set>

using namespace grimoire;

namespace {

// one record of each kind, compiled from the drafts of the parity fixtures -- same helper as tests/test_homebrew.cpp
// (duplicated per this codebase's own per-file-local-helper convention, not shared)
std::vector<HomebrewRecord> sampleRecords() {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    std::vector<HomebrewRecord> out;
    auto add = [&](const std::string& fixtureId, const char* type) {
        for (const auto& c : cases["cases"]) {
            if (c["id"].get<std::string>() != fixtureId) continue;
            const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
            const std::string id = c["input"]["id"].get<std::string>();
            const std::string kind = type;
            OrderedJson fields = kind == "feat"         ? compileFeatFields(draft, id)
                                 : kind == "spell"      ? compileSpellFields(draft, id)
                                 : kind == "race"       ? compileRaceFields(draft, id)
                                 : kind == "background" ? compileBackgroundFields(draft, id)
                                                        : compileItemFields(draft, id);
            HomebrewRecord r;
            r.type = type;
            r.id = id;
            r.name = fields.value("name", std::string());
            r.rulesetId = fields.contains("rulesetId") ? fields["rulesetId"].get<std::string>() : std::string();
            r.json = fields;
            out.push_back(r);
            return;
        }
        FAIL("fixture " << fixtureId << " is missing");
    };
    add("homebrew/feat/ability-choice", "feat");
    add("homebrew/feat/skill-picks", "feat");
    add("homebrew/spell/cantrip-tiers", "spell");
    add("homebrew/spell/concentration-ritual", "spell");
    add("homebrew/item/weapon-two-damage-types", "item");
    add("homebrew/item/armor-medium", "item");
    add("homebrew/item/wondrous-with-limited-use", "item");
    add("homebrew/race/full", "race");
    add("homebrew/background/full", "background");
    return out;
}

struct Scenario {
    std::string packText;
    nlohmann::json pack;
    nlohmann::json local;        // [{type, item}]
    nlohmann::json resolutions;  // {"type:id": "keep_local"|"replace"|"copy"}
};

Scenario scenario(const std::string& name) {
    static const auto cases = testsupport::readJsonFixture("parity/cases.json");
    for (const auto& c : cases["cases"]) {
        if (c["id"].get<std::string>() != "package-import/" + name) continue;
        Scenario s;
        s.pack = c["input"]["pack"];
        s.packText = s.pack.dump();
        s.local = c["input"]["local"];
        s.resolutions = c["input"]["resolutions"];
        return s;
    }
    FAIL("no scenario " << name);
    return {};
}

void install(HomebrewStore& store, const Scenario& s) {
    for (const auto& e : s.local) store.save(e["type"].get<std::string>(), OrderedJson::parse(e["item"].dump()));
}

// everything the library holds, by "type:id", as text
std::map<std::string, std::string> contents(const HomebrewStore& store) {
    std::map<std::string, std::string> out;
    for (const auto& r : store.list()) out[r.type + ":" + r.id] = r.json.dump();
    return out;
}

const std::set<std::string> kRulesets = {"dnd5e-2014", "dnd5e-2024"};

// a registry that counts what is written, and can be told to fail partway through a write or to run something first
class Probe : public HomebrewStoreRegistry {
public:
    using HomebrewStoreRegistry::HomebrewStoreRegistry;
    int writes = 0;
    bool breakSecondRecord = false;
    std::function<void()> duringWrite;
    std::map<std::string, std::vector<std::string>> users;   // "type:id" -> who uses it

    void saveAll(const std::vector<std::pair<std::string, OrderedJson>>& records) override {
        ++writes;
        if (duringWrite) duringWrite();
        if (breakSecondRecord && records.size() > 1) {
            auto damaged = records;
            damaged[1].second.erase("id");   // the store refuses a record with no id, after it has already written the first
            HomebrewStoreRegistry::saveAll(damaged);
            return;
        }
        HomebrewStoreRegistry::saveAll(records);
    }
    bool breakPackageRow = false;
    void recordPackage(const std::string& id, const std::string& name, const OrderedJson& itemRefs, const std::string& version,
                       const std::string& author) override {
        if (breakPackageRow) throw std::runtime_error("disk full");
        HomebrewStoreRegistry::recordPackage(id, name, itemRefs, version, author);
    }
    std::vector<std::string> usedBy(const std::string& type, const std::string& id) const override {
        auto it = users.find(type + ":" + id);
        return it != users.end() ? it->second : std::vector<std::string>();
    }
};

ImportReview::NewIdFn copyNames() {
    return [](const std::string&, const std::string& id) { return id + "_copy"; };
}

void choose(ImportReview& review, const nlohmann::json& resolutions) {
    for (const auto& [key, value] : resolutions.items()) {
        const std::string v = value.get<std::string>();
        review.choose(key, v == "copy" ? ImportChoice::Copy : v == "replace" ? ImportChoice::Replace : ImportChoice::KeepLocal);
    }
}

} // namespace

TEST_CASE("reading and checking a package writes nothing, and cancelling leaves the library as it was", "[homebrew][import][req-IMPORT-002]") {
    const Scenario s = scenario("fresh");
    HomebrewStore store(":memory:");
    Probe registry(store);

    ImportReview review(s.packText, kRulesets, registry, copyNames());
    CHECK(review.state() == ImportReview::State::Reviewing);
    CHECK_FALSE(review.blocked());
    CHECK(review.preview().entries.size() == 11);
    CHECK(review.plan().toSave.size() == 11);   // what would be written is shown before anything is
    CHECK(registry.writes == 0);
    CHECK(contents(store).empty());

    review.cancel();
    CHECK(review.state() == ImportReview::State::Cancelled);
    const auto after = review.confirm();
    CHECK(after.outcome == ImportReview::Outcome::NotReviewing);
    CHECK(registry.writes == 0);
    CHECK(contents(store).empty());
}

TEST_CASE("additions, replacements, conflicts and problems are all visible before anything is committed", "[homebrew][import][req-IMPORT-002]") {
    SECTION("conflicts and identical records, with what each choice would do") {
        const Scenario s = scenario("mixed-conflicts");
        HomebrewStore store(":memory:");
        install(store, s);
        const auto before = contents(store);
        Probe registry(store);
        ImportReview review(s.packText, kRulesets, registry, copyNames());

        CHECK(review.preview().conflicts.size() == 2);
        CHECK(review.preview().identical.size() == 2);
        CHECK(review.plan().toSave.size() == 7);     // nothing chosen: both conflicts keep what is here, two are identical
        choose(review, s.resolutions);
        const ImportPlan plan = review.plan();
        int copies = 0, replaced = 0;
        for (const auto& e : plan.toSave) {
            copies += e.resolution == "copy";
            replaced += e.resolution == "replace";
        }
        CHECK(copies == 1);
        CHECK(replaced == 1);
        CHECK(registry.writes == 0);
        CHECK(contents(store) == before);
    }
    SECTION("a file that fails the checks shows why and can never be confirmed") {
        const Scenario s = scenario("blocked-invalid-content");
        HomebrewStore store(":memory:");
        Probe registry(store);
        ImportReview review(s.packText, kRulesets, registry, copyNames());
        CHECK(review.blocked());
        CHECK_FALSE(review.preview().blocking.empty());
        const auto result = review.confirm();
        CHECK(result.outcome == ImportReview::Outcome::Blocked);
        CHECK(registry.writes == 0);
        CHECK(contents(store).empty());
    }
    SECTION("warnings are shown and do not stop the import") {
        const Scenario s = scenario("unsupported-ruleset");
        HomebrewStore store(":memory:");
        Probe registry(store);
        ImportReview review(s.packText, kRulesets, registry, copyNames());
        CHECK_FALSE(review.blocked());
        CHECK_FALSE(review.preview().issues.empty());
        CHECK(review.confirm().outcome == ImportReview::Outcome::Committed);
    }
}

TEST_CASE("confirming commits exactly the reviewed selection, once", "[homebrew][import][req-IMPORT-002]") {
    const Scenario s = scenario("mixed-conflicts");
    HomebrewStore store(":memory:");
    install(store, s);
    const auto before = contents(store);
    Probe registry(store);
    ImportReview review(s.packText, kRulesets, registry, copyNames());
    choose(review, s.resolutions);

    const auto result = review.confirm();
    REQUIRE(result.outcome == ImportReview::Outcome::Committed);
    CHECK(result.saved == 9);
    CHECK(result.copies == 1);
    CHECK(result.replaced == 1);
    CHECK(registry.writes == 1);
    const auto after = contents(store);

    // the copy exists under its new name and the original stayed
    CHECK(after.count("class:glyphwright_copy") == 1);
    CHECK(after.at("class:glyphwright") == before.at("class:glyphwright"));
    // the replacement is the file's record, and the one kept is untouched
    CHECK(after.at("race:pandafolk") != before.at("race:pandafolk"));
    CHECK(after.at("subclass:order_of_embers") == before.at("subclass:order_of_embers"));
    // everything else in the file arrived, and nothing else changed
    CHECK(after.size() == before.size() + 7 + 1);          // seven new records and the copy; the replacement took its place

    // a repeated confirmation (a double click, a retried callback) writes nothing more
    const auto again = review.confirm();
    CHECK(again.outcome == ImportReview::Outcome::AlreadyCommitted);
    CHECK(registry.writes == 1);
    CHECK(contents(store) == after);
    CHECK(review.state() == ImportReview::State::Committed);
}

TEST_CASE("a failure while saving leaves nothing partly applied, and the review can be retried", "[homebrew][import][req-IMPORT-002]") {
    const Scenario s = scenario("fresh");
    HomebrewStore store(":memory:");
    Probe registry(store);
    ImportReview review(s.packText, kRulesets, registry, copyNames());

    registry.breakSecondRecord = true;
    const auto failed = review.confirm();
    CHECK(failed.outcome == ImportReview::Outcome::Failed);
    CHECK(registry.writes == 1);
    CHECK(contents(store).empty());                       // the first record was rolled back with the second
    CHECK(review.state() == ImportReview::State::Reviewing);

    registry.breakSecondRecord = false;
    const auto retried = review.confirm();
    CHECK(retried.outcome == ImportReview::Outcome::Committed);
    CHECK(contents(store).size() == 11);                  // each record once
    CHECK(review.confirm().outcome == ImportReview::Outcome::AlreadyCommitted);
    CHECK(contents(store).size() == 11);
}

TEST_CASE("a repeated confirmation arriving while the first is writing does not save twice", "[homebrew][import][req-IMPORT-002]") {
    const Scenario s = scenario("fresh");
    HomebrewStore store(":memory:");
    Probe registry(store);
    ImportReview review(s.packText, kRulesets, registry, copyNames());
    ImportReview::Outcome inner = ImportReview::Outcome::Committed;
    registry.duringWrite = [&] { inner = review.confirm().outcome; };

    CHECK(review.confirm().outcome == ImportReview::Outcome::Committed);
    CHECK(inner == ImportReview::Outcome::InProgress);
    CHECK(registry.writes == 1);
    CHECK(contents(store).size() == 11);
}

TEST_CASE("a review that went stale is read again instead of being committed", "[homebrew][import][req-IMPORT-002]") {
    const Scenario s = scenario("fresh");
    HomebrewStore store(":memory:");
    Probe registry(store);
    ImportReview review(s.packText, kRulesets, registry, copyNames());
    REQUIRE(review.preview().conflicts.empty());

    // while the review is open, something else puts a different record under an id the file also uses
    const auto& first = s.pack["homebrew"]["spells"][0];
    nlohmann::json other = first;
    other["name"] = "Someone else's version";
    store.save("spell", OrderedJson::parse(other.dump()));
    const auto beforeConfirm = contents(store);

    const auto stale = review.confirm();
    CHECK(stale.outcome == ImportReview::Outcome::Stale);
    CHECK(registry.writes == 0);
    CHECK(contents(store) == beforeConfirm);              // nothing of the package was written
    CHECK(review.state() == ImportReview::State::Reviewing);
    REQUIRE(review.preview().conflicts.size() == 1);      // the review now shows the clash
    CHECK(review.preview().conflicts[0].id == first["id"].get<std::string>());

    // confirming the refreshed review keeps the local record (the default) and imports the rest
    const auto done = review.confirm();
    CHECK(done.outcome == ImportReview::Outcome::Committed);
    CHECK(done.keptLocal == 1);
    CHECK(contents(store).at("spell:" + first["id"].get<std::string>()) == beforeConfirm.at("spell:" + first["id"].get<std::string>()));
    CHECK(contents(store).size() == 11);
}

TEST_CASE("replacing something that characters or campaigns use needs an explicit acknowledgement and touches nothing else",
          "[homebrew][import][req-IMPORT-002]") {
    const Scenario s = scenario("copy-the-spell-only");
    HomebrewStore store(":memory:");
    install(store, s);
    const std::string spellId = s.pack["homebrew"]["spells"][0]["id"].get<std::string>();
    Probe registry(store);
    registry.users["spell:" + spellId] = {"Mira Ashgrove", "Campaign: The Ash Road"};
    ImportReview review(s.packText, kRulesets, registry, copyNames());
    REQUIRE(review.preview().conflicts.size() == 1);

    // keeping or copying changes no one's record, so no acknowledgement is asked for
    CHECK_FALSE(review.needsAcknowledgement());
    review.choose("spell:" + spellId, ImportChoice::Replace);
    REQUIRE(review.replacementsInUse().size() == 1);
    CHECK(review.replacementsInUse()[0].usedBy.size() == 2);
    CHECK(review.needsAcknowledgement());

    const auto before = contents(store);
    const auto refused = review.confirm();
    CHECK(refused.outcome == ImportReview::Outcome::NeedsAcknowledgement);
    CHECK(registry.writes == 0);
    CHECK(contents(store) == before);

    // changing the decision withdraws an acknowledgement given for another one
    review.acknowledgeInUse();
    CHECK_FALSE(review.needsAcknowledgement());
    review.choose("spell:" + spellId, ImportChoice::Copy);
    review.choose("spell:" + spellId, ImportChoice::Replace);
    CHECK(review.needsAcknowledgement());

    review.acknowledgeInUse();
    const auto done = review.confirm();
    CHECK(done.outcome == ImportReview::Outcome::Committed);
    CHECK(done.replaced == 1);
    // only homebrew records were written: what uses the record (characters, campaigns) is not in this registry and is not touched
    CHECK(registry.writes == 1);
}

TEST_CASE("confirming an import records the package as one installed-package row, tagging selected vs dependency from its manifest",
          "[homebrew][import][req-G17]") {
    const auto records = sampleRecords();
    PackageMeta meta;
    meta.name = "Desktop test pack";
    meta.author = "A test";
    meta.packageId = "pkg_g17_test";
    meta.packageVersion = "3.0";
    meta.nowMs = 1700000000000;
    const std::set<std::string> dependencyKeys = {"spell:spark"};
    const std::string text = exportPackage(records, meta, dependencyKeys);

    HomebrewStore store(":memory:");
    Probe registry(store);
    ImportReview review(text, kRulesets, registry, copyNames());
    REQUIRE(review.confirm().outcome == ImportReview::Outcome::Committed);

    const auto packages = store.listInstalledPackages();
    REQUIRE(packages.size() == 1);
    CHECK(packages[0].id == "pkg_g17_test");
    CHECK(packages[0].name == "Desktop test pack");
    CHECK(packages[0].author == "A test");
    CHECK(packages[0].packageVersion == "3.0");
    CHECK(packages[0].itemRefs.size() == records.size());

    bool foundDependency = false;
    for (const auto& ref : packages[0].itemRefs) {
        if (ref.value("type", std::string()) == "spell" && ref.value("id", std::string()) == "spark") {
            CHECK(ref.value("included", std::string()) == "dependency");
            foundDependency = true;
        } else {
            CHECK(ref.value("included", std::string()) == "selected");
        }
    }
    CHECK(foundDependency);

    // a fake registry with no recordPackage override (the default no-op) must not break an otherwise ordinary import
    struct MinimalRegistry : ImportRegistry {
        const PackageCategories& categories() const override { return builtInCategories(); }
        std::optional<OrderedJson> load(const std::string&, const std::string&) const override { return std::nullopt; }
        void saveAll(const std::vector<std::pair<std::string, OrderedJson>>&) override {}
    };
    MinimalRegistry minimal;
    ImportReview noopReview(text, kRulesets, minimal, copyNames());
    CHECK(noopReview.confirm().outcome == ImportReview::Outcome::Committed);
}

TEST_CASE("removing an installed package removes each of its own records, then the registry row -- two explicit steps, same as mobile",
          "[homebrew][import][req-G17]") {
    PackageMeta meta;
    meta.name = "Removable pack";
    meta.packageId = "pkg_removable";
    meta.nowMs = 1700000000000;
    const std::string text = exportPackage(sampleRecords(), meta);

    HomebrewStore store(":memory:");
    Probe registry(store);
    ImportReview review(text, kRulesets, registry, copyNames());
    REQUIRE(review.confirm().outcome == ImportReview::Outcome::Committed);

    const auto packages = store.listInstalledPackages();
    REQUIRE(packages.size() == 1);
    for (const auto& ref : packages[0].itemRefs) {
        CHECK(store.remove(ref.value("type", std::string()), ref.value("id", std::string())));
    }
    CHECK(store.removeInstalledPackage("pkg_removable"));
    CHECK(store.listInstalledPackages().empty());
    CHECK(store.list().empty());
}

TEST_CASE("a character or a saved fight is recognised as using a record by its id", "[homebrew][import][req-IMPORT-002]") {
    // how a character or a saved fight is recognised as using a record
    const OrderedJson character = OrderedJson::parse(R"({"entity":{"identity":{"classId":"glyphwright"},"inventory":{"carried":[{"itemId":"hb_blade"}]}}})");
    CHECK(documentMentions(character, "glyphwright"));
    CHECK(documentMentions(character, "hb_blade"));
    CHECK_FALSE(documentMentions(character, "glyph"));      // an id, not a fragment
    CHECK_FALSE(documentMentions(character, "classId"));    // member names are not references
}

// ── MIG-002: the review needs only the ImportRegistry interface, not the SQLite library ──────────────────────────────────────────

namespace {

// a registry kept in memory, nothing to do with HomebrewLibrary
class InMemoryRegistry : public ImportRegistry {
public:
    std::map<std::string, OrderedJson> records;   // "type:id" -> record
    int writes = 0;

    const PackageCategories& categories() const override { return builtInCategories(); }
    std::optional<OrderedJson> load(const std::string& type, const std::string& id) const override {
        const auto it = records.find(type + ":" + id);
        if (it == records.end()) return std::nullopt;
        return it->second;
    }
    void saveAll(const std::vector<std::pair<std::string, OrderedJson>>& batch) override {
        ++writes;
        for (const auto& [type, record] : batch) records[type + ":" + record.value("id", std::string())] = record;
    }
};

} // namespace

TEST_CASE("an import is reviewed and committed against a registry that is not the library", "[homebrew][import][architecture]") {
    const Scenario s = scenario("fresh");
    InMemoryRegistry registry;

    ImportReview review(s.packText, kRulesets, registry, copyNames());
    REQUIRE(review.state() == ImportReview::State::Reviewing);
    CHECK_FALSE(review.blocked());
    CHECK(registry.writes == 0);                      // reading and checking wrote nothing

    const auto result = review.confirm();
    CHECK(result.outcome == ImportReview::Outcome::Committed);
    CHECK(result.saved == 11);
    CHECK(registry.records.size() == 11);
    CHECK(registry.writes == 1);                      // one write, all of it

    CHECK(review.confirm().outcome == ImportReview::Outcome::AlreadyCommitted);   // a repeat writes nothing more
    CHECK(registry.writes == 1);
}

TEST_CASE("once the records are saved the import is reported as done, whatever happens to the package row", "[homebrew][import][req-IMPORT-002]") {
    {   // a package id that is not text: the review shows the pack as usual, and confirming must not throw after the save
        Scenario s = scenario("fresh");
        s.pack["packageId"] = 7;
        HomebrewStore store(":memory:");
        Probe registry(store);
        ImportReview review(s.pack.dump(), kRulesets, registry, copyNames());
        ImportReview::Result done;
        REQUIRE_NOTHROW(done = review.confirm());
        CHECK(done.outcome == ImportReview::Outcome::Committed);
        CHECK(contents(store).size() == 11);
    }
    {   // the row that groups them could not be written: still done, and said
        const Scenario s = scenario("fresh");
        HomebrewStore store(":memory:");
        Probe registry(store);
        registry.breakPackageRow = true;
        ImportReview review(s.packText, kRulesets, registry, copyNames());
        ImportReview::Result done;
        REQUIRE_NOTHROW(done = review.confirm());
        CHECK(done.outcome == ImportReview::Outcome::Committed);
        CHECK(done.saved == 11);
        CHECK(done.message.find("disk full") != std::string::npos);
        CHECK(review.lastResult().saved == 11);   // what a second confirmation answers with
    }
}

// Audit of 2026-12-07, finding 19: a pack's record with the id of official content raised no question, and then took that content's place everywhere
// (homebrew wins by id). It is a conflict the person resolves; the official one stays unless they choose the file's.
TEST_CASE("a pack record with an official content's id is a conflict, and the official one stays unless chosen otherwise",
          "[homebrew][import][req-IMPORT-002]") {
    PackageMeta meta;
    meta.name = "A pack";
    meta.author = "Someone";
    meta.packageId = "pkg_official_ids";
    meta.packageVersion = "1.0";
    meta.nowMs = 1700000000000;
    const std::string text = exportPackage(sampleRecords(), meta, std::set<std::string>());
    const auto officialSpark = [](const std::string& type, const std::string& id) { return type == "spell" && id == "spark"; };

    HomebrewStore kept(":memory:");
    HomebrewStoreRegistry keeping(kept, officialSpark);
    ImportReview review(text, kRulesets, keeping, copyNames());
    REQUIRE(review.preview().conflicts.size() == 1);
    const PackageConflictRow& row = review.preview().conflicts.front();
    CHECK(row.type == "spell");
    CHECK(row.id == "spark");
    CHECK(row.official);
    CHECK(row.localName == "Official content");   // the phone's words
    REQUIRE(review.confirm().outcome == ImportReview::Outcome::Committed);
    CHECK_FALSE(kept.load("spell", "spark").has_value());   // nothing took the official one's id

    HomebrewStore replaced(":memory:");
    HomebrewStoreRegistry replacing(replaced, officialSpark);
    ImportReview chosen(text, kRulesets, replacing, copyNames());
    chosen.choose("spell:spark", ImportChoice::Replace);
    REQUIRE(chosen.confirm().outcome == ImportReview::Outcome::Committed);
    CHECK(replaced.load("spell", "spark").has_value());   // the person chose the file's

    // a backup being restored is the person's own homebrew, which may stand in for official content: it comes back as it was
    HomebrewStore restored(":memory:");
    HomebrewStoreRegistry restoring(restored, officialSpark);
    ImportReview backup(text, kRulesets, restoring, copyNames(), nullptr, nullptr, true);
    CHECK(backup.preview().conflicts.empty());
}

// Audit of 2026-12-07, finding 19: the package row was keyed by the package id alone, so a file by someone else that reused an installed pack's id was
// merged into it: its name and author replaced, and removing or switching off one took the other's records too.
TEST_CASE("a file that only claims an installed pack's id is kept as a pack of its own", "[homebrew][import][req-G17]") {
    auto records = sampleRecords();
    PackageMeta meta;
    meta.name = "Alice's pack";
    meta.author = "Alice";
    meta.packageId = "pkg_claimed";
    meta.packageVersion = "1.0";
    meta.nowMs = 1700000000000;
    HomebrewStore store(":memory:");
    HomebrewStoreRegistry registry(store);
    REQUIRE(ImportReview(exportPackage(records, meta, std::set<std::string>()), kRulesets, registry, copyNames()).confirm().outcome ==
            ImportReview::Outcome::Committed);

    records[0].json["name"] = records[0].name = "Changed by Mallory";
    meta.name = "Mallory's pack";
    meta.author = "Mallory";
    meta.packageVersion = "9.0";
    ImportReview claim(exportPackage(records, meta, std::set<std::string>()), kRulesets, registry, copyNames());
    claim.chooseAll(ImportChoice::Copy);   // "Keep both"
    REQUIRE(claim.confirm().outcome == ImportReview::Outcome::Committed);
    auto packages = store.listInstalledPackages();
    REQUIRE(packages.size() == 2);
    for (const auto& p : packages) {
        if (p.id == "pkg_claimed") {
            CHECK(p.author == "Alice");
            CHECK(p.name == "Alice's pack");
            CHECK(p.packageVersion == "1.0");
            CHECK(p.itemRefs.size() == records.size());   // only its own
        } else {
            CHECK(p.author == "Mallory");
            CHECK(p.itemRefs.size() == records.size());   // the copy, and what is the same in both files
        }
    }

    // the same author's next version is an update of its own pack: still two rows
    records[1].json["name"] = records[1].name = "Alice's second thoughts";
    meta.name = "Alice's pack";
    meta.author = "Alice";
    meta.packageVersion = "1.1";
    ImportReview update(exportPackage(records, meta, std::set<std::string>()), kRulesets, registry, copyNames());
    update.chooseAll(ImportChoice::Replace);
    REQUIRE(update.confirm().outcome == ImportReview::Outcome::Committed);
    packages = store.listInstalledPackages();
    CHECK(packages.size() == 2);
    for (const auto& p : packages)
        if (p.id == "pkg_claimed") CHECK(p.packageVersion == "1.1");
}

// Found with the document packs of 2026-12-27 (one for each document and one of everything): what a package found here unchanged was not listed as its own.
// A package of nothing else was not installed at all, and removing the first package took away what the second had brought too.
TEST_CASE("a record that two packages bring belongs to both, and one the person had already to neither", "[homebrew][import][req-G17]") {
    const auto records = sampleRecords();
    HomebrewStore store(":memory:");
    HomebrewStoreRegistry registry(store);
    const auto import = [&](const std::string& id, const std::string& version) {
        PackageMeta meta;
        meta.name = id;
        meta.packageId = id;
        meta.packageVersion = version;
        meta.nowMs = 1700000000000;
        REQUIRE(ImportReview(exportPackage(records, meta, std::set<std::string>()), kRulesets, registry, copyNames()).confirm().outcome ==
                ImportReview::Outcome::Committed);
    };
    const auto installed = [&](const std::string& id) {
        for (const auto& p : store.listInstalledPackages())
            if (p.id == id) return p;
        FAIL(id << " is not installed");
        return InstalledPackage{};
    };
    store.save(records[0].type, records[0].json);   // the person's own, the same as the packages'
    import("everything", "1.0");
    import("spells", "1.0");
    CHECK(installed("everything").itemRefs.size() == records.size() - 1);
    CHECK(installed("spells").itemRefs.size() == records.size() - 1);

    applyChange(store, {PackChange::Kind::Remove, "everything"});
    CHECK(store.list().size() == records.size());

    import("spells", "1.1");   // a new version that changes nothing keeps what the package has
    CHECK(installed("spells").packageVersion == "1.1");
    CHECK(installed("spells").itemRefs.size() == records.size() - 1);

    applyChange(store, {PackChange::Kind::Remove, "spells"});
    REQUIRE(store.list().size() == 1);
    CHECK(store.list()[0].id == records[0].id);
}
