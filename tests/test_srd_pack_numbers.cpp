// Audit of 2026-12-07, finding 12: four shipped records gave wrong numbers. Draconic Resilience (SRD 5.1) set AC 13 with no Dexterity part,
// so a DEX 18 sorcerer showed 13 where the rule gives 17; three 2024 items set a score to 19 without the floor flag (`atLeast`), so a
// Strength of 20 dropped to 19. The packs are built from the phone repo, which fixed the records; these cases pin the shipped packs.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

CharacterDocument made(const std::string& rulesetId, const std::string& classId, const std::string& raceId, const std::string& backgroundId,
                       const std::string& subclassId, const std::map<std::string, int>& stats, const std::string& subraceId = {}) {
    CharacterSpec s;
    s.id = "pack-numbers-" + classId;
    s.name = "Probe";
    s.rulesetId = rulesetId;
    s.classId = classId;
    s.raceId = raceId;
    s.subraceId = subraceId;
    s.backgroundId = backgroundId;
    s.subclassId = subclassId;
    s.stats = stats;
    s.level = 1;
    const CreationResult r = createCharacter(s, testsupport::ids(), testsupport::srdItems(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    return *r.character;
}

// the character wearing (and attuned to) exactly these items, and nothing else
NativeDerived wearing(CharacterDocument doc, const std::vector<std::string>& itemIds) {
    OrderedJson worn = OrderedJson::array();
    for (const auto& id : itemIds)
        worn.push_back(OrderedJson{{"id", "inst-" + id}, {"itemId", id}, {"quantity", 1}, {"attuned", true}, {"features", OrderedJson::array()}});
    doc.entity()["inventory"]["carried"] = OrderedJson::array();
    doc.entity()["inventory"]["equipped"] = worn;
    return recomputeDerived(doc, &testsupport::srdItems());
}

} // namespace

TEST_CASE("a Draconic Bloodline sorcerer's armor class without armor is 13 plus Dexterity", "[srd][pack-numbers][ac]") {
    // DEX 17 and the human's +1: 18, a modifier of +4
    const CharacterDocument sorcerer =
        made("dnd5e-2014", "sorcerer", "human", "acolyte", "draconic_bloodline", {{"str", 8}, {"dex", 17}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 15}});
    CHECK(wearing(sorcerer, {}).derived["ac"].get<int>() == 17);
}

// The phone's fix of 2026-12-13 (3b79ed75), missing here until 2026-12-23: the 2014 records of both traits had no hit point effect.
TEST_CASE("Dwarven Toughness gives a hit point per level, Draconic Resilience one per Sorcerer level", "[srd][pack-numbers][hp]") {
    CharacterDocument draco = made("dnd5e-2014", "sorcerer", "dwarf", "acolyte", "draconic_bloodline",
                                   {{"str", 8}, {"dex", 14}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 15}}, "hill_dwarf");
    CHECK(recomputeDerived(draco, &testsupport::srdItems()).maxHpBonus == 2);

    OrderedJson& identity = draco.entity()["identity"];   // Fighter 5 / Sorcerer 1: 6 for the dwarf, 1 for the Sorcerer level
    identity["level"] = 6;
    identity["classId"] = "fighter";
    identity["subclassId"] = nullptr;
    identity["classes"] = OrderedJson::array({OrderedJson{{"classId", "fighter"}, {"subclassId", nullptr}, {"level", 5}},
                                              OrderedJson{{"classId", "sorcerer"}, {"subclassId", "draconic_bloodline"}, {"level", 1}}});
    CHECK(recomputeDerived(draco, &testsupport::srdItems()).maxHpBonus == 7);

    // a character made before: its copies of the two traits carry no effect
    for (auto& f : draco.entity()["features"])
        if (f["id"] == "dwarven_toughness" || f["id"] == "draconic_resilience") f["effects"] = OrderedJson::array();
    CHECK(recomputeDerived(draco, &testsupport::srdItems()).maxHpBonus == 7);
}

TEST_CASE("the 2024 items that make a score 19 never lower a higher one", "[srd][pack-numbers][abilities]") {
    const std::vector<std::string> items = {"gauntlets_of_ogre_power_2024", "headband_of_intellect_2024", "amulet_of_health_2024"};
    const auto scores = [&](int score) {   // Strength, Intelligence and Constitution all at `score` (the background may add to Intelligence)
        const CharacterDocument doc = made("dnd5e-2024", "sorcerer_2024", "human_2024", "acolyte_2024", std::string(),
                                           {{"str", score}, {"dex", 14}, {"con", score}, {"int", score}, {"wis", 10}, {"cha", 15}});
        const NativeDerived d = wearing(doc, items);
        std::vector<int> out;
        for (const char* a : {"str", "int", "con"}) out.push_back(static_cast<int>(d.abilityScores[a].get<double>()));
        return out;
    };
    for (const int s : scores(20)) CHECK(s >= 20);   // already higher: kept
    CHECK(scores(8) == std::vector<int>{19, 19, 19});   // lower: made 19
}
