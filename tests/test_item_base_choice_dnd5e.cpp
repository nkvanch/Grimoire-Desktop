// A magic armor whose rules leave the base armor to the player ("Armor (Any Medium or Heavy, Except Hide)": Adamantine Armor, "Armor, +1, +2, or +3")
// gave no armor class at all, and "Shield, +1, +2, or +3" counted +1 whatever it was (backlog "magic armor with a base left to the player gives no
// armor class", found 2026-11-18). The owned copy now carries the owner's pick, `baseArmor` and `magicBonus`, the phone app's names for them, so the copy
// keeps it when it moves between the apps.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

OrderedJson item(const char* id) {
    const OrderedJson* found = srdItems().find(id);
    REQUIRE(found != nullptr);
    return *found;
}

int acOf(const CharacterDocument& doc) { return recomputeDerived(doc, &srdItems()).derived.value("ac", 0); }

std::string lastCopyOf(const CharacterDocument& doc, const std::string& itemId) {
    std::string id;
    for (const char* list : {"carried", "equipped"})
        for (const auto& i : doc.entity()["inventory"][list])
            if (i.value("itemId", std::string()) == itemId) id = i.value("id", std::string());
    return id;
}

} // namespace

TEST_CASE("a magic armor of any base gives the armor class of the base the owner picked", "[items][armor][base]") {
    const OrderedJson adamantine = item("adamantine_armor_2024");
    CHECK_FALSE(statedArmorAc(adamantine).has_value());   // no base picked: nothing guessed
    const auto plate = statedArmorAc(adamantine, "plate");
    REQUIRE(plate.has_value());
    CHECK((*plate)["value"] == 18);
    CHECK_FALSE(plate->contains("formulaAbilities"));      // heavy: no Dexterity
    CHECK_FALSE(statedArmorAc(adamantine, "no such armor").has_value());

    // the bases its rules allow: medium or heavy, not hide
    const auto bases = baseArmorChoices(adamantine);
    CHECK(bases == std::vector<std::string>{"chain shirt", "scale mail", "breastplate", "half plate", "ring mail", "chain mail", "splint", "plate"});
    CHECK(baseArmorChoices(item("magic_armor")).size() == 12);   // any light, medium or heavy
    CHECK(baseArmorWeight("plate") == ArmorWeight::Heavy);
    CHECK(baseArmorWeight("leather") == ArmorWeight::Light);
}

TEST_CASE("a magic armor or shield of +1, +2 or +3 counts the bonus the owner picked", "[items][armor][bonus]") {
    const OrderedJson shield = item("magic_shield");
    CHECK(bonusChoices(shield) == std::vector<int>{1, 2, 3});
    CHECK((*statedArmorAc(shield))["value"] == 3);         // nothing picked: the name's first, +1, on a shield's 2
    CHECK((*statedArmorAc(shield, "", 2))["value"] == 4);  // "Shield, +2": the plain shield's 2 and 2 more
    const OrderedJson armor = item("magic_armor");
    CHECK((*statedArmorAc(armor, "chain mail", 3))["value"] == 19);
}

TEST_CASE("a copy's pick is kept on it and worn as what it now is", "[items][armor][base]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    REQUIRE(addItem(doc, testsupport::ids(), "adamantine_armor_2024", &srdItems()).changed);
    const int before = acOf(doc);   // computed by the change above
    const std::string copy = lastCopyOf(doc, "adamantine_armor_2024");
    REQUIRE_FALSE(copy.empty());
    CHECK_FALSE(setItemChoices(doc, testsupport::ids(), copy, ItemChoices{"hide"}, &srdItems()).changed);   // not a base this armor can have
    REQUIRE(setItemChoices(doc, testsupport::ids(), copy, ItemChoices{"plate"}, &srdItems()).changed);
    REQUIRE(equipItem(doc, testsupport::ids(), "adamantine_armor_2024", copy, &srdItems()).changed);
    CHECK(acOf(doc) == 18);
    CHECK(acOf(doc) != before);
    // picked again while worn: put on again as the new base
    REQUIRE(setItemChoices(doc, testsupport::ids(), copy, ItemChoices{"breastplate"}, &srdItems()).changed);
    const int dex = (recomputeDerived(doc, &srdItems()).abilityScores.value("dex", 10) - 10) / 2;
    CHECK(acOf(doc) == 14 + std::min(2, dex));
    bool kept = false;
    for (const auto& i : doc.entity()["inventory"]["equipped"])
        kept = kept || (i.value("id", std::string()) == copy && i.value("baseArmor", std::string()) == "breastplate");
    CHECK(kept);
}

// backlog "magic weapons with an open base have no attack" (found 2026-11-20): the phone app's other half of the same change. A magic weapon whose rules
// leave the weapon open attacks with the base the owner picked (`baseWeapon`, an item id); magic ammunition of a picked kind (`ammoKind`) adds its
// bonus to the weapons that fire it
TEST_CASE("a magic weapon of any base offers the bases its rules allow, and magic ammunition its kinds", "[items][weapon][base]") {
    const auto any = baseWeaponChoices(item("magic_weapon"));
    CHECK(std::find(any.begin(), any.end(), "longsword") != any.end());
    CHECK(std::find(any.begin(), any.end(), "dagger") != any.end());
    CHECK(std::find(any.begin(), any.end(), "net") == any.end());
    const auto melee = baseWeaponChoices(item("flame_tongue"));
    CHECK(std::find(melee.begin(), melee.end(), "longsword") != melee.end());
    CHECK(std::find(melee.begin(), melee.end(), "longbow") == melee.end());   // "Any Melee Weapon"
    CHECK(baseWeaponChoices(item("magic_ammunition")).empty());
    CHECK(ammunitionKindChoices(item("magic_ammunition")) == std::vector<std::string>{"arrows", "bolts", "sling bullets", "firearm bullets", "needles"});
    CHECK(bonusChoices(item("magic_weapon")) == std::vector<int>{1, 2, 3});
}

TEST_CASE("a magic weapon attacks with its chosen base's dice and its chosen bonus, and magic arrows add theirs", "[items][weapon][base]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    REQUIRE(addItem(doc, testsupport::ids(), "magic_weapon", &srdItems()).changed);
    const std::string blade = lastCopyOf(doc, "magic_weapon");
    CHECK_FALSE(setItemChoices(doc, testsupport::ids(), blade, ItemChoices{"", "net"}, &srdItems()).changed);   // not a base this weapon can have
    ItemChoices pick;
    pick.baseWeapon = "longsword";
    pick.magicBonus = 2;
    REQUIRE(setItemChoices(doc, testsupport::ids(), blade, pick, &srdItems()).changed);
    REQUIRE(equipItem(doc, testsupport::ids(), "magic_weapon", blade, &srdItems()).changed);
    const NativeDerived d = recomputeDerived(doc, &srdItems());
    const OrderedJson* attack = nullptr;
    for (const auto& a : d.derived["attackBonuses"])
        if (a.value("instanceId", std::string()) == blade) attack = &a;
    REQUIRE(attack != nullptr);
    CHECK((*attack)["damageDice"] == "1d8");
    const int str = (d.abilityScores.value("str", 10) - 10) / 2;
    CHECK((*attack)["damageBonus"].get<double>() == str + 2);
    CHECK((*attack)["name"].get<std::string>().find("Longsword") != std::string::npos);

    REQUIRE(addItem(doc, testsupport::ids(), "longbow", &srdItems()).changed);
    const std::string bow = lastCopyOf(doc, "longbow");
    REQUIRE(equipItem(doc, testsupport::ids(), "longbow", bow, &srdItems()).changed);
    REQUIRE(addItem(doc, testsupport::ids(), "magic_ammunition", &srdItems()).changed);
    const std::string arrows = lastCopyOf(doc, "magic_ammunition");
    ItemChoices kind;
    kind.ammoKind = "arrows";
    kind.magicBonus = 3;
    REQUIRE(setItemChoices(doc, testsupport::ids(), arrows, kind, &srdItems()).changed);
    auto bowDamage = [&] {
        const NativeDerived now = recomputeDerived(doc, &srdItems());   // kept: a loop over a temporary's member reads freed memory
        for (const auto& a : now.derived["attackBonuses"])
            if (a.value("instanceId", std::string()) == bow) return a["damageBonus"].get<double>();
        return -99.0;
    };
    const double without = bowDamage();
    REQUIRE(equipItem(doc, testsupport::ids(), "magic_ammunition", arrows, &srdItems()).changed);
    CHECK(bowDamage() == without + 3);
}

// backlog 2/07: a pack's weapon type is offered as a base, as its item (the phone's 894ff04): the chosen base attacks with that item
TEST_CASE("a pack's weapon type is a base a magic weapon can have, by its item", "[items][weapon][base]") {
    ItemCatalog catalog = srdItems();
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "sky_blade"}, {"name", "Sky Blade"}, {"martial", true}, {"ranged", false}});
    catalog.setHomebrew("item", OrderedJson{{"id", "sky_blade_item"}, {"name", "sky blade"}, {"rulesetId", "dnd5e-2024"}, {"properties", {"martial melee"}}});
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "star_bow"}, {"name", "Star Bow"}, {"martial", true}, {"ranged", true}});
    catalog.setHomebrew("item", OrderedJson{{"id", "star_bow"}, {"name", "Star Bow"}, {"rulesetId", "dnd5e-2024"}, {"properties", {"martial ranged"}}});
    catalog.setHomebrew("dnd5e.weapon_type", OrderedJson{{"id", "name_only"}, {"name", "Name Only"}, {"martial", false}, {"ranged", false}});
    auto has = [](const std::vector<std::string>& list, const char* id) { return std::find(list.begin(), list.end(), id) != list.end(); };
    const auto any = baseWeaponChoices(item("magic_weapon"), &catalog, "dnd5e-2024");
    CHECK(has(any, "sky_blade_item"));   // paired by name, offered by the item's id
    CHECK(has(any, "star_bow"));
    CHECK_FALSE(has(any, "name_only"));   // no item: offered nowhere
    CHECK(has(any, "longsword"));
    const auto melee = baseWeaponChoices(item("flame_tongue"), &catalog, "dnd5e-2024");
    CHECK(has(melee, "sky_blade_item"));
    CHECK_FALSE(has(melee, "star_bow"));   // "Any Melee Weapon"

    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e24-fighter_2024-L8.json");
    REQUIRE(addItem(doc, testsupport::ids(), "magic_weapon", &catalog).changed);
    ItemChoices pick;
    pick.baseWeapon = "sky_blade_item";
    CHECK(setItemChoices(doc, testsupport::ids(), lastCopyOf(doc, "magic_weapon"), pick, &catalog).changed);
}
