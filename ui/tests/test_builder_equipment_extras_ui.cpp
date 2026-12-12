// CRE-10 in the real window: the Builder's equipment step lets a person give a choice up and take it back, take extra gear that is listed and can be taken
// back, and make a simple custom item, as the phone app's equipment step does.
#include "ui/tests/AppHarness.h"

#include "core/storage/HomebrewLibrary.h"
#include "ui/CharacterViewModel.h"
#include "ui/ContentService.h"

#include <catch2/catch_test_macros.hpp>

#include <QMetaObject>

using namespace apptest;

namespace {

struct Builder {
    App app{QUrl(), QStringLiteral("builder")};
    QObject* flow = nullptr;
    CharacterViewModel* character = nullptr;
    Builder() {
        flow = builderFlow(app);
        character = qobject_cast<CharacterViewModel*>(flow->property("character").value<QObject*>());
        REQUIRE(character != nullptr);
        flow->setProperty("raceId", "human");
        flow->setProperty("backgroundId", "acolyte");
        REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("fighter"))));
        flow->setProperty("charName", "Gear");
        pump(200);
        REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("equipment"))));
        pump(300);
    }
    QVariantMap rowOf(const QString& id) const {
        for (const QVariant& r : character->progression()->choicesOf("equipment"))
            if (r.toMap().value("id").toString() == id) return r.toMap();
        return QVariantMap();
    }
    QString firstEquipmentId() const { return character->progression()->choicesOf("equipment").first().toMap().value("id").toString(); }
};

} // namespace

TEST_CASE("an equipment choice can be given up from its row and changed back", "[app][builder][cre-10]") {
    Builder b;
    const QString id = b.firstEquipmentId();
    REQUIRE_FALSE(id.isEmpty());
    CHECK_FALSE(b.rowOf(id).value("resolved").toBool());
    CHECK_FALSE(b.app.shown(QStringLiteral("equipChange_") + id));

    b.app.click(QStringLiteral("equipSkip_") + id);
    CHECK(b.rowOf(id).value("skipped").toBool());
    CHECK_FALSE(b.app.shown(QStringLiteral("equipSkip_") + id));   // it is made, so it is not given up again
    b.app.wait(QStringLiteral("equipChange_") + id);

    b.app.click(QStringLiteral("equipChange_") + id);
    CHECK_FALSE(b.rowOf(id).value("resolved").toBool());
    CHECK(b.app.shown(QStringLiteral("equipSkip_") + id));
}

TEST_CASE("a choice that was made is changed by taking it back and choosing again", "[app][builder][cre-10]") {
    Builder b;
    const QString id = b.firstEquipmentId();
    // choose its first option in place (since 2026-11-18 the first is the 2014 Acolyte kit, whose one option is "kit", not the fighter armor)
    QVariantList options;
    for (const QVariant& c : b.character->progression()->pendingChoices())
        if (c.toMap().value("id").toString() == id) options = c.toMap().value("options").toList();
    REQUIRE_FALSE(options.isEmpty());
    b.character->progression()->resolvePending(id, QStringLiteral("pick"), QStringList{options.first().toMap().value("id").toString()});
    pump(200);
    REQUIRE(b.rowOf(id).value("resolved").toBool());
    const int carried = b.character->bag()->additionalEquipment().size();   // not extra gear
    b.app.click(QStringLiteral("equipChange_") + id);
    CHECK_FALSE(b.rowOf(id).value("resolved").toBool());
    CHECK(b.character->bag()->additionalEquipment().size() == carried);
}

TEST_CASE("every equipment choice still waiting can be given up at once from the Builder's step", "[app][builder][cre-10]") {
    Builder b;
    b.app.click(QStringLiteral("equipSkipRemaining"));
    for (const QVariant& r : b.character->progression()->choicesOf("equipment")) CHECK(r.toMap().value("resolved").toBool());
    CHECK_FALSE(b.app.shown(QStringLiteral("equipSkipRemaining")));   // nothing left to give up
}

TEST_CASE("extra gear is listed under the equipment and can be taken back", "[app][builder][cre-10]") {
    Builder b;
    CHECK_FALSE(b.app.shown(QStringLiteral("additionalEquipment")));   // nothing extra yet
    b.app.click(QStringLiteral("equipAddExtra"));
    b.app.wait(QStringLiteral("extraItemResults"));
    b.app.type(QStringLiteral("extraItemSearch"), QStringLiteral("dagger"));
    pump(250);
    b.app.clickIn(QStringLiteral("extraItemResults"), QStringLiteral("Dagger"));
    pump(300);

    QQuickItem* list = b.app.wait(QStringLiteral("additionalEquipment"));
    CHECK(b.app.findText(QStringLiteral("Dagger"), list) != nullptr);
    CHECK(b.character->bag()->additionalEquipment().size() == 1);

    b.app.clickIn(QStringLiteral("additionalEquipment"), QStringLiteral("Remove"));
    pump(250);
    CHECK(b.character->bag()->additionalEquipment().isEmpty());
    CHECK_FALSE(b.app.shown(QStringLiteral("additionalEquipment")));
}

TEST_CASE("a simple custom item is made in the step and added as extra gear", "[app][builder][cre-10]") {
    Builder b;
    b.app.click(QStringLiteral("equipCustomItem"));
    b.app.wait(QStringLiteral("customItemName"));
    // nothing typed: nothing can be made
    QQuickItem* create = b.app.wait(QStringLiteral("customItemCreate"));
    CHECK_FALSE(create->property("enabled").toBool());

    b.app.type(QStringLiteral("customItemName"), QStringLiteral("CRE10 Brass Lantern"));
    b.app.type(QStringLiteral("customItemProperties"), QStringLiteral("hooded, brass"));
    b.app.type(QStringLiteral("customItemDescription"), QStringLiteral("A shuttered lamp."));
    CHECK(b.app.wait(QStringLiteral("customItemCreate"))->property("enabled").toBool());
    b.app.click(QStringLiteral("customItemCreate"));
    pump(300);

    const QVariantList extras = b.character->bag()->additionalEquipment();
    REQUIRE(extras.size() == 1);
    CHECK(extras[0].toMap().value("name").toString() == QStringLiteral("CRE10 Brass Lantern"));
    CHECK(extras[0].toMap().value("itemId").toString().startsWith(QStringLiteral("hb_cre10_brass_lantern_")));
    CHECK_FALSE(b.app.shown(QStringLiteral("customItemName")));   // the dialog closed
    b.app.wait(QStringLiteral("additionalEquipment"));
}

TEST_CASE("a second simple custom item starts empty, with none of the first one's text", "[app][builder][cre-10]") {
    Builder b;
    const auto make = [&](const QString& name, const QString& properties, const QString& description) {
        b.app.click(QStringLiteral("equipCustomItem"));
        b.app.wait(QStringLiteral("customItemName"));
        b.app.type(QStringLiteral("customItemName"), name);
        if (!properties.isEmpty()) b.app.type(QStringLiteral("customItemProperties"), properties);
        if (!description.isEmpty()) b.app.type(QStringLiteral("customItemDescription"), description);
        b.app.click(QStringLiteral("customItemCreate"));
        pump(300);
    };
    make(QStringLiteral("Audit Rope"), QStringLiteral("fragile"), QStringLiteral("Fifty feet."));
    make(QStringLiteral("Audit Torch"), QString(), QString());   // the fields look empty: nothing typed in them

    const QVariantList extras = b.character->bag()->additionalEquipment();
    REQUIRE(extras.size() == 2);
    const auto torch = ContentService::instance().library()->load("item", extras[1].toMap().value("itemId").toString().toStdString());
    REQUIRE(torch.has_value());
    CHECK(torch->json["properties"] == grimoire::OrderedJson::array());
    CHECK(torch->json["features"][0]["description"] == "Audit Torch");   // no description typed: the item's name stands for it
}

// ── the options of an equipment choice as cards (CRE-04) ──────────────────────────────────────────────────────────────────

TEST_CASE("an equipment choice offers its options as cards that tell what each gives", "[app][builder][equipment][cre-04]") {
    Builder b;
    // the armor choice: chain mail, or leather armor, a longbow and arrows
    QString armor;
    for (const QVariant& r : b.character->progression()->choicesOf("equipment"))
        if (r.toMap().value("group").toString() == QStringLiteral("Armor")) armor = r.toMap().value("id").toString();
    REQUIRE_FALSE(armor.isEmpty());
    QQuickItem* row = b.app.find(QStringLiteral("choiceRow_") + armor);
    REQUIRE(row != nullptr);
    b.app.click(b.app.findText(QStringLiteral("Choose…"), row));
    pump(300);

    QQuickItem* grid = b.app.wait(QStringLiteral("choiceOptions"));
    CHECK(grid->property("count").toInt() == 2);
    QQuickItem* chain = b.app.findAny(QStringLiteral("equipCard_chain"));
    QQuickItem* leather = b.app.findAny(QStringLiteral("equipCard_leather"));
    REQUIRE(chain != nullptr);
    REQUIRE(leather != nullptr);
    // each card names the items it gives, one to a line
    CHECK(b.app.findText(QStringLiteral("Chain mail"), chain) != nullptr);
    CHECK(b.app.findText(QStringLiteral("Longbow"), leather) != nullptr);
    CHECK(b.app.findText(QStringLiteral("Leather Armor"), leather) != nullptr);
    // side by side when there is room
    CHECK(chain->mapToScene(QPointF(0, 0)).y() == leather->mapToScene(QPointF(0, 0)).y());
    CHECK(chain->mapToScene(QPointF(0, 0)).x() < leather->mapToScene(QPointF(0, 0)).x());

    // clicking a card takes it (the panel closes with the choice made; its cards are gone), and Change lets the other be taken instead
    auto armorRow = [&] {
        for (const QVariant& r : b.character->progression()->choicesOf("equipment"))
            if (r.toMap().value("id").toString() == armor) return r.toMap();
        return QVariantMap();
    };
    b.app.click(chain);
    pump(300);
    CHECK(armorRow().value("resolved").toBool());
    CHECK(armorRow().value("picked").toString().contains(QStringLiteral("Chain"), Qt::CaseInsensitive));
    b.app.click(QStringLiteral("equipChange_") + armor);
    pump(300);
    CHECK_FALSE(armorRow().value("resolved").toBool());
    b.app.click(b.app.findText(QStringLiteral("Choose…"), b.app.find(QStringLiteral("choiceRow_") + armor)));
    pump(300);
    b.app.click(b.app.wait(QStringLiteral("equipCard_leather")));
    pump(300);
    CHECK(armorRow().value("resolved").toBool());
    CHECK(armorRow().value("picked").toString().contains(QStringLiteral("Leather"), Qt::CaseInsensitive));
}

TEST_CASE("a card with a pick still to make says so, and opens the picker", "[app][builder][equipment][cre-04]") {
    Builder b;
    QString weapons;
    for (const QVariant& r : b.character->progression()->choicesOf("equipment"))
        if (r.toMap().value("group").toString() == QStringLiteral("Weapons")) weapons = r.toMap().value("id").toString();
    REQUIRE_FALSE(weapons.isEmpty());
    b.app.click(b.app.findText(QStringLiteral("Choose…"), b.app.find(QStringLiteral("choiceRow_") + weapons)));
    pump(300);
    QQuickItem* two = b.app.wait(QStringLiteral("equipCard_two_martial"));
    CHECK(b.app.findText(QStringLiteral("choose 2 martial weapons"), two) != nullptr);
    QQuickItem* withShield = b.app.findAny(QStringLiteral("equipCard_weapon_shield"));
    REQUIRE(withShield != nullptr);
    CHECK(b.app.findText(QStringLiteral("Shield"), withShield) != nullptr);
    CHECK(b.app.findText(QStringLiteral("+ choose 1 martial weapon"), withShield) != nullptr);
    b.app.click(two);
    pump(400);
    // the picker for the weapons takes its place
    CHECK(b.app.findAny(QStringLiteral("itemFilterList")) != nullptr);
}
