// What a card or a resource is, shown when its name is clicked on the sheet (as the phone app since 53bd35f; found 2026-11-15: on the desktop a card's
// text showed only when a choice had to be made first, and a resource's never).
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

namespace {

QString shownText(App& app) {
    QQuickItem* text = app.find(QStringLiteral("aboutText"));
    return text ? text->property("text").toString() : QString();
}

} // namespace

TEST_CASE("clicking an ability's name or a resource's name shows what it does", "[app][about]") {
    App app(wizard());
    CharacterViewModel* vm = viewModelOf(app);

    QString cardId, poolId;
    for (const QVariant& c : vm->play()->actionCards())
        if (c.toMap().value("name").toString() == QStringLiteral("Arcane Recovery")) cardId = c.toMap().value("featureId").toString();
    for (const QVariant& r : vm->play()->resourcePools())
        if (r.toMap().value("name").toString().contains(QStringLiteral("Arcane Recovery"))) poolId = r.toMap().value("id").toString();
    REQUIRE_FALSE(cardId.isEmpty());
    REQUIRE_FALSE(poolId.isEmpty());

    app.click(app.wait(QStringLiteral("cardName_") + cardId));
    REQUIRE(app.shown(QStringLiteral("aboutPopup")));
    CHECK(shownText(app).length() > 20);
    app.clickText(QStringLiteral("Close"));
    pump(200);
    CHECK_FALSE(app.shown(QStringLiteral("aboutPopup")));

    app.click(app.wait(QStringLiteral("resourceName_") + poolId));
    REQUIRE(app.shown(QStringLiteral("aboutPopup")));
    CHECK(shownText(app).length() > 20);
}

// asked 2026-11-19: AC and Speed at the top explain themselves as Initiative does
TEST_CASE("clicking AC or Speed at the top of the sheet shows what makes the number", "[app][about][explain]") {
    App app(wizard());
    CharacterViewModel* vm = viewModelOf(app);
    for (const auto& [name, label, value] : {std::tuple<QString, QString, int>{QStringLiteral("AC"), QStringLiteral("Armor"), vm->armorClass()},
                                             {QStringLiteral("SPEED"), QStringLiteral("Speed"), vm->speed()}}) {
        INFO(name.toStdString());
        app.click(app.wait(QStringLiteral("explainTop_") + name));
        pump(200);
        QQuickItem* title = app.findText(label + QStringLiteral(" = ") + QString::number(value));
        REQUIRE(title != nullptr);
        CHECK(title->isVisible());
        QQuickItem* empty = app.findText(QStringLiteral("Nothing is contributing to this number yet."));
        CHECK((empty == nullptr || !empty->isVisible()));
        app.clickText(QStringLiteral("Close"));
        pump(200);
    }
}

// asked 2026-11-19: favorite spells, attacks and weapons in the middle column. A star on a card puts it there; Undo takes it back.
TEST_CASE("a starred ability or spell is listed under the favorites, by kind, and Undo takes the star back", "[app][favorites]") {
    App app(wizard());
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(app.wait(QStringLiteral("favoritesCard")) != nullptr);
    CHECK(vm->play()->favoriteGroups().isEmpty());

    QString abilityId, spellId, spellName;
    for (const QVariant& c : vm->play()->actionCards())
        if (c.toMap().value("name").toString() == QStringLiteral("Arcane Recovery")) abilityId = c.toMap().value("featureId").toString();
    REQUIRE_FALSE(abilityId.isEmpty());
    REQUIRE_FALSE(vm->play()->spellCards().isEmpty());
    spellId = vm->play()->spellCards()[0].toMap().value("featureId").toString();
    spellName = vm->play()->spellCards()[0].toMap().value("name").toString();

    app.click(app.wait(QStringLiteral("cardStar_") + abilityId));
    pump(200);
    app.click(app.wait(QStringLiteral("cardStar_") + spellId));
    pump(200);
    QStringList groups;
    for (const QVariant& g : vm->play()->favoriteGroups()) groups << g.toMap().value("group").toString();
    CHECK(groups == QStringList({QStringLiteral("spells"), QStringLiteral("abilities")}));   // spells first, as asked
    QQuickItem* spells = app.wait(QStringLiteral("favorites_spells"));
    CHECK(app.findText(spellName, spells) != nullptr);

    vm->undo();
    pump(200);
    CHECK(vm->play()->favoriteGroups().size() == 1);   // the spell's star is taken back, the ability keeps its own
}
