// The import review as the window drives it: the same view model calls, the same library, no window. The decisions themselves are tested in
// tests/test_import_review.cpp; this checks that the view model hands them through faithfully (compliance row IMPORT-002).
#include "ui/HomebrewViewModel.h"
#include "ui/ContentService.h"
#include "ui/tests/UiSupport.h"

#include "core/io/JsonMembers.h"
#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QUrl>

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

using apptest::library;

using namespace grimoire;

namespace {

nlohmann::json scenario(const std::string& name) {
    std::ifstream in(std::string(GRIMOIRE_FIXTURES_DIR) + "/parity/cases.json", std::ios::binary);
    std::stringstream text;
    text << in.rdbuf();
    const auto cases = nlohmann::json::parse(text.str());
    for (const auto& c : cases["cases"]) {
        if (c["id"].get<std::string>() == "package-import/" + name) return c["input"];
    }
    FAIL("no scenario " << name);
    return {};
}

void clearLibrary() {
    auto& store = library();
    for (const auto& r : store.list()) store.remove(r.type, r.id);
    for (const auto& p : store.listInstalledPackages()) store.removeInstalledPackage(p.id);   // a package row left by an earlier case would be added to
}

void install(const nlohmann::json& local) {
    for (const auto& e : local) library().save(e["type"].get<std::string>(), OrderedJson::parse(e["item"].dump()));
}

QUrl write(QTemporaryDir& dir, const nlohmann::json& pack) {
    const QString path = dir.filePath("review.grimoire-pack");
    QFile f(path);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(QByteArray::fromStdString(pack.dump()));
    return QUrl::fromLocalFile(path);
}

} // namespace

TEST_CASE("the window's review: cancelling leaves the library as it was, confirming saves once", "[ui][import][req-IMPORT-002]") {
    clearLibrary();
    QTemporaryDir dir;
    const auto input = scenario("fresh");
    HomebrewViewModel vm;

    vm.reviewPackage(write(dir, input["pack"]));
    REQUIRE(vm.importReview().value("open").toBool());
    CHECK(vm.importReview().value("total").toInt() == 11);
    CHECK(vm.importReview().value("toSave").toInt() == 11);
    CHECK(library().list().empty());                       // looking writes nothing

    vm.cancelImport();
    CHECK_FALSE(vm.importReview().value("open").toBool());
    CHECK(library().list().empty());                       // cancelling writes nothing

    vm.reviewPackage(write(dir, input["pack"]));
    const QVariantMap done = vm.confirmImport();
    CHECK(done.value("ok").toBool());
    CHECK(library().list().size() == 11);
    CHECK_FALSE(vm.importReview().value("open").toBool());

    // a second confirmation (a repeated click) finds no review and changes nothing
    const QVariantMap again = vm.confirmImport();
    CHECK_FALSE(again.value("ok").toBool());
    CHECK(library().list().size() == 11);
}

TEST_CASE("the window's review lists content of a type with no built-in table, discloses that it was not checked, and saves it", "[ui][import][generic]") {
    clearLibrary();
    QTemporaryDir dir;
    nlohmann::json pack = scenario("fresh")["pack"];
    pack["genericDefinitions"] = nlohmann::json::array({{{"type", "playbook"},
                                                         {"id", "hb_trickster"},
                                                         {"name", "The Trickster"},
                                                         {"record", {{"id", "hb_trickster"}, {"name", "The Trickster"}, {"moves", {"bluff", "slip away"}}}}}});
    HomebrewViewModel vm;

    vm.reviewPackage(write(dir, pack));
    REQUIRE(vm.importReview().value("open").toBool());
    CHECK(vm.importReview().value("blocking").toStringList().isEmpty());
    CHECK(vm.importReview().value("total").toInt() == 12);   // counted, and now also listed:
    bool listed = false;
    for (const auto& g : vm.importReview().value("content").toList()) {
        const QVariantMap group = g.toMap();
        if (group.value("label").toString() == QStringLiteral("Playbook (custom type)")) {
            listed = group.value("names").toStringList() == QStringList{QStringLiteral("The Trickster")};
        }
    }
    CHECK(listed);
    bool disclosed = false;
    for (const auto& s : vm.importReview().value("issues").toStringList()) disclosed = disclosed || s.contains(QStringLiteral("has not been validated"));
    CHECK(disclosed);
    CHECK(library().list().empty());   // looking writes nothing

    const QVariantMap done = vm.confirmImport();
    CHECK(done.value("ok").toBool());
    const auto saved = library().load("playbook", "hb_trickster");
    REQUIRE(saved.has_value());
    CHECK(saved->json["moves"].size() == 2);
}

TEST_CASE("the window's review: each conflict is decided and only the reviewed selection is saved", "[ui][import][req-IMPORT-002]") {
    clearLibrary();
    QTemporaryDir dir;
    const auto input = scenario("mixed-conflicts");
    install(input["local"]);
    const auto before = library().list().size();
    HomebrewViewModel vm;

    vm.reviewPackage(write(dir, input["pack"]));
    REQUIRE(vm.importReview().value("open").toBool());
    CHECK(vm.importReview().value("conflicts").toList().size() == 2);
    CHECK(vm.importReview().value("identical").toList().size() == 2);
    // nothing chosen: both conflicts keep what is here
    CHECK(vm.importReview().value("toSave").toInt() == 7);

    vm.setImportChoice("class:glyphwright", "copy");
    vm.setImportChoice("race:pandafolk", "replace");
    CHECK(vm.importReview().value("toSave").toInt() == 9);

    const QVariantMap done = vm.confirmImport();
    CHECK(done.value("ok").toBool());
    const auto after = library().list();
    CHECK(after.size() == before + 7 + 1);
    bool copied = false;
    for (const auto& r : after) copied = copied || (r.type == "class" && r.id != "glyphwright" && r.id.rfind("glyphwright_copy_", 0) == 0);
    CHECK(copied);
}

TEST_CASE("the window's review: a library that changed underneath is refused and shown again", "[ui][import][req-IMPORT-002]") {
    clearLibrary();
    QTemporaryDir dir;
    const auto input = scenario("fresh");
    HomebrewViewModel vm;
    vm.reviewPackage(write(dir, input["pack"]));
    REQUIRE(vm.importReview().value("open").toBool());

    // something else puts a different record under an id the file uses
    nlohmann::json other = input["pack"]["homebrew"]["spells"][0];
    other["name"] = "Another version";
    library().save("spell", OrderedJson::parse(other.dump()));

    const QVariantMap refused = vm.confirmImport();
    CHECK_FALSE(refused.value("ok").toBool());
    CHECK(library().list().size() == 1);                  // nothing of the package was written
    CHECK(vm.importReview().value("open").toBool());      // the review is still there, read again
    CHECK_FALSE(vm.importReview().value("note").toString().isEmpty());
    CHECK(vm.importReview().value("conflicts").toList().size() == 1);

    const QVariantMap done = vm.confirmImport();           // the person confirms what they now see
    CHECK(done.value("ok").toBool());
    CHECK(library().list().size() == 11);
}

TEST_CASE("the window's review: a file that fails the checks cannot be confirmed", "[ui][import][req-IMPORT-002]") {
    clearLibrary();
    QTemporaryDir dir;
    const auto input = scenario("blocked-invalid-content");
    HomebrewViewModel vm;
    vm.reviewPackage(write(dir, input["pack"]));
    REQUIRE(vm.importReview().value("open").toBool());
    CHECK_FALSE(vm.importReview().value("blocking").toStringList().isEmpty());
    CHECK_FALSE(vm.confirmImport().value("ok").toBool());
    CHECK(library().list().empty());
}

// The homebrew hub counts what was made by type, whatever the list is filtered to (it names how many there are on each card).
TEST_CASE("the homebrew hub counts what was made by type, whatever the filter", "[ui][homebrew][hub]") {
    clearLibrary();
    HomebrewViewModel vm;
    CHECK(vm.total() == 0);
    CHECK(vm.counts().isEmpty());

    const auto record = [](const char* id, const char* name) { return OrderedJson{{"id", id}, {"name", name}, {"description", "x"}}; };
    library().save("feat", record("hb_a", "Alpha"));
    library().save("feat", record("hb_b", "Beta"));
    library().save("item", record("hb_c", "Gamma"));
    vm.setFilter("item");   // the list shows one, the counts still say everything
    vm.setFilter("");
    HomebrewViewModel fresh;
    CHECK(fresh.total() == 3);
    CHECK(fresh.counts().value("feat").toInt() == 2);
    CHECK(fresh.counts().value("item").toInt() == 1);
    fresh.setFilter("item");
    CHECK(fresh.records().size() == 1);
    CHECK(fresh.total() == 3);
    CHECK(fresh.counts().value("feat").toInt() == 2);
    clearLibrary();
}

TEST_CASE("the records list shows a ruleset tag outside 2014/2024 as itself, not mislabeled (H02)", "[ui][homebrew][req-H02]") {
    clearLibrary();
    library().save("feat", OrderedJson{{"id", "hb_pf"}, {"name", "Pathfinder Feat"}, {"description", "x"}, {"rulesetId", "pf2e"}});
    HomebrewViewModel vm;
    bool found = false;
    for (const auto& row : vm.records()) {
        const QVariantMap m = row.toMap();
        if (m.value("id").toString() == QStringLiteral("hb_pf")) {
            found = true;
            CHECK(m.value("ruleset").toString() == QStringLiteral("pf2e"));
        }
    }
    CHECK(found);
    clearLibrary();
}

TEST_CASE("classResourceChoices names the Monk's Ki pool for the subclass builder's pickers (H06)", "[ui][homebrew][req-H06]") {
    HomebrewViewModel vm;
    bool sawKi = false;
    for (const auto& row : vm.classResourceChoices(QStringLiteral("monk"))) {
        const QVariantMap m = row.toMap();
        if (m.value("id").toString() == QStringLiteral("ki_pool")) {
            sawKi = true;
            CHECK(m.value("label").toString() == QStringLiteral("Ki Points"));
        }
    }
    CHECK(sawKi);
    CHECK(vm.classResourceChoices(QStringLiteral("not_a_real_class")).isEmpty());
}

// ── editing an imported subclass with no homebrewDraft (G18 follow-up) ──────────────────────────────────────────────────

TEST_CASE("an imported subclass with no homebrewDraft is editable, and an untouched save keeps its real mechanics", "[ui][homebrew][req-G18]") {
    clearLibrary();
    // a hand-built compiled subclass (bypassing the builder for setup), classId "cleric" so the view model's own
    // save() path resolves a real hit die from the bundled SRD content -- no homebrewDraft at all, same shape an
    // imported pack record would have
    const OrderedJson compiled = OrderedJson{
        {"id", "order_of_x"},
        {"name", "Order of X"},
        {"classId", "cleric"},
        {"entries", OrderedJson::array({
                        OrderedJson{{"level", 1},
                                    {"choices", OrderedJson::array()},
                                    {"grants", OrderedJson::array({
                                                   OrderedJson{{"kind", "feature"},
                                                               {"value", OrderedJson{{"id", "order_of_x_l1"},
                                                                                     {"name", "Channel the Order"},
                                                                                     {"description", "You channel the order's power."},
                                                                                     {"source", OrderedJson{{"kind", "subclass"}, {"refId", "order_of_x"}}},
                                                                                     {"effects", OrderedJson::array()},
                                                                                     {"actions", OrderedJson::array()},
                                                                                     {"choices", OrderedJson::array()},
                                                                                     {"passive", true}}}},
                                                   OrderedJson{{"kind", "resource"},
                                                               {"value", OrderedJson{{"resourceId", "order_pool"}, {"name", "Order Points"}, {"maximum", 3}}}},
                                               })},
                                    {"hpDie", 8}},
                    })}};
    library().save("subclass", compiled);

    HomebrewViewModel vm;
    bool foundEditable = false;
    for (const auto& row : vm.records()) {
        if (row.toMap().value("id").toString() == QStringLiteral("order_of_x")) foundEditable = row.toMap().value("editable").toBool();
    }
    CHECK(foundEditable);

    const QVariantMap draft = vm.draftFor(QStringLiteral("subclass"), QStringLiteral("order_of_x"));
    REQUIRE(draft.value("levelFeatures").toList().size() == 1);

    const QVariantMap result = vm.save(QStringLiteral("subclass"), draft, QStringLiteral("order_of_x"));
    INFO(result.value("errors").toStringList().join(" ").toStdString());
    CHECK(result.value("ok").toBool());

    const auto saved = library().load("subclass", "order_of_x");
    REQUIRE(saved.has_value());
    // the resource grant survived the round trip -- checked field by field, not by raw object equality: going
    // through the QML-facing QVariantMap bridge (draftFor/save) re-sorts object keys alphabetically along the way,
    // which is a cosmetic difference in this codebase's QML layer, not a sign anything was actually lost
    const OrderedJson* level1 = nullptr;
    for (const auto& entry : saved->json["entries"]) {
        if (entry.value("level", -1) == 1) {
            level1 = &entry;
            break;
        }
    }
    REQUIRE(level1 != nullptr);
    REQUIRE((*level1)["grants"].size() == 2);
    CHECK((*level1)["grants"][0]["kind"] == "feature");
    CHECK((*level1)["grants"][0]["value"]["name"] == "Channel the Order");
    CHECK((*level1)["grants"][1]["kind"] == "resource");
    CHECK((*level1)["grants"][1]["value"]["resourceId"] == "order_pool");
    CHECK((*level1)["grants"][1]["value"]["maximum"] == 3);
    clearLibrary();
}

// Audit of 2026-12-07, finding 7: the draft had one row per feature, so a level that grants no feature (only a choice or a resource) had
// no row, and a save left that level out: renaming someone's subclass took away its level 3 choice.
TEST_CASE("an imported subclass keeps its levels that grant no feature through a rename, a save and a second edit", "[ui][homebrew][req-G18]") {
    clearLibrary();
    const OrderedJson feature = OrderedJson{{"kind", "feature"},
                                            {"value", OrderedJson{{"id", "order_of_z_l1"},
                                                                  {"name", "Channel the Order"},
                                                                  {"description", "Power."},
                                                                  {"source", OrderedJson{{"kind", "subclass"}, {"refId", "order_of_z"}}},
                                                                  {"effects", OrderedJson::array()},
                                                                  {"passive", true}}}};
    const OrderedJson toolChoice =
        OrderedJson{{"id", "order_of_z_l3_tool"}, {"kind", "tool"}, {"count", 1}, {"from", OrderedJson::array({"smiths_tools", "brewers_supplies"})}};
    const OrderedJson pool =
        OrderedJson{{"kind", "resource"}, {"value", OrderedJson{{"resourceId", "order_z_pool"}, {"name", "Order Points"}, {"maximum", 2}}}};
    const OrderedJson compiled =
        OrderedJson{{"id", "order_of_z"},
                    {"name", "Order of Z"},
                    {"classId", "cleric"},
                    {"entries", OrderedJson::array({
                                    OrderedJson{{"level", 1}, {"choices", OrderedJson::array()}, {"grants", OrderedJson::array({feature})}, {"hpDie", 8}},
                                    OrderedJson{{"level", 3}, {"choices", OrderedJson::array({toolChoice})}, {"grants", OrderedJson::array()}, {"hpDie", 8}},
                                    OrderedJson{{"level", 6}, {"choices", OrderedJson::array()}, {"grants", OrderedJson::array({pool})}, {"hpDie", 8}},
                                })}};
    library().save("subclass", compiled);
    auto levelOf = [](const OrderedJson& record, int level) -> OrderedJson {
        for (const auto& entry : grimoire::arrayOrEmpty(record, "entries"))
            if (grimoire::intMember(entry, "level") == level) return entry;
        return OrderedJson();
    };

    HomebrewViewModel vm;
    for (const char* name : {"Order of Z, Renamed", "Order of Z, Again"}) {   // the second edit opens the draft the first save kept
        QVariantMap draft = vm.draftFor(QStringLiteral("subclass"), QStringLiteral("order_of_z"));
        draft["name"] = QString::fromLatin1(name);
        const QVariantMap result = vm.save(QStringLiteral("subclass"), draft, QStringLiteral("order_of_z"));
        INFO(result.value("errors").toStringList().join(" ").toStdString());
        REQUIRE(result.value("ok").toBool());
        const auto saved = library().load("subclass", "order_of_z");
        REQUIRE(saved.has_value());
        INFO(name);
        CHECK(saved->json["name"] == name);
        const OrderedJson level3 = levelOf(saved->json, 3);
        REQUIRE(grimoire::arrayOrEmpty(level3, "choices").size() == 1);
        CHECK(level3["choices"][0]["id"] == "order_of_z_l3_tool");
        const OrderedJson level6 = levelOf(saved->json, 6);
        REQUIRE(grimoire::arrayOrEmpty(level6, "grants").size() == 1);
        CHECK(level6["grants"][0]["value"]["resourceId"] == "order_z_pool");
        CHECK(level6["grants"][0]["value"]["maximum"] == 2);
        CHECK(grimoire::arrayOrEmpty(levelOf(saved->json, 1), "grants").size() == 1);
    }
    clearLibrary();
}

// ── a drafted subclass's player choices survive save and reopen (Phase 2 follow-up fix) ────────────────────────────────

TEST_CASE("a subclass's feature-pool player choices, including a has_option prerequisite, round-trip through save and draftFor",
          "[ui][homebrew][req-PLAN-P2]") {
    clearLibrary();
    HomebrewViewModel vm;

    QVariantMap draft = vm.blankDraft(QStringLiteral("subclass"));
    draft["name"] = QStringLiteral("Order of Y");
    draft["classId"] = QStringLiteral("cleric");

    QVariantMap pool = vm.blankChoice(QStringLiteral("feature_pool"));
    pool["level"] = 3;
    pool["count"] = QStringLiteral("1");
    QVariantMap foundation = vm.blankTrait(QStringLiteral("Foundation"));
    QVariantMap capstone = vm.blankTrait(QStringLiteral("Capstone"));
    QVariantList options;
    options << QVariantMap{{"trait", foundation}, {"minLevel", QString()}};
    options << QVariantMap{{"trait", capstone}, {"minLevel", QString()}, {"requiresOptionName", QStringLiteral("Foundation")}};
    pool["options"] = options;
    draft["levelChoices"] = QVariantList{pool};

    const QVariantMap result = vm.save(QStringLiteral("subclass"), draft, QString());
    REQUIRE(result.value("ok").toBool());
    const QString id = result.value("id").toString();
    REQUIRE_FALSE(id.isEmpty());

    // the compiled record actually carries the prerequisite (not just the draft-side UI state)
    const auto saved = library().load("subclass", id.toStdString());
    REQUIRE(saved.has_value());
    const OrderedJson* level3 = nullptr;
    for (const auto& entry : saved->json["entries"]) {
        if (entry.value("level", -1) == 3) {
            level3 = &entry;
            break;
        }
    }
    REQUIRE(level3 != nullptr);
    REQUIRE((*level3)["choices"].size() == 1);
    const OrderedJson& compiledPool = (*level3)["choices"][0];
    REQUIRE(compiledPool["pool"].size() == 2);
    CHECK_FALSE(compiledPool["pool"][0].contains("requires"));
    REQUIRE(compiledPool["pool"][1].contains("requires"));
    CHECK(compiledPool["pool"][1]["requires"][0]["kind"] == "has_option");
    CHECK(compiledPool["pool"][1]["requires"][0]["optionId"] == compiledPool["pool"][0]["id"]);

    // and reopening the builder (draftFor) shows the same choice back, not an empty "Player choices" step --
    // this is the bug fixed alongside Phase 2: a subclass's homebrewDraft never preserved levelChoices at all
    const QVariantMap reopened = vm.draftFor(QStringLiteral("subclass"), id);
    const QVariantList reopenedChoices = reopened.value("levelChoices").toList();
    REQUIRE(reopenedChoices.size() == 1);
    const QVariantList reopenedOptions = reopenedChoices[0].toMap().value("options").toList();
    REQUIRE(reopenedOptions.size() == 2);
    CHECK(reopenedOptions[0].toMap().value("trait").toMap().value("name").toString() == QStringLiteral("Foundation"));
    CHECK(reopenedOptions[1].toMap().value("requiresOptionName").toString() == QStringLiteral("Foundation"));
    clearLibrary();
}

// ── "Start a homebrew copy of this" from the official catalog (Phase 5) ────────────────────────────────────────────────

TEST_CASE("draftFromOfficial reconstructs an editable draft from a real SRD item, and saving it never touches the original", "[ui][homebrew][req-PLAN-P5]") {
    clearLibrary();
    HomebrewViewModel vm;

    const QVariantMap draft = vm.draftFromOfficial(QStringLiteral("item"), QStringLiteral("dnd5e-2014"), QStringLiteral("dagger"));
    REQUIRE(draft.value("name").toString() == QStringLiteral("Dagger"));

    // saved with an EMPTY existingId: this must create a brand new homebrew record, never silently overwrite or
    // shadow the official "dagger" by reusing its id
    QVariantMap editable = draft;
    editable["name"] = QStringLiteral("Dagger of Testing");
    const QVariantMap result = vm.save(QStringLiteral("item"), editable, QString());
    REQUIRE(result.value("ok").toBool());
    const QString newId = result.value("id").toString();
    CHECK(newId != QStringLiteral("dagger"));

    const auto official = library().load("item", "dagger");
    CHECK_FALSE(official.has_value());   // the official record was never written into the homebrew store at all

    const auto copy = library().load("item", newId.toStdString());
    REQUIRE(copy.has_value());
    CHECK(copy->json.value("name", std::string()) == "Dagger of Testing");
    clearLibrary();
}

TEST_CASE("draftFromOfficial on an unknown id falls back to a blank draft, not a crash", "[ui][homebrew][req-PLAN-P5]") {
    HomebrewViewModel vm;
    const QVariantMap draft = vm.draftFromOfficial(QStringLiteral("item"), QStringLiteral("dnd5e-2014"), QStringLiteral("no_such_item_xyz"));
    CHECK(draft.value("name").toString().isEmpty());
}

// ── standalone Feature authoring (G19, second half) ─────────────────────────────────────────────────────────────────────

TEST_CASE("a standalone homebrew Feature saves, is editable, and lists under type \"feature\"", "[ui][homebrew][req-G19]") {
    clearLibrary();
    HomebrewViewModel vm;

    QVariantMap draft = vm.blankDraft(QStringLiteral("feature"));
    draft["name"] = QStringLiteral("Keen Senses");
    draft["source"] = QStringLiteral("Homebrew");
    draft["description"] = QStringLiteral("Something granted outside the feat system.");
    QVariantMap trait = draft.value("trait").toMap();
    trait["effectKind"] = QStringLiteral("stat_bonus");
    trait["statTarget"] = QStringLiteral("initiative");
    trait["statOperation"] = QStringLiteral("add");
    trait["statAmount"] = QStringLiteral("2");
    draft["trait"] = trait;

    const QVariantMap result = vm.save(QStringLiteral("feature"), draft, QString());
    REQUIRE(result.value("ok").toBool());
    const QString id = result.value("id").toString();
    REQUIRE_FALSE(id.isEmpty());

    bool found = false;
    bool editable = false;
    for (const auto& row : vm.records()) {
        const QVariantMap m = row.toMap();
        if (m.value("type").toString() == QStringLiteral("feature") && m.value("id").toString() == id) {
            found = true;
            editable = m.value("editable").toBool();
        }
    }
    CHECK(found);
    CHECK(editable);

    // draftFor round-trips the saved draft back out (the same reason feat edits still show the original form)
    const QVariantMap reopened = vm.draftFor(QStringLiteral("feature"), id);
    CHECK(reopened.value("name").toString() == QStringLiteral("Keen Senses"));
    CHECK(reopened.value("description").toString() == QStringLiteral("Something granted outside the feat system."));
    clearLibrary();
}

// ── shared homebrew editor fields (H01, H03, H04, H05) ──────────────────────────────────────────────────────────────────

TEST_CASE("Source/Source link save as origin for a type other than feat/feature, and draftFor reads it back", "[ui][homebrew][req-H01]") {
    clearLibrary();
    HomebrewViewModel vm;

    QVariantMap draft = vm.blankDraft(QStringLiteral("item"));
    CHECK(draft.value("origin").toMap().isEmpty());   // blankDraft seeds an empty map, not undefined
    draft["name"] = QStringLiteral("Blade of the Archivist");
    draft["category"] = QStringLiteral("weapon");
    draft["weaponClass"] = QStringLiteral("martial");
    draft["weaponRangeSel"] = QStringLiteral("melee");
    QVariantMap origin;
    origin["name"] = QStringLiteral("Homebrew Compendium Vol. 2");
    origin["link"] = QStringLiteral("https://example.test/compendium");
    draft["origin"] = origin;

    const QVariantMap result = vm.save(QStringLiteral("item"), draft, QString());
    INFO(result.value("errors").toStringList().join(", ").toStdString());
    REQUIRE(result.value("ok").toBool());
    const QString id = result.value("id").toString();

    auto* library = ContentService::instance().library();
    REQUIRE(library != nullptr);
    const auto saved = library->load("item", id.toStdString());
    REQUIRE(saved.has_value());
    REQUIRE(saved->json.contains("origin"));
    CHECK(saved->json["origin"]["name"] == "Homebrew Compendium Vol. 2");
    CHECK(saved->json["origin"]["link"] == "https://example.test/compendium");

    const QVariantMap reopened = vm.draftFor(QStringLiteral("item"), id);
    CHECK(reopened.value("origin").toMap().value("name").toString() == QStringLiteral("Homebrew Compendium Vol. 2"));
    CHECK(reopened.value("origin").toMap().value("link").toString() == QStringLiteral("https://example.test/compendium"));
    clearLibrary();
}

TEST_CASE("an Unarmored Defense trait's ability cap compiles into the feature's own formula effect", "[ui][homebrew][req-H03]") {
    clearLibrary();
    HomebrewViewModel vm;

    QVariantMap draft = vm.blankDraft(QStringLiteral("feat"));
    draft["name"] = QStringLiteral("Iron Hide");
    draft["source"] = QStringLiteral("Homebrew");
    draft["description"] = QStringLiteral("Your skin is tough.");
    QVariantMap trait = draft.value("trait").toMap();
    trait["effectKind"] = QStringLiteral("unarmored_defense");
    trait["unarmoredBase"] = QStringLiteral("10");
    trait["unarmoredAbilities"] = QStringList{"dex", "con"};
    QVariantMap caps;
    caps["con"] = QStringLiteral("3");
    trait["unarmoredCaps"] = caps;
    draft["trait"] = trait;

    const QVariantMap result = vm.save(QStringLiteral("feat"), draft, QString());
    INFO(result.value("errors").toStringList().join(", ").toStdString());
    REQUIRE(result.value("ok").toBool());

    auto* library = ContentService::instance().library();
    REQUIRE(library != nullptr);
    const auto saved = library->load("feat", result.value("id").toString().toStdString());
    REQUIRE(saved.has_value());
    const OrderedJson& effects = saved->json["feature"]["effects"];
    REQUIRE(effects.size() == 1);
    CHECK(effects[0]["type"] == "base_ac_formula");
    REQUIRE(effects[0].contains("formulaAbilityCap"));
    CHECK(effects[0]["formulaAbilityCap"]["con"] == 3);
    CHECK_FALSE(effects[0]["formulaAbilityCap"].contains("dex"));   // dex was never given a cap, so it stays uncapped
    clearLibrary();
}

TEST_CASE("a custom action type saves and compiles its activation as the generic \"free\" kind", "[ui][homebrew][req-H04]") {
    clearLibrary();
    HomebrewViewModel vm;

    QVariantMap draft = vm.blankDraft(QStringLiteral("feat"));
    draft["name"] = QStringLiteral("Reflexive Ward");
    draft["source"] = QStringLiteral("Homebrew");
    draft["description"] = QStringLiteral("You throw up a ward.");
    QVariantMap trait = draft.value("trait").toMap();
    trait["effectKind"] = QStringLiteral("resource_ability");
    trait["name"] = QStringLiteral("Reflexive Ward");
    trait["description"] = QStringLiteral("You throw up a ward.");
    trait["actionType"] = QStringLiteral("other");
    trait["actionTypeOther"] = QStringLiteral("Reflexive");
    trait["uses"] = QStringLiteral("1");
    trait["recharge"] = QStringLiteral("long_rest");
    draft["trait"] = trait;

    // round-trips through draftFor unchanged (the field itself isn't dropped by the save path)
    const QVariantMap result = vm.save(QStringLiteral("feat"), draft, QString());
    INFO(result.value("errors").toStringList().join(", ").toStdString());
    REQUIRE(result.value("ok").toBool());
    const QVariantMap reopened = vm.draftFor(QStringLiteral("feat"), result.value("id").toString());
    CHECK(reopened.value("trait").toMap().value("actionTypeOther").toString() == QStringLiteral("Reflexive"));

    auto* library = ContentService::instance().library();
    REQUIRE(library != nullptr);
    const auto saved = library->load("feat", result.value("id").toString().toStdString());
    REQUIRE(saved.has_value());
    CHECK(saved->json["feature"]["activation"]["actionType"] == "free");   // "other" compiles to the generic "free" action kind
    clearLibrary();
}

// ── installed-package inventory and removal (G17) ──────────────────────────────────────────────────────────────────────

TEST_CASE("installedPackages and removePackage round-trip through the view model", "[ui][homebrew][req-G17]") {
    clearLibrary();
    QTemporaryDir dir;
    const auto input = scenario("fresh");
    HomebrewViewModel vm;

    vm.reviewPackage(write(dir, input["pack"]));
    REQUIRE(vm.confirmImport().value("ok").toBool());
    REQUIRE(library().list().size() == 11);

    const QVariantList packages = vm.installedPackages();
    REQUIRE(packages.size() == 1);
    const QVariantMap pkg = packages[0].toMap();
    CHECK(pkg.value("id").toString() == QStringLiteral("pkg_fixture"));
    CHECK(pkg.value("name").toString() == QStringLiteral("Ash Kit"));
    CHECK(pkg.value("author").toString() == QStringLiteral("A. Smith"));
    CHECK(pkg.value("version").toString() == QStringLiteral("1.2.0"));
    CHECK(pkg.value("itemCount").toInt() == 11);
    CHECK_FALSE(pkg.value("composition").toString().isEmpty());

    // nothing uses any of this package's records, so nothing is affected (a real report is in test_pack_management_ui.cpp)
    CHECK(vm.packageChangePreview(pkg.value("id").toString(), QStringLiteral("remove")).value("affected").toList().isEmpty());

    const QVariantMap removed = vm.removePackage(pkg.value("id").toString());
    CHECK(removed.value("ok").toBool());
    CHECK(removed.value("removed").toInt() == 11);
    CHECK(library().list().empty());
    CHECK(vm.installedPackages().isEmpty());

    // removing an id that is no longer installed is refused, not a crash
    const QVariantMap again = vm.removePackage(pkg.value("id").toString());
    CHECK_FALSE(again.value("ok").toBool());
}
