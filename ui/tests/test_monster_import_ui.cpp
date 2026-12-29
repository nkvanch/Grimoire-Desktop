// "Import monsters" on the homebrew page (2026-12-28): paste a stat block, see what was found, add it, and it opens in the builder.
#include "ui/ContentService.h"
#include "ui/tests/AppHarness.h"

using namespace apptest;

namespace {
const char* const kStalker = "Mire Stalker\nLarge monstrosity, unaligned\nArmor Class 14 (natural armor)\nHit Points 45 (6d10 + 12)\nSpeed 30 ft.\n"
                             "STR DEX CON INT WIS CHA\n16 (+3) 12 (+1) 14 (+2) 3 (-4) 12 (+1) 6 (-2)\nChallenge 2 (450 XP)\nActions\n"
                             "Bite. Melee Weapon Attack: +5 to hit, reach 5 ft., one target. Hit: 8 (1d10 + 3) piercing damage.\n";
}

TEST_CASE("a pasted stat block becomes a monster that opens in the builder", "[app][homebrew][monster-import]") {
    App app(QUrl(), QStringLiteral("homebrew"));
    app.clickText(QStringLiteral("Import monsters"));
    QQuickItem* text = app.wait(QStringLiteral("monsterText"));
    CHECK_FALSE(app.wait(QStringLiteral("monstersAdd"))->isEnabled());

    text->setProperty("text", QStringLiteral("Only a story."));
    CHECK(waitFor([&] { return app.shown(QStringLiteral("monsterNone")); }));
    text->setProperty("text", QString::fromLatin1(kStalker) + QString::fromLatin1(kStalker).replace("Mire Stalker", "Bog Imp"));
    REQUIRE(waitFor([&] { return app.wait(QStringLiteral("monstersAdd"))->property("text").toString() == QStringLiteral("Add 2 monsters"); }));
    app.click(QStringLiteral("monstersAll"));
    CHECK_FALSE(app.wait(QStringLiteral("monstersAdd"))->isEnabled());
    app.clickText(QStringLiteral("Mire Stalker"));
    CHECK(app.wait(QStringLiteral("monstersAdd"))->property("text").toString() == QStringLiteral("Add monster"));

    app.click(QStringLiteral("monstersAdd"));
    REQUIRE(waitFor([&] { return app.findText(QStringLiteral("Mire Stalker")) != nullptr && !app.shown(QStringLiteral("monsterText")); }));
    CHECK(library().load("monster", "mire_stalker"));
    CHECK_FALSE(library().load("monster", "bog_imp"));
    library().remove("monster", "mire_stalker");
    ContentService::instance().reloadHomebrew();
}
