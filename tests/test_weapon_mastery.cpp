// 2024 Weapon Mastery (C27) -- src/content/weaponMastery.ts, src/engine/weaponMastery.ts. Capacity/eligibility read straight
// from the bundled class content's own stat_modifier effects; what the player picked is the only tracked state.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/WeaponMastery.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::loadCharacter;

using testsupport::srdItems;

} // namespace

TEST_CASE("a character with no Weapon Mastery feature has zero capacity and no eligible weapons", "[weaponmastery][req-C27]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");   // 2014 fighter, no mastery feature
    CHECK(weaponMasteryCapacity(doc, &srdItems()) == 0);
    CHECK(weaponMasteryRules(doc, &srdItems()).empty());
    CHECK(eligibleMasteryWeapons(doc, &srdItems()).empty());
    CHECK(masteredWeaponIds(doc, &srdItems()).empty());
}

TEST_CASE("a 2024 Fighter's Weapon Mastery feature grants capacity and the \"any\" rule", "[weaponmastery][req-C27]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    CHECK(weaponMasteryCapacity(doc, &srdItems()) == 4);
    const auto rules = weaponMasteryRules(doc, &srdItems());
    REQUIRE(rules.size() == 1);
    CHECK(rules[0] == "any");
    // "any" means every real weapon in the table qualifies
    CHECK(eligibleMasteryWeapons(doc, &srdItems()).size() == weaponMasteryTable().size());
}

TEST_CASE("setWeaponMasteryPicks drops unknown/ineligible/duplicate ids and cuts to capacity", "[weaponmastery][req-C27]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");   // capacity 4, rule "any"
    setWeaponMasteryPicks(doc, {"greataxe", "greataxe", "not_a_real_weapon", "rapier", "longsword", "dagger", "mace"}, &srdItems());
    const auto mastered = masteredWeaponIds(doc, &srdItems());
    CHECK(mastered.size() == 4);   // cut to capacity; the duplicate and the unknown id never counted against it
    CHECK(mastered[0] == "greataxe");
    CHECK(mastered[1] == "rapier");
    CHECK(mastered[2] == "longsword");
    CHECK(mastered[3] == "dagger");
}

TEST_CASE("a stale pick is read around (not deleted) when the capacity shrinks", "[weaponmastery][req-C27]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    setWeaponMasteryPicks(doc, {"greataxe"}, &srdItems());
    REQUIRE(masteredWeaponIds(doc, &srdItems()) == std::vector<std::string>{"greataxe"});

    // strip the Weapon Mastery feature entirely -- capacity drops to 0, the stored pick is untouched
    OrderedJson kept = OrderedJson::array();
    for (const auto& f : doc.entity()["features"]) {
        if (f.value("id", std::string()) != "fighter_2024_weapon_mastery") kept.push_back(f);
    }
    doc.entity()["features"] = kept;
    CHECK(weaponMasteryCapacity(doc, &srdItems()) == 0);
    CHECK(masteredWeaponIds(doc, &srdItems()).empty());
    REQUIRE(doc.entity()["weaponMastery"]["picks"].is_array());
    CHECK(doc.entity()["weaponMastery"]["picks"][0] == "greataxe");   // still there, just not currently usable
}

TEST_CASE("masteryPropertyFor finds the mastered weapon's own property, tolerant of id or display-name casing", "[weaponmastery][req-C27]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    setWeaponMasteryPicks(doc, {"greataxe"}, &srdItems());
    CHECK(masteryPropertyFor(doc, "greataxe", &srdItems()) == "cleave");
    CHECK(masteryPropertyFor(doc, "Greataxe", &srdItems()) == "cleave");
    CHECK(masteryPropertyFor(doc, "rapier", &srdItems()).empty());   // eligible, but not one of the character's picks
    CHECK(masteryPropertyFor(doc, "not_a_weapon", &srdItems()).empty());
}

TEST_CASE("weaponMasteryEntryFor normalises a display name the same way the id form already is", "[weaponmastery][req-C27]") {
    const WeaponMasteryEntry* byId = weaponMasteryEntryFor("war_pick");
    const WeaponMasteryEntry* byName = weaponMasteryEntryFor("War Pick");
    REQUIRE(byId != nullptr);
    REQUIRE(byName != nullptr);
    CHECK(byId == byName);
    CHECK(byId->mastery == "sap");
    CHECK(weaponMasteryEntryFor("not-a-real-weapon") == nullptr);
}

TEST_CASE("masteryRuleText has an entry for every one of the 8 mastery properties", "[weaponmastery][req-C27]") {
    const auto& rules = masteryRuleText();
    for (const char* property : {"cleave", "graze", "nick", "push", "sap", "slow", "topple", "vex"}) {
        INFO(property);
        CHECK(rules.count(property) == 1);
        CHECK_FALSE(rules.at(property).empty());
    }
}
