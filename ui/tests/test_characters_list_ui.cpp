// The characters list in the real window: search by name, sort, and filter by class and species (phone-parity plan, Task 3).
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>

using namespace apptest;

namespace {

QVariantMap specOf(const char* name, const char* classId, const char* raceId, int level) {
    QVariantMap stats;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) stats.insert(QString::fromLatin1(a), 12);
    return QVariantMap{{"name", name},  {"rulesetId", "dnd5e-2014"}, {"classId", classId}, {"raceId", raceId}, {"backgroundId", "acolyte"}, {"level", level},
                       {"stats", stats}};
}

// the names on the cards, in the order they are shown
QStringList shownNames(App& app) {
    QStringList out;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        if (item->objectName() == QStringLiteral("characterCard") && item->isVisible()) out << item->property("cardName").toString();
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    return out;
}

} // namespace

TEST_CASE("the characters list can be searched, sorted and filtered, and says when nothing matches", "[app][characters]") {
    App app(QUrl(), QStringLiteral("characters"));
    auto* vm = qobject_cast<CharacterViewModel*>(app.findAny(QStringLiteral("characterSheet"))->property("viewModel").value<QObject*>());
    REQUIRE(vm != nullptr);
    REQUIRE(vm->creation()->createNew(specOf("Brakka", "fighter", "dwarf", 3)).isEmpty());
    REQUIRE(vm->creation()->createNew(specOf("Aelin", "wizard", "elf", 1)).isEmpty());
    pump(300);
    REQUIRE(shownNames(app).size() == 2);

    app.type(QStringLiteral("characterSearch"), QStringLiteral("ael"));
    pump(200);
    CHECK(shownNames(app) == QStringList({"Aelin"}));
    app.type(QStringLiteral("characterSearch"), QString());
    pump(200);

    app.clickIn(QStringLiteral("characterSort"), QStringLiteral("Level"));
    pump(200);
    CHECK(shownNames(app) == QStringList({"Brakka", "Aelin"}));
    app.clickIn(QStringLiteral("characterSort"), QStringLiteral("Name"));
    pump(200);
    CHECK(shownNames(app) == QStringList({"Aelin", "Brakka"}));

    app.clickIn(QStringLiteral("characterClassFilter"), QStringLiteral("Wizard"));
    pump(200);
    CHECK(shownNames(app) == QStringList({"Aelin"}));
    app.clickIn(QStringLiteral("characterClassFilter"), QStringLiteral("Any class"));
    app.clickIn(QStringLiteral("characterSpeciesFilter"), QStringLiteral("Dwarf"));
    pump(200);
    CHECK(shownNames(app) == QStringList({"Brakka"}));
    app.clickIn(QStringLiteral("characterSpeciesFilter"), QStringLiteral("Any species"));

    app.type(QStringLiteral("characterSearch"), QStringLiteral("zzz"));
    pump(200);
    CHECK(shownNames(app).isEmpty());
    CHECK(app.shown(QStringLiteral("noCharacterMatch")));   // says so
    CHECK_FALSE(app.shown(QStringLiteral("noCharacters")));  // and is not the "no characters yet" page
}
