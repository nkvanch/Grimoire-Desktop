// The Exploration view's data (phone-parity wave 3, D2): player-set senses and speeds, features starred for exploration, and the
// exploration notes, in the phone app's own shapes (src/components/sheet/TabExploration.tsx) so either app reads what the other wrote.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Exploration.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighter() {
    CharacterSpec spec;
    spec.id = "explorer";
    spec.name = "Explorer";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 8}, {"wis", 10}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

const OrderedJson* featureNamed(const CharacterDocument& doc, const std::string& id) {
    for (const auto& f : doc.entity()["features"])
        if (f.value("id", std::string()) == id) return &f;
    return nullptr;
}

} // namespace

TEST_CASE("player-set senses show in the derived senses and can be taken away", "[exploration]") {
    CharacterDocument doc = fighter();
    setManualSenses(doc, {{"darkvision", 60, ""}}, &srdItems());
    const OrderedJson senses = recomputeDerived(doc, &srdItems()).derived["senses"];
    bool found = false;
    for (const auto& s : senses) found = found || (s.value("type", std::string()) == "darkvision" && s.value("range", 0) == 60);
    CHECK(found);

    const OrderedJson* f = featureNamed(doc, "manual_senses");
    REQUIRE(f != nullptr);
    CHECK((*f)["name"] == "Senses");
    CHECK((*f)["description"] == "Player-set senses.");
    CHECK((*f)["source"] == OrderedJson({{"kind", "campaign"}, {"refId", "manual_senses"}}));
    CHECK((*f)["level"].is_null());
    CHECK((*f)["passive"] == true);
    CHECK((*f)["isActive"] == true);
    const OrderedJson& e = (*f)["effects"][0];
    CHECK(e["type"] == "grant_sense");
    CHECK(e["target"] == "senses");
    CHECK(e["operation"] == "add");
    CHECK(e["senseType"] == "darkvision");
    CHECK(e["senseRange"] == 60);
    CHECK_FALSE(e.contains("senseNote"));   // written only when there is one

    const auto back = manualSensesOf(doc.entity());
    REQUIRE(back.size() == 1);
    CHECK(back[0].type == "darkvision");
    CHECK(back[0].range == 60);

    setManualSenses(doc, {}, &srdItems());
    CHECK(featureNamed(doc, "manual_senses") == nullptr);
}

TEST_CASE("player-set speeds show in the derived movement", "[exploration]") {
    CharacterDocument doc = fighter();
    setManualMovement(doc, {{"fly", 30}}, &srdItems());
    const OrderedJson movement = recomputeDerived(doc, &srdItems()).derived["movement"];
    CHECK(movement.dump().find("fly") != std::string::npos);
    const OrderedJson* f = featureNamed(doc, "manual_movement");
    REQUIRE(f != nullptr);
    CHECK((*f)["name"] == "Movement");
    CHECK((*f)["effects"][0]["type"] == "grant_movement");
    CHECK((*f)["effects"][0]["movementType"] == "fly");
    CHECK((*f)["effects"][0]["movementRange"] == 30);
    CHECK(manualMovementOf(doc.entity()).size() == 1);
    setManualMovement(doc, {}, &srdItems());
    CHECK(featureNamed(doc, "manual_movement") == nullptr);
}

TEST_CASE("a feature is starred for exploration and unstarred", "[exploration]") {
    CharacterDocument doc = fighter();
    const std::string id = doc.entity()["features"][0].value("id", std::string());
    CHECK(toggleExplorationTag(doc, id));
    CHECK((*featureNamed(doc, id))["explorationTag"] == true);
    CHECK(toggleExplorationTag(doc, id));
    CHECK((*featureNamed(doc, id))["explorationTag"] == false);
    CHECK_FALSE(toggleExplorationTag(doc, "nope"));
}

TEST_CASE("exploration notes are kept as the phone's JSON string", "[exploration]") {
    CharacterDocument doc = fighter();
    ExplorationNotes notes;
    notes.scratch = "door is locked";
    notes.clues = {"blood on the stairs"};
    setExplorationNotes(doc, notes);
    REQUIRE(doc.entity()["explorationNotes"].is_string());
    const OrderedJson parsed = OrderedJson::parse(doc.entity()["explorationNotes"].get<std::string>());
    std::vector<std::string> keys;
    for (const auto& [k, v] : parsed.items()) keys.push_back(k);
    CHECK(keys == std::vector<std::string>{"scratch", "objectives", "npcs", "clues", "locations"});
    CHECK(explorationNotesOf(doc.entity()).clues == std::vector<std::string>{"blood on the stairs"});

    // what the phone wrote
    doc.entity()["explorationNotes"] = R"({"scratch":"x","objectives":["find the map"],"npcs":[],"clues":[],"locations":[]})";
    const ExplorationNotes phone = explorationNotesOf(doc.entity());
    CHECK(phone.scratch == "x");
    CHECK(phone.objectives == std::vector<std::string>{"find the map"});

    // not JSON: the text is the scratch, the lists are empty (the phone's own fallback)
    doc.entity()["explorationNotes"] = "just words";
    const ExplorationNotes words = explorationNotesOf(doc.entity());
    CHECK(words.scratch == "just words");
    CHECK(words.objectives.empty());
}

TEST_CASE("exploration notes with members of the wrong type read as empty, never a crash", "[exploration]") {
    CharacterDocument doc = fighter();
    doc.entity()["explorationNotes"] = R"({"scratch":null,"objectives":"not a list","clues":[1,"a"]})";
    const ExplorationNotes n = explorationNotesOf(doc.entity());
    CHECK(n.scratch.empty());
    CHECK(n.objectives.empty());
    CHECK(n.clues == std::vector<std::string>{"a"});
}
