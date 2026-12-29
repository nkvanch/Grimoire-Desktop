// The sheet's own small rules that the phone app keeps in its screens rather than its engine: the notes, and what the native sheet
// refuses (a cantrip is never prepared; a character who knows spells does not prepare them).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

CharacterDocument fixture(const char* file) {
    const auto parsed = CharacterDocument::parse(testsupport::readFixture(file));
    REQUIRE(parsed.document.has_value());
    return *parsed.document;
}
CharacterDocument wizard() { return fixture("characters/TEST-Wizard-2014-L5.json"); }

const ItemCatalog& packs() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c;
        for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
            c.addPack(OrderedJson::parse(testsupport::readFixture(file)));
        }
        return c;
    }();
    return catalog;
}

} // namespace

TEST_CASE("notes are kept as the phone app keeps them: one JSON text with the three notes and when each was edited", "[sheet][notes]") {
    CharacterDocument doc = wizard();
    doc.entity()["notes"] = "";

    setNote(doc, "backstory", "Raised by owls.", 1000, &packs());
    CHECK(doc.entity()["notes"].get<std::string>() == R"({"backstory":"Raised by owls.","sessionNotes":"","personalNotes":"","backstoryUpdatedAt":1000})");

    setNote(doc, "sessionNotes", "Crossed the ford.", 2000, &packs());
    const Notes notes = readNotes(doc.entity());
    CHECK(notes.backstory == "Raised by owls.");
    CHECK(notes.sessionNotes == "Crossed the ford.");
    CHECK(notes.backstoryUpdatedAt == 1000);
    CHECK(notes.sessionNotesUpdatedAt == 2000);
    CHECK_FALSE(notes.personalNotesUpdatedAt.has_value());
}

TEST_CASE("a notes text that is not JSON reads as the backstory and is kept when another note is saved", "[sheet][notes]") {
    CharacterDocument doc = wizard();
    doc.entity()["notes"] = "Just some old text.";
    CHECK(readNotes(doc.entity()).backstory == "Just some old text.");

    setNote(doc, "personalNotes", "Buy rope.", 5, &packs());
    const Notes notes = readNotes(doc.entity());
    CHECK(notes.backstory == "Just some old text.");
    CHECK(notes.personalNotes == "Buy rope.");

    CHECK_FALSE(setNote(doc, "bogus", "x", 6, &packs()).changed);
}

TEST_CASE("the native sheet will not prepare a cantrip, or prepare for a character who knows their spells", "[sheet][prepare]") {
    CharacterDocument doc = wizard();
    CHECK(isPreparedCaster(doc.entity(), &packs()));
    const SheetResult cantrip = togglePrepared(doc, "firebolt", &packs());
    CHECK_FALSE(cantrip.changed);

    const SheetResult leveled = togglePrepared(doc, "shield", &packs());
    CHECK(leveled.changed);
    bool has = false;
    for (const auto& p : doc.entity()["spellcasting"]["prepared"]) has = has || p == "shield";
    CHECK(has);

    // a character with no class that prepares from a list
    CharacterDocument bard = wizard();
    bard.entity()["identity"]["classes"] = OrderedJson::array({OrderedJson{{"classId", "bard"}, {"subclassId", nullptr}, {"level", 5}}});
    bard.entity()["identity"]["classId"] = "bard";
    CHECK_FALSE(isPreparedCaster(bard.entity(), &packs()));
    CHECK_FALSE(togglePrepared(bard, "shield", &packs()).changed);
}

TEST_CASE("a form's own defenses halve the damage it takes", "[sheet][wildshape][req-PARITY-006]") {
    const auto parsed = CharacterDocument::parse(testsupport::readFixture("characters/TEST-Druid-4.json"));
    REQUIRE(parsed.ok());
    CharacterDocument druid = *parsed.document;
    REQUIRE(packs().findBeastForm("air_elemental") != nullptr);
    CHECK(startWildShape(druid, "air_elemental", &packs()));
    CHECK(druid.entity()["wildShapeState"]["beastHp"] == 90);
    const HpChange change = applyWildShapeDamage(druid, 10, "lightning", false, &packs());
    INFO(change.note);
    CHECK(druid.entity()["wildShapeState"]["beastHp"] == 85);
}

TEST_CASE("healing in a 2014 form heals the form, not the druid beneath it", "[sheet][wildshape][req-PARITY-006]") {
    CharacterDocument druid = fixture("characters/TEST-Druid-4.json");
    const int own = druid.entity()["resources"]["hp"]["current"].get<int>();
    REQUIRE(startWildShape(druid, "air_elemental", &packs()));
    applyWildShapeDamage(druid, 30, "", false, &packs());
    REQUIRE(druid.entity()["wildShapeState"]["beastHp"] == 60);
    CHECK(applyHealing(druid, 7).applied == 7);
    CHECK(druid.entity()["wildShapeState"]["beastHp"] == 67);
    CHECK(applyHealing(druid, 500).applied == 23);
    CHECK(druid.entity()["wildShapeState"]["beastHp"] == 90);
    CHECK(druid.entity()["resources"]["hp"]["current"] == own);
}

TEST_CASE("a 2024 druid keeps its own hit points in a form", "[sheet][wildshape][req-PARITY-006]") {
    CharacterDocument druid = fixture("synthetic/choices-5e24-druid_2024-L8.json");
    OrderedJson& hp = druid.entity()["resources"]["hp"];
    hp["current"] = 40;
    hp["maximum"] = 50;
    hp["temp"] = 3;
    REQUIRE(startWildShape(druid, "brown_bear_2024", &packs()));
    CHECK(druid.entity()["wildShapeState"]["beastHpMax"] == 0);
    CHECK(druid.entity()["resources"]["hp"]["temp"] == 8);   // the druid level

    applyWildShapeDamage(druid, 10, "", false, &packs());
    CHECK(druid.entity()["resources"]["hp"]["current"] == 38);
    CHECK(druid.entity()["wildShapeState"]["active"] == true);
    CHECK(applyHealing(druid, 5).applied == 5);
    CHECK(druid.entity()["resources"]["hp"]["current"] == 43);

    const HpChange fell = applyWildShapeDamage(druid, 60, "", false, &packs());   // nobody holds a form while unconscious
    INFO(fell.note);
    CHECK(druid.entity()["resources"]["hp"]["current"] == 0);
    CHECK(druid.entity()["wildShapeState"].is_null());
}

TEST_CASE("a homebrew condition can be put on a character and takes its effects with it", "[sheet][homebrew][req-PARITY-006]") {
    ItemCatalog catalog = packs();
    OrderedJson draft = OrderedJson::parse(R"({"name":"Frostbound","description":"The cold has you.","traits":[
        {"localId":"t1","name":"Numb","effectKind":"ac_bonus","acBonusAmount":"-1"}]})");
    const OrderedJson record = compileConditionFields(draft, "frostbound");
    catalog.setHomebrew("condition", record);
    REQUIRE(catalog.findCondition("frostbound", "dnd5e-2014") != nullptr);

    CharacterDocument doc = wizard();
    const int before = doc.entity()["derived"]["ac"].get<int>();
    const SheetResult added = applyCondition(doc, "frostbound", std::nullopt, &catalog);
    CHECK(added.changed);
    CHECK(doc.entity()["derived"]["ac"].get<int>() == before - 1);

    removeCondition(doc, "frostbound", &catalog);
    CHECK(doc.entity()["derived"]["ac"].get<int>() == before);
}

// ── loadouts (G07) ───────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a loadout captures what's worn and prepared, and applying it restores exactly that", "[sheet][loadout][req-G07]") {
    CharacterDocument doc = wizard();
    const ItemCatalog& catalog = packs();

    REQUIRE(equipItem(doc, testsupport::ids(), "quarterstaff", "", &catalog).changed);
    OrderedJson& prepared = doc.entity()["spellcasting"]["prepared"];
    prepared = OrderedJson::array({"magic_missile"});

    captureLoadout(doc, testsupport::ids(), "Battle gear");
    REQUIRE(doc.entity()["loadouts"].size() == 1);
    const std::string loadoutId = doc.entity()["loadouts"][0].value("id", std::string());
    CHECK(doc.entity()["loadouts"][0]["equippedItemInstanceIds"].size() == 1);
    CHECK(doc.entity()["loadouts"][0]["preparedSpellIds"] == OrderedJson::array({"magic_missile"}));

    // change state away from the loadout
    REQUIRE(unequipItem(doc, "quarterstaff", "", &catalog).changed);
    doc.entity()["spellcasting"]["prepared"] = OrderedJson::array();
    CHECK(doc.entity()["inventory"]["equipped"].empty());

    const SheetResult applied = applyLoadout(doc, testsupport::ids(), loadoutId, &catalog);
    CHECK(applied.changed);
    CHECK(doc.entity()["inventory"]["equipped"].size() == 1);
    CHECK(doc.entity()["inventory"]["equipped"][0].value("itemId", std::string()) == "quarterstaff");
    CHECK(doc.entity()["spellcasting"]["prepared"] == OrderedJson::array({"magic_missile"}));

    // re-applying the same loadout from its own resulting state is a no-op, not an error
    const SheetResult reapplied = applyLoadout(doc, testsupport::ids(), loadoutId, &catalog);
    CHECK(doc.entity()["inventory"]["equipped"].size() == 1);
    (void)reapplied;

    REQUIRE(deleteLoadout(doc, loadoutId));
    CHECK(doc.entity()["loadouts"].empty());
    CHECK_FALSE(deleteLoadout(doc, loadoutId));
    CHECK_FALSE(applyLoadout(doc, testsupport::ids(), loadoutId, &catalog).changed);
}

TEST_CASE("applying a loadout drops a prepared spell the character no longer knows", "[sheet][loadout][req-G07]") {
    CharacterDocument doc = wizard();
    const ItemCatalog& catalog = packs();
    doc.entity()["spellcasting"]["prepared"] = OrderedJson::array({"shield"});
    captureLoadout(doc, testsupport::ids(), "Old spells");
    const std::string loadoutId = doc.entity()["loadouts"][0].value("id", std::string());

    // the loadout's own saved list is tampered with a spell the character has since forgotten
    doc.entity()["loadouts"][0]["preparedSpellIds"] = OrderedJson::array({"shield", "fireball"});
    doc.entity()["spellcasting"]["prepared"] = OrderedJson::array();

    applyLoadout(doc, testsupport::ids(), loadoutId, &catalog);
    CHECK(doc.entity()["spellcasting"]["prepared"] == OrderedJson::array({"shield"}));   // fireball silently dropped
}
