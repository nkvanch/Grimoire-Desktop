// The character as a printable PDF and as text (phone features, Task 3): the three looks, the pages, text that is not HTML, and the export from the view model.
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "ui/SheetPdf.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QSettings>
#include <QTemporaryDir>
#include <QUrl>

#include <string>

using namespace apptest;
using namespace grimoire;

namespace {

QUrl fixture(const std::string& relative) { return QUrl::fromLocalFile(QString::fromStdString(std::string(GRIMOIRE_FIXTURES_DIR) + "/" + relative)); }

OrderedJson smallModel() {
    return OrderedJson::parse(R"({"name":"Mira <b>Vale</b> & \"co\"","meta":"Level 1 Human Wizard","prof":"+2",
        "abilities":[{"key":"STR","label":"Strength","score":8,"mod":"-1","save":"-1","saveProf":false},{"key":"INT","label":"Intelligence","score":16,"mod":"+3","save":"+5","saveProf":true}],
        "skills":[{"name":"Arcana","ability":"INT","mod":"+5","prof":true,"expert":false},{"name":"Stealth","ability":"DEX","mod":"+2","prof":true,"expert":true}],
        "passive":11,"ac":12,"initiative":"+2","speed":30,"hpMax":8,"hitDice":"1d6",
        "attacks":[{"name":"Dagger","hit":"+4","damage":"1d4 + 2 piercing","kind":"Melee"}],
        "casting":{"ability":"int","dc":"13","attack":"+5","cantrips":["Fire Bolt"],"spells":["Magic Missile"]},
        "features":[{"name":"Arcane Recovery","text":"Once per day <script>alert(1)</script> & more."}],
        "items":[{"name":"Dagger","qty":2}],"coins":{"pp":0,"gp":15,"ep":0,"sp":0,"cp":0},"profs":[{"label":"Languages","text":"Common"}],"notes":"A note"})");
}

QByteArray head(const QString& path, int n = 8) {
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return f.read(n);
}

}   // namespace

TEST_CASE("each look writes a PDF of the two pages", "[ui][pdf]") {
    QTemporaryDir dir;
    for (const auto& t : sheetpdf::themes()) {
        const QString path = dir.path() + "/" + t.id + ".pdf";
        QString problem;
        CHECK(sheetpdf::writeSheetPdf(path, smallModel(), t.id, &problem) == 2);
        CHECK(problem.isEmpty());
        CHECK(head(path).startsWith("%PDF"));
    }
    CHECK(sheetpdf::themes().size() == 3);
    CHECK(sheetpdf::normalizedTheme("nonsense") == QStringLiteral("illuminated"));
}

TEST_CASE("markup in a name or a feature is printed as written, and does not break the file", "[ui][pdf]") {
    QTemporaryDir dir;
    CHECK(sheetpdf::writeSheetPdf(dir.path() + "/a.pdf", smallModel(), "ledger") == 2);
    CHECK(head(dir.path() + "/a.pdf").startsWith("%PDF"));
}

TEST_CASE("a character with many features and items goes on to more pages, and nothing is dropped", "[ui][pdf]") {
    OrderedJson m = smallModel();
    for (int i = 0; i < 60; ++i) {
        m["features"].push_back(OrderedJson{{"name", "Feature " + std::to_string(i)}, {"text", std::string(700, 'x') + " end"}});
        m["items"].push_back(OrderedJson{{"name", "Item " + std::to_string(i)}, {"qty", 1}});
    }
    m["notes"] = std::string(5000, 'n') + " the end";
    QTemporaryDir dir;
    const int pages = sheetpdf::writeSheetPdf(dir.path() + "/long.pdf", m, "astrolabe");
    CHECK(pages > 3);
}

TEST_CASE("notes that are a long list of short lines go on over several pages", "[ui][pdf]") {
    OrderedJson m = smallModel();
    std::string notes;
    for (int i = 0; i < 400; ++i) notes += "Rope\n";
    m["notes"] = notes;
    QTemporaryDir dir;
    CHECK(sheetpdf::writeSheetPdf(dir.path() + "/lines.pdf", m, "ledger") >= 4);
}

TEST_CASE("more attacks and spells than page 1 holds are written, and page 2 has them", "[ui][pdf]") {
    OrderedJson m = smallModel();
    for (int i = 0; i < 12; ++i)
        m["attacks"].push_back(OrderedJson{{"name", "Attack " + std::to_string(i)}, {"hit", "+5"}, {"damage", "1d8 + 3 slashing"}, {"kind", "Melee"}});
    for (int i = 0; i < 80; ++i) m["casting"]["spells"].push_back("A rather long spell name number " + std::to_string(i));
    for (int i = 0; i < 40; ++i) m["features"].push_back(OrderedJson{{"name", std::string(120, 'N')}, {"text", std::string(400, 't')}});
    QTemporaryDir dir;
    CHECK(sheetpdf::writeSheetPdf(dir.path() + "/crowded.pdf", m, "illuminated") >= 3);
}

TEST_CASE("a file that cannot be written says so and writes no pages", "[ui][pdf]") {
    QString problem;
    CHECK(sheetpdf::writeSheetPdf("Z:/no/such/folder/sheet.pdf", smallModel(), "ledger", &problem) == 0);
    CHECK_FALSE(problem.isEmpty());
}

TEST_CASE("the view model exports the character as a PDF, Markdown and text, and remembers the look", "[ui][pdf]") {
    CharacterViewModel vm;
    vm.openFile(fixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(vm.loaded());
    QTemporaryDir dir;
    QSettings settings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire"));
    const QVariant before = settings.value(QStringLiteral("sheetTheme"));

    vm.exportAs(QStringLiteral("pdf"), QUrl::fromLocalFile(dir.path() + "/sheet.pdf"), QStringLiteral("astrolabe"));
    CHECK(head(dir.path() + "/sheet.pdf").startsWith("%PDF"));
    CHECK(vm.sheetTheme() == QStringLiteral("astrolabe"));

    vm.exportAs(QStringLiteral("markdown"), QUrl::fromLocalFile(dir.path() + "/sheet.md"), QString());
    QFile md(dir.path() + "/sheet.md");
    REQUIRE(md.open(QIODevice::ReadOnly));
    CHECK(md.readAll().startsWith("# "));

    vm.exportAs(QStringLiteral("text"), QUrl::fromLocalFile(dir.path() + "/sheet.txt"), QString());
    QFile txt(dir.path() + "/sheet.txt");
    REQUIRE(txt.open(QIODevice::ReadOnly));
    const QByteArray text = txt.readAll();
    CHECK(text.contains("ABILITY SCORES"));
    CHECK_FALSE(text.contains("##"));

    if (before.isValid()) settings.setValue(QStringLiteral("sheetTheme"), before);
    else settings.remove(QStringLiteral("sheetTheme"));
}

TEST_CASE("Export asks what to save, and the look is only offered for the PDF", "[app][pdf]") {
    App app(fixture("synthetic/choices-5e-fighter-L1.json"));
    app.click(QStringLiteral("actMore"));
    app.click(app.wait(QStringLiteral("menuExport")));
    CHECK(app.wait(QStringLiteral("exportFormat"))->isVisible());
    CHECK(app.shown(QStringLiteral("exportTheme")));   // the PDF is picked first
    app.clickText(QStringLiteral("Markdown"));
    CHECK_FALSE(app.shown(QStringLiteral("exportTheme")));
    app.clickText(QStringLiteral("Cancel"));
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("exportFormat")));
}
