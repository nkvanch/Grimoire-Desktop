// Monsters out of a text (2026-12-28): the phone app's reader runs in this app too and gives the same monsters; what it finds becomes the person's
// own; and in the builder a trait keeps what it does, or does what its new text says (the phone app's builderEdits.test.tsx).
#include "ui/ContentService.h"
#include "ui/HomebrewViewModel.h"
#include "ui/MonsterImport.h"
#include "ui/MonsterText.h"
#include "ui/tests/UiSupport.h"

#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <QCoreApplication>
#include <QDeadlineTimer>
#include <QFile>
#include <QTemporaryDir>

#include <fstream>
#include <functional>

using apptest::library;
using namespace grimoire;

namespace {

const QString kStalker = QStringLiteral(R"(Mire Stalker
Large monstrosity, unaligned
Armor Class 14 (natural armor)
Hit Points 45 (6d10 + 12)
Speed 30 ft., swim 40 ft.
STR DEX CON INT WIS CHA
16 (+3) 12 (+1) 14 (+2) 3 (-4) 12 (+1) 6 (-2)
Senses darkvision 60 ft., passive Perception 11
Languages -
Challenge 2 (450 XP)
Keen Smell. The stalker has advantage on Wisdom
(Perception) checks that rely on smell.
Actions
Bite. Melee Weapon Attack: +5 to hit, reach 5 ft., one tar-
get. Hit: 8 (1d10 + 3) piercing damage.)");

void clearLibrary() {
    for (const auto& r : library().list()) library().remove(r.type, r.id);
    ContentService::instance().reloadHomebrew();
}

const OrderedJson* named(const OrderedJson& record, const std::string& name) {
    for (const auto& f : arrayOrEmpty(record, "features"))
        if (textMember(f, "name").rfind(name, 0) == 0) return &f;
    return nullptr;
}

QVariantList withDescription(QVariantList traits, const QString& name, const std::function<QString(QString)>& change) {
    for (QVariant& t : traits) {
        QVariantMap m = t.toMap();
        if (m.value("name").toString() != name) continue;
        m["description"] = change(m.value("description").toString());
        t = m;
    }
    return traits;
}

} // namespace

TEST_CASE("a text gives the same monsters in this app's engine as in the phone app", "[ui][homebrew][monster-import][parity]") {
    std::ifstream in(GRIMOIRE_FIXTURES_DIR "/parity/monster-text.json", std::ios::binary);
    REQUIRE(in);
    const OrderedJson cases = OrderedJson::parse(in);
    REQUIRE(cases.size() >= 15);
    for (const auto& c : cases) {
        INFO(c["text"].get<std::string>().substr(0, 60));
        CHECK(monstertext::importMonsters(c["text"].get<std::string>(), {}) == c["expected"]);
    }
}

TEST_CASE("what a text holds is shown first, then kept as the person's own", "[ui][homebrew][monster-import]") {
    clearLibrary();
    MonsterImport import;
    import.read(QStringLiteral("The party walks into the mire."));
    CHECK(import.found().isEmpty());

    import.read(kStalker + QStringLiteral("\n\n") + QString(kStalker).replace("Mire Stalker", "Aboleth").replace("Hit Points 45", "Hit Points 99"));
    REQUIRE(import.found().size() == 2);
    const QVariantMap first = import.found()[0].toMap(), second = import.found()[1].toMap();
    CHECK(first["name"].toString() == QStringLiteral("Mire Stalker"));
    CHECK(first["about"].toString() == QStringLiteral("Large monstrosity, CR 2, armor class 14, 45 hit points, 3 traits and actions"));
    CHECK(first["doubts"].toStringList().isEmpty());
    CHECK(second["id"].toString() == QStringLiteral("aboleth_2"));   // beside the official one, not over it
    CHECK(second["doubts"].toStringList().join(' ').contains(QStringLiteral("99")));

    CHECK(import.add({QStringLiteral("aboleth_2")}) == QStringList{QStringLiteral("mire_stalker")});
    CHECK(import.problem().isEmpty());
    const auto saved = library().load("monster", "mire_stalker");
    REQUIRE(saved);
    CHECK((*named(saved->json, "Bite"))["abilityEffects"][0]["dice"] == "1d10+3");
    CHECK_FALSE(library().load("monster", "aboleth_2"));
    CHECK(ContentService::instance().catalog().findRecord("monster", "mire_stalker") != nullptr);   // a fight finds it

    import.read(kStalker);   // a second time: beside the first
    CHECK(import.found()[0].toMap()["here"].toBool());
    CHECK(import.found()[0].toMap()["id"].toString() == QStringLiteral("mire_stalker_2"));
    clearLibrary();
}

TEST_CASE("a file of monsters is named as their source, and one that cannot be read says why", "[ui][homebrew][monster-import]") {
    clearLibrary();
    QTemporaryDir dir;
    const auto file = [&](const char* name, const QByteArray& bytes) {
        QFile out(dir.filePath(QString::fromLatin1(name)));
        REQUIRE(out.open(QIODevice::WriteOnly));
        out.write(bytes);
        return QUrl::fromLocalFile(out.fileName());
    };
    MonsterImport import;
    import.openFile(file("Bog Beasts.md", kStalker.toUtf8()));
    CHECK(import.source() == QStringLiteral("Bog Beasts"));
    REQUIRE(import.add({}).size() == 1);
    CHECK(library().load("monster", "mire_stalker")->json["origin"]["name"] == "Bog Beasts");
    import.openFile(file("Beasts.json", R"({"monster": []})"));
    CHECK(import.isData());
    CHECK(import.found().isEmpty());
    CHECK(import.problem().isEmpty());
    import.openFile(file("Book.pdf", "no book"));
    CHECK(import.problem().contains(QStringLiteral("not a PDF")));
    import.openFile(file("Beast.txt", QByteArray("\xff\xfe\x00", 3)));
    CHECK(import.problem().contains(QStringLiteral("Beast.txt")));
    clearLibrary();
}

TEST_CASE("a PDF is read page by page into the text the phone app reads, and can be left", "[ui][homebrew][monster-import][parity]") {
    clearLibrary();
    const QString book = QStringLiteral(GRIMOIRE_FIXTURES_DIR "/parity/monster-book.pdf");   // two pages of the SRD 5.2.1
    QFile pdf(book), text(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/parity/monster-book.txt"));
    REQUIRE(pdf.open(QIODevice::ReadOnly));
    REQUIRE(text.open(QIODevice::ReadOnly));
    monstertext::PdfText reader(pdf.readAll());
    CHECK(reader.pages() == 2);
    while (reader.read() < reader.pages()) reader.readNext();
    CHECK(reader.text() == QString::fromUtf8(text.readAll()));

    MonsterImport import;
    import.openFile(QUrl::fromLocalFile(book));
    for (const QDeadlineTimer end(4000); import.found().isEmpty() && !end.hasExpired();) QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    REQUIRE(import.found().size() >= 1);
    CHECK(import.source() == QStringLiteral("monster-book"));
    CHECK(import.reading().isEmpty());

    import.openFile(QUrl::fromLocalFile(book));
    import.stop();
    CHECK(import.reading().isEmpty());
}

TEST_CASE("a PDF made to keep the reader busy or to break it is refused in words", "[ui][homebrew][monster-import]") {
    // without a table of places the reader looks for the objects itself
    const auto pdf = [](const QByteArray& objects) { return "%PDF-1.4\n1 0 obj\n<</Type /Catalog /Pages 2 0 R>>\nendobj\n" + objects; };
    const auto readAll = [&](const QByteArray& objects) {
        monstertext::PdfText reader(pdf(objects));
        while (reader.read() < reader.pages()) reader.readNext();
    };

    QByteArray folders;   // each holds only the next one
    for (int id = 2; id < 20000; ++id) folders += QByteArray::number(id) + " 0 obj\n<</Kids [" + QByteArray::number(id + 1) + " 0 R]>>\nendobj\n";
    CHECK_THROWS(readAll(folders));
    CHECK_THROWS(readAll("2 0 obj\n" + QByteArray(1000000, '[')));

    QByteArray page = "2 0 obj\n<</Kids [3 0 R]>>\nendobj\n3 0 obj\n<</Contents 4 0 R /Resources <</XObject <</X 5 0 R>>>>>>\nendobj\n";
    const QByteArray draws = QByteArray("/X Do ").repeated(50);
    for (const QByteArray id : {"4", "5"})
        page += id + " 0 obj\n<</Subtype /Form /Length " + QByteArray::number(draws.size()) + ">>\nstream\n" + draws + "\nendstream\nendobj\n";
    CHECK_THROWS_WITH(readAll(page), Catch::Matchers::ContainsSubstring("far more work"));
}

TEST_CASE("one trait of an official monster is changed, added or taken off, and the rest does what it did", "[ui][homebrew][monster-import][edits]") {
    clearLibrary();
    HomebrewViewModel vm;
    const QString type = QStringLiteral("monster");
    const OrderedJson official = *ContentService::instance().catalog().findBrowsable("monster", "dnd5e-2014", "adult_black_dragon");
    const auto copy = [&](const QVariantList& traits) {
        QVariantMap draft = vm.draftFromOfficial(type, QStringLiteral("dnd5e-2014"), QStringLiteral("adult_black_dragon"));
        draft["name"] = QStringLiteral("Mire Dragon");
        draft["traits"] = traits;
        const QVariantMap r = vm.save(type, draft, {});
        INFO(r.value("errors").toStringList().join(' ').toStdString());
        REQUIRE(r.value("ok").toBool());
        const OrderedJson saved = library().load("monster", r.value("id").toString().toStdString())->json;
        clearLibrary();
        return saved;
    };
    const QVariantList traits = vm.draftFromOfficial(type, QStringLiteral("dnd5e-2014"), QStringLiteral("adult_black_dragon"))["traits"].toList();
    REQUIRE(traits.size() == static_cast<qsizetype>(official["features"].size()));

    SECTION("an attack with a new text rolls what it says") {
        const OrderedJson saved = copy(withDescription(traits, QStringLiteral("Bite"), [](QString t) { return t.replace("17 (2d10 + 6)", "28 (4d10 + 6)"); }));
        const OrderedJson& bite = *named(saved, "Bite");
        CHECK(bite["id"] == "mire_dragon_bite");
        CHECK(bite["abilityEffects"][0]["dice"] == "4d10+6");
        CHECK(bite["abilityEffects"][1] == (*named(official, "Bite"))["abilityEffects"][1]);
        CHECK(saved["features"].size() == official["features"].size());
        CHECK((*named(saved, "Claw"))["abilityEffects"] == (*named(official, "Claw"))["abilityEffects"]);
        CHECK(saved["resources"].size() == official["resources"].size());
    }
    SECTION("a new attack rolls, a new limited trait brings its uses") {
        QVariantMap slam = vm.blankTrait(QStringLiteral("Slam")), roar = vm.blankTrait(QStringLiteral("Roar"));
        slam["description"] = QStringLiteral("Melee Weapon Attack: +11 to hit, reach 5 ft., one target. Hit: 11 (1d10 + 6) bludgeoning damage.");
        roar["limitedUse"] = true;
        const OrderedJson saved = copy(traits + QVariantList{slam, roar});
        CHECK((*named(saved, "Slam"))["abilityEffects"][0]["dice"] == "1d10+6");
        CHECK(saved["resources"].size() == official["resources"].size() + 1);
        CHECK(saved["features"].size() == official["features"].size() + 2);
    }
    SECTION("a trait taken off takes its uses with it") {
        QVariantList fewer;
        for (const QVariant& t : traits)
            if (!t.toMap().value("name").toString().startsWith(QStringLiteral("Legendary Resistance"))) fewer << t;
        const OrderedJson saved = copy(fewer);
        CHECK(saved["features"].size() == official["features"].size() - 1);
        REQUIRE(saved["resources"].size() == 1);
        CHECK(saved["resources"][0]["resourceId"] == "legendary_actions");
    }
}

TEST_CASE("a monster edited twice opens with every trait it has", "[ui][homebrew][monster-import][edits]") {
    clearLibrary();
    HomebrewViewModel vm;
    const QString type = QStringLiteral("monster"), id = QStringLiteral("mire_stalker");
    MonsterImport import;
    import.read(kStalker);
    REQUIRE(import.add({}).size() == 1);

    QVariantMap draft = vm.draftFor(type, id), wings = vm.blankTrait(QStringLiteral("Wings"));
    wings["effectKind"] = QStringLiteral("movement");
    draft["traits"] = draft["traits"].toList() + QVariantList{wings};
    REQUIRE(vm.save(type, draft, id).value("ok").toBool());
    const OrderedJson once = library().load("monster", "mire_stalker")->json;

    draft = vm.draftFor(type, id);
    QStringList names;
    for (const QVariant& t : draft["traits"].toList()) names << t.toMap().value("name").toString();
    CHECK(names.join(QLatin1Char(',')) == QStringLiteral("Movement,Keen Smell,Bite,Wings"));
    CHECK(draft["traits"].toList().last().toMap().value("effectKind").toString() == QStringLiteral("movement"));   // the builder's own effect opens as one
    CHECK(draft["traits"].toList()[2].toMap().value("mechanicsSummary").toString().startsWith(QStringLiteral("Mechanics kept")));
    REQUIRE(vm.save(type, draft, id).value("ok").toBool());
    CHECK(library().load("monster", "mire_stalker")->json["features"] == once["features"]);
    clearLibrary();
}
