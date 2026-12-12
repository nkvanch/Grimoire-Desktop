// Content of a category the app has no C++ for, carried through a package: export, review, confirm, store.
#include "tests/TestSupport.h"
#include "core/homebrew/GenericPackage.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/homebrew/ImportReview.h"
#include "core/storage/HomebrewStoreRegistry.h"
#include "core/homebrew/PackageImport.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/schema/Mechanics.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

HomebrewRecord playbook(const std::string& id, const std::string& name, OrderedJson moves) {
    HomebrewRecord r;
    r.type = "playbook";
    r.id = id;
    r.name = name;
    r.rulesetId = "dnd5e-2014";
    r.json = OrderedJson{{"id", id}, {"name", name}, {"rulesetId", "dnd5e-2014"}, {"moves", std::move(moves)}, {"someFutureMember", OrderedJson{{"a", 1}}}};
    return r;
}

const std::set<std::string> kKnown = {"dnd5e-2014", "dnd5e-2024"};

std::string packWith(const std::vector<HomebrewRecord>& records) {
    PackageMeta meta;
    meta.name = "Generic pack";
    meta.packageId = "pkg_generic";
    meta.nowMs = 1700000000000;
    return exportPackage(records, meta);
}

// a schema registry that knows "playbook"
struct Registries {
    FieldKindRegistry kinds;
    SchemaRegistry schemas{kinds};
    MechanicRegistry mechanics{schemas};
    Registries() {
        addBuiltinFieldKinds(kinds);
        kinds.freeze();
        REQUIRE(addBuiltinMechanicSchemas(schemas).has_value());
        auto parsed = SchemaDefinition::fromJson(OrderedJson::parse(R"({"id":"playbook","rulesetId":"dnd5e","fields":[
            {"id":"id","kind":"text"},{"id":"name","kind":"text"},
            {"id":"rulesetId","kind":"text","constraints":{"optional":true}},
            {"id":"moves","kind":"list","constraints":{"itemKind":"text","minItems":1}},
            {"id":"special","kind":"opaque","constraints":{"optional":true,"mechanicKind":"playbook_rule"}}]})"));
        REQUIRE(parsed.has_value());
        REQUIRE(schemas.add(std::move(*parsed)).has_value());
        REQUIRE(schemas.freeze().has_value());
        REQUIRE(addBuiltinMechanics(mechanics).has_value());
        REQUIRE(mechanics.freeze().has_value());
    }
};

PackagePreview preview(const std::string& text, const GenericCheck& check = nullptr) {
    auto nothingLocal = [](const std::string&, const std::string&) -> std::optional<OrderedJson> { return std::nullopt; };
    auto nothingOfficial = [](const std::string&, const std::string&) { return false; };
    return previewPackage(text, kKnown, nothingLocal, nothingOfficial, check);
}

bool mentions(const std::vector<std::string>& lines, const std::string& needle) {
    for (const auto& l : lines)
        if (l.find(needle) != std::string::npos) return true;
    return false;
}

} // namespace

TEST_CASE("a package's generic definitions are read as ordinary entries and disclosed as unchecked without a schema", "[generic][package][import]") {
    const auto text = packWith({playbook("hb_a", "The Trickster", OrderedJson::array({"bluff", "slip away"}))});
    const PackagePreview p = preview(text);
    CHECK(p.blocking.empty());
    REQUIRE(p.entries.size() == 1);
    CHECK(p.entries[0].type == "playbook");
    CHECK(p.entries[0].id() == "hb_a");
    CHECK(p.entries[0].item["someFutureMember"]["a"] == 1);   // the record exactly as carried
    REQUIRE(p.issues.size() == 1);
    CHECK(p.issues[0].code == "package_unchecked_generic");
    CHECK(p.issues[0].severity == "warning");
    CHECK(p.rulesets == std::vector<std::string>{"dnd5e-2014"});
}

TEST_CASE("generic definitions are checked against their schema when one is supplied", "[generic][package][import][schema]") {
    Registries r;
    const GenericCheck check = genericCheckFor(r.schemas, &r.mechanics);

    const auto good = preview(packWith({playbook("hb_a", "A", OrderedJson::array({"bluff"}))}), check);
    CHECK(good.blocking.empty());
    CHECK(good.issues.empty());   // checked, so nothing to disclose
    CHECK(good.entries.size() == 1);

    // a record that breaks its schema stops the whole import, with the path
    const auto bad = preview(packWith({playbook("hb_a", "A", OrderedJson::array({"bluff", 7}))}), check);
    CHECK_FALSE(bad.blocking.empty());
    CHECK(mentions(bad.blocking, "moves[1]"));
    CHECK(bad.entries.empty());

    // a type no schema describes is refused rather than imported blind
    HomebrewRecord mystery = playbook("hb_m", "M", OrderedJson::array({"x"}));
    mystery.type = "mystery";
    const auto unknown = preview(packWith({mystery}), check);
    CHECK(mentions(unknown.blocking, "no schema"));

    // an unrecognized mechanic inside the record is caught too
    HomebrewRecord ruled = playbook("hb_r", "R", OrderedJson::array({"x"}));
    ruled.json["special"] = OrderedJson{{"type", "only_at_night"}};
    CHECK(mentions(preview(packWith({ruled}), check).blocking, "special"));
    ruled.json["special"] = OrderedJson{{"type", "grimoire.manual_instruction"}, {"description", "At night."}, {"resolutionAuthority", "gm"}};
    CHECK(preview(packWith({ruled}), check).blocking.empty());
}

TEST_CASE("a malformed generic section blocks the import and says why", "[generic][package][import]") {
    auto packOf = [](OrderedJson generic) {
        OrderedJson pack = OrderedJson::parse(packWith({}));
        pack["genericDefinitions"] = std::move(generic);
        return pack.dump();
    };
    CHECK(mentions(preview(packOf(OrderedJson::object())).blocking, "genericDefinitions"));                                    // not a list
    CHECK(mentions(preview(packOf(OrderedJson::parse(R"([{"type":"x","id":"a"}])"))).blocking, "genericDefinitions[0]"));        // no record
    CHECK(mentions(preview(packOf(OrderedJson::parse(R"([{"type":"x","id":"a","record":{"id":"b"}}])"))).blocking, "does not match"));
    CHECK(mentions(preview(packOf(OrderedJson::parse(R"([{"type":"spell","id":"a","record":{"id":"a"}}])"))).blocking, "built-in"));
    CHECK(mentions(preview(packOf(OrderedJson::parse(R"([{"type":"x","id":"a","record":{"id":"a"}},{"type":"x","id":"a","record":{"id":"a"}}])"))).blocking,
                   "more than one"));
}

TEST_CASE("a generic record goes from the library, through a package and a review, into another library byte for byte",
          "[generic][package][import][roundtrip][acceptance]") {
    Registries r;
    const GenericCheck check = genericCheckFor(r.schemas, &r.mechanics);

    HomebrewStore source(":memory:");
    const auto original = playbook("hb_a", "The Trickster", OrderedJson::array({"bluff", "slip away"}));
    source.save("playbook", original.json);
    std::vector<HomebrewRecord> records = source.list();
    REQUIRE(records.size() == 1);
    const std::string text = packWith(records);

    HomebrewStore target(":memory:");
    HomebrewStoreRegistry registry(target);
    ImportReview review(text, kKnown, registry, testsupport::copyIds(), check);
    REQUIRE_FALSE(review.blocked());
    CHECK(review.preview().conflicts.empty());
    const auto result = review.confirm();
    REQUIRE(result.outcome == ImportReview::Outcome::Committed);
    CHECK(result.saved == 1);

    const auto loaded = target.load("playbook", "hb_a");
    REQUIRE(loaded.has_value());
    CHECK(loaded->json.dump() == original.json.dump());   // including the member nothing knows about

    // the same pack again: already installed, nothing written
    ImportReview again(text, kKnown, registry, testsupport::copyIds(), check);
    CHECK(again.preview().identical.size() == 1);
    CHECK(again.confirm().saved == 0);

    // the person changed their copy: a real conflict, and each choice does what it says
    OrderedJson edited = loaded->json;
    edited["name"] = "Edited locally";
    target.save("playbook", edited);
    ImportReview conflict(text, kKnown, registry, testsupport::copyIds(), check);
    REQUIRE(conflict.preview().conflicts.size() == 1);
    conflict.choose("playbook:hb_a", ImportChoice::Copy);
    REQUIRE(conflict.confirm().outcome == ImportReview::Outcome::Committed);
    CHECK(target.list("playbook").size() == 2);           // the local one and the copy
    CHECK(target.load("playbook", "hb_a")->name == "Edited locally");

    ImportReview replace(text, kKnown, registry, testsupport::copyIds(), check);
    replace.choose("playbook:hb_a", ImportChoice::Replace);
    REQUIRE(replace.confirm().outcome == ImportReview::Outcome::Committed);
    CHECK(target.load("playbook", "hb_a")->name == "The Trickster");
}

// Backlog 2/03: a category imported as a copy takes the package's records of it along, under the copy's id as their type. Under a new
// category nothing can clash, so each goes there whatever was chosen for it (the phone app does the same); the local ones stay put.
TEST_CASE("a category imported as a copy takes the package's records of it along", "[generic][package][import][schema]") {
    auto category = [](const char* json) {
        HomebrewRecord r;
        r.type = kSchemaRecordType;
        r.id = "playbook";
        r.name = "playbook";
        r.rulesetId = "dnd5e-2014";
        r.json = OrderedJson::parse(json);
        return r;
    };
    const auto mine = category(R"({"id":"playbook","rulesetId":"dnd5e","fields":[{"id":"id","kind":"text"},{"id":"name","kind":"text"}]})");
    const auto theirs = category(R"({"id":"playbook","rulesetId":"dnd5e","fields":[{"id":"id","kind":"text"},{"id":"name","kind":"text"},
        {"id":"moves","kind":"opaque","constraints":{"optional":true}}]})");
    const auto trickster = playbook("hb_a", "The Trickster", OrderedJson::array({"bluff"}));
    const auto same = playbook("hb_same", "The Same", OrderedJson::array({"wait"}));
    const auto fresh = playbook("hb_new", "The New One", OrderedJson::array({"arrive"}));
    const std::string text = packWith({theirs, trickster, same, fresh});

    HomebrewStore target(":memory:");
    target.save(kSchemaRecordType, mine.json);
    OrderedJson edited = trickster.json;
    edited["name"] = "Edited locally";
    target.save("playbook", edited);
    target.save("playbook", same.json);
    // every record is in use, so replacing one would need an acknowledgement
    HomebrewStoreRegistry registry(
        target, [](const std::string&, const std::string&) { return false; },
        [](const std::string&, const std::string&) { return std::vector<std::string>{"Someone's character"}; });

    ImportReview review(text, kKnown, registry, testsupport::copyIds());
    REQUIRE_FALSE(review.blocked());
    REQUIRE(review.preview().conflicts.size() == 2);   // the category and hb_a; hb_same is identical
    review.choose(std::string(kSchemaRecordType) + ":playbook", ImportChoice::Copy);
    review.choose("playbook:hb_a", ImportChoice::Replace);
    CHECK_FALSE(review.needsAcknowledgement());   // hb_a goes under the copy, so nothing in use is replaced

    const auto result = review.confirm();
    REQUIRE(result.outcome == ImportReview::Outcome::Committed);
    CHECK(result.saved == 4);
    CHECK(result.copies == 3);   // the category, hb_a and hb_same each sit beside a local version
    CHECK(result.replaced == 0);
    CHECK(result.identical == 0);

    std::string copyType;
    for (const auto& r : target.list(kSchemaRecordType))
        if (r.id != "playbook") copyType = r.id;
    REQUIRE(copyType.rfind("playbook_copy_", 0) == 0);

    std::set<std::string> underCopy;
    for (const auto& r : target.list(copyType)) underCopy.insert(r.id);
    CHECK(underCopy == std::set<std::string>{"hb_a", "hb_same", "hb_new"});
    CHECK(target.load(copyType, "hb_a")->name == "The Trickster");
    CHECK(target.load(copyType, "hb_a")->json.dump() == trickster.json.dump());

    // the local category and its records are as they were
    CHECK(target.load(kSchemaRecordType, "playbook")->json.dump() == mine.json.dump());
    CHECK(target.list("playbook").size() == 2);
    CHECK(target.load("playbook", "hb_a")->name == "Edited locally");
    CHECK_FALSE(target.load("playbook", "hb_new").has_value());
}

// The package's categories were written against its own version of a category; when that version comes in as a copy, every category
// the import saves points at the copy (as the phone app does). The local categories, and the package's that are not saved, are untouched.
TEST_CASE("the categories an import saves point at the copy of a category imported as a copy", "[generic][package][import][schema]") {
    auto category = [](const char* json) {
        HomebrewRecord r;
        r.type = kSchemaRecordType;
        r.json = OrderedJson::parse(json);
        r.id = r.json.value("id", std::string());
        r.name = r.id;
        r.rulesetId = "dnd5e-2014";
        return r;
    };
    const auto mine = category(R"({"id":"playbook","rulesetId":"dnd5e","fields":[{"id":"name","kind":"text"}]})");
    const auto theirs = category(R"({"id":"playbook","rulesetId":"dnd5e","fields":[{"id":"name","kind":"text"},
        {"id":"rival","kind":"object","constraints":{"schema":"playbook","optional":true}}]})");
    const auto crew = category(R"({"id":"crew","rulesetId":"dnd5e","fields":[{"id":"members","kind":"list","constraints":{"itemSchema":"playbook"}},
        {"id":"lead","kind":"fixed_or_choice","constraints":{"valueKind":"object","valueConstraints":{"schema":"playbook"}}},
        {"id":"other","kind":"object","constraints":{"schema":"std.value_contract"}}]})");
    const auto gangMine = category(R"({"id":"gang","rulesetId":"dnd5e","fields":[{"id":"boss","kind":"object","constraints":{"schema":"playbook"}}]})");
    const auto gangTheirs = category(R"({"id":"gang","rulesetId":"dnd5e","fields":[{"id":"boss","kind":"object","constraints":{"schema":"playbook"}},
        {"id":"turf","kind":"text"}]})");
    const std::string text = packWith({theirs, crew, gangTheirs});

    HomebrewStore target(":memory:");
    target.save(kSchemaRecordType, mine.json);
    target.save(kSchemaRecordType, gangMine.json);
    HomebrewStoreRegistry registry(target);
    ImportReview review(text, kKnown, registry, testsupport::copyIds());
    REQUIRE_FALSE(review.blocked());
    review.choose(std::string(kSchemaRecordType) + ":playbook", ImportChoice::Copy);   // gang stays Keep Local
    CHECK(review.categoryCopied("playbook"));
    CHECK_FALSE(review.categoryCopied("gang"));
    REQUIRE(review.confirm().outcome == ImportReview::Outcome::Committed);

    std::string copy;
    for (const auto& r : target.list(kSchemaRecordType))
        if (r.id.rfind("playbook_copy_", 0) == 0) copy = r.id;
    REQUIRE_FALSE(copy.empty());
    const OrderedJson copied = target.load(kSchemaRecordType, copy)->json;
    CHECK(copied["fields"][1]["constraints"]["schema"] == copy);   // its own pointer at itself
    const OrderedJson savedCrew = target.load(kSchemaRecordType, "crew")->json;
    CHECK(savedCrew["fields"][0]["constraints"]["itemSchema"] == copy);
    CHECK(savedCrew["fields"][1]["constraints"]["valueConstraints"]["schema"] == copy);
    CHECK(savedCrew["fields"][2]["constraints"]["schema"] == "std.value_contract");   // not a copied one
    CHECK(target.load(kSchemaRecordType, "playbook")->json.dump() == mine.json.dump());
    CHECK(target.load(kSchemaRecordType, "gang")->json.dump() == gangMine.json.dump());   // local, not saved over
}

TEST_CASE("a built-in record that differs from its schema's shape imports with a warning, never a refusal", "[package][import][schema][mig016]") {
    auto item = [](const std::string& id, OrderedJson extra) {
        HomebrewRecord r;
        r.type = "item";
        r.id = id;
        r.name = id;
        r.rulesetId = "dnd5e-2014";
        r.json = OrderedJson{{"id", id}, {"name", id}, {"rulesetId", "dnd5e-2014"}, {"features", OrderedJson::array()}};
        for (auto it = extra.begin(); it != extra.end(); ++it) r.json[it.key()] = it.value();
        return r;
    };
    auto shapeWarnings = [](const PackagePreview& p) {
        std::vector<std::string> out;
        for (const auto& i : p.issues)
            if (i.code == "package_record_shape") out.push_back(i.message + "|" + i.affectedId);
        return out;
    };

    // complete: cost, weight and properties are all there
    const auto fine = preview(packWith({item("hb_fine", OrderedJson{{"cost", "1 gp"}, {"weight", 1}, {"properties", OrderedJson::array()}})}));
    CHECK(fine.blocking.empty());
    CHECK(shapeWarnings(fine).empty());

    // cost, weight and properties missing: the old check only warns, the schema says what is missing, the import still goes
    const auto thin = preview(packWith({item("hb_thin", OrderedJson::object())}));
    CHECK(thin.blocking.empty());
    CHECK(thin.entries.size() == 1);
    const auto lines = shapeWarnings(thin);
    REQUIRE_FALSE(lines.empty());
    CHECK(mentions(lines, "hb_thin"));
    CHECK(mentions(lines, "cost"));
    CHECK(lines[0].substr(lines[0].rfind('|') + 1) == "hb_thin");   // aimed at the record

    // a generic record is not described by a built-in schema: no shape line
    const auto generic = preview(packWith({playbook("hb_a", "A", OrderedJson::array({"bluff"}))}));
    CHECK(shapeWarnings(generic).empty());
}
