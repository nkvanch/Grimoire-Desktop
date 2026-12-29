// Homebrew transformations (engine gaps, Task 8): a feature lets the character take a monster's form, official or homebrew, through the Wild
// Shape overlay, paying its cost once; the Druid's own Wild Shape is unchanged.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Transformation.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument shifter() {
    CharacterSpec spec;
    spec.id = "shifter";
    spec.name = "Shifter";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = 4;
    spec.stats = {{"str", 8}, {"dex", 10}, {"con", 14}, {"int", 10}, {"wis", 14}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument doc = std::move(*made.character);
    doc.entity()["resources"]["custom"].push_back(
        OrderedJson{{"id", "shift_pool"}, {"name", "Shifting"}, {"current", 2}, {"maximum", 2}, {"recharge", "long_rest"}});
    return doc;
}

OrderedJson shiftTrait(const std::string& forms, const std::string& type = "", const std::string& maxCr = "") {
    OrderedJson t = newDraftTrait("Beast Shape", "t_shape");
    t["effectKind"] = "transformation";
    t["transformName"] = "Beast Shape";
    t["transformForms"] = forms;
    t["transformType"] = type;
    t["transformMaxCr"] = maxCr;
    t["transformCostPool"] = "shift_pool";
    t["transformCostAmount"] = "1";
    t["transformHours"] = "level / 2";
    return t;
}

std::vector<std::string> formNames(const CharacterDocument& doc, const std::string& featureId) {
    std::vector<std::string> names;
    for (const auto& f : eligibleForms(doc.entity(), featureId, &srdItems(), formulaInputsFrom(doc.entity(), doc.entity()["stats"])))
        names.push_back(f.value("name", std::string()));
    return names;
}

int poolLeft(const CharacterDocument& doc) {
    for (const auto& r : doc.entity()["resources"]["custom"])
        if (r.value("id", std::string()) == "shift_pool") return r.value("current", -1);
    return -1;
}

} // namespace

TEST_CASE("a homebrew feature offers the forms it lists, by name or id", "[transform]") {
    CharacterDocument doc = shifter();
    const std::string id = addCustomFeature(doc, shiftTrait("Wolf, brown_bear"), "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    const auto names = formNames(doc, id);
    CHECK(names == std::vector<std::string>({"Wolf", "Brown Bear"}));
    CHECK(transformationsOf(doc.entity()).size() == 1);
}

TEST_CASE("a filter by creature type and challenge rating offers the right forms", "[transform]") {
    CharacterDocument doc = shifter();
    const std::string id = addCustomFeature(doc, shiftTrait("", "beast", "level / 4"), "player", 1, &srdItems());   // CR 1 at level 4
    const auto names = formNames(doc, id);
    CHECK(std::find(names.begin(), names.end(), "Wolf") != names.end());
    CHECK(std::find(names.begin(), names.end(), "Brown Bear") != names.end());
    CHECK(std::find(names.begin(), names.end(), "Giant Boar") == names.end());   // CR 2
    CHECK(std::find(names.begin(), names.end(), "Goblin") == names.end());       // not a beast
}

TEST_CASE("a form replaces armor class, speed and physical scores, with hit points of its own", "[transform]") {
    CharacterDocument doc = shifter();
    const std::string id = addCustomFeature(doc, shiftTrait("Wolf"), "player", 1, &srdItems());
    const int ownHp = doc.entity()["resources"]["hp"].value("current", 0);
    const TransformResult r = startTransformation(doc, id, "wolf", &srdItems());
    INFO(r.reason);
    REQUIRE(r.ok);
    const NativeDerived nd = recomputeDerived(doc, &srdItems());
    CHECK(nd.derived.value("ac", 0) == 13);
    CHECK(nd.derived.value("speed", 0) == 40);
    CHECK(nd.abilityScores.value("str", 0) == 12);
    const OrderedJson& ws = doc.entity()["wildShapeState"];
    CHECK(ws.value("beastHp", 0) == 11);
    CHECK(ws["expiresAt"].value("remaining", 0) == 2);   // level / 2 hours
    CHECK(doc.entity()["resources"]["hp"].value("current", 0) == ownHp);   // the character's own wait underneath
    REQUIRE(activeFormOf(doc.entity(), &srdItems()));
    CHECK(activeFormOf(doc.entity(), &srdItems())->value("name", std::string()) == "Wolf");
}

TEST_CASE("the cost is paid once, and a second form waits for the first to end", "[transform]") {
    CharacterDocument doc = shifter();
    const std::string id = addCustomFeature(doc, shiftTrait("Wolf, Brown Bear"), "player", 1, &srdItems());
    REQUIRE(startTransformation(doc, id, "wolf", &srdItems()).ok);
    CHECK(poolLeft(doc) == 1);
    const TransformResult again = startTransformation(doc, id, "brown_bear", &srdItems());
    CHECK_FALSE(again.ok);
    CHECK(poolLeft(doc) == 1);
    REQUIRE(endWildShape(doc, &srdItems()));
    REQUIRE(startTransformation(doc, id, "brown_bear", &srdItems()).ok);
    CHECK(poolLeft(doc) == 0);
    REQUIRE(endWildShape(doc, &srdItems()));
    const TransformResult empty = startTransformation(doc, id, "wolf", &srdItems());
    CHECK_FALSE(empty.ok);
    CHECK(empty.reason.find("Not enough") != std::string::npos);
}

TEST_CASE("a form the feature does not allow is refused and nothing is paid", "[transform]") {
    CharacterDocument doc = shifter();
    const std::string id = addCustomFeature(doc, shiftTrait("Wolf"), "player", 1, &srdItems());
    CHECK_FALSE(startTransformation(doc, id, "giant_boar", &srdItems()).ok);
    CHECK(poolLeft(doc) == 2);
    CHECK_FALSE(startTransformation(doc, "no_feature", "wolf", &srdItems()).ok);
}

TEST_CASE("ending the form gives the character back", "[transform]") {
    CharacterDocument doc = shifter();
    const int ac = recomputeDerived(doc, &srdItems()).derived.value("ac", 0);
    const std::string id = addCustomFeature(doc, shiftTrait("Brown Bear"), "player", 1, &srdItems());
    REQUIRE(startTransformation(doc, id, "brown_bear", &srdItems()).ok);
    REQUIRE(endWildShape(doc, &srdItems()));
    CHECK(recomputeDerived(doc, &srdItems()).derived.value("ac", 0) == ac);
    CHECK(activeFormOf(doc.entity(), &srdItems()) == nullptr);
}

TEST_CASE("losing the feature ends the form", "[transform]") {
    CharacterDocument doc = shifter();
    const std::string id = addCustomFeature(doc, shiftTrait("Wolf"), "player", 1, &srdItems());
    REQUIRE(startTransformation(doc, id, "wolf", &srdItems()).ok);
    REQUIRE(removeCustomFeature(doc, id, &srdItems()));
    CHECK(activeFormOf(doc.entity(), &srdItems()) == nullptr);
}

TEST_CASE("a monster record reads as a form", "[transform]") {
    const OrderedJson monster = OrderedJson::parse(R"({"id":"m","name":"Glider","cr":0.5,"type":"beast","size":"small","stats":{"str":6,"dex":16},
        "ac":{"value":14},"hp":{"average":9},"speed":{"walk":20,"fly":60},
        "features":[{"name":"Talons","abilityEffects":[{"type":"damage","dice":"1d6","damageType":"slashing"}]}]})");
    const OrderedJson form = beastFormFromMonster(monster);
    CHECK(form.value("ac", 0) == 14);
    CHECK(form.value("hp", 0) == 9);
    CHECK(form.value("speed", 0) == 20);
    CHECK(form.value("flySpeed", 0) == 60);
    CHECK(form.value("challengeRating", 0.0) == 0.5);
    REQUIRE(form["attacks"].size() == 1);
    CHECK(form["attacks"][0]["effect"].value("dice", std::string()) == "1d6");
}

// The 2024 records give one walking speed and the other speeds as a feature's effects.
TEST_CASE("a form swims, climbs and flies as its record's features say", "[transform][editions]") {
    const auto form = [](const char* id) {
        const OrderedJson* found = srdItems().findRecord("monster", id);
        REQUIRE(found != nullptr);
        return beastFormFromMonster(*found);
    };
    const OrderedJson aboleth = form("aboleth_2024");
    CHECK(aboleth.value("speed", 0) == 10);
    CHECK(aboleth.value("swimSpeed", 0) == 40);
    CHECK_FALSE(aboleth.contains("flySpeed"));
    const OrderedJson dragon = form("adult_red_dragon_2024");
    CHECK(dragon.value("climbSpeed", 0) == 40);
    CHECK(dragon.value("flySpeed", 0) == 80);
}

TEST_CASE("a form that is not a Wild Shape beast is read from the state, not the beast list", "[transform]") {
    CharacterDocument doc = shifter();
    const std::string id = addCustomFeature(doc, shiftTrait("Goblin"), "player", 1, &srdItems());
    REQUIRE(startTransformation(doc, id, "goblin", &srdItems()).ok);
    REQUIRE(activeFormOf(doc.entity(), &srdItems()));
    CHECK(activeFormOf(doc.entity(), &srdItems())->value("name", std::string()) == "Goblin");
    CHECK(recomputeDerived(doc, &srdItems()).derived.value("ac", 0) == 15);
}

TEST_CASE("losing the feature leaves no number of the form behind on the character", "[transform][review]") {
    CharacterDocument doc = shifter();
    const int ownAc = recomputeDerived(doc, &srdItems()).derived.value("ac", 0);
    const std::string id = addCustomFeature(doc, shiftTrait("Goblin"), "player", 1, &srdItems());
    REQUIRE(startTransformation(doc, id, "goblin", &srdItems()).ok);
    REQUIRE(doc.entity()["derived"].value("ac", 0) == 15);
    REQUIRE(removeCustomFeature(doc, id, &srdItems()));
    CHECK(doc.entity()["derived"].value("ac", 0) == ownAc);   // what the file keeps, not only what is worked out again
}

TEST_CASE("a challenge-rating formula uses the final scores when the form is taken", "[transform][review]") {
    CharacterDocument doc = shifter();   // WIS 14, +1 as a human: 15, modifier 2; base modifier 2 as well
    doc.entity()["stats"]["wis"] = 15;     // 16 with the bonus: modifier 3, base modifier 2
    const std::string id = addCustomFeature(doc, shiftTrait("", "beast", "wis_modifier - 2"), "player", 1, &srdItems());   // CR 1 by the final score
    REQUIRE(startTransformation(doc, id, "brown_bear", &srdItems()).ok);   // CR 1
}

// backlog 1/04 (found 2026-11-16): the highest challenge rating written as the books write it, "1/4", was read as 1
TEST_CASE("a highest challenge rating written as a fraction is that fraction", "[transform]") {
    auto has = [](const std::vector<std::string>& names, const char* name) { return std::find(names.begin(), names.end(), name) != names.end(); };
    {
        CharacterDocument doc = shifter();
        const auto names = formNames(doc, addCustomFeature(doc, shiftTrait("", "beast", "1/4"), "player", 1, &srdItems()));
        CHECK(has(names, "Wolf"));               // CR 1/4
        CHECK_FALSE(has(names, "Brown Bear"));   // CR 1
    }
    {
        CharacterDocument doc = shifter();
        const auto names = formNames(doc, addCustomFeature(doc, shiftTrait("", "beast", "1/8"), "player", 1, &srdItems()));
        CHECK_FALSE(has(names, "Wolf"));
        CHECK_FALSE(names.empty());              // the CR 0 and 1/8 beasts
    }
    {
        CharacterDocument doc = shifter();
        const auto names = formNames(doc, addCustomFeature(doc, shiftTrait("", "beast", " 1 / 2 "), "player", 1, &srdItems()));
        CHECK(has(names, "Wolf"));
        CHECK_FALSE(has(names, "Brown Bear"));
    }
}
