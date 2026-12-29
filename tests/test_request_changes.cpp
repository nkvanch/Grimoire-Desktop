// Applying a DM's change request once a joined player has accepted or modified it (G21 part 2a; src/session/
// entityAdapter.ts's applyChangesToEntity). No networking here -- the wire shape is already covered end to end in
// tests/test_session_peer.cpp; this tests the character-side mutation itself, against a real bundled-content
// character, same pattern as tests/test_companion.cpp.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/RequestChanges.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::loadCharacter;

using testsupport::srdItems;

CharacterDocument fighter() { return loadCharacter("synthetic/choices-5e-fighter-L1.json"); }

} // namespace

TEST_CASE("hp and max_hp changes stay within the character's hit points", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    REQUIRE(doc.entity()["resources"]["hp"]["current"] == 12);
    REQUIRE(doc.entity()["resources"]["hp"]["maximum"] == 12);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", -5}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["current"] == 7);

    // clamped at 0, not negative
    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", -100}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["current"] == 0);

    // clamped at maximum, not above
    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", 100}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["current"] == 12);

    // max_hp lowers the ceiling (floor 1) and re-clamps current along with it
    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "max_hp"}, {"delta", -10}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["maximum"] == 2);
    CHECK(doc.entity()["resources"]["hp"]["current"] == 2);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "max_hp"}, {"delta", -50}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["maximum"] == 1);   // never below 1
}

TEST_CASE("damage and healing a DM sends are taken as on the sheet", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();   // 12 of 12
    const auto resources = [&]() -> OrderedJson& { return doc.entity()["resources"]; };   // read anew: a hit may add members to the character
    const auto send = [&](int delta, bool deathSavesPersist = false) {
        applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", delta}}}), &srdItems(), deathSavesPersist);
    };

    SECTION("temporary hit points go first") {
        resources()["hp"]["temp"] = 5;
        send(-8);
        CHECK(resources()["hp"]["temp"] == 0);
        CHECK(resources()["hp"]["current"] == 9);
    }

    SECTION("damage at 0 is a failed death save, and healing from 0 ends the saves") {
        send(-12);
        send(-1);
        CHECK(resources()["deathSaves"]["failures"] == 1);
        send(4);
        CHECK(resources()["hp"]["current"] == 4);
        CHECK(resources()["deathSaves"]["failures"] == 0);
    }

    SECTION("the campaign's house rule keeps the failures") {
        send(-12);
        send(-1);
        send(4, true);
        CHECK(resources()["deathSaves"]["failures"] == 1);
    }

    SECTION("a beast form with hit points of its own takes both, and what is over carries to the character") {
        doc.entity()["wildShapeState"] = OrderedJson{{"active", true}, {"formId", "none"}, {"beastHp", 20}, {"beastHpMax", 20}};
        send(-10);
        CHECK(doc.entity()["wildShapeState"]["beastHp"] == 10);
        CHECK(doc.entity()["resources"]["hp"]["current"] == 12);
        send(3);
        CHECK(doc.entity()["wildShapeState"]["beastHp"] == 13);
        send(-15);
        CHECK_FALSE(formHasHitPoints(doc.entity()));
        CHECK(doc.entity()["resources"]["hp"]["current"] == 10);
    }
}

TEST_CASE("temp_hp never stacks, only a larger pool replaces the current one", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "temp_hp"}, {"amount", 5}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["temp"] == 5);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "temp_hp"}, {"amount", 3}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["temp"] == 5);   // smaller pool: unchanged

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "temp_hp"}, {"amount", 8}}}), &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["temp"] == 8);   // larger pool: replaces it
}

TEST_CASE("an ability delta is floor-clamped at 1", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    REQUIRE(doc.entity()["stats"]["str"] == 15);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "ability"}, {"ability", "str"}, {"delta", 2}}}), &srdItems());
    CHECK(doc.entity()["stats"]["str"] == 17);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "ability"}, {"ability", "str"}, {"delta", -100}}}), &srdItems());
    CHECK(doc.entity()["stats"]["str"] == 1);
}

TEST_CASE("an exhaustion delta is clamped to [0, 6]", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    REQUIRE(doc.entity()["conditionMonitor"]["exhaustion"] == 0);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "exhaustion"}, {"delta", 2}}}), &srdItems());
    CHECK(doc.entity()["conditionMonitor"]["exhaustion"] == 2);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "exhaustion"}, {"delta", 100}}}), &srdItems());
    CHECK(doc.entity()["conditionMonitor"]["exhaustion"] == 6);

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "exhaustion"}, {"delta", -100}}}), &srdItems());
    CHECK(doc.entity()["conditionMonitor"]["exhaustion"] == 0);
}

TEST_CASE("condition_add and condition_remove go through the real catalog", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    const auto hasPoisoned = [&] {
        for (const auto& c : doc.entity()["conditionMonitor"]["active"]) {
            if (c.value("id", std::string()) == "poisoned") return true;
        }
        return false;
    };
    CHECK_FALSE(hasPoisoned());

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "condition_add"}, {"conditionId", "poisoned"}}}), &srdItems());
    CHECK(hasPoisoned());

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "condition_remove"}, {"conditionId", "poisoned"}}}), &srdItems());
    CHECK_FALSE(hasPoisoned());
}

TEST_CASE("a hit says what save it leaves for someone who concentrates, on the sheet and in a room alike", "[requestchanges][concentration][audit]") {
    // SRD 5.1, Concentration: DC 10 or half the damage taken, whichever is higher; being incapacitated ends it
    CharacterDocument doc = fighter();
    doc.entity()["resources"]["hp"] = OrderedJson{{"current", 60}, {"maximum", 60}, {"temp", 0}};
    const auto send = [&](int delta) { return applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "hp"}, {"delta", delta}}}), &srdItems()); };
    CHECK(send(-24).empty());   // nobody concentrates

    doc.entity()["spellcasting"]["concentrating"] = "bless";
    CHECK(send(-7) == "Concentration: Constitution save, DC 10");
    CHECK(applyDamage(doc, 24, {}, &srdItems()).reminder == "Concentration: Constitution save, DC 12");
    CHECK(send(-1).ends_with("DC 10"));
    CHECK(send(3).empty());   // healing
    CHECK(send(-24) == "At 0 hit points concentration ends");
}

TEST_CASE("a hit that ends a beast form is one concentration save, for the whole hit", "[requestchanges][concentration][audit]") {
    CharacterDocument doc = loadCharacter("synthetic/sheet-ws-damage-absorbed.json");
    doc.entity()["spellcasting"]["concentrating"] = "bless";
    doc.entity()["resources"]["hp"] = OrderedJson{{"current", 90}, {"maximum", 90}, {"temp", 0}};
    doc.entity()["wildShapeState"]["beastHp"] = 6;
    CHECK(applyWildShapeDamage(doc, 46, {}, false, &srdItems()).reminder == "Concentration: Constitution save, DC 23");
    CHECK(doc.entity()["resources"]["hp"]["current"] == 50);
}

TEST_CASE("concentration_break actually ends a real active concentration", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    doc.entity()["spellcasting"]["concentrating"] = "shield_of_faith";
    REQUIRE(doc.entity()["spellcasting"]["concentrating"] == "shield_of_faith");

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "concentration_break"}}}), &srdItems());
    CHECK(doc.entity()["spellcasting"]["concentrating"].is_null());
}

TEST_CASE("stabilize resets death saves and marks the character stable", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    doc.entity()["resources"]["deathSaves"]["successes"] = 1;
    doc.entity()["resources"]["deathSaves"]["failures"] = 2;
    doc.entity()["resources"]["deathSaves"]["stable"] = false;

    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "stabilize"}}}), &srdItems());
    CHECK(doc.entity()["resources"]["deathSaves"]["successes"] == 0);
    CHECK(doc.entity()["resources"]["deathSaves"]["failures"] == 0);
    CHECK(doc.entity()["resources"]["deathSaves"]["stable"] == true);
}

TEST_CASE("heroic_inspiration sets the same field a long rest's own grant sets", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    CHECK_FALSE(doc.entity().value("heroicInspiration", false));
    applyRequestedChanges(doc, OrderedJson::array({OrderedJson{{"kind", "heroic_inspiration"}}}), &srdItems());
    CHECK(doc.entity()["heroicInspiration"] == true);
}

TEST_CASE("several changes in one request all apply, and an unknown kind is ignored rather than refusing the rest", "[requestchanges][req-G21]") {
    CharacterDocument doc = fighter();
    const OrderedJson changes = OrderedJson::array({
        OrderedJson{{"kind", "hp"}, {"delta", -10}},
        OrderedJson{{"kind", "condition_add"}, {"conditionId", "poisoned"}},
        OrderedJson{{"kind", "something_future_versions_added"}},
        OrderedJson{{"kind", "heroic_inspiration"}},
    });
    applyRequestedChanges(doc, changes, &srdItems());
    CHECK(doc.entity()["resources"]["hp"]["current"] == 2);
    CHECK(doc.entity()["heroicInspiration"] == true);
    bool hasPoisoned = false;
    for (const auto& c : doc.entity()["conditionMonitor"]["active"]) {
        if (c.value("id", std::string()) == "poisoned") hasPoisoned = true;
    }
    CHECK(hasPoisoned);
}
