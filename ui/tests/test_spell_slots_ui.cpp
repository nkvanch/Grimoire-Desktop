// The spell slots on the sheet do not wait for a spell: a new cleric with nothing prepared sees both of theirs (backlog of 2026-12-28).
#include "ui/tests/AppHarness.h"

using namespace apptest;

TEST_CASE("a cleric with no spell prepared sees both first-level slots, and can spend one", "[app][slots]") {
    App app(QUrl(), QStringLiteral("sheet"));
    CharacterViewModel* vm = viewModelOf(app);
    const QVariantMap stats{{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 8}, {"wis", 15}, {"cha", 13}};
    const QString why = vm->creation()->createNew({{"name", "Mira"},
                                                   {"rulesetId", "dnd5e-2014"},
                                                   {"classId", "cleric"},
                                                   {"raceId", "human"},
                                                   {"backgroundId", "acolyte"},
                                                   {"level", 1},
                                                   {"stats", stats}});
    REQUIRE(why.isEmpty());
    pump(300);
    REQUIRE(vm->spells()->spellSlots().size() == 1);
    CHECK(app.findText(QStringLiteral("Spell slots")) != nullptr);
    CHECK(app.findText(QStringLiteral("Level 1")) != nullptr);
    const auto free = [&] {
        const QVariantMap slot = vm->spells()->spellSlots()[0].toMap();
        return slot["total"].toInt() - slot["used"].toInt();
    };
    CHECK(free() == 2);
    app.click(app.findText(QStringLiteral("Spend")));
    pump(200);
    CHECK(free() == 1);
}
