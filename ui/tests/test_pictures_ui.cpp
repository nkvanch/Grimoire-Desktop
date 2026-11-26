// Pictures in the real window (photos plan): the builders' picture field, pictures where content is shown, portraits.
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"
#include "ui/EncounterViewModel.h"
#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>

using namespace apptest;
using grimoire::OrderedJson;

namespace {

QQuickItem* startNew(App& app, const char* type) {
    QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
    REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QString::fromLatin1(type))));
    pump(300);
    return page;
}

} // namespace

TEST_CASE("species, classes, monsters and items show the picture field at once", "[app][pictures]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    for (const char* type : {"race", "class", "monster", "item"}) {
        INFO(type);
        startNew(app, type);
        CHECK(app.shown(QStringLiteral("pictureField")));
    }
}

TEST_CASE("other types keep the picture behind a Photo section", "[app][pictures]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    for (const char* type : {"feat", "spell", "background", "condition", "subclass"}) {
        INFO(type);
        startNew(app, type);
        CHECK_FALSE(app.shown(QStringLiteral("pictureField")));
        QQuickItem* section = app.wait(QStringLiteral("photoSection"));
        app.click(section);
        pump(200);
        CHECK(app.shown(QStringLiteral("pictureField")));
        app.click(section);   // closed again for the next type
        pump(200);
    }
}

TEST_CASE("a picked picture goes into the draft, both sizes, and Remove takes both away", "[app][pictures]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = startNew(app, "race");
    QQuickItem* field = app.wait(QStringLiteral("pictureField"));
    REQUIRE(QMetaObject::invokeMethod(field, "picked", Q_ARG(QString, QStringLiteral("data:image/png;base64,AAAA")),
                                      Q_ARG(QString, QStringLiteral("data:image/png;base64,BBBB"))));
    pump(500);
    QVariantMap draft = page->property("draft").toMap();
    CHECK(draft.value("imageUri").toString() == QStringLiteral("data:image/png;base64,AAAA"));
    CHECK(draft.value("imageDetailUri").toString() == QStringLiteral("data:image/png;base64,BBBB"));
    app.click(app.wait(QStringLiteral("pictureRemove")));
    pump(500);
    draft = page->property("draft").toMap();
    CHECK(draft.value("imageUri").toString().isEmpty());
    CHECK(draft.value("imageDetailUri").toString().isEmpty());
}

// ── Task 4: pictures where content is shown ────────────────────────────────────────────────────────────────────────────────────

namespace {

const char* const kIcon = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==";
const char* const kDetail = "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAAIAAAABCAYAAAD0In+KAAAAEUlEQVR42mP8z8DwnwEJMAEAHQMCAQ3Gn8wAAAAASUVORK5CYII=";

// a homebrew species and monster with pictures, in the library the window reads
void savePictured(const char* imageUri = kIcon) {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    store->save("race", OrderedJson{{"id", "hb_pictured_folk"},
                                    {"name", "Pictured Folk"},
                                    {"rulesetId", "dnd5e-2014"},
                                    {"features", OrderedJson::array()},
                                    {"size", "Medium"},
                                    {"imageUri", imageUri},
                                    {"imageDetailUri", kDetail}});
    store->save("monster", OrderedJson{{"id", "hb_pictured_beast"},
                                       {"name", "Pictured Beast"},
                                       {"rulesetId", "dnd5e-2014"},
                                       {"hp", 11},
                                       {"ac", 12},
                                       {"cr", "1/4"},
                                       {"type", "beast"},
                                       {"size", "Medium"},
                                       {"imageUri", imageUri}});
    ContentService::instance().reloadHomebrew();
}

void removePictured() {
    auto* store = ContentService::instance().library();
    store->remove("race", "hb_pictured_folk");
    store->remove("monster", "hb_pictured_beast");
    ContentService::instance().reloadHomebrew();
}

QQuickItem* pictureNear(App& app, const QString& objectName, QQuickItem* within) {
    QQuickItem* image = app.find(objectName, within);
    return image && image->isVisible() && !image->property("source").toUrl().isEmpty() ? image : nullptr;
}

} // namespace

TEST_CASE("the library shows a picture's icon in the list and the large one on the detail", "[app][pictures]") {
    savePictured();
    {
        App app(QUrl(), QStringLiteral("library"));
        app.clickIn(QStringLiteral("libraryCategories"), QStringLiteral("Species"));
        pump(400);
        QQuickItem* row = app.findText(QStringLiteral("Pictured Folk"));
        REQUIRE(row != nullptr);
        QQuickItem* rowItem = row;
        while (rowItem && rowItem->objectName() != QStringLiteral("libraryRow")) rowItem = rowItem->parentItem();
        REQUIRE(rowItem != nullptr);
        CHECK(pictureNear(app, QStringLiteral("libraryRowPicture"), rowItem) != nullptr);
        app.click(row);
        pump(400);
        QQuickItem* detail = app.wait(QStringLiteral("detailPicture"));
        CHECK(detail->property("source").toUrl().toString() == QString::fromLatin1(kDetail));
    }
    removePictured();
}

TEST_CASE("character creation shows species pictures as small icons", "[app][pictures]") {
    savePictured();
    {
        App app(QUrl(), QStringLiteral("builder"));
        QQuickItem* page = app.wait(QStringLiteral("builderPage"));
        REQUIRE(QMetaObject::invokeMethod(page, "loadRuleset", Q_ARG(QVariant, QStringLiteral("dnd5e-2014"))));
        pump(300);
        page->setProperty("stepId", "species");
        pump(400);
        QQuickItem* card = app.findText(QStringLiteral("Pictured Folk"));
        while (card && card->objectName() != QStringLiteral("speciesCard")) card = card->parentItem();
        REQUIRE(card != nullptr);
        QQuickItem* icon = pictureNear(app, QStringLiteral("cardPicture"), card);
        REQUIRE(icon != nullptr);
        CHECK(icon->height() <= 28);
    }
    removePictured();
}

TEST_CASE("a monster's picture shows on its tracker row", "[app][pictures]") {
    savePictured();
    {
        App app(QUrl(), QStringLiteral("live"));
        QQuickItem* page = app.wait(QStringLiteral("livePlayPage"));
        auto* enc = page->findChild<EncounterViewModel*>();
        REQUIRE(enc != nullptr);
        enc->clearEncounter();
        enc->addMonster(QStringLiteral("hb_pictured_beast"), 1);
        waitFor([&] { return pictureNear(app, QStringLiteral("trackerPicture"), page) != nullptr; });
        CHECK(pictureNear(app, QStringLiteral("trackerPicture"), page) != nullptr);
        enc->clearEncounter();
    }
    removePictured();
}

TEST_CASE("a malformed picture shows nothing and breaks nothing", "[app][pictures]") {
    savePictured("not a picture");
    {
        App app(QUrl(), QStringLiteral("library"));
        app.clickIn(QStringLiteral("libraryCategories"), QStringLiteral("Species"));
        pump(400);
        QQuickItem* row = app.findText(QStringLiteral("Pictured Folk"));
        REQUIRE(row != nullptr);
        while (row && row->objectName() != QStringLiteral("libraryRow")) row = row->parentItem();
        REQUIRE(row != nullptr);
        CHECK(pictureNear(app, QStringLiteral("libraryRowPicture"), row) == nullptr);
    }
    removePictured();
}

// ── Task 5: portraits ───────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a portrait shows on the sheet, the Characters list and Home, and undo takes it away", "[app][pictures][portrait]") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    pump(300);
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    auto* vm = qobject_cast<CharacterViewModel*>(sheet->property("viewModel").value<QObject*>());
    REQUIRE(vm != nullptr);
    CHECK_FALSE(app.shown(QStringLiteral("sheetPortrait")));
    vm->setPortrait(QString::fromLatin1(kIcon));
    waitFor([&] { return pictureNear(app, QStringLiteral("avatarPicture"), app.wait(QStringLiteral("sheetPortrait"))) != nullptr; });
    CHECK(pictureNear(app, QStringLiteral("avatarPicture"), app.wait(QStringLiteral("sheetPortrait"))) != nullptr);

    auto portraitOn = [&](const char* nav, const QString& cardName) {
        app.click(QString::fromLatin1(nav));
        pump(500);
        // the card of this character (other characters may be kept in the test's library too)
        QQuickItem* card = nullptr;
        std::function<void(QQuickItem*)> walk = [&](QQuickItem* i) {
            if (card || !i->isVisible()) return;
            if (i->objectName() == cardName && i->property("cardName").toString() == QStringLiteral("Test fighter")) card = i;
            for (QQuickItem* c : i->childItems()) walk(c);
        };
        walk(app.window->contentItem());
        return card != nullptr && pictureNear(app, QStringLiteral("avatarPicture"), card) != nullptr;
    };
    CHECK(portraitOn("navCharacters", QStringLiteral("characterCard")));
    CHECK(portraitOn("navHome", QStringLiteral("homeLastCard")));

    vm->undo();
    pump(500);
    CHECK_FALSE(portraitOn("navHome", QStringLiteral("homeLastCard")));
    CHECK_FALSE(portraitOn("navCharacters", QStringLiteral("characterCard")));
    CHECK(vm->portraitUri().isEmpty());
}

// ── small fixes from the review ──────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a refused picture's message goes when another record is opened, and a junk picture can be removed", "[app][pictures][pic-small]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    QQuickItem* page = startNew(app, "race");
    page->setProperty("imageProblem", QStringLiteral("That picture is too large (over 40 MB)."));
    pump(100);
    startNew(app, "class");   // another record
    CHECK(page->property("imageProblem").toString().isEmpty());

    // a record that came with something that is not a picture: it is not shown, but it can be taken off
    page->setProperty("draft", QVariantMap{{"name", "Junk"}, {"imageUri", "file:///c/not-a-picture.png"}});
    pump(300);
    QQuickItem* field = app.wait(QStringLiteral("pictureField"));
    CHECK(app.find(QStringLiteral("pictureRemove"), field) != nullptr);
}

TEST_CASE("the Photo section tells a screen reader what it holds", "[app][pictures][pic-small]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    startNew(app, "feat");
    QQuickItem* section = app.wait(QStringLiteral("photoSection"));
    QAccessible::setActive(true);
    QAccessibleInterface* a = QAccessible::queryAccessibleInterface(section);
    REQUIRE(a != nullptr);
    CHECK(a->text(QAccessible::Name).contains(QStringLiteral("optional")));
}

TEST_CASE("a portrait's error message does not follow the person to another character", "[app][pictures][pic-small]") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")));
    pump(300);
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    auto* vm = qobject_cast<CharacterViewModel*>(sheet->property("viewModel").value<QObject*>());
    REQUIRE(vm != nullptr);
    sheet->setProperty("portraitProblem", QStringLiteral("That file could not be found."));
    sheet->setProperty("portraitProblemId", vm->currentId());
    pump(100);
    vm->openFile(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-wizard-L1.json")));
    waitFor([&] { return sheet->property("portraitProblem").toString().isEmpty(); });
    CHECK(sheet->property("portraitProblem").toString().isEmpty());
}
