// Homebrew summons and companions (engine gaps, Task 7): several at once under a capacity the author sets (a number, a formula, or unlimited),
// each with its own hit points that follow a formula, falling at 0 and going when the feature that gives them goes.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Summons.h"
#include "core/ruleset/dnd5e/rules/Transformation.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument necromancer(int level) {
    CharacterSpec spec;
    spec.id = "summoner";
    spec.name = "Summoner";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = level;
    spec.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 16}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

OrderedJson summonTrait(const std::string& name, const std::string& hp, const std::string& capacityName, const std::string& capacityMax,
                        const std::string& weight = "") {
    OrderedJson t = newDraftTrait("Raise " + name, "t_" + name);
    t["effectKind"] = "companion";
    t["companionName"] = name;
    t["companionAc"] = "13";
    t["companionHp"] = hp;
    t["companionSpeed"] = "30";
    t["companionImmunities"] = "poison, necrotic";
    t["companionAttacks"] = OrderedJson::array({OrderedJson{{"name", "Claw"}, {"damageDice", "1d6"}, {"damageType", "slashing"}}});
    t["capacityName"] = capacityName;
    t["capacityMax"] = capacityMax;
    if (!weight.empty()) t["summonWeight"] = weight;
    return t;
}

std::string add(CharacterDocument& doc, const OrderedJson& trait) {
    const std::string id = addCustomFeature(doc, trait, "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    return id;
}

FormulaInputs inputs(const CharacterDocument& doc) { return formulaInputsFrom(doc.entity(), doc.entity()["stats"]); }

OrderedJson summonable(const CharacterDocument& doc, const std::string& featureId) {
    for (const auto& row : summonablesOf(doc.entity(), inputs(doc)))
        if (row.value("featureId", std::string()) == featureId) return row;
    return nullptr;
}

} // namespace

TEST_CASE("a homebrew feature grants a summon whose hit points follow its formula", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "5 + level * 2", "Undead", "4"));
    const OrderedJson row = summonable(doc, id);
    REQUIRE(row.is_object());
    CHECK(row.value("name", std::string()) == "Skeleton");
    CHECK(row.value("ac", 0) == 13);
    CHECK(row.value("hpMax", 0) == 11);
    CHECK(row.value("canSummon", false));
    const SummonResult made = summonCreature(doc, id, &srdItems());
    REQUIRE(made.ok);
    const OrderedJson active = summonsOf(doc.entity());
    REQUIRE(active.size() == 1);
    CHECK(active[0].value("hp", 0) == 11);
    CHECK(active[0]["immunities"].size() == 2);
}

TEST_CASE("several summons fit under a capacity and the next is refused with the count", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "10", "Undead", "3"));
    for (int i = 0; i < 3; ++i) REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    const SummonResult fourth = summonCreature(doc, id, &srdItems());
    CHECK_FALSE(fourth.ok);
    CHECK(fourth.reason.find("3 of 3") != std::string::npos);
    CHECK(summonsOf(doc.entity()).size() == 3);
}

TEST_CASE("a heavy summon takes more room in the same capacity", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string light = add(doc, summonTrait("Skeleton", "10", "Undead", "3"));
    const std::string heavy = add(doc, summonTrait("Reaper", "30", "Undead", "3", "2"));
    REQUIRE(summonCreature(doc, heavy, &srdItems()).ok);   // 2 of 3
    REQUIRE(summonCreature(doc, light, &srdItems()).ok);   // 3 of 3
    CHECK_FALSE(summonCreature(doc, light, &srdItems()).ok);
    CHECK_FALSE(summonable(doc, heavy).value("canSummon", true));
}

TEST_CASE("an unlimited capacity never refuses", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Swarm", "1", "Swarm", "unlimited"));
    for (int i = 0; i < 12; ++i) REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    CHECK(summonsOf(doc.entity()).size() == 12);
    CHECK(summonable(doc, id)["capacity"]["max"].is_null());
}

TEST_CASE("a capacity given by a formula follows the character's level", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "10", "Undead", "level"));
    CHECK(summonable(doc, id)["capacity"].value("max", 0) == 3);
    REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), LevelRules{}).done);
    CHECK(summonable(doc, id)["capacity"].value("max", 0) == 4);
}

TEST_CASE("dismissing a summon frees its room", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "10", "Undead", "1"));
    const SummonResult first = summonCreature(doc, id, &srdItems());
    REQUIRE(first.ok);
    CHECK_FALSE(summonCreature(doc, id, &srdItems()).ok);
    REQUIRE(dismissSummon(doc, first.id, &srdItems()));
    CHECK(summonCreature(doc, id, &srdItems()).ok);
    CHECK_FALSE(dismissSummon(doc, "summon_99", &srdItems()));
}

TEST_CASE("a summon takes damage, is immune to what it names, and falls at 0", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "10", "Undead", "2"));
    const std::string summon = summonCreature(doc, id, &srdItems()).id;
    const HpChange immune = damageSummon(doc, summon, 5, "poison", &srdItems());
    CHECK_FALSE(immune.changed);
    CHECK(summonsOf(doc.entity())[0].value("hp", 0) == 10);
    REQUIRE(damageSummon(doc, summon, 4, "slashing", &srdItems()).changed);
    CHECK(summonsOf(doc.entity())[0].value("hp", 0) == 6);
    REQUIRE(healSummon(doc, summon, 20).changed);
    CHECK(summonsOf(doc.entity())[0].value("hp", 0) == 10);
    const HpChange fell = damageSummon(doc, summon, 50, "", &srdItems());
    CHECK(fell.note.find("fell") != std::string::npos);
    CHECK(summonsOf(doc.entity()).empty());
}

TEST_CASE("losing the feature takes its summons with it", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "10", "Undead", "3"));
    REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    REQUIRE(removeCustomFeature(doc, id, &srdItems()));
    CHECK(summonsOf(doc.entity()).empty());
    CHECK_FALSE(doc.entity().contains("summons"));
}

TEST_CASE("a summon's maximum follows the owner's level and never heals it for free", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "level * 4", "Undead", "3"));
    const std::string summon = summonCreature(doc, id, &srdItems()).id;
    REQUIRE(damageSummon(doc, summon, 2, "", &srdItems()).changed);   // 10 of 12
    REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), LevelRules{}).done);
    const OrderedJson active = summonsOf(doc.entity());
    CHECK(active[0].value("hpMax", 0) == 16);
    CHECK(active[0].value("hp", 0) == 10);
}

TEST_CASE("a summon's attacks show on the cards", "[summons]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "10", "Undead", "3"));
    REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    const CardSet set = generateActionCards(doc, &srdItems());
    bool found = false;
    for (const auto& c : set.cards) {
        if (c.value("name", std::string()) == "Claw (Skeleton)") {
            found = true;
            CHECK(c.value("layer2", std::string()).find("1d6") != std::string::npos);
        }
    }
    CHECK(found);
}

TEST_CASE("a feature with no capacity gives one at a time", "[summons]") {
    CharacterDocument doc = necromancer(3);
    OrderedJson t = summonTrait("Familiar", "1", "", "");
    t.erase("capacityName");
    t.erase("capacityMax");
    const std::string id = add(doc, t);
    REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    CHECK_FALSE(summonCreature(doc, id, &srdItems()).ok);
}

TEST_CASE("a fresh summon's hit points use the final scores, so it starts full", "[summons][review]") {
    CharacterDocument doc = necromancer(3);   // CON 14, +1 as a human: 15, modifier 2
    doc.entity()["stats"]["con"] = 15;          // 16 with the species bonus: modifier 3, but the base modifier is 2
    const std::string id = add(doc, summonTrait("Skeleton", "5 + con_modifier", "Undead", "2"));
    REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    const OrderedJson active = summonsOf(doc.entity());
    CHECK(active[0].value("hpMax", 0) == 8);
    CHECK(active[0].value("hp", 0) == 8);
}

TEST_CASE("a summon keeps its numbers while its owner is in another form", "[summons][review]") {
    CharacterDocument doc = necromancer(3);
    const std::string id = add(doc, summonTrait("Skeleton", "con_modifier * 5", "Undead", "2"));
    REQUIRE(summonCreature(doc, id, &srdItems()).ok);
    const int full = summonsOf(doc.entity())[0].value("hp", 0);
    OrderedJson shape = newDraftTrait("Beast Shape", "t_shape");
    shape["effectKind"] = "transformation";
    shape["transformForms"] = "Wolf";
    const std::string shapeId = addCustomFeature(doc, shape, "player", 1, &srdItems());
    REQUIRE(startTransformation(doc, shapeId, "wolf", &srdItems()).ok);   // the wolf has CON 12
    CHECK(summonsOf(doc.entity())[0].value("hp", 0) == full);
    REQUIRE(endWildShape(doc, &srdItems()));
    CHECK(summonsOf(doc.entity())[0].value("hp", 0) == full);
}
