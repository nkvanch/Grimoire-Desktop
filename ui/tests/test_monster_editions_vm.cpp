// The monsters of both editions on the desktop (2026-12-27; the phone app's monsterEditions.test.tsx): the pickers list one edition at a time, a
// fight and the homebrew shelf find a monster by its id whichever edition it is from, and an attack is read as either edition prints it.
#include "ui/CampaignViewModel.h"
#include "ui/EncounterViewModel.h"
#include "ui/HomebrewViewModel.h"
#include "ui/tests/UiSupport.h"

#include <catch2/catch_test_macros.hpp>

using grimoire::OrderedJson;

namespace {

QStringList idsOf(const QVariantList& rows, const char* key = "id") {
    QStringList out;
    for (const QVariant& r : rows) out << r.toMap().value(QLatin1String(key)).toString();
    return out;
}

} // namespace

TEST_CASE("the monster pickers list the asked edition's monsters, and the person's own that name none", "[ui][encounter][editions]") {
    apptest::library().save("monster", OrderedJson{{"id", "hb_mild_aboleth"}, {"name", "Mild Aboleth"}, {"cr", 1}});
    ContentService::instance().reloadHomebrew();
    const EncounterViewModel tracker;
    const CampaignViewModel campaigns;
    const QString name = QStringLiteral("aboleth");
    for (const auto& [edition, official] : {std::pair("dnd5e-2014", "aboleth"), std::pair("dnd5e-2024", "aboleth_2024")}) {
        INFO(edition);
        const QStringList expected{QStringLiteral("hb_mild_aboleth"), QString::fromLatin1(official)};   // easiest first
        CHECK(idsOf(tracker.findMonsters(name, QString::fromLatin1(edition))) == expected);
        CHECK(idsOf(campaigns.findMonsters(name, QString::fromLatin1(edition))) == expected);
    }
    apptest::library().remove("monster", "hb_mild_aboleth");
    ContentService::instance().reloadHomebrew();
}

TEST_CASE("the tracker takes a monster of either edition and reads its attacks", "[ui][encounter][editions]") {
    EncounterViewModel vm;
    vm.clearEncounter();
    vm.addMonster(QStringLiteral("aboleth_2024"), 1);
    vm.addMonster(QStringLiteral("aboleth"), 1);
    REQUIRE(idsOf(vm.combatants(), "refId") == QStringList{QStringLiteral("aboleth_2024"), QStringLiteral("aboleth")});
    for (const QVariant& c : vm.combatants()) {
        INFO(c.toMap().value("refId").toString().toStdString());
        QVariantMap tentacle;
        for (const QVariant& a : vm.attacksOf(c.toMap().value("id").toString()))
            if (a.toMap().value("name").toString() == QStringLiteral("Tentacle")) tentacle = a.toMap();
        CHECK(tentacle.value("hit").toString() == QStringLiteral("+9"));   // "+9 to hit" in the 2014 rules, "Melee Attack Roll: +9" in the 2024
        CHECK(tentacle.value("damage").toString() == QStringLiteral("2d6+5"));
    }
    vm.clearEncounter();
}

// The look at what is taken listed only the person's own monsters, so one named like an official monster got its id and stood in its place.
TEST_CASE("a homebrew monster named like an official one gets an id of its own", "[ui][homebrew][monster]") {
    HomebrewViewModel vm;
    QVariantMap draft = vm.blankDraft(QStringLiteral("monster"));
    draft.insert("name", "Aboleth");
    const QVariantMap saved = vm.save(QStringLiteral("monster"), draft, QString());
    INFO(saved.value("errors").toStringList().join("; ").toStdString());
    REQUIRE(saved.value("ok").toBool());
    CHECK(saved.value("id").toString() == QStringLiteral("aboleth_2"));
    apptest::library().remove("monster", saved.value("id").toString().toStdString());
    ContentService::instance().reloadHomebrew();
}
