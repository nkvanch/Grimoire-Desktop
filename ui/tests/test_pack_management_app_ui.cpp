// PACK-MGMT-001 and CONTENT-REMOVE-001 through the real window: the Installed packages dialog on the Homebrew page. The test clicks what is
// drawn (Switch off, Check, Remove…) and reads what the dialog says, and checks that the kept character is the same bytes at the end.
#include "ui/tests/AppHarness.h"
#include "ui/tests/EnvFor.h"
#include "ui/ContentService.h"

#include "core/storage/HomebrewLibrary.h"
#include "core/io/CharacterDocument.h"
#include "core/storage/CharacterStore.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QQuickItem>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <functional>

using namespace grimoire;
using namespace apptest;

namespace {

// everything the dialog's report says, one line per entry
QStringList reportLines(const App& app) {
    QStringList lines;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->objectName() == QLatin1String("reportLine") && item->isVisible()) lines << item->property("text").toString();
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    return lines;
}

// "Back" from a report, then wait for the list to be laid out (a click right after it lands where the buttons were a moment ago)
void backToList(App& app) {
    app.click("reportBack");
    app.wait("packageList");
    pump(300);
}

bool anyLine(const QStringList& lines, const QString& part) {
    for (const QString& l : lines) {
        if (l.contains(part)) return true;
    }
    return false;
}

CharacterDocument carrierOfTheBlade() {
    QFile in(QString::fromStdString(std::string(GRIMOIRE_FIXTURES_DIR) + "/synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(in.open(QIODevice::ReadOnly));
    auto parsed = CharacterDocument::parse(in.readAll().toStdString());
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["id"] = "pm-app";
    doc.entity()["name"] = "Window Carrier";
    OrderedJson& inventory = doc.entity()["inventory"];
    if (!inventory.is_object()) inventory = OrderedJson::object();
    if (!inventory["carried"].is_array()) inventory["carried"] = OrderedJson::array();
    inventory["carried"].push_back(OrderedJson{{"itemId", "hb_pw_blade"}});
    return doc;
}

OrderedJson soundItem(const char* id, const char* name) {
    return OrderedJson{{"id", id},    {"name", name},    {"rulesetId", "dnd5e-2014"},         {"category", "weapon"}, {"features", OrderedJson::array()},
                       {"weight", 3}, {"cost", "15 gp"}, {"properties", OrderedJson::array()}};
}

} // namespace

TEST_CASE("a package is switched off, checked and removed from the Installed packages dialog, and each says what it did to the characters",
          "[app][packs][req-PACK-MGMT-001][req-CONTENT-REMOVE-001]") {
    QTemporaryDir dir;
    const QString db = dir.path() + QStringLiteral("/characters.db");
    std::string kept;
    {
        CharacterStore seeded(db.toStdString());
        seeded.save("pm-app", "Window Carrier", 1, carrierOfTheBlade().serialize());
        kept = *seeded.load("pm-app");
    }
    EnvFor characterDb("GRIMOIRE_CHARACTER_DB", db.toUtf8());
    HomebrewStore* library = ContentService::instance().library();
    REQUIRE(library != nullptr);
    library->save("item", soundItem("hb_pw_blade", "Window Blade"));
    library->save("item", soundItem("hb_pw_axe", "Window Axe"));
    library->recordInstalledPackage("pkg_pw", "Window Pack",
                                    OrderedJson::array({OrderedJson{{"type", "item"}, {"id", "hb_pw_blade"}, {"included", "selected"}},
                                                        OrderedJson{{"type", "item"}, {"id", "hb_pw_axe"}, {"included", "selected"}}}),
                                    "1.0.0", "me");
    ContentService::instance().reloadHomebrew();
    const auto storedText = [&] {
        CharacterStore store(db.toStdString());
        return store.load("pm-app").value_or("(gone)");
    };

    {
        App app;
        app.clickText("Homebrew");
        app.wait("homebrewHub");
        app.clickText("Installed packages…");
        app.wait("packageList");

        // ── switch it off: the report names the character, the row says it is off ──
        app.click("switchPackage");
        app.wait("packageReport");
        QStringList lines = reportLines(app);
        CHECK(anyLine(lines, QStringLiteral("Switched off")));
        CHECK(anyLine(lines, QStringLiteral("Window Carrier")));
        CHECK(anyLine(lines, QStringLiteral("Window Blade")));
        CHECK(ContentService::instance().catalog().find("hb_pw_blade") == nullptr);
        backToList(app);
        CHECK(app.findText("Switch on") != nullptr);
        CHECK(storedText() == kept);

        // ── switch it back on ──
        app.click("switchPackage");
        app.wait("packageReport");
        CHECK(anyLine(reportLines(app), QStringLiteral("Switched on")));
        CHECK(ContentService::instance().catalog().find("hb_pw_blade") != nullptr);
        backToList(app);

        // ── check it: a sound package says so; a record deleted by hand is named ──
        app.click("checkPackage");
        app.wait("packageReport");
        CHECK(anyLine(reportLines(app), QStringLiteral("Nothing wrong found")));
        backToList(app);
        library->remove("item", "hb_pw_axe");
        app.click("checkPackage");
        app.wait("packageReport");
        CHECK(anyLine(reportLines(app), QStringLiteral("hb_pw_axe")));
        backToList(app);

        // ── remove it: the confirmation says what is lost and who cannot find it; then the result says the same ──
        app.click("removePackage");
        app.wait("removeSummary");
        REQUIRE(app.shown("removeAffected"));
        CHECK(app.text("removeAffected").contains(QStringLiteral("Window Carrier")));
        CHECK(library->load("item", "hb_pw_blade").has_value());   // still there until it is confirmed
        app.clickText("Remove");
        app.wait("packageReport");
        lines = reportLines(app);
        CHECK(anyLine(lines, QStringLiteral("record")));
        CHECK(anyLine(lines, QStringLiteral("Window Carrier")));
        CHECK(anyLine(lines, QStringLiteral("No character or campaign was changed")));
        CHECK_FALSE(library->load("item", "hb_pw_blade").has_value());
        CHECK(storedText() == kept);
    }

    library->remove("item", "hb_pw_axe");
    library->removeInstalledPackage("pkg_pw");
    ContentService::instance().reloadHomebrew();
    ContentService::instance().announce();
}
