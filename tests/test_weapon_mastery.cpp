// 2024 Weapon Mastery (C27) -- src/content/weaponMastery.ts, src/engine/weaponMastery.ts. Capacity/eligibility read straight
// from the bundled class content's own stat_modifier effects; what the player picked is the only tracked state.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/WeaponMastery.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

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

TEST_CASE("a pack weapon type is masterable through the pack item that carries its mastery, as on the phone", "[weaponmastery][req-C27]") {
    ItemCatalog catalog = srdItems();
    // paired by name (case-insensitive), since no item has the type's id
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "sky_lance"}, {"name", "Sky Lance"}, {"martial", true}, {"ranged", false}});
    catalog.setHomebrew("item", OrderedJson{{"id", "sky_lance_item"},
                                            {"name", "sky lance"},
                                            {"rulesetId", "dnd5e-2024"},
                                            {"properties", {"martial melee", "finesse", "mastery: topple"}}});
    // a type with no item that carries a mastery is offered nowhere
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "plain_rod"}, {"name", "Plain Rod"}, {"martial", false}, {"ranged", false}});

    CharacterDocument fighter = loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");   // capacity 4, rule "any"
    setWeaponMasteryPicks(fighter, {"sky_lance", "plain_rod", "greataxe"}, &catalog);
    CHECK(masteredWeaponIds(fighter, &catalog) == std::vector<std::string>{"sky_lance", "greataxe"});
    CHECK(masteryPropertyFor(fighter, "sky_lance", &catalog) == "topple");
    CHECK(masteryPropertyFor(fighter, "Sky Lance", &catalog) == "topple");
    CHECK(masteryPropertyFor(fighter, "sky_lance_item", &catalog) == "topple");   // the paired item's own id

    // the Rogue's rule reads finesse and light from the item's properties
    CharacterDocument rogue = loadCharacter("synthetic/choices-5e24-rogue_2024-L8.json");
    REQUIRE(weaponMasteryCapacity(rogue, &catalog) > 0);
    setWeaponMasteryPicks(rogue, {"sky_lance"}, &catalog);
    CHECK(masteredWeaponIds(rogue, &catalog) == std::vector<std::string>{"sky_lance"});
}

// backlog 2/07: a weapon card names its mastery, a magic weapon by the base the owner chose (the phone's 894ff04)
TEST_CASE("a mastered weapon's card notes its mastery, a magic weapon's by its chosen base", "[weaponmastery][req-C27][cards]") {
    ItemCatalog catalog = srdItems();
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "sky_blade"}, {"name", "Sky Blade"}, {"martial", true}, {"ranged", false}});
    OrderedJson skyBlade{
        {"id", "sky_blade_item"}, {"name", "Sky Blade"}, {"rulesetId", "dnd5e-2024"}, {"properties", {"martial melee", "light", "mastery: push"}}};
    skyBlade["features"] = OrderedJson::parse(R"([{"id": "sky_blade_attack", "name": "Sky Blade", "description": "martial melee weapon; 1d6 slashing damage.",
        "source": {"kind": "item", "refId": "sky_blade_item"}, "level": null, "effects": [], "actions": [], "choices": [], "passive": false,
        "activation": {"actionType": "action", "resourceCost": null, "range": "5 feet", "target": "single", "requiresSave": null},
        "abilityEffects": [{"type": "damage", "dice": "1d6", "damageType": "slashing"}]}])");
    catalog.setHomebrew("item", skyBlade);
    CharacterDocument doc = loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    setWeaponMasteryPicks(doc, {"dagger", "sky_blade"}, &catalog);
    auto equipNew = [&](const std::string& itemId, const std::string& base) {
        REQUIRE(addItem(doc, testsupport::ids(), itemId, &catalog).changed);
        std::string copy;
        for (const auto& i : doc.entity()["inventory"]["carried"])
            if (i.value("itemId", std::string()) == itemId) copy = i.value("id", std::string());
        if (!base.empty()) {
            ItemChoices pick;
            pick.baseWeapon = base;
            REQUIRE(setItemChoices(doc, testsupport::ids(), copy, pick, &catalog).changed);
        }
        REQUIRE(equipItem(doc, testsupport::ids(), itemId, copy, &catalog).changed);
        return copy;
    };
    auto layer3Of = [&](const std::string& instanceId) {
        const CardSet set = generateActionCards(doc, &catalog);
        for (const auto& card : set.cards)
            if (card.value("sourceId", std::string()) == instanceId && card.value("isWeaponAttack", false)) return card.value("layer3", std::string());
        return std::string("(no card)");
    };
    const std::string dagger = equipNew("dagger", "");
    CHECK(layer3Of(dagger).find("Mastery: Nick") != std::string::npos);   // its own attack feature's card
    const std::string plusOne = equipNew("magic_weapon", "dagger");
    CHECK(layer3Of(plusOne).find("Mastery: Nick") != std::string::npos);   // the base it was given, not its own id
    const std::string skyMagic = equipNew("magic_weapon", "sky_blade_item");
    CHECK(layer3Of(skyMagic).find("Mastery: Push") != std::string::npos);   // a pack weapon as the base
}

// The phone's d986c40: a weapon named for a pack weapon ("Katana +1") is that weapon, its attack and its mastery; the longer name wins
TEST_CASE("a magic weapon named for a pack weapon is that weapon: its attack and its mastery", "[weaponmastery][req-C27][cards][items]") {
    ItemCatalog catalog = srdItems();
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "katana"}, {"name", "Katana"}, {"martial", true}, {"ranged", false}});
    const OrderedJson attack = OrderedJson::parse(R"([{"id": "hb_katana_1_f", "name": "Katana", "description": "", "source": {"kind": "item",
        "refId": "hb_katana_1"}, "level": null, "effects": [], "actions": [], "choices": [], "passive": false,
        "activation": {"actionType": "action", "resourceCost": null, "range": "5 feet", "target": "single", "requiresSave": null},
        "abilityEffects": [{"type": "damage", "dice": "1d10", "damageType": "slashing"}]}])");
    catalog.setHomebrew("item", OrderedJson{{"id", "hb_katana_1"},
                                            {"name", "Katana"},
                                            {"rulesetId", "dnd5e-2024"},
                                            {"properties", {"finesse", "martial melee", "mastery: vex"}},
                                            {"features", attack}});
    catalog.setHomebrew("item", OrderedJson{{"id", "hb_katana_plus_1"},
                                            {"name", "Katana +1"},
                                            {"rulesetId", "dnd5e-2024"},
                                            {"properties", {"magic item"}},
                                            {"features", OrderedJson::array()}});
    OrderedJson ownAttack = attack;   // one the item builder made carries its own attack
    ownAttack[0]["id"] = "hb_katana_plus_2_f";
    ownAttack[0]["source"]["refId"] = "hb_katana_plus_2";
    catalog.setHomebrew(
        "item",
        OrderedJson{{"id", "hb_katana_plus_2"}, {"name", "Katana +2"}, {"rulesetId", "dnd5e-2024"}, {"properties", {"magic item"}}, {"features", ownAttack}});

    CharacterDocument doc = loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    setWeaponMasteryPicks(doc, {"katana"}, &catalog);
    auto equipNew = [&](const std::string& itemId) {
        REQUIRE(addItem(doc, testsupport::ids(), itemId, &catalog).changed);
        std::string copy;
        for (const auto& i : doc.entity()["inventory"]["carried"])
            if (i.value("itemId", std::string()) == itemId) copy = i.value("id", std::string());
        REQUIRE(equipItem(doc, testsupport::ids(), itemId, copy, &catalog).changed);
        return copy;
    };
    auto layer3Of = [&](const std::string& instanceId) {
        const CardSet set = generateActionCards(doc, &catalog);
        for (const auto& card : set.cards)
            if (card.value("sourceId", std::string()) == instanceId && card.value("isWeaponAttack", false)) return card.value("layer3", std::string());
        return std::string("(no card)");
    };
    auto count = [](const std::string& text, const std::string& part) {
        int n = 0;
        for (size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + 1)) ++n;
        return n;
    };

    const std::string plusOne = equipNew("hb_katana_plus_1");
    const NativeDerived d = recomputeDerived(doc, &catalog);
    bool found = false;
    for (const auto& a : d.derived["attackBonuses"]) {
        if (a.value("instanceId", std::string()) != plusOne) continue;
        found = true;
        CHECK(a.value("damageDice", std::string()) == "1d10");   // the Katana's dice
        CHECK(a.value("damageType", std::string()) == "slashing");
    }
    CHECK(found);
    CHECK(count(layer3Of(plusOne), "Mastery: Vex") == 1);
    const std::string plusTwo = equipNew("hb_katana_plus_2");
    CHECK(count(layer3Of(plusTwo), "Mastery: Vex") == 1);   // its own attack, the mastery of the weapon its name names, once

    // it names its base, so it offers no choice of one
    OrderedJson named = *catalog.find("magic_weapon");
    CHECK_FALSE(baseWeaponChoices(named, &catalog, "dnd5e-2024").empty());
    named["name"] = "Katana +1";
    CHECK(baseWeaponChoices(named, &catalog, "dnd5e-2024").empty());

    // the longer name wins, the books' or the pack's
    CHECK_FALSE(packWeaponInName("Elven Katana Longsword", catalog, "dnd5e-2024").has_value());
    const auto ash = packWeaponInName("Katana of Ash", catalog, "dnd5e-2024");
    REQUIRE(ash.has_value());
    CHECK(ash->item->value("id", std::string()) == "hb_katana_1");
}

// The phone's f959584: a proficiency in the weapon an item's name names counts for it ("katana" for "Katana +1", "longsword" for a
// homebrew "Longsword +1" whose base was never chosen)
TEST_CASE("a proficiency in the weapon an item's name names counts for that item", "[items][weapon][proficiency]") {
    ItemCatalog catalog = srdItems();
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "katana"}, {"name", "Katana"}, {"martial", true}, {"ranged", false}});
    auto weapon = [&](const std::string& id, const std::string& name, const char* kind) {
        OrderedJson attack = OrderedJson::parse(R"([{"name": "attack", "description": "", "level": null, "effects": [], "actions": [], "choices": [],
            "passive": false, "activation": {"actionType": "action", "resourceCost": null, "range": "5 feet", "target": "single", "requiresSave": null},
            "abilityEffects": [{"type": "damage", "dice": "1d10", "damageType": "slashing"}]}])");
        attack[0]["id"] = id + "_f";
        attack[0]["source"] = OrderedJson{{"kind", "item"}, {"refId", id}};
        catalog.setHomebrew("item", OrderedJson{{"id", id}, {"name", name}, {"rulesetId", "dnd5e-2014"}, {"properties", {kind}}, {"features", attack}});
    };
    weapon("hb_katana_1", "Katana", "martial melee");
    weapon("hb_k1", "Katana +1", "magic item");
    weapon("hb_ls1", "Longsword +1", "magic item");
    auto bonusWith = [&](const std::string& itemId, const std::string& proficiency) {
        CharacterDocument doc = loadCharacter("synthetic/choices-5e-wizard-L1.json");   // no martial weapons
        if (!proficiency.empty()) doc.entity()["entitlements"].push_back(OrderedJson{{"kind", "weapon_proficiency"}, {"key", proficiency}, {"source", "test"}});
        REQUIRE(addItem(doc, testsupport::ids(), itemId, &catalog).changed);
        std::string copy;
        for (const auto& i : doc.entity()["inventory"]["carried"])
            if (i.value("itemId", std::string()) == itemId) copy = i.value("id", std::string());
        REQUIRE(equipItem(doc, testsupport::ids(), itemId, copy, &catalog).changed);
        const NativeDerived d = recomputeDerived(doc, &catalog);
        for (const auto& a : d.derived["attackBonuses"])
            if (a.value("instanceId", std::string()) == copy) return a.value("bonus", 0.0);
        FAIL("no attack for " << itemId);
        return 0.0;
    };
    CHECK(bonusWith("hb_k1", "katana") - bonusWith("hb_k1", "") == 2);
    CHECK(bonusWith("hb_ls1", "longsword") - bonusWith("hb_ls1", "") == 2);
}
