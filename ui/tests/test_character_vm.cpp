// The character view model as the window drives it, without the window: creating refuses what cannot be a character and leaves the
// store alone (DATA-009), and a character that refers to content that is not installed opens whole and says what is missing (DATA-008).
#include "ui/tests/UiSupport.h"
#include "ui/BackupViewModel.h"
#include "ui/CampaignViewModel.h"
#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"
#include "ui/EncounterViewModel.h"
#include "ui/tests/EnvFor.h"
#include "ui/RulesetService.h"
#include "ui/HomebrewViewModel.h"

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/state/RevisionStore.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QVariantMap>

#include <sqlite3.h>

#include <functional>
#include <string>

using namespace grimoire;

namespace {

QVariantMap stats(int value = 12) {
    QVariantMap s;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) s.insert(QString::fromLatin1(a), value);
    return s;
}

QVariantMap spec() {
    QVariantMap v;
    v.insert("name", "Test Fighter");
    v.insert("rulesetId", "dnd5e-2014");
    v.insert("classId", "fighter");
    v.insert("raceId", "human");
    v.insert("backgroundId", "acolyte");
    v.insert("level", 1);
    v.insert("stats", stats());
    return v;
}

QUrl fixture(const std::string& relative) { return QUrl::fromLocalFile(QString::fromStdString(std::string(GRIMOIRE_FIXTURES_DIR) + "/" + relative)); }

// a 2024 Sorcerer/Acolyte, for the background-swap tests (G06): built through createNew against the real bundled
// packs, not a fixture file, so it's never out of step with whatever content actually ships
QVariantMap backgroundSwapSpec() {
    QVariantMap v;
    v.insert("name", "Test Sorcerer");
    v.insert("rulesetId", "dnd5e-2024");
    v.insert("classId", "sorcerer_2024");
    v.insert("raceId", "human_2024");
    v.insert("backgroundId", "acolyte_2024");
    v.insert("level", 1);
    v.insert("stats", stats());
    return v;
}

// the fighter fixture, with a companion-granting feature spliced in (G08)
[[maybe_unused]] QUrl fixtureWithCompanionFeature(const std::string& grantFeatureId) {
    static QTemporaryDir dir;
    QFile in(fixture("synthetic/choices-5e-fighter-L1.json").toLocalFile());
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto doc = OrderedJson::parse(in.readAll().toStdString());
    doc["entity"]["features"].push_back(OrderedJson{{"id", grantFeatureId},
                                                    {"name", grantFeatureId},
                                                    {"isActive", true},
                                                    {"effects", OrderedJson::array()},
                                                    {"actions", OrderedJson::array()},
                                                    {"choices", OrderedJson::array()},
                                                    {"passive", true}});
    const QString path = dir.path() + "/" + QString::fromStdString(grantFeatureId) + ".json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.dump()));
    out.close();
    return QUrl::fromLocalFile(path);
}

// a minimal feature value, as applyGrant's "feature" branch would have granted it for a pool pick
OrderedJson poolFeatureValue(const std::string& id) {
    return OrderedJson{{"id", id},
                       {"name", id},
                       {"source", OrderedJson{{"kind", "class"}, {"refId", "fighter"}}},
                       {"level", 1},
                       {"isActive", true},
                       {"effects", OrderedJson::array()},
                       {"actions", OrderedJson::array()},
                       {"choices", OrderedJson::array()}};
}

// the fighter fixture, with a resolved, swappable feature_pool choice spliced in: two options, "opt_b" depending on
// "opt_a" via has_option (so replaceablePoolOptions can show a real blockedBy) -- G06
QUrl fixtureWithPoolChoice() {
    static QTemporaryDir dir;
    QFile in(fixture("synthetic/choices-5e-fighter-L1.json").toLocalFile());
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto doc = OrderedJson::parse(in.readAll().toStdString());
    OrderedJson& entity = doc["entity"];

    OrderedJson optA = OrderedJson{{"id", "opt_a"}, {"label", "Option A"}, {"value", poolFeatureValue("feat_opt_a")}};
    OrderedJson optB = OrderedJson{{"id", "opt_b"},
                                   {"label", "Option B"},
                                   {"requires", OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", "opt_a"}, {"label", "Option A"}}})},
                                   {"value", poolFeatureValue("feat_opt_b")}};
    OrderedJson optC = OrderedJson{{"id", "opt_c"}, {"label", "Option C"}, {"value", poolFeatureValue("feat_opt_c")}};

    OrderedJson def = OrderedJson::object();
    def["id"] = "ui_pool_choice";
    def["kind"] = "feature_pool";
    def["count"] = 2;
    def["pool"] = OrderedJson::array({optA, optB, optC});
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = true;
    def["replace"] = OrderedJson{{"timing", "level_up"}, {"rule", "Whenever you gain a level, you can replace this."}};

    OrderedJson state = OrderedJson::object();
    state["id"] = "ui_pool_choice";
    state["definition"] = def;
    state["grantedAt"] = 1;
    state["resolved"] = true;
    state["selections"] = OrderedJson::array({"opt_a", "opt_b"});
    entity["choices"].push_back(state);
    entity["features"].push_back(poolFeatureValue("feat_opt_a"));
    entity["features"].push_back(poolFeatureValue("feat_opt_b"));

    const QString path = dir.path() + "/pool-choice.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.dump()));
    out.close();
    return QUrl::fromLocalFile(path);
}

HomebrewStore& homebrewLibrary() {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    return *store;
}

void clearHomebrewLibrary() {
    auto& store = homebrewLibrary();
    for (const auto& r : store.list()) store.remove(r.type, r.id);
}

} // namespace

TEST_CASE("a request that cannot be a character is refused and nothing is kept", "[ui][creation][req-DATA-009]") {
    CharacterViewModel vm;
    REQUIRE(vm.kept()->findCharacters("Test").isEmpty());
    REQUIRE_FALSE(vm.loaded());

    const auto refuse = [&](const char* what, const std::function<void(QVariantMap&)>& change) {
        INFO(what);
        QVariantMap v = spec();
        change(v);
        const QString reason = vm.creation()->createNew(v);
        CHECK_FALSE(reason.isEmpty());
        CHECK_FALSE(vm.loaded());
        CHECK(vm.kept()->findCharacters("Test").isEmpty());
    };
    refuse("no name", [](QVariantMap& v) { v.insert("name", ""); });
    refuse("level 0", [](QVariantMap& v) { v.insert("level", 0); });
    refuse("level 25", [](QVariantMap& v) { v.insert("level", 25); });
    refuse("an unknown class", [](QVariantMap& v) { v.insert("classId", "no_such_class"); });
    refuse("a score of 0", [](QVariantMap& v) { v.insert("stats", stats(0)); });
    refuse("a score of 99", [](QVariantMap& v) { v.insert("stats", stats(99)); });
}

TEST_CASE("a good request makes one character; a later refusal leaves it as it was", "[ui][creation][req-DATA-009]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(spec()).isEmpty());
    REQUIRE(vm.loaded());
    CHECK(vm.name() == "Test Fighter");
    CHECK(vm.kept()->findCharacters("Test Fighter").size() == 1);

    QVariantMap bad = spec();
    bad.insert("name", "Should Not Exist");
    bad.insert("level", 0);
    CHECK_FALSE(vm.creation()->createNew(bad).isEmpty());
    CHECK(vm.loaded());
    CHECK(vm.name() == "Test Fighter");
    CHECK(vm.kept()->findCharacters("Test Fighter").size() == 1);
}

TEST_CASE("a character that refers to content that is not installed opens, keeps it, and names what is missing", "[ui][content-refs][req-DATA-008]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/missing-content.json"));
    REQUIRE(vm.loaded());
    const QStringList missing = vm.versions()->missingContent();
    CHECK(missing.size() == 6);
    const auto has = [&](const char* type, const char* id) {
        return missing.contains(QStringLiteral("%1 \u201C%2\u201D").arg(QString::fromLatin1(type), QString::fromLatin1(id)));
    };
    CHECK(has("race", "ghost_race"));
    CHECK(has("class", "ghost_class"));
    CHECK(has("subclass", "ghost_subclass"));
    CHECK(has("background", "ghost_background"));
    CHECK(has("spell", "ghost_spell"));
    CHECK(has("item", "ghost_item"));

    // an ordinary character reports nothing missing
    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    CHECK(vm.versions()->missingContent().isEmpty());
}

TEST_CASE("a character file with nothing in it but an id opens, and the sheet reads no member that is not there", "[ui][robustness]") {
    // only a file made by hand or by another tool looks like this; a JSON_CHECKS build (core/io/JsonChecks.h) turns a read of a missing member
    // into a failure here, where a Release build would read past the end of the character
    QTemporaryDir dir;
    REQUIRE(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("bare.json"));
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(R"({"format": "grimoire-character", "version": 1, "exportedAt": "2026-12-04T00:00:00.000Z", "entity": {"id": "bare_entity"}})");
    out.close();

    CharacterViewModel vm;
    vm.openFile(QUrl::fromLocalFile(path));
    REQUIRE(vm.loaded());
    CHECK(vm.hp() == 0);
    CHECK(vm.maxHp() == 0);
    CHECK_FALSE(vm.play()->deathSaves().value("atZero").toBool());
    vm.kept()->deleteStored(QStringLiteral("bare_entity"));
}

// ── the list of kept characters, deleting one, putting it back (CHAR-DELETE-001) ──────────────────────────────────────────────

namespace {

QString makeCharacter(CharacterViewModel& vm, const char* name) {
    QVariantMap v = spec();
    v.insert("name", name);
    REQUIRE(vm.creation()->createNew(v).isEmpty());
    return vm.currentId();
}

QByteArray read(const QString& path) {
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return f.readAll();
}

} // namespace

TEST_CASE("the kept characters are listed with what the list shows", "[ui][characters][req-CHAR-DELETE-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.kept()->storedCharacters().isEmpty());
    const QString first = makeCharacter(vm, "Aldric Vale");
    const QString second = makeCharacter(vm, "Brenna Holt");

    const QVariantList list = vm.kept()->storedCharacters();
    REQUIRE(list.size() == 2);
    QStringList names;
    int current = 0;
    for (const auto& row : list) {
        const QVariantMap m = row.toMap();
        names << m.value("name").toString();
        if (m.value("current").toBool()) {
            ++current;
            CHECK(m.value("id").toString() == second);
        }
        CHECK_FALSE(m.value("subtitle").toString().isEmpty());
        CHECK(m.value("maxHp").toInt() > 0);
    }
    CHECK(names.contains("Aldric Vale"));
    CHECK(names.contains("Brenna Holt"));
    CHECK(current == 1);
    CHECK(first != second);
}

namespace {

// the path to every member of `node`, down to `depth` levels
void membersOf(const OrderedJson& node, int depth, const OrderedJson::json_pointer& at, std::vector<OrderedJson::json_pointer>& out) {
    if (depth == 0) return;
    if (node.is_object()) {
        for (auto it = node.begin(); it != node.end(); ++it) {
            const OrderedJson::json_pointer member = at / it.key();   // a copy: `out` grows below
            out.push_back(member);
            membersOf(it.value(), depth - 1, member, out);
        }
    } else if (node.is_array()) {
        for (size_t i = 0; i < node.size(); ++i) {
            const OrderedJson::json_pointer member = at / i;
            out.push_back(member);
            membersOf(node[i], depth - 1, member, out);
        }
    }
}

} // namespace

// Audit of 2026-12-07, finding 3: hit points written as text were saved on open, and from then on the list of characters threw at every start.
TEST_CASE("a character file with a member of the wrong kind opens or is refused, and the list of characters still reads", "[ui][characters][security]") {
    CharacterViewModel vm;
    makeCharacter(vm, "Aldric Vale");
    const OrderedJson good = OrderedJson::parse(read(fixture("characters/TEST-Wizard-2024-L5.json").toLocalFile()).toStdString());
    QTemporaryDir dir;
    const QString path = dir.filePath("character.json");
    auto openAndList = [&](const OrderedJson& document) {
        QFile out(path);
        REQUIRE(out.open(QIODevice::WriteOnly | QIODevice::Truncate));
        out.write(QByteArray::fromStdString(document.dump()));
        out.close();
        vm.openFile(QUrl::fromLocalFile(path));
        return vm.kept()->storedCharacters().size();
    };

    OrderedJson textHp = good;
    textHp["entity"]["resources"]["hp"]["current"] = "20";
    qsizetype listed = 0;
    REQUIRE_NOTHROW(listed = openAndList(textHp));
    CHECK(listed >= 1);

    // every member two levels down, as other kinds of value in turn. Run once three levels down with null and an empty list as well (5,850
    // files, over three minutes): none threw.
    std::vector<OrderedJson::json_pointer> paths;
    membersOf(good["entity"], 2, OrderedJson::json_pointer("/entity"), paths);
    const OrderedJson kinds[] = {"x", 7, OrderedJson::object()};
    for (const auto& member : paths) {
        for (const OrderedJson& other : kinds) {
            if (good[member].type() == other.type()) continue;
            OrderedJson document = good;
            document[member] = other;
            INFO(member.to_string() << " as " << other.dump());
            REQUIRE_NOTHROW(listed = openAndList(document));
            REQUIRE(listed >= 1);
        }
    }
}

TEST_CASE("a deleted character leaves a copy and can be put back", "[ui][characters][req-CHAR-DELETE-001]") {
    CharacterViewModel vm;
    const QString keep = makeCharacter(vm, "Keeper Moss");
    const QString doomed = makeCharacter(vm, "Doomed Finch");
    REQUIRE(vm.kept()->storedCharacters().size() == 2);

    // what the copy must hold: the character as exported
    QTemporaryDir out;
    const QString exported = out.filePath("before.json");
    REQUIRE(vm.kept()->exportStored(doomed, QUrl::fromLocalFile(exported)).isEmpty());
    const QByteArray before = read(exported);

    const QString why = vm.kept()->deleteStored(doomed);
    CHECK(why.isEmpty());
    CHECK(vm.kept()->lastDeleted() == "Doomed Finch");
    CHECK_FALSE(vm.loaded());   // it was the open one
    const QVariantList after = vm.kept()->storedCharacters();
    REQUIRE(after.size() == 1);
    CHECK(after.front().toMap().value("id").toString() == keep);

    // the copy is on disk and is the character, byte for byte
    const QDir folder(vm.kept()->deletedFolder());
    const QStringList copies = folder.entryList({"Doomed Finch*.json"}, QDir::Files);
    REQUIRE(copies.size() == 1);
    CHECK(read(folder.filePath(copies.front())) == before);

    // undo puts it back
    CHECK(vm.kept()->undoDelete());
    CHECK(vm.kept()->lastDeleted().isEmpty());
    CHECK(vm.kept()->storedCharacters().size() == 2);
    CHECK_FALSE(vm.kept()->undoDelete());   // nothing more to put back
    vm.openStored(doomed);
    REQUIRE(vm.loaded());
    CHECK(vm.name() == "Doomed Finch");
}

TEST_CASE("a character is not deleted when its copy cannot be made", "[ui][characters][req-CHAR-DELETE-001]") {
    CharacterViewModel vm;
    const QString id = makeCharacter(vm, "Safe Wren");

    // a folder that cannot exist: a path below a plain file
    QTemporaryDir dir;
    const QString blocker = dir.filePath("not-a-folder");
    {
        QFile f(blocker);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write("x");
    }
    {
        EnvFor deletedDir("GRIMOIRE_DELETED_DIR", (blocker + "/deleted").toUtf8());
        const QString why = vm.kept()->deleteStored(id);
        CHECK_FALSE(why.isEmpty());
        CHECK(vm.kept()->storedCharacters().size() == 1);
        CHECK(vm.loaded());
        CHECK(vm.kept()->lastDeleted().isEmpty());
    }
    CHECK(vm.kept()->deleteStored(QStringLiteral("no-such-id")).isEmpty() == false);
}

// ── the Builder's draft: the character is made, its choices taken, and nothing is kept until it is committed ──────────────────

TEST_CASE("a draft is a character that is kept nowhere until it is committed", "[ui][builder][draft][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const QString keeper = makeCharacter(vm, "Already Kept");
    REQUIRE(vm.kept()->storedCharacters().size() == 1);

    QVariantMap v = spec();
    v.insert("name", "Drafted Rowan");
    v.insert("classId", "wizard");
    v.insert("level", 3);
    REQUIRE(vm.creation()->beginDraft(v).isEmpty());
    CHECK(vm.drafting());
    CHECK(vm.name() == "Drafted Rowan");
    CHECK(vm.kept()->storedCharacters().size() == 1);   // not kept

    // what has to be decided, by group, and one decision taken on the draft
    const QVariantMap progress = vm.progression()->choiceProgress();
    CHECK(progress.value("skills").toMap().value("total").toInt() >= 1);
    CHECK(progress.value("equipment").toMap().value("total").toInt() >= 1);
    CHECK(progress.value("spells").toMap().value("total").toInt() >= 1);
    const QVariantList equipment = vm.progression()->choicesOf("equipment");
    REQUIRE_FALSE(equipment.isEmpty());
    CHECK_FALSE(equipment.front().toMap().value("resolved").toBool());
    QString choiceId = equipment.front().toMap().value("id").toString();
    QVariantMap row;
    for (const auto& c : vm.progression()->pendingChoices())
        if (c.toMap().value("id").toString() == choiceId) row = c.toMap();
    REQUIRE_FALSE(row.isEmpty());
    const QVariantList options = row.value("options").toList();
    REQUIRE_FALSE(options.isEmpty());
    vm.progression()->resolvePending(choiceId, row.value("mode").toString(), QStringList{options.front().toMap().value("id").toString()});
    CHECK(vm.progression()->choiceProgress().value("equipment").toMap().value("done").toInt() == 1);
    CHECK(vm.progression()->choicesOf("equipment").front().toMap().value("resolved").toBool());
    CHECK(vm.kept()->storedCharacters().size() == 1);   // still not kept

    // a rename on the draft
    vm.creation()->setDraftName("Rowan Vale");
    CHECK(vm.name() == "Rowan Vale");

    // committing keeps it, with the choice taken
    REQUIRE(vm.creation()->commitDraft().isEmpty());
    CHECK_FALSE(vm.drafting());
    const QVariantList kept = vm.kept()->storedCharacters();
    REQUIRE(kept.size() == 2);
    QStringList names;
    for (const auto& r : kept) names << r.toMap().value("name").toString();
    CHECK(names.contains("Rowan Vale"));
    CHECK(vm.progression()->choiceProgress().value("equipment").toMap().value("done").toInt() == 1);
    CHECK(keeper != vm.currentId());
}

TEST_CASE("discarding a draft gives back the character that was open, and opening another ends it", "[ui][builder][draft][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const QString first = makeCharacter(vm, "Open Before");
    const QString second = makeCharacter(vm, "Also Kept");
    vm.openStored(first);
    REQUIRE(vm.name() == "Open Before");

    QVariantMap v = spec();
    v.insert("name", "Never Kept");
    REQUIRE(vm.creation()->beginDraft(v).isEmpty());
    CHECK(vm.name() == "Never Kept");
    vm.creation()->discardDraft();
    CHECK_FALSE(vm.drafting());
    CHECK(vm.name() == "Open Before");
    CHECK(vm.currentId() == first);
    CHECK(vm.kept()->storedCharacters().size() == 2);

    // drafting, then opening a kept character: the draft is gone and the sheet is the one asked for
    REQUIRE(vm.creation()->beginDraft(v).isEmpty());
    vm.openStored(second);
    CHECK_FALSE(vm.drafting());
    CHECK(vm.name() == "Also Kept");
    CHECK(vm.kept()->storedCharacters().size() == 2);

    // a draft that cannot be made says why and changes nothing
    QVariantMap bad = spec();
    bad.insert("level", 0);
    CHECK_FALSE(vm.creation()->beginDraft(bad).isEmpty());
    CHECK_FALSE(vm.drafting());
    CHECK(vm.name() == "Also Kept");
}

TEST_CASE("a species, a class and a background can be read in full before they are picked", "[ui][builder][detail][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const QVariantMap elf = vm.creation()->creationDetail("species", "elf");
    CHECK(elf.value("title").toString() == "Elf");
    CHECK(elf.value("facts").toList().size() >= 1);          // the ability scores it adds
    CHECK(elf.value("sections").toList().size() >= 4);       // darkvision, fey ancestry, ...

    const QVariantMap wizard = vm.creation()->creationDetail("class", "wizard");
    CHECK(wizard.value("title").toString() == "Wizard");
    QStringList labels;
    for (const auto& f : wizard.value("facts").toList()) labels << f.toMap().value("label").toString();
    CHECK(labels.contains("Hit die"));
    CHECK(labels.contains("Saving throws"));
    CHECK(wizard.value("sections").toList().size() >= 3);    // its features, by level
    CHECK(labels.contains("Subclass"));
    CHECK(labels.contains("Ability improvements"));

    const QVariantMap acolyte = vm.creation()->creationDetail("background", "acolyte");
    CHECK(acolyte.value("title").toString() == "Acolyte");
    CHECK(acolyte.value("sections").toList().size() >= 2);

    CHECK(vm.creation()->creationDetail("class", "no_such_class").isEmpty());

    // the lists the builder shows carry a line about each thing
    const QVariantMap options = vm.creation()->creationOptions("dnd5e-2014");
    bool anySummary = false, anyBonus = false;
    for (const auto& s : options.value("species").toList()) {
        if (!s.toMap().value("summary").toString().isEmpty()) anySummary = true;
        if (!s.toMap().value("bonus").toString().isEmpty()) anyBonus = true;
    }
    CHECK(anySummary);
    CHECK(anyBonus);
}

TEST_CASE("an unfinished character is kept in a file and comes back with the choices taken on it", "[ui][builder][draft][req-CREATE-FLOW-001]") {
    QTemporaryDir dir;
    const EnvFor envRestore("GRIMOIRE_BUILDER_DRAFT_FILE", dir.filePath("builder-draft.json").toUtf8());
    {
        CharacterViewModel vm;
        QVariantMap v = spec();
        v.insert("name", "Rowan Vale");
        v.insert("classId", "wizard");
        v.insert("level", 3);
        REQUIRE(vm.creation()->beginDraft(v).isEmpty());
        const QVariantList equipment = vm.progression()->choicesOf("equipment");
        REQUIRE_FALSE(equipment.isEmpty());
        const QString choiceId = equipment.front().toMap().value("id").toString();
        QVariantMap row;
        for (const auto& c : vm.progression()->pendingChoices())
            if (c.toMap().value("id").toString() == choiceId) row = c.toMap();
        REQUIRE_FALSE(row.isEmpty());
        vm.progression()->resolvePending(choiceId, row.value("mode").toString(),
                                         QStringList{row.value("options").toList().front().toMap().value("id").toString()});
        vm.creation()->saveBuilderDraft(QStringLiteral("{\"name\":\"Rowan Vale\",\"stepId\":\"equipment\"}"));
    }

    // a later run of the app: it is there, with what was chosen
    CharacterViewModel again;
    const QVariantMap saved = again.creation()->savedBuilderDraft();
    REQUIRE(saved.value("exists").toBool());
    CHECK(saved.value("hasDocument").toBool());
    CHECK(saved.value("name").toString() == "Rowan Vale");
    CHECK(saved.value("state").toString().contains("equipment"));
    CHECK_FALSE(again.drafting());
    CHECK(again.kept()->storedCharacters().isEmpty());   // nothing was kept as a character

    REQUIRE(again.creation()->restoreSavedDraftDocument());
    CHECK(again.drafting());
    CHECK(again.name() == "Rowan Vale");
    CHECK(again.progression()->choiceProgress().value("equipment").toMap().value("done").toInt() == 1);
    CHECK(again.kept()->storedCharacters().isEmpty());   // still not kept

    again.creation()->clearSavedBuilderDraft();
    CHECK_FALSE(again.creation()->savedBuilderDraft().value("exists").toBool());
    CHECK_FALSE(again.creation()->restoreSavedDraftDocument());
}

TEST_CASE("the lists the builder shows say where each thing comes from", "[ui][builder][detail][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const QVariantMap options = vm.creation()->creationOptions("dnd5e-2014");
    for (const char* key : {"species", "classes", "backgrounds"}) {
        const QVariantList list = options.value(key).toList();
        REQUIRE_FALSE(list.isEmpty());
        for (const auto& entry : list) {
            INFO(key << " " << entry.toMap().value("name").toString().toStdString());
            CHECK_FALSE(entry.toMap().value("source").toString().isEmpty());
        }
    }
    // the SRD ones say so
    bool sawSrd = false;
    for (const auto& entry : options.value("species").toList()) {
        if (entry.toMap().value("source").toString() == "SRD 5.1") sawSrd = true;
    }
    CHECK(sawSrd);
    // `srd` on a record means the 5.1 document; what the 5.2 document holds is no less free (audit of 2026-12-28, 11)
    const QVariantMap of2024 = vm.creation()->creationOptions("dnd5e-2024");
    for (const char* key : {"species", "classes", "backgrounds"}) {
        for (const auto& entry : of2024.value(key).toList()) {
            INFO(key << " " << entry.toMap().value("id").toString().toStdString());
            CHECK(entry.toMap().value("source").toString() == QStringLiteral("SRD 5.2"));
        }
    }
}

TEST_CASE("the detail of a class comes in layers: a summary, its features, and the table of levels", "[ui][builder][detail][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const QVariantMap wizard = vm.creation()->creationDetail("class", "wizard");
    const QVariantMap meta = wizard.value("meta").toMap();
    CHECK(meta.value("role").toString() == "Arcane Controller");
    CHECK(meta.value("primary").toString() == "Intelligence");
    CHECK(meta.value("complexity").toString() == "Complex");
    CHECK(meta.value("keyMechanics").toStringList().contains("Arcane Recovery"));
    CHECK_FALSE(meta.value("recommendation").toString().isEmpty());

    const QVariantList features = wizard.value("features").toList();
    REQUIRE_FALSE(features.isEmpty());
    CHECK(features.front().toMap().value("level").toInt() == 1);
    CHECK_FALSE(features.front().toMap().value("text").toString().isEmpty());

    const QVariantList table = wizard.value("progression").toList();
    REQUIRE(table.size() == 20);
    const QVariantMap level1 = table.front().toMap();
    CHECK(level1.value("level").toInt() == 1);
    CHECK(level1.value("slots").toString() == "2 \u00d7 1st");
    CHECK(table[3].toMap().value("improvement").toBool());   // level 4
    // every tier is told, not only the highest: level 3 is four 1st and two 2nd, level 20 is all nine
    CHECK(table[2].toMap().value("slots").toString() == "4 \u00d7 1st, 2 \u00d7 2nd");
    CHECK(table[19].toMap().value("slots").toString() ==
          "4 \u00d7 1st, 3 \u00d7 2nd, 3 \u00d7 3rd, 3 \u00d7 4th, 3 \u00d7 5th, 2 \u00d7 6th, 2 \u00d7 7th, 1 \u00d7 8th, 1 \u00d7 9th");
    CHECK(level1.value("slotTiers").toList().size() == 1);
    QList<int> level20;
    for (const auto& n : table[19].toMap().value("slotTiers").toList()) level20 << n.toInt();
    CHECK(level20 == QList<int>({4, 3, 3, 3, 3, 2, 2, 1, 1}));

    // a fighter has no slots; the 2024 id is the same class
    CHECK(vm.creation()->creationDetail("class", "fighter").value("progression").toList().front().toMap().value("slots").toString().isEmpty());
    CHECK(vm.creation()->creationDetail("class", "wizard_2024").value("meta").toMap().value("role").toString() == "Arcane Controller");

    const QVariantMap elf = vm.creation()->creationDetail("species", "elf");
    CHECK(elf.value("traits").toList().size() >= 4);
    CHECK_FALSE(elf.value("subraces").toList().isEmpty());
    CHECK_FALSE(elf.value("subraces").toList().front().toMap().value("traits").toList().isEmpty());
}

TEST_CASE("the lists carry what the filters narrow them by", "[ui][builder][detail][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const QVariantMap options = vm.creation()->creationOptions("dnd5e-2014");

    bool anyCaster = false, anyMartial = false;
    for (const auto& c : options.value("classes").toList()) {
        const QVariantMap m = c.toMap();
        const QString type = m.value("casterType").toString();
        CHECK((type == "Full Caster" || type == "Half Caster" || type == "Pact Magic" || type == "Martial"));
        CHECK((type == "Pact Magic") == (m.value("id") == "warlock"));
        if (type == "Full Caster") anyCaster = true;
        if (type == "Martial") anyMartial = true;
        CHECK_FALSE(m.value("saves").toStringList().isEmpty());
        CHECK(m.value("hitDie").toInt() > 0);
    }
    CHECK(anyCaster);
    CHECK(anyMartial);

    bool human = false, elfRaisesDex = false, anySubraces = false, anyDarkvision = false;
    for (const auto& s : options.value("species").toList()) {
        const QVariantMap m = s.toMap();
        if (m.value("hasSubraces").toBool()) anySubraces = true;
        if (m.value("darkvision").toBool()) anyDarkvision = true;
        if (m.value("id").toString() == "elf" && m.value("bonusAbilities").toStringList().contains("dex")) elfRaisesDex = true;
        if (m.value("id").toString() == "human") human = m.value("bonusAbilities").toStringList().size() == 6;
    }
    CHECK(human);
    CHECK(elfRaisesDex);
    CHECK(anySubraces);
    CHECK(anyDarkvision);

    bool acolyteTrainsInsight = false;
    for (const auto& b : options.value("backgrounds").toList()) {
        const QVariantMap m = b.toMap();
        if (m.value("id").toString() == "acolyte") acolyteTrainsInsight = m.value("skills").toStringList().contains("insight");   // the id; the lists name it
    }
    CHECK(acolyteTrainsInsight);
}

// ── manual resource adjustment (G11) ──────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("setCustomResource clamps, persists and refuses an unknown id", "[ui][resources][req-G11]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));   // has one custom resource: second_wind_pool, 1/1
    REQUIRE(vm.loaded());

    const auto findSecondWind = [&]() -> QVariantMap {
        for (const auto& row : vm.play()->resourcePools()) {
            const QVariantMap m = row.toMap();
            if (m.value("id").toString() == QStringLiteral("second_wind_pool")) return m;
        }
        return {};
    };
    REQUIRE_FALSE(findSecondWind().isEmpty());
    CHECK(findSecondWind().value("current").toInt() == 1);

    vm.play()->setCustomResource("second_wind_pool", 0);
    CHECK(findSecondWind().value("current").toInt() == 0);

    vm.play()->setCustomResource("second_wind_pool", 999);   // clamped to maximum (1)
    CHECK(findSecondWind().value("current").toInt() == 1);

    vm.play()->setCustomResource("second_wind_pool", -5);   // clamped to 0
    CHECK(findSecondWind().value("current").toInt() == 0);

    const QString before = vm.message();
    vm.play()->setCustomResource("no_such_resource", 1);
    CHECK(vm.message() != before);
    CHECK(findSecondWind().value("current").toInt() == 0);   // unchanged
}

// ── explainStat (G05) ─────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("explainStat is reachable from the view model for every newly-wired stat", "[ui][explain][req-G05]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());

    const auto nonEmpty = [&](const char* stat) {
        const QVariantList rows = vm.explainStat(QString::fromLatin1(stat));
        INFO(stat);
        return !rows.isEmpty();
    };
    CHECK(nonEmpty("dex"));
    CHECK(nonEmpty("save_str"));
    CHECK(nonEmpty("athletics"));
    CHECK(nonEmpty("initiative"));
    CHECK(nonEmpty("passivePerception"));

    // speed and AC are explained since 2026-11-19 (tests/test_explain_ac_speed.cpp); the character has no spellcasting or Martial Arts to explain
    CHECK(nonEmpty("speed"));
    CHECK(nonEmpty("ac"));
    CHECK(vm.explainStat("spellSaveDC").isEmpty());
    CHECK(vm.explainStat("kiSaveDC").isEmpty());

    // the newly-added display properties agree with what explainStat sums to
    int perceptionTotal = 0;
    for (const auto& row : vm.explainStat("passivePerception")) perceptionTotal += row.toMap().value("value").toInt();
    CHECK(perceptionTotal == vm.passives().value("perception").toInt());
    CHECK_FALSE(vm.spells()->spellSaveDC().isValid());   // the fighter has no spellcasting
    CHECK_FALSE(vm.kiSaveDC().isValid());
}

// the properties no other test reads, pinned before the refresh stages that fill them moved into the parts (backlog 3/01)
TEST_CASE("the parts show what the open character's refresh worked out", "[ui][parts]") {
    CharacterViewModel vm;
    QVariantMap wizard = spec();
    wizard.insert("name", "Test Wizard");
    wizard.insert("classId", "wizard");
    REQUIRE(vm.creation()->createNew(wizard).isEmpty());

    REQUIRE(vm.spells()->spellSaveDC().isValid());
    CHECK(vm.spells()->spellAttackBonus().toInt() == vm.spells()->spellSaveDC().toInt() - 8);
    CHECK(vm.bag()->attunementLimit() == 3);
    CHECK_FALSE(vm.play()->needsHitDiceChoice());
    CHECK(vm.play()->summonables().isEmpty());
    QStringList offered;
    for (const QVariant& c : vm.play()->conditionChoices()) offered << c.toMap().value("id").toString();
    CHECK(offered.contains(QStringLiteral("poisoned")));
    CHECK(offered.contains(QStringLiteral("exhaustion")));
    CHECK(vm.play()->exhaustion() == 0);
    vm.play()->addCondition(QStringLiteral("exhaustion"), 0);
    CHECK(vm.play()->exhaustion() == 1);
}

// ── undo/redo and the mechanical history (G01) ───────────────────────────────────────────────────────────────────────────

TEST_CASE("undo and redo restore the exact previous document", "[ui][undo][req-G01]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    REQUIRE_FALSE(vm.canUndo());
    REQUIRE_FALSE(vm.canRedo());
    const int fullHp = vm.hp();

    vm.play()->damageForm(5, QString(), false);
    CHECK(vm.hp() == fullHp - 5);
    REQUIRE(vm.canUndo());
    CHECK_FALSE(vm.canRedo());

    vm.undo();
    CHECK(vm.hp() == fullHp);
    CHECK_FALSE(vm.canUndo());
    CHECK(vm.canRedo());

    vm.redo();
    CHECK(vm.hp() == fullHp - 5);
    CHECK(vm.canUndo());
    CHECK_FALSE(vm.canRedo());
}

// Undo puts back the whole character as it was before the last recorded step. A level-up, an item, a note are kept without being recorded, so one
// made after a recorded step would be taken back with it (found by the audit of 2026-12-07): the history ends there instead.
TEST_CASE("undo never takes back a change it does not record: a level gained after damage stays", "[ui][undo][req-G01]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.play()->damageForm(5, QString(), false);
    REQUIRE(vm.canUndo());
    const int maxHpBefore = vm.maxHp();

    vm.progression()->levelUp(QStringLiteral("fighter"), 0);
    REQUIRE(vm.maxHp() > maxHpBefore);

    vm.undo();   // there is nothing it can take back without the level
    CHECK(vm.maxHp() > maxHpBefore);
    CHECK_FALSE(vm.canUndo());
    CHECK_FALSE(vm.canRedo());
}

TEST_CASE("the undo stack caps at 50 entries", "[ui][undo][req-G01]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    for (int i = 0; i < 60; ++i) vm.play()->addTempHp(i + 1);   // each raises the temporary hit points: a step that changes nothing is not a step

    int undoCount = 0;
    while (vm.canUndo() && undoCount < 1000) {
        vm.undo();
        ++undoCount;
    }
    CHECK(undoCount == 50);
}

// Audit of 2026-12-07, finding 16: the kept character's history stays while a draft is open; undo put its older state in the draft's place
// while the app still took it for the draft, and "Create" then saved it over the kept character.
TEST_CASE("undo and redo wait while a draft is open", "[ui][undo][draft][req-G01]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.play()->damageForm(3, QString(), false);
    REQUIRE(vm.canUndo());
    QVariantMap v = spec();
    v.insert("name", "Drafted Rowan");
    v.insert("classId", "wizard");
    v.insert("level", 3);
    REQUIRE(vm.creation()->beginDraft(v).isEmpty());
    REQUIRE(vm.drafting());
    CHECK_FALSE(vm.canUndo());
    CHECK_FALSE(vm.canRedo());
    vm.undo();
    vm.redo();
    CHECK(vm.drafting());
    CHECK(vm.name() == "Drafted Rowan");
}

TEST_CASE("opening a different character clears the undo/redo stacks", "[ui][undo][req-G01]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.play()->damageForm(3, QString(), false);
    REQUIRE(vm.canUndo());

    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    CHECK_FALSE(vm.canUndo());
    CHECK_FALSE(vm.canRedo());
}

TEST_CASE("the timeline lists what happened, newest first", "[ui][undo][req-G01]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.play()->damageForm(2, QString(), false);
    vm.play()->heal(1);

    const QVariantList rows = vm.timeline();
    REQUIRE(rows.size() >= 2);
    CHECK(rows[0].toMap().value("label").toString() == QStringLiteral("Healing"));   // most recent first
    CHECK(rows[1].toMap().value("label").toString() == QStringLiteral("Damage"));
    CHECK(rows[0].toMap().value("category").toString() == QStringLiteral("combat"));
}

// ── previews (G04) ────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("previewShortRest and previewLongRest show rows without touching the live character", "[ui][preview][req-G04]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.play()->damageForm(5, QString(), false);
    const int hpBeforePreview = vm.hp();

    const QVariantList rows = vm.play()->previewShortRest();
    CHECK(vm.hp() == hpBeforePreview);   // the preview never mutated the live document, nor does a short rest auto-heal
    (void)rows;

    const QVariantList longRows = vm.play()->previewLongRest({});
    CHECK(vm.hp() == hpBeforePreview);
    bool sawHp = false;
    for (const auto& row : longRows) sawHp = sawHp || row.toMap().value("label").toString() == QStringLiteral("Hit points");
    CHECK(sawHp);   // a long rest heals to full, so HP must show as a changed row
}

TEST_CASE("previewEquip and previewUnequip show an AC change without touching the live character", "[ui][preview][req-G04]") {
    CharacterViewModel vm;
    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    vm.bag()->addItem(QStringLiteral("shield"));
    QString instanceId;
    for (const auto& row : vm.bag()->inventory()) {
        const QVariantMap m = row.toMap();
        if (m.value("itemId").toString() == QStringLiteral("shield")) instanceId = m.value("instanceId").toString();
    }
    REQUIRE_FALSE(instanceId.isEmpty());
    const int acBefore = vm.armorClass();

    const QVariantList rows = vm.bag()->previewEquip(QStringLiteral("shield"), instanceId);
    CHECK(vm.armorClass() == acBefore);   // not actually equipped yet
    bool sawAc = false;
    for (const auto& row : rows) sawAc = sawAc || row.toMap().value("label").toString() == QStringLiteral("Armor Class");
    CHECK(sawAc);

    vm.bag()->equip(QStringLiteral("shield"), instanceId);
    CHECK(vm.armorClass() == acBefore + 2);
    const QVariantList unequipRows = vm.bag()->previewUnequip(QStringLiteral("shield"), instanceId);
    CHECK(vm.armorClass() == acBefore + 2);   // still equipped; only the preview looked ahead
    (void)unequipRows;
}

TEST_CASE("equipping a second suit of armor says which one was taken off", "[ui][inventory][one-armor]") {
    CharacterViewModel vm;
    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    const auto instanceOf = [&](const QString& itemId) {
        QString id;
        for (const auto& row : vm.bag()->inventory())
            if (row.toMap().value("itemId").toString() == itemId) id = row.toMap().value("instanceId").toString();
        return id;
    };
    vm.bag()->addItem(QStringLiteral("leather_armor"));
    vm.bag()->addItem(QStringLiteral("studded_leather"));
    vm.bag()->equip(QStringLiteral("leather_armor"), instanceOf(QStringLiteral("leather_armor")));
    CHECK_FALSE(vm.message().contains(QStringLiteral("Taken off")));
    vm.bag()->equip(QStringLiteral("studded_leather"), instanceOf(QStringLiteral("studded_leather")));
    CHECK(vm.message().contains(QStringLiteral("Taken off: Leather Armor")));
    int worn = 0;
    for (const auto& row : vm.bag()->inventory()) worn += row.toMap().value("worn").toBool() ? 1 : 0;
    CHECK(worn == 1);
}

TEST_CASE("the sheet states the Great Weapon Fighting rule of a weapon and offers the off-hand attacks of two light weapons", "[ui][attacks][fighting-style]") {
    // the test wizard, given the fighting style by name (the engine matches it by name)
    QFile in(fixture("characters/TEST-Wizard-5.json").toLocalFile());
    REQUIRE(in.open(QIODevice::ReadOnly));
    OrderedJson file = OrderedJson::parse(in.readAll().toStdString());
    OrderedJson& entity = file.contains("entity") ? file["entity"] : file;
    entity["features"].push_back(OrderedJson{{"id", "fs_great_weapon"},
                                             {"name", "Fighting Style: Great Weapon Fighting"},
                                             {"description", ""},
                                             {"source", {{"kind", "class"}, {"refId", "wizard"}}},
                                             {"level", 1},
                                             {"effects", OrderedJson::array()},
                                             {"actions", OrderedJson::array()},
                                             {"choices", OrderedJson::array()},
                                             {"passive", true},
                                             {"isActive", true}});
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/great-weapon.json");
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(file.dump()));
    out.close();

    CharacterViewModel vm;
    vm.openFile(QUrl::fromLocalFile(path));
    REQUIRE(vm.loaded());
    const auto instanceOf = [&](const QString& itemId) {
        QString id;
        for (const auto& row : vm.bag()->inventory())
            if (row.toMap().value("itemId").toString() == itemId) id = row.toMap().value("instanceId").toString();
        return id;
    };
    const auto wield = [&](const QString& itemId) {
        vm.bag()->addItem(itemId);
        vm.bag()->equip(itemId, instanceOf(itemId));
    };

    wield(QStringLiteral("greatsword"));
    QString attackNote, cardNote;
    for (const auto& row : vm.attacks())
        if (row.toMap().value("name").toString() == QStringLiteral("Greatsword")) attackNote = row.toMap().value("note").toString();
    for (const auto& row : vm.play()->actionCards())
        if (row.toMap().value("name").toString().contains(QStringLiteral("Greatsword"))) cardNote = row.toMap().value("layer3").toString();
    CHECK(attackNote.contains(QStringLiteral("Great Weapon Fighting")));
    CHECK(attackNote.contains(QStringLiteral("rolled again once")));
    CHECK(cardNote == attackNote);

    vm.bag()->unequip(QStringLiteral("greatsword"), instanceOf(QStringLiteral("greatsword")));
    wield(QStringLiteral("dagger"));
    wield(QStringLiteral("shortsword"));
    int offHand = 0;
    for (const auto& row : vm.play()->actionCards()) {
        const QVariantMap card = row.toMap();
        if (!card.value("name").toString().endsWith(QStringLiteral("(off-hand)"))) continue;
        ++offHand;
        CHECK(card.value("layer1").toString().startsWith(QStringLiteral("Bonus Action")));
        CHECK(card.value("layer3").toString().contains(QStringLiteral("light weapon in your other hand")));
    }
    CHECK(offHand == 2);
    for (const auto& row : vm.attacks()) CHECK(row.toMap().value("note").toString().isEmpty());   // no two-handed weapon in hand now
}

// ── loadouts (G07) ───────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("loadouts round-trip through the view model", "[ui][loadout][req-G07]") {
    CharacterViewModel vm;
    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    vm.bag()->addItem(QStringLiteral("quarterstaff"));
    QString instanceId;
    for (const auto& row : vm.bag()->inventory()) {
        const QVariantMap m = row.toMap();
        if (m.value("itemId").toString() == QStringLiteral("quarterstaff")) instanceId = m.value("instanceId").toString();
    }
    REQUIRE_FALSE(instanceId.isEmpty());
    vm.bag()->equip(QStringLiteral("quarterstaff"), instanceId);

    vm.bag()->saveLoadout(QStringLiteral("Staff ready"));
    const QVariantList loadouts = vm.bag()->loadouts();
    REQUIRE(loadouts.size() == 1);
    const QString loadoutId = loadouts[0].toMap().value("id").toString();
    CHECK(loadouts[0].toMap().value("name").toString() == QStringLiteral("Staff ready"));

    vm.bag()->unequip(QStringLiteral("quarterstaff"), instanceId);
    bool wornAfterUnequip = false;
    for (const auto& row : vm.bag()->inventory())
        if (row.toMap().value("worn").toBool()) wornAfterUnequip = true;
    REQUIRE_FALSE(wornAfterUnequip);

    vm.bag()->applyLoadout(loadoutId);
    bool wornAfterApply = false;
    for (const auto& row : vm.bag()->inventory())
        if (row.toMap().value("worn").toBool()) wornAfterApply = true;
    CHECK(wornAfterApply);

    vm.bag()->deleteLoadout(loadoutId);
    CHECK(vm.bag()->loadouts().isEmpty());
}

// ── spell-choice replacement (G06) ──────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("replaceSpellChoice is reachable from the view model", "[ui][spells][req-G06]") {
    CharacterViewModel vm;
    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    CHECK(vm.spells()->replaceableSpellChoices().isEmpty());   // nothing resolved yet on a fresh import
    CHECK_FALSE(vm.spells()->findSpells(QStringLiteral("fireball")).isEmpty());
}

// Audit of 2026-12-28, 8: the lists stopped after 60 rows without saying so, and the filters looked through those 60 only
TEST_CASE("the lists to add a spell, an item or a monster hold everything there is", "[ui][lists]") {
    CharacterViewModel vm;
    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    const auto& catalog = ContentService::instance().catalog();
    CHECK(static_cast<size_t>(vm.spells()->findSpells(QString()).size()) == catalog.spellsFor("dnd5e-2014").size());
    CHECK(static_cast<size_t>(vm.bag()->findItems(QString()).size()) == catalog.itemsFor("dnd5e-2014").size());
    CHECK(static_cast<size_t>(vm.bag()->findItemsMatching("weapon", QString(), QString(), QString()).size()) ==
          catalog.itemsMatching("dnd5e-2014", grimoire::ItemConstraint{"weapon", "", ""}).size());
    CHECK(static_cast<size_t>(ContentService::monsterSearch(QString(), QStringLiteral("dnd5e-2014")).size()) == catalog.monstersFor("dnd5e-2014").size());
}

// ── Phase 3 follow-up: inventory now participates in undo/redo and the timeline ──────────────────────────────────────────

TEST_CASE("equip, unequip, attunement and applying a loadout are all undoable and recorded", "[ui][undo][req-G01]") {
    CharacterViewModel vm;
    vm.openFile(fixture("characters/TEST-Wizard-5.json"));
    REQUIRE(vm.loaded());
    vm.bag()->addItem(QStringLiteral("quarterstaff"));
    QString instanceId;
    for (const auto& row : vm.bag()->inventory()) {
        const QVariantMap m = row.toMap();
        if (m.value("itemId").toString() == QStringLiteral("quarterstaff")) instanceId = m.value("instanceId").toString();
    }
    REQUIRE_FALSE(instanceId.isEmpty());

    REQUIRE_FALSE(vm.canUndo());
    vm.bag()->equip(QStringLiteral("quarterstaff"), instanceId);
    CHECK(vm.canUndo());
    vm.undo();
    bool wornAfterUndo = false;
    for (const auto& row : vm.bag()->inventory())
        if (row.toMap().value("worn").toBool()) wornAfterUndo = true;
    CHECK_FALSE(wornAfterUndo);

    const QVariantList rows = vm.timeline();
    bool sawEquip = false;
    for (const auto& row : rows) sawEquip = sawEquip || row.toMap().value("category").toString() == QStringLiteral("inventory");
    CHECK(sawEquip);
}

// ── Free Edit (G02) ──────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("applyCharacterOverride and cancelCharacterOverride are reachable from the view model", "[ui][override][req-G02]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    const int acBefore = vm.armorClass();

    CHECK(vm.edits()->characterOverrides().isEmpty());
    vm.edits()->applyCharacterOverride(QStringLiteral("ac"), QStringLiteral("set"), 1, QStringLiteral("Test override"));
    CHECK(vm.armorClass() == 1);
    const QVariantList overrides = vm.edits()->characterOverrides();
    REQUIRE(overrides.size() == 1);
    CHECK(overrides[0].toMap().value("label").toString() == QStringLiteral("Test override"));
    const QString overrideId = overrides[0].toMap().value("id").toString();

    vm.edits()->cancelCharacterOverride(overrideId);
    CHECK(vm.armorClass() == acBefore);
    CHECK(vm.edits()->characterOverrides().isEmpty());

    // it's undoable and recorded like every other correction
    vm.edits()->applyCharacterOverride(QStringLiteral("speed"), QStringLiteral("set"), 0, QStringLiteral("Restrained"));
    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(vm.edits()->characterOverrides().isEmpty());
}

// ── custom rule profiles (G03) ──────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("saveRuleProfile, ruleProfiles, selectRuleProfile and deleteRuleProfile round-trip through the view model", "[ui][ruleprofiles][req-G03]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());

    // the two built-in presets are always there, even with nothing saved
    QVariantList profiles = vm.rules()->ruleProfiles();
    CHECK(profiles.size() == 2);
    for (const auto& p : profiles) CHECK(p.toMap().value("preset").toBool());

    QVariantMap customRules;
    customRules.insert("hpMinHalfDie", true);
    QVariantMap draft;
    draft.insert("name", "Our table");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "rolled");
    draft.insert("customRules", customRules);
    const QVariantMap result = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(result.value("ok").toBool());
    const QString id = result.value("id").toString();
    REQUIRE_FALSE(id.isEmpty());

    CHECK(vm.rules()->ruleProfiles().size() == 3);

    vm.rules()->selectRuleProfile(id);
    CHECK(vm.rules()->activeRuleProfileName() == QStringLiteral("Our table"));
    bool foundActive = false;
    for (const auto& p : vm.rules()->ruleProfiles()) {
        if (p.toMap().value("id").toString() == id) foundActive = p.toMap().value("active").toBool();
    }
    CHECK(foundActive);

    // refuses to delete the profile the open character is using
    vm.rules()->deleteRuleProfile(id);
    CHECK(vm.rules()->ruleProfiles().size() == 3);

    vm.rules()->selectRuleProfile(QString());   // back to the device default
    CHECK(vm.rules()->activeRuleProfileName().isEmpty());
    vm.rules()->deleteRuleProfile(id);
    CHECK(vm.rules()->ruleProfiles().size() == 2);

    // a preset can never be deleted or edited
    CHECK_FALSE(vm.rules()->deleteRuleProfile(QStringLiteral("preset-dnd5e-2014")).isEmpty());
    CHECK(vm.rules()->ruleProfiles().size() == 2);
    const QVariantMap editPresetResult = vm.rules()->saveRuleProfile(QStringLiteral("preset-dnd5e-2014"), draft);
    CHECK_FALSE(editPresetResult.value("ok").toBool());
}

TEST_CASE("selectRuleProfile refuses an unknown id, leaving the character and history untouched", "[ui][ruleprofiles][req-G03]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.rules()->selectRuleProfile(QStringLiteral("no-such-profile"));
    CHECK(vm.rules()->activeRuleProfileName().isEmpty());
    CHECK_FALSE(vm.canUndo());   // refused before anything was snapshotted
}

TEST_CASE("a selected rule profile's hpMode overrides the device-wide default on level-up", "[ui][ruleprofiles][leveling][req-G03]") {
    CharacterViewModel defaultVm;
    defaultVm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(defaultVm.loaded());
    const int hpBefore = defaultVm.maxHp();
    defaultVm.progression()->levelUp(QStringLiteral("fighter"), 0);
    const int defaultGain = defaultVm.maxHp() - hpBefore;

    CharacterViewModel profileVm;
    profileVm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(profileVm.loaded());
    QVariantMap draft;
    draft.insert("name", "Max HP house rule");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "max");
    const QVariantMap saved = profileVm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    profileVm.rules()->selectRuleProfile(saved.value("id").toString());
    CHECK(profileVm.rules()->activeRuleProfileName() == QStringLiteral("Max HP house rule"));

    const int hpBefore2 = profileVm.maxHp();
    profileVm.progression()->levelUp(QStringLiteral("fighter"), 0);
    const int profileGain = profileVm.maxHp() - hpBefore2;

    // fighter's hit die is d10: "max" hpMode takes the full die, the device default ("fixed") takes die/2+1
    CHECK(profileGain - defaultGain == 4);
}

TEST_CASE("selecting a rule profile is undoable", "[ui][ruleprofiles][req-G03]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    QVariantMap draft;
    draft.insert("name", "Test");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "max");
    const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm.rules()->selectRuleProfile(saved.value("id").toString());
    CHECK(vm.rules()->activeRuleProfileName() == QStringLiteral("Test"));
    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(vm.rules()->activeRuleProfileName().isEmpty());
}

// ── an extra feat, independent of any ASI/feat choice (C24) ────────────────────────────────────────────────────────────

TEST_CASE("addFeat grants a real feat's effects outright, and removeFeat undoes exactly that", "[ui][creation][req-C24]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e24-fighter_2024-L8.json"));
    REQUIRE(vm.loaded());

    const QString initiativeBefore = vm.initiative();
    bool listedBefore = false;
    for (const auto& f : vm.progression()->featList()) listedBefore = listedBefore || f.toMap().value("id").toString() == QStringLiteral("alert_2024");
    CHECK(listedBefore);

    const QString error = vm.progression()->addFeat(QStringLiteral("alert_2024"), QString(), QVariantMap());
    CHECK(error.isEmpty());
    CHECK(vm.initiative() != initiativeBefore);   // Alert adds the proficiency bonus to initiative

    bool listedAfter = false;
    QString extraChoiceId;
    for (const auto& row : vm.progression()->choicesOf(QStringLiteral("feats"))) {
        const QVariantMap m = row.toMap();
        if (m.value("id").toString().startsWith(QStringLiteral("extra_feat_"))) extraChoiceId = m.value("id").toString();
    }
    for (const auto& f : vm.progression()->featList()) listedAfter = listedAfter || f.toMap().value("id").toString() == QStringLiteral("alert_2024");
    CHECK_FALSE(listedAfter);
    REQUIRE_FALSE(extraChoiceId.isEmpty());

    const QString removeError = vm.progression()->removeFeat(extraChoiceId);
    CHECK(removeError.isEmpty());
    CHECK(vm.initiative() == initiativeBefore);
    bool listedOnceMore = false;
    for (const auto& f : vm.progression()->featList()) listedOnceMore = listedOnceMore || f.toMap().value("id").toString() == QStringLiteral("alert_2024");
    CHECK(listedOnceMore);
}

TEST_CASE("addFeat refuses an ability-choice feat with no ability picked", "[ui][creation][req-C24]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e24-fighter_2024-L8.json"));
    REQUIRE(vm.loaded());

    const int before = vm.progression()->choicesOf(QStringLiteral("feats")).size();
    const QString refused = vm.progression()->addFeat(QStringLiteral("grappler_2024"), QString(), QVariantMap());
    CHECK_FALSE(refused.isEmpty());
    CHECK(vm.progression()->choicesOf(QStringLiteral("feats")).size() == before);   // no dangling synthetic entry from the refusal

    const QString ok = vm.progression()->addFeat(QStringLiteral("grappler_2024"), QStringLiteral("str"), QVariantMap());
    CHECK(ok.isEmpty());
}

TEST_CASE("a refused addFeat leaves no dangling synthetic choice behind", "[ui][creation][req-C24]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e24-fighter_2024-L8.json"));
    REQUIRE(vm.loaded());
    const int before = vm.progression()->choicesOf(QStringLiteral("feats")).size();
    const QString error = vm.progression()->addFeat(QStringLiteral("not_a_real_feat_id"), QString(), QVariantMap());
    CHECK_FALSE(error.isEmpty());
    CHECK(vm.progression()->choicesOf(QStringLiteral("feats")).size() == before);
}

TEST_CASE("removeFeat refuses an id that isn't one of its own extra feats", "[ui][creation][req-C24]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e24-fighter_2024-L8.json"));
    REQUIRE(vm.loaded());
    QString realAsiId;
    for (const auto& row : vm.progression()->choicesOf(QStringLiteral("feats"))) {
        const QVariantMap m = row.toMap();
        if (!m.value("id").toString().startsWith(QStringLiteral("extra_feat_"))) realAsiId = m.value("id").toString();
    }
    REQUIRE_FALSE(realAsiId.isEmpty());
    const QString error = vm.progression()->removeFeat(realAsiId);
    CHECK_FALSE(error.isEmpty());
}

// ── a companion (G08) ───────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a character with no companion-granting feature can't summon one", "[ui][companion][req-G08]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    CHECK_FALSE(vm.play()->companion().value("available").toBool());
    vm.play()->summonCompanion();
    CHECK_FALSE(vm.play()->companion().value("active").toBool());
}

// ── 2024 Weapon Mastery (C27) ────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("weaponMastery/setWeaponMasteryPicks round-trip through the view model, and the pick is undoable", "[ui][weaponmastery][req-C27]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e24-fighter_2024-L8.json"));
    REQUIRE(vm.loaded());

    QVariantMap mastery = vm.play()->weaponMastery();
    CHECK(mastery.value("capacity").toInt() == 4);
    CHECK(mastery.value("mastered").toList().isEmpty());
    CHECK(mastery.value("eligible").toList().size() == 38);   // Fighter's "any" rule: every weapon in the table

    vm.play()->setWeaponMasteryPicks({"greataxe", "rapier"});
    mastery = vm.play()->weaponMastery();
    const QVariantList mastered = mastery.value("mastered").toList();
    REQUIRE(mastered.size() == 2);
    CHECK(mastered[0].toMap().value("id").toString() == QStringLiteral("greataxe"));
    CHECK(mastered[0].toMap().value("mastery").toString() == QStringLiteral("cleave"));
    CHECK_FALSE(mastered[0].toMap().value("masteryText").toString().isEmpty());

    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(vm.play()->weaponMastery().value("mastered").toList().isEmpty());
}

TEST_CASE("a character with no Weapon Mastery feature reports zero capacity", "[ui][weaponmastery][req-C27]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));   // 2014 fighter
    REQUIRE(vm.loaded());
    CHECK(vm.play()->weaponMastery().value("capacity").toInt() == 0);
}

// ── pool-option replacement (G06 remainder) ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("replaceablePoolOptions lists a swappable choice's held options, with blockedBy set when another depends on one", "[ui][pooloptions][req-G06]") {
    CharacterViewModel vm;
    vm.openFile(fixtureWithPoolChoice());
    REQUIRE(vm.loaded());

    const QVariantList rows = vm.progression()->replaceablePoolOptions();
    REQUIRE(rows.size() == 2);
    QString blockedByForA, blockedByForB;
    for (const auto& r : rows) {
        const QVariantMap m = r.toMap();
        if (m.value("optionId").toString() == QStringLiteral("opt_a")) blockedByForA = m.value("blockedBy").toString();
        if (m.value("optionId").toString() == QStringLiteral("opt_b")) blockedByForB = m.value("blockedBy").toString();
    }
    CHECK(blockedByForA == QStringLiteral("Option B"));
    CHECK(blockedByForB.isEmpty());
}

TEST_CASE("poolOptionCandidates lists every not-yet-held option, with unmet prerequisites when locked", "[ui][pooloptions][req-G06]") {
    CharacterViewModel vm;
    vm.openFile(fixtureWithPoolChoice());
    REQUIRE(vm.loaded());

    const QVariantList candidates = vm.progression()->poolOptionCandidates(QStringLiteral("ui_pool_choice"), QStringLiteral("opt_b"));
    REQUIRE(candidates.size() == 1);
    CHECK(candidates[0].toMap().value("id").toString() == QStringLiteral("opt_c"));
    CHECK(candidates[0].toMap().value("unmet").toStringList().isEmpty());
}

TEST_CASE("replacePoolOption swaps the option, refuses a dependency-blocked swap, and is undoable", "[ui][pooloptions][req-G06]") {
    CharacterViewModel vm;
    vm.openFile(fixtureWithPoolChoice());
    REQUIRE(vm.loaded());

    // opt_b depends on nothing, so replacing it is fine
    const QString ok = vm.progression()->replacePoolOption(QStringLiteral("ui_pool_choice"), QStringLiteral("opt_b"), QStringLiteral("opt_c"));
    CHECK(ok.isEmpty());
    REQUIRE(vm.canUndo());

    bool sawOptionReplacedEntry = false;
    for (const auto& row : vm.timeline()) {
        if (row.toMap().value("label").toString().contains(QStringLiteral("Option"))) sawOptionReplacedEntry = true;
    }
    CHECK(sawOptionReplacedEntry);

    vm.undo();
    const QVariantList afterUndo = vm.progression()->replaceablePoolOptions();
    bool stillHasB = false;
    for (const auto& r : afterUndo) stillHasB = stillHasB || r.toMap().value("optionId").toString() == QStringLiteral("opt_b");
    CHECK(stillHasB);

    // opt_a is depended on by opt_b, so replacing it is refused
    const QString refused = vm.progression()->replacePoolOption(QStringLiteral("ui_pool_choice"), QStringLiteral("opt_a"), QStringLiteral("opt_c"));
    CHECK_FALSE(refused.isEmpty());
}

// ── background swap (G06 remainder, part 2) ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("changeableBackgrounds, backgroundAsks and backgroundSkillRetrainChecklist read the open character", "[ui][background][req-G06]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(backgroundSwapSpec()).isEmpty());

    const QVariantList backgrounds = vm.progression()->changeableBackgrounds();
    bool sawCriminal = false;
    for (const auto& b : backgrounds) sawCriminal = sawCriminal || b.toMap().value("id").toString() == QStringLiteral("criminal_2024");
    CHECK(sawCriminal);

    const QVariantMap raises = vm.creation()->backgroundAsks(QStringLiteral("criminal_2024")).value("raises").toMap();
    CHECK(raises.value("abilities").toStringList() == QStringList{"dex", "con", "int"});
    CHECK(raises.value("ways").toList().size() == 2);

    const QVariantList checklist = vm.progression()->backgroundSkillRetrainChecklist();
    bool sawInsight = false;
    for (const auto& row : checklist) sawInsight = sawInsight || row.toMap().value("skill").toString() == QStringLiteral("insight");
    CHECK(sawInsight);
}

TEST_CASE("previewBackgroundSwap shows the diff without touching the live character, changeBackground commits it and is undoable",
          "[ui][background][req-G06]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(backgroundSwapSpec()).isEmpty());

    const QVariantList preview = vm.progression()->previewBackgroundSwap(QStringLiteral("criminal_2024"), {}, {});
    bool sawSkillRow = false;
    for (const auto& row : preview) sawSkillRow = sawSkillRow || row.toMap().value("label").toString().contains(QStringLiteral("nsight"), Qt::CaseInsensitive);
    CHECK(sawSkillRow);

    // the character is untouched by the preview
    const QVariantList skillsBefore = vm.skills();
    bool insightStillTrainedBefore = false;
    for (const auto& row : skillsBefore) {
        if (row.toMap().value("id").toString() == QStringLiteral("insight")) insightStillTrainedBefore = row.toMap().value("trained").toBool();
    }
    CHECK(insightStillTrainedBefore);

    const QString why = vm.progression()->changeBackground(QStringLiteral("criminal_2024"), {}, {});
    CHECK(why.isEmpty());

    bool insightTrainedAfter = true, sleightOfHandTrainedAfter = false;
    for (const auto& row : vm.skills()) {
        const QVariantMap m = row.toMap();
        if (m.value("id").toString() == QStringLiteral("insight")) insightTrainedAfter = m.value("trained").toBool();
        if (m.value("id").toString() == QStringLiteral("sleight_of_hand")) sleightOfHandTrainedAfter = m.value("trained").toBool();
    }
    CHECK_FALSE(insightTrainedAfter);
    CHECK(sleightOfHandTrainedAfter);

    REQUIRE(vm.canUndo());
    vm.undo();
    bool insightTrainedAfterUndo = false;
    for (const auto& row : vm.skills()) {
        if (row.toMap().value("id").toString() == QStringLiteral("insight")) insightTrainedAfterUndo = row.toMap().value("trained").toBool();
    }
    CHECK(insightTrainedAfterUndo);
}

TEST_CASE("changeBackground with a flexible ASI pick raises the chosen abilities", "[ui][background][req-G06]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(backgroundSwapSpec()).isEmpty());

    int dexBefore = 0;
    for (const auto& row : vm.abilities()) {
        if (row.toMap().value("abbr").toString() == QStringLiteral("DEX")) dexBefore = row.toMap().value("score").toInt();
    }
    const QString why = vm.progression()->changeBackground(QStringLiteral("criminal_2024"), {QStringLiteral("dex"), QStringLiteral("con")}, {});
    CHECK(why.isEmpty());
    int dexAfter = 0;
    for (const auto& row : vm.abilities()) {
        if (row.toMap().value("abbr").toString() == QStringLiteral("DEX")) dexAfter = row.toMap().value("score").toInt();
    }
    CHECK(dexAfter == dexBefore + 2);
}

// ── standalone Custom Rule Profile entry point (G19, rule-profile half) ─────────────────────────────────────────────────

TEST_CASE("ruleProfiles, saveRuleProfile and deleteRuleProfile work with no character ever opened", "[ui][ruleprofiles][req-G19]") {
    CharacterViewModel vm;   // never openFile()'d or createNew()'d -- the standalone Homebrew-page entry point's own shape
    REQUIRE_FALSE(vm.loaded());

    const QVariantList presets = vm.rules()->ruleProfiles();
    REQUIRE(presets.size() == 2);   // the two built-ins, unaffected by there being no open character

    QVariantMap draft;
    draft.insert("name", "Table rules");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "max");
    const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    const QString id = saved.value("id").toString();
    CHECK(vm.rules()->ruleProfiles().size() == 3);

    vm.rules()->deleteRuleProfile(id);
    CHECK(vm.rules()->ruleProfiles().size() == 2);
}

// Audit of 2026-12-28, 16: only the open character was looked at, so a profile a closed one follows was deleted without a word
TEST_CASE("house rules that any kept character follows are not deleted, and the refusal names who", "[ui][ruleprofiles][audit]") {
    QTemporaryDir dir;   // one store for both, as in the app
    const EnvFor oneStore("GRIMOIRE_CHARACTER_DB", dir.filePath("characters.db").toUtf8());
    CharacterViewModel host;
    QVariantMap draft{{"name", "Table rules"}, {"baseRulesetId", "dnd5e-2014"}, {"hpMode", "max"}};
    const QString id = host.rules()->saveRuleProfile(QString(), draft).value("id").toString();
    CharacterViewModel other;
    REQUIRE(other.creation()
                ->createNew({{"name", "Robin"},
                             {"rulesetId", "dnd5e-2014"},
                             {"raceId", "human"},
                             {"classId", "fighter"},
                             {"backgroundId", "acolyte"},
                             {"level", 1},
                             {"stats", QVariantMap{{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 8}, {"wis", 12}, {"cha", 10}}}})
                .isEmpty());
    other.rules()->selectRuleProfile(id);

    CHECK(host.rules()->deleteRuleProfile(id).contains(other.name()));
    CHECK(host.rules()->ruleProfiles().size() == 3);
    other.rules()->selectRuleProfile(QString());
    CHECK(host.rules()->deleteRuleProfile(id).isEmpty());
    CHECK(host.rules()->ruleProfiles().size() == 2);
}

TEST_CASE("a house rule with several options says each one's id, as the row of buttons reads it", "[ui][ruleprofiles][audit]") {
    CharacterViewModel vm;
    int options = 0;
    for (const QVariant& rule : vm.rules()->houseRuleCatalog())
        for (const QVariant& option : rule.toMap().value("options").toList()) {
            CHECK_FALSE(option.toMap().value("id").toString().isEmpty());
            ++options;
        }
    CHECK(options > 10);
}

// Audit of 2026-12-28, 20: a character from before the rules version was kept saw every class twice
TEST_CASE("a character without a rules version is offered the 2014 classes, each once", "[ui][leveling][audit]") {
    QFile in(fixture("synthetic/choices-5e-fighter-L1.json").toLocalFile());
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto document = grimoire::CharacterDocument::parse(in.readAll().toStdString()).document;
    REQUIRE(document.has_value());
    document->entity().erase("rulesetId");
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/old.json");
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(document->serialize()));
    out.close();
    CharacterViewModel vm;
    vm.openFile(QUrl::fromLocalFile(path));
    REQUIRE(vm.loaded());
    QStringList names;
    for (const QVariant& row : vm.progression()->addableClasses()) names << row.toMap().value("name").toString();
    CHECK(names.size() >= 11);
    CHECK(names.removeDuplicates() == 0);
}

// ── selective homebrew package export (G20) ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("packagePlan and exportSelectedPackage only bundle the selection, through the real view model", "[ui][homebrew][export][req-G20]") {
    clearHomebrewLibrary();
    homebrewLibrary().save("feat", OrderedJson{{"id", "hb_feat_one"}, {"name", "Feat One"}, {"description", "x"}});
    homebrewLibrary().save("feat", OrderedJson{{"id", "hb_feat_two"}, {"name", "Feat Two"}, {"description", "x"}});

    HomebrewViewModel vm;
    QVariantList selection;
    selection << QVariantMap{{"type", "feat"}, {"id", "hb_feat_one"}};

    const QVariantMap plan = vm.packagePlan(selection);
    REQUIRE(plan.value("selected").toList().size() == 1);
    CHECK(plan.value("selected").toList()[0].toMap().value("id").toString() == QStringLiteral("hb_feat_one"));
    CHECK(plan.value("dependencies").toList().isEmpty());

    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.path() + "/selective.grimoire-pack");
    const QVariantMap result = vm.exportSelectedPackage(file, selection, QStringLiteral("Selective test"), QStringLiteral("Author"), QStringLiteral(""));
    REQUIRE(result.value("ok").toBool());

    QFile written(file.toLocalFile());
    REQUIRE(written.open(QIODevice::ReadOnly));
    const auto pack = OrderedJson::parse(written.readAll().toStdString());
    bool sawOne = false, sawTwo = false;
    for (const auto& ref : pack["contents"]) {
        if (ref.value("id", std::string()) == "hb_feat_one") {
            sawOne = true;
            CHECK(ref.value("included", std::string()) == "selected");
        }
        if (ref.value("id", std::string()) == "hb_feat_two") sawTwo = true;
    }
    CHECK(sawOne);
    CHECK_FALSE(sawTwo);   // not selected, and nothing depends on it: correctly left out
    clearHomebrewLibrary();
}

// ── homebrew version history (G18) ──────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("historyFor and restoreHistoryVersion round-trip a homebrew record's past content through the real view model", "[ui][homebrew][req-G18]") {
    clearHomebrewLibrary();
    homebrewLibrary().save("feat", OrderedJson{{"id", "hb_versioned"}, {"name", "Feat V1"}, {"description", "first"}});

    HomebrewViewModel vm;
    CHECK(vm.historyFor("feat", "hb_versioned").isEmpty());   // nothing archived yet

    homebrewLibrary().save("feat", OrderedJson{{"id", "hb_versioned"}, {"name", "Feat V2"}, {"description", "second"}});
    const QVariantList history = vm.historyFor("feat", "hb_versioned");
    REQUIRE(history.size() == 1);
    CHECK(history[0].toMap().value("version").toInt() == 1);

    const QVariantMap restored = vm.restoreHistoryVersion("feat", "hb_versioned", 1);
    REQUIRE(restored.value("ok").toBool());

    const auto current = homebrewLibrary().load("feat", "hb_versioned");
    REQUIRE(current.has_value());
    CHECK(current->name == "Feat V1");   // reverted
    const OrderedJson* inUse = ContentService::instance().catalog().findFeat("hb_versioned", "dnd5e-2014");
    REQUIRE(inUse);
    CHECK((*inUse)["name"] == "Feat V1");   // and what characters are worked out from, not only what the library holds

    // the content right before the restore (V2) is now itself a history entry
    const QVariantList historyAfter = vm.historyFor("feat", "hb_versioned");
    REQUIRE(historyAfter.size() == 2);
    bool sawV2 = false;
    for (const auto& entry : historyAfter) sawV2 = sawV2 || entry.toMap().value("version").toInt() == 2;
    CHECK(sawV2);

    // restoring an id/version pair that does not exist is refused, not a crash
    CHECK_FALSE(vm.restoreHistoryVersion("feat", "hb_versioned", 99).value("ok").toBool());
    clearHomebrewLibrary();
}

// ── durable campaign rules, quests, session log (G23) ───────────────────────────────────────────────────────────────────

TEST_CASE("setRules, quests and the session log round-trip through CampaignViewModel", "[ui][campaign][req-G23]") {
    CampaignViewModel vm;
    const QString id = vm.createCampaign("The Ash Road");
    REQUIRE_FALSE(id.isEmpty());

    QVariantMap rules;
    rules.insert("rulesetId", "dnd5e-2024");
    rules.insert("maxLevel", 10);
    vm.setRules(id, rules);
    CHECK(vm.selected().value("rules").toMap().value("rulesetId").toString() == QStringLiteral("dnd5e-2024"));
    CHECK(vm.selected().value("rules").toMap().value("maxLevel").toInt() == 10);

    vm.addQuest(id, "Find the missing caravan");
    vm.addQuest(id, "Clear the old mine");
    QVariantList quests = vm.selected().value("quests").toList();
    REQUIRE(quests.size() == 2);
    const QString questId = quests[0].toMap().value("id").toString();
    vm.updateQuest(id, questId, "Find the missing caravan", "completed", "Found at the old mill.");
    quests = vm.selected().value("quests").toList();
    CHECK(quests[0].toMap().value("status").toString() == QStringLiteral("completed"));
    vm.removeQuest(id, quests[1].toMap().value("id").toString());
    CHECK(vm.selected().value("quests").toList().size() == 1);

    vm.addSessionLogEntry(id, "note", "They crossed the ford.");
    vm.addSessionLogEntry(id, "milestone", "Reached Ashford.");
    QVariantList log = vm.selected().value("sessionLog").toList();
    REQUIRE(log.size() == 2);
    CHECK(log[0].toMap().value("kind").toString() == QStringLiteral("milestone"));   // newest first
    vm.removeSessionLogEntry(id, log[0].toMap().value("id").toString());
    CHECK(vm.selected().value("sessionLog").toList().size() == 1);

    // setRules is a harmless no-op for an unknown campaign id (the exact call RoomTools.qml's bridge makes for a
    // room-link policy that is not tied to any saved campaign)
    const QVariantMap rulesBefore = vm.selected().value("rules").toMap();
    vm.setRules(QStringLiteral("not-a-real-id"), QVariantMap{{"rulesetId", "dnd5e-2014"}});
    CHECK(vm.selected().value("rules").toMap() == rulesBefore);
}

// ── more than one class, rolled hit points, and what each level gave (CRE-01) ──────────────────────────────────────────────

TEST_CASE("the view model makes a character with a second class and tells what each level gave", "[ui][creation][cre-01]") {
    CharacterViewModel vm;
    QVariantMap values = spec();
    values.insert("level", 3);
    QVariantMap wizard;
    wizard.insert("classId", "wizard");
    wizard.insert("level", 2);
    values.insert("extraClasses", QVariantList{wizard});

    const QVariantList levels = vm.creation()->creationLevels(values);
    REQUIRE(levels.size() == 5);   // fighter 1, 2, 3 and wizard 1, 2
    CHECK(levels[0].toMap().value("classId").toString() == QStringLiteral("fighter"));
    CHECK(levels[3].toMap().value("classId").toString() == QStringLiteral("wizard"));
    CHECK(levels[3].toMap().value("classLevel").toInt() == 1);
    CHECK(levels[0].toMap().value("hitPoints").toInt() > levels[1].toMap().value("hitPoints").toInt());   // the whole die first

    REQUIRE(vm.creation()->createNew(values).isEmpty());
    int total = 0;
    for (const QVariant& l : levels) total += l.toMap().value("hitPoints").toInt();
    CHECK(vm.maxHp() == total);   // what was told is what the character has
    CHECK(vm.progression()->levelTargets().size() == 2);   // two classes held

    // a second class that cannot be made is refused with the reason, and nothing is made
    QVariantMap twice = spec();
    QVariantMap same;
    same.insert("classId", "fighter");
    twice.insert("extraClasses", QVariantList{same});
    CharacterViewModel other;
    CHECK_FALSE(other.creation()->createNew(twice).isEmpty());
    CHECK(other.creation()->creationLevels(twice).isEmpty());
}

TEST_CASE("a table that rolls its hit points is made with the rolls brought, and can say it rolls", "[ui][creation][cre-01]") {
    CharacterViewModel vm;
    QVariantMap draft;
    draft.insert("name", "CRE01 Rolls");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "rolled");
    const QString profile = vm.rules()->saveRuleProfile(QString(), draft).value("id").toString();
    REQUIRE_FALSE(profile.isEmpty());
    CHECK(vm.creation()->creationRules(profile, "dnd5e-2014").value("rollsHitPoints").toBool());
    CHECK_FALSE(vm.creation()->creationRules(QString(), "dnd5e-2014").value("rollsHitPoints").toBool());

    QVariantMap values = spec();
    values.insert("level", 3);
    values.insert("ruleProfileId", profile);
    values.insert("hpRolls", QVariantList{9, 4});
    const QVariantList levels = vm.creation()->creationLevels(values);
    REQUIRE(levels.size() == 3);
    CHECK(levels[1].toMap().value("hitPoints").toInt() == 9 + 1);   // the spec's Constitution 12, with the human's +1: modifier +1
    CHECK(levels[2].toMap().value("hitPoints").toInt() == 4 + 1);
    REQUIRE(vm.creation()->createNew(values).isEmpty());

    // rolls that are not on the die are refused
    QVariantMap bad = values;
    bad.insert("hpRolls", QVariantList{9, 11});
    CharacterViewModel other;
    CHECK_FALSE(other.creation()->createNew(bad).isEmpty());
}

TEST_CASE("a hit die can be rolled", "[ui][creation][cre-01]") {
    CharacterViewModel vm;
    bool one = false, ten = false;
    for (int i = 0; i < 400; ++i) {
        const int v = vm.creation()->rollHitDie(10);
        CHECK(v >= 1);
        CHECK(v <= 10);
        one = one || v == 1;
        ten = ten || v == 10;
    }
    CHECK(one);
    CHECK(ten);
    CHECK(vm.creation()->rollHitDie(0) == 0);   // no such die
}

// ── equipment: giving a choice up, extra gear, a simple custom item (CRE-10) ─────────────────────────────────────────────────

TEST_CASE("an equipment choice can be skipped and taken back through the view model", "[ui][creation][cre-10]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(spec()).isEmpty());
    auto rowOf = [&](const QString& id) {
        for (const QVariant& r : vm.progression()->choicesOf("equipment"))
            if (r.toMap().value("id").toString() == id) return r.toMap();
        return QVariantMap();
    };
    const QVariantList rows = vm.progression()->choicesOf("equipment");
    REQUIRE(rows.size() >= 2);
    const QString first = rows[0].toMap().value("id").toString();
    CHECK_FALSE(rowOf(first).value("resolved").toBool());

    vm.bag()->skipEquipment(first);
    CHECK(rowOf(first).value("resolved").toBool());
    CHECK(rowOf(first).value("skipped").toBool());
    CHECK(rowOf(first).value("canReopen").toBool());
    CHECK(rowOf(first).value("picked").toString() == QStringLiteral("Skipped"));

    vm.bag()->reopenEquipment(first);
    CHECK_FALSE(rowOf(first).value("resolved").toBool());
    CHECK_FALSE(rowOf(first).value("skipped").toBool());

    vm.bag()->skipRemainingEquipmentChoices();
    for (const QVariant& r : vm.progression()->choicesOf("equipment")) CHECK(r.toMap().value("resolved").toBool());
}

TEST_CASE("extra gear is listed by name and taken back, and a simple custom item can be made and added", "[ui][creation][cre-10]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(spec()).isEmpty());
    CHECK(vm.bag()->additionalEquipment().isEmpty());

    vm.bag()->addAdditionalEquipment("dagger");
    QVariantList extras = vm.bag()->additionalEquipment();
    REQUIRE(extras.size() == 1);
    CHECK(extras[0].toMap().value("itemId").toString() == QStringLiteral("dagger"));
    CHECK_FALSE(extras[0].toMap().value("name").toString().isEmpty());
    CHECK_FALSE(extras[0].toMap().value("instanceId").toString().isEmpty());
    vm.bag()->addAdditionalEquipment("dagger");   // already added
    CHECK(vm.bag()->additionalEquipment().size() == 1);

    vm.bag()->removeAdditionalEquipment(extras[0].toMap().value("instanceId").toString());
    CHECK(vm.bag()->additionalEquipment().isEmpty());

    // a simple custom item: made once, found in the library, and added as extra gear
    const QString id = vm.bag()->createSimpleItem("CRE10 Lantern", "hooded, brass", "A shuttered lamp.");
    REQUIRE_FALSE(id.isEmpty());
    CHECK(id.startsWith(QStringLiteral("hb_cre10_lantern_")));
    vm.bag()->addAdditionalEquipment(id);
    extras = vm.bag()->additionalEquipment();
    REQUIRE(extras.size() == 1);
    CHECK(extras[0].toMap().value("name").toString() == QStringLiteral("CRE10 Lantern"));
    // nothing typed for a name: nothing is made
    CHECK(vm.bag()->createSimpleItem("   ", "", "").isEmpty());
}

// ── rolling ability scores, and a table that names how they are made (CRE-09) ─────────────────────────────────────────────────

TEST_CASE("the view model rolls six scores, and says whether a set of scores is the rolled one", "[ui][creation][cre-09]") {
    CharacterViewModel vm;
    QVariantList rolled = vm.creation()->rollAbilityScores();
    REQUIRE(rolled.size() == 6);
    for (const QVariant& v : rolled) {
        CHECK(v.toInt() >= 3);
        CHECK(v.toInt() <= 18);
    }
    // rolled again, it is a new set (six rolls that all match twice running would be a fixed generator)
    bool differs = false;
    for (int i = 0; i < 30 && !differs; ++i) differs = vm.creation()->rollAbilityScores() != rolled;
    CHECK(differs);

    auto scoresIn = [](const QVariantList& values) {
        QVariantMap m;
        const char* abilities[] = {"str", "dex", "con", "int", "wis", "cha"};
        for (int i = 0; i < 6; ++i) m.insert(QString::fromLatin1(abilities[i]), values[i]);
        return m;
    };
    CHECK(vm.creation()->rollSetValid(scoresIn(rolled), rolled));
    QVariantList reversed(rolled.rbegin(), rolled.rend());
    CHECK(vm.creation()->rollSetValid(scoresIn(reversed), rolled));   // given out in another order
    QVariantList changed = rolled;
    changed[0] = changed[0].toInt() == 18 ? 17 : changed[0].toInt() + 1;
    CHECK_FALSE(vm.creation()->rollSetValid(scoresIn(changed), rolled));   // a value that was not rolled
    CHECK_FALSE(vm.creation()->rollSetValid(scoresIn(rolled), QVariantList()));   // nothing rolled yet
}

TEST_CASE("a profile's way of making scores is saved, listed, and offered to the Builder", "[ui][creation][cre-09]") {
    CharacterViewModel vm;
    auto saved = [&](const QString& name, const QString& mode, const QString& id = QString()) {
        QVariantMap draft;
        draft.insert("name", name);
        draft.insert("baseRulesetId", "dnd5e-2014");
        draft.insert("abilityGenerationMode", mode);
        const QVariantMap result = vm.rules()->saveRuleProfile(id, draft);
        REQUIRE(result.value("ok").toBool());
        return result.value("id").toString();
    };
    auto rowOf = [&](const QString& id) {
        for (const QVariant& row : vm.rules()->ruleProfiles())
            if (row.toMap().value("id").toString() == id) return row.toMap();
        return QVariantMap();
    };

    const QString rolling = saved("CRE09 Rolling table", "roll");
    CHECK(rowOf(rolling).value("abilityGenerationMode").toString() == QStringLiteral("roll"));
    CHECK(vm.creation()->creationRules(rolling, "dnd5e-2014").value("abilityMode").toString() == QStringLiteral("roll"));

    // as written, and a table that names nothing, start on the standard array
    CHECK(vm.creation()->creationRules(QString(), "dnd5e-2014").value("abilityMode").toString() == QStringLiteral("standard"));
    const QString plain = saved("CRE09 Plain table", "standard");
    CHECK(rowOf(plain).value("abilityGenerationMode").toString() == QStringLiteral("standard"));
    CHECK(vm.creation()->creationRules(plain, "dnd5e-2014").value("abilityMode").toString() == QStringLiteral("standard"));

    // changed back
    saved("CRE09 Rolling table", "pointbuy", rolling);
    CHECK(rowOf(rolling).value("abilityGenerationMode").toString() == QStringLiteral("pointbuy"));
    CHECK(vm.creation()->creationRules(rolling, "dnd5e-2014").value("abilityMode").toString() == QStringLiteral("pointbuy"));
}

// ── a campaign chosen or named while the character is made (CRE-07) ─────────────────────────────────────────────────────────

TEST_CASE("a character made for a campaign joins an existing one, or one made for it", "[ui][campaign][cre-07]") {
    CampaignViewModel vm;
    const QString ash = vm.createCampaign("CRE07 The Ash Road");
    REQUIRE_FALSE(ash.isEmpty());
    const int before = vm.campaigns().size();
    auto partyOf = [&](const QString& id) {
        vm.setSelectedId(id);
        QStringList ids;
        for (const QVariant& m : vm.selected().value("party").toList()) ids << m.toMap().value("id").toString();
        return ids;
    };

    // an existing campaign: the character is in its party, and nothing new is made
    CHECK(vm.joinOrCreate("cre07-a", ash, QString()) == ash);
    CHECK(partyOf(ash) == QStringList{"cre07-a"});
    CHECK(vm.campaigns().size() == before);

    // a name: a campaign is made with the character in it (the name is trimmed)
    const QString made = vm.joinOrCreate("cre07-b", QString(), "  CRE07 The Low Tide  ");
    REQUIRE_FALSE(made.isEmpty());
    CHECK(made != ash);
    CHECK(vm.campaigns().size() == before + 1);
    CHECK(partyOf(made) == QStringList{"cre07-b"});
    CHECK(vm.selected().value("name").toString() == QStringLiteral("CRE07 The Low Tide"));

    // a name that is already a campaign's (in any case): the character joins that one, so there are not two of them
    CHECK(vm.joinOrCreate("cre07-c", QString(), "cre07 the low tide") == made);
    CHECK(vm.campaigns().size() == before + 1);
    CHECK(partyOf(made).contains("cre07-c"));

    // an existing campaign is chosen over a name, since the person picked one
    CHECK(vm.joinOrCreate("cre07-d", ash, "Something else") == ash);
    CHECK(vm.campaigns().size() == before + 1);

    // nothing asked, a blank name, an unknown campaign, no character: nothing is done and nothing is returned
    CHECK(vm.joinOrCreate("cre07-e", QString(), QString()).isEmpty());
    CHECK(vm.joinOrCreate("cre07-e", QString(), "   ").isEmpty());
    CHECK(vm.joinOrCreate("cre07-e", "not-a-campaign", QString()).isEmpty());
    CHECK(vm.joinOrCreate(QString(), ash, QString()).isEmpty());
    CHECK(vm.campaigns().size() == before + 1);
    CHECK_FALSE(partyOf(ash).contains("cre07-e"));
}

// ── the class list says at which level each class offers a subclass (CRE-08) ───────────────────────────────────────────────

TEST_CASE("the Builder's class list gives the level each SRD class offers its subclass at", "[ui][creation][cre-08]") {
    CharacterViewModel vm;
    auto levelOf = [&](const char* ruleset, const char* classId) {
        for (const QVariant& row : vm.creation()->creationOptions(QString::fromLatin1(ruleset)).value("classes").toList())
            if (row.toMap().value("id").toString() == QString::fromLatin1(classId)) return row.toMap().value("subclassLevel").toInt();
        return -1;
    };
    CHECK(levelOf("dnd5e-2014", "cleric") == 1);
    CHECK(levelOf("dnd5e-2014", "wizard") == 2);
    CHECK(levelOf("dnd5e-2014", "fighter") == 3);
    CHECK(levelOf("dnd5e-2024", "cleric_2024") == 3);
}

// ── a subclass says what it gives, so it can be chosen in its own step (CRE-08) ───────────────────────────────────────────────

TEST_CASE("each subclass of a class is listed with the features it gives", "[ui][creation][cre-08]") {
    CharacterViewModel vm;
    const QVariantList subclasses = vm.creation()->subclassesFor(QStringLiteral("cleric"));
    REQUIRE_FALSE(subclasses.isEmpty());
    for (const QVariant& row : subclasses) {
        const QVariantMap s = row.toMap();
        INFO(s.value("id").toString().toStdString());
        CHECK_FALSE(s.value("name").toString().isEmpty());
        CHECK_FALSE(s.value("summary").toString().isEmpty());
    }
    // a class with no subclass lists none
    CHECK(vm.creation()->subclassesFor(QStringLiteral("not-a-class")).isEmpty());
}

// ── the Builder offers a prepared caster its cantrips (CRE-05) ────────────────────────────────────────────────────────────────

TEST_CASE("a new cleric and a new druid are offered their cantrips, and a level 4 wizard its fourth", "[ui][creation][cre-05]") {
    auto cantripsWaiting = [](const QVariantMap& spec) {
        CharacterViewModel vm;
        REQUIRE(vm.creation()->createNew(spec).isEmpty());
        int n = 0;
        for (const QVariant& row : vm.progression()->pendingChoices()) {
            const QVariantMap c = row.toMap();
            if (c.value("kind").toString() == QStringLiteral("spell") && c.value("id").toString().contains(QStringLiteral("cantrip")))
                n += c.value("count").toInt();
        }
        return n;
    };
    QVariantMap cleric = spec();
    cleric.insert("classId", "cleric");
    CHECK(cantripsWaiting(cleric) == 3);
    QVariantMap druid = spec();
    druid.insert("classId", "druid");
    CHECK(cantripsWaiting(druid) == 2);
    QVariantMap wizard = spec();
    wizard.insert("classId", "wizard");
    wizard.insert("level", 4);
    CHECK(cantripsWaiting(wizard) == 4);   // three at the first level, one more at the fourth
}

// ── which campaigns a character is in, changed from the character's own page (CRE-03)───────────────────────────────────────

TEST_CASE("a character's campaigns are listed and changed from the character's side", "[ui][campaign][cre-03]") {
    CampaignViewModel vm;
    const QString ash = vm.createCampaign("The Ash Road");
    const QString tide = vm.createCampaign("The Low Tide");
    REQUIRE_FALSE(ash.isEmpty());
    REQUIRE_FALSE(tide.isEmpty());
    const QString hero = QStringLiteral("cre03-hero");

    auto memberOf = [&](const QString& campaign) {
        for (const QVariant& row : vm.membership(hero))
            if (row.toMap().value("id").toString() == campaign) return row.toMap().value("member").toBool();
        FAIL("campaign " << campaign.toStdString() << " is not listed");
        return false;
    };
    // every campaign is listed, none joined
    CHECK(vm.membership(hero).size() == 2);
    CHECK_FALSE(memberOf(ash));
    CHECK_FALSE(memberOf(tide));

    vm.setMembership(hero, ash, true);
    CHECK(memberOf(ash));
    CHECK_FALSE(memberOf(tide));
    // the party of that campaign now has the character (the same data the campaigns page shows)
    vm.setSelectedId(ash);
    CHECK(vm.selected().value("party").toList().size() == 1);

    vm.setMembership(hero, ash, true);   // again: still one place in the party
    vm.setSelectedId(ash);
    CHECK(vm.selected().value("party").toList().size() == 1);

    vm.setMembership(hero, tide, true);
    vm.setMembership(hero, ash, false);
    CHECK_FALSE(memberOf(ash));
    CHECK(memberOf(tide));
    vm.setSelectedId(ash);
    CHECK(vm.selected().value("party").toList().isEmpty());

    // nothing to change: an unknown campaign, or no character
    const QVariantList before = vm.membership(hero);
    vm.setMembership(hero, QStringLiteral("not-a-campaign"), true);
    vm.setMembership(QString(), tide, true);
    CHECK(vm.membership(hero) == before);
    CHECK(vm.membership(QString()).isEmpty());   // no character: nothing to show
}

// ── house rules reach the rules they govern (EffectiveRules) ─────────────────────────────────────────────────────────────────

namespace {

// a fighter taken to `levels` with every hit die spent, playing under a profile whose house rules are `customRules` (empty: none selected)
void openSpentFighter(CharacterViewModel& vm, int levels, const QVariantMap& customRules) {
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    if (!customRules.isEmpty()) {
        QVariantMap draft;
        draft.insert("name", "House rules");
        draft.insert("baseRulesetId", "dnd5e-2014");
        draft.insert("customRules", customRules);
        const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
        REQUIRE(saved.value("ok").toBool());
        vm.rules()->selectRuleProfile(saved.value("id").toString());
        REQUIRE(vm.rules()->activeRuleProfileName() == QStringLiteral("House rules"));
    }
    for (int i = 1; i < levels; ++i) vm.progression()->levelUp(QStringLiteral("fighter"), 0);
    for (int i = 0; i < levels; ++i) vm.play()->spendHitDie(0, 1);
}

int remainingDice(const CharacterViewModel& vm) {
    int total = 0;
    for (const QVariant& v : vm.play()->hitDicePools()) total += v.toMap().value("remaining").toInt();
    return total;
}

}   // namespace

TEST_CASE("the long rest hit dice house rule changes the budget shown, the preview and the rest itself alike", "[ui][effectiverules][rest]") {
    SECTION("no profile: half the level") {
        CharacterViewModel vm;
        openSpentFighter(vm, 6, {});
        REQUIRE(remainingDice(vm) == 0);
        CHECK(vm.play()->hitDiceBudget() == 3);
        vm.play()->longRest({});
        CHECK(remainingDice(vm) == 3);
    }
    SECTION("the rule on: every die") {
        CharacterViewModel vm;
        QVariantMap rules;
        rules.insert("fullHitDiceOnLongRest", true);
        openSpentFighter(vm, 6, rules);
        REQUIRE(remainingDice(vm) == 0);
        CHECK(vm.play()->hitDiceBudget() == 6);
        // the preview is the rest, run on a copy: the same number must show before it is taken
        bool previewSaysSix = false;
        for (const QVariant& row : vm.play()->previewLongRest({})) {
            const QVariantMap m = row.toMap();
            if (m.value("label").toString().contains(QStringLiteral("Hit dice"), Qt::CaseInsensitive)) {
                previewSaysSix = previewSaysSix || m.value("after").toString().contains(QStringLiteral("6"));
            }
        }
        CHECK(previewSaysSix);
        CHECK(remainingDice(vm) == 0);   // the preview changed nothing
        vm.play()->longRest({});
        CHECK(remainingDice(vm) == 6);
    }
}

TEST_CASE("a character dropped to 0 hit points shows the death-save row, and healed loses it", "[ui][hitpoints][deathsaves]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    REQUIRE(vm.maxHp() > 0);
    CHECK_FALSE(vm.play()->deathSaves().value("atZero").toBool());
    vm.play()->damageForm(500, QString(), false);
    REQUIRE(vm.hp() == 0);
    CHECK(vm.play()->deathSaves().value("atZero").toBool());
    vm.play()->heal(3);
    CHECK_FALSE(vm.play()->deathSaves().value("atZero").toBool());
}

TEST_CASE("the death save house rule changes what damage and healing do to the counted failures", "[ui][effectiverules][hitpoints]") {
    auto failuresOf = [](const CharacterViewModel& vm) { return vm.play()->deathSaves().value("failures").toInt(); };
    SECTION("no profile: a fresh drop starts a fresh count") {
        CharacterViewModel vm;
        vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
        REQUIRE(vm.loaded());
        vm.play()->damageForm(500, QString(), false);
        vm.play()->deathSave(false);
        vm.play()->deathSave(false);
        REQUIRE(failuresOf(vm) == 2);
        vm.play()->heal(3);
        CHECK(failuresOf(vm) == 0);
        vm.play()->damageForm(500, QString(), false);
        CHECK(failuresOf(vm) == 0);
    }
    SECTION("the rule on: the failures survive the healing and the next drop") {
        CharacterViewModel vm;
        vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
        REQUIRE(vm.loaded());
        QVariantMap draft;
        draft.insert("name", "House rules");
        draft.insert("baseRulesetId", "dnd5e-2014");
        QVariantMap rules;
        rules.insert("deathSavesPersist", true);
        draft.insert("customRules", rules);
        const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
        REQUIRE(saved.value("ok").toBool());
        vm.rules()->selectRuleProfile(saved.value("id").toString());

        vm.play()->damageForm(500, QString(), false);
        vm.play()->deathSave(false);
        vm.play()->deathSave(false);
        REQUIRE(failuresOf(vm) == 2);
        vm.play()->heal(3);
        CHECK(failuresOf(vm) == 2);
        vm.play()->damageForm(500, QString(), false);
        CHECK(failuresOf(vm) == 2);
        vm.play()->longRest({});
        CHECK(failuresOf(vm) == 0);
    }
}

namespace {

QVariantList asiRows(const CharacterViewModel& vm) {
    QVariantList out;
    for (const QVariant& c : vm.progression()->pendingChoices()) {
        if (c.toMap().value("kind").toString() == QStringLiteral("asi")) out.push_back(c);
    }
    return out;
}

// a fighter at level 4 playing under a profile with the given house rules and ability cap (cap < 0: none set)
void openFighterAtFour(CharacterViewModel& vm, const QVariantMap& customRules, int cap = -1) {
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    QVariantMap draft;
    draft.insert("name", "House rules");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("customRules", customRules);
    if (cap >= 0) draft.insert("maxAbilityScore", cap);
    const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    vm.rules()->selectRuleProfile(saved.value("id").toString());
    for (int i = 0; i < 3; ++i) vm.progression()->levelUp(QStringLiteral("fighter"), 0);
}

}   // namespace

TEST_CASE("asiMode both opens an improvement and a feat as two decisions, and the window is told which is which", "[ui][effectiverules][asi]") {
    CharacterViewModel vm;
    QVariantMap rules;
    rules.insert("asiMode", QStringLiteral("both"));
    openFighterAtFour(vm, rules);

    const QVariantList rows = asiRows(vm);
    REQUIRE(rows.size() == 2);
    QString asiId, featId;
    for (const QVariant& r : rows) {
        const QVariantMap m = r.toMap();
        (m.value("allow").toString() == QStringLiteral("asi") ? asiId : featId) = m.value("id").toString();
    }
    REQUIRE_FALSE(asiId.isEmpty());
    REQUIRE_FALSE(featId.isEmpty());

    // the feat's slot will not take an improvement, and nothing changes
    const int strBefore = vm.abilities().at(0).toMap().value("score").toInt();
    vm.progression()->takeAsi(featId, {QStringLiteral("str"), QStringLiteral("str")});
    CHECK(vm.abilities().at(0).toMap().value("score").toInt() == strBefore);
    CHECK(asiRows(vm).size() == 2);

    vm.progression()->takeAsi(asiId, {QStringLiteral("str"), QStringLiteral("str")});
    CHECK(vm.abilities().at(0).toMap().value("score").toInt() == strBefore + 2);
    REQUIRE(asiRows(vm).size() == 1);   // the feat is still waiting: the improvement did not stand in for it
    CHECK(asiRows(vm).at(0).toMap().value("allow").toString() == QStringLiteral("feat"));
}

TEST_CASE("with no profile an improvement level offers either path, as it always did", "[ui][effectiverules][asi]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    for (int i = 0; i < 3; ++i) vm.progression()->levelUp(QStringLiteral("fighter"), 0);
    const QVariantList rows = asiRows(vm);
    REQUIRE(rows.size() == 1);
    CHECK(rows.at(0).toMap().value("allow").toString() == QStringLiteral("either"));
}

TEST_CASE("an ability score improvement past the cap the profile sets is refused, and taken in full when overruled", "[ui][effectiverules][asi][overrule]") {
    CharacterViewModel vm;
    QVariantMap rules;
    rules.insert("asiMode", QStringLiteral("asi_only"));
    // the cap is read once the profile is chosen, so find the score first on a character with no profile
    CharacterViewModel probe;
    probe.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(probe.loaded());
    const int strBefore = probe.abilities().at(0).toMap().value("score").toInt();

    openFighterAtFour(vm, rules, strBefore + 1);
    const QVariantList rows = asiRows(vm);
    REQUIRE(rows.size() == 1);
    vm.progression()->takeAsi(rows.at(0).toMap().value("id").toString(), {QStringLiteral("str"), QStringLiteral("str")});
    CHECK(vm.abilities().at(0).toMap().value("score").toInt() == strBefore);   // +2 asked, one point of room: asked about, not trimmed (decision 10)
    REQUIRE_FALSE(vm.overrulable().isEmpty());
    CHECK(vm.overrulable().value("reasons").toStringList().first() ==
          QStringLiteral("STR %1: the cap at this table is %2.").arg(strBefore + 2).arg(strBefore + 1));
    vm.overruleLast();
    CHECK(vm.abilities().at(0).toMap().value("score").toInt() == strBefore + 2);   // past the cap, for this improvement only
    CHECK(vm.message().contains(QStringLiteral("Overruled: the ability cap")));   // said; a choice is not a timeline step on the desktop
}

// ── decision 1, widened (2026-11-25): raise the cap during an improvement, the phone's words ───────────────────────────────────

namespace {
QVariantMap activeProfile(CharacterViewModel& vm) {
    for (const QVariant& row : vm.rules()->ruleProfiles())
        if (row.toMap().value("active").toBool()) return row.toMap();
    return {};
}
int strengthOf(CharacterViewModel& vm) { return vm.abilities().at(0).toMap().value("score").toInt(); }
const QString kRaiseOrOverrule = QStringLiteral(" for this character from now on, or Overrule it for this improvement only. The history says which.");
}   // namespace

TEST_CASE("an improvement past the cap offers to raise it, and a character on its own rules has them raised", "[ui][asi][caps][decision1]") {
    CharacterViewModel vm;
    CharacterViewModel probe;
    probe.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(probe.loaded());
    const int strBefore = strengthOf(probe);
    openFighterAtFour(vm, QVariantMap{{"asiMode", QStringLiteral("asi_only")}}, strBefore + 1);
    const QString profileId = activeProfile(vm).value("id").toString();
    REQUIRE_FALSE(profileId.isEmpty());

    vm.progression()->takeAsi(asiRows(vm).at(0).toMap().value("id").toString(), {QStringLiteral("str"), QStringLiteral("str")});
    const QString needed = QString::number(strBefore + 2);
    CHECK(vm.message() == QStringLiteral("STR %1: the cap at this table is %2. Raise the cap to %1").arg(needed).arg(strBefore + 1) + kRaiseOrOverrule);
    const QVariantMap raise = vm.overrulable().value("raiseCap").toMap();
    CHECK(raise.value("label").toString() == QStringLiteral("Raise the cap to ") + needed);
    CHECK(raise.value("title").toString() == QStringLiteral("Raise the cap"));
    CHECK(raise.value("warning").toString().startsWith(QStringLiteral("This raises the ability cap of \"House rules\"")));

    vm.progression()->raiseCapAndRetry();
    CHECK(strengthOf(vm) == strBefore + 2);   // taken under the raised cap, not overruled
    CHECK(activeProfile(vm).value("id").toString() == profileId);   // the same rules, their cap raised
    CHECK(activeProfile(vm).value("maxAbilityScore").toInt() == strBefore + 2);
    CHECK(vm.overrulable().isEmpty());
}

TEST_CASE("raising the cap of rules another character shares moves this one to rules of its own, and leaves the others", "[ui][asi][caps][decision1]") {
    CharacterViewModel vm;
    CharacterViewModel probe;
    probe.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(probe.loaded());
    const int strBefore = strengthOf(probe);
    openFighterAtFour(vm, QVariantMap{{"asiMode", QStringLiteral("asi_only")}}, strBefore + 1);
    const QString shared = activeProfile(vm).value("id").toString();
    const QString fighterId = vm.currentId();
    vm.openFile(fixture("synthetic/choices-5e-wizard-L1.json"));   // another character on the same rules
    vm.rules()->selectRuleProfile(shared);
    vm.openStored(fighterId);

    vm.progression()->takeAsi(asiRows(vm).at(0).toMap().value("id").toString(), {QStringLiteral("str"), QStringLiteral("str")});
    const QString needed = QString::number(strBefore + 2);
    const QVariantMap raise = vm.overrulable().value("raiseCap").toMap();
    CHECK(raise.value("title").toString() == QStringLiteral("Raise the cap: rules of its own"));
    CHECK(raise.value("warning").toString().contains(QStringLiteral("the rules it shares with other characters")));

    vm.progression()->raiseCapAndRetry();
    CHECK(strengthOf(vm) == strBefore + 2);
    const QVariantMap own = activeProfile(vm);
    CHECK(own.value("id").toString() != shared);
    CHECK(own.value("name").toString() == QStringLiteral("House rules, ability cap ") + needed);
    CHECK(own.value("maxAbilityScore").toInt() == strBefore + 2);
    for (const QVariant& row : vm.rules()->ruleProfiles())
        if (row.toMap().value("id").toString() == shared) CHECK(row.toMap().value("maxAbilityScore").toInt() == strBefore + 1);   // untouched
}

// ── point buy follows the table's rules at creation ──────────────────────────────────────────────────────────────────────────

namespace {

// a saved profile on this computer, by its rules; the id it was kept under
QString saveProfile(CharacterViewModel& vm, const QString& name, const QVariantMap& customRules, const QString& hpMode = QString(),
                    const QString& baseRulesetId = QStringLiteral("dnd5e-2014")) {
    QVariantMap draft;
    draft.insert("name", name);
    draft.insert("baseRulesetId", baseRulesetId);
    draft.insert("customRules", customRules);
    if (!hpMode.isEmpty()) draft.insert("hpMode", hpMode);
    const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    return saved.value("id").toString();
}

// the six scores of the 32-point spread the benchmark names: 15 15 14 12 11 8
QVariantMap thirtyTwoPoints() {
    QVariantMap s;
    s.insert("str", 15);
    s.insert("dex", 15);
    s.insert("con", 14);
    s.insert("int", 12);
    s.insert("wis", 11);
    s.insert("cha", 8);
    return s;
}

QVariantMap fighterSpec(const QVariantMap& stats, const QString& method, const QString& profileId = QString()) {
    QVariantMap v = spec();
    v.insert("stats", stats);
    v.insert("scoreMethod", method);
    if (!profileId.isEmpty()) v.insert("ruleProfileId", profileId);
    return v;
}

}   // namespace

TEST_CASE("the point buy a table allows is read from the profile it chose", "[ui][pointbuy][ruleprofiles]") {
    CharacterViewModel vm;
    QVariantMap rules;
    rules.insert("pointBuyPoints", 32);
    const QString id = saveProfile(vm, "Heroic", rules);

    const QVariantMap standard = vm.creation()->pointBuyFor(QString(), QStringLiteral("dnd5e-2014"));
    CHECK(standard.value("budget").toInt() == 27);
    CHECK(standard.value("minimum").toInt() == 8);
    CHECK(standard.value("maximum").toInt() == 15);
    CHECK(standard.value("costs").toMap().value("15").toInt() == 9);
    CHECK(standard.value("costs").toMap().value("8").toInt() == 0);

    const QVariantMap heroic = vm.creation()->pointBuyFor(id, QStringLiteral("dnd5e-2014"));
    CHECK(heroic.value("budget").toInt() == 32);
    CHECK(vm.creation()->pointBuyFor(id, QStringLiteral("dnd5e-2024")).value("budget").toInt() == 32);   // the same game family
    CHECK(vm.creation()->pointBuyFor(id, QStringLiteral("pf2e")).value("budget").toInt() == 27);   // another game: the profile does not apply
    CHECK(vm.creation()->pointBuyFor(QStringLiteral("no-such-profile"), QStringLiteral("dnd5e-2014")).value("budget").toInt() == 27);
}

TEST_CASE("the Builder lists the profiles that fit the rules being built under", "[ui][pointbuy][ruleprofiles]") {
    CharacterViewModel vm;
    const QString id = saveProfile(vm, "Heroic", QVariantMap());
    QStringList names;
    for (const QVariant& p : vm.creation()->creationProfiles(QStringLiteral("dnd5e-2014"))) names << p.toMap().value("name").toString();
    CHECK(names.contains(QStringLiteral("Heroic")));
    CHECK(names.size() == 3);   // the two built-in as-written sets and this one
    CHECK(vm.creation()->creationProfiles(QStringLiteral("pf2e")).isEmpty());
    (void)id;
}

TEST_CASE("a point buy is held to the table's budget when the character is made", "[ui][pointbuy][creation]") {
    CharacterViewModel vm;
    QVariantMap rules;
    rules.insert("pointBuyPoints", 32);
    const QString heroic = saveProfile(vm, "Heroic", rules);

    SECTION("the standard table refuses 32 points, and says why") {
        const QString why = vm.creation()->beginDraft(fighterSpec(thirtyTwoPoints(), QStringLiteral("pointbuy")));
        CHECK(why.contains(QStringLiteral("32")));
        CHECK(why.contains(QStringLiteral("27")));
        CHECK_FALSE(vm.drafting());
    }
    SECTION("the table that sets 32 accepts it, and the character is under that profile") {
        const QString why = vm.creation()->beginDraft(fighterSpec(thirtyTwoPoints(), QStringLiteral("pointbuy"), heroic));
        CHECK(why.isEmpty());
        CHECK(vm.drafting());
        CHECK(vm.rules()->activeRuleProfileName() == QStringLiteral("Heroic"));
    }
    SECTION("a spread that is not bought by points is not held to the table") {
        CHECK(vm.creation()->beginDraft(fighterSpec(thirtyTwoPoints(), QStringLiteral("manual"))).isEmpty());
    }
    SECTION("a profile that does not fit the rules is refused, not ignored") {
        const QString pf2e = saveProfile(vm, "Other game", QVariantMap(), QString(), QStringLiteral("pf2e"));
        const QString why = vm.creation()->createNew(fighterSpec(stats(), QStringLiteral("manual"), pf2e));
        CHECK_FALSE(why.isEmpty());
        CHECK_FALSE(vm.loaded());
    }
}

TEST_CASE("a character is made under the profile it chose: its hit point rule applies from the first level", "[ui][pointbuy][creation][ruleprofiles]") {
    auto maxHpAtThree = [](const QString& hpMode) {
        CharacterViewModel vm;
        QString profileId;
        if (!hpMode.isEmpty()) profileId = saveProfile(vm, "House", QVariantMap(), hpMode);
        QVariantMap v = fighterSpec(stats(), QStringLiteral("manual"), profileId);
        v.insert("level", 3);
        REQUIRE(vm.creation()->createNew(v).isEmpty());
        return vm.maxHp();
    };
    CHECK(maxHpAtThree(QStringLiteral("max")) > maxHpAtThree(QString()));
}

TEST_CASE("a table without feats offers no feat at an improvement level, and refuses one from anywhere", "[ui][effectiverules][feats]") {
    CharacterViewModel vm;
    QVariantMap rules;
    rules.insert("featsEnabled", false);
    openFighterAtFour(vm, rules);
    CHECK_FALSE(vm.rules()->featsEnabled());

    const QVariantList rows = asiRows(vm);
    REQUIRE(rows.size() == 1);
    CHECK(rows.at(0).toMap().value("allow").toString() == QStringLiteral("asi"));

    vm.progression()->takeFeat(rows.at(0).toMap().value("id").toString(), QStringLiteral("grappler"), QString(), QVariantMap());
    CHECK(asiRows(vm).size() == 1);   // still waiting: the feat was refused
    CHECK(vm.progression()->addFeat(QStringLiteral("grappler"), QString(), QVariantMap()).contains(QStringLiteral("Feats are not allowed")));
}

TEST_CASE("a table that uses feats still takes one, as before", "[ui][effectiverules][feats]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    CHECK(vm.rules()->featsEnabled());
    CHECK(vm.progression()->addFeat(QStringLiteral("grappler"), QString(), QVariantMap()).isEmpty());
}

// ── skillOverlapMode: a background that covers part of the class's skill list ───────────────────────────────────────────────────

namespace {

// an acolyte fighter (insight and religion trained by the background) whose class skill choice is reshaped into a three-skill list with
// two picks, so the background leaves it one short; written to a file the window can open
QUrl skillShortfallFile(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile in(QCoreApplication::applicationDirPath() + QStringLiteral("/packs/") + QString::fromLatin1(pack));   // the shipped packs, copied beside the test
        REQUIRE(in.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(in.readAll().toStdString()));
    }
    CharacterSpec cs;
    cs.id = "skill-shortfall";
    cs.name = "Overlap";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(cs, apptest::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    bool reshaped = false;
    for (auto& c : made.character->entity()["choices"]) {
        if (c["definition"].value("kind", std::string()) != "skill") continue;
        OrderedJson pool = OrderedJson::array();
        for (const char* skill : {"insight", "religion", "history"}) pool.push_back(OrderedJson{{"id", skill}, {"label", skill}, {"value", skill}});
        c["definition"]["pool"] = pool;
        c["definition"]["count"] = 2;
        reshaped = true;
        break;
    }
    REQUIRE(reshaped);
    const QString path = dir.path() + "/skill-shortfall.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

QVariantMap skillRowOf(const CharacterViewModel& vm) {
    for (const QVariant& c : vm.progression()->pendingChoices()) {
        if (c.toMap().value("kind").toString() == QStringLiteral("skill")) return c.toMap();
    }
    return {};
}

QStringList optionIdsWith(const QVariantMap& row, const char* flag) {
    QStringList ids;
    for (const QVariant& o : row.value("options").toList()) {
        if (!flag || o.toMap().value(flag).toBool()) ids << o.toMap().value("id").toString();
    }
    return ids;
}

}   // namespace

TEST_CASE("by default a background that overlaps the class's skills opens replacements, and the pick is taken", "[ui][effectiverules][skills]") {
    QTemporaryDir dir;
    CharacterViewModel vm;
    vm.openFile(skillShortfallFile(dir));
    REQUIRE(vm.loaded());
    QVariantMap row = skillRowOf(vm);
    REQUIRE_FALSE(row.isEmpty());
    CHECK(row.value("achievable").toInt() == 2);
    CHECK(optionIdsWith(row, "alreadyTrained") == QStringList({QStringLiteral("insight"), QStringLiteral("religion")}));
    CHECK_FALSE(optionIdsWith(row, "replacement").isEmpty());

    vm.progression()->resolvePending(row.value("id").toString(), QStringLiteral("pick"), {QStringLiteral("history"), QStringLiteral("repl_stealth")});
    CHECK(skillRowOf(vm).isEmpty());   // taken
}

TEST_CASE("a table set to warn keeps the class list and accepts fewer picks", "[ui][effectiverules][skills]") {
    QTemporaryDir dir;
    CharacterViewModel vm;
    vm.openFile(skillShortfallFile(dir));
    REQUIRE(vm.loaded());
    QVariantMap rules;
    rules.insert("skillOverlapMode", QStringLiteral("warn"));
    saveProfile(vm, "Warn", rules);
    vm.rules()->selectRuleProfile(vm.rules()->ruleProfiles().last().toMap().value("id").toString());

    QVariantMap row = skillRowOf(vm);
    REQUIRE_FALSE(row.isEmpty());
    CHECK(row.value("achievable").toInt() == 1);
    CHECK(optionIdsWith(row, "replacement").isEmpty());

    // a replacement is refused here, and the choice stays waiting
    vm.progression()->resolvePending(row.value("id").toString(), QStringLiteral("pick"), {QStringLiteral("history"), QStringLiteral("repl_stealth")});
    CHECK_FALSE(skillRowOf(vm).isEmpty());
    // one real pick, padded with a skill already held, is how fewer picks are accepted
    vm.progression()->resolvePending(row.value("id").toString(), QStringLiteral("pick"), {QStringLiteral("history"), QStringLiteral("insight")});
    CHECK(skillRowOf(vm).isEmpty());
}

// ── featAtCreation: whether a character is offered a free feat while it is being made ───────────────────────────────────────────

TEST_CASE("the free feat at creation is offered only by a table that has the rule, and only if feats are used", "[ui][effectiverules][feats][creation]") {
    CharacterViewModel vm;
    QVariantMap on;
    on.insert("featAtCreation", true);
    QVariantMap onButNoFeats;
    onButNoFeats.insert("featAtCreation", true);
    onButNoFeats.insert("featsEnabled", false);
    QVariantMap off;
    off.insert("featAtCreation", false);
    const QString yes = saveProfile(vm, "Free feat", on);
    const QString noFeats = saveProfile(vm, "No feats", onButNoFeats);
    const QString no = saveProfile(vm, "Plain", off);

    const QString ruleset = QStringLiteral("dnd5e-2014");
    CHECK_FALSE(vm.creation()->creationRules(QString(), ruleset).value("freeFeat").toBool());   // as written
    CHECK_FALSE(vm.creation()->creationRules(no, ruleset).value("freeFeat").toBool());
    CHECK(vm.creation()->creationRules(yes, ruleset).value("freeFeat").toBool());
    CHECK(vm.creation()->creationRules(yes, ruleset).value("featAtCreation").toBool());
    CHECK_FALSE(vm.creation()->creationRules(noFeats, ruleset).value("freeFeat").toBool());   // the rule is on, but there are no feats to give
    CHECK_FALSE(vm.creation()->creationRules(noFeats, ruleset).value("featsEnabled").toBool());
    CHECK_FALSE(vm.creation()->creationRules(yes, QStringLiteral("pf2e")).value("freeFeat").toBool());   // another game: the profile does not apply
}

TEST_CASE("the sheet tells how long this table's rests take, and says so when one is taken", "[ui][effectiverules][rest]") {
    SECTION("the book's lengths") {
        CharacterViewModel vm;
        vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
        REQUIRE(vm.loaded());
        CHECK(vm.rules()->shortRestLength() == QStringLiteral("1 hour"));
        CHECK(vm.rules()->longRestLength() == QStringLiteral("8 hours"));
        vm.play()->shortRest();
        CHECK(vm.message().contains(QStringLiteral("1 hour")));
    }
    SECTION("a table that sets its own") {
        CharacterViewModel vm;
        vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
        REQUIRE(vm.loaded());
        QVariantMap rules;
        rules.insert("shortRestMinutes", QStringLiteral("10"));
        rules.insert("longRestHours", QStringLiteral("24"));
        saveProfile(vm, "Slow", rules);
        vm.rules()->selectRuleProfile(vm.rules()->ruleProfiles().last().toMap().value("id").toString());
        CHECK(vm.rules()->shortRestLength() == QStringLiteral("10 min"));
        CHECK(vm.rules()->longRestLength() == QStringLiteral("24 hours"));
        vm.play()->shortRest();
        CHECK(vm.message().contains(QStringLiteral("10 min")));
        vm.play()->longRest({});
        CHECK(vm.message().contains(QStringLiteral("24 hours")));
    }
}

// ── lockPlayerFreeEdit: a table that does not let players free-edit their sheets ─────────────────────────────────────────────

TEST_CASE("a table that locks Free Edit refuses the edit, and leaves nothing behind", "[ui][effectiverules][override]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    CHECK_FALSE(vm.rules()->freeEditLocked());
    const int acBefore = vm.armorClass();

    QVariantMap rules;
    rules.insert("lockPlayerFreeEdit", true);
    const QString lockedId = saveProfile(vm, "Locked", rules);
    vm.rules()->selectRuleProfile(lockedId);
    CHECK(vm.rules()->freeEditLocked());

    const bool couldUndoBefore = vm.canUndo();
    const int historyBefore = vm.timeline().size();
    vm.edits()->applyCharacterOverride(QStringLiteral("ac"), QStringLiteral("set"), 1, QStringLiteral("Sneaky"));
    CHECK(vm.armorClass() == acBefore);
    CHECK(vm.edits()->characterOverrides().isEmpty());
    CHECK(vm.message().contains(QStringLiteral("locked")));
    CHECK(vm.canUndo() == couldUndoBefore);   // a refused edit is not an entry in the history
    CHECK(vm.timeline().size() == historyBefore);

    // choosing a table that does not lock it gives the edit back
    vm.rules()->selectRuleProfile(QString());
    CHECK_FALSE(vm.rules()->freeEditLocked());
    vm.edits()->applyCharacterOverride(QStringLiteral("ac"), QStringLiteral("set"), 1, QStringLiteral("Allowed"));
    CHECK(vm.armorClass() == 1);
    REQUIRE(vm.edits()->characterOverrides().size() == 1);
    const QString overrideId = vm.edits()->characterOverrides().at(0).toMap().value("id").toString();

    // locked again: the override already made stays, and cannot be taken off from the locked Free Edit either
    vm.rules()->selectRuleProfile(lockedId);
    vm.edits()->cancelCharacterOverride(overrideId);
    CHECK(vm.edits()->characterOverrides().size() == 1);
    CHECK(vm.armorClass() == 1);
    vm.rules()->selectRuleProfile(QString());
    vm.edits()->cancelCharacterOverride(overrideId);
    CHECK(vm.edits()->characterOverrides().isEmpty());
}

TEST_CASE("the sheet carries the table's flanking rule as a note for the attacks", "[ui][effectiverules][flanking]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    CHECK(vm.rules()->flankingNote().isEmpty());

    QVariantMap advantage;
    advantage.insert("flankingMode", QStringLiteral("advantage"));
    vm.rules()->selectRuleProfile(saveProfile(vm, "Flank", advantage));
    CHECK(vm.rules()->flankingNote() == QStringLiteral("Flanking: advantage on melee attacks (table rule)"));

    QVariantMap plusTwo;
    plusTwo.insert("flankingMode", QStringLiteral("plus_two"));
    vm.rules()->selectRuleProfile(saveProfile(vm, "Flank2", plusTwo));
    CHECK(vm.rules()->flankingNote() == QStringLiteral("Flanking: +2 to hit (table rule)"));

    vm.rules()->selectRuleProfile(QString());
    CHECK(vm.rules()->flankingNote().isEmpty());
}

// ── largeCreatureWeaponDice ──────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// a fighter made Large by the one feature that says so, with a longsword in hand; written to a file the window can open
[[maybe_unused]] QUrl armedGiantFile(QTemporaryDir& dir) {
    ItemCatalog catalog;
    for (const char* pack : {"grimoire.srd.5.1.json", "grimoire.srd.5.2.1.json"}) {
        QFile in(QCoreApplication::applicationDirPath() + QStringLiteral("/packs/") + QString::fromLatin1(pack));   // the shipped packs, copied beside the test
        REQUIRE(in.open(QIODevice::ReadOnly));
        catalog.addPack(OrderedJson::parse(in.readAll().toStdString()));
    }
    QFile in(fixture("synthetic/choices-5e-fighter-L1.json").toLocalFile());
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto parsed = CharacterDocument::parse(in.readAll().toStdString());
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["features"].push_back(OrderedJson{{"id", "giant_remains"},
                                                   {"name", "Giant remains"},
                                                   {"isActive", true},
                                                   {"effects", OrderedJson::array()},
                                                   {"actions", OrderedJson::array()},
                                                   {"choices", OrderedJson::array()},
                                                   {"passive", true}});
    REQUIRE(addItem(doc, apptest::ids(), "longsword", &catalog).changed);
    REQUIRE(equipItem(doc, apptest::ids(), "longsword", "", &catalog).changed);
    const QString path = dir.path() + "/armed-giant.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();
    return QUrl::fromLocalFile(path);
}

[[maybe_unused]] QString damageOf(const CharacterViewModel& vm, const QString& name) {
    for (const QVariant& a : vm.attacks()) {
        if (a.toMap().value("name").toString() == name) return a.toMap().value("damage").toString();
    }
    return {};
}

}   // namespace

TEST_CASE("a creature that is not Large is unchanged by the rule", "[ui][effectiverules][dice]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.bag()->addItem(QStringLiteral("longsword"));
    QVariantMap rules;
    rules.insert("largeCreatureWeaponDice", true);
    vm.rules()->selectRuleProfile(saveProfile(vm, "Giants", rules));
    CHECK(vm.rules()->largeDiceNote().isEmpty());   // a human is not Large, so the table's rule has nothing to say about this character
}

// ── point buy asked of core, not worked out by the Builder (MIG-005) ──────────────────────────────────────────────────────────

namespace {

QVariantMap scoreMap(int str, int dex, int con, int in, int wis, int cha) {
    QVariantMap s;
    s.insert("str", str);
    s.insert("dex", dex);
    s.insert("con", con);
    s.insert("int", in);
    s.insert("wis", wis);
    s.insert("cha", cha);
    return s;
}

}   // namespace

TEST_CASE("a point buy starts at the lowest score the table sells", "[ui][pointbuy][authoritative]") {
    CharacterViewModel vm;
    const QString dnd = QStringLiteral("dnd5e-2014");
    const QVariantMap book = vm.creation()->pointBuyStart(QString(), dnd);
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) CHECK(book.value(QString::fromLatin1(a)).toInt() == 8);

    QVariantMap rules;
    rules.insert("pointBuyMin", 10);
    const QString narrower = saveProfile(vm, "Higher floor", rules);
    CHECK(vm.creation()->pointBuyStart(narrower, dnd).value("str").toInt() == 10);
}

TEST_CASE("the points a spread costs, and whether the table allows it, are told by core", "[ui][pointbuy][authoritative]") {
    CharacterViewModel vm;
    const QString dnd = QStringLiteral("dnd5e-2014");

    const QVariantMap book = vm.creation()->pointBuyStatus(scoreMap(15, 14, 13, 12, 10, 8), QString(), dnd);   // 9+7+5+4+2+0
    CHECK(book.value("valid").toBool());
    CHECK(book.value("spent").toInt() == 27);
    CHECK(book.value("remaining").toInt() == 0);

    const QVariantMap over = vm.creation()->pointBuyStatus(scoreMap(15, 15, 14, 12, 11, 8), QString(), dnd);   // 32 on a 27-point table
    CHECK_FALSE(over.value("valid").toBool());
    CHECK(over.value("spent").toInt() == 32);
    CHECK(over.value("remaining").toInt() == -5);
    CHECK_FALSE(over.value("reason").toString().isEmpty());

    QVariantMap rules;
    rules.insert("pointBuyPoints", 32);
    const QString heroic = saveProfile(vm, "Heroic", rules);
    const QVariantMap allowed = vm.creation()->pointBuyStatus(scoreMap(15, 15, 14, 12, 11, 8), heroic, dnd);
    CHECK(allowed.value("valid").toBool());
    CHECK(allowed.value("remaining").toInt() == 0);

    CHECK_FALSE(vm.creation()->pointBuyStatus(scoreMap(16, 8, 8, 8, 8, 8), QString(), dnd).value("valid").toBool());   // a score the table does not sell
}

TEST_CASE("one step of a point buy is taken, or refused, by core", "[ui][pointbuy][authoritative]") {
    CharacterViewModel vm;
    const QString dnd = QStringLiteral("dnd5e-2014");
    const QVariantMap floor = scoreMap(8, 8, 8, 8, 8, 8);

    CHECK(vm.creation()->pointBuyStep(floor, QStringLiteral("str"), 1, QString(), dnd).value("str").toInt() == 9);
    CHECK(vm.creation()->pointBuyStep(floor, QStringLiteral("str"), -1, QString(), dnd).value("str").toInt() == 8);   // below the table
    CHECK(vm.creation()->pointBuyStep(scoreMap(15, 8, 8, 8, 8, 8), QStringLiteral("str"), 1, QString(), dnd).value("str").toInt() == 15);   // above it
    CHECK(vm.creation()->pointBuyStep(scoreMap(15, 15, 15, 8, 8, 8), QStringLiteral("int"), 1, QString(), dnd).value("int").toInt() == 8);   // no points left
    CHECK(vm.creation()->pointBuyStep(scoreMap(15, 15, 15, 8, 8, 8), QStringLiteral("int"), 1, QString(), dnd).value("str").toInt() ==
          15);   // the rest untouched
}

TEST_CASE("the Builder is told the ability modifier and the starting hit points by core", "[ui][authoritative][hitpoints]") {
    CharacterViewModel vm;
    CHECK(vm.creation()->abilityModifierOf(10) == 0);
    CHECK(vm.creation()->abilityModifierOf(15) == 2);
    CHECK(vm.creation()->abilityModifierOf(8) == -1);
    CHECK(vm.creation()->abilityModifierOf(7) == -2);
    CHECK(vm.creation()->abilityModifierOf(20) == 5);

    const QString dnd = QStringLiteral("dnd5e-2014");
    // a d10 character of level 3 with Constitution 14 (+2): 12, then 6 + 2 twice, on the book's average
    CHECK(vm.creation()->hitPointEstimate(10, 3, 14, QString(), dnd) == 28);

    // a table that takes the full die at every level
    const QString id = saveProfile(vm, "Full dice", QVariantMap(), QStringLiteral("max"));
    CHECK(vm.creation()->hitPointEstimate(10, 3, 14, id, dnd) == 36);
    // a table that rolls: an estimate cannot roll, so it takes the average
    const QString rolls = saveProfile(vm, "Rolled", QVariantMap(), QStringLiteral("rolled"));
    CHECK(vm.creation()->hitPointEstimate(10, 3, 14, rolls, dnd) == 28);
}

// ── MIG-022 (ADR-001): a missing or unusable profile is said, and every edit of a profile is on record ──────────────────────────

namespace {

// the fixture fighter, made to name a rule profile
QUrl fighterNaming(const std::string& profileId, const std::string& rulesetId, QTemporaryDir& dir) {
    QFile in(QString::fromStdString(std::string(GRIMOIRE_FIXTURES_DIR) + "/synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto parsed = CharacterDocument::parse(in.readAll().toStdString());
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["customRuleProfileId"] = profileId;
    if (!rulesetId.empty()) doc.entity()["rulesetId"] = rulesetId;
    const QString path = dir.path() + "/naming.json";   // the id may hold characters a file name cannot
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    return QUrl::fromLocalFile(path);
}

QVariantMap profileDraft(const QString& name, const QString& hpMode, int points = 27) {
    QVariantMap customRules;
    customRules.insert("pointBuyPoints", points);
    QVariantMap draft;
    draft.insert("name", name);
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", hpMode);
    draft.insert("customRules", customRules);
    return draft;
}

QVariantMap profileRow(CharacterViewModel& vm, const QString& id) {
    for (const auto& p : vm.rules()->ruleProfiles()) {
        if (p.toMap().value("id").toString() == id) return p.toMap();
    }
    return {};
}

}   // namespace

TEST_CASE("a character whose house rules are no longer saved is told so", "[ui][ruleprofiles][mig022]") {
    QTemporaryDir dir;
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    CHECK(vm.rules()->ruleProfileWarning().isEmpty());   // no profile, nothing to say

    CharacterViewModel missing;
    missing.openFile(fighterNaming("deleted-profile", "", dir));
    REQUIRE(missing.loaded());
    CHECK(missing.rules()->ruleProfileWarning().contains(QStringLiteral("no longer saved")));
    CHECK(missing.rules()->activeRuleProfileName().isEmpty());   // and it is not pretended to be in use

    // choosing rules again clears it
    missing.rules()->selectRuleProfile(QString());
    CHECK(missing.rules()->ruleProfileWarning().isEmpty());
}

TEST_CASE("house rules for another game are named in the warning", "[ui][ruleprofiles][mig022]") {
    QTemporaryDir dir;
    CharacterViewModel vm;
    QVariantMap draft = profileDraft("Pathfinder table", "max");
    draft.insert("baseRulesetId", "pf2e");
    const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());

    vm.openFile(fighterNaming(saved.value("id").toString().toStdString(), "", dir));
    REQUIRE(vm.loaded());
    CHECK(vm.rules()->ruleProfileWarning().contains(QStringLiteral("Pathfinder table")));
    CHECK(vm.rules()->ruleProfileWarning().contains(QStringLiteral("different game")));
}

TEST_CASE("each edit of a rule profile is on its record, newest first", "[ui][ruleprofiles][mig022]") {
    CharacterViewModel vm;
    const QVariantMap first = vm.rules()->saveRuleProfile(QString(), profileDraft("Heroic", "fixed"));
    REQUIRE(first.value("ok").toBool());
    const QString id = first.value("id").toString();

    CHECK(profileRow(vm, id).value("changes").toList().size() == 1);
    CHECK(profileRow(vm, id).value("changes").toList().front().toMap().value("summary").toString() == QStringLiteral("Created"));

    REQUIRE(vm.rules()->saveRuleProfile(id, profileDraft("Heroic", "max", 32)).value("ok").toBool());
    QVariantList history = profileRow(vm, id).value("changes").toList();
    REQUIRE(history.size() == 2);
    CHECK(history.front().toMap().value("summary").toString() == QStringLiteral("Changed 2 settings"));   // newest first
    CHECK(history.front().toMap().value("by").toString() == QStringLiteral("this device"));
    CHECK(history.back().toMap().value("summary").toString() == QStringLiteral("Created"));

    // saving it again without changing anything adds nothing
    REQUIRE(vm.rules()->saveRuleProfile(id, profileDraft("Heroic", "max", 32)).value("ok").toBool());
    CHECK(profileRow(vm, id).value("changes").toList().size() == 2);
}

TEST_CASE("the table's reminder rules reach the sheet", "[ui][ruleprofiles][mig023]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    CHECK(vm.rules()->tableReminders().isEmpty());

    QVariantMap rules;
    rules.insert("reminderPotionsBonusAction", true);
    rules.insert("critMaxPlusRoll", true);
    saveProfile(vm, "Our reminders", rules);
    vm.rules()->selectRuleProfile(vm.rules()->ruleProfiles().last().toMap().value("id").toString());
    CHECK(vm.rules()->tableReminders() ==
          QStringList({QStringLiteral("Critical hits: max damage plus a roll"), QStringLiteral("potions cost a bonus action")}));

    vm.rules()->selectRuleProfile(QString());
    CHECK(vm.rules()->tableReminders().isEmpty());
}

TEST_CASE("the character's history says what each step changed", "[ui][timeline][mig017]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    vm.play()->damageForm(3, QString(), false);
    const QVariantList history = vm.timeline();
    REQUIRE_FALSE(history.isEmpty());
    const QVariantMap newest = history.first().toMap();
    CHECK(newest.value("label").toString() == QStringLiteral("Damage"));
    CHECK(newest.value("summary").toString().contains(QStringLiteral("changed")));
    CHECK(newest.value("summary").toString().contains(QStringLiteral("hp")));
}

// ── MIG-024: a character that came with a problem can still be played ─────────────────────────────────────────────────────────

TEST_CASE("a character that already breaks a rule can still be played, as long as a step adds no new problem", "[ui][validation][mig024]") {
    QTemporaryDir dir;
    QFile in(QString::fromStdString(std::string(GRIMOIRE_FIXTURES_DIR) + "/synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto parsed = CharacterDocument::parse(in.readAll().toStdString());
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    const int maximum = doc.entity()["resources"]["hp"].value("maximum", 10);
    doc.entity()["resources"]["hp"]["current"] = maximum + 8;   // more than the maximum: it came that way
    QFile out(dir.path() + "/over.json");
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();

    CharacterViewModel vm;
    vm.openFile(QUrl::fromLocalFile(out.fileName()));
    REQUIRE(vm.loaded());
    vm.play()->damageForm(3, QString(), false);
    CHECK(vm.hp() == maximum + 5);   // the damage went through; the old problem is not new
    CHECK(vm.canUndo());
}

TEST_CASE("a skill offered for picking names the ability it is based on", "[ui][ruleset][skills]") {
    RulesetService& rulesets = RulesetService::instance();
    CHECK(rulesets.skillLabel(QStringLiteral("stealth")) == QStringLiteral("Stealth (DEX)"));
    CHECK(rulesets.skillLabel(QStringLiteral("sleight_of_hand")) == QStringLiteral("Sleight of Hand (DEX)"));
    CHECK(rulesets.skillLabel(QStringLiteral("unheard_of")) == QStringLiteral("Unheard of"));   // nobody described it: its own words, no ability
    CHECK(rulesets.skills().size() >= 18);
}

TEST_CASE("the application's rulesets are read from their declarations", "[ui][ruleset][mig019]") {
    RulesetService& rulesets = RulesetService::instance();
    QStringList playable;
    for (const QVariant& r : rulesets.playable()) playable << r.toMap().value("id").toString();
    CHECK(playable == QStringList({QStringLiteral("dnd5e-2014"), QStringLiteral("dnd5e-2024")}));
    CHECK(rulesets.defaultId() == QStringLiteral("dnd5e-2014"));
    CHECK(rulesets.term(QStringLiteral("dnd5e-2024"), QStringLiteral("origin")) == QStringLiteral("Species"));
    CHECK(rulesets.term(QStringLiteral("dnd5e-2014"), QStringLiteral("origins")) == QStringLiteral("races"));
    CHECK(rulesets.term(QStringLiteral("nothing"), QStringLiteral("origin"), QStringLiteral("Origin")) == QStringLiteral("Origin"));
    CHECK(rulesets.all().size() == 9);
    CHECK(rulesets.games().size() == 3);
    CHECK(rulesets.labelOf(QStringLiteral("pf2e")) == QStringLiteral("Pathfinder 2e"));
    CHECK(rulesets.labelOf(QStringLiteral("unknown-tag")) == QStringLiteral("unknown-tag"));
    // a character can be made only in a ruleset that is playable and has content
    for (const QVariant& r : CharacterViewModel().creation()->creationRulesets()) CHECK(playable.contains(r.toMap().value("id").toString()));
}

// ── MIG-018 (ADR-005): a character keeps the revisions it was resolved with ───────────────────────────────────────────────────

TEST_CASE("a character that is kept is pinned, and a character from before pinning is not", "[ui][pinning][mig018]") {
    CharacterViewModel vm;
    makeCharacter(vm, "Pinned at creation");
    REQUIRE(vm.loaded());
    CHECK(vm.versions()->versionsPinned());
    CHECK(vm.versions()->versionNotice().isEmpty());

    CharacterViewModel old;
    old.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(old.loaded());
    CHECK_FALSE(old.versions()->versionsPinned());   // opening a character never pins it
    CHECK(old.versions()->versionNotice().isEmpty());
}

TEST_CASE("a character resolved with other versions says so, and pinning again is the person's choice and can be undone", "[ui][pinning][mig018]") {
    QTemporaryDir dir;
    QFile in(QString::fromStdString(std::string(GRIMOIRE_FIXTURES_DIR) + "/synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto parsed = CharacterDocument::parse(in.readAll().toStdString());
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["pins"] = OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"},
        "content": {"pack:grimoire.srd.5.1": "0.0.1"}, "operations": {"dnd5e.apply_damage": 1}, "lockedAt": 1})");
    QFile out(dir.path() + "/old-pins.json");
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();

    CharacterViewModel vm;
    vm.openFile(QUrl::fromLocalFile(out.fileName()));
    REQUIRE(vm.loaded());
    CHECK(vm.versions()->versionsPinned());
    CHECK(vm.versions()->versionNotice().contains(QStringLiteral("grimoire.srd.5.1")));
    CHECK(vm.versions()->versionNotice().contains(QStringLiteral("0.0.1")));

    const int hpBefore = vm.hp();
    vm.versions()->pinToInstalled();   // the explicit decision
    CHECK(vm.versions()->versionNotice().isEmpty());
    CHECK(vm.hp() == hpBefore);   // pinning changes no gameplay
    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(vm.versions()->versionNotice().contains(QStringLiteral("grimoire.srd.5.1")));   // the old pin is back
}

TEST_CASE("a character made in the Builder is pinned when it is committed, not before", "[ui][pinning][mig018]") {
    CharacterViewModel vm;
    QVariantMap v = spec();
    v.insert("name", "Drafted and pinned");
    REQUIRE(vm.creation()->beginDraft(v).isEmpty());
    CHECK_FALSE(vm.versions()->versionsPinned());   // a draft is kept nowhere
    REQUIRE(vm.creation()->commitDraft().isEmpty());
    CHECK(vm.versions()->versionsPinned());
    CHECK(vm.versions()->versionNotice().isEmpty());
}

// ── MIG-018 steps 3 and 4: the open character is resolved with the revisions it was pinned to, and automatic steps check its operations ───

namespace {

OrderedJson homebrewBlade(const char* name) { return OrderedJson{{"id", "hb_pin_blade"}, {"name", name}, {"rulesetId", "dnd5e-2014"}, {"category", "weapon"}}; }

// puts the homebrew item in the shared catalog for a test and takes it out again, whatever the test does
struct BladeInstalled {
    explicit BladeInstalled(const char* name) {
        ContentService::instance().catalog().setHomebrew("item", homebrewBlade(name));
        ContentService::instance().announce();
    }
    ~BladeInstalled() {
        ContentService::instance().catalog().removeHomebrew("item", "hb_pin_blade");
        ContentService::instance().announce();
    }
    void edit(const char* name) {
        ContentService::instance().catalog().setHomebrew("item", homebrewBlade(name));
        ContentService::instance().announce();
    }
    void remove() {
        ContentService::instance().catalog().removeHomebrew("item", "hb_pin_blade");
        ContentService::instance().announce();
    }
};

QString nameOfCarried(const CharacterViewModel& vm, const QString& itemId) {
    for (const QVariant& row : vm.bag()->inventory()) {
        if (row.toMap().value("itemId").toString() == itemId) return row.toMap().value("name").toString();
    }
    return QString();
}

QUrl writeCharacter(const QTemporaryDir& dir, const CharacterDocument& doc, const char* file) {
    QFile out(dir.path() + "/" + QString::fromLatin1(file));
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.serialize()));
    out.close();
    return QUrl::fromLocalFile(out.fileName());
}

CharacterDocument fixtureCharacter() {
    QFile in(QString::fromStdString(std::string(GRIMOIRE_FIXTURES_DIR) + "/synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto parsed = CharacterDocument::parse(in.readAll().toStdString());
    REQUIRE(parsed.ok());
    return *parsed.document;
}

}   // namespace

TEST_CASE("editing a homebrew item does not change a pinned character, and pinning again is the person's decision", "[ui][pinning][mig018]") {
    BladeInstalled blade("Pin Blade");
    CharacterViewModel vm;
    makeCharacter(vm, "Pinned with a blade");
    vm.bag()->addItem(QStringLiteral("hb_pin_blade"));   // taken on after pinning: named in the lock as part of that step
    REQUIRE(nameOfCarried(vm, QStringLiteral("hb_pin_blade")) == QStringLiteral("Pin Blade"));
    CHECK(vm.versions()->versionNotice().isEmpty());

    blade.edit("Pin Blade, sharpened");   // the person edits it in the library
    CHECK(nameOfCarried(vm, QStringLiteral("hb_pin_blade")) == QStringLiteral("Pin Blade"));   // the character still has what it was pinned to
    CHECK(vm.versions()->versionNotice().contains(QStringLiteral("item:hb_pin_blade")));   // and is told it differs

    vm.versions()->pinToInstalled();
    CHECK(nameOfCarried(vm, QStringLiteral("hb_pin_blade")) == QStringLiteral("Pin Blade, sharpened"));
    CHECK(vm.versions()->versionNotice().isEmpty());
    REQUIRE(vm.canUndo());
    vm.undo();   // the pin is undone, and the earlier revision, kept, is the one used again
    CHECK(nameOfCarried(vm, QStringLiteral("hb_pin_blade")) == QStringLiteral("Pin Blade"));
}

TEST_CASE("deleting a homebrew item a pinned character carries leaves it whole", "[ui][pinning][mig018]") {
    BladeInstalled blade("Pin Blade");
    CharacterViewModel vm;
    makeCharacter(vm, "Pinned, then the item is deleted");
    vm.bag()->addItem(QStringLiteral("hb_pin_blade"));
    blade.remove();
    CHECK(nameOfCarried(vm, QStringLiteral("hb_pin_blade")) == QStringLiteral("Pin Blade"));
    CHECK(vm.versions()->missingContent().isEmpty());   // it resolves: the kept revision stands in for it
}

TEST_CASE("a pinned revision that is not kept is said so and the installed version is used", "[ui][pinning][mig018]") {
    BladeInstalled blade("Pin Blade");
    QTemporaryDir dir;
    CharacterDocument doc = fixtureCharacter();
    doc.entity()["inventory"]["carried"].push_back(
        OrderedJson{{"id", "i1"}, {"itemId", "hb_pin_blade"}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    doc.entity()["pins"] = OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {}, "operations": {},
        "definitions": {"item:hb_pin_blade": "sha256:0000000000000000000000000000000000000000000000000000000000000000"}, "lockedAt": 1})");

    CharacterViewModel vm;
    vm.openFile(writeCharacter(dir, doc, "lost.json"));
    REQUIRE(vm.loaded());
    CHECK(vm.versions()->versionNotice().contains(QStringLiteral("item:hb_pin_blade")));
    CHECK(vm.versions()->versionNotice().contains(QStringLiteral("not kept")));
    CHECK(nameOfCarried(vm, QStringLiteral("hb_pin_blade")) == QStringLiteral("Pin Blade"));   // as installed, said plainly
}

// pinned to revision 99 of apply_damage: one a newer build made. An older revision cannot be the case any more: it is moved up to the current
// one as the character is opened (decision 1 of 2026-11-25); a newer one is never moved down.
TEST_CASE("an automatic step the pinned versions cannot run is refused with a reason, and the sheet and lock are left as they were", "[ui][gate][mig018]") {
    QTemporaryDir dir;
    CharacterDocument doc = fixtureCharacter();
    doc.entity()["pins"] = OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {},
        "operations": {"dnd5e.apply_damage": 99, "dnd5e.short_rest": 1}, "lockedAt": 1})");

    CharacterViewModel vm;
    vm.openFile(writeCharacter(dir, doc, "unavailable.json"));
    REQUIRE(vm.loaded());
    const int hp = vm.hp();
    const bool couldUndo = vm.canUndo();
    vm.play()->damage(3, QString());
    CHECK(vm.hp() == hp);   // refused: nothing was applied
    CHECK(vm.canUndo() == couldUndo);   // and no step was recorded
    CHECK(vm.message().contains(QStringLiteral("dnd5e.apply_damage")));
    CHECK(vm.message().contains(QStringLiteral("by hand")));
    CHECK(vm.message().contains(QStringLiteral("pinned versions were left as they are")));

    // the character can still be viewed, and played by hand, and the lock was not rewritten by any of it
    CHECK(vm.loaded());
    CHECK(vm.versions()->versionsPinned());
}

TEST_CASE("a step at an operation revision the version can run is not refused", "[ui][gate][mig018]") {
    QTemporaryDir dir;
    CharacterDocument doc = fixtureCharacter();
    doc.entity()["pins"] = OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {},
        "operations": {"dnd5e.apply_damage": 1}, "lockedAt": 1})");
    CharacterViewModel vm;
    vm.openFile(writeCharacter(dir, doc, "compatible.json"));
    REQUIRE(vm.loaded());
    const int hp = vm.hp();
    vm.play()->damage(1, QString());
    CHECK(vm.hp() == hp - 1);
}

TEST_CASE("a character that was never pinned runs every automatic step", "[ui][gate][mig018]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    REQUIRE_FALSE(vm.versions()->versionsPinned());
    const int hp = vm.hp();
    vm.play()->damage(1, QString());
    CHECK(vm.hp() == hp - 1);
}

TEST_CASE("the content service resolves a character with its pinned revisions, and with the installed catalog when nothing differs", "[ui][pinning][mig018]") {
    ContentService& service = ContentService::instance();
    MemoryRevisionStore store;
    BladeInstalled blade("Pin Blade");

    CharacterDocument doc = fixtureCharacter();
    const auto unpinned = service.resolveFor(doc.entity(), store);
    CHECK(unpinned.catalog.get() == &service.catalog());   // not pinned: the installed catalog itself, nothing copied
    CHECK_FALSE(unpinned.pinned);

    doc.entity()["inventory"]["carried"].push_back(
        OrderedJson{{"id", "i1"}, {"itemId", "hb_pin_blade"}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    attachLock(doc, currentLockFor(doc.entity(), service.catalog(), RulesetService::instance().catalog(), dnd5eOperations(), 1, &store));
    const auto same = service.resolveFor(doc.entity(), store);
    CHECK(same.pinned);
    CHECK(same.catalog.get() == &service.catalog());   // nothing differs: still no copy
    CHECK(same.exact);

    blade.edit("Pin Blade, sharpened");
    const auto drifted = service.resolveFor(doc.entity(), store);
    CHECK(drifted.catalog.get() != &service.catalog());   // a private copy with the pinned revision over it
    CHECK((*drifted.catalog->find("hb_pin_blade"))["name"] == "Pin Blade");
    CHECK((*service.catalog().find("hb_pin_blade"))["name"] == "Pin Blade, sharpened");   // the installed catalog is not touched
    CHECK(service.resolveFor(doc.entity(), store).catalog.get() == drifted.catalog.get());   // kept while nothing changes

    const MemoryRevisionStore lost;
    const auto unresolved = service.resolveFor(doc.entity(), lost);
    CHECK_FALSE(unresolved.exact);
    CHECK(unresolved.issues.size() == 1);
}

// ── MIG-018 step 4, content half: a step that reads pinned content which cannot be had exactly is refused, and only that step ─────────

namespace {

const char* kGoneRevision = "sha256:0000000000000000000000000000000000000000000000000000000000000000";

// a fighter wearing a homebrew blade whose pinned revision is not kept anywhere
CharacterDocument fighterWithLostBlade() {
    CharacterDocument doc = fixtureCharacter();
    doc.entity()["inventory"]["equipped"].push_back(
        OrderedJson{{"id", "i1"}, {"itemId", "hb_pin_blade"}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    OrderedJson pins = OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {}, "operations": {}, "lockedAt": 1})");
    pins["definitions"] = OrderedJson{{"item:hb_pin_blade", kGoneRevision}};
    doc.entity()["pins"] = pins;
    return doc;
}

}   // namespace

TEST_CASE("a missing weapon revision refuses the damage step that reads it, naming the step, the definition, the revision and why, and changes nothing",
          "[ui][content-gate][mig018]") {
    BladeInstalled blade("Pin Blade");   // installed, but not what the character was pinned to
    QTemporaryDir dir;
    CharacterViewModel vm;
    vm.openFile(writeCharacter(dir, fighterWithLostBlade(), "lost-blade.json"));
    REQUIRE(vm.loaded());
    const int hp = vm.hp();
    const bool couldUndo = vm.canUndo();
    const QString notice = vm.versions()->versionNotice();

    vm.play()->damage(3, QString());
    CHECK(vm.hp() == hp);   // refused: nothing was applied
    CHECK(vm.canUndo() == couldUndo);   // no step recorded
    CHECK(vm.message().contains(QStringLiteral("dnd5e.apply_damage")));
    CHECK(vm.message().contains(QStringLiteral("item:hb_pin_blade")));
    CHECK(vm.message().contains(QStringLiteral("sha256:000000000000")));   // the expected revision
    CHECK(vm.message().contains(QStringLiteral("not kept")));
    CHECK(vm.message().contains(QStringLiteral("installed version")));
    CHECK(vm.versions()->versionNotice() == notice);   // and the lock was not touched by trying
}

TEST_CASE("a missing weapon revision does not stop an unrelated rest, healing, or notes by hand", "[ui][content-gate][mig018]") {
    BladeInstalled blade("Pin Blade");
    QTemporaryDir dir;
    CharacterViewModel vm;
    vm.openFile(writeCharacter(dir, fighterWithLostBlade(), "lost-blade2.json"));
    REQUIRE(vm.loaded());
    vm.play()->addTempHp(4);
    CHECK(vm.tempHp() == 4);   // temporary hit points read no content
    vm.play()->longRest(QVariantList());
    CHECK_FALSE(vm.message().contains(QStringLiteral("cannot run")));   // a long rest reads the character's class and species, not its sword
    CHECK(vm.loaded());
}

TEST_CASE("the installed version of unavailable content is shown, and marked as not the pinned one", "[ui][content-gate][mig018]") {
    BladeInstalled blade("Pin Blade");
    QTemporaryDir dir;
    CharacterViewModel vm;
    vm.openFile(writeCharacter(dir, fighterWithLostBlade(), "lost-blade3.json"));
    REQUIRE(vm.loaded());
    REQUIRE(vm.versions()->unavailableContent().size() == 1);
    const QVariantMap row = vm.versions()->unavailableContent().first().toMap();
    CHECK(row.value("key").toString() == QStringLiteral("item:hb_pin_blade"));
    CHECK(row.value("revision").toString() == QString::fromLatin1(kGoneRevision));
    CHECK(row.value("installedShown").toBool());   // there is an installed version, shown for inspection
    CHECK(vm.versions()->unavailableContentText().contains(QStringLiteral("not the pinned one")));
    bool marked = false;
    for (const QVariant& r : vm.bag()->inventory()) marked = marked || r.toMap().value("pinnedUnavailable").toBool();
    CHECK(marked);
    CHECK(nameOfCarried(vm, QStringLiteral("hb_pin_blade")) == QStringLiteral("Pin Blade"));   // shown, for looking at
}

TEST_CASE("pinned revisions that are kept run every step even when newer versions are installed", "[ui][content-gate][mig018]") {
    BladeInstalled blade("Pin Blade");
    CharacterViewModel vm;
    makeCharacter(vm, "Pinned and armed");
    vm.bag()->addItem(QStringLiteral("hb_pin_blade"));
    vm.bag()->equip(QStringLiteral("hb_pin_blade"), QString());
    blade.edit("Pin Blade, sharpened");   // newer, installed
    const int hp = vm.hp();
    vm.play()->damage(2, QString());
    CHECK(vm.hp() == hp - 2);   // runs, against the pinned revision
    CHECK(vm.versions()->unavailableContent().isEmpty());
    vm.play()->shortRest();
    CHECK_FALSE(vm.message().contains(QStringLiteral("cannot run")));
}

TEST_CASE("a character from before definitions were named is not held back by content, and says only what it said", "[ui][content-gate][mig018]") {
    BladeInstalled blade("Pin Blade");
    QTemporaryDir dir;
    CharacterDocument doc = fighterWithLostBlade();
    doc.entity()["pins"] = OrderedJson::parse(R"({"ruleset": {"id": "dnd5e-2014", "revision": "1"}, "content": {}, "operations": {}, "lockedAt": 1})");
    CharacterViewModel vm;
    vm.openFile(writeCharacter(dir, doc, "legacy.json"));
    REQUIRE(vm.loaded());
    const int hp = vm.hp();
    vm.play()->damage(1, QString());
    CHECK(vm.hp() == hp - 1);
}

TEST_CASE("a party member whose pinned content is gone does not join an encounter on the installed version", "[ui][content-gate][mig018]") {
    // the combatant is worked out automatically from the character, so it is held to the same rule as any other automatic step
    BladeInstalled blade("Pin Blade");
    MemoryRevisionStore empty;
    const CharacterDocument doc = fighterWithLostBlade();
    const OperationCheck check = ContentService::instance().checkOperationsFor(doc.entity(), {"dnd5e.derived_stats"}, empty);
    CHECK_FALSE(check.allowed);
    CHECK(check.message.find("item:hb_pin_blade") != std::string::npos);
}

// ── a prepared caster prepares from its class list (CRE-05) ──────────────────────────────────────────────────────────────────

TEST_CASE("a cleric prepares spells from its list, up to its allowance, and can undo it", "[ui][spells][cre-05]") {
    CharacterViewModel vm;
    QVariantMap cleric = spec();
    cleric.insert("classId", "cleric");
    cleric.insert("level", 3);
    REQUIRE(vm.creation()->createNew(cleric).isEmpty());

    const QVariantMap before = vm.spells()->preparedSummary();
    CHECK(before.value("applies").toBool());
    CHECK(before.value("limit").toInt() > 0);
    CHECK(before.value("prepared").toInt() == 0);
    CHECK_FALSE(before.value("line").toString().isEmpty());

    const QVariantList classes = vm.spells()->preparedClasses();
    REQUIRE(classes.size() == 1);
    CHECK(classes[0].toMap().value("classId").toString() == QStringLiteral("cleric"));
    CHECK(classes[0].toMap().value("fromList").toBool());

    const QVariantList rows = vm.spells()->preparableSpells(QStringLiteral("cleric"));
    REQUIRE(rows.size() > 2);
    CHECK_FALSE(rows[0].toMap().value("label").toString().isEmpty());

    CHECK(vm.spells()->prepareClassSpells(QStringLiteral("cleric"), QStringList{QStringLiteral("bless"), QStringLiteral("cure_wounds")}).isEmpty());
    CHECK(vm.spells()->preparedSummary().value("prepared").toInt() == 2);
    CHECK(vm.canUndo());
    vm.undo();
    CHECK(vm.spells()->preparedSummary().value("prepared").toInt() == 0);

    // more than the allowance is refused in words and changes nothing
    QStringList tooMany;
    for (const QVariant& r : rows) tooMany << r.toMap().value("id").toString();
    const QString why = vm.spells()->prepareClassSpells(QStringLiteral("cleric"), tooMany);
    CHECK_FALSE(why.isEmpty());
    CHECK(vm.spells()->preparedSummary().value("prepared").toInt() == 0);
    // told to go ahead anyway, they are all prepared (2026-11-15)
    CHECK(vm.spells()->prepareClassSpells(QStringLiteral("cleric"), tooMany, true).isEmpty());
    CHECK(vm.spells()->preparedSummary().value("prepared").toInt() == tooMany.size());
}

TEST_CASE("a character who knows its spells has no prepared summary", "[ui][spells][cre-05]") {
    CharacterViewModel vm;
    QVariantMap bard = spec();
    bard.insert("classId", "bard");
    REQUIRE(vm.creation()->createNew(bard).isEmpty());
    CHECK_FALSE(vm.spells()->preparedSummary().value("applies").toBool());
    CHECK(vm.spells()->preparedClasses().isEmpty());
}

// ── a table without multiclassing (CRE-01) ────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a profile that does not allow multiclassing is told to the Builder and the sheet offers no other class", "[ui][multiclass][cre-01]") {
    CharacterViewModel vm;
    auto saved = [&](const char* name, bool allow) {
        QVariantMap draft;
        draft.insert("name", QString::fromLatin1(name));
        draft.insert("baseRulesetId", "dnd5e-2014");
        draft.insert("hpMode", "fixed");
        draft.insert("allowMulticlass", allow);
        const QVariantMap result = vm.rules()->saveRuleProfile(QString(), draft);
        REQUIRE(result.value("ok").toBool());
        return result.value("id").toString();
    };
    const QString closed = saved("MC Closed table", false);
    const QString open = saved("MC Open table", true);
    for (const QVariant& row : vm.rules()->ruleProfiles()) {
        if (row.toMap().value("id").toString() == closed) CHECK_FALSE(row.toMap().value("allowMulticlass").toBool());
        if (row.toMap().value("id").toString() == open) CHECK(row.toMap().value("allowMulticlass").toBool());
    }
    CHECK_FALSE(vm.creation()->creationRules(closed, "dnd5e-2014").value("allowMulticlass").toBool());
    CHECK(vm.creation()->creationRules(open, "dnd5e-2014").value("allowMulticlass").toBool());
    CHECK(vm.creation()->creationRules(QString(), "dnd5e-2014").value("allowMulticlass").toBool());   // as written

    // a character made under the closed table is offered no new class to level in
    QVariantMap values = spec();
    values.insert("ruleProfileId", closed);
    REQUIRE(vm.creation()->createNew(values).isEmpty());
    CHECK(vm.progression()->addableClasses().isEmpty());
    // and one under the open table is
    QVariantMap openValues = spec();
    openValues.insert("ruleProfileId", open);
    REQUIRE(vm.creation()->createNew(openValues).isEmpty());
    CHECK_FALSE(vm.progression()->addableClasses().isEmpty());
}

// ── the abilities a second class asks for (CRE-01) ──────────────────────────────────────────────────────────────────────────

TEST_CASE("the sheet says what a new class asks for, a table can turn it off, and the Builder can be told what a made character lacks",
          "[ui][multiclass][prerequisites][cre-01]") {
    auto needsOf = [](CharacterViewModel& vm, const QString& classId) {
        for (const QVariant& row : vm.progression()->addableClasses())
            if (row.toMap().value("classId").toString() == classId) return row.toMap().value("needs").toString();
        return QStringLiteral("(not offered)");
    };
    QVariantMap plain = spec();
    QVariantMap flat;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) flat.insert(QString::fromLatin1(a), 9);   // 10 with the human's one
    plain.insert("stats", flat);

    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(plain).isEmpty());
    const QString wizard = needsOf(vm, QStringLiteral("wizard"));
    CHECK(wizard.contains(QStringLiteral("Intelligence 13")));
    CHECK(wizard.contains(QStringLiteral("Fighter needs")));   // the class it would leave counts as well

    // a table that does not ask has nothing to tell
    QVariantMap draft;
    draft.insert("name", "MC Free table");
    draft.insert("baseRulesetId", "dnd5e-2014");
    draft.insert("hpMode", "fixed");
    draft.insert("multiclassPrerequisites", false);
    const QVariantMap saved = vm.rules()->saveRuleProfile(QString(), draft);
    REQUIRE(saved.value("ok").toBool());
    for (const QVariant& row : vm.rules()->ruleProfiles())
        if (row.toMap().value("id").toString() == saved.value("id").toString()) CHECK_FALSE(row.toMap().value("multiclassPrerequisites").toBool());
    QVariantMap free = plain;
    free.insert("ruleProfileId", saved.value("id").toString());
    REQUIRE(vm.creation()->createNew(free).isEmpty());
    CHECK(needsOf(vm, QStringLiteral("wizard")).isEmpty());

    // a character made with a second class it lacks the scores for is made; the Builder is told what is short
    QVariantMap two = plain;
    two.insert("level", 3);
    two.insert("extraClasses", QVariantList{QVariantMap{{"classId", "wizard"}, {"level", 2}}});
    REQUIRE(vm.creation()->createNew(two).isEmpty());
    bool wizardShort = false;
    for (const QVariant& row : vm.progression()->multiclassLacks())
        wizardShort = wizardShort || (row.toMap().value("classId").toString() == QStringLiteral("wizard") &&
                                      row.toMap().value("text").toString().contains(QStringLiteral("Intelligence 13")));
    CHECK(wizardShort);
}

TEST_CASE("a level in a class whose requirement is not met is refused, and can be overruled", "[ui][multiclass][prerequisites][cre-01]") {
    CharacterViewModel vm;
    QVariantMap plain = spec();
    QVariantMap flat;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) flat.insert(QString::fromLatin1(a), 9);
    plain.insert("stats", flat);
    REQUIRE(vm.creation()->createNew(plain).isEmpty());
    auto classes = [&] { return vm.progression()->levelTargets().size(); };
    REQUIRE(classes() == 1);

    vm.progression()->levelUp(QStringLiteral("wizard"), 0);
    CHECK(classes() == 1);   // refused
    CHECK(vm.message().contains(QStringLiteral("Intelligence 13")));

    vm.progression()->levelUpOverruling(QStringLiteral("wizard"), 0);
    CHECK(classes() == 2);   // taken anyway, as a level up always is (a level is not an Undo step)

    // overruling the requirement does not make a class that does not exist
    vm.progression()->levelUpOverruling(QStringLiteral("not-a-class"), 0);
    CHECK(classes() == 2);
}

// ── a homebrew class declares the abilities it needs (CRE-01) ───────────────────────────────────────────────────────────────

TEST_CASE("a class builder's abilities needed are saved, and come back when the class is edited", "[ui][homebrew][multiclass][prerequisites][cre-01]") {
    clearHomebrewLibrary();
    HomebrewViewModel vm;
    QVariantMap draft = vm.blankDraft(QStringLiteral("class"));
    CHECK(draft.value("multiclassNeeds").toList().isEmpty());   // nothing needed until the author says
    draft.insert("name", "Runewright");
    draft.insert("multiclassNeeds", QVariantList{QStringLiteral("int"), QStringLiteral("wis")});
    draft.insert("multiclassNeedsMinimum", 14);
    draft.insert("multiclassNeedsAny", true);
    const QVariantMap saved = vm.save(QStringLiteral("class"), draft, QString());
    REQUIRE(saved.value("ok").toBool());

    const auto record = homebrewLibrary().load("class", saved.value("id").toString().toStdString());
    REQUIRE(record.has_value());
    CHECK(record->json["multiclassPrerequisites"] == OrderedJson::parse(R"([[{"ability":"int","minimum":14}],[{"ability":"wis","minimum":14}]])"));

    const QVariantMap back = vm.draftFor(QStringLiteral("class"), saved.value("id").toString());
    CHECK(back.value("multiclassNeeds").toStringList() == QStringList({QStringLiteral("int"), QStringLiteral("wis")}));
    CHECK(back.value("multiclassNeedsMinimum").toInt() == 14);
    CHECK(back.value("multiclassNeedsAny").toBool());
    clearHomebrewLibrary();
}

// ── browsing a spell list (CRE-05) ──────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a spell is told in full, and a list is narrowed by the view model's calls", "[ui][spells][browse][cre-05]") {
    CharacterViewModel vm;
    QVariantMap cleric = spec();
    cleric.insert("classId", "cleric");
    REQUIRE(vm.creation()->createNew(cleric).isEmpty());

    const QVariantMap detail = vm.spells()->spellDetail(QStringLiteral("fireball"));
    CHECK(detail.value("found").toBool());
    CHECK(detail.value("levelText").toString() == QStringLiteral("3rd-level evocation"));
    CHECK(detail.value("components").toString() == QStringLiteral("V, S, M"));
    CHECK_FALSE(vm.spells()->spellDetail(QStringLiteral("not-a-spell")).value("found").toBool());

    const QStringList ids = {QStringLiteral("light"), QStringLiteral("bless"), QStringLiteral("fireball"), QStringLiteral("detect_magic")};
    const QVariantMap facets = vm.spells()->spellFacets(ids);
    CHECK(facets.value("levels").toList().size() == 4 - 1);   // cantrip, 1st, 3rd
    CHECK(facets.value("schools").toStringList() == QStringList({QStringLiteral("Divination"), QStringLiteral("Enchantment"), QStringLiteral("Evocation")}));

    QVariantMap filter;
    CHECK(vm.spells()->filterSpells(ids, filter) == ids);   // nothing asked: all of them
    filter.insert("concentration", 1);
    CHECK(vm.spells()->filterSpells(ids, filter) == QStringList({QStringLiteral("bless"), QStringLiteral("detect_magic")}));
    filter.insert("levels", QVariantList{3});
    CHECK(vm.spells()->filterSpells(ids, filter).isEmpty());
    filter.clear();
    // by casting time, and by class
    const QStringList more = {QStringLiteral("light"), QStringLiteral("healing_word"), QStringLiteral("shield"), QStringLiteral("identify")};
    filter.insert("castingTimes", QVariantList{QStringLiteral("Reaction")});
    CHECK(vm.spells()->filterSpells(more, filter) == QStringList({QStringLiteral("shield")}));
    filter.clear();
    filter.insert("classId", "cleric");
    CHECK(vm.spells()->filterSpells(more, filter) == QStringList({QStringLiteral("light"), QStringLiteral("healing_word")}));
    const QVariantMap moreFacets = vm.spells()->spellFacets(more);
    CHECK(moreFacets.value("castingTimes").toStringList() ==
          QStringList({QStringLiteral("Action"), QStringLiteral("Bonus action"), QStringLiteral("Reaction"), QStringLiteral("Longer")}));
    CHECK(moreFacets.value("classes").toList().size() >= 4);
    filter.clear();
    filter.insert("text", "FIRE");
    filter.insert("schools", QVariantList{QStringLiteral("Evocation")});
    CHECK(vm.spells()->filterSpells(ids, filter) == QStringList({QStringLiteral("fireball")}));
}

// ── overruling a rule that stopped something ────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a card that is stopped says what stands, and is used when the person overrules it", "[ui][overrule][dnd5e]") {
    CharacterViewModel vm;
    QVariantMap fighter = spec();
    fighter.insert("level", 2);   // a fighter has Action Surge from the second level
    REQUIRE(vm.creation()->createNew(fighter).isEmpty());
    auto surge = [&] {
        for (const QVariant& row : vm.play()->actionCards())
            if (row.toMap().value("featureId").toString() == QStringLiteral("action_surge")) return row.toMap();
        return QVariantMap();
    };
    REQUIRE_FALSE(surge().isEmpty());
    CHECK(surge().value("available").toBool());
    CHECK(surge().value("blocks").toList().isEmpty());

    vm.play()->useCard(QStringLiteral("action_surge"), QString(), QString(), QString(), QString(), QString(), QStringList(), false);
    CHECK_FALSE(surge().value("available").toBool());
    const QVariantList blocks = surge().value("blocks").toList();
    REQUIRE(blocks.size() == 1);
    CHECK(blocks[0].toMap().value("id").toString() == QStringLiteral("dnd5e.no_resource"));
    CHECK(blocks[0].toMap().value("reason").toString().contains(QStringLiteral("Action Surge")));

    // used again without overruling: refused, and the message says why
    vm.play()->useCard(QStringLiteral("action_surge"), QString(), QString(), QString(), QString(), QString(), QStringList(), false);
    CHECK_FALSE(vm.message().isEmpty());
    CHECK_FALSE(vm.message().contains(QStringLiteral("Overruled")));

    // overruled: used, and the message says what was set aside
    vm.play()->useCard(QStringLiteral("action_surge"), QString(), QString(), QString(), QString(), QString(), QStringList{QStringLiteral("dnd5e.no_resource")},
                       false);
    CHECK(vm.message().contains(QStringLiteral("Overruled")));
    CHECK(vm.message().contains(QStringLiteral("Action Surge")));
}

TEST_CASE("a refused attunement offers to go ahead, and going ahead is one step", "[ui][overrule][dnd5e]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(spec()).isEmpty());
    CHECK(vm.overrulable().isEmpty());
    for (int i = 0; i < 4; ++i) vm.bag()->addItem(QStringLiteral("quarterstaff"));
    QVariantList ids;
    for (const QVariant& row : vm.bag()->inventory())
        if (row.toMap().value("itemId").toString() == QStringLiteral("quarterstaff")) ids << row.toMap().value("instanceId");
    REQUIRE(ids.size() >= 4);
    for (int i = 0; i < 3; ++i) vm.bag()->toggleAttunement(QStringLiteral("quarterstaff"), ids[i].toString());
    REQUIRE(vm.bag()->attunedCount() == 3);

    vm.bag()->toggleAttunement(QStringLiteral("quarterstaff"), ids[3].toString());
    CHECK(vm.bag()->attunedCount() == 3);   // refused
    REQUIRE_FALSE(vm.overrulable().isEmpty());
    CHECK(vm.overrulable().value("reasons").toStringList().first().contains(QStringLiteral("Attunement is full")));

    vm.overruleLast();
    CHECK(vm.bag()->attunedCount() == 4);
    CHECK(vm.overrulable().isEmpty());   // done: nothing left to offer
    CHECK(vm.message().contains(QStringLiteral("Overruled")));
    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(vm.bag()->attunedCount() == 3);   // one step that Undo takes back

    // the offer is for the last action only
    vm.bag()->toggleAttunement(QStringLiteral("quarterstaff"), ids[3].toString());
    REQUIRE_FALSE(vm.overrulable().isEmpty());
    vm.bag()->addItem(QStringLiteral("dagger"));
    CHECK(vm.overrulable().isEmpty());
    vm.overruleLast();   // nothing to go ahead with
    CHECK(vm.bag()->attunedCount() == 3);
}

// ── hit dice, beast forms and prerequisites: the same decision (ADR-015) ───────────────────────────────────────────────────

namespace {

// a fighter with a pool choice still to make: opt_b needs opt_a, which the character does not hold
QUrl fixtureWithUnmetPool() {
    static QTemporaryDir dir;
    QFile in(fixture("synthetic/choices-5e-fighter-L1.json").toLocalFile());
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto doc = OrderedJson::parse(in.readAll().toStdString());
    OrderedJson& entity = doc["entity"];
    OrderedJson optA = OrderedJson{{"id", "opt_a"}, {"label", "Option A"}, {"value", poolFeatureValue("feat_opt_a")}};
    OrderedJson optB = OrderedJson{{"id", "opt_b"},
                                   {"label", "Option B"},
                                   {"requires", OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", "opt_a"}, {"label", "Option A"}}})},
                                   {"value", poolFeatureValue("feat_opt_b")}};
    OrderedJson optC =
        OrderedJson{{"id", "opt_c"},
                    {"label", "Option C"},
                    {"requires", OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", "opt_never"}, {"label", "Option Never"}}})},
                    {"value", poolFeatureValue("feat_opt_c")}};
    OrderedJson def = OrderedJson::object();
    def["id"] = "unmet_pool";
    def["kind"] = "feature_pool";
    def["count"] = 1;
    def["pool"] = OrderedJson::array({optA, optB, optC});
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["replace"] = OrderedJson{{"timing", "level_up"}, {"rule", "Whenever you gain a level, you can replace this."}};
    entity["choices"].push_back(
        OrderedJson{{"id", "unmet_pool"}, {"definition", def}, {"grantedAt", 1}, {"resolved", false}, {"selections", OrderedJson::array()}});
    const QString path = dir.path() + "/unmet-pool.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.dump()));
    return QUrl::fromLocalFile(path);
}

// whether the character holds the option, as the list of options it can swap has it
bool holdsOption(CharacterViewModel& vm, const QString& optionId) {
    for (const QVariant& row : vm.progression()->replaceablePoolOptions())
        if (row.toMap().value("optionId").toString() == optionId) return true;
    return false;
}

QVariantMap labelledStep(CharacterViewModel& vm, const QString& part) {
    for (const QVariant& row : vm.timeline())
        if (row.toMap().value("label").toString().contains(part)) return row.toMap();
    return {};
}

}   // namespace

TEST_CASE("a hit die with none left is refused and offered, and spent anyway it is one step and the count stays at none", "[ui][overrule][dnd5e][hitdice]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(spec()).isEmpty());   // first level: one hit die
    auto remaining = [&] { return vm.play()->hitDicePools().first().toMap().value("remaining").toInt(); };
    REQUIRE(remaining() == 1);
    vm.play()->spendHitDie(0, 1);
    REQUIRE(remaining() == 0);
    CHECK(vm.overrulable().isEmpty());
    vm.play()->damage(5, QString());   // hurt, so that a die has something to heal

    vm.play()->spendHitDie(0, 1);
    CHECK(remaining() == 0);
    REQUIRE_FALSE(vm.overrulable().isEmpty());
    CHECK(vm.message().contains(QStringLiteral("No hit dice left")));
    CHECK(labelledStep(vm, QStringLiteral("overruled")).isEmpty());   // a refused action is not a step

    vm.overruleLast();
    CHECK(remaining() == 0);   // not minus one
    CHECK(vm.overrulable().isEmpty());
    CHECK(vm.message().contains(QStringLiteral("Overruled")));
    CHECK_FALSE(labelledStep(vm, QStringLiteral("Hit die spent (overruled)")).isEmpty());
    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(remaining() == 0);   // the first spend stands: going ahead was one step
    CHECK_FALSE(labelledStep(vm, QStringLiteral("Hit die spent (overruled)")).isEmpty());   // the record of it is kept
}

TEST_CASE("a hit die that is there is spent with no offer to overrule", "[ui][overrule][dnd5e][hitdice]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(spec()).isEmpty());
    vm.play()->spendHitDie(0, 1);
    CHECK(vm.overrulable().isEmpty());
    CHECK_FALSE(vm.message().contains(QStringLiteral("Overruled")));
}

TEST_CASE("another beast form while in one is offered to overrule, and the form is replaced in one step", "[ui][overrule][dnd5e][wildshape]") {
    CharacterViewModel vm;
    QVariantMap druid = spec();
    druid.insert("classId", "druid");
    druid.insert("level", 4);
    REQUIRE(vm.creation()->createNew(druid).isEmpty());
    QVariantList options;
    for (const QVariant& row : vm.play()->actionCards())
        if (row.toMap().value("featureId").toString() == QStringLiteral("wild_shape")) options = row.toMap().value("options").toList();
    REQUIRE(options.size() >= 2);
    const QString first = options[0].toMap().value("id").toString();
    const QString second = options[1].toMap().value("id").toString();
    auto use = [&](const QString& option) {
        vm.play()->useCard(QStringLiteral("wild_shape"), QString(), option, QString(), QString(), QString(), QStringList(), false);
    };

    use(first);
    REQUIRE(vm.play()->wildShape().value("active").toBool());
    const QString firstName = vm.play()->wildShape().value("formName").toString();
    vm.play()->endTurn();   // a new turn, so the action is not what stands in the way

    use(second);
    CHECK(vm.play()->wildShape().value("formName").toString() == firstName);   // refused: still the first
    REQUIRE_FALSE(vm.overrulable().isEmpty());
    CHECK(vm.overrulable().value("reasons").toStringList().first().contains(QStringLiteral("Already in a beast form")));
    CHECK(vm.message().contains(QStringLiteral("Already in a beast form")));

    vm.overruleLast();
    CHECK(vm.play()->wildShape().value("active").toBool());
    CHECK(vm.play()->wildShape().value("formName").toString() != firstName);
    CHECK(vm.overrulable().isEmpty());
    CHECK(vm.message().contains(QStringLiteral("Overruled")));
    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(vm.play()->wildShape().value("formName").toString() == firstName);   // one step: Undo puts the first form back
}

TEST_CASE("damage to a beast form reminds of the concentration check, as damage to the character does", "[ui][wildshape][audit]") {
    static QTemporaryDir dir;
    QFile in(fixture("synthetic/sheet-ws-damage-absorbed.json").toLocalFile());
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto doc = OrderedJson::parse(in.readAll().toStdString());
    doc["entity"]["spellcasting"]["concentrating"] = "bless";
    QFile out(dir.filePath("form.json"));
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(doc.dump()));
    out.close();
    CharacterViewModel vm;
    vm.openFile(QUrl::fromLocalFile(out.fileName()));
    REQUIRE(vm.play()->wildShape().value("active").toBool());
    vm.play()->damageForm(3, QString(), false);
    CHECK(vm.message().contains(QStringLiteral("Concentration: Constitution save, DC 10")));
}

TEST_CASE("an option whose prerequisites are not met says what stands, and is taken when the person overrules", "[ui][overrule][dnd5e][prerequisites]") {
    CharacterViewModel vm;
    vm.openFile(fixtureWithUnmetPool());
    REQUIRE(vm.loaded());

    QVariantMap optionB;
    for (const QVariant& row : vm.progression()->pendingChoices()) {
        if (row.toMap().value("id").toString() != QStringLiteral("unmet_pool")) continue;
        for (const QVariant& o : row.toMap().value("options").toList())
            if (o.toMap().value("id").toString() == QStringLiteral("opt_b")) optionB = o.toMap();
    }
    REQUIRE_FALSE(optionB.isEmpty());
    const QVariantList blocks = optionB.value("blockedBy").toList();
    REQUIRE(blocks.size() == 1);
    CHECK(blocks[0].toMap().value("id").toString() == QStringLiteral("dnd5e.prerequisites"));
    CHECK(blocks[0].toMap().value("reason").toString().contains(QStringLiteral("Option A")));

    vm.progression()->resolvePending(QStringLiteral("unmet_pool"), QStringLiteral("pool"), {QStringLiteral("opt_b")});
    CHECK_FALSE(holdsOption(vm, QStringLiteral("opt_b")));   // refused
    REQUIRE_FALSE(vm.overrulable().isEmpty());   // and offered
    vm.overruleLast();
    CHECK(holdsOption(vm, QStringLiteral("opt_b")));
    CHECK(vm.message().contains(QStringLiteral("Overruled")));
}

TEST_CASE("an option's prerequisites overruled up front are taken in one go", "[ui][overrule][dnd5e][prerequisites]") {
    CharacterViewModel vm;
    vm.openFile(fixtureWithUnmetPool());
    REQUIRE(vm.loaded());
    vm.progression()->resolvePending(QStringLiteral("unmet_pool"), QStringLiteral("pool"), {QStringLiteral("opt_b")}, {QStringLiteral("dnd5e.prerequisites")});
    CHECK(holdsOption(vm, QStringLiteral("opt_b")));
    CHECK(vm.overrulable().isEmpty());
}

TEST_CASE("a swap candidate that lacks its prerequisites carries the restriction, and is swapped in when overruled", "[ui][overrule][dnd5e][prerequisites]") {
    CharacterViewModel vm;
    vm.openFile(fixtureWithUnmetPool());
    REQUIRE(vm.loaded());
    vm.progression()->resolvePending(QStringLiteral("unmet_pool"), QStringLiteral("pool"), {QStringLiteral("opt_a")});
    REQUIRE(holdsOption(vm, QStringLiteral("opt_a")));

    // opt_c needs an option that is not held at all: the candidate says so, with the restriction a person may overrule
    QVariantMap candidateC;
    for (const QVariant& row : vm.progression()->poolOptionCandidates(QStringLiteral("unmet_pool"), QStringLiteral("opt_a")))
        if (row.toMap().value("id").toString() == QStringLiteral("opt_c")) candidateC = row.toMap();
    REQUIRE_FALSE(candidateC.isEmpty());
    const QVariantList blocks = candidateC.value("blockedBy").toList();
    REQUIRE(blocks.size() == 1);
    CHECK(blocks[0].toMap().value("id").toString() == QStringLiteral("dnd5e.prerequisites"));
    CHECK_FALSE(vm.progression()->replacePoolOption(QStringLiteral("unmet_pool"), QStringLiteral("opt_a"), QStringLiteral("opt_c")).isEmpty());
    CHECK(holdsOption(vm, QStringLiteral("opt_a")));
    CHECK(vm.progression()
              ->replacePoolOption(QStringLiteral("unmet_pool"), QStringLiteral("opt_a"), QStringLiteral("opt_c"), {QStringLiteral("dnd5e.prerequisites")})
              .isEmpty());
    CHECK(holdsOption(vm, QStringLiteral("opt_c")));
    CHECK_FALSE(holdsOption(vm, QStringLiteral("opt_a")));
}

TEST_CASE("a swap refused for a prerequisite the swap itself takes away is offered, and goes ahead when the person agrees",
          "[ui][overrule][dnd5e][prerequisites]") {
    CharacterViewModel vm;
    vm.openFile(fixtureWithUnmetPool());
    REQUIRE(vm.loaded());
    vm.progression()->resolvePending(QStringLiteral("unmet_pool"), QStringLiteral("pool"), {QStringLiteral("opt_a")});
    REQUIRE(holdsOption(vm, QStringLiteral("opt_a")));

    // opt_b needs opt_a, which is what this swap gives up
    CHECK_FALSE(vm.progression()->replacePoolOption(QStringLiteral("unmet_pool"), QStringLiteral("opt_a"), QStringLiteral("opt_b")).isEmpty());
    REQUIRE_FALSE(vm.overrulable().isEmpty());
    vm.overruleLast();
    CHECK(holdsOption(vm, QStringLiteral("opt_b")));
    CHECK_FALSE(holdsOption(vm, QStringLiteral("opt_a")));
    CHECK(vm.overrulable().isEmpty());
}

TEST_CASE("opening the application clears the history of characters that are gone, and keeps the rest", "[ui][storage][timeline]") {
    QTemporaryDir dir;
    const QString db = dir.path() + QStringLiteral("/characters.db");
    {
        CharacterStore seeded(db.toStdString());
        seeded.save("here", "Here", 1, "{}");
        seeded.recordTimelineEntry("here", "A step", 1000, "combat");
        seeded.recordTimelineEntry("gone", "Left behind", 500, "rest");
    }
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", db.toUtf8());
    {
        CharacterViewModel vm;   // opens the store as the application does
    }
    CharacterStore after(db.toStdString());
    CHECK(after.timelineFor("gone").empty());
    CHECK(after.timelineFor("here").size() == 1);
}

// ── UX-CORRECT-001: a mistaken damage, healing or resource change has a tested way back ───────────────────────────────────────
// A correction goes through the same path as the change (a step of the state service), so Undo returns the character to exactly what it was, Redo makes
// the change again, the timeline keeps the record of what happened, and what is kept on disk is the corrected character.

namespace {

// everything damage, healing and resource changes can touch, as the window reads it
QVariantMap vitalsOf(CharacterViewModel& vm) {
    return QVariantMap{{"hp", vm.hp()},
                       {"temp", vm.tempHp()},
                       {"death", vm.play()->deathSaves()},
                       {"resources", vm.play()->resourcePools()},
                       {"slots", vm.spells()->spellSlots()},
                       {"dice", vm.play()->hitDicePools()}};
}

// a mistake is made, then undone (the character is exactly as before), made again by Redo, and left undone
template <typename Mistake> void correctedByUndo(CharacterViewModel& vm, Mistake mistake) {
    const QVariantMap before = vitalsOf(vm);
    mistake();
    const QVariantMap after = vitalsOf(vm);
    REQUIRE(after != before);   // the mistake did something
    REQUIRE(vm.canUndo());
    vm.undo();
    CHECK(vitalsOf(vm) == before);
    REQUIRE(vm.canRedo());
    vm.redo();
    CHECK(vitalsOf(vm) == after);
    vm.undo();
    CHECK(vitalsOf(vm) == before);
}

QVariantMap casterSpec() {
    QVariantMap v = spec();
    v.insert("classId", "wizard");
    v.insert("level", 3);
    return v;
}

QVariantMap fighterSpec(int level) {
    QVariantMap v = spec();
    v.insert("level", level);
    return v;
}

QString firstResourceId(CharacterViewModel& vm) {
    const QVariantList pools = vm.play()->resourcePools();
    return pools.isEmpty() ? QString() : pools.first().toMap().value("id").toString();
}

}   // namespace

TEST_CASE("damage taken by mistake is undone, and redone", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
    correctedByUndo(vm, [&] { vm.play()->damage(7, QString()); });
}

TEST_CASE("healing given by mistake is undone, and redone", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
    vm.play()->damage(12, QString());   // hurt, so that there is something to heal
    correctedByUndo(vm, [&] { vm.play()->heal(5); });
}

TEST_CASE("temporary hit points given by mistake are undone, and redone", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
    correctedByUndo(vm, [&] { vm.play()->addTempHp(8); });
}

TEST_CASE("a resource adjusted by mistake is undone, and redone", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
    const QString id = firstResourceId(vm);
    REQUIRE_FALSE(id.isEmpty());
    correctedByUndo(vm, [&] { vm.play()->setCustomResource(id, 0); });
}

TEST_CASE("a spell slot spent by mistake is undone, and one restored by mistake too", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(casterSpec()).isEmpty());
    correctedByUndo(vm, [&] { vm.spells()->spendSlot(QStringLiteral("1")); });
    vm.spells()->spendSlot(QStringLiteral("1"));   // one really spent, so that there is something to restore
    correctedByUndo(vm, [&] { vm.spells()->restoreSlot(QStringLiteral("1")); });
}

TEST_CASE("a hit die spent by mistake is undone, and redone", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
    vm.play()->damage(10, QString());
    correctedByUndo(vm, [&] { vm.play()->spendHitDie(0, 4); });
}

TEST_CASE("a death save recorded by mistake is undone, and redone", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(1)).isEmpty());
    vm.play()->damage(vm.hp(), QString());   // down, so that saves are made
    REQUIRE(vm.hp() == 0);
    correctedByUndo(vm, [&] { vm.play()->deathSave(false); });
}

TEST_CASE("several mistakes in a row are undone in the order they were made, back to the start", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(casterSpec()).isEmpty());
    const QString id = firstResourceId(vm);
    const QVariantMap start = vitalsOf(vm);
    vm.play()->damage(6, QString());
    const QVariantMap afterDamage = vitalsOf(vm);
    vm.spells()->spendSlot(QStringLiteral("1"));
    const QVariantMap afterSlot = vitalsOf(vm);
    if (!id.isEmpty()) vm.play()->setCustomResource(id, 0);
    const QVariantMap last = vitalsOf(vm);

    if (!id.isEmpty()) {
        vm.undo();
        CHECK(vitalsOf(vm) == afterSlot);
    }
    vm.undo();
    CHECK(vitalsOf(vm) == afterDamage);
    vm.undo();
    CHECK(vitalsOf(vm) == start);
    CHECK_FALSE(vm.canUndo());
    vm.redo();
    vm.redo();
    if (!id.isEmpty()) {
        vm.redo();
        CHECK(vitalsOf(vm) == last);
    }
}

TEST_CASE("a mistaken change can also be corrected by an explicit adjustment, which is a step of its own that can be undone",
          "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
    const int full = vm.hp();
    vm.play()->damage(9, QString());   // the mistake
    vm.play()->heal(9);   // the correction, by hand
    CHECK(vm.hp() == full);
    const QString id = firstResourceId(vm);
    REQUIRE_FALSE(id.isEmpty());
    const QVariantMap before = vitalsOf(vm);
    vm.play()->setCustomResource(id, 0);   // a use spent by mistake...
    const int was = vm.play()->resourcePools().first().toMap().value("maximum").toInt();
    vm.play()->setCustomResource(id, was);   // ...set back by hand
    CHECK(vitalsOf(vm) == before);
    REQUIRE(vm.canUndo());
    vm.undo();   // and the adjustment itself can be taken back
    CHECK(vm.play()->resourcePools().first().toMap().value("current").toInt() == 0);
}

TEST_CASE("the timeline keeps the record of a change that was undone", "[ui][undo][correction][req-UX-CORRECT-001]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
    vm.play()->damage(4, QString());
    vm.undo();
    bool recorded = false;
    for (const QVariant& row : vm.timeline()) recorded = recorded || row.toMap().value("label").toString() == QStringLiteral("Damage");
    CHECK(recorded);   // what happened is told, and that it was undone is not a reason to forget it
}

TEST_CASE("a correction is kept: the character that comes back after the program is closed is the corrected one",
          "[ui][undo][correction][req-UX-CORRECT-001]") {
    QTemporaryDir dir;
    const QByteArray db = (dir.path() + QStringLiteral("/characters.db")).toUtf8();
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", db);
    int full = 0;
    {
        CharacterViewModel vm;
        REQUIRE(vm.creation()->createNew(fighterSpec(3)).isEmpty());
        full = vm.hp();
        vm.play()->damage(9, QString());
        REQUIRE(vm.hp() == full - 9);
        vm.undo();
        REQUIRE(vm.hp() == full);
    }
    {
        CharacterViewModel reopened;   // the program opened again: the sheet holds the most recent one kept
        reopened.openLast();
        REQUIRE(reopened.loaded());
        CHECK(reopened.hp() == full);
    }
}

// ── MIG-018 step 5: the upgrade has a preview, an approval, validation and a way back ────────────────────────────────────────

namespace {

OrderedJson homebrewCoat(int baseAc) {
    return OrderedJson{
        {"id", "hb_pin_coat"},
        {"name", "Pin Coat"},
        {"rulesetId", "dnd5e-2014"},
        {"weight", 0},
        {"cost", "-"},
        {"properties", OrderedJson::array({"medium armor"})},
        {"features", OrderedJson::array({OrderedJson{{"id", "hb_pin_coat_feat"},
                                                     {"name", "Pin Coat"},
                                                     {"description", ""},
                                                     {"source", OrderedJson{{"kind", "item"}, {"refId", "hb_pin_coat"}}},
                                                     {"level", nullptr},
                                                     {"effects", OrderedJson::array({OrderedJson{{"type", "base_ac_formula"},
                                                                                                 {"target", "ac"},
                                                                                                 {"operation", "set"},
                                                                                                 {"value", baseAc},
                                                                                                 {"condition", nullptr},
                                                                                                 {"formulaAbilities", OrderedJson::array({"dex"})},
                                                                                                 {"formulaAbilityCap", OrderedJson{{"dex", 2}}}}})},
                                                     {"actions", OrderedJson::array()},
                                                     {"choices", OrderedJson::array()},
                                                     {"passive", true}}})}};
}

struct CoatInstalled {
    explicit CoatInstalled(int baseAc) { set(baseAc); }
    ~CoatInstalled() {
        ContentService::instance().catalog().removeHomebrew("item", "hb_pin_coat");
        ContentService::instance().announce();
    }
    void set(int baseAc) {
        ContentService::instance().catalog().setHomebrew("item", homebrewCoat(baseAc));
        ContentService::instance().announce();
    }
};

QVariantMap rowLabelled(const QVariantList& rows, const char* label) {
    for (const QVariant& r : rows) {
        if (r.toMap().value("label").toString() == QLatin1String(label)) return r.toMap();
    }
    return {};
}

}   // namespace

TEST_CASE("the upgrade preview says what differs and what would change on the sheet, and changes nothing", "[ui][pinning][mig018]") {
    CoatInstalled coat(14);
    CharacterViewModel vm;
    makeCharacter(vm, "Pinned in a coat");
    vm.bag()->addItem(QStringLiteral("hb_pin_coat"));
    QString instance;
    for (const auto& row : vm.bag()->inventory()) {
        if (row.toMap().value("itemId").toString() == QStringLiteral("hb_pin_coat")) instance = row.toMap().value("instanceId").toString();
    }
    REQUIRE_FALSE(instance.isEmpty());
    vm.bag()->equip(QStringLiteral("hb_pin_coat"), instance);
    const int acPinned = vm.armorClass();

    SECTION("nothing differs: nothing to approve") {
        const QVariantMap p = vm.versions()->upgradePreview();
        CHECK(p.value("differences").toList().isEmpty());
        CHECK(p.value("effects").toList().isEmpty());
        CHECK_FALSE(p.value("needed").toBool());
    }
    SECTION("the item is edited: the preview names it and shows the armor class it would give") {
        coat.set(16);
        CHECK(vm.armorClass() == acPinned);   // pinned: the edit changes nothing
        const bool couldUndoBefore = vm.canUndo();
        const QVariantMap p = vm.versions()->upgradePreview();
        CHECK(p.value("needed").toBool());
        CHECK(p.value("canApprove").toBool());
        bool names = false;
        for (const auto& line : p.value("differences").toList()) names = names || line.toString().contains(QStringLiteral("item:hb_pin_coat"));
        CHECK(names);
        const QVariantMap ac = rowLabelled(p.value("effects").toList(), "Armor Class");
        CHECK(ac.value("before").toString() == QString::number(acPinned));
        CHECK(ac.value("after").toString() == QString::number(acPinned + 2));
        // looked at, not done
        CHECK(vm.armorClass() == acPinned);
        CHECK(vm.canUndo() == couldUndoBefore);
        CHECK(vm.versions()->versionNotice().contains(QStringLiteral("item:hb_pin_coat")));

        vm.versions()->pinToInstalled();   // the approval
        CHECK(vm.armorClass() == acPinned + 2);
        CHECK(vm.versions()->upgradePreview().value("differences").toList().isEmpty());
        vm.undo();   // the way back
        CHECK(vm.armorClass() == acPinned);
    }
}

// ── decision 1 of 2026-11-25: every character plays by the corrected rules ──────────────────────────────────────────────────────

TEST_CASE("characters kept pinned to older operation revisions are moved to the current ones when the sheet opens the store", "[ui][pinning][decision1]") {
    QTemporaryDir dir;
    const QString db = dir.path() + QStringLiteral("/characters.db");
    const OrderedJson oldPins = {{"ruleset", {{"id", "dnd5e-2014"}, {"revision", "1"}}}, {"operations", {{"dnd5e.apply_damage", 1}}}};
    {
        CharacterStore seeded(db.toStdString());
        CharacterDocument doc = fixtureCharacter();
        doc.entity()["id"] = "pinned-old";
        doc.entity()["pins"] = oldPins;
        seeded.save("pinned-old", "Old Pins", 1, doc.serialize());
    }
    const int64_t keptAt = CharacterStore(db.toStdString()).list().front().updatedAt;
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", db.toUtf8());
    { CharacterViewModel vm; }
    CharacterStore reread(db.toStdString());
    CHECK(reread.list().front().updatedAt == keptAt);   // not "changed just now": the recent list keeps its order
    const auto text = reread.load("pinned-old");
    REQUIRE(text);
    const OrderedJson pins = OrderedJson::parse(*text)["entity"]["pins"];
    CHECK(pins["operations"]["dnd5e.apply_damage"] == dnd5eOperations().find("dnd5e.apply_damage")->current);
    CHECK(pins["ruleset"] == oldPins["ruleset"]);   // the rest of the lock as it was
}

// ── MIG-018 step 6, as decided 2026-11-25: a campaign's rules version is a notice, not a lock ─────────────────────────────────────

TEST_CASE("a campaign's rules version lets a character of another join, and says so wherever the character is listed", "[ui][campaign][lock][mig018]") {
    QTemporaryDir dir;
    const QString db = dir.path() + QStringLiteral("/characters.db");
    {
        CharacterStore seeded(db.toStdString());
        for (const auto& [id, ruleset] : {std::pair<const char*, const char*>{"lock-a", "dnd5e-2014"}, {"lock-b", "dnd5e-2024"}}) {
            CharacterDocument doc = fixtureCharacter();
            doc.entity()["id"] = id;
            doc.entity()["rulesetId"] = ruleset;
            seeded.save(id, id, 1, doc.serialize());
        }
    }
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", db.toUtf8());
    {
        CampaignViewModel vm;
        const QString id = vm.createCampaign("MIG018 rules version table");
        REQUIRE_FALSE(id.isEmpty());
        auto party = [&] {
            vm.setSelectedId(id);
            QStringList ids;
            for (const QVariant& m : vm.selected().value("party").toList()) ids << m.toMap().value("id").toString();
            return ids;
        };
        auto noticeOf = [&](const QVariantList& rows, const char* who) {
            for (const QVariant& r : rows)
                if (r.toMap().value("id").toString() == QLatin1String(who)) return r.toMap().value("notice").toString();
            return QStringLiteral("(not listed)");
        };
        const QString expected =
            QStringLiteral("Another rules version: the campaign plays %1, this character %2.")
                .arg(RulesetService::instance().labelOf(QStringLiteral("dnd5e-2014")), RulesetService::instance().labelOf(QStringLiteral("dnd5e-2024")));

        vm.setRules(id, QVariantMap{{"rulesetId", "dnd5e-2014"}});
        // before it joins: the lists the window shows say it, and nothing is refused
        CHECK(noticeOf(vm.availableCharacters(id), "lock-b") == expected);
        CHECK(noticeOf(vm.availableCharacters(id), "lock-a").isEmpty());
        QString noticeForCampaign;
        for (const QVariant& r : vm.membership("lock-b"))
            if (r.toMap().value("id").toString() == id) noticeForCampaign = r.toMap().value("notice").toString();
        CHECK(noticeForCampaign == expected);

        vm.addMember(id, "lock-b");   // another ruleset: joins
        CHECK(party().contains("lock-b"));
        CHECK(vm.message().isEmpty());
        vm.addMember(id, "lock-a");
        CHECK(party().contains("lock-a"));

        // in the party, the member on another version is marked, the other is not
        QString noticeOfB, noticeOfA;
        for (const QVariant& m : vm.selected().value("party").toList()) {
            if (m.toMap().value("id").toString() == QLatin1String("lock-b")) noticeOfB = m.toMap().value("notice").toString();
            if (m.toMap().value("id").toString() == QLatin1String("lock-a")) noticeOfA = m.toMap().value("notice").toString();
        }
        CHECK(noticeOfB == expected);
        CHECK(noticeOfA.isEmpty());
        vm.deleteCampaign(id);
    }
}

// ── MIG-019: a ruleset a package declares is known to the application, named and taggable, not playable ─────────────────────────

TEST_CASE("a ruleset kept from a package appears in the rulesets, and goes when it is removed", "[ui][ruleset][mig019]") {
    ContentService& content = ContentService::instance();
    REQUIRE(content.library() != nullptr);
    RulesetService& rulesets = RulesetService::instance();
    REQUIRE(rulesets.get(QStringLiteral("starfall-ui")).isEmpty());
    int announced = 0;
    QObject::connect(&rulesets, &RulesetService::changed, [&] { ++announced; });

    HomebrewRecord record;
    record.type = "ruleset";
    record.id = "starfall-ui";
    record.name = "Starfall";
    record.json = OrderedJson::parse(R"({"id":"starfall-ui","label":"Starfall","gameId":"starfall","gameLabel":"Starfall RPG","playable":true,
        "terminology":{"origin":"Homeworld"},"creationStages":[{"id":"basics","label":"Crew member"}]})");
    content.library()->save(record.type, record.json);
    content.reloadHomebrew();

    const QVariantMap got = rulesets.get(QStringLiteral("starfall-ui"));
    CHECK(got.value("label").toString() == QStringLiteral("Starfall"));
    CHECK_FALSE(got.value("playable").toBool());   // it can be named and tagged, not played
    CHECK(rulesets.term(QStringLiteral("starfall-ui"), QStringLiteral("origin")) == QStringLiteral("Homeworld"));
    CHECK(rulesets.labelOf(QStringLiteral("starfall-ui")) == QStringLiteral("Starfall"));
    for (const QVariant& p : rulesets.playable()) CHECK(p.toMap().value("id").toString() != QStringLiteral("starfall-ui"));
    CHECK(announced == 1);
    content.reloadHomebrew();
    CHECK(announced == 1);   // nothing changed: nothing announced

    content.library()->remove("ruleset", "starfall-ui");
    content.reloadHomebrew();
    CHECK(rulesets.get(QStringLiteral("starfall-ui")).isEmpty());
    CHECK(announced == 2);
    QObject::disconnect(&rulesets, nullptr, nullptr, nullptr);
}

// ── MIG-025: a campaign's package policy decides what a character in it may newly take ─────────────────────────────────────────

TEST_CASE("an item from a package the campaign blocks is added by a character in it with a notice, and by one that is not without",
          "[ui][campaign][packages][mig025]") {
    QTemporaryDir dir;
    const EnvFor envRestore("GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8());
    ContentService& content = ContentService::instance();
    REQUIRE(content.library() != nullptr);
    content.library()->save("item", OrderedJson{{"id", "hb_pack_blade"}, {"name", "Pack Blade"}, {"rulesetId", "dnd5e-2014"}, {"category", "weapon"}});
    content.library()->recordInstalledPackage(
        "pkg_blades", "Blade Pack", OrderedJson::array({OrderedJson{{"type", "item"}, {"id", "hb_pack_blade"}, {"included", "selected"}}}), "1.0.0", "me");
    content.reloadHomebrew();

    {
        CharacterViewModel inside, outside;
        makeCharacter(inside, "In the party");
        makeCharacter(outside, "Not in it");
        CampaignViewModel campaigns;
        const QString campaign = campaigns.createCampaign("MIG025 table");
        campaigns.addMember(campaign, inside.currentId());

        // the DM blocks the package: the one in the party takes it and is told (decision 8), the other is not affected
        campaigns.setRules(campaign, QVariantMap{{"bannedPackIds", QStringList{"pkg_blades"}}});
        inside.bag()->addItem(QStringLiteral("hb_pack_blade"));
        CHECK(nameOfCarried(inside, QStringLiteral("hb_pack_blade")) == QStringLiteral("Pack Blade"));
        CHECK(inside.message().contains(QStringLiteral("MIG025 table")));
        outside.bag()->addItem(QStringLiteral("hb_pack_blade"));
        CHECK(nameOfCarried(outside, QStringLiteral("hb_pack_blade")) == QStringLiteral("Pack Blade"));
        CHECK_FALSE(outside.message().contains(QStringLiteral("MIG025 table")));

        // content that no package carries is outside the policy
        inside.bag()->addItem(QStringLiteral("dagger"));
        CHECK_FALSE(nameOfCarried(inside, QStringLiteral("dagger")).isEmpty());

        // and the block lifted lets it in again
        campaigns.setRules(campaign, QVariantMap{});
        inside.bag()->addItem(QStringLiteral("hb_pack_blade"));
        CHECK(nameOfCarried(inside, QStringLiteral("hb_pack_blade")) == QStringLiteral("Pack Blade"));
        campaigns.deleteCampaign(campaign);
    }
    content.library()->removeInstalledPackage("pkg_blades");
    content.library()->remove("item", "hb_pack_blade");
    content.reloadHomebrew();
}

// ── PACK-MGMT-001 and CONTENT-REMOVE-001 through the view model the window drives ──────────────────────────────────────────────

namespace {

// an installed package of two items, a throwaway character store that is a file (so the view models see the same characters), and a clean-up
struct PackScenario {
    QTemporaryDir dir;
    QString db = dir.path() + QStringLiteral("/characters.db");
    EnvFor characterDb{"GRIMOIRE_CHARACTER_DB", db.toUtf8()};
    EnvFor campaignsFile{"GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8()};
    PackScenario() {
        HomebrewStore* library = ContentService::instance().library();
        REQUIRE(library != nullptr);
        library->save("item", OrderedJson{{"id", "hb_pm_blade"},
                                          {"name", "Pack Blade"},
                                          {"rulesetId", "dnd5e-2014"},
                                          {"category", "weapon"},
                                          {"features", OrderedJson::array()},
                                          {"weight", 3},
                                          {"cost", "15 gp"},
                                          {"properties", OrderedJson::array()}});
        library->save("item", OrderedJson{{"id", "hb_pm_shield"},
                                          {"name", "Pack Shield"},
                                          {"rulesetId", "dnd5e-2014"},
                                          {"category", "armor"},
                                          {"features", OrderedJson::array()},
                                          {"weight", 6},
                                          {"cost", "10 gp"},
                                          {"properties", OrderedJson::array()}});
        library->recordInstalledPackage("pkg_pm", "Blade Pack",
                                        OrderedJson::array({OrderedJson{{"type", "item"}, {"id", "hb_pm_blade"}, {"included", "selected"}},
                                                            OrderedJson{{"type", "item"}, {"id", "hb_pm_shield"}, {"included", "selected"}}}),
                                        "1.0.0", "me");
        ContentService::instance().reloadHomebrew();
    }
    ~PackScenario() {
        HomebrewStore* library = ContentService::instance().library();
        library->remove("item", "hb_pm_blade");
        library->remove("item", "hb_pm_shield");
        library->removeInstalledPackage("pkg_pm");
        ContentService::instance().reloadHomebrew();
        ContentService::instance().announce();
    }
    // a kept character that carries the pack's blade, not pinned to anything; returns its stored text
    std::string keepCarrier(const char* id, const char* name) {
        CharacterDocument doc = fixtureCharacter();
        doc.entity()["id"] = id;
        doc.entity()["name"] = name;
        OrderedJson& inventory = doc.entity()["inventory"];
        if (!inventory.is_object()) inventory = OrderedJson::object();
        if (!inventory["carried"].is_array()) inventory["carried"] = OrderedJson::array();
        inventory["carried"].push_back(OrderedJson{{"itemId", "hb_pm_blade"}});
        CharacterStore store(db.toStdString());
        store.save(id, name, 1, doc.serialize());
        return *store.load(id);
    }
    std::string storedText(const char* id) const {
        CharacterStore store(db.toStdString());
        return store.load(id).value_or("(gone)");
    }
};

QStringList itemsOf(const QVariantList& affected, const char* who) {
    for (const QVariant& a : affected) {
        if (a.toMap().value("name").toString() == QLatin1String(who)) return a.toMap().value("items").toStringList();
    }
    return {};
}

}   // namespace

TEST_CASE("switching a package off hides its content, reports who can no longer find it, changes no character, and switching on restores it",
          "[ui][packs][req-PACK-MGMT-001][req-CONTENT-REMOVE-001]") {
    PackScenario scenario;
    const std::string kept = scenario.keepCarrier("pm-plain", "Plain Carrier");
    HomebrewViewModel vm;
    ContentService& content = ContentService::instance();
    REQUIRE(content.catalog().find("hb_pm_blade") != nullptr);

    const QVariantMap off = vm.setPackageDisabled(QStringLiteral("pkg_pm"), true);
    REQUIRE(off.value("ok").toBool());
    CHECK(off.value("hidden").toInt() == 2);
    CHECK(itemsOf(off.value("affected").toList(), "Plain Carrier") == QStringList{QStringLiteral("item “Pack Blade”")});
    CHECK(content.catalog().find("hb_pm_blade") == nullptr);   // not offered
    CHECK(content.library()->load("item", "hb_pm_blade").has_value());   // but kept
    CHECK(vm.installedPackages().at(0).toMap().value("disabled").toBool());
    CHECK(scenario.storedText("pm-plain") == kept);   // the character was only read

    CharacterViewModel sheet;
    sheet.openStored(QStringLiteral("pm-plain"));
    REQUIRE(sheet.loaded());
    CHECK(sheet.versions()->missingContent().contains(QStringLiteral("item “hb_pm_blade”")));   // and the sheet names what is missing

    const QVariantMap on = vm.setPackageDisabled(QStringLiteral("pkg_pm"), false);
    REQUIRE(on.value("ok").toBool());
    CHECK(on.value("restored").toInt() == 2);
    CHECK(on.value("affected").toList().isEmpty());
    CHECK(content.catalog().find("hb_pm_blade") != nullptr);
    sheet.openStored(QStringLiteral("pm-plain"));
    CHECK(sheet.versions()->missingContent().isEmpty());
    CHECK(scenario.storedText("pm-plain") == kept);
}

TEST_CASE("removing a package says what it will do first, then removes it, reports who can no longer find what, and changes no character",
          "[ui][packs][req-PACK-MGMT-001][req-CONTENT-REMOVE-001]") {
    PackScenario scenario;
    const std::string kept = scenario.keepCarrier("pm-plain", "Plain Carrier");
    HomebrewViewModel vm;

    const QVariantMap preview = vm.packageChangePreview(QStringLiteral("pkg_pm"), QStringLiteral("remove"));
    REQUIRE(preview.value("ok").toBool());
    CHECK(preview.value("deleted").toInt() == 2);
    CHECK(itemsOf(preview.value("affected").toList(), "Plain Carrier").size() == 1);
    CHECK(ContentService::instance().library()->load("item", "hb_pm_blade").has_value());   // a preview removes nothing

    const QVariantMap removed = vm.removePackage(QStringLiteral("pkg_pm"));
    REQUIRE(removed.value("ok").toBool());
    CHECK(removed.value("removed").toInt() == 2);
    CHECK(removed.value("kept").toInt() == 0);
    CHECK(itemsOf(removed.value("affected").toList(), "Plain Carrier") == QStringList{QStringLiteral("item “Pack Blade”")});
    CHECK(vm.message().contains(QStringLiteral("Plain Carrier")));
    CHECK_FALSE(ContentService::instance().library()->load("item", "hb_pm_blade").has_value());
    CHECK(vm.installedPackages().isEmpty());
    CHECK(scenario.storedText("pm-plain") == kept);   // the character file is byte for byte what it was
}

TEST_CASE("a character pinned to what it carries is not reported when the library loses it, because its sheet still has it",
          "[ui][packs][pinning][req-CONTENT-REMOVE-001]") {
    PackScenario scenario;
    CharacterViewModel pinned;
    makeCharacter(pinned, "Pinned Carrier");
    pinned.bag()->addItem(QStringLiteral("hb_pm_blade"));
    scenario.keepCarrier("pm-plain", "Plain Carrier");   // beside it, one that is not pinned

    HomebrewViewModel vm;
    const QVariantMap removed = vm.removePackage(QStringLiteral("pkg_pm"));
    REQUIRE(removed.value("ok").toBool());
    const QVariantList affected = removed.value("affected").toList();
    CHECK(itemsOf(affected, "Plain Carrier").size() == 1);
    CHECK(itemsOf(affected, "Pinned Carrier").isEmpty());
    CHECK(pinned.versions()->missingContent().isEmpty());   // the sheet agrees with the report
}

TEST_CASE("an installed package is checked, and a record deleted by hand shows", "[ui][packs][req-PACK-MGMT-001]") {
    PackScenario scenario;
    HomebrewViewModel vm;
    CHECK(vm.checkPackage(QStringLiteral("pkg_pm")).isEmpty());
    ContentService::instance().library()->remove("item", "hb_pm_shield");
    const QVariantList issues = vm.checkPackage(QStringLiteral("pkg_pm"));
    REQUIRE(issues.size() == 1);
    CHECK(issues.at(0).toMap().value("id").toString() == QStringLiteral("hb_pm_shield"));
    CHECK(issues.at(0).toMap().value("severity").toString() == QStringLiteral("error"));
    CHECK(vm.checkPackage(QStringLiteral("not_installed")).isEmpty());
}

TEST_CASE("deleting one record says who can no longer find it first, and afterwards", "[ui][packs][req-CONTENT-REMOVE-001]") {
    PackScenario scenario;
    const std::string kept = scenario.keepCarrier("pm-plain", "Plain Carrier");
    HomebrewViewModel vm;
    const QVariantMap preview = vm.removalPreview(QStringLiteral("item"), QStringLiteral("hb_pm_blade"));
    CHECK(itemsOf(preview.value("affected").toList(), "Plain Carrier").size() == 1);
    CHECK(vm.removalPreview(QStringLiteral("item"), QStringLiteral("hb_pm_shield")).value("affected").toList().isEmpty());   // nobody carries the shield

    const QVariantMap done = vm.remove(QStringLiteral("item"), QStringLiteral("hb_pm_blade"));
    REQUIRE(done.value("ok").toBool());
    CHECK(itemsOf(done.value("affected").toList(), "Plain Carrier").size() == 1);
    CHECK(vm.message().contains(QStringLiteral("No longer found")));
    CHECK(scenario.storedText("pm-plain") == kept);
    CHECK_FALSE(vm.remove(QStringLiteral("item"), QStringLiteral("hb_pm_blade")).value("ok").toBool());   // already gone
}

TEST_CASE("a class's role and main abilities are kept as groups a page can colour", "[ui][builder][detail][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const auto groups = [&](const char* id) {
        QStringList out;
        for (const auto& t : vm.creation()->creationDetail("class", id).value("meta").toMap().value("roleTags").toList())
            out << t.toMap().value("group").toString();
        return out;
    };
    CHECK(groups("wizard") == QStringList({"spellcaster", "control"}));
    CHECK(groups("fighter") == QStringList({"frontline", "damage"}));
    CHECK(groups("cleric") == QStringList({"spellcaster", "support"}));
    CHECK(groups("rogue") == QStringList({"utility"}));
    CHECK(groups("barbarian") == QStringList({"frontline"}));
    const QVariantList primary = vm.creation()->creationDetail("class", "wizard").value("meta").toMap().value("primaryAbilities").toList();
    REQUIRE(primary.size() == 1);
    CHECK(primary[0].toMap().value("key").toString() == "int");
    CHECK(primary[0].toMap().value("name").toString() == "Intelligence");
}

TEST_CASE("a species says more than its ability scores: speed, senses, resistances, proficiencies, and size and languages where its record has them",
          "[ui][builder][detail][req-CREATE-FLOW-001]") {
    CharacterViewModel vm;
    const auto facts = [&](const char* id) {
        QMap<QString, QString> out;
        for (const auto& f : vm.creation()->creationDetail("species", id).value("facts").toList())
            out.insert(f.toMap().value("label").toString(), f.toMap().value("value").toString());
        return out;
    };
    const auto dwarf = facts("dwarf");   // 2014: in its traits' effects
    CHECK(dwarf.value("Speed") == "25 feet");
    CHECK(dwarf.value("Senses") == "Darkvision 60 ft");
    CHECK(dwarf.value("Resistances").contains("Poison"));
    CHECK(dwarf.value("Proficiencies").contains("Battleaxe"));
    const auto dwarf2024 = facts("dwarf_2024");   // 2024: fields of the record
    CHECK(dwarf2024.value("Size") == "Medium");
    CHECK(dwarf2024.value("Languages").contains("Common"));
    CHECK_FALSE(vm.creation()->creationDetail("species", "dwarf_2024").value("description").toString().isEmpty());
    CHECK_FALSE(facts("elf").contains("Speed"));   // nothing is made up for a species whose record says nothing of it
}

TEST_CASE("a feature's text has dice, distances, rests, actions, damage, saves and conditions picked out in colour, and is safe as styled text",
          "[ui][builder][detail][req-CREATE-FLOW-001]") {
    const QString out = CharacterViewModel::highlightedRules(
        QStringLiteral("As a bonus action, deal 2d6+3 fire damage within 30 feet; DC 13 Wisdom saving throw or blinded. Once per long rest."));
    CHECK(out.contains(QStringLiteral("<font color=\"#af9ef7\"><b>bonus action</b></font>")));
    CHECK(out.contains(QStringLiteral("<font color=\"#ef954e\"><b>2d6+3</b></font>")));
    CHECK(out.contains(QStringLiteral("<font color=\"#ef954e\">fire damage</font>")));
    CHECK(out.contains(QStringLiteral("<font color=\"#79aeea\"><b>30 feet</b></font>")));
    CHECK(out.contains(QStringLiteral("<font color=\"#f0a48f\">DC 13</font>")));
    CHECK(out.contains(QStringLiteral("<font color=\"#e5586b\">blinded</font>")));
    CHECK(out.contains(QStringLiteral("<font color=\"#7fd0a4\"><b>long rest</b></font>")));
    // words are untouched, and text that could be taken for markup is not
    CHECK(CharacterViewModel::highlightedRules(QStringLiteral("interaction Reactionary")) == QStringLiteral("interaction Reactionary"));
    CHECK(CharacterViewModel::highlightedRules(QStringLiteral("a <b> & c\nnext")) == QStringLiteral("a &lt;b&gt; &amp; c<br>next"));
}

TEST_CASE("each kept character says its class and species for the list to filter by, and one that cannot be read is still listed", "[ui][characters]") {
    QTemporaryDir dir;
    const QString db = dir.path() + QStringLiteral("/characters.db");
    {
        CharacterStore seeded(db.toStdString());
        seeded.save("broken", "Broken Bell", 3, "not json at all");
    }
    EnvFor characterDb("GRIMOIRE_CHARACTER_DB", db.toUtf8());
    CharacterViewModel vm;
    makeCharacter(vm, "Aldric Vale");   // a human fighter
    QMap<QString, QVariantMap> byName;
    for (const auto& row : vm.kept()->storedCharacters()) byName.insert(row.toMap().value("name").toString(), row.toMap());
    REQUIRE(byName.contains("Aldric Vale"));
    CHECK(byName["Aldric Vale"].value("className").toString() == "Fighter");
    CHECK(byName["Aldric Vale"].value("speciesName").toString() == "Human");
    REQUIRE(byName.contains("Broken Bell"));   // a file that cannot be read does not take the list down with it
    CHECK(byName["Broken Bell"].value("className").toString().isEmpty());
    CHECK(byName["Broken Bell"].value("speciesName").toString().isEmpty());
}

// ── phone-parity wave 2, Task 5: the level-up preview ─────────────────────────────────────────────────────────────────────

TEST_CASE("previewLevelUp shows the next level and leaves the character and its history as they were", "[ui][levelup][preview]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    const int maxHpBefore = vm.maxHp();
    const QString subtitleBefore = vm.subtitle();
    const bool couldUndo = vm.canUndo();
    const QVariantMap preview = vm.progression()->previewLevelUp(QStringLiteral("fighter"), 0, false);
    CHECK(preview.value("ok").toBool());
    QString all;
    for (const auto& r : preview.value("rows").toList()) all += r.toMap().value("label").toString() + ":" + r.toMap().value("after").toString() + "\n";
    CHECK(all.contains(QStringLiteral("Action Surge")));
    CHECK(all.contains(QStringLiteral("Character level:2")));
    CHECK(vm.maxHp() == maxHpBefore);   // nothing was taken
    CHECK(vm.subtitle() == subtitleBefore);
    CHECK(vm.canUndo() == couldUndo);   // and nothing was written to the history

    const QVariantMap refused = vm.progression()->previewLevelUp(QStringLiteral("no_such_class"), 0, false);
    CHECK_FALSE(refused.value("ok").toBool());
    CHECK_FALSE(refused.value("note").toString().isEmpty());
}

TEST_CASE("projectLevels lists what each level gives and leaves the character as it was", "[ui][projection]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    const QString subtitleBefore = vm.subtitle();
    const bool couldUndo = vm.canUndo();
    const QVariantMap plan = vm.progression()->projectLevels({"fighter", "fighter", "fighter", "fighter"});
    REQUIRE(plan.value("ok").toBool());
    const QVariantList steps = plan.value("steps").toList();
    REQUIRE(steps.size() == 4);
    const QVariantMap second = steps[0].toMap();
    CHECK(second.value("characterLevel").toInt() == 2);
    CHECK(second.value("className").toString() == QStringLiteral("Fighter"));   // a name, not the id
    CHECK(second.value("newFeatures").toStringList().contains(QStringLiteral("Action Surge")));
    CHECK(steps[2].toMap().value("newChoices").toInt() >= 1);
    CHECK(steps[3].toMap().value("newFeatures").toStringList().contains(QStringLiteral("Extra Attack")));
    CHECK_FALSE(plan.value("rows").toList().isEmpty());
    CHECK(vm.subtitle() == subtitleBefore);
    CHECK(vm.canUndo() == couldUndo);

    CHECK_FALSE(vm.progression()->projectLevels({}).value("ok").toBool());
}

// ── a feature added by hand (D9) ─────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a feature is added by hand, listed, kept on disk, undone and removed", "[ui][custom-feature]") {
    CharacterViewModel vm;
    const QString id = makeCharacter(vm, "Hand Added");
    const QString other = makeCharacter(vm, "Someone Else");
    vm.openStored(id);
    QVariantMap draft = vm.edits()->newCustomTrait();
    draft.insert("name", "Lucky Charm");
    draft.insert("description", "A coin from home.");
    CHECK(vm.edits()->addCustomFeature(draft).isEmpty());
    REQUIRE(vm.edits()->customFeatures().size() == 1);
    const QVariantMap row = vm.edits()->customFeatures().first().toMap();
    CHECK(row.value("name").toString() == QStringLiteral("Lucky Charm"));
    CHECK(row.value("description").toString() == QStringLiteral("A coin from home."));
    CHECK(row.value("addedAt").toLongLong() > 0);

    vm.undo();
    CHECK(vm.edits()->customFeatures().isEmpty());

    CHECK(vm.edits()->addCustomFeature(draft).isEmpty());
    vm.openStored(other);   // kept on disk
    vm.openStored(id);
    REQUIRE(vm.edits()->customFeatures().size() == 1);
    const QString featureId = vm.edits()->customFeatures().first().toMap().value("id").toString();
    CHECK(vm.edits()->removeCustomFeature(featureId).isEmpty());
    CHECK(vm.edits()->customFeatures().isEmpty());
    CHECK_FALSE(vm.edits()->removeCustomFeature(featureId).isEmpty());   // already gone: says so
}

TEST_CASE("a table that locks free editing refuses a hand-added feature", "[ui][custom-feature]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    QVariantMap rules;
    rules.insert("lockPlayerFreeEdit", true);
    vm.rules()->selectRuleProfile(saveProfile(vm, "Locked", rules));
    REQUIRE(vm.rules()->freeEditLocked());
    const bool couldUndo = vm.canUndo();
    QVariantMap draft = vm.edits()->newCustomTrait();
    draft.insert("name", "Lucky Charm");
    CHECK(vm.edits()->addCustomFeature(draft) == QStringLiteral("The table's rules do not let players change their sheets by hand."));
    CHECK(vm.edits()->customFeatures().isEmpty());
    CHECK(vm.canUndo() == couldUndo);
}

// ── the active campaign (D1) ─────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("activeCampaign shows the marked campaign's quests, party and last session", "[ui][campaign][active]") {
    CampaignViewModel vm;
    CHECK(vm.activeCampaign().isEmpty());
    const QString a = vm.createCampaign("The Ash Road");
    vm.createCampaign("Sunless Sea");
    vm.addQuest(a, "Find the caravan");
    vm.addQuest(a, "Clear the mine");
    vm.setSelectedId(a);
    const QVariantList quests = vm.selected().value("quests").toList();
    REQUIRE(quests.size() == 2);
    vm.updateQuest(a, quests[1].toMap().value("id").toString(), "Clear the mine", "completed", "");
    vm.addSessionLogEntry(a, "note", "We met the duke");

    vm.setActive(a);
    const QVariantMap card = vm.activeCampaign();
    CHECK(card.value("id").toString() == a);
    CHECK(card.value("name").toString() == QStringLiteral("The Ash Road"));
    CHECK(card.value("marked").toBool());
    CHECK(card.value("activeQuests").toInt() == 1);
    CHECK(card.value("partyCount").toInt() == 0);
    CHECK(card.value("lastEntry").toString() == QStringLiteral("We met the duke"));

    vm.setActive(QString());
    CHECK_FALSE(vm.activeCampaign().value("marked").toBool());
    CHECK_FALSE(vm.activeCampaign().value("name").toString().isEmpty());   // the most recently changed one
}

// ── the Exploration view (D2) ────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("the exploration view lists speeds, senses, languages and stars, and edits them with undo", "[ui][exploration]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    QVariantMap view = vm.exploration();
    const QVariantList speeds = view.value("speeds").toList();
    REQUIRE_FALSE(speeds.isEmpty());
    CHECK(speeds[0].toMap().value("type").toString() == QStringLiteral("walk"));
    CHECK(speeds[0].toMap().value("range").toInt() == 30);
    CHECK(view.contains("languages"));
    CHECK(view.contains("tools"));

    vm.setManualSenses({QVariantMap{{"type", "darkvision"}, {"range", 60}, {"note", ""}}});
    bool dark = false;
    for (const auto& s : vm.exploration().value("senses").toList()) dark = dark || s.toMap().value("type").toString() == QStringLiteral("darkvision");
    CHECK(dark);
    CHECK(vm.exploration().value("manualSenses").toList().size() == 1);
    vm.undo();
    CHECK(vm.exploration().value("manualSenses").toList().isEmpty());

    vm.setManualMovement({QVariantMap{{"type", "fly"}, {"range", 30}}});
    CHECK(vm.exploration().value("speeds").toList().size() == 2);

    const QString featureId = vm.exploration().value("features").toList().first().toMap().value("id").toString();
    vm.toggleExplorationStar(featureId);
    bool starred = false;
    for (const auto& f : vm.exploration().value("features").toList())
        if (f.toMap().value("id").toString() == featureId) starred = f.toMap().value("starred").toBool();
    CHECK(starred);

    REQUIRE(vm.canUndo());
    const int historyBefore = vm.timeline().size();
    vm.setExplorationNotes(QVariantMap{{"scratch", ""}, {"clues", QStringList{"a"}}});
    CHECK(vm.exploration().value("notes").toMap().value("clues").toStringList() == QStringList{"a"});
    // typing notes is not a step in the history, as the other notes: nothing is added to it, and undo, which would take the notes back with
    // the step before them, has nothing left to undo
    CHECK(vm.timeline().size() == historyBefore);
    CHECK_FALSE(vm.canUndo());
    vm.undo();
    CHECK(vm.exploration().value("notes").toMap().value("clues").toStringList() == QStringList{"a"});
}

// ── backup and restore (D3) ──────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

struct BackupSide {
    CharacterViewModel characters;
    CampaignViewModel campaigns;
    BackupViewModel backup;
    BackupSide() {
        backup.setCharacter(&characters);
        backup.setCampaigns(&campaigns);
    }
};

QStringList profileNames(CharacterViewModel& vm) {
    QStringList names;
    for (const auto& p : vm.rules()->ruleProfiles()) names << p.toMap().value("name").toString();
    return names;
}

}   // namespace

TEST_CASE("a backup made here restores everything on a fresh app", "[ui][backup]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("all.grimoire-pack")));
    BackupSide here;
    makeCharacter(here.characters, "Aldric Vale");
    makeCharacter(here.characters, "Brin Ash");
    saveProfile(here.characters, "Our table", {});
    here.campaigns.createCampaign(QStringLiteral("The Ash Road"));
    CHECK(here.backup.exportTo(file).isEmpty());
    CHECK(here.backup.message().contains(QStringLiteral("Backed up 2 characters")));

    BackupSide fresh;
    const QVariantMap review = fresh.backup.review(file);
    INFO(review.value("error").toString().toStdString());
    REQUIRE(review.value("ok").toBool());
    const QVariantList characters = review.value("characters").toList();
    REQUIRE(characters.size() == 2);
    for (const auto& c : characters) CHECK(c.toMap().value("status").toString() == QStringLiteral("new"));
    CHECK(review.value("campaigns").toInt() == 1);
    CHECK(review.value("ruleProfiles").toInt() == 1);

    CHECK(fresh.backup.restore(true).isEmpty());
    CHECK(fresh.characters.kept()->storedCharacters().size() == 2);
    CHECK(fresh.campaigns.campaigns().size() == 1);
    CHECK(profileNames(fresh.characters).contains(QStringLiteral("Our table")));
}

// Audit of 2026-12-07, finding 8: a restore ran the backup's homebrew through the checks for a shared pack, which refuse more than 2,000
// records or 25 MB as a sign of a broken file; a backup has no such limit when written, so a large library could be backed up and not restored.
TEST_CASE("a backup with more homebrew than a shared pack may hold is restored", "[ui][backup]") {
    grimoire::BackupInput in;
    for (int i = 0; i <= 2000; ++i) {
        grimoire::HomebrewRecord r;
        r.type = "playbook";   // a category of the person's own: no builder checks, so the case is about the count alone
        r.id = "bulk_" + std::to_string(i);
        r.name = "Bulk " + std::to_string(i);
        r.json = {{"id", r.id}, {"name", r.name}};
        in.homebrew.push_back(r);
    }
    in.appVersion = "0.1.0";
    in.nowMs = 1700000000000;
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("big.grimoire-pack"));
    {
        QFile out(path);
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write(QByteArray::fromStdString(grimoire::writeBackup(in)));
    }

    BackupSide fresh;
    const QVariantMap review = fresh.backup.review(QUrl::fromLocalFile(path));
    INFO(review.value("error").toString().toStdString());
    REQUIRE(review.value("ok").toBool());
    CHECK(review.value("homebrew").toMap().value("records").toInt() == 2001);
    CHECK(fresh.backup.restore(true).isEmpty());
    HomebrewStore* library = ContentService::instance().library();
    CHECK(library->list("playbook").size() >= 2001);
    for (int i = 0; i <= 2000; ++i) library->remove("playbook", "bulk_" + std::to_string(i));
}

// Decision 7 of 2026-11-25: a character the backup has that is already here is replaced or added as a second copy, the person's choice for
// each; and what a restore added (new characters and copies) can be deleted again, never what was here before.
namespace {
QStringList storedNames(CharacterViewModel& vm) {
    QStringList names;
    for (const QVariant& c : vm.kept()->storedCharacters()) names << c.toMap().value("name").toString();
    return names;
}
}   // namespace

TEST_CASE("each character a backup has that is already here is replaced, or added as a copy, as the person picks", "[ui][backup][decision7]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("both.grimoire-pack")));
    BackupSide here;
    const QString aldric = makeCharacter(here.characters, "Aldric Vale");
    const QString brin = makeCharacter(here.characters, "Brin Ash");
    REQUIRE(here.backup.exportTo(file).isEmpty());

    const QVariantMap review = here.backup.review(file);
    REQUIRE(review.value("ok").toBool());
    for (const QVariant& c : review.value("characters").toList()) CHECK(c.toMap().value("status").toString().startsWith(QStringLiteral("replaces")));
    CHECK(here.backup.restore(true, QVariantMap{{aldric, QStringLiteral("copy")}, {brin, QStringLiteral("replace")}}).isEmpty());
    const QStringList names = storedNames(here.characters);
    CHECK(names.size() == 3);
    CHECK(names.count(QStringLiteral("Aldric Vale")) == 1);
    CHECK(names.count(QStringLiteral("Aldric Vale (copy)")) == 1);   // a second character, its own id
    CHECK(names.count(QStringLiteral("Brin Ash")) == 1);   // replaced in place
    CHECK(here.backup.message().contains(QStringLiteral("1 copy")));
}

TEST_CASE("a copy of a character whose name already says copy is not called a copy twice", "[ui][backup][decision7]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("copy.grimoire-pack")));
    BackupSide here;
    const QString id = makeCharacter(here.characters, "Brin Ash (copy)");
    REQUIRE(here.backup.exportTo(file).isEmpty());
    REQUIRE(here.backup.review(file).value("ok").toBool());
    CHECK(here.backup.restore(true, QVariantMap{{id, QStringLiteral("copy")}}).isEmpty());
    CHECK(storedNames(here.characters) == QStringList{QStringLiteral("Brin Ash (copy)"), QStringLiteral("Brin Ash (copy)")});   // as the phone does
}

TEST_CASE("what a restore added can be deleted again, and what was here before stays", "[ui][backup][decision7]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("added.grimoire-pack")));
    BackupSide there;
    const QString onlyInBackup = makeCharacter(there.characters, "Only In The Backup");
    const QString shared = makeCharacter(there.characters, "Here And There");
    REQUIRE(there.backup.exportTo(file).isEmpty());
    there.characters.kept()->deleteStored(onlyInBackup);   // the backup has it, this app no longer does
    REQUIRE(storedNames(there.characters) == QStringList{QStringLiteral("Here And There")});

    REQUIRE(there.backup.review(file).value("ok").toBool());
    CHECK(there.backup.restore(true, QVariantMap{{shared, QStringLiteral("copy")}}).isEmpty());
    CHECK(storedNames(there.characters).size() == 3);
    CHECK(there.backup.restoredAdditions() == 2);   // the one that was not here, and the copy

    CHECK(there.backup.deleteRestoredAdditions().isEmpty());
    CHECK(storedNames(there.characters) == QStringList{QStringLiteral("Here And There")});   // never what was here before
    CHECK(there.backup.restoredAdditions() == 0);
}

TEST_CASE("restore names a character that was changed after the backup", "[ui][backup]") {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("old.grimoire-pack"));
    BackupSide here;
    const QString changed = makeCharacter(here.characters, "Aldric Vale");
    REQUIRE(here.backup.exportTo(QUrl::fromLocalFile(path)).isEmpty());
    // the backup as if made ten minutes ago: the kept character has been saved since
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    OrderedJson pack = OrderedJson::parse(f.readAll().toStdString());
    f.close();
    pack["createdAt"] = pack["createdAt"].get<int64_t>() - 600000;
    REQUIRE(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
    f.write(QByteArray::fromStdString(pack.dump()));
    f.close();

    const QVariantMap review = here.backup.review(QUrl::fromLocalFile(path));
    REQUIRE(review.value("ok").toBool());
    const QVariantMap row = review.value("characters").toList().first().toMap();
    CHECK(row.value("id").toString() == changed);
    CHECK(row.value("status").toString() == QStringLiteral("replaces_newer"));
}

TEST_CASE("a content pack or a broken file is refused at review and nothing is written", "[ui][backup]") {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("pack.grimoire-pack"));
    QFile f(path);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(R"({"formatVersion":1,"packType":"content-pack","characters":[],"homebrew":{}})");
    f.close();
    BackupSide side;
    const QVariantMap review = side.backup.review(QUrl::fromLocalFile(path));
    CHECK_FALSE(review.value("ok").toBool());
    CHECK(review.value("error").toString().startsWith(QStringLiteral("This file is a content pack")));
    CHECK_FALSE(side.backup.restore(true).isEmpty());
    CHECK(side.characters.kept()->storedCharacters().isEmpty());
}

TEST_CASE("the exploration view lists the languages and tools a character was granted, not only the ones written down", "[ui][exploration]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createSampleCharacter().isEmpty());   // a Human Acolyte: its languages are choices still to make
    // the Human's one extra language (the Acolyte's two are another choice)
    QString languageChoice;
    for (const auto& c : vm.progression()->pendingChoices()) {
        const QVariantMap choice = c.toMap();
        if (choice.value("kind").toString() == QStringLiteral("language") && choice.value("count").toInt() == 1) languageChoice = choice.value("id").toString();
    }
    REQUIRE_FALSE(languageChoice.isEmpty());
    vm.progression()->resolvePending(languageChoice, QStringLiteral("language"), {QStringLiteral("elvish")}, {});
    CHECK(vm.exploration().value("languages").toStringList().contains(QStringLiteral("Elvish")));
}

TEST_CASE("a restore over the open character is what stays, through the next edit", "[ui][backup]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("open.grimoire-pack")));
    BackupSide side;
    const QString id = makeCharacter(side.characters, "Aldric Vale");   // and it is the open one
    REQUIRE(side.backup.exportTo(file).isEmpty());
    side.characters.setNote(QStringLiteral("backstory"), QStringLiteral("written after the backup"));
    REQUIRE(side.backup.review(file).value("ok").toBool());
    REQUIRE(side.backup.restore(true).isEmpty());
    CHECK(side.characters.notes().value("backstory").toString().isEmpty());   // the sheet shows the restored copy
    side.characters.setNote(QStringLiteral("sessionNotes"), QStringLiteral("a later edit"));   // and an edit keeps it
    const QString other = makeCharacter(side.characters, "Someone Else");
    side.characters.openStored(id);
    CHECK(side.characters.notes().value("backstory").toString().isEmpty());
    CHECK(side.characters.notes().value("sessionNotes").toString() == QStringLiteral("a later edit"));
    (void)other;
}

TEST_CASE("the restore review counts the homebrew in use that it would replace", "[ui][backup]") {
    QTemporaryDir dir;
    // the characters a record is used by are read from the store: one file for both
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", dir.filePath(QStringLiteral("characters.db")).toUtf8());
    {
        auto* library = ContentService::instance().library();
        REQUIRE(library != nullptr);
        library->save("feat", OrderedJson{{"id", "storm_drake"},
                                          {"name", "Storm Drake"},
                                          {"description", "here"},
                                          {"feature",
                                           {{"id", "storm_drake_f"},
                                            {"name", "Storm Drake"},
                                            {"description", "here"},
                                            {"source", {{"kind", "feat"}, {"refId", "storm_drake"}}},
                                            {"level", nullptr},
                                            {"effects", OrderedJson::array()},
                                            {"actions", OrderedJson::array()},
                                            {"choices", OrderedJson::array()},
                                            {"passive", true}}}});
        ContentService::instance().reloadHomebrew();
        BackupSide side;
        makeCharacter(side.characters, "storm_drake");   // a character whose text names the record
        // a backup holding a different Storm Drake
        const QString path = dir.filePath(QStringLiteral("drake.grimoire-pack"));
        QFile f(path);
        REQUIRE(f.open(QIODevice::WriteOnly));
        f.write(R"({"formatVersion":1,"packType":"backup","createdAt":1,"appVersion":"1","deviceId":null,"characters":[],
                    "homebrew":{"feats":[{"id":"storm_drake","name":"Storm Drake","description":"from the backup","feature":{"id":"storm_drake_f","name":"Storm Drake","description":"from the backup","source":{"kind":"feat","refId":"storm_drake"},"level":null,"effects":[],"actions":[],"choices":[],"passive":true}}]}})");
        f.close();
        const QVariantMap review = side.backup.review(QUrl::fromLocalFile(path));
        INFO(review.value("error").toString().toStdString());
        REQUIRE(review.value("ok").toBool());
        CHECK(review.value("homebrew").toMap().value("conflicts").toInt() == 1);
        CHECK(review.value("homebrew").toMap().value("inUse").toInt() == 1);
        side.backup.cancel();
        library->remove("feat", "storm_drake");
        ContentService::instance().reloadHomebrew();
    }
}

TEST_CASE("a restored rule profile with a name of the wrong type is kept under its id, never a crash", "[ui][backup]") {
    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("odd.grimoire-pack"));
    QFile f(path);
    REQUIRE(f.open(QIODevice::WriteOnly));
    f.write(R"({"formatVersion":1,"packType":"backup","createdAt":1,"appVersion":"1","deviceId":null,"characters":[],"homebrew":{},
                "desktop":{"formatVersion":1,"campaigns":null,"ruleProfiles":[{"id":"profile_odd","name":7,"baseRulesetId":false,"rules":{}}],"genericDefinitions":[]}})");
    f.close();
    BackupSide side;
    REQUIRE(side.backup.review(QUrl::fromLocalFile(path)).value("ok").toBool());
    CHECK(side.backup.restore(true).isEmpty());
}

// ── another skill or tool added by hand in the Builder (D9) ──────────────────────────────────────────────────────────────────────

namespace {

bool trainedIn(CharacterViewModel& vm, const char* skill) {
    for (const auto& s : vm.skills())
        if (s.toMap().value("id").toString() == QLatin1String(skill)) return s.toMap().value("trained").toBool();
    return false;
}

QVariantMap extraSkill(CharacterViewModel& vm, const char* skill, const char* name) {
    QVariantMap t = vm.edits()->newCustomTrait();
    t.insert("name", name);
    t.insert("effectKind", "skill_proficiency");
    t.insert("skillTarget", skill);
    return t;
}

}   // namespace

TEST_CASE("an extra skill added in the Builder is kept with the character", "[ui][custom-feature][builder]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->beginDraft(spec()).isEmpty());
    REQUIRE_FALSE(trainedIn(vm, "stealth"));
    CHECK(vm.edits()->addCustomFeature(extraSkill(vm, "stealth", "Extra skill: Stealth")).isEmpty());
    CHECK(trainedIn(vm, "stealth"));
    REQUIRE(vm.creation()->commitDraft().isEmpty());
    const QString id = vm.currentId();
    makeCharacter(vm, "Someone Else");
    vm.openStored(id);
    REQUIRE(vm.edits()->customFeatures().size() == 1);
    CHECK(vm.edits()->customFeatures().first().toMap().value("name").toString() == QStringLiteral("Extra skill: Stealth"));
    CHECK(trainedIn(vm, "stealth"));
}

TEST_CASE("an extra tool added in the Builder shows in the character's tools", "[ui][custom-feature][builder]") {
    CharacterViewModel vm;
    REQUIRE(vm.creation()->beginDraft(spec()).isEmpty());
    QVariantMap t = vm.edits()->newCustomTrait();
    t.insert("name", "Extra tool: Thieves' tools");
    t.insert("effectKind", "tool_proficiency");
    t.insert("toolName", "Thieves' tools");
    CHECK(vm.edits()->addCustomFeature(t).isEmpty());
    bool found = false;
    for (const QString& tool : vm.exploration().value("tools").toStringList()) found = found || tool.contains(QStringLiteral("Thieves"), Qt::CaseInsensitive);
    CHECK(found);
}

TEST_CASE("an extra skill in the Builder is refused while the table locks free editing", "[ui][custom-feature][builder]") {
    CharacterViewModel vm;
    QVariantMap rules;
    rules.insert("lockPlayerFreeEdit", true);
    QVariantMap v = spec();
    v.insert("ruleProfileId", saveProfile(vm, "Locked", rules));
    REQUIRE(vm.creation()->beginDraft(v).isEmpty());
    CHECK(vm.edits()->addCustomFeature(extraSkill(vm, "stealth", "Extra skill: Stealth")) ==
          QStringLiteral("The table's rules do not let players change their sheets by hand."));
    CHECK(vm.edits()->customFeatures().isEmpty());
}

// ── prepared fights (D6) ─────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a fight is prepared, edited, listed and exported", "[ui][prepared-fight]") {
    CampaignViewModel vm;
    const QString camp = vm.createCampaign(QStringLiteral("The Ash Road"));
    vm.setSelectedId(camp);
    CHECK_FALSE(vm.findMonsters(QStringLiteral("gob"), QStringLiteral("dnd5e-2014")).isEmpty());

    const QString id =
        vm.prepareEncounter(camp, QStringLiteral("Ambush"), QStringLiteral("At the bridge"), {QVariantMap{{"monsterId", "goblin"}, {"count", 3}}});
    REQUIRE_FALSE(id.isEmpty());
    const QVariantList fights = vm.selected().value("encounters").toList();
    REQUIRE(fights.size() == 1);
    const QVariantMap row = fights.first().toMap();
    CHECK(row.value("prepared").toBool());
    CHECK(row.value("notes").toString() == QStringLiteral("At the bridge"));
    CHECK(row.value("combatants").toInt() == 3);

    QVariantList monsters = vm.encounterMonsters(camp, id);
    REQUIRE(monsters.size() == 1);
    CHECK(monsters[0].toMap().value("monsterId").toString() == QStringLiteral("goblin"));
    CHECK(monsters[0].toMap().value("name").toString() == QStringLiteral("Goblin"));
    CHECK(monsters[0].toMap().value("count").toInt() == 3);
    CHECK(monsters[0].toMap().value("installed").toBool());

    CHECK(vm.updatePreparedEncounter(camp, id, QStringLiteral("Ambush"), QString(),
                                     {QVariantMap{{"monsterId", "goblin"}, {"count", 1}}, QVariantMap{{"monsterId", "wolf"}, {"count", 2}}})
              .isEmpty());
    CHECK(vm.selected().value("encounters").toList().first().toMap().value("combatants").toInt() == 3);
    CHECK(vm.encounterMonsters(camp, id).size() == 2);

    QTemporaryDir dir;
    const QString path = dir.filePath(QStringLiteral("ambush.json"));
    CHECK(vm.exportEncounter(camp, id, QUrl::fromLocalFile(path)).isEmpty());
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const OrderedJson file = OrderedJson::parse(f.readAll().toStdString());
    CHECK(file["format"] == "grimoire-prepared-encounter");
    CHECK(file["encounter"]["combatants"].size() == 2);

    CHECK(vm.prepareEncounter(camp, QStringLiteral("Empty"), QString(), {}).isEmpty());   // no monsters: refused
}

TEST_CASE("a failed export says why on the page", "[ui][prepared-fight]") {
    CampaignViewModel vm;
    const QString camp = vm.createCampaign(QStringLiteral("The Ash Road"));
    const QString id = vm.prepareEncounter(camp, QStringLiteral("Ambush"), QString(), {QVariantMap{{"monsterId", "goblin"}, {"count", 1}}});
    REQUIRE_FALSE(id.isEmpty());
    const QString why = vm.exportEncounter(camp, id, QUrl::fromLocalFile(QStringLiteral("Z:/no/such/folder/ambush.json")));
    CHECK_FALSE(why.isEmpty());
    CHECK(vm.message() == why);
}

// ── campaign package rules in choices, the Builder and level-up (cleanup item 5) ─────────────────────────────────────────────────

namespace {
// a package that carries Magic Missile and the Rogue class, blocked by a campaign
struct BlockedPackage {
    QTemporaryDir dir;
    EnvFor campaignsFile{"GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8()};
    BlockedPackage() {
        ContentService::instance().library()->recordInstalledPackage(
            "pkg_arcana", "Arcana Pack",
            OrderedJson::array({OrderedJson{{"type", "spell"}, {"id", "magic_missile"}, {"included", "selected"}},
                                OrderedJson{{"type", "class"}, {"id", "rogue"}, {"included", "selected"}}}),
            "1.0.0", "me");
    }
    ~BlockedPackage() { ContentService::instance().library()->removeInstalledPackage("pkg_arcana"); }
};
QVariantMap wizardSpec() {
    QVariantMap v = spec();
    v.insert("name", "Package Wizard");
    v.insert("classId", "wizard");
    return v;
}
QStringList logOf(CampaignViewModel& campaigns, const QString& campaign) {
    campaigns.setSelectedId(campaign);
    QStringList lines;
    for (const QVariant& e : campaigns.selected().value("sessionLog").toList()) lines << e.toMap().value("text").toString();
    return lines;
}
QVariantMap optionIn(CharacterViewModel& vm, const QString& optionId, QString* choiceId = nullptr) {
    for (const auto& c : vm.progression()->pendingChoices()) {
        for (const auto& o : c.toMap().value("options").toList()) {
            if (o.toMap().value("id").toString() != optionId) continue;
            if (choiceId) *choiceId = c.toMap().value("id").toString();
            return o.toMap();
        }
    }
    return {};
}
}   // namespace

// The person's decision of 2026-11-25 (decision 8): content a campaign's package rules do not allow is shown as not allowed, can still be taken,
// and the campaign is told in its session log.
TEST_CASE("a pending choice marks the options the character's campaign does not allow, takes one anyway, and tells the campaign", "[ui][packages][cleanup5]") {
    BlockedPackage pack;
    CharacterViewModel vm;
    REQUIRE(vm.creation()->createNew(wizardSpec()).isEmpty());
    CampaignViewModel campaigns;
    vm.setCampaigns(&campaigns);
    const QString campaign = campaigns.createCampaign(QStringLiteral("Strict table"));
    campaigns.addMember(campaign, vm.currentId());
    campaigns.setRules(campaign, QVariantMap{{"bannedPackIds", QStringList{"pkg_arcana"}}});
    const QString id = vm.currentId();   // opened again, as after the DM changed the rules
    makeCharacter(vm, "Someone Else");
    vm.openStored(id);
    QString choiceId;
    const QVariantMap option = optionIn(vm, QStringLiteral("magic_missile"), &choiceId);
    REQUIRE_FALSE(option.isEmpty());
    CHECK(option.value("campaignRefusal").toString().contains(QStringLiteral("Strict table")));   // shown as not allowed
    CHECK_FALSE(optionIn(vm, QStringLiteral("shield")).contains("campaignRefusal"));
    vm.progression()->resolvePending(choiceId, QStringLiteral("spell"), {QStringLiteral("magic_missile")}, {});
    CHECK(optionIn(vm, QStringLiteral("magic_missile")).isEmpty());   // taken
    CHECK(vm.message().contains(QStringLiteral("Strict table")));   // and the person is told
    const QStringList log = logOf(campaigns, campaign);
    REQUIRE(log.size() == 1);
    CHECK(log.first() == QStringLiteral("Package Wizard took Magic Missile, which this campaign's package rules do not allow."));
}

TEST_CASE("a draft made for a campaign shows its rule", "[ui][packages][cleanup5]") {
    BlockedPackage pack;
    CampaignViewModel campaigns;
    const QString campaign = campaigns.createCampaign(QStringLiteral("Strict table"));
    campaigns.setRules(campaign, QVariantMap{{"bannedPackIds", QStringList{"pkg_arcana"}}});
    CharacterViewModel vm;
    REQUIRE(vm.creation()->beginDraft(wizardSpec()).isEmpty());
    CHECK_FALSE(optionIn(vm, QStringLiteral("magic_missile")).contains("campaignRefusal"));   // made for no campaign
    vm.creation()->setCreationCampaign(campaign);
    CHECK(optionIn(vm, QStringLiteral("magic_missile")).contains("campaignRefusal"));
}

TEST_CASE("a level in a class the campaign does not allow is taken, and the campaign told", "[ui][packages][cleanup5]") {
    BlockedPackage pack;
    CharacterViewModel vm;
    QVariantMap v = spec();
    v.insert("stats", QVariantMap{{"str", 15}, {"dex", 15}, {"con", 14}, {"int", 10}, {"wis", 10}, {"cha", 8}});
    REQUIRE(vm.creation()->createNew(v).isEmpty());
    CampaignViewModel campaigns;
    vm.setCampaigns(&campaigns);
    const QString campaign = campaigns.createCampaign(QStringLiteral("Strict table"));
    campaigns.addMember(campaign, vm.currentId());
    campaigns.setRules(campaign, QVariantMap{{"bannedPackIds", QStringList{"pkg_arcana"}}});
    const QVariantMap preview = vm.progression()->previewLevelUp(QStringLiteral("rogue"), 0, false);   // the preview says so, and does not stop it
    CHECK(preview.value("ok").toBool());
    CHECK(preview.value("campaignNotice").toString().contains(QStringLiteral("Strict table")));
    const QString before = vm.subtitle();
    vm.progression()->levelUp(QStringLiteral("rogue"), 0);
    CHECK(vm.subtitle() != before);
    CHECK(vm.message().contains(QStringLiteral("Strict table")));
    CHECK(logOf(campaigns, campaign).size() == 1);
}

TEST_CASE("an item, a spell and a feat a campaign does not allow are added, and each is told to the campaign", "[ui][packages][cleanup5]") {
    ContentService::instance().library()->save("feat", OrderedJson{{"id", "hb_odd_feat"},
                                                                   {"name", "Odd Feat"},
                                                                   {"rulesetId", "dnd5e-2014"},
                                                                   {"feature", {{"id", "hb_odd_feat"}, {"name", "Odd Feat"}, {"description", "Odd."}}}});
    ContentService::instance().reloadHomebrew();
    ContentService::instance().library()->recordInstalledPackage(
        "pkg_odd", "Odd Pack",
        OrderedJson::array({OrderedJson{{"type", "item"}, {"id", "dagger"}, {"included", "selected"}},
                            OrderedJson{{"type", "spell"}, {"id", "shield"}, {"included", "selected"}},
                            OrderedJson{{"type", "feat"}, {"id", "hb_odd_feat"}, {"included", "selected"}}}),
        "1.0.0", "me");
    {
        QTemporaryDir dir;
        const EnvFor campaignsFile("GRIMOIRE_CAMPAIGNS_FILE", (dir.path() + QStringLiteral("/campaigns.json")).toUtf8());
        const EnvFor charactersFile("GRIMOIRE_CHARACTER_DB", (dir.path() + QStringLiteral("/characters.db")).toUtf8());   // one store the two share
        CharacterViewModel vm;
        REQUIRE(vm.creation()->createNew(wizardSpec()).isEmpty());
        CampaignViewModel campaigns;
        vm.setCampaigns(&campaigns);
        const QString campaign = campaigns.createCampaign(QStringLiteral("Strict table"));
        campaigns.addMember(campaign, vm.currentId());
        campaigns.setRules(campaign, QVariantMap{{"bannedPackIds", QStringList{"pkg_odd"}}});
        vm.bag()->addItem(QStringLiteral("dagger"));
        CHECK(vm.message().contains(QStringLiteral("Strict table")));
        CHECK(vm.spells()->addSpell(QStringLiteral("shield")).isEmpty());   // added: not an error
        CHECK(vm.message().contains(QStringLiteral("Strict table")));
        const QString featAnswer = vm.progression()->addFeat(QStringLiteral("hb_odd_feat"), QString(), QVariantMap());
        INFO(featAnswer.toStdString());
        CHECK(featAnswer.isEmpty());
        CHECK(vm.message().contains(QStringLiteral("Strict table")));
        const QStringList log = logOf(campaigns, campaign);
        CHECK(log.size() == 3);
        CHECK(log.filter(QStringLiteral("Dagger")).size() == 1);
        CHECK(log.filter(QStringLiteral("Shield")).size() == 1);
        CHECK(log.filter(QStringLiteral("Odd Feat")).size() == 1);
        // and the party says what the member holds that the campaign does not allow
        campaigns.setSelectedId(campaign);
        QString held;
        for (const QVariant& m : campaigns.selected().value("party").toList())
            if (m.toMap().value("id").toString() == vm.currentId()) held = m.toMap().value("notAllowed").toString();
        CHECK(held.contains(QStringLiteral("Dagger")));
        CHECK(held.contains(QStringLiteral("Shield")));
        campaigns.deleteCampaign(campaign);
    }
    ContentService::instance().library()->removeInstalledPackage("pkg_odd");
    ContentService::instance().library()->remove("feat", "hb_odd_feat");
    ContentService::instance().reloadHomebrew();
}

TEST_CASE("joining with a character the room's campaign does not fully allow tells the player", "[ui][packages][cleanup5]") {
    ContentService::instance().library()->recordInstalledPackage(
        "pkg_daggers", "Dagger Pack", OrderedJson::array({OrderedJson{{"type", "item"}, {"id", "dagger"}, {"included", "selected"}}}), "1.0.0", "me");
    {
        CharacterViewModel vm;
        const QString id = makeCharacter(vm, "Dagger Hand");
        vm.bag()->addItem(QStringLiteral("dagger"));
        const QVariantMap policy{{"campaignId", "c9"},
                                 {"name", "Ash Road"},
                                 {"bannedPackIds", QStringList{"pkg_daggers"}},
                                 {"bannedSubclassIds", QStringList{}},
                                 {"requiredPacks", QStringList{}}};
        const QVariantList issues = vm.kept()->roomPolicyIssues(id, policy);
        REQUIRE(issues.size() == 1);
        CHECK(issues[0].toMap().value("id").toString() == QStringLiteral("dagger"));
        CHECK(issues[0].toMap().value("name").toString() == QStringLiteral("Dagger"));
        CHECK(issues[0].toMap().value("why").toString().contains(QStringLiteral("Ash Road")));
        CHECK(vm.kept()->roomPolicyIssues(id, QVariantMap{}).isEmpty());   // no campaign linked to the room
    }
    ContentService::instance().library()->removeInstalledPackage("pkg_daggers");
}

// ── giving a resource to another kept character (engine gaps, Task 5) ──────────────────────────────────────────────────────────

namespace {

QString giftablePool(CharacterViewModel& vm) {
    for (const QVariant& row : vm.play()->resourcePools()) {
        if (row.toMap().value("giftable").toBool()) return row.toMap().value("id").toString();
    }
    return QString();
}

int poolCurrent(CharacterViewModel& vm, const QString& id) {
    for (const QVariant& row : vm.play()->resourcePools()) {
        if (row.toMap().value("id").toString() == id) return row.toMap().value("current").toInt();
    }
    return -1;
}

}   // namespace

TEST_CASE("a giftable pool gives uses to another kept character, who uses them or gives them back", "[ui][gifts]") {
    CharacterViewModel vm;
    const QString fighter = makeCharacter(vm, "Brom");
    const QString bard = makeCharacter(vm, "Lyra");
    QVariantMap trait = vm.edits()->newCustomTrait();
    trait["name"] = "Inspire";
    trait["effectKind"] = "resource_ability";
    trait["uses"] = "3";
    trait["canGive"] = true;
    trait["giftLabel"] = "Inspiration die";
    REQUIRE(vm.edits()->addCustomFeature(trait).isEmpty());
    const QString pool = giftablePool(vm);
    REQUIRE_FALSE(pool.isEmpty());

    // the others to give to: never oneself
    bool offered = false;
    for (const QVariant& r : vm.play()->giftReceivers()) {
        CHECK(r.toMap().value("id").toString() != bard);
        offered = offered || r.toMap().value("id").toString() == fighter;
    }
    CHECK(offered);

    CHECK_FALSE(vm.play()->giveResource(fighter, pool, 9).isEmpty());   // more than is left: refused, nothing changes
    CHECK(poolCurrent(vm, pool) == 3);
    REQUIRE(vm.play()->giveResource(fighter, pool, 2).isEmpty());
    CHECK(poolCurrent(vm, pool) == 1);

    vm.openStored(fighter);
    REQUIRE(vm.play()->receivedGifts().size() == 1);
    const QVariantMap gift = vm.play()->receivedGifts().at(0).toMap();
    CHECK(gift.value("label").toString() == QStringLiteral("Inspiration die"));
    CHECK(gift.value("fromName").toString() == QStringLiteral("Lyra"));
    CHECK(gift.value("uses").toInt() == 2);
    vm.play()->useGift(gift.value("id").toString());
    CHECK(vm.play()->receivedGifts().at(0).toMap().value("uses").toInt() == 1);
    REQUIRE(vm.play()->returnGift(gift.value("id").toString()).isEmpty());
    CHECK(vm.play()->receivedGifts().isEmpty());

    vm.openStored(bard);
    CHECK(poolCurrent(vm, giftablePool(vm)) == 2);   // one was used, one came back
}

TEST_CASE("an Undo after a gift cannot bring the given uses back", "[ui][gifts]") {
    CharacterViewModel vm;
    const QString fighter = makeCharacter(vm, "Brom");
    makeCharacter(vm, "Lyra");
    QVariantMap trait = vm.edits()->newCustomTrait();
    trait["name"] = "Inspire";
    trait["effectKind"] = "resource_ability";
    trait["uses"] = "3";
    trait["canGive"] = true;
    REQUIRE(vm.edits()->addCustomFeature(trait).isEmpty());
    const QString pool = giftablePool(vm);
    vm.play()->setCustomResource(pool, 2);   // one spent by hand: a step in the history
    REQUIRE(poolCurrent(vm, pool) == 2);
    REQUIRE(vm.play()->giveResource(fighter, pool, 2).isEmpty());
    REQUIRE(poolCurrent(vm, pool) == 0);
    CHECK_FALSE(vm.canUndo());
    vm.undo();
    CHECK(poolCurrent(vm, pool) == 0);   // still given away: nothing came back
}

TEST_CASE("a step that changes nothing leaves no undo entry, even for a character that does not yet remember its packs", "[ui][undo][diagnostics]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    REQUIRE_FALSE(vm.canUndo());
    vm.play()->addTempHp(0);   // done, and nothing changes
    CHECK_FALSE(vm.canUndo());
}

TEST_CASE("under a table's lock a DM's ruling can be removed and the player's own hand-added feature cannot", "[ui][dm-ruling]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    QVariantMap dm = vm.edits()->newCustomTrait(), own = vm.edits()->newCustomTrait();
    dm["name"] = QStringLiteral("Altar");
    own["name"] = QStringLiteral("Lucky Charm");
    REQUIRE(vm.edits()->addCustomFeature(own).isEmpty());
    REQUIRE(vm.edits()->addRuling(dm, QStringLiteral("permanent"), 0).isEmpty());   // a ruling is not stopped by the lock either
    REQUIRE(vm.edits()->customFeatures().size() == 2);
    QVariantMap rules;
    rules.insert("lockPlayerFreeEdit", true);
    vm.rules()->selectRuleProfile(saveProfile(vm, "Locked", rules));
    REQUIRE(vm.rules()->freeEditLocked());
    QString dmId, ownId;
    for (const QVariant& f : vm.edits()->customFeatures()) (f.toMap().value("dm").toBool() ? dmId : ownId) = f.toMap().value("id").toString();
    CHECK_FALSE(vm.edits()->removeCustomFeature(ownId).isEmpty());   // refused
    CHECK(vm.edits()->removeCustomFeature(dmId).isEmpty());
    CHECK(vm.edits()->customFeatures().size() == 1);
}

TEST_CASE("a character open in two view models stays one character: what one saves, the other shows and builds on", "[ui][store]") {
    QTemporaryDir dir;
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", (dir.path() + QStringLiteral("/characters.db")).toUtf8());
    {
        CharacterViewModel sheet;
        REQUIRE(sheet.creation()->createNew(fighterSpec(3)).isEmpty());
        const int full = sheet.hp();
        CharacterViewModel joined;   // the copy that joins a room with it: the same character
        joined.openStored(sheet.currentId());
        REQUIRE(joined.loaded());
        joined.play()->damage(4, QString());   // the DM's damage, applied and saved by that copy
        CHECK(sheet.hp() == full - 4);
        sheet.play()->damage(1, QString());   // the sheet's next change builds on it, and does not put the old hit points back
        CHECK(joined.hp() == full - 5);
        CharacterViewModel reopened;
        reopened.openLast();
        CHECK(reopened.hp() == full - 5);
    }
}

// Audit of 2026-12-07, finding 17: the Live play page and the Homebrew page each make a view model of their own, and each opened the most recent
// character: Homebrew > Rule profiles > "Select" changed that hidden character's rules, and every save made all three reload. Only the sheet opens it.
TEST_CASE("a view model opens no character until it is asked to open the most recent one", "[ui][store]") {
    QTemporaryDir dir;
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", (dir.path() + QStringLiteral("/characters.db")).toUtf8());
    CharacterViewModel sheet;
    const QString kept = makeCharacter(sheet, "Kept");
    CharacterViewModel other;   // the Homebrew page's, the Live play page's
    CHECK_FALSE(other.loaded());
    other.openLast();   // what the sheet does when the app starts
    REQUIRE(other.loaded());
    CHECK(other.currentId() == kept);
}

// Audit of 2026-12-07, finding 17 (c): a gift saves its receiver from the giver's sheet; a copy of the receiver open elsewhere was not told, and its next
// save put the receiver back without the gift, while the giver's uses stayed spent.
TEST_CASE("a gift reaches a copy of its receiver that is open elsewhere", "[ui][gifts][store]") {
    QTemporaryDir dir;
    const EnvFor envRestore("GRIMOIRE_CHARACTER_DB", (dir.path() + QStringLiteral("/characters.db")).toUtf8());
    CharacterViewModel sheet;
    const QString fighter = makeCharacter(sheet, "Brom");
    makeCharacter(sheet, "Lyra");
    QVariantMap trait = sheet.edits()->newCustomTrait();
    trait["name"] = "Inspire";
    trait["effectKind"] = "resource_ability";
    trait["uses"] = "3";
    trait["canGive"] = true;
    REQUIRE(sheet.edits()->addCustomFeature(trait).isEmpty());
    CharacterViewModel joined;   // the receiver, open on the Live play page
    joined.openStored(fighter);
    REQUIRE(joined.loaded());
    REQUIRE(sheet.play()->giveResource(fighter, giftablePool(sheet), 2).isEmpty());
    CHECK(joined.play()->receivedGifts().size() == 1);   // it took the gift
    joined.play()->damage(1, QString());   // and its next save keeps it
    CharacterViewModel reopened;
    reopened.openStored(fighter);
    CHECK(reopened.play()->receivedGifts().size() == 1);
}

TEST_CASE("a campaigns file that cannot be read is put aside and said, not written over by the next save", "[ui][campaigns]") {
    QTemporaryDir dir;
    const QString path = dir.path() + QStringLiteral("/campaigns.json");
    {
        QFile cut(path);
        REQUIRE(cut.open(QIODevice::WriteOnly));
        cut.write("{\"campaigns\": [ {\"id\": \"c1\", \"name\": \"The Ash Ro");   // what a crash in the middle of a write leaves
    }
    const EnvFor envRestore("GRIMOIRE_CAMPAIGNS_FILE", path.toUtf8());
    {
        CampaignViewModel vm;
        CHECK(vm.message().contains(QStringLiteral("put aside")));
        QFile aside(path + QStringLiteral(".damaged"));
        REQUIRE(aside.open(QIODevice::ReadOnly));
        CHECK(aside.readAll().contains("The Ash Ro"));   // the only copy of what was there is still on the disk
    }
}

// backlog "a monster's average hit points are worked out in QML": the editor asks the engine, so spaces and capitals work
TEST_CASE("a monster's average hit points come from its hit dice as typed", "[ui][homebrew][monster]") {
    HomebrewViewModel vm;
    CHECK(vm.diceAverage(QStringLiteral("2d8+2")) == 11);
    CHECK(vm.diceAverage(QStringLiteral("10d10 + 20")) == 75);
    CHECK(vm.diceAverage(QStringLiteral("10D10+20")) == 75);
    CHECK(vm.diceAverage(QStringLiteral("3d6-1")) == 9);
    CHECK(vm.diceAverage(QStringLiteral("a lot")) == -1);   // not dice: the average is left as it is
}

// backlog "small faults in the room code": the character set aside while a draft is open missed a save made to it elsewhere, so closing the draft
// brought back the old copy, and the next save would have put it over the change
TEST_CASE("a character set aside for a draft takes a change saved to it elsewhere", "[ui][builder][draft]") {
    // two copies of the app's view of one store: a file both open (the tests' usual store is in memory, one per view model)
    QTemporaryDir dir;
    EnvFor characterDb("GRIMOIRE_CHARACTER_DB", (dir.path() + QStringLiteral("/shared.db")).toUtf8());
    CharacterViewModel vm;
    const QString keeper = makeCharacter(vm, "Kept While Drafting");
    QVariantMap v = spec();
    v.insert("name", "Drafted Meanwhile");
    REQUIRE(vm.creation()->beginDraft(v).isEmpty());

    CharacterViewModel other;
    other.openStored(keeper);
    const int before = other.hp();
    other.play()->damageForm(2, QString(), false);
    REQUIRE(other.hp() == before - 2);

    vm.creation()->discardDraft();
    CHECK(vm.name() == QStringLiteral("Kept While Drafting"));
    CHECK(vm.hp() == before - 2);
}

// backlog 3/06: the pages read the abilities, the standard array and the highest level from the ruleset; an editor with no ruleset in reach reads
// the default ruleset's, never an empty list
TEST_CASE("the pages are given a ruleset's abilities, standard array and highest level, and the default ruleset's when they name none",
          "[ui][ruleset][mig019]") {
    const RulesetService& rulesets = RulesetService::instance();
    const QStringList six = {"str", "dex", "con", "int", "wis", "cha"};
    CHECK(rulesets.abilities(QStringLiteral("dnd5e-2024")) == six);
    CHECK(rulesets.standardArray(QStringLiteral("dnd5e-2014")) == QVariantList({15, 14, 13, 12, 10, 8}));
    CHECK(rulesets.maxLevel(QStringLiteral("dnd5e-2014")) == 20);
    CHECK(rulesets.abilities(QString()) == rulesets.abilities(rulesets.defaultId()));
    CHECK(rulesets.maxLevel(QStringLiteral("no-such-ruleset")) == rulesets.maxLevel(rulesets.defaultId()));
    CHECK_FALSE(rulesets.abilities(QString()).isEmpty());
}

// ── what cannot be kept is said (audit of 2026-12-24, 4, 8 and 10) ────────────────────────────────────────────────────────────────────

namespace {

// makes the database refuse one kind of write from now on, as a full disk does: at once, and with an error
void refuse(const QString& database, const char* write) {
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(database.toUtf8().constData(), &db) == SQLITE_OK);
    const std::string sql = std::string("CREATE TRIGGER refused BEFORE ") + write + " BEGIN SELECT RAISE(ABORT, 'disk full'); END";
    CHECK(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_close(db);
}

}   // namespace

TEST_CASE("a character that the database will not delete stays, and the person is told why", "[ui][characters][failures]") {
    QTemporaryDir dir;
    const QString database = dir.filePath(QStringLiteral("characters.db"));
    const EnvFor env("GRIMOIRE_CHARACTER_DB", database.toUtf8());
    CharacterViewModel vm;
    const QString id = makeCharacter(vm, "Safe Wren");
    refuse(database, "DELETE ON characters");
    const QString why = vm.kept()->deleteStored(id);
    CHECK(why.contains(QStringLiteral("disk full")));
    CHECK(vm.kept()->storedCharacters().size() == 1);
    CHECK(vm.loaded());
    CHECK(vm.kept()->lastDeleted().isEmpty());
}

TEST_CASE("a rule profile that the database will not delete stays, and the person is told why", "[ui][ruleprofiles][failures]") {
    QTemporaryDir dir;
    const QString database = dir.filePath(QStringLiteral("characters.db"));
    const EnvFor env("GRIMOIRE_CHARACTER_DB", database.toUtf8());
    CharacterViewModel vm;
    makeCharacter(vm, "Safe Wren");
    saveProfile(vm, "Our table", {});
    REQUIRE(profileNames(vm).contains(QStringLiteral("Our table")));
    refuse(database, "DELETE ON rule_profiles");
    QString id;
    for (const auto& p : vm.rules()->ruleProfiles())
        if (p.toMap().value("name").toString() == QStringLiteral("Our table")) id = p.toMap().value("id").toString();
    vm.rules()->deleteRuleProfile(id);
    CHECK(vm.message().contains(QStringLiteral("disk full")));
    CHECK(profileNames(vm).contains(QStringLiteral("Our table")));
}

TEST_CASE("a restore counts what was kept, and names what was not", "[ui][backup][failures]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("all.grimoire-pack")));
    {
        BackupSide here;
        makeCharacter(here.characters, "Aldric Vale");
        makeCharacter(here.characters, "Brin Ash");
        saveProfile(here.characters, "Our table", {});
        REQUIRE(here.backup.exportTo(file).isEmpty());
    }
    const QString database = dir.filePath(QStringLiteral("characters.db"));
    const EnvFor env("GRIMOIRE_CHARACTER_DB", database.toUtf8());
    BackupSide fresh;
    refuse(database, "INSERT ON characters WHEN NEW.name = 'Brin Ash'");
    REQUIRE(fresh.backup.review(file).value("ok").toBool());
    CHECK(fresh.backup.restore(true).isEmpty());
    CHECK(fresh.characters.kept()->storedCharacters().size() == 1);
    CHECK(fresh.backup.message().contains(QStringLiteral("Restored 1 character ")));
    CHECK(fresh.backup.message().contains(QStringLiteral("Not restored: Brin Ash")));
    CHECK(profileNames(fresh.characters).contains(QStringLiteral("Our table")));
}

TEST_CASE("a phone backup's fight of no campaign, which has no place here, is named", "[ui][backup][failures]") {
    BackupSide fresh;
    const QUrl file = QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/phone-backup-with-campaign.json"));
    REQUIRE(fresh.backup.review(file).value("ok").toBool());
    CHECK(fresh.backup.restore(true).isEmpty());
    CHECK(fresh.backup.message().contains(QStringLiteral("1 campaign")));
    CHECK(fresh.backup.message().contains(QStringLiteral("Left in the backup: Road toll.")));
}

TEST_CASE("a restored rule profile the database refuses is named, and the program goes on", "[ui][backup][failures]") {
    QTemporaryDir dir;
    const QUrl file = QUrl::fromLocalFile(dir.filePath(QStringLiteral("all.grimoire-pack")));
    {
        BackupSide here;
        makeCharacter(here.characters, "Aldric Vale");
        saveProfile(here.characters, "Our table", {});
        REQUIRE(here.backup.exportTo(file).isEmpty());
    }
    const QString database = dir.filePath(QStringLiteral("characters.db"));
    const EnvFor env("GRIMOIRE_CHARACTER_DB", database.toUtf8());
    BackupSide fresh;
    refuse(database, "INSERT ON rule_profiles");
    REQUIRE(fresh.backup.review(file).value("ok").toBool());
    CHECK(fresh.backup.restore(true).isEmpty());
    CHECK(fresh.backup.message().contains(QStringLiteral("Not restored: Our table")));
}

TEST_CASE("campaigns and the fight say so when their file cannot be written", "[ui][campaigns][failures]") {
    QTemporaryDir dir;
    const QString nowhere = dir.filePath(QStringLiteral("no-such-folder/file.json"));
    {
        const EnvFor env("GRIMOIRE_CAMPAIGNS_FILE", nowhere.toUtf8());
        CampaignViewModel vm;
        vm.createCampaign(QStringLiteral("The Ash Road"));
        CHECK(vm.message().contains(QStringLiteral("Could not save the campaigns")));
    }
    {
        const EnvFor env("GRIMOIRE_ENCOUNTER_FILE", nowhere.toUtf8());
        EncounterViewModel vm;
        vm.setName(QStringLiteral("Ambush"));
        CHECK(vm.message().contains(QStringLiteral("Could not save the fight")));
    }
}
