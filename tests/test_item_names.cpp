// What a record says it is wins over what its name sounds like, and a name is read by its words, not by parts of them: "net" stands in Coronet and
// Signet, "bow" in Bowl, "pike" in Spikes, and the sheet gave a Signet Ring the Net's attack (found 2026-12-27; the phone app's itemNames.test.ts).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace grimoire;

namespace {

ItemEntry entry(const std::string& name, std::vector<std::string> properties = {}) { return ItemEntry{name, std::move(properties), false, ""}; }

OrderedJson magicItem(const std::string& name, const std::vector<std::string>& properties, const std::string& description) {
    return OrderedJson{{"id", "x"}, {"name", name}, {"properties", properties}, {"features", OrderedJson::array({OrderedJson{{"description", description}}})}};
}

std::string kindOf(const ItemEntry& e) {
    if (isWeapon(e)) return "weapon";
    if (isShield(e)) return "shield";
    return armorWeightOf(e) == ArmorWeight::None ? "gear" : "armor";
}

ItemEntry shipped(const std::string& id) {
    const OrderedJson* found = testsupport::srdItems().find(id);
    INFO(id);
    REQUIRE(found != nullptr);
    return itemEntryOf(*found);
}

} // namespace

TEST_CASE("an item is what its record says, else what the words of its name say", "[items][names]") {
    struct Case {
        const char* name;
        std::vector<std::string> properties;
        const char* kind;
    };
    const std::vector<Case> cases{
        {"Moonlit Coronet", {"magic item", "rare"}, "gear"},
        {"Bowl of Commanding Water Elementals", {"magic item", "rare"}, "gear"},
        {"Hammerfoot Boots", {"magic item", "rare"}, "gear"},
        {"Signet Ring", {"adventuring gear"}, "gear"},
        {"Iron Spikes", {"adventuring gear"}, "gear"},
        {"Hammer", {"adventuring gear"}, "gear"},
        {"Chain (10 feet)", {"adventuring gear"}, "gear"},
        {"Splint", {"adventuring gear"}, "gear"},
        {"Crossbow Bolt Case", {"adventuring gear"}, "gear"},
        {"Feather Token (Whip)", {"magic item", "wondrous item"}, "gear"},
        {"Wand of Lightning Bolts", {"magic item", "wand"}, "gear"},
        {"Spear Shield", {"magic item", "shield"}, "shield"},
        {"Crossbow Bolts (20)", {"adventuring gear"}, "gear"},
        {"Ammunition of Slaying", {"magic item", "weapon"}, "gear"},
        {"Defender", {"magic item", "weapon"}, "weapon"},
        {"Thornblade", {"magic item", "legendary"}, "weapon"},
        {"Longsword +1", {"magic item"}, "weapon"},
        {"Daggers of the Twins", {"magic item"}, "weapon"},
        {"Thornlance", {"magic item", "magic weapon"}, "weapon"},
        {"Chain Mail of the Depths", {"magic item"}, "armor"},
    };
    for (const auto& c : cases) {
        INFO(c.name);
        CHECK(kindOf(entry(c.name, c.properties)) == c.kind);
    }
}

TEST_CASE("the shipped items are filed by what their records say", "[items][names]") {
    for (const char* gear : {"spikes_iron", "chain", "net_2024", "bolts_20_2024", "case_crossbow_bolt", "case_crossbow_bolt_2024", "ammunition_of_slaying",
                             "wand_of_lightning_bolts_2024", "bowl_of_commanding_water_elementals_2024", "feather_token_2024"}) {
        INFO(gear);
        CHECK(kindOf(shipped(gear)) == "gear");
    }
    for (const char* weapon : {"defender", "holy_avenger_2024", "hammer_of_thunderbolts_2024", "mace", "net"}) {
        INFO(weapon);
        CHECK(kindOf(shipped(weapon)) == "weapon");
    }
}

TEST_CASE("a magic weapon whose base its owner picks is neither simple nor martial, melee nor ranged", "[items][names]") {
    CHECK(isOpenWeapon(entry("Defender", {"magic item", "weapon"})));
    for (const char* named : {"Longsword +1", "Thornlance", "Thornblade"}) {
        INFO(named);
        CHECK_FALSE(isOpenWeapon(entry(named, {"magic weapon"})));
    }
    CHECK_FALSE(isOpenWeapon(entry("Star Rifle", {"weapon", "martial ranged"})));   // its record says what it is
    CHECK_FALSE(isOpenWeapon(entry("Signet Ring", {"adventuring gear"})));
    // starting equipment: "a simple weapon" offers a mace, never a Defender
    for (const ItemConstraint& asked : {ItemConstraint{"weapon", "simple", ""}, ItemConstraint{"weapon", "", "melee"}}) {
        CHECK(itemMatchesConstraint(entry("Mace"), asked));
        CHECK_FALSE(itemMatchesConstraint(entry("Defender", {"magic item", "weapon"}), asked));
    }
    CHECK(itemMatchesConstraint(entry("Defender", {"magic item", "weapon"}), ItemConstraint{"weapon", "", ""}));   // a weapon all the same
}

TEST_CASE("a magic weapon is found by its base, also at the end of a longer word", "[items][names]") {
    CHECK(baseWeaponIdFromName("Flame Tongue Greatsword") == "greatsword");
    CHECK(baseWeaponIdFromName("Thornlance") == "lance");
    CHECK(isMartialWeapon(entry("Thornlance", {"magic weapon"})));
    for (const char* none : {"Moonlit Coronet", "Hammerfoot Boots", "Iron Spikes"}) {
        INFO(none);
        CHECK(baseWeaponIdFromName(none).empty());
    }
    // a spike is no pike: the base is still its owner's to pick
    const auto choices = baseWeaponChoices(magicItem("Spikeward", {}, "Weapon (Any Melee Weapon), Rare"));
    CHECK(choices == baseWeaponChoices(magicItem("Ward", {}, "Weapon (Any Melee Weapon), Rare")));
    CHECK_FALSE(choices.empty());
}

TEST_CASE("only what is armor by its record or its name gives an armor class", "[items][names][armor]") {
    CHECK_FALSE(statedArmorAc(magicItem("Splint", {"adventuring gear"}, "A splint for a broken limb.")).has_value());
    // SRD 5.2.1's Elven Chain, in a pack that leaves the heading out: a chain shirt with +1
    const auto elven = statedArmorAc(magicItem("Elven Chain", {"magic item", "rare"}, "You gain a +1 bonus to AC while you wear this armor."));
    REQUIRE(elven.has_value());
    CHECK((*elven)["value"] == 14);
    CHECK((*elven)["formulaAbilityCap"]["dex"] == 2);
}
