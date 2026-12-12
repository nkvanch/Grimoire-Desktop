// Step 6A: the schema registries are part of the application. A category that exists only as data (a made-up "coc.occupation")
// is defined, imported through the window's real review, validated against its schema, listed, and kept; the D&D screens and the
// review's existing behaviour are untouched (they have their own tests). The window's calls only; no QML here (see test_generic_form_ui.cpp).
#include "ui/HomebrewViewModel.h"
#include "ui/ContentService.h"
#include "ui/tests/UiSupport.h"

#include "core/homebrew/GenericPackage.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/ruleset/dnd5e/Dnd5eSchemasV2.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QTemporaryDir>
#include <QUrl>

using apptest::library;

using namespace grimoire;

namespace {

void clearLibrary() {
    auto& store = library();
    for (const auto& r : store.list()) store.remove(r.type, r.id);
    ContentService::instance().reloadHomebrew();
}

const char* const kCredit = R"({"id":"coc.credit","rulesetId":"coc7e","part":true,"fields":[
    {"id":"min","kind":"number","constraints":{"integer":true,"min":0,"max":99}},
    {"id":"max","kind":"number","constraints":{"integer":true,"min":0,"max":99}}]})";
const char* const kOccupation = R"({"id":"coc.occupation","rulesetId":"coc7e","label":"Occupation","fields":[
    {"id":"name","kind":"text","label":"Name"},
    {"id":"era","kind":"enum","constraints":{"options":["1920s","modern"]}},
    {"id":"credit","kind":"object","constraints":{"schema":"coc.credit"}},
    {"id":"notes","kind":"text","constraints":{"optional":true}}]})";
const char* const kGood = R"({"id":"antiquarian","name":"Antiquarian","era":"1920s","credit":{"min":30,"max":70},"unlisted":{"keep":["me",1.50]}})";
const char* const kBad = R"({"id":"drifter","name":"Drifter","era":"1890s","credit":{"min":30,"max":170}})";

HomebrewRecord record(const char* type, const char* text, const char* ruleset = "coc7e") {
    HomebrewRecord r;
    r.type = type;
    const OrderedJson j = OrderedJson::parse(text);
    r.id = j.value("id", std::string());
    r.name = j.value("name", j.value("label", r.id));
    r.rulesetId = ruleset;
    r.json = j;
    return r;
}

QUrl writePack(QTemporaryDir& dir, const std::vector<HomebrewRecord>& records) {
    PackageMeta meta;
    meta.name = "Occupations";
    meta.nowMs = 1700000000000;
    const QString path = dir.filePath("occupations.grimoire-pack");
    QFile f(path);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QByteArray::fromStdString(exportPackage(records, meta)));
    return QUrl::fromLocalFile(path);
}

QVariantMap categoryNamed(const HomebrewViewModel& vm, const QString& id) {
    for (const auto& c : vm.categories())
        if (c.toMap().value("id").toString() == id) return c.toMap();
    return {};
}

} // namespace

TEST_CASE("the application owns the schema registries, with the built-in schemas and nothing else to begin with", "[ui][app][schema][req-STEP6A]") {
    clearLibrary();
    const auto bundle = ContentService::instance().schemas();
    REQUIRE(bundle != nullptr);
    CHECK(bundle->problem().empty());
    CHECK(bundle->schemas().find("dnd5e.class.v2") != nullptr);
    CHECK(bundle->userSchemaIds().empty());
    HomebrewViewModel vm;
    CHECK(vm.categories().isEmpty());
}

TEST_CASE("a package that defines a category and fills it is reviewed, checked against that schema, and kept", "[ui][app][import][req-STEP6A]") {
    clearLibrary();
    QTemporaryDir dir;
    HomebrewViewModel vm;

    vm.reviewPackage(writePack(dir, {record("schema", kCredit), record("schema", kOccupation), record("coc.occupation", kGood)}));
    REQUIRE(vm.importReview().value("open").toBool());
    CHECK(vm.importReview().value("blocking").toStringList().isEmpty());
    CHECK(vm.importReview().value("total").toInt() == 3);
    for (const auto& s : vm.importReview().value("issues").toStringList())
        CHECK_FALSE(s.contains(QStringLiteral("has not been validated")));   // it was checked
    bool listedByLabel = false;
    for (const auto& g : vm.importReview().value("content").toList()) {
        const QVariantMap group = g.toMap();
        if (group.value("label").toString().contains(QStringLiteral("Occupation")))
            listedByLabel = group.value("names").toStringList() == QStringList{QStringLiteral("Antiquarian")};
    }
    CHECK(listedByLabel);
    CHECK(library().list().empty());   // looking writes nothing

    REQUIRE(vm.confirmImport().value("ok").toBool());
    CHECK(library().list().size() == 3);
    const auto stored = library().load("coc.occupation", "antiquarian");
    REQUIRE(stored.has_value());
    CHECK(stored->json.at("unlisted") == OrderedJson::parse(R"({"keep":["me",1.50]})"));   // the unknown member arrived untouched

    // the category is known to the application now, listed (the part is not), and counted
    CHECK(ContentService::instance().schemas()->isUserSchema("coc.occupation"));
    const QVariantMap cat = categoryNamed(vm, "coc.occupation");
    CHECK(cat.value("label").toString() == QStringLiteral("Occupation"));
    CHECK(cat.value("count").toInt() == 1);
    CHECK(categoryNamed(vm, "coc.credit").isEmpty());
    CHECK(vm.categories().size() == 1);
    // and its record is in the list, editable through the generic form
    bool inList = false;
    for (const auto& r : vm.records()) {
        const QVariantMap row = r.toMap();
        if (row.value("type").toString() == QStringLiteral("coc.occupation")) {
            inList = true;
            CHECK(row.value("typeLabel").toString() == QStringLiteral("Occupation"));
            CHECK(row.value("editable").toBool());
        }
    }
    CHECK(inList);
}

TEST_CASE("a record that breaks its category's schema cannot be confirmed, whether the schema is in the package or already installed",
          "[ui][app][import][req-STEP6A]") {
    clearLibrary();
    QTemporaryDir dir;
    HomebrewViewModel vm;

    vm.reviewPackage(writePack(dir, {record("schema", kCredit), record("schema", kOccupation), record("coc.occupation", kBad)}));
    REQUIRE(vm.importReview().value("open").toBool());
    const QStringList blocking = vm.importReview().value("blocking").toStringList();
    REQUIRE_FALSE(blocking.isEmpty());
    const QString all = blocking.join('\n');
    CHECK(all.contains(QStringLiteral("era")));
    CHECK(all.contains(QStringLiteral("credit.max")));
    CHECK_FALSE(vm.confirmImport().value("ok").toBool());
    CHECK(library().list().empty());
    vm.cancelImport();

    // install the category properly, then offer a package that holds only a bad record
    library().save("schema", OrderedJson::parse(kCredit));
    library().save("schema", OrderedJson::parse(kOccupation));
    ContentService::instance().reloadHomebrew();
    vm.reviewPackage(writePack(dir, {record("coc.occupation", kBad)}));
    CHECK_FALSE(vm.importReview().value("blocking").toStringList().isEmpty());
    vm.cancelImport();
    vm.reviewPackage(writePack(dir, {record("coc.occupation", kGood)}));
    CHECK(vm.importReview().value("blocking").toStringList().isEmpty());
    CHECK(vm.confirmImport().value("ok").toBool());
}

TEST_CASE("a category that cannot be used is refused with the reason, and its records with it", "[ui][app][import][req-STEP6A]") {
    clearLibrary();
    QTemporaryDir dir;
    HomebrewViewModel vm;
    const char* alien = R"({"id":"coc.alien","rulesetId":"coc7e","fields":[{"id":"x","kind":"hologram"}]})";
    vm.reviewPackage(writePack(dir, {record("schema", alien), record("coc.alien", R"({"id":"a1","name":"A1","x":1})")}));
    REQUIRE(vm.importReview().value("open").toBool());
    const QString all = vm.importReview().value("blocking").toStringList().join('\n');
    CHECK(all.contains(QStringLiteral("hologram")));
    CHECK_FALSE(vm.confirmImport().value("ok").toBool());
    CHECK(library().list().empty());
    vm.cancelImport();

    // a package cannot take over a built-in schema's id
    vm.reviewPackage(writePack(dir, {record("schema", R"({"id":"dnd5e.class.v2","fields":[]})", "dnd5e-2014")}));
    CHECK_FALSE(vm.importReview().value("blocking").toStringList().isEmpty());
    vm.cancelImport();
}

TEST_CASE("defining a category by hand checks it the same way and keeps it as a record", "[ui][app][schema][req-STEP6A]") {
    clearLibrary();
    HomebrewViewModel vm;

    QVariantMap bad = vm.defineCategory(QStringLiteral(R"({"id":"dnd5e.mine","fields":[]})"));
    CHECK_FALSE(bad.value("ok").toBool());
    CHECK_FALSE(bad.value("errors").toStringList().isEmpty());
    bad = vm.defineCategory(QStringLiteral("{ not json"));
    CHECK_FALSE(bad.value("ok").toBool());
    bad = vm.defineCategory(QStringLiteral(R"({"id":"coc.alien","fields":[{"id":"x","kind":"hologram"}]})"));
    CHECK_FALSE(bad.value("ok").toBool());
    CHECK(bad.value("errors").toStringList().join(' ').contains(QStringLiteral("hologram")));
    CHECK(library().list().empty());   // nothing half-kept

    // a category that points at a shape that is not defined yet is refused; defining the shape first makes it work
    const QString occupation = QString::fromUtf8(kOccupation);
    CHECK_FALSE(vm.defineCategory(occupation).value("ok").toBool());
    REQUIRE(vm.defineCategory(QString::fromUtf8(kCredit)).value("ok").toBool());
    const QVariantMap ok = vm.defineCategory(occupation);
    REQUIRE(ok.value("ok").toBool());
    CHECK(ok.value("id").toString() == QStringLiteral("coc.occupation"));
    CHECK(vm.categories().size() == 1);
    CHECK(categoryNamed(vm, "coc.occupation").value("count").toInt() == 0);
    CHECK(library().load("schema", "coc.occupation").has_value());

    // the definition can be read back to be edited, and redefining replaces it
    CHECK(OrderedJson::parse(vm.categoryJson(QStringLiteral("coc.occupation")).toStdString().c_str()).at("label") == "Occupation");
    QString edited = occupation;
    edited.replace(QStringLiteral("\"label\":\"Occupation\""), QStringLiteral("\"label\":\"Trade\""));
    REQUIRE(vm.defineCategory(edited).value("ok").toBool());
    CHECK(categoryNamed(vm, "coc.occupation").value("label").toString() == QStringLiteral("Trade"));
    CHECK(library().list("schema").size() == 2);

    // changing a shape other categories rely on, so that they would stop working, is refused and changes nothing
    const QVariantMap breaking = vm.defineCategory(QStringLiteral(R"({"id":"coc.credit","part":true,"fields":[{"id":"x","kind":"hologram"}]})"));
    CHECK_FALSE(breaking.value("ok").toBool());
    CHECK(ContentService::instance().schemas()->isUserSchema("coc.occupation"));
}

TEST_CASE("the built-in D&D schemas are reachable through the application and check a real class", "[ui][app][schema][req-STEP6A]") {
    clearLibrary();
    const auto bundle = ContentService::instance().schemas();
    const OrderedJson cls = OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8},"entryRequirements":{"predicate":"is_a_wizard"}})");
    bool flagged = false;
    for (const auto& i : bundle->check("dnd5e.class.v2", cls))
        flagged = flagged || (i.severity == Severity::Error && i.message.find("is_a_wizard") != std::string::npos);
    CHECK(flagged);   // an unregistered requirement predicate is an error in the application too
    CHECK(bundle->check("dnd5e.class.v2", OrderedJson::parse(R"({"id":"c","name":"C","health":{"hitDie":8}})")).empty());
}

TEST_CASE("exporting a custom category warns that the phone app will not read it", "[ui][app][export][mig021]") {
    clearLibrary();
    QTemporaryDir dir;
    HomebrewViewModel vm;
    vm.reviewPackage(writePack(dir, {record("schema", kCredit), record("schema", kOccupation), record("coc.occupation", kGood)}));
    REQUIRE(vm.confirmImport().value("ok").toBool());

    QVariantList custom;
    custom << QVariantMap{{"type", "coc.occupation"}, {"id", "antiquarian"}};
    QStringList warnings = vm.packagePlan(custom).value("warnings").toStringList();
    bool told = false;
    for (const auto& w : warnings) told = told || (w.contains(QStringLiteral("phone app")) && w.contains(QStringLiteral("coc.occupation")));
    CHECK(told);

    // a built-in record alone carries no such warning
    library().save("feat", OrderedJson::parse(R"({"id":"hb_plain_feat","name":"Plain","description":"x"})"));
    QVariantList plain;
    plain << QVariantMap{{"type", "feat"}, {"id", "hb_plain_feat"}};
    for (const auto& w : vm.packagePlan(plain).value("warnings").toStringList()) CHECK_FALSE(w.contains(QStringLiteral("phone app")));
}

// A pack's tool, put in the shared catalog for one test and taken out again whatever the test does.
struct PackToolInstalled {
    PackToolInstalled() {
        ContentService::instance().catalog().setHomebrew("dnd5e.tool", OrderedJson{{"id", "astrolabe"}, {"name", "Astrolabe"}, {"group", "optics"}});
        ContentService::instance().announce();
    }
    ~PackToolInstalled() {
        ContentService::instance().catalog().removeHomebrew("dnd5e.tool", "astrolabe");
        ContentService::instance().announce();
    }
};

TEST_CASE("the builder offers a pack's tools, and its compiler accepts them", "[ui][homebrew][vocabulary]") {
    // The builder and the compiler read the same vocabulary, the installed packs' entries with the books' (backlog: a pack's skill or
    // weapon type did not reach everywhere): a pack's tool and its group are offered, and a choice of them is not refused.
    const PackToolInstalled installed;
    HomebrewViewModel vm;
    QStringList ids;
    for (const QVariant& row : vm.choiceOptions(QStringLiteral("tool"))) ids << row.toMap().value(QStringLiteral("id")).toString();
    QStringList groups;
    for (const QVariant& row : vm.choiceCategories(QStringLiteral("tool"))) groups << row.toMap().value(QStringLiteral("id")).toString();
    CHECK(ids.contains(QStringLiteral("thieves_tools")));
    CHECK(ids.contains(QStringLiteral("astrolabe")));
    CHECK(groups.contains(QStringLiteral("optics")));
    const QVariantMap draft{{"localId", "t"}, {"kind", "tool"}, {"count", "1"}, {"poolMode", "restricted"}, {"restrictedIds", QStringList{"astrolabe"}}};
    CHECK(vm.choiceErrors(draft).isEmpty());
}

// Backlog 2/03's leftover, as the phone app does: a record whose category is chosen as Import As Copy goes with the copy whatever is chosen
// for it, so the review says so instead of asking, and a record of it that is the same as one here is not counted as skipped.
TEST_CASE("the review does not ask about records of a category imported as a copy", "[ui][app][import]") {
    clearLibrary();
    QTemporaryDir dir;
    HomebrewViewModel vm;
    library().save("schema", OrderedJson::parse(kCredit));
    library().save("schema", OrderedJson::parse(kOccupation));
    library().save("coc.occupation", OrderedJson::parse(kGood));
    const char* const kSame = R"({"id":"dilettante","name":"Dilettante","era":"modern","credit":{"min":50,"max":99}})";
    library().save("coc.occupation", OrderedJson::parse(kSame));
    ContentService::instance().reloadHomebrew();

    OrderedJson theirs = OrderedJson::parse(kOccupation);
    theirs["label"] = "Their occupation";
    OrderedJson antiquarian = OrderedJson::parse(kGood);
    antiquarian["name"] = "Their Antiquarian";
    vm.reviewPackage(writePack(dir, {record("schema", kCredit), record("schema", theirs.dump().c_str()), record("coc.occupation", antiquarian.dump().c_str()),
                                     record("coc.occupation", kSame)}));
    REQUIRE(vm.importReview().value("open").toBool());
    REQUIRE(vm.importReview().value("blocking").toStringList().isEmpty());
    auto row = [&](const QString& key) {
        for (const auto& c : vm.importReview().value("conflicts").toList())
            if (c.toMap().value("key").toString() == key) return c.toMap();
        return QVariantMap();
    };
    auto identicalIds = [&] {
        QStringList ids;
        for (const auto& c : vm.importReview().value("identical").toList()) ids << c.toMap().value("id").toString();
        ids.sort();
        return ids;
    };
    CHECK_FALSE(row(QStringLiteral("coc.occupation:antiquarian")).value("withCopy").toBool());
    CHECK(identicalIds() == QStringList{QStringLiteral("coc.credit"), QStringLiteral("dilettante")});

    vm.setImportChoice(QStringLiteral("schema:coc.occupation"), QStringLiteral("copy"));
    CHECK(row(QStringLiteral("coc.occupation:antiquarian")).value("withCopy").toBool());
    CHECK_FALSE(row(QStringLiteral("schema:coc.occupation")).value("withCopy").toBool());   // the category itself is still a choice
    CHECK(identicalIds() == QStringList{QStringLiteral("coc.credit")});
    vm.cancelImport();
    clearLibrary();
}
