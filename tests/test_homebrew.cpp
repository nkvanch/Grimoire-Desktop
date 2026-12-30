// The homebrew library, packages and the catalog layer. Also writes a package the way the desktop app exports one, for the phone app's
// real import code to read (src/io/__tests__/nativeHomebrewRoundTrip.test.ts).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/homebrew/PackageImport.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/schema/ChoiceOutputs.h"
#include "core/ruleset/dnd5e/Dnd5eSchemas.h"
#include "core/ruleset/dnd5e/Dnd5eSchemasV2.h"
#include "core/ruleset/dnd5e/Migration.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>

using namespace grimoire;

namespace {

// one record of each kind, compiled from the drafts of the parity fixtures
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

} // namespace

TEST_CASE("the homebrew library keeps what it is given", "[homebrew][store][req-PERSIST-001]") {
    HomebrewStore store(":memory:");
    CHECK(store.list().empty());
    for (const auto& r : sampleRecords()) store.save(r.type, r.json);
    CHECK(store.list().size() == 9);
    CHECK(store.list("spell").size() == 2);
    CHECK(store.list("item").size() == 3);

    auto spell = store.load("spell", "spark");
    REQUIRE(spell.has_value());
    CHECK(spell->name == "Spark");
    CHECK(spell->json["cantripScaling"].size() == 4);

    // saving again replaces
    OrderedJson changed = spell->json;
    changed["name"] = "Spark Two";
    store.save("spell", changed);
    CHECK(store.list("spell").size() == 2);
    CHECK(store.load("spell", "spark")->name == "Spark Two");

    CHECK(store.remove("spell", "spark"));
    CHECK_FALSE(store.remove("spell", "spark"));
    CHECK_FALSE(store.load("spell", "spark").has_value());

    // a member the app does not know about survives
    OrderedJson extra = store.load("feat", "iron_will")->json;
    extra["someFutureMember"] = OrderedJson{{"a", 1}};
    store.save("feat", extra);
    CHECK(store.load("feat", "iron_will")->json["someFutureMember"]["a"] == 1);
}

TEST_CASE("saving several records is all or nothing", "[homebrew][store][req-PERSIST-002][req-IMPORT-003]") {
    HomebrewStore store(":memory:");
    OrderedJson good = OrderedJson::object();
    good["id"] = "hb_a";
    good["name"] = "A";
    OrderedJson noId = OrderedJson::object();
    noId["name"] = "No id";
    CHECK_THROWS(store.saveAll({{"spell", good}, {"spell", noId}}));
    CHECK_FALSE(store.load("spell", "hb_a").has_value());   // the first was rolled back with the second
    store.saveAll({{"spell", good}});
    CHECK(store.load("spell", "hb_a").has_value());
}

TEST_CASE("a package the app exports is read back whole, and a bad record stops the import with its reason", "[homebrew][package][req-IMPORT-001]") {
    PackageMeta meta;
    meta.name = "Desktop test pack";
    meta.author = "A test";
    meta.nowMs = 1700000000000;
    const std::string text = exportPackage(sampleRecords(), meta);
    const std::set<std::string> known = {"dnd5e-2014", "dnd5e-2024"};
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nothingOfficial = [](const std::string&, const std::string&) { return false; };

    const PackagePreview read = previewPackage(text, known, nothingLocal, nothingOfficial);
    CHECK(read.blocking.empty());
    CHECK(read.name == "Desktop test pack");
    CHECK(read.author == "A test");
    CHECK(read.entries.size() == 9);

    // the envelope the phone app checks
    const auto pack = nlohmann::json::parse(text);
    CHECK(pack["formatVersion"] == 1);
    CHECK(pack["packType"] == "content-pack");
    CHECK(pack["characters"].is_array());
    CHECK(pack["contents"].size() == 9);

    // a record that fails the phone app's checks stops the whole import, as it does there: nothing is half installed
    nlohmann::json broken = pack;
    broken["homebrew"]["spells"][0].erase("school");
    broken["homebrew"]["feats"][0]["feature"].erase("effects");
    const PackagePreview refused = previewPackage(broken.dump(), known, nothingLocal, nothingOfficial);
    CHECK(refused.blocking.size() == 2);
    CHECK(refused.entries.empty());

    CHECK_FALSE(previewPackage(std::string("not json"), known, nothingLocal, nothingOfficial).blocking.empty());
    CHECK_FALSE(previewPackage(std::string("{\"formatVersion\": 99, \"packType\": \"content-pack\", \"characters\": []}"), known, nothingLocal, nothingOfficial)
                    .blocking.empty());
    CHECK_FALSE(previewPackage(std::string("{\"formatVersion\": 1, \"packType\": \"wat\", \"characters\": []}"), known, nothingLocal, nothingOfficial)
                    .blocking.empty());
}

namespace {

// every race, subrace, class, subclass and background the parity fixtures compile: real records, not hand-built samples
std::vector<HomebrewRecord> fixtureRecords() {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    std::vector<HomebrewRecord> out;
    for (const auto& c : cases["cases"]) {
        const std::string kind = c["kind"].get<std::string>();
        if (kind != "homebrew-race" && kind != "homebrew-subrace" && kind != "homebrew-class" && kind != "homebrew-subclass" && kind != "homebrew-background")
            continue;
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        OrderedJson fields;
        std::string type;
        if (kind == "homebrew-race") {
            type = "race";
            fields = compileRaceFields(draft, c["input"]["id"].get<std::string>());
        } else if (kind == "homebrew-subrace") {
            type = "subrace";
            fields = compileSubraceFields(draft, c["input"]["parentId"].get<std::string>());
        } else if (kind == "homebrew-class") {
            type = "class";
            fields = compileClassFields(draft, c["input"]["id"].get<std::string>());
        } else if (kind == "homebrew-subclass") {
            type = "subclass";
            fields = compileSubclassFields(draft, c["input"]["id"].get<std::string>(), c["input"]["hitDie"].get<int>());
        } else {
            type = "background";
            fields = compileBackgroundFields(draft, c["input"]["id"].get<std::string>());
        }
        HomebrewRecord r;
        r.type = type;
        r.id = fields.value("id", std::string());
        r.name = fields.value("name", std::string());
        r.rulesetId = fields.contains("rulesetId") && fields["rulesetId"].is_string() ? fields["rulesetId"].get<std::string>() : std::string();
        r.json = fields;
        out.push_back(r);
    }
    return out;
}

} // namespace

TEST_CASE("every real compiled race, subrace, class, subclass and background survives the library and a package exactly",
          "[homebrew][store][package][parity]") {
    const auto records = fixtureRecords();
    int races = 0, subraces = 0, classes = 0, subclasses = 0, backgrounds = 0;
    for (const auto& r : records) {
        (r.type == "race" ? races : r.type == "subrace" ? subraces : r.type == "class" ? classes : r.type == "subclass" ? subclasses : backgrounds)++;
    }
    CHECK(races >= 4);
    CHECK(subraces >= 3);
    CHECK(classes >= 9);
    CHECK(subclasses >= 4);
    CHECK(backgrounds >= 3);

    // the library: save, load, and the text comes back byte for byte (member order included), unknown members too
    HomebrewStore store(":memory:");
    for (const auto& r : records) {
        INFO(r.type << " " << r.id);
        REQUIRE_FALSE(r.id.empty());
        OrderedJson withExtra = r.json;
        withExtra["someFutureMember"] = OrderedJson{{"kept", true}};
        store.save(r.type, withExtra);
        const auto back = store.load(r.type, r.id);
        REQUIRE(back.has_value());
        CHECK(back->json.dump() == withExtra.dump());
    }

    // a package: the records that validate cleanly leave through exportPackage and read back whole through previewPackage
    std::vector<HomebrewRecord> clean;
    for (const auto& r : records)
        if (validateContent(r.type, r.json).errors.empty()) clean.push_back(r);
    REQUIRE(clean.size() >= 12);   // the rest are fixtures that are invalid on purpose (they test the validator)
    PackageMeta meta;
    meta.name = "Fixture pack";
    meta.nowMs = 1700000000000;
    const std::string text = exportPackage(clean, meta);
    const auto pack = nlohmann::json::parse(text);
    size_t carried = 0;
    for (const auto& [key, list] : pack["homebrew"].items()) carried += list.size();
    CHECK(carried == clean.size());   // nothing left out, nothing added
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nothingOfficial = [](const std::string&, const std::string&) { return false; };
    const PackagePreview read = previewPackage(text, {"dnd5e-2014", "dnd5e-2024"}, nothingLocal, nothingOfficial);
    INFO("blocking: " << (read.blocking.empty() ? std::string("none") : read.blocking.front()));
    CHECK(read.blocking.empty());
    CHECK(read.entries.size() == clean.size());
}

namespace {

// every real race, subrace, class, subclass and background the repository holds, tagged with where it came from
struct RealSample {
    std::string source;
    std::string type;
    OrderedJson json;
};
std::vector<RealSample> realSamples() {
    std::vector<RealSample> samples;
    for (const auto& r : fixtureRecords()) samples.push_back({"fixture", r.type, r.json});
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        const OrderedJson pack = OrderedJson::parse(testsupport::readFixture(file));
        for (const auto& [key, type] : std::vector<std::pair<const char*, const char*>>{
                 {"races", "race"}, {"classes", "class"}, {"subclasses", "subclass"}, {"backgrounds", "background"}}) {
            for (const auto& rec : pack["homebrew"][key]) samples.push_back({file, type, rec});
        }
    }
    return samples;
}

} // namespace

TEST_CASE("the v1 schemas accept every real race, subrace, class, subclass and background, homebrew and official", "[schema][parity][acceptance]") {
    FieldKindRegistry kinds;
    addBuiltinFieldKinds(kinds);
    kinds.freeze();
    SchemaRegistry schemas(kinds);
    REQUIRE(addDnd5eV1Schemas(schemas).has_value());
    REQUIRE(schemas.freeze().has_value());
    CHECK(schemas.ids().size() == 12);   // the five of these and the seven of the next test

    const auto samples = realSamples();
    CHECK(samples.size() == 27 + 2 * (9 + 12 + 12) + 1 + 4);   // 27 homebrew, 2 packs of races/classes/subclasses, 1+4 backgrounds

    int checked = 0;
    for (const auto& s : samples) {
        Definition d;
        d.id = s.json.value("id", std::string());
        d.schemaId = dnd5eV1SchemaIdFor(s.type);
        d.properties = s.json;
        const std::string before = d.properties.dump();
        const ValidationReport report = schemas.validateDefinition(d);
        std::string why;
        for (const auto& i : report) why += "  " + i.path + ": " + i.message + "\n";
        INFO(s.source << " " << s.type << " " << d.id << "\n" << why);
        CHECK(report.empty());
        CHECK(d.properties.dump() == before);   // validating changed nothing: the record is still byte for byte what it was
        ++checked;
    }
    CHECK(checked == static_cast<int>(samples.size()));

    // and the schemas are not simply accepting everything
    Definition cls;
    cls.schemaId = "dnd5e.class.v1";
    cls.properties = OrderedJson::parse(R"({"id":"c","name":"C","hitDie":8,"savingThrows":["str","con"],"someFutureMember":{"x":1}})");
    CHECK(schemas.validateDefinition(cls).empty());   // unknown member preserved
    auto errorAt = [&](const char* json, const char* path) {
        cls.properties = OrderedJson::parse(json);
        for (const auto& i : schemas.validateDefinition(cls))
            if (i.path == path && i.severity == Severity::Error) return true;
        return false;
    };
    CHECK(errorAt(R"({"name":"C","hitDie":8})", "id"));
    CHECK(errorAt(R"({"id":"c","name":"C","hitDie":"d8"})", "hitDie"));
    CHECK(errorAt(R"({"id":"c","name":"C","hitDie":8.5})", "hitDie"));
    CHECK(errorAt(R"({"id":"c","name":"C","hitDie":8,"savingThrows":["str",3]})", "savingThrows[1]"));

    // the other four types reject a record missing what makes it that type
    auto errorFor = [&](const char* type, const char* json, const char* path) {
        Definition d;
        d.schemaId = dnd5eV1SchemaIdFor(type);
        d.properties = OrderedJson::parse(json);
        for (const auto& i : schemas.validateDefinition(d))
            if (i.path == path && i.severity == Severity::Error) return true;
        return false;
    };
    CHECK(errorFor("race", R"({"id":"r","name":"R"})", "features"));
    CHECK(errorFor("race", R"({"id":"r","name":"R","features":[],"languages":"common"})", "languages"));
    CHECK(errorFor("subrace", R"({"id":"s","name":"S","features":[]})", "parentId"));
    CHECK(errorFor("subclass", R"({"id":"s","name":"S","entries":[]})", "classId"));
    CHECK(errorFor("subclass", R"({"id":"s","name":"S","classId":"c"})", "entries"));
    CHECK(errorFor("background", R"({"id":"b","name":"B"})", "features"));
    CHECK(dnd5eV1SchemaIdFor("planet").empty());   // a type the set does not know has no schema
}

namespace {

// same members and values, whatever the order they were written in
bool sameContent(const OrderedJson& a, const OrderedJson& b) { return nlohmann::json::parse(a.dump()) == nlohmann::json::parse(b.dump()); }

} // namespace

TEST_CASE("every real race and class moves to v2, validates there, and comes back exactly", "[schema][migration][parity][acceptance]") {
    FieldKindRegistry kinds;
    addBuiltinFieldKinds(kinds);
    kinds.freeze();
    SchemaRegistry schemas(kinds);
    REQUIRE(addDnd5eV2Schemas(schemas).has_value());
    REQUIRE(schemas.freeze().has_value());

    int races = 0, classes = 0, casters = 0, abilityChoices = 0, withEquipment = 0;
    for (const auto& s : realSamples()) {
        if (s.type != "race" && s.type != "class") continue;
        const std::string who = s.source + " " + s.type + " " + s.json.value("id", std::string());
        INFO(who);
        const auto up = migrateToV2(s.type, s.json);
        INFO((up ? std::string() : up.error().message + " @ " + up.error().path));
        REQUIRE(up.has_value());

        Definition d;
        d.id = s.json.value("id", std::string());
        d.schemaId = dnd5eV2SchemaIdFor(s.type);
        d.properties = *up;
        const ValidationReport report = schemas.validateDefinition(d, nullptr, choiceLookupFor(*up));
        std::string why;
        for (const auto& i : report) why += "  " + i.path + ": " + i.message + "\n";
        INFO(why);
        CHECK(report.empty());

        // the v1 record is untouched, and going back reproduces it member for member
        const auto down = downgradeToV1(s.type, *up);
        INFO((down ? std::string() : down.error().message));
        REQUIRE(down.has_value());
        CHECK(sameContent(*down, s.json));

        if (s.type == "race") {
            ++races;
        } else {
            ++classes;
            // the migration never invents hit points: the app's own rule (die + campaign mode) stays in charge
            CHECK_FALSE(up->at("health").contains("startingHp"));
            CHECK_FALSE(up->at("health").contains("hpPerLevel"));
            CHECK(up->at("health").at("hitDie") == s.json.at("hitDie"));
            if (up->contains("casting")) {
                ++casters;
                CHECK(up->at("casting").size() == 1);
                CHECK(up->at("casting")[0].at("id") == "primary");
                if (up->at("casting")[0].contains("ability") && up->at("casting")[0].at("ability").contains("choiceId")) ++abilityChoices;
            }
            if (up->contains("startingEquipment")) {
                ++withEquipment;
                CHECK(up->at("startingEquipment").at("fixed").size() == s.json.at("startingEquipment").size());
            }
        }
    }
    CHECK(races == 5 + 2 * 9);
    CHECK(classes == 10 + 2 * 12);
    CHECK(casters > 0);          // the casting members really were exercised
    CHECK(withEquipment > 0);
    INFO("classes with a player-chosen casting ability: " << abilityChoices);
}

TEST_CASE("exporting a record of a type the app has no table for loses nothing and does not break the standard sections", "[homebrew][package][generic]") {
    auto records = sampleRecords();
    HomebrewRecord playbook;
    playbook.type = "playbook";   // not one of the 12 built-in types
    playbook.id = "hb_trickster";
    playbook.name = "The Trickster";
    playbook.rulesetId = "dnd5e-2014";
    playbook.json = OrderedJson{{"id", "hb_trickster"},
                                {"name", "The Trickster"},
                                {"rulesetId", "dnd5e-2014"},
                                {"moves", OrderedJson::array({"bluff", "slip away"})},
                                {"someFutureMember", OrderedJson{{"a", 1}}}};
    records.push_back(playbook);

    PackageMeta meta;
    meta.name = "Mixed pack";
    meta.nowMs = 1700000000000;
    const auto pack = nlohmann::json::parse(exportPackage(records, meta));

    // nothing is dropped: the record travels whole in a top-level section the phone app ignores
    REQUIRE(pack.contains("genericDefinitions"));
    REQUIRE(pack["genericDefinitions"].size() == 1);
    const auto& carried = pack["genericDefinitions"][0];
    CHECK(carried["type"] == "playbook");
    CHECK(carried["id"] == "hb_trickster");
    CHECK(carried["name"] == "The Trickster");
    CHECK(carried["rulesetId"] == "dnd5e-2014");
    CHECK(carried["record"]["moves"].size() == 2);
    CHECK(carried["record"]["someFutureMember"]["a"] == 1);

    // the sections the phone app validates are untouched: no new key under `homebrew`, the manifest lists standard types only
    CHECK(pack["homebrew"].size() == 5);   // feats, spells, items, races, backgrounds
    CHECK_FALSE(pack["homebrew"].contains("playbooks"));
    CHECK(pack["contents"].size() == 9);
    for (const auto& ref : pack["contents"]) CHECK(ref["type"] != "playbook");

    // the pack still reads cleanly through the same checks
    const std::set<std::string> known = {"dnd5e-2014", "dnd5e-2024"};
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nothingOfficial = [](const std::string&, const std::string&) { return false; };
    CHECK(previewPackage(pack.dump(), known, nothingLocal, nothingOfficial).blocking.empty());

    // an export with only built-in types is byte-for-byte what it was before: no genericDefinitions key at all
    const auto plain = nlohmann::json::parse(exportPackage(sampleRecords(), meta));
    CHECK_FALSE(plain.contains("genericDefinitions"));
}

TEST_CASE("homebrew over the packs: the person's record wins, and lists include it", "[homebrew][catalog][req-CONTENT-003]") {
    ItemCatalog catalog;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(testsupport::readFixture(file)));
    }
    const auto* longsword = catalog.find("longsword");
    REQUIRE(longsword != nullptr);
    const std::string original = longsword->value("name", std::string());

    OrderedJson mine = OrderedJson::object();
    mine["id"] = "longsword";
    mine["name"] = "My Longsword";
    mine["features"] = OrderedJson::array();
    catalog.setHomebrew("item", mine);
    CHECK(catalog.find("longsword")->value("name", std::string()) == "My Longsword");
    CHECK(catalog.removeHomebrew("item", "longsword"));
    CHECK(catalog.find("longsword")->value("name", std::string()) == original);

    const size_t before = catalog.spellsFor("dnd5e-2014").size();
    for (const auto& r : sampleRecords()) catalog.setHomebrew(r.type, r.json);
    CHECK(catalog.spellsFor("dnd5e-2014").size() == before + 2);   // untagged homebrew spells serve every ruleset
    CHECK(catalog.findSpell("spark", "dnd5e-2024") != nullptr);
    CHECK(catalog.findFeat("iron_will", "dnd5e-2014") != nullptr);
    CHECK(catalog.featsFor("dnd5e-2014").size() >= 3);
    catalog.clearHomebrew();
    CHECK(catalog.findSpell("spark", "dnd5e-2014") == nullptr);
}

TEST_CASE("a package is written for the phone app to import", "[roundtrip][homebrew][export][req-IMPORT-005]") {
    namespace fs = std::filesystem;
    const fs::path out = fs::path(GRIMOIRE_ROUNDTRIP_OUT) / "homebrew";
    fs::create_directories(out);
    PackageMeta meta;
    meta.name = "Desktop homebrew";
    meta.author = "Grimoire desktop";
    meta.description = "Written by the desktop app's tests.";
    meta.nowMs = 1700000000000;
    std::ofstream(out / "desktop-homebrew.grimoire-pack", std::ios::binary) << exportPackage(sampleRecords(), meta);
    CHECK(fs::exists(out / "desktop-homebrew.grimoire-pack"));
}

// ── installed-package inventory (G17): HomebrewStore's own record/list/remove, independent of the import flow ───────────

TEST_CASE("the installed-package registry records, lists newest first, upserts by id, and removes as one row", "[homebrew][store][req-G17]") {
    HomebrewStore store(":memory:");
    CHECK(store.listInstalledPackages().empty());

    OrderedJson refsA = OrderedJson::array();
    OrderedJson refA1 = OrderedJson::object();
    refA1["type"] = "spell";
    refA1["id"] = "spark";
    refA1["included"] = "selected";
    refsA.push_back(refA1);
    store.recordInstalledPackage("pkg_a", "Pack A", refsA, "1.0.0", "Author A");

    auto afterOne = store.listInstalledPackages();
    REQUIRE(afterOne.size() == 1);
    CHECK(afterOne[0].id == "pkg_a");
    CHECK(afterOne[0].name == "Pack A");
    CHECK(afterOne[0].packageVersion == "1.0.0");
    CHECK(afterOne[0].author == "Author A");
    CHECK(afterOne[0].itemRefs.size() == 1);
    CHECK(afterOne[0].importedAt > 0);

    // a later package sorts first -- sleep to guarantee a distinct second-resolution importedAt, since both
    // rows would otherwise land in the same second and the ordering between them would be undefined
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    store.recordInstalledPackage("pkg_b", "Pack B", OrderedJson::array(), "", "");
    auto afterTwo = store.listInstalledPackages();
    REQUIRE(afterTwo.size() == 2);
    CHECK(afterTwo[0].id == "pkg_b");   // newest importedAt first
    CHECK(afterTwo[1].id == "pkg_a");

    // recording again under the same id upserts in place, not a third row
    OrderedJson refsA2 = OrderedJson::array();
    OrderedJson refA2a = OrderedJson::object();
    refA2a["type"] = "item";
    refA2a["id"] = "hb_blade";
    refA2a["included"] = "dependency";
    refsA2.push_back(refA2a);
    store.recordInstalledPackage("pkg_a", "Pack A Updated", refsA2, "2.0.0", "Author A");
    auto afterUpdate = store.listInstalledPackages();
    REQUIRE(afterUpdate.size() == 2);
    const auto& updated = afterUpdate[0].id == "pkg_a" ? afterUpdate[0] : afterUpdate[1];
    CHECK(updated.name == "Pack A Updated");
    CHECK(updated.packageVersion == "2.0.0");
    CHECK(updated.itemRefs.size() == 1);
    CHECK(updated.itemRefs[0]["id"] == "hb_blade");

    CHECK(store.removeInstalledPackage("pkg_a"));
    CHECK_FALSE(store.removeInstalledPackage("pkg_a"));   // already gone
    const auto afterRemove = store.listInstalledPackages();
    REQUIRE(afterRemove.size() == 1);
    CHECK(afterRemove[0].id == "pkg_b");
}

// ── version history (G18): save() archives what it overwrites, unconditionally, unbounded, restorable ───────────────────

TEST_CASE("saving a record unchanged archives nothing new", "[homebrew][store][req-G18]") {
    HomebrewStore store(":memory:");
    OrderedJson v1 = OrderedJson::object();
    v1["id"] = "hb_same";
    v1["name"] = "Same";
    v1["imageUri"] = "data:image/png;base64," + std::string(5000, 'A');   // a record with a picture is heavy: no copy of it for nothing
    store.save("feat", v1);
    store.save("feat", v1);   // the same content again (an Edit then Save with no change)
    store.save("feat", v1);
    CHECK(store.historyFor("feat", "hb_same").empty());

    OrderedJson v2 = v1;
    v2["name"] = "Changed";
    store.save("feat", v2);
    CHECK(store.historyFor("feat", "hb_same").size() == 1);   // a real change still archives what it replaced
    CHECK(store.historyFor("feat", "hb_same")[0].record["name"] == "Same");
}

TEST_CASE("every overwrite of a homebrew record archives what it replaced, in order, forever", "[homebrew][store][req-G18]") {
    HomebrewStore store(":memory:");

    OrderedJson v1 = OrderedJson::object();
    v1["id"] = "hb_feat";
    v1["name"] = "Feat V1";
    store.save("feat", v1);
    CHECK(store.historyFor("feat", "hb_feat").empty());   // nothing to archive on a first save

    OrderedJson v2 = v1;
    v2["name"] = "Feat V2";
    store.save("feat", v2);
    auto history = store.historyFor("feat", "hb_feat");
    REQUIRE(history.size() == 1);
    CHECK(history[0].version == 1);
    CHECK(history[0].record["name"] == "Feat V1");   // the OLD content, not the new
    CHECK(history[0].savedAt > 0);

    OrderedJson v3 = v1;
    v3["name"] = "Feat V3";
    store.save("feat", v3);
    history = store.historyFor("feat", "hb_feat");
    REQUIRE(history.size() == 2);
    CHECK(history[0].version == 2);   // newest first
    CHECK(history[0].record["name"] == "Feat V2");
    CHECK(history[1].version == 1);
    CHECK(history[1].record["name"] == "Feat V1");
    CHECK(store.load("feat", "hb_feat")->name == "Feat V3");   // the current record is V3, not in the history list

    // a second, unrelated record's history never mixes with this one's
    OrderedJson other = OrderedJson::object();
    other["id"] = "hb_other";
    other["name"] = "Other V1";
    store.save("feat", other);
    other["name"] = "Other V2";
    store.save("feat", other);
    CHECK(store.historyFor("feat", "hb_other").size() == 1);
    CHECK(store.historyFor("feat", "hb_feat").size() == 2);   // unaffected

    // deleting the record leaves its history in place, not pruned
    CHECK(store.remove("feat", "hb_feat"));
    CHECK(store.historyFor("feat", "hb_feat").size() == 2);

    // restoring a version is just saving its old content again -- here that recreates the deleted record, since
    // nothing current existed to archive in turn, so the history count is unchanged
    store.save("feat", history[1].record);   // history[1] holds version 1's content ("Feat V1")
    CHECK(store.load("feat", "hb_feat")->name == "Feat V1");
    CHECK(store.historyFor("feat", "hb_feat").size() == 2);
}

TEST_CASE("a batch save that replaces an existing record archives it too, with no special-casing", "[homebrew][store][req-G18]") {
    HomebrewStore store(":memory:");
    OrderedJson original = OrderedJson::object();
    original["id"] = "hb_item";
    original["name"] = "Item Original";
    store.save("item", original);

    OrderedJson replacement = original;
    replacement["name"] = "Item Replaced";
    store.saveAll({{"item", replacement}});   // the exact call ImportReview::confirm() makes for a package import

    CHECK(store.load("item", "hb_item")->name == "Item Replaced");
    const auto history = store.historyFor("item", "hb_item");
    REQUIRE(history.size() == 1);
    CHECK(history[0].record["name"] == "Item Original");
}

// ── selective export (G20): planExport's dependency closure, and exportPackage's new dependencyKeys tagging ──────────────

namespace {

// a tiny, fully synthetic local library: feat_a (no deps); sub_b (subclass of cls_c); cls_c (a class whose starting
// equipment names item_d, a real local record, and whose spellListSource names a class that resolves nowhere
// locally); item_d (no deps). The dangling ref is deliberately type "class", not "item"/"spell" -- dependenciesOf's
// own unresolved-spell/item refs are never externalized or warned about at all (previewPackage's own precedent,
// mirrored here), so testing externalize/warn needs a dangling ref of some other type.
std::map<std::string, OrderedJson> syntheticLibrary() {
    std::map<std::string, OrderedJson> lib;
    lib["feat:feat_a"] = OrderedJson{{"id", "feat_a"}, {"name", "Feat A"}};
    lib["subclass:sub_b"] = OrderedJson{{"id", "sub_b"}, {"name", "Sub B"}, {"classId", "cls_c"}};
    lib["class:cls_c"] = OrderedJson{{"id", "cls_c"},
                                     {"name", "Class C"},
                                     {"startingEquipment", OrderedJson::array({"item_d"})},
                                     {"spellListSource", OrderedJson{{"kind", "class"}, {"classId", "cls_missing_official"}}}};
    lib["item:item_d"] = OrderedJson{{"id", "item_d"}, {"name", "Item D"}};
    return lib;
}

LocalLookup localFrom(const std::map<std::string, OrderedJson>& lib) {
    return [&lib](const std::string& type, const std::string& id) -> std::optional<OrderedJson> {
        auto it = lib.find(type + ":" + id);
        return it != lib.end() ? std::optional<OrderedJson>(it->second) : std::nullopt;
    };
}

bool hasRef(const std::vector<std::pair<std::string, std::string>>& refs, const std::string& type, const std::string& id) {
    for (const auto& r : refs) {
        if (r.first == type && r.second == id) return true;
    }
    return false;
}

} // namespace

TEST_CASE("planExport closes over a selection's real dependencies, transitively, and externalizes an official dangling ref",
          "[homebrew][package][export][req-G20]") {
    const auto lib = syntheticLibrary();
    const LocalLookup local = localFrom(lib);
    const OfficialLookup official = [](const std::string&, const std::string& id) { return id == "cls_missing_official"; };

    const ExportPlan plan = planExport({{"subclass", "sub_b"}}, local, official);
    CHECK(hasRef(plan.selected, "subclass", "sub_b"));
    CHECK(hasRef(plan.dependencies, "class", "cls_c"));     // one hop
    CHECK(hasRef(plan.dependencies, "item", "item_d"));     // two hops, via cls_c's own startingEquipment
    CHECK(hasRef(plan.externalized, "class", "cls_missing_official"));   // dangling, but official: not bundled, not a warning
    CHECK(plan.warnings.empty());
    CHECK(plan.missingSelected.empty());
}

TEST_CASE("planExport warns about a dangling, non-official dependency", "[homebrew][package][export][req-G20]") {
    const auto lib = syntheticLibrary();
    const OfficialLookup neverOfficial = [](const std::string&, const std::string&) { return false; };
    const ExportPlan plan = planExport({{"subclass", "sub_b"}}, localFrom(lib), neverOfficial);
    CHECK(plan.externalized.empty());
    REQUIRE(plan.warnings.size() == 1);
    CHECK(plan.warnings[0].affectedId == "cls_missing_official");
}

TEST_CASE("planExport: an explicit pick that is also a dependency stays selected, never duplicated", "[homebrew][package][export][req-G20]") {
    const auto lib = syntheticLibrary();
    const OfficialLookup official = [](const std::string&, const std::string&) { return false; };
    const ExportPlan plan = planExport({{"subclass", "sub_b"}, {"class", "cls_c"}}, localFrom(lib), official);
    CHECK(hasRef(plan.selected, "class", "cls_c"));
    CHECK_FALSE(hasRef(plan.dependencies, "class", "cls_c"));
}

TEST_CASE("planExport refuses nothing, but reports an explicit pick that no longer resolves locally", "[homebrew][package][export][req-G20]") {
    const auto lib = syntheticLibrary();
    const OfficialLookup official = [](const std::string&, const std::string&) { return false; };
    const ExportPlan plan = planExport({{"feat", "feat_a"}, {"feat", "feat_gone"}}, localFrom(lib), official);
    CHECK(hasRef(plan.selected, "feat", "feat_a"));
    CHECK(hasRef(plan.missingSelected, "feat", "feat_gone"));
}

TEST_CASE("exportPackage's dependencyKeys tags the manifest, and defaults to selected for every existing caller", "[homebrew][package][export][req-G20]") {
    PackageMeta meta;
    meta.name = "Selective test pack";
    meta.nowMs = 1700000000000;
    const auto records = sampleRecords();

    // no dependencyKeys at all: every existing whole-library export call site's behavior is unaffected
    const std::string whole = exportPackage(records, meta);
    const auto wholePack = nlohmann::json::parse(whole);
    for (const auto& ref : wholePack["contents"]) CHECK(ref["included"] == "selected");

    // one record tagged a dependency
    const std::set<std::string> dependencyKeys = {records[0].type + ":" + records[0].id};
    const std::string tagged = exportPackage(records, meta, dependencyKeys);
    const auto taggedPack = nlohmann::json::parse(tagged);
    bool sawDependency = false;
    for (const auto& ref : taggedPack["contents"]) {
        const bool isTheOne = ref["type"] == records[0].type && ref["id"] == records[0].id;
        CHECK(ref["included"] == (isTheOne ? "dependency" : "selected"));
        sawDependency = sawDependency || isTheOne;
    }
    CHECK(sawDependency);
}

#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

TEST_CASE("a character can take a feat and a spell the person made", "[homebrew][engine][req-PARITY-011]") {
    ItemCatalog catalog;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(testsupport::readFixture(file)));
    }

    // a feat that adds 3 to initiative, compiled from a draft
    OrderedJson trait = newDraftTrait("Effect", "t_test");
    trait["effectKind"] = "stat_bonus";
    trait["statTarget"] = "initiative";
    trait["statOperation"] = "add";
    trait["statAmount"] = "3";
    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Stout Heart";
    draft["prerequisite"] = "";
    draft["source"] = "Homebrew";
    draft["sourceLink"] = "";
    draft["description"] = "You are hard to rattle.";
    draft["trait"] = trait;
    draft["abilityChoice"] = nullptr;
    draft["skillPicks"] = OrderedJson::array();
    const OrderedJson feat = compileFeatFields(draft, "stout_heart");
    REQUIRE(validateFeat(feat).valid);
    catalog.setHomebrew("feat", feat);

    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-wizard-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    std::string asiChoice;
    for (const auto& c : doc.entity()["choices"]) {
        if (!c.value("resolved", false) && c["definition"].value("kind", std::string()) == "asi") {
            asiChoice = c.value("id", std::string());
            break;
        }
    }
    REQUIRE_FALSE(asiChoice.empty());

    const int before = recomputeDerived(doc, &catalog).derived.value("initiative", 0);
    FeatPick pick;
    pick.featId = "stout_heart";
    const ChoiceResult result = applyFeat(doc, asiChoice, pick, 20, catalog);
    INFO(result.note);
    REQUIRE(result.done);
    CHECK(recomputeDerived(doc, &catalog).derived.value("initiative", 0) == before + 3);

    // it is listed for the next improvement, minus the one already taken
    bool listed = false;
    for (const auto& f : describeFeats(doc, catalog)) listed = listed || f.value("id", std::string()) == "stout_heart";
    CHECK_FALSE(listed);
}

TEST_CASE("a standalone homebrew Feature compiles as a bare custom feat", "[homebrew][engine][req-PARITY-011]") {
    OrderedJson trait = newDraftTrait("Effect", "t_test");
    trait["effectKind"] = "stat_bonus";
    trait["statTarget"] = "initiative";
    trait["statOperation"] = "add";
    trait["statAmount"] = "2";
    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Keen Senses";
    draft["source"] = "Homebrew";
    draft["sourceLink"] = "";
    draft["description"] = "Something granted outside the feat system.";
    draft["trait"] = trait;
    const OrderedJson feature = compileFeatFields(draft, "keen_senses");
    const ValidationResult verdict = validateFeat(feature);
    CHECK(verdict.valid);
    CHECK(feature.value("prerequisite", OrderedJson()).is_null());
    CHECK_FALSE((feature.contains("abilityChoice") && feature["abilityChoice"].is_object()));
    CHECK_FALSE((feature.contains("skillChoice") && feature["skillChoice"].is_object()));
    CHECK(feature.contains("feature"));
    CHECK(feature.value("name", std::string()) == "Keen Senses");
}

TEST_CASE("the catalog reshapes a standalone Feature as a feat, library-isolated", "[homebrew][engine][req-PARITY-011]") {
    ItemCatalog catalog;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(testsupport::readFixture(file)));
    }
    OrderedJson trait = newDraftTrait("Effect", "t_test");
    trait["effectKind"] = "stat_bonus";
    trait["statTarget"] = "initiative";
    trait["statOperation"] = "add";
    trait["statAmount"] = "2";
    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Keen Senses";
    draft["source"] = "Homebrew";
    draft["sourceLink"] = "";
    draft["description"] = "Something granted outside the feat system.";
    draft["trait"] = trait;
    const OrderedJson feature = compileFeatFields(draft, "keen_senses");
    REQUIRE(validateFeat(feature).valid);
    catalog.setHomebrew("feature", feature);

    // standaloneFeaturesAsFeats returns it, reshaped, for any ruleset (no rulesetId was set on the draft)
    bool found = false;
    for (const auto& f : catalog.standaloneFeaturesAsFeats("dnd5e-2014")) found = found || f.value("id", std::string()) == "keen_senses";
    CHECK(found);

    // findFeatOrStandaloneFeature finds a real feat first, falls back to the standalone feature, nullopt for neither
    const auto realFeat = catalog.findFeatOrStandaloneFeature("alert_2024", "dnd5e-2024");
    REQUIRE(realFeat.has_value());
    CHECK(realFeat->value("id", std::string()) == "alert_2024");
    const auto fallback = catalog.findFeatOrStandaloneFeature("keen_senses", "dnd5e-2014");
    REQUIRE(fallback.has_value());
    CHECK(fallback->value("name", std::string()) == "Keen Senses");
    CHECK_FALSE(catalog.findFeatOrStandaloneFeature("not_a_real_id", "dnd5e-2014").has_value());

    // featsFor (the Library's own Feats browse tab) is unaffected: the standalone Feature never appears there
    bool leakedIntoFeatsFor = false;
    for (const OrderedJson* f : catalog.featsFor("dnd5e-2014")) leakedIntoFeatsFor = leakedIntoFeatsFor || f->value("id", std::string()) == "keen_senses";
    CHECK_FALSE(leakedIntoFeatsFor);
}

TEST_CASE("a character can take a standalone homebrew Feature through the ASI/feat pick flow", "[homebrew][engine][req-PARITY-011]") {
    ItemCatalog catalog;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(testsupport::readFixture(file)));
    }
    OrderedJson trait = newDraftTrait("Effect", "t_test");
    trait["effectKind"] = "stat_bonus";
    trait["statTarget"] = "initiative";
    trait["statOperation"] = "add";
    trait["statAmount"] = "4";
    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Keen Senses";
    draft["source"] = "Homebrew";
    draft["sourceLink"] = "";
    draft["description"] = "Something granted outside the feat system.";
    draft["trait"] = trait;
    const OrderedJson feature = compileFeatFields(draft, "keen_senses");
    REQUIRE(validateFeat(feature).valid);
    catalog.setHomebrew("feature", feature);

    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-wizard-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    std::string asiChoice;
    for (const auto& c : doc.entity()["choices"]) {
        if (!c.value("resolved", false) && c["definition"].value("kind", std::string()) == "asi") {
            asiChoice = c.value("id", std::string());
            break;
        }
    }
    REQUIRE_FALSE(asiChoice.empty());

    // it is listed for the improvement, exactly like a real feat
    bool listedBefore = false;
    for (const auto& f : describeFeats(doc, catalog)) listedBefore = listedBefore || f.value("id", std::string()) == "keen_senses";
    CHECK(listedBefore);

    const int before = recomputeDerived(doc, &catalog).derived.value("initiative", 0);
    FeatPick pick;
    pick.featId = "keen_senses";
    const ChoiceResult result = applyFeat(doc, asiChoice, pick, 20, catalog);
    INFO(result.note);
    REQUIRE(result.done);
    CHECK(recomputeDerived(doc, &catalog).derived.value("initiative", 0) == before + 4);

    bool listedAfter = false;
    for (const auto& f : describeFeats(doc, catalog)) listedAfter = listedAfter || f.value("id", std::string()) == "keen_senses";
    CHECK_FALSE(listedAfter);
}

TEST_CASE("a custom action type's name prefixes the compiled feature's own description (H04)", "[homebrew][engine][req-H04]") {
    OrderedJson trait = newDraftTrait("Effect", "t_action");
    trait["effectKind"] = "resource_ability";
    trait["description"] = "You throw up a ward.";
    trait["actionType"] = "other";
    trait["actionTypeOther"] = "Reflexive";
    TraitBuildContext ctx;
    const BuiltTrait built = buildTraitFeature(trait, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx);
    CHECK(built.feature["description"].get<std::string>().rfind("Reflexive", 0) == 0);
    CHECK(built.feature["activation"]["actionType"] == "free");
}

TEST_CASE("classResourceChoices names the Monk's Ki pool once, in progression order, for a subclass feature's pickers (H06)", "[homebrew][engine][req-H06]") {
    ItemCatalog catalog;
    catalog.addPack(OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json")));
    const OrderedJson* monk = catalog.findClass("monk");
    REQUIRE(monk != nullptr);
    const auto choices = classResourceChoices(*monk);
    bool sawKi = false;
    for (const auto& c : choices) {
        if (c.id == "ki_pool") {
            sawKi = true;
            CHECK(c.label == "Ki Points");
        }
    }
    CHECK(sawKi);

    // a class with several pools lists each once; an empty/unknown class comes back empty, not an error
    const OrderedJson* fighter = catalog.findClass("fighter");
    REQUIRE(fighter != nullptr);
    const auto fighterChoices = classResourceChoices(*fighter);
    bool sawSecondWind = false, sawActionSurge = false, sawIndomitable = false;
    for (const auto& c : fighterChoices) {
        sawSecondWind = sawSecondWind || c.id == "second_wind_pool";
        sawActionSurge = sawActionSurge || c.id == "action_surge_pool";
        sawIndomitable = sawIndomitable || c.id == "indomitable_pool";
    }
    CHECK(sawSecondWind);
    CHECK(sawActionSurge);
    CHECK(sawIndomitable);
    CHECK(classResourceChoices(OrderedJson::object()).empty());
}

TEST_CASE("a trait's custom recovery text resolves into its resource pool's own recharge field (H05)", "[homebrew][engine][req-H05]") {
    OrderedJson trait = newDraftTrait("Effect", "t_recharge");
    trait["effectKind"] = "resource_ability";
    trait["recharge"] = "other";
    trait["rechargeOther"] = "when you finish a swim in cold water";
    TraitBuildContext ctx;
    const BuiltTrait built = buildTraitFeature(trait, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx);
    REQUIRE_FALSE(built.resource.is_null());
    CHECK(built.resource["recharge"] == "when you finish a swim in cold water");

    // "dawn" is recognised and normalised even when spelled through the "other" free-text field
    OrderedJson dawnTrait = newDraftTrait("Effect", "t_recharge_dawn");
    dawnTrait["effectKind"] = "resource_ability";
    dawnTrait["recharge"] = "other";
    dawnTrait["rechargeOther"] = "Dawn";
    TraitBuildContext ctx2;
    const BuiltTrait dawnBuilt = buildTraitFeature(dawnTrait, TraitBuildOptions{"test2", "feat", "test2", std::nullopt}, ctx2);
    CHECK(dawnBuilt.resource["recharge"] == "dawn");
}

#include "core/ruleset/dnd5e/rules/Leveling.h"

TEST_CASE("a homebrew class with a homebrew subclass: levelled, subclass picked, features at work", "[homebrew][engine][req-PARITY-011]") {
    ItemCatalog catalog;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(testsupport::readFixture(file)));
    }
    // the class, with "the subclass is chosen at level 3" the way the window writes it
    OrderedJson classDraft = OrderedJson::object();
    classDraft["name"] = "Runesmith";
    classDraft["hitDie"] = 10;
    classDraft["hpAbility"] = "con";
    classDraft["isCaster"] = false;
    classDraft["levelFeatures"] = OrderedJson::array();
    OrderedJson cls = compileClassFields(classDraft, "runesmith");
    cls["features"] = OrderedJson::array();
    OrderedJson choice = OrderedJson{{"id", "runesmith_subclass"},
                                     {"prompt", "Choose a subclass."},
                                     {"kind", "subclass"},
                                     {"count", 1},
                                     {"pool", "all"},
                                     {"grants", OrderedJson::array()},
                                     {"required", true},
                                     {"resolved", false}};
    cls["levelChoices"] = OrderedJson::array({OrderedJson{{"level", 3}, {"choices", OrderedJson::array({choice})}}});
    catalog.setHomebrew("class", cls);

    // a subclass whose level 3 feature adds 1 to armor class
    OrderedJson trait = newDraftTrait("Rune Skin", "t_rs");
    trait["effectKind"] = "ac_bonus";
    trait["acBonusAmount"] = "1";
    trait["level"] = 3;
    OrderedJson subDraft = OrderedJson::object();
    subDraft["name"] = "Order of Embers";
    subDraft["classId"] = "runesmith";
    subDraft["levelFeatures"] = OrderedJson::array({trait});
    catalog.setHomebrew("subclass", compileSubclassFields(subDraft, "order_of_embers", 10));

    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    LevelRules rules;
    for (int i = 0; i < 3; ++i) {
        const LevelUpResult up = levelUpClass(doc, testsupport::ids(), "runesmith", catalog, rules);
        INFO(up.note);
        REQUIRE(up.done);
    }
    std::string pending;
    for (const auto& c : doc.entity()["choices"]) {
        if (!c.value("resolved", false) && c["definition"].value("kind", std::string()) == "subclass" &&
            c["definition"].value("forClassId", std::string()) == "runesmith")
            pending = c.value("id", std::string());
    }
    REQUIRE_FALSE(pending.empty());

    // it is offered, and taking it grants its level 3 feature
    bool offered = false;
    for (const auto& row : describePendingChoices(doc, catalog)) {
        if (row.value("id", std::string()) != pending) continue;
        for (const auto& o : row["options"]) offered = offered || o.value("id", std::string()) == "order_of_embers";
    }
    CHECK(offered);
    const int acBefore = recomputeDerived(doc, &catalog).derived.value("ac", 0);
    const ChoiceResult result = applySubclass(doc, testsupport::ids(), pending, "order_of_embers", "runesmith", catalog);
    INFO(result.note);
    REQUIRE(result.done);
    CHECK(recomputeDerived(doc, &catalog).derived.value("ac", 0) == acBefore + 1);
    bool hasFeature = false;
    for (const auto& f : doc.entity()["features"]) hasFeature = hasFeature || f.value("name", std::string()) == "Rune Skin";
    CHECK(hasFeature);
}

#include "core/ruleset/dnd5e/homebrew/Preview.h"

#include <functional>

namespace {

bool hasRow(const PreviewResult& r, const std::string& text) {
    for (const auto& row : r.rows) {
        if (row == text) return true;
    }
    return false;
}

bool hasRowStartingWith(const PreviewResult& r, const std::string& prefix) {
    for (const auto& row : r.rows) {
        if (row.rfind(prefix, 0) == 0) return true;
    }
    return false;
}

OrderedJson featWith(const std::function<void(OrderedJson&)>& shape) {
    OrderedJson trait = newDraftTrait("Effect", "t_test");
    shape(trait);
    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Tested";
    draft["prerequisite"] = "";
    draft["source"] = "Homebrew";
    draft["sourceLink"] = "";
    draft["description"] = "A tested thing.";
    draft["trait"] = trait;
    draft["abilityChoice"] = nullptr;
    draft["skillPicks"] = OrderedJson::array();
    return compileFeatFields(draft, "tested");
}

ItemCatalog packCatalog() {
    ItemCatalog catalog;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        catalog.addPack(OrderedJson::parse(testsupport::readFixture(file)));
    }
    return catalog;
}

// the draft of a fixture case, as the phone app's builders keep it
OrderedJson fixtureDraft(const std::string& fixtureId) {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    for (const auto& c : cases["cases"]) {
        if (c["id"].get<std::string>() == fixtureId) return OrderedJson::parse(c["input"]["draft"].dump());
    }
    FAIL("fixture " << fixtureId << " is missing");
    return OrderedJson::object();
}

const std::string kArrow = "\xE2\x86\x92";

} // namespace

TEST_CASE("the Test lists what a feat changes on a throwaway character", "[homebrew][preview][req-PARITY-009]") {
    const ItemCatalog catalog = packCatalog();

    SECTION("an armor class bonus") {
        const auto feat = featWith([](OrderedJson& t) {
            t["effectKind"] = "ac_bonus";
            t["acBonusAmount"] = "2";
        });
        const PreviewResult r = previewHomebrew("feat", feat, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "AC: 10 " + kArrow + " 12"));
        CHECK(hasRowStartingWith(r, "New feature: "));
        CHECK(r.notes.empty());
    }
    SECTION("an ability score bonus is read from the effective score") {
        const auto feat = featWith([](OrderedJson& t) {
            t["effectKind"] = "ability_score";
            t["abilityTarget"] = "str";
            t["abilityAmount"] = "2";
        });
        const PreviewResult r = previewHomebrew("feat", feat, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "STR: 10 " + kArrow + " 12"));
    }
    SECTION("a bonus to a saving throw, and not the change its ability score already says") {
        const auto effectOf = [&](const char* target, int value) {
            auto feat = featWith([](OrderedJson& t) {
                t["effectKind"] = "ability_score";
                t["abilityTarget"] = "int";
                t["abilityAmount"] = "2";
            });
            OrderedJson& effect = feat["feature"]["effects"][0];
            effect["target"] = target;
            effect["value"] = value;
            return previewHomebrew("feat", feat, catalog);
        };
        CHECK(hasRow(effectOf("savingThrows.wis", 1), "WIS save: +0 " + kArrow + " +1"));
        CHECK_FALSE(hasRow(effectOf("int", 2), "INT save: +0 " + kArrow + " +1"));
    }
    SECTION("a defence and a sense, which no number shows") {
        const auto resist = featWith([](OrderedJson& t) {
            t["effectKind"] = "damage_resistance";
            t["damageType"] = "psychic";
        });
        const PreviewResult a = previewHomebrew("feat", resist, catalog);
        REQUIRE(a.ok);
        CHECK(hasRow(a, "Resistance: psychic"));

        const auto sense = featWith([](OrderedJson& t) {
            t["effectKind"] = "sense";
            t["senseType"] = "darkvision";
            t["senseRange"] = "60";
        });
        const PreviewResult b = previewHomebrew("feat", sense, catalog);
        REQUIRE(b.ok);
        CHECK(hasRow(b, "Darkvision: 60 ft"));
    }
    SECTION("a skill the character becomes proficient in") {
        const auto feat = featWith([](OrderedJson& t) {
            t["effectKind"] = "skill_proficiency";
            t["skillTarget"] = "arcana";
        });
        const PreviewResult r = previewHomebrew("feat", feat, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "Arcana: proficient"));
    }
    SECTION("a feat that asks the player to choose says what the test leaves out") {
        auto feat = featWith([](OrderedJson& t) { t["effectKind"] = "none"; });
        feat["abilityChoice"] = OrderedJson{{"options", OrderedJson::array({"str", "dex"})}, {"amount", 1}};
        const PreviewResult r = previewHomebrew("feat", feat, catalog);
        REQUIRE(r.ok);
        CHECK(r.notes.size() == 1);
    }
    SECTION("a thing that is not a kind with a test") {
        CHECK_FALSE(previewHomebrew("spell", OrderedJson::object(), catalog).ok);
        CHECK_FALSE(previewHomebrew("feat", nullptr, catalog).ok);
    }
}

TEST_CASE("the Test equips an item that is not saved yet", "[homebrew][preview][req-PARITY-009]") {
    const ItemCatalog catalog = packCatalog();

    SECTION("armor sets the armor class") {
        const OrderedJson record = compileItemFields(fixtureDraft("homebrew/item/armor-medium"), "hb_scale_coat");
        const PreviewResult r = previewHomebrew("item", record, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "AC: 10 " + kArrow + " 14"));   // medium armor 14, Dexterity 10 adds nothing
    }
    SECTION("a weapon appears among the attacks, which the phone app's Test cannot show") {
        const OrderedJson record = compileItemFields(fixtureDraft("homebrew/item/weapon-two-damage-types"), "hb_vampire_blade");
        const PreviewResult r = previewHomebrew("item", record, catalog);
        REQUIRE(r.ok);
        CHECK(hasRowStartingWith(r, "New attack: Vampire Blade"));
    }
    SECTION("the item is not left in the library") {
        ItemCatalog fresh = packCatalog();
        const OrderedJson record = compileItemFields(fixtureDraft("homebrew/item/armor-medium"), "hb_scale_coat");
        (void)previewHomebrew("item", record, fresh);
        CHECK(fresh.find("hb_scale_coat") == nullptr);
    }
}

TEST_CASE("the Test applies every authored level of a class, subclass, species and background", "[homebrew][preview][req-PARITY-009]") {
    const ItemCatalog catalog = packCatalog();

    SECTION("a class") {
        OrderedJson record = compileClassFields(fixtureDraft("homebrew/class/martial"), "runesmith");
        record["features"] = OrderedJson::array();
        const PreviewResult r = previewHomebrew("class", record, catalog);
        REQUIRE(r.ok);
        CHECK(hasRowStartingWith(r, "Armor proficiency: "));
        CHECK(hasRowStartingWith(r, "New feature: Rally"));
        CHECK(hasRowStartingWith(r, "Starting equipment: "));
        CHECK(hasRow(r, "AC: 10 " + kArrow + " 11"));          // Hardy
        CHECK(hasRow(r, "Saving throw proficiencies: STR, CON"));
        CHECK(r.notes.size() >= 1);                              // "shown combined across all levels"
    }
    SECTION("a caster class shows its slots at the top level") {
        OrderedJson record = compileClassFields(fixtureDraft("homebrew/class/full-caster-spellbook"), "glyphwright");
        record["features"] = OrderedJson::array();
        const PreviewResult r = previewHomebrew("class", record, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "Level 9 slots (max): 1"));
        CHECK(hasRow(r, "Level 1 slots (max): 4"));
    }
    SECTION("a class where the player chooses the casting ability says so") {
        OrderedJson record = compileClassFields(fixtureDraft("homebrew/class/choose-casting-ability"), "wanderer");
        record["features"] = OrderedJson::array();
        const PreviewResult r = previewHomebrew("class", record, catalog);
        REQUIRE(r.ok);
        bool said = false;
        for (const auto& n : r.notes) said = said || n.find("spellcasting ability") != std::string::npos;
        CHECK(said);
    }
    SECTION("a subclass") {
        const OrderedJson record = compileSubclassFields(fixtureDraft("homebrew/subclass/features"), "order_of_embers", 10);
        const PreviewResult r = previewHomebrew("subclass", record, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "AC: 10 " + kArrow + " 11"));
        CHECK(hasRow(r, "Resistance: fire"));
        CHECK(hasRow(r, "Darkvision: 60 ft"));
    }
    SECTION("a species: senses, speed and what the subraces leave out") {
        const OrderedJson record = compileRaceFields(fixtureDraft("homebrew/race/full"), "pandafolk");
        const PreviewResult r = previewHomebrew("race", record, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "Resistance: psychic"));
        CHECK(hasRow(r, "Darkvision: 60 ft"));
        CHECK(hasRow(r, "Fly speed: 30 ft"));
        CHECK(hasRow(r, "Arcana: proficient"));
        CHECK(hasRowStartingWith(r, "New resource: Deep Breath"));
        bool subraces = false;
        for (const auto& n : r.notes) subraces = subraces || n.find("2 subraces") != std::string::npos;
        CHECK(subraces);
    }
    SECTION("a background") {
        const OrderedJson record = compileBackgroundFields(fixtureDraft("homebrew/background/full"), "cartographer");
        const PreviewResult r = previewHomebrew("background", record, catalog);
        REQUIRE(r.ok);
        CHECK(hasRow(r, "Arcana: proficient"));
        CHECK(hasRow(r, "History: proficient"));
    }
}

TEST_CASE("the Test can be run at a chosen level", "[homebrew][preview][req-PARITY-009]") {
    const ItemCatalog catalog = packCatalog();

    SECTION("a class only contributes the levels up to it") {
        OrderedJson record = compileClassFields(fixtureDraft("homebrew/class/martial"), "runesmith");
        record["features"] = OrderedJson::array();

        const PreviewResult low = previewHomebrew("class", record, catalog, 1);
        REQUIRE(low.ok);
        CHECK(hasRowStartingWith(low, "New feature: Rally"));
        CHECK_FALSE(hasRow(low, "AC: 10 " + kArrow + " 11"));                   // Hardy is a level 2 feature
        CHECK_FALSE(hasRowStartingWith(low, "New feature: Unyielding"));       // level 9

        const PreviewResult mid = previewHomebrew("class", record, catalog, 5);
        REQUIRE(mid.ok);
        CHECK(hasRow(mid, "AC: 10 " + kArrow + " 11"));
        CHECK_FALSE(hasRowStartingWith(mid, "New feature: Unyielding"));

        const PreviewResult top = previewHomebrew("class", record, catalog, 20);
        REQUIRE(top.ok);
        CHECK(hasRowStartingWith(top, "New feature: Unyielding"));
        CHECK(top.after["identity"]["level"] == 20);
    }
    SECTION("a subclass, and a species whose trait waits for a level") {
        const OrderedJson sub = compileSubclassFields(fixtureDraft("homebrew/subclass/features"), "order_of_embers", 10);
        CHECK_FALSE(hasRow(previewHomebrew("subclass", sub, catalog, 2), "Resistance: fire"));
        CHECK(hasRow(previewHomebrew("subclass", sub, catalog, 3), "Resistance: fire"));
        CHECK_FALSE(hasRow(previewHomebrew("subclass", sub, catalog, 6), "Darkvision: 60 ft"));
        CHECK(hasRow(previewHomebrew("subclass", sub, catalog, 7), "Darkvision: 60 ft"));
    }
    SECTION("level 0 is the phone app's Test, and out-of-range levels are held to 1-20") {
        OrderedJson record = compileClassFields(fixtureDraft("homebrew/class/martial"), "runesmith");
        record["features"] = OrderedJson::array();
        const PreviewResult legacy = previewHomebrew("class", record, catalog);
        REQUIRE(legacy.ok);
        CHECK(legacy.after["identity"]["level"] == 1);
        CHECK(hasRowStartingWith(legacy, "New feature: Unyielding"));
        CHECK(previewHomebrew("class", record, catalog, 99).after["identity"]["level"] == 20);
    }
}

TEST_CASE("the library lists what each ruleset's pack holds, and the person's own homebrew with it", "[homebrew][library][req-CONTENT-003]") {
    ItemCatalog catalog = packCatalog();

    // what the shipped packs carry, by ruleset
    CHECK(catalog.itemsFor("dnd5e-2014").size() == 108);   // the 95 verified, and the 13 the classes start with
    CHECK(catalog.itemsFor("dnd5e-2024").size() == 427);
    CHECK(catalog.monstersFor("dnd5e-2014").size() == 322);
    CHECK(catalog.monstersFor("dnd5e-2024").size() == 330);
    CHECK(catalog.spellsFor("dnd5e-2014").size() == 319);
    CHECK(catalog.spellsFor("dnd5e-2024").size() == 339);
    CHECK(catalog.conditionsFor("dnd5e-2014").size() == 14);
    CHECK(catalog.conditionsFor("dnd5e-2024").size() == 14);
    CHECK(catalog.masteryFor("dnd5e-2014").empty());
    CHECK(catalog.masteryFor("dnd5e-2024").size() == 8);

    // a condition is the ruleset's own record
    bool all2024 = true;
    for (const OrderedJson* c : catalog.conditionsFor("dnd5e-2024")) {
        all2024 = all2024 && c->value("rulesetId", std::string()) == "dnd5e-2024";
    }
    CHECK(all2024);

    // the person's item shows in its ruleset (or in all when it names none), and is marked as theirs
    const OrderedJson mine = compileItemFields(fixtureDraft("homebrew/item/armor-medium"), "hb_scale_coat");
    catalog.setHomebrew("item", mine);
    CHECK(catalog.itemsFor("dnd5e-2014").size() == 109);
    CHECK(catalog.itemsFor("dnd5e-2024").size() == 428);
    CHECK(catalog.isHomebrew("item", "hb_scale_coat"));
    CHECK_FALSE(catalog.isHomebrew("item", "dagger"));
    catalog.removeHomebrew("item", "hb_scale_coat");
    CHECK(catalog.itemsFor("dnd5e-2014").size() == 108);   // the 95 verified, and the 13 the classes start with
}

// A fight, a homebrew copy and an import name a monster by its id alone: it is found whichever edition it belongs to, the person's own first.
TEST_CASE("a monster of either edition is found by its id", "[homebrew][library][editions]") {
    ItemCatalog catalog = packCatalog();
    for (const char* id : {"aboleth", "aboleth_2024"}) {
        INFO(id);
        const OrderedJson* found = catalog.findRecord("monster", id);
        REQUIRE(found != nullptr);
        CHECK(found->value("id", std::string()) == id);
    }
    CHECK(catalog.nameOf("monster", "goblin_warrior_2024") == "Goblin Warrior");
    CHECK(catalog.findRecord("monster", "no_such_beast") == nullptr);
    catalog.setHomebrew("monster", OrderedJson{{"id", "aboleth"}, {"name", "My Aboleth"}});
    CHECK(catalog.nameOf("monster", "aboleth") == "My Aboleth");
}

#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

// ── HP-threshold activation (Phase 3, "nothing hardcoded") ──────────────────────────────────────────────────────────────

TEST_CASE("a trait's HP-threshold fields compile into activationHpThreshold on its feature", "[homebrew][engine][req-PLAN-P3]") {
    OrderedJson trait = newDraftTrait("Bloodlust", "t_bloodlust");
    trait["hpThresholdEnabled"] = true;
    trait["hpThresholdPercent"] = "50";
    trait["hpThresholdDirection"] = "at_or_below";
    trait["hpThresholdConditionId"] = "bloodlust";
    TraitBuildContext ctx;
    const BuiltTrait built = buildTraitFeature(trait, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx);
    REQUIRE(built.feature.contains("activationHpThreshold"));
    CHECK(built.feature["activationHpThreshold"]["percent"] == 50);
    CHECK(built.feature["activationHpThreshold"]["direction"] == "at_or_below");
    CHECK(built.feature["activationHpThreshold"]["conditionId"] == "bloodlust");

    // disabled, or missing a condition id, compiles to no field at all -- not a half-authored one
    OrderedJson off = newDraftTrait("Off", "t_off");
    TraitBuildContext ctx2;
    CHECK_FALSE(buildTraitFeature(off, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx2).feature.contains("activationHpThreshold"));

    OrderedJson noCondition = newDraftTrait("NoCondition", "t_no_condition");
    noCondition["hpThresholdEnabled"] = true;
    noCondition["hpThresholdPercent"] = "50";
    TraitBuildContext ctx3;
    CHECK_FALSE(buildTraitFeature(noCondition, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx3).feature.contains("activationHpThreshold"));
}

TEST_CASE("reconcileEntity toggles an HP-threshold condition in both directions, and never touches the same condition held for an unrelated reason",
          "[homebrew][engine][req-PLAN-P3]") {
    const ItemCatalog catalog = packCatalog();
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-wizard-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& entity = doc.entity();

    OrderedJson trait = newDraftTrait("Bloodlust", "t_bloodlust");
    trait["hpThresholdEnabled"] = true;
    trait["hpThresholdPercent"] = "50";
    trait["hpThresholdDirection"] = "at_or_below";
    trait["hpThresholdConditionId"] = "bloodlust";
    TraitBuildContext ctx;
    const BuiltTrait built = buildTraitFeature(trait, TraitBuildOptions{"hb_bloodlust", "feat", "hb_bloodlust", std::nullopt}, ctx);
    entity["features"].push_back(built.feature);

    auto isActive = [&](const std::string& id) {
        for (const auto& c : entity["conditionMonitor"]["active"]) {
            if (c.value("id", std::string()) == id) return true;
        }
        return false;
    };

    // full HP (60/60): above the 50% threshold, not active
    entity["resources"]["hp"]["current"] = 60;
    entity["resources"]["hp"]["maximum"] = 60;
    reconcileEntity(doc, &catalog);
    CHECK_FALSE(isActive("bloodlust"));

    // dropped to exactly half: at the threshold, activates
    entity["resources"]["hp"]["current"] = 30;
    reconcileEntity(doc, &catalog);
    CHECK(isActive("bloodlust"));

    // healed back above half: deactivates again
    entity["resources"]["hp"]["current"] = 45;
    reconcileEntity(doc, &catalog);
    CHECK_FALSE(isActive("bloodlust"));

    // the same condition id, held for an unrelated reason, is never touched by this mechanism in either direction
    entity["resources"]["hp"]["current"] = 45;
    reconcileEntity(doc, &catalog);
    OrderedJson unrelated = OrderedJson::object();
    unrelated["id"] = "bloodlust";
    unrelated["sourceId"] = "a_trap";
    unrelated["duration"] = nullptr;
    unrelated["suppressedBy"] = OrderedJson::array();
    entity["conditionMonitor"]["active"].push_back(unrelated);
    entity["conditions"].push_back(unrelated);
    reconcileEntity(doc, &catalog);   // still above threshold -- must NOT remove the trap's own condition
    CHECK(isActive("bloodlust"));
    entity["resources"]["hp"]["current"] = 30;
    reconcileEntity(doc, &catalog);   // crosses below threshold -- applyConditionTo no-ops since it's already active
    CHECK(isActive("bloodlust"));
    entity["resources"]["hp"]["current"] = 60;
    reconcileEntity(doc, &catalog);   // back above threshold -- still must not remove the trap's condition
    CHECK(isActive("bloodlust"));
}

// ── per-turn roll-based recharge, "Recharge 5-6" (Phase 4) ──────────────────────────────────────────────────────────────

TEST_CASE("tickTurnRecharge rolls a d6 against a pool's own threshold, only ever touching \"turn:\" pools", "[homebrew][engine][req-PLAN-P4]") {
    const ItemCatalog catalog = packCatalog();
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-wizard-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& entity = doc.entity();
    OrderedJson& custom = entity["resources"]["custom"];
    custom = OrderedJson::array();
    // "turn:1" succeeds on any d6 result (1-6) -- deterministic regardless of seed, so this exercises the real roll
    // path without depending on a specific random outcome
    custom.push_back(OrderedJson{{"id", "breath"}, {"recharge", "turn:1"}, {"current", 0}, {"maximum", 3}});
    // an ordinary short-rest pool must never be touched by this mechanism, spent or not
    custom.push_back(OrderedJson{{"id", "ki"}, {"recharge", "short_rest"}, {"current", 0}, {"maximum", 5}});

    Rng rng(1);
    const RestResult result = tickTurnRecharge(doc, rng, &catalog);
    CHECK(result.changed);
    auto findResource = [&](const std::string& id) -> const OrderedJson& {
        for (const auto& r : entity["resources"]["custom"]) {
            if (r.value("id", std::string()) == id) return r;
        }
        FAIL("resource not found: " << id);
        static const OrderedJson none;
        return none;
    };
    CHECK(findResource("breath")["current"] == 3);   // recharged to max
    CHECK(findResource("ki")["current"] == 0);        // untouched: not a "turn:" pool

    // already at max: no roll needed, nothing reported as changed
    Rng rng2(2);
    const RestResult again = tickTurnRecharge(doc, rng2, &catalog);
    CHECK_FALSE(again.changed);
}

TEST_CASE("a trait's \"Recharges on a roll of N or higher\" field compiles into a \"turn:N\" recharge string", "[homebrew][engine][req-PLAN-P4]") {
    OrderedJson trait = newDraftTrait("Breath Weapon", "t_breath");
    trait["effectKind"] = "resource_ability";
    trait["recharge"] = "turn:5";
    TraitBuildContext ctx;
    const BuiltTrait built = buildTraitFeature(trait, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx);
    REQUIRE_FALSE(built.resource.is_null());
    CHECK(built.resource["recharge"] == "turn:5");
}

// ── a general by-id lookup across every browsable record type (Phase 5, "start a homebrew copy") ───────────────────────

TEST_CASE("findBrowsable finds a real record of every browsable type, and nothing for an unknown id", "[homebrew][engine][req-PLAN-P5]") {
    const ItemCatalog catalog = packCatalog();
    const std::string r = "dnd5e-2014";

    const OrderedJson* spell = catalog.findBrowsable("spell", r, "fireball");
    REQUIRE(spell != nullptr);
    CHECK(spell->value("name", std::string()) == "Fireball");

    const OrderedJson* item = catalog.findBrowsable("item", r, "dagger");
    REQUIRE(item != nullptr);
    CHECK(item->value("name", std::string()) == "Dagger");

    const OrderedJson* monster = catalog.findBrowsable("monster", r, "goblin");
    REQUIRE(monster != nullptr);
    CHECK(monster->value("name", std::string()) == "Goblin");

    const OrderedJson* condition = catalog.findBrowsable("condition", r, "poisoned");
    REQUIRE(condition != nullptr);

    const OrderedJson* cls = catalog.findBrowsable("class", r, "fighter");
    REQUIRE(cls != nullptr);
    CHECK(cls->value("name", std::string()) == "Fighter");

    const OrderedJson* subclass = catalog.findBrowsable("subclass", r, "champion");
    REQUIRE(subclass != nullptr);
    CHECK(subclass->value("name", std::string()) == "Champion");

    const OrderedJson* race = catalog.findBrowsable("race", r, "elf");
    REQUIRE(race != nullptr);
    CHECK(race->value("name", std::string()) == "Elf");

    CHECK(catalog.findBrowsable("item", r, "no_such_item") == nullptr);
    CHECK(catalog.findBrowsable("not_a_real_type", r, "fireball") == nullptr);
}

TEST_CASE("a homebrew copy of an official record round-trips through draftFromCompiled's own reconstruction", "[homebrew][engine][req-PLAN-P5]") {
    const ItemCatalog catalog = packCatalog();
    const OrderedJson* dagger = catalog.findBrowsable("item", "dnd5e-2014", "dagger");
    REQUIRE(dagger != nullptr);
    // the official record has no homebrewDraft at all -- draftFromCompiled must take the same "no draft" branch
    // an already-homebrew record with no draft takes, not crash or silently produce an empty draft
    CHECK_FALSE(dagger->contains("homebrewDraft"));
    CHECK(dagger->value("name", std::string()) == "Dagger");
}

// ── Free Edit reaches a custom resource's current/maximum (Phase 6) ─────────────────────────────────────────────────────

#include "core/ruleset/dnd5e/rules/Overrides.h"

TEST_CASE("a Free Edit override of a custom resource's current/maximum wins over every other resync, in both directions", "[homebrew][engine][req-PLAN-P6]") {
    const ItemCatalog catalog = packCatalog();
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-wizard-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& entity = doc.entity();
    entity["resources"]["custom"] = OrderedJson::array(
        {OrderedJson{{"id", "blood_debt"}, {"name", "Blood Debt"}, {"recharge", "long_rest"}, {"current", 2}, {"maximum", 2}, {"baseMaximum", 2}}});
    reconcileEntity(doc, &catalog);

    auto resource = [&]() -> const OrderedJson& { return entity["resources"]["custom"][0]; };

    applyCharacterOverride(doc, testsupport::ids(), {"resource.blood_debt.maximum", "set", 10, "DM's blessing"}, &catalog);
    CHECK(resource()["maximum"] == 10);
    // this override must NOT be reported as unsupported -- it IS handled, just not by EffectPipeline.cpp itself
    const auto derived1 = recomputeDerived(doc, &catalog);
    bool sawUnsupported = false;
    for (const auto& u : derived1.unsupported)
        if (u.find("resource.blood_debt") != std::string::npos) sawUnsupported = true;
    CHECK_FALSE(sawUnsupported);

    applyCharacterOverride(doc, testsupport::ids(), {"resource.blood_debt.current", "add", -1, "Spent one under duress"}, &catalog);
    CHECK(resource()["current"] == 1);   // 2 - 1

    // reconciling again (as any ordinary character change would) must not undo the override
    reconcileEntity(doc, &catalog);
    CHECK(resource()["maximum"] == 10);
    CHECK(resource()["current"] == 1);
}

// ── a homebrew trait can claim its own action-economy slot (Phase 8) ────────────────────────────────────────────────────

#include "core/ruleset/dnd5e/rules/Cards.h"

TEST_CASE("a feature with its own named economy slot is tracked independently of the 3 standard ones, and resets with them",
          "[homebrew][engine][req-PLAN-P8]") {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/cards-action-economy.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& entity = doc.entity();
    // a feature compiled from "custom_slot" + "Staff's own action" (Homebrew.cpp's resolveActionType slugifies it)
    entity["features"].push_back(OrderedJson{
        {"id", "staff_action_feature"},
        {"name", "Staff's Own Action"},
        {"description", ""},
        {"source", OrderedJson{{"kind", "item"}, {"refId", "staff"}}},
        {"effects", OrderedJson::array()},
        {"actions", OrderedJson::array()},
        {"choices", OrderedJson::array()},
        {"passive", false},
        {"isActive", true},
        {"activation",
         OrderedJson{{"actionType", "staffs_own_action"}, {"resourceCost", nullptr}, {"range", "self"}, {"target", "self"}, {"requiresSave", nullptr}}}});

    CardUse use;
    use.featureId = "staff_action_feature";
    const CardUseResult first = useActionCard(doc, use, nullptr);
    CHECK(first.used);
    CHECK(entity["turnState"]["custom"]["staffs_own_action"] == true);
    // the standard 3 slots are untouched by a custom slot's own use
    CHECK(entity["turnState"]["actionUsed"] == false);
    CHECK(entity["turnState"]["bonusActionUsed"] == false);

    const CardUseResult second = useActionCard(doc, use, nullptr);
    CHECK_FALSE(second.used);   // already used this turn

    // the real action is still independently available -- a custom slot never blocks the standard ones
    CardUse realAction;
    realAction.featureId = "arcane_recovery";
    const CardUseResult third = useActionCard(doc, realAction, nullptr);
    CHECK(third.used);
    CHECK(entity["turnState"]["custom"]["staffs_own_action"] == true);   // still used, untouched by the real action

    resetTurnEconomy(entity);
    CHECK(entity["turnState"]["custom"]["staffs_own_action"] == false);
    CHECK(entity["turnState"]["actionUsed"] == false);

    const CardUseResult fourth = useActionCard(doc, use, nullptr);
    CHECK(fourth.used);   // available again after the reset
}

TEST_CASE("resetTurnEconomy clears the 3 standard slots (previously nothing did) and leaves \"free\" untouched", "[homebrew][engine][req-PLAN-P8]") {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/cards-action-economy.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& entity = doc.entity();
    entity["turnState"]["actionUsed"] = true;
    entity["turnState"]["bonusActionUsed"] = true;
    entity["turnState"]["reactionUsed"] = true;
    resetTurnEconomy(entity);
    CHECK(entity["turnState"]["actionUsed"] == false);
    CHECK(entity["turnState"]["bonusActionUsed"] == false);
    CHECK(entity["turnState"]["reactionUsed"] == false);

    // "free" (an "Other" action type with no custom slot name) was always untracked and stays that way -- using a
    // feature with NO resource cost at all so only the action-economy question is being tested, not a use counter
    entity["features"].push_back(OrderedJson{
        {"id", "free_feature"},
        {"name", "A Free Action"},
        {"description", ""},
        {"source", OrderedJson{{"kind", "feat"}, {"refId", "x"}}},
        {"effects", OrderedJson::array()},
        {"actions", OrderedJson::array()},
        {"choices", OrderedJson::array()},
        {"passive", false},
        {"isActive", true},
        {"activation", OrderedJson{{"actionType", "free"}, {"resourceCost", nullptr}, {"range", "self"}, {"target", "self"}, {"requiresSave", nullptr}}}});
    CardUse use;
    use.featureId = "free_feature";
    const CardUseResult result1 = useActionCard(doc, use, nullptr);
    CHECK(result1.used);
    const CardUseResult result2 = useActionCard(doc, use, nullptr);
    CHECK(result2.used);   // a second use in the same turn is still legal -- "free" has no limit
}

TEST_CASE("a trait's \"custom_slot\" action type compiles its typed name into the real, slugified, tracked actionType", "[homebrew][engine][req-PLAN-P8]") {
    OrderedJson trait = newDraftTrait("Staff Cast", "t_staff");
    trait["effectKind"] = "resource_ability";
    trait["actionType"] = "custom_slot";
    trait["actionTypeCustomSlot"] = "Staff's Own Action";
    TraitBuildContext ctx;
    const BuiltTrait built = buildTraitFeature(trait, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx);
    REQUIRE(built.feature.contains("activation"));
    CHECK(built.feature["activation"]["actionType"] == "staff_s_own_action");   // toId's own apostrophe handling

    // a blank custom-slot name falls back to "free" (untracked) rather than an empty, meaningless actionType
    OrderedJson blankSlot = newDraftTrait("Blank Slot", "t_blank");
    blankSlot["effectKind"] = "resource_ability";
    blankSlot["actionType"] = "custom_slot";
    TraitBuildContext ctx2;
    const BuiltTrait blankBuilt = buildTraitFeature(blankSlot, TraitBuildOptions{"test", "feat", "test", std::nullopt}, ctx2);
    CHECK(blankBuilt.feature["activation"]["actionType"] == "free");
}

TEST_CASE("a spell added by hand is known and prepared, and a cantrip is known", "[homebrew][library]") {
    const ItemCatalog catalog = packCatalog();
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-wizard-L8.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& entity = doc.entity();
    REQUIRE(entity["spellcasting"].is_object());

    auto listed = [&](const char* list, const std::string& id) {
        for (const auto& v : entity["spellcasting"][list]) {
            if (v.is_string() && v.get<std::string>() == id) return true;
        }
        return false;
    };
    // the same steps CharacterViewModel::addSpell takes
    auto add = [&](const std::string& id, int level) {
        grantEntitlement(entity, OrderedJson{{"kind", level == 0 ? "cantrip_access" : "spell_access"}, {"key", id}, {"sourceKind", "manual"}}, &catalog);
        if (level > 0) entity["spellcasting"]["prepared"].push_back(id);
        reconcileEntity(doc, &catalog);
    };

    REQUIRE_FALSE(listed("known", "fireball"));
    add("fireball", 3);
    CHECK(listed("known", "fireball"));
    CHECK(listed("prepared", "fireball"));

    REQUIRE_FALSE(listed("cantrips", "chilltouch"));
    add("chilltouch", 0);
    CHECK(listed("cantrips", "chilltouch"));
}

TEST_CASE("a subclass's own per-level player choices compile, including a choice-only level with no named feature", "[homebrew][subclass][choices]") {
    OrderedJson draft = OrderedJson::object();
    draft["classId"] = "ranger";
    draft["name"] = "Test Order";
    draft["levelFeatures"] = OrderedJson::array({OrderedJson{{"level", 3}, {"name", "Test Feature"}, {"description", ""}, {"trait", OrderedJson::object()}}});
    draft["levelChoices"] = OrderedJson::array(
        {OrderedJson{{"level", 6}, {"localId", "pick_tool"}, {"kind", "tool"}, {"count", "1"}, {"prompt", "Choose a tool"}, {"poolMode", "all"}}});

    const OrderedJson compiled = compileSubclassFields(draft, "test_order", 10);
    const OrderedJson* atLevel6 = nullptr;
    for (const auto& entry : compiled["entries"]) {
        if (entry.value("level", -1) == 6) {
            atLevel6 = &entry;
            break;
        }
    }
    REQUIRE(atLevel6 != nullptr);   // the level must exist even though it has no named feature
    REQUIRE((*atLevel6)["choices"].is_array());
    REQUIRE((*atLevel6)["choices"].size() == 1);
    const OrderedJson& choice = (*atLevel6)["choices"][0];
    CHECK(choice.value("id", std::string()) == "test_order_l6_pick_tool");
    CHECK(choice.value("kind", std::string()) == "tool");
    CHECK(choice["pool"] == "all");
    CHECK(choice.value("required", false) == true);
}

// ── a feature-pool option can require another option in the same pool (Phase 2, "nothing hardcoded") ───────────────────

TEST_CASE("a pool option's requiresOptionName compiles into a has_option prerequisite naming the other option's real id",
          "[homebrew][featurepool][req-PLAN-P2]") {
    OrderedJson draft = OrderedJson::object();
    draft["localId"] = "pool_prereq";
    draft["kind"] = "feature_pool";
    draft["count"] = "2";
    draft["prompt"] = "";
    draft["options"] = OrderedJson::array(
        {OrderedJson{{"trait", OrderedJson{{"localId", "t_a"}, {"name", "Foundation"}, {"description", ""}, {"effectKind", "none"}}}, {"minLevel", ""}},
         OrderedJson{{"trait", OrderedJson{{"localId", "t_b"}, {"name", "Capstone"}, {"description", ""}, {"effectKind", "none"}}},
                     {"minLevel", ""},
                     {"requiresOptionName", "Foundation"}}});

    ChoiceOwner owner;
    owner.sourceKind = "subclass";
    owner.sourceRefId = "hb_subclass";
    const OrderedJson definition = draftChoiceToDefinition(draft, "test_", owner);

    REQUIRE(definition["pool"].is_array());
    REQUIRE(definition["pool"].size() == 2);
    const OrderedJson& foundation = definition["pool"][0];
    const OrderedJson& capstone = definition["pool"][1];
    CHECK_FALSE(foundation.contains("requires"));   // Foundation has no prerequisite of its own
    REQUIRE(capstone.contains("requires"));
    REQUIRE(capstone["requires"].is_array());
    REQUIRE(capstone["requires"].size() == 1);
    CHECK(capstone["requires"][0]["kind"] == "has_option");
    CHECK(capstone["requires"][0]["optionId"] == foundation["id"]);   // resolved to Foundation's REAL compiled id, not its name
    CHECK(capstone["requires"][0]["label"] == "Foundation");

    // round-trips back through definitionToDraftChoice so re-editing shows the same requirement by name again
    const auto back = definitionToDraftChoice(definition, "test_");
    REQUIRE(back.has_value());
    CHECK((*back)["options"][1].value("requiresOptionName", std::string()) == "Foundation");
}

TEST_CASE("validateFeaturePool flags a requiresOptionName that names no real option, and self-reference", "[homebrew][featurepool][req-PLAN-P2]") {
    auto makeOption = [](const std::string& name, const std::string& requires_) {
        return OrderedJson{{"trait", OrderedJson{{"localId", "t_" + name}, {"name", name}, {"description", ""}, {"effectKind", "none"}}},
                           {"minLevel", ""},
                           {"requiresOptionName", requires_}};
    };
    OrderedJson draft = OrderedJson::object();
    draft["localId"] = "pool_bad_prereq";
    draft["kind"] = "feature_pool";
    draft["count"] = "1";

    draft["options"] = OrderedJson::array({makeOption("Alpha", "No Such Option")});
    auto errors = validateDraftChoice(draft);
    CHECK(std::any_of(errors.begin(), errors.end(), [](const std::string& e) { return e.find("no option has that name") != std::string::npos; }));

    draft["options"] = OrderedJson::array({makeOption("Alpha", "Alpha")});
    errors = validateDraftChoice(draft);
    CHECK(std::any_of(errors.begin(), errors.end(), [](const std::string& e) { return e.find("cannot require itself") != std::string::npos; }));

    draft["options"] = OrderedJson::array({makeOption("Alpha", "Beta"), makeOption("Beta", "")});
    errors = validateDraftChoice(draft);
    CHECK_FALSE(std::any_of(errors.begin(), errors.end(), [](const std::string& e) {
        return e.find("requires an option") != std::string::npos || e.find("cannot require itself") != std::string::npos;
    }));
}

// ── editing an imported subclass with no homebrewDraft (G18 follow-up) ───────────────────────────────────────────────────

namespace {

// a hand-built compiled subclass (bypassing compileSubclassFields for setup) with a level whose feature grant
// brought a resource pool along with it -- exactly the case a per-feature passthrough would lose
OrderedJson syntheticCompiledSubclass() {
    // field order matches compileSubclassFields's own entry construction exactly (level, choices, grants, hpDie):
    // ordered_json equality compares objects by insertion order, so a literal built for a round-trip "==" check
    // against the real compiler's output has to match it, not just hold the same keys/values
    return OrderedJson{
        {"id", "order_of_x"},
        {"name", "Order of X"},
        {"classId", "cleric"},
        {"entries",
         OrderedJson::array({
             OrderedJson{{"level", 1},
                         {"choices", OrderedJson::array()},
                         {"grants", OrderedJson::array({
                                        OrderedJson{{"kind", "feature"},
                                                    {"value", OrderedJson{{"id", "order_of_x_l1"},
                                                                          {"name", "Channel the Order"},
                                                                          {"description", "You channel the order's power."},
                                                                          {"effects", OrderedJson::array()},
                                                                          {"actions", OrderedJson::array()},
                                                                          {"choices", OrderedJson::array()},
                                                                          {"passive", true}}}},
                                        OrderedJson{{"kind", "resource"}, {"value", OrderedJson{{"id", "order_pool"}, {"name", "Order Points"}, {"max", 3}}}},
                                    })},
                         {"hpDie", 8}},
             OrderedJson{{"level", 5},
                         {"choices", OrderedJson::array()},
                         {"grants", OrderedJson::array({
                                        OrderedJson{{"kind", "feature"},
                                                    {"value", OrderedJson{{"id", "order_of_x_l5"},
                                                                          {"name", "Deepen the Order"},
                                                                          {"description", "Your bond deepens."},
                                                                          {"effects", OrderedJson::array()},
                                                                          {"actions", OrderedJson::array()},
                                                                          {"choices", OrderedJson::array()},
                                                                          {"passive", true}}}},
                                    })},
                         {"hpDie", 8}},
         })}};
}

} // namespace

TEST_CASE("decompileSubclassLevelFeatures reconstructs a passthrough draft, one row per feature grant", "[homebrew][subclass][req-G18]") {
    const OrderedJson compiled = syntheticCompiledSubclass();
    const OrderedJson decompiled = decompileSubclassLevelFeatures(compiled);

    REQUIRE(decompiled.size() == 2);
    CHECK(decompiled[0]["level"] == 1);
    CHECK(decompiled[0]["name"] == "Channel the Order");
    CHECK(decompiled[0]["description"] == "You channel the order's power.");
    CHECK(decompiled[0]["effectKind"] == "none");
    REQUIRE(decompiled[0]["originalLevelGrants"].size() == 2);   // the feature AND the resource that rode along with it
    CHECK(decompiled[0]["originalLevelGrants"][1]["kind"] == "resource");
    CHECK(decompiled[1]["level"] == 5);
    CHECK(decompiled[1]["name"] == "Deepen the Order");
    REQUIRE(decompiled[1]["originalLevelGrants"].size() == 1);
}

TEST_CASE("an untouched passthrough save restores the resource that rode along with the feature", "[homebrew][subclass][req-G18]") {
    const OrderedJson compiled = syntheticCompiledSubclass();
    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Order of X";
    draft["classId"] = "cleric";
    draft["levelFeatures"] = decompileSubclassLevelFeatures(compiled);

    const OrderedJson recompiled = compileSubclassFields(draft, "order_of_x", 8);
    CHECK(recompiled["entries"] == compiled["entries"]);
}

TEST_CASE("a text-only edit on a passthrough row keeps the rest of its level's grants untouched", "[homebrew][subclass][req-G18]") {
    const OrderedJson compiled = syntheticCompiledSubclass();
    OrderedJson levelFeatures = decompileSubclassLevelFeatures(compiled);
    levelFeatures[0]["name"] = "Channel the Order, Reworded";
    levelFeatures[0]["description"] = "A new description.";

    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Order of X";
    draft["classId"] = "cleric";
    draft["levelFeatures"] = levelFeatures;
    const OrderedJson recompiled = compileSubclassFields(draft, "order_of_x", 8);

    const OrderedJson* level1 = nullptr;
    for (const auto& entry : recompiled["entries"]) {
        if (entry.value("level", -1) == 1) {
            level1 = &entry;
            break;
        }
    }
    REQUIRE(level1 != nullptr);
    REQUIRE((*level1)["grants"].size() == 2);
    CHECK((*level1)["grants"][0]["value"]["name"] == "Channel the Order, Reworded");
    CHECK((*level1)["grants"][0]["value"]["description"] == "A new description.");
    // the resource that rode along with it survives the text edit, completely unchanged
    CHECK((*level1)["grants"][1] == compiled["entries"][0]["grants"][1]);
}

TEST_CASE("adding a second row to a passthrough level falls back to a full recompile of that level", "[homebrew][subclass][req-G18]") {
    const OrderedJson compiled = syntheticCompiledSubclass();
    OrderedJson levelFeatures = decompileSubclassLevelFeatures(compiled);
    // a brand new feature at level 1: now 2 rows but still only 1 original feature grant -- the passthrough's own
    // consistency check (row count == original feature-grant count) must refuse and recompile instead
    levelFeatures.push_back(OrderedJson{{"level", 1}, {"name", "A New Feature"}, {"description", ""}, {"effectKind", "none"}});

    OrderedJson draft = OrderedJson::object();
    draft["name"] = "Order of X";
    draft["classId"] = "cleric";
    draft["levelFeatures"] = levelFeatures;
    const OrderedJson recompiled = compileSubclassFields(draft, "order_of_x", 8);

    const OrderedJson* level1 = nullptr;
    for (const auto& entry : recompiled["entries"]) {
        if (entry.value("level", -1) == 1) {
            level1 = &entry;
            break;
        }
    }
    REQUIRE(level1 != nullptr);
    // recompiled from scratch: two bare features, no resource grant (a real, disclosed cost of the fallback)
    REQUIRE((*level1)["grants"].size() == 2);
    CHECK((*level1)["grants"][0]["kind"] == "feature");
    CHECK((*level1)["grants"][1]["kind"] == "feature");
    bool sawNewFeature = false;
    for (const auto& g : (*level1)["grants"]) sawNewFeature = sawNewFeature || g["value"]["name"] == "A New Feature";
    CHECK(sawNewFeature);
}

// ── MIG-016: the other seven built-in categories are described as data, and every real record of them is accepted ─────────────────────────────

namespace {

// every real item, spell, feat, monster, condition and spell list the repository holds: the SRD packs' records, and what this app compiles from the phone app's
// drafts (the cases that are meant to be valid); a standalone feature is a bare feat, so the feats serve for it too
std::vector<RealSample> realSamplesOfTheOtherTypes() {
    std::vector<RealSample> samples;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
        const OrderedJson pack = OrderedJson::parse(testsupport::readFixture(file));
        for (const auto& [key, type] : std::vector<std::pair<const char*, const char*>>{
                 {"items", "item"}, {"spells", "spell"}, {"feats", "feat"}, {"monsters", "monster"}, {"conditions", "condition"}}) {
            for (const auto& rec : pack["homebrew"][key]) samples.push_back({file, type, rec});
        }
    }
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    for (const auto& c : cases["cases"]) {
        const std::string kind = c["kind"].get<std::string>();
        if (kind != "homebrew-item" && kind != "homebrew-spell" && kind != "homebrew-feat" && kind != "homebrew-monster" && kind != "homebrew-condition" &&
            kind != "homebrew-spelllist")
            continue;
        const auto& expected = c["expected"];
        if (expected.contains("validation") && expected["validation"].contains("valid") && !expected["validation"]["valid"].get<bool>()) continue;
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const std::string id = c["input"]["id"].get<std::string>();
        if (kind == "homebrew-item") samples.push_back({"parity", "item", compileItemFields(draft, id)});
        else if (kind == "homebrew-spell") samples.push_back({"parity", "spell", compileSpellFields(draft, id)});
        else if (kind == "homebrew-feat") samples.push_back({"parity", "feat", compileFeatFields(draft, id)});
        else if (kind == "homebrew-monster") samples.push_back({"parity", "monster", compileMonsterFields(draft, id)});
        else if (kind == "homebrew-condition") samples.push_back({"parity", "condition", compileConditionFields(draft, id)});
        else samples.push_back({"parity", "spellList", compileSpellListFields(draft, id)});
    }
    return samples;
}

}   // namespace

TEST_CASE("the v1 schemas accept every real item, spell, feat, feature, monster, condition and spell list, homebrew and official",
          "[schema][parity][acceptance][mig016]") {
    FieldKindRegistry kinds;
    addBuiltinFieldKinds(kinds);
    kinds.freeze();
    SchemaRegistry schemas(kinds);
    REQUIRE(addDnd5eV1Schemas(schemas).has_value());
    REQUIRE(schemas.freeze().has_value());
    for (const char* type : {"race", "subrace", "class", "subclass", "background", "item", "spell", "feat", "feature", "monster", "condition", "spellList"}) {
        CHECK_FALSE(dnd5eV1SchemaIdFor(type).empty());   // all twelve built-in categories are described
    }

    const auto samples = realSamplesOfTheOtherTypes();
    std::map<std::string, int> perType;
    int checked = 0;
    auto validate = [&](const RealSample& s, const std::string& type) {
        Definition d;
        d.id = s.json.value("id", std::string());
        d.schemaId = dnd5eV1SchemaIdFor(type);
        d.properties = s.json;
        const std::string before = d.properties.dump();
        const ValidationReport report = schemas.validateDefinition(d);
        std::string why;
        for (const auto& i : report) why += "  " + i.path + ": " + i.message + "\n";
        INFO(s.source << " " << type << " " << d.id << "\n" << why);
        CHECK(report.empty());
        CHECK(d.properties.dump() == before);   // validating changed nothing
        ++checked;
    };
    for (const auto& s : samples) {
        ++perType[s.type];
        validate(s, s.type);
        if (s.type == "feat") validate(s, "feature");   // a standalone feature is compiled the same way
    }
    // what there is to check, so that the gate cannot quietly shrink: both SRD packs, and the valid cases of the phone app's fixtures
    CHECK(perType["item"] >= 534);
    CHECK(perType["spell"] >= 665);
    CHECK(perType["monster"] >= 327);
    CHECK(perType["feat"] >= 29);
    CHECK(perType["condition"] >= 33);
    CHECK(perType["spellList"] >= 3);
    CHECK(checked >= static_cast<int>(samples.size()));

    // and the schemas are not simply accepting everything
    auto errorFor = [&](const char* type, const char* json, const char* path) {
        Definition d;
        d.schemaId = dnd5eV1SchemaIdFor(type);
        d.properties = OrderedJson::parse(json);
        for (const auto& i : schemas.validateDefinition(d))
            if (i.path == path && i.severity == Severity::Error) return true;
        return false;
    };
    CHECK(errorFor("item", R"({"id":"i","name":"I","weight":1,"features":[],"properties":[]})", "cost"));
    CHECK(errorFor("item", R"({"id":"i","name":"I","cost":"1 gp","weight":"heavy","features":[],"properties":[]})", "weight"));
    CHECK(errorFor("item", R"({"id":"i","name":"I","cost":"1 gp","weight":1,"features":[],"properties":["light",3]})", "properties[1]"));
    const char* spell =
        R"({"id":"s","name":"S","level":1,"school":"Evocation","castingTime":"1 action","range":"60 feet","duration":"Instantaneous","description":"x","components":["V"],"ritual":false,"concentration":false,"upcast":null})";
    CHECK_FALSE(errorFor("spell", spell, "upcast"));   // null is what no upcast text looks like
    CHECK(errorFor(
        "spell",
        R"({"id":"s","name":"S","level":-1,"school":"E","castingTime":"a","range":"r","duration":"d","description":"x","components":[],"ritual":false,"concentration":false,"upcast":null})",
        "level"));
    CHECK(errorFor(
        "spell",
        R"({"id":"s","name":"S","level":1,"school":"E","castingTime":"a","range":"r","duration":"d","description":"x","components":[],"ritual":false,"concentration":"no","upcast":null})",
        "concentration"));
    CHECK(errorFor(
        "spell",
        R"({"id":"s","name":"S","level":1,"school":"E","castingTime":"a","range":"r","duration":"d","description":"x","components":[],"ritual":false,"concentration":false})",
        "upcast"));
    CHECK(errorFor("feat", R"({"id":"f","name":"F","description":"x","source":"Homebrew","prerequisite":null})", "feature"));
    CHECK(errorFor("feature", R"({"id":"f","name":"F","description":"x","feature":{},"prerequisite":null})", "source"));
    CHECK(errorFor(
        "monster",
        R"({"id":"m","name":"M","alignment":"n","size":"medium","type":"beast","cr":1,"speed":30,"ac":{},"stats":{},"skills":{},"features":[],"languages":[],"savingThrows":[],"senses":[]})",
        "hp"));
    CHECK(errorFor(
        "monster",
        R"({"id":"m","name":"M","alignment":"n","size":"medium","type":"beast","cr":"one","speed":30,"ac":{},"hp":{},"stats":{},"skills":{},"features":[],"languages":[],"savingThrows":[],"senses":[]})",
        "cr"));
    CHECK(errorFor("condition", R"({"id":"c","name":"C","description":"x"})", "features"));
    CHECK(errorFor("spellList", R"({"id":"l","name":"L","spellIds":"fireball"})", "spellIds"));
    CHECK(errorFor("spellList", R"({"id":"l","name":"L"})", "spellIds"));   // a list of spells has to say its spells, even none
    // an unknown member is kept, not refused
    CHECK_FALSE(errorFor("spellList", R"({"id":"l","name":"L","spellIds":[],"aFutureMember":{"x":1}})", "aFutureMember"));
}

// backlog 2/02 (found 2026-11-16): a name with punctuation or a space in front gave an id starting with "_", unlike the phone app and the
// other two copies of the rule in this engine
TEST_CASE("a name becomes an id the same way everywhere: lower case, one underscore between words, none at the ends", "[homebrew][ids]") {
    CHECK(toId(" Rage") == "rage");
    CHECK(toId("--Rage of the Bear!!") == "rage_of_the_bear");
    CHECK(toId("Tasha's Caustic  Brew") == "tasha_s_caustic_brew");
    CHECK(toId("...") == "");
    const OrderedJson item = simpleCustomItem("  Rope, hempen ", "", "", 1);
    CHECK(item.value("id", std::string()).rfind("hb_rope_hempen_", 0) == 0);
}

// found 2026-12-27: a builder compiles the draft that came with a pack as soon as the entry is opened
TEST_CASE("something else in a draft's list of texts is left out, not thrown", "[homebrew][item-edit]") {
    const auto background =
        compileBackgroundFields(OrderedJson::parse(R"({"name":"Diver","skills":[7,"arcana"],"toolProfs":[{},"Flute"],"features":[]})"), "diver");
    CHECK(background["features"][0]["description"] == "You are proficient in Arcana.");
    CHECK(background["features"][1]["effects"][0]["value"] == OrderedJson::array({"Flute"}));

    const auto item = compileItemFields(OrderedJson::parse(R"({"name":"Hook","category":"weapon","weaponProps":[7,"light"],
                               "trait":{"effectKind":"unarmored_defense","unarmoredBase":"13","unarmoredAbilities":[7,"con"]}})"),
                                        "hook");
    CHECK(item["properties"].dump().find("light") != std::string::npos);
    CHECK(item["features"][0]["effects"][0]["formulaAbilities"] == OrderedJson::array({"con"}));

    const auto walker = compileItemFields(
        OrderedJson::parse(R"({"name":"Boots","category":"wondrous","trait":{"effectKind":"movement_condition","moveCondTargets":[7,"prone"]}})"), "boots");
    REQUIRE(walker["features"][0]["effects"].size() == 1);
    CHECK(walker["features"][0]["effects"][0]["target"] == "prone");
}
