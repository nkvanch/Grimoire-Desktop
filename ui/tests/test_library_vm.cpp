// The Library page's view model (G15 + G16 favorites slice): browsing species/subspecies/classes/subclasses/backgrounds
// alongside the existing spells/items/monsters/feats/rules, plus a device-wide favorites preference. Exercised against the
// real bundled SRD content packs (copied beside this test executable the same way they're copied beside the shipped app),
// not a fixture file -- there is no core/ruleset/dnd5e/rules change in this phase to test directly.
#include "ui/ContentService.h"
#include "ui/LibraryViewModel.h"

#include <catch2/catch_test_macros.hpp>

#include <QSettings>

TEST_CASE("the five new categories list real bundled content and its detail panel is populated", "[ui][library][req-G15]") {
    LibraryViewModel library;
    library.setRuleset(QStringLiteral("dnd5e-2014"));

    library.setCategory(QStringLiteral("races"));
    REQUIRE(library.rows().size() > 0);
    bool sawHuman = false;
    for (const auto& row : library.rows()) sawHuman = sawHuman || row.toMap().value("id").toString() == QStringLiteral("human");
    REQUIRE(sawHuman);
    const QVariantMap raceDetail = library.detail(QStringLiteral("human"));
    CHECK(raceDetail.value("title").toString() == QStringLiteral("Human"));

    library.setCategory(QStringLiteral("classes"));
    REQUIRE(library.rows().size() > 0);
    const QVariantMap classDetail = library.detail(QStringLiteral("fighter"));
    CHECK(classDetail.value("title").toString() == QStringLiteral("Fighter"));
    CHECK(classDetail.value("facts").toList().size() > 0);

    library.setCategory(QStringLiteral("subclasses"));
    REQUIRE(library.rows().size() > 0);
    const QVariantMap subclassDetail = library.detail(QStringLiteral("champion"));
    CHECK(subclassDetail.value("title").toString() == QStringLiteral("Champion"));
    CHECK(subclassDetail.value("subtitle").toString().contains(QStringLiteral("Fighter")));

    library.setCategory(QStringLiteral("backgrounds"));
    REQUIRE(library.rows().size() > 0);
    const QVariantMap bgDetail = library.detail(QStringLiteral("acolyte"));
    CHECK(bgDetail.value("title").toString() == QStringLiteral("Acolyte"));

    // subraces: the 2014 SRD pack may have none, but the category must not crash and must report a sane (possibly 0) total
    library.setCategory(QStringLiteral("subraces"));
    CHECK(library.total() >= 0);
}

TEST_CASE("quick search covers the five new categories too", "[ui][library][req-G15]") {
    LibraryViewModel library;
    const QVariantList groups = library.search(QStringLiteral("Fighter"), QString(), QStringLiteral("dnd5e-2014"), 8);
    bool sawClassesGroup = false;
    for (const auto& g : groups) sawClassesGroup = sawClassesGroup || g.toMap().value("category").toString() == QStringLiteral("classes");
    CHECK(sawClassesGroup);
}

TEST_CASE("favorites round-trip through QSettings and favoritesOnly narrows the list", "[ui][library][req-G16]") {
    QSettings().remove(QStringLiteral("favorites"));   // a clean slate for this test

    LibraryViewModel library;
    library.setCategory(QStringLiteral("classes"));
    library.setRuleset(QStringLiteral("dnd5e-2014"));
    CHECK_FALSE(library.isFavorite(QStringLiteral("classes"), QStringLiteral("fighter")));

    library.toggleFavorite(QStringLiteral("classes"), QStringLiteral("fighter"));
    CHECK(library.isFavorite(QStringLiteral("classes"), QStringLiteral("fighter")));
    bool fighterRowIsFavorite = false;
    for (const auto& row : library.rows()) {
        if (row.toMap().value("id").toString() == QStringLiteral("fighter")) fighterRowIsFavorite = row.toMap().value("favorite").toBool();
    }
    CHECK(fighterRowIsFavorite);

    library.setFavoritesOnly(true);
    REQUIRE(library.rows().size() == 1);
    CHECK(library.rows()[0].toMap().value("id").toString() == QStringLiteral("fighter"));

    library.toggleFavorite(QStringLiteral("classes"), QStringLiteral("fighter"));
    CHECK_FALSE(library.isFavorite(QStringLiteral("classes"), QStringLiteral("fighter")));
    CHECK(library.rows().isEmpty());   // favoritesOnly still on, nothing favorited anymore
}

TEST_CASE("conditions have a category of their own and are not listed again under rules", "[ui][library]") {
    LibraryViewModel library;
    library.setRuleset(QStringLiteral("dnd5e-2014"));
    const auto names = [&](const char* category) {
        library.setCategory(QString::fromLatin1(category));
        QStringList out;
        for (const auto& row : library.rows()) out << row.toMap().value("name").toString();
        return out;
    };
    const QStringList conditions = names("conditions");
    CHECK(conditions.contains(QStringLiteral("Blinded")));
    CHECK(conditions.contains(QStringLiteral("Poisoned")));
    CHECK_FALSE(names("rules").contains(QStringLiteral("Blinded")));   // not twice

    // a condition opens in full from its own category
    library.setCategory(QStringLiteral("conditions"));
    QString blindedId;
    for (const auto& row : library.rows())
        if (row.toMap().value("name").toString() == QStringLiteral("Blinded")) blindedId = row.toMap().value("id").toString();
    REQUIRE_FALSE(blindedId.isEmpty());
    CHECK(library.detail(blindedId).value("title").toString() == QStringLiteral("Blinded"));

    // and a quick search finds it under Conditions
    QString found;
    for (const auto& g : library.search(QStringLiteral("blind"), QString(), QStringLiteral("dnd5e-2014"), 8)) {
        for (const auto& row : g.toMap().value("rows").toList()) {
            if (row.toMap().value("name").toString() == QStringLiteral("Blinded")) found = g.toMap().value("category").toString();
        }
    }
    CHECK(found == QStringLiteral("conditions"));

    // weapon masteries (2024) stay under Rules
    library.setRuleset(QStringLiteral("dnd5e-2024"));
    CHECK(names("rules").size() > 0);
    CHECK_FALSE(names("conditions").isEmpty());
}

TEST_CASE("a condition starred while conditions were filed under rules keeps its star", "[ui][library][cleanup]") {
    QSettings settings;
    settings.setValue(QStringLiteral("favorites"), QStringList{QStringLiteral("rules:blinded"), QStringLiteral("spells:fireball")});
    settings.sync();
    LibraryViewModel library;
    library.setCategory(QStringLiteral("conditions"));
    CHECK(library.isFavorite(QStringLiteral("conditions"), QStringLiteral("blinded")));
    const QStringList kept = QSettings().value(QStringLiteral("favorites")).toStringList();
    CHECK(kept.contains(QStringLiteral("conditions:blinded")));
    CHECK_FALSE(kept.contains(QStringLiteral("rules:blinded")));
    CHECK(kept.contains(QStringLiteral("spells:fireball")));   // others untouched
    QSettings().remove(QStringLiteral("favorites"));
}

TEST_CASE("a category with nothing in it for the ruleset is said to be empty", "[ui][library][cleanup]") {
    LibraryViewModel library;
    library.setRuleset(QStringLiteral("dnd5e-2014"));
    CHECK(library.emptyCategories().contains(QStringLiteral("rules")));     // the 2014 rules have no weapon masteries
    CHECK_FALSE(library.emptyCategories().contains(QStringLiteral("spells")));
    library.setRuleset(QStringLiteral("dnd5e-2024"));
    CHECK_FALSE(library.emptyCategories().contains(QStringLiteral("rules")));
}

// Audit of 2026-12-07, finding 3: a pack record passes import with a member of the wrong kind, and showing it ended the program.
TEST_CASE("a homebrew record with members of the wrong kind is shown, not the end of the program", "[ui][library][security]") {
    auto* store = ContentService::instance().library();
    REQUIRE(store != nullptr);
    store->save("spell", grimoire::OrderedJson{{"id", "hb_odd_spell"}, {"name", "Odd Spell"}, {"level", 1}, {"ritual", "yes"}, {"concentration", 1}});
    store->save("monster", grimoire::OrderedJson{{"id", "hb_odd_monster"}, {"name", "Odd Monster"}, {"skills", {{"stealth", "+5"}}}});
    ContentService::instance().reloadHomebrew();

    LibraryViewModel library;
    library.setRuleset(QStringLiteral("dnd5e-2014"));
    QVariantMap detail;
    REQUIRE_NOTHROW(library.setCategory(QStringLiteral("spells")));
    REQUIRE_NOTHROW(detail = library.detail(QStringLiteral("hb_odd_spell")));
    CHECK(detail.value("title").toString() == QStringLiteral("Odd Spell"));
    REQUIRE_NOTHROW(library.setCategory(QStringLiteral("monsters")));
    REQUIRE_NOTHROW(detail = library.detail(QStringLiteral("hb_odd_monster")));
    CHECK(detail.value("title").toString() == QStringLiteral("Odd Monster"));

    store->remove("spell", "hb_odd_spell");
    store->remove("monster", "hb_odd_monster");
    ContentService::instance().reloadHomebrew();
}
