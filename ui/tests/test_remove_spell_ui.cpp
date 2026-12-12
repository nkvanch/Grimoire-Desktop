// Removing a spell from the sheet in the real window: a spell's name opens its details, "Remove spell" asks first, and Undo brings it back (as the phone
// app since b951f5b; found 2026-11-15: the desktop had no way to remove a spell).
#include "ui/tests/AppHarness.h"

#include "ui/CharacterViewModel.h"

#include <catch2/catch_test_macros.hpp>

using namespace apptest;

namespace {

bool hasSpellCard(const CharacterViewModel& vm, const QString& id) {
    for (const QVariant& c : vm.play()->spellCards())
        if (c.toMap().value("featureId").toString() == id) return true;
    return false;
}

} // namespace

TEST_CASE("a spell is removed from its details on the sheet, after asking, and Undo brings it back", "[app][spells][remove-spell]") {
    App app(wizard());
    CharacterViewModel* vm = viewModelOf(app);
    REQUIRE(vm->spells()->addSpell(QStringLiteral("magic_missile")).isEmpty());
    pump(300);
    REQUIRE(hasSpellCard(*vm, QStringLiteral("magic_missile")));

    // asked first: keeping it changes nothing
    app.click(app.wait(QStringLiteral("cardName_magic_missile")));
    app.click(app.wait(QStringLiteral("spellRemove")));
    REQUIRE(app.shown(QStringLiteral("spellRemoveConfirm")));
    app.click(app.wait(QStringLiteral("spellRemoveKeep")));
    CHECK(hasSpellCard(*vm, QStringLiteral("magic_missile")));

    app.click(app.wait(QStringLiteral("spellRemove")));
    app.click(app.wait(QStringLiteral("spellRemoveConfirm")));
    pump(300);
    CHECK_FALSE(hasSpellCard(*vm, QStringLiteral("magic_missile")));
    CHECK_FALSE(app.shown(QStringLiteral("spellDrawerBody")));   // the drawer closed

    vm->undo();
    pump(300);
    CHECK(hasSpellCard(*vm, QStringLiteral("magic_missile")));
}

TEST_CASE("removing a spell the character does not have says so and changes nothing", "[app][spells][remove-spell]") {
    App app(wizard());
    CharacterViewModel* vm = viewModelOf(app);
    CHECK_FALSE(vm->spells()->removeSpell(QStringLiteral("wish")).isEmpty());
}
