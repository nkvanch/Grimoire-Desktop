// A character made before the app asked what their species lets them choose (a dragonborn's dragon, a half-elf's two abilities) is asked once.
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/SpeciesPicks.h"
#include "tests/TestSupport.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

CharacterDocument of(const char* species, SpeciesPicks picks, const char* edition = "dnd5e-2014") {
    CharacterSpec cs;
    cs.id = "asked";
    cs.name = "Tamsin";
    cs.rulesetId = edition;
    const bool newer = std::string(edition) == "dnd5e-2024";
    cs.classId = newer ? "fighter_2024" : "fighter";
    cs.raceId = species;
    cs.backgroundId = newer ? "sage_2024" : "acolyte";
    cs.level = 4;
    cs.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    cs.ancestryId = picks.ancestryId;
    cs.speciesAbilities = picks.abilities;
    CreationResult made = createCharacter(cs, testsupport::ids(), testsupport::srdItems(), LevelRules{});
    INFO(made.error);
    REQUIRE(made.character.has_value());
    return *made.character;
}

int feature(const CharacterDocument& c, const std::string& id) {
    int n = 0;
    for (const auto& f : c.entity()["features"]) n += f["id"] == id;
    return n;
}

}   // namespace

TEST_CASE("a species' choice that was never made is asked for, and answered as at creation", "[species-picks]") {
    const ItemCatalog& catalog = testsupport::srdItems();
    CharacterDocument dragonborn = of("dragonborn", {});
    CHECK(speciesMisses(dragonborn.entity(), catalog).ancestry);
    CHECK_FALSE(speciesMisses(dragonborn.entity(), catalog).abilities);
    const std::string before = dragonborn.serialize();
    CHECK_FALSE(giveSpeciesMisses(dragonborn, {}, 20, catalog));   // no answer, no change
    CHECK_FALSE(giveSpeciesMisses(dragonborn, {"sparkly", {}}, 20, catalog));
    CHECK(dragonborn.serialize() == before);
    REQUIRE(giveSpeciesMisses(dragonborn, {"black", {}}, 20, catalog));
    CHECK(feature(dragonborn, "dragonborn_breath_black") == 1);
    CHECK_FALSE(speciesMisses(dragonborn.entity(), catalog).ancestry);
    CHECK_FALSE(giveSpeciesMisses(dragonborn, {"black", {}}, 20, catalog));   // not twice
    CHECK_FALSE(speciesMisses(of("dragonborn", {"black", {}}).entity(), catalog).ancestry);

    CharacterDocument halfElf = of("half_elf", {});
    CHECK(speciesMisses(halfElf.entity(), catalog).abilities);
    CHECK_FALSE(giveSpeciesMisses(halfElf, {"", {"con"}}, 20, catalog));         // two of them
    CHECK_FALSE(giveSpeciesMisses(halfElf, {"", {"con", "cha"}}, 20, catalog));   // Charisma is the species' own
    const int hitPoints = halfElf.entity()["resources"]["hp"]["maximum"].get<int>();
    REQUIRE(giveSpeciesMisses(halfElf, {"", {"con", "str"}}, 20, catalog));
    CHECK(halfElf.entity()["derived"]["totalStats"] == of("half_elf", {"", {"con", "str"}}).entity()["derived"]["totalStats"]);
    CHECK(halfElf.entity()["resources"]["hp"]["maximum"] == hitPoints + 4);   // Constitution 13 to 14, four levels
    CHECK_FALSE(speciesMisses(halfElf.entity(), catalog).abilities);
}

TEST_CASE("a lineage of the 2024 rules is asked for too, with its later spells", "[species-picks]") {
    const ItemCatalog& catalog = testsupport::srdItems();
    CharacterDocument elf = of("elf_2024", {}, "dnd5e-2024");
    REQUIRE(speciesMisses(elf.entity(), catalog).ancestry);
    REQUIRE(giveSpeciesMisses(elf, {"drow", {}}, 20, catalog));
    const CharacterDocument made = of("elf_2024", {"drow", {}}, "dnd5e-2024");
    for (const auto& f : made.entity()["features"]) CHECK(feature(elf, f["id"].get<std::string>()) == 1);
    CHECK_FALSE(speciesMisses(elf.entity(), catalog).ancestry);
}

TEST_CASE("a species' choice that is declined is not asked for again", "[species-picks]") {
    const ItemCatalog& catalog = testsupport::srdItems();
    CharacterDocument dragonborn = of("dragonborn", {});
    const size_t features = dragonborn.entity()["features"].size();
    REQUIRE(declineSpeciesMisses(dragonborn, catalog));
    CHECK_FALSE(speciesMisses(dragonborn.entity(), catalog).ancestry);
    CHECK(dragonborn.entity()["features"].size() == features);
    CHECK_FALSE(declineSpeciesMisses(dragonborn, catalog));

    CharacterDocument human = of("human", {});
    CHECK_FALSE(declineSpeciesMisses(human, catalog));   // a species that asks nothing
    CHECK_FALSE(speciesMisses(human.entity(), ItemCatalog{}).ancestry);   // or one no pack here knows
}
