// MIG-019 (RST-03, RST-09): a ruleset declares its own words and creation stages; the application reads the declaration and tests no ruleset id.
// The cases run on an invented game (Starfall) and then on the D&D 5e declarations the application ships.
#include "core/app/AppRulesets.h"
#include "core/schema/RulesetDeclaration.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

const char* kStarfall = R"({
  "id": "starfall-1", "label": "Starfall", "gameId": "starfall", "gameLabel": "Starfall RPG",
  "description": "Crews, ships and the long dark between stars.",
  "accent": "rules", "playable": true,
  "terminology": {"origin": "Homeworld", "origins": "homeworlds", "class": "Calling"},
  "creationStages": [
    {"id": "basics", "label": "Crew member"},
    {"id": "species", "label": "Homeworld"},
    {"id": "class", "label": "Calling"},
    {"id": "specialty", "label": "Specialty", "when": "specialtyUnlocked"},
    {"id": "training", "label": "Training", "group": "skills", "accent": "green", "title": "Choose training", "intro": "What the crew member can do.",
     "introWhen": {"bonusTraining": "Your captain grants a bonus training."}}
  ]
})";

} // namespace

TEST_CASE("a ruleset is declared as data and read back", "[ruleset][mig019]") {
    auto parsed = RulesetDeclaration::fromJson(OrderedJson::parse(kStarfall));
    REQUIRE(parsed.has_value());
    CHECK(parsed->id == "starfall-1");
    CHECK(parsed->gameLabel == "Starfall RPG");
    CHECK(parsed->term("origin") == "Homeworld");
    CHECK(parsed->term("class") == "Calling");
    CHECK(parsed->term("background", "Background") == "Background");   // not named: the caller's word
    REQUIRE(parsed->creationStages.size() == 5);
    CHECK(parsed->creationStages[4].group == "skills");
    CHECK(parsed->creationStages[4].introWhen.at("bonusTraining") == "Your captain grants a bonus training.");
    // a stage can be offered only when something is so (CRE-08): the ruleset names the condition, the interface decides whether it holds
    CHECK(parsed->creationStages[3].when == "specialtyUnlocked");
    CHECK(parsed->creationStages[2].when.empty());

    // it survives being written and read again
    auto again = RulesetDeclaration::fromJson(parsed->toJson());
    REQUIRE(again.has_value());
    CHECK(again->toJson() == parsed->toJson());
}

TEST_CASE("a declaration that cannot be used is refused with the reason", "[ruleset][mig019]") {
    auto refuse = [](const char* text) { return RulesetDeclaration::fromJson(OrderedJson::parse(text)); };
    CHECK_FALSE(refuse(R"({"label": "No id", "gameId": "g"})").has_value());
    CHECK_FALSE(refuse(R"({"id": "x", "gameId": "g"})").has_value());                                  // no label
    CHECK_FALSE(refuse(R"({"id": "x", "label": "X"})").has_value());                                    // no game
    CHECK_FALSE(refuse(R"({"id": "x", "label": "X", "gameId": "g", "terminology": {"origin": 3}})").has_value());
    CHECK_FALSE(refuse(R"({"id": "x", "label": "X", "gameId": "g", "creationStages": [{"label": "No id"}]})").has_value());
    CHECK_FALSE(
        refuse(R"({"id": "x", "label": "X", "gameId": "g", "creationStages": [{"id": "a", "label": "A"}, {"id": "a", "label": "Again"}]})").has_value());
    CHECK_FALSE(RulesetDeclaration::fromJson(OrderedJson::parse("[1]")).has_value());
    auto bad = refuse(R"({"id": "x", "label": "X", "gameId": "g", "creationStages": [{"label": "No id"}]})");
    REQUIRE_FALSE(bad.has_value());
    CHECK(bad.error().path.find("creationStages") != std::string::npos);   // says where
}

TEST_CASE("a catalog keeps rulesets in order and refuses a repeated id", "[ruleset][mig019]") {
    RulesetCatalog catalog;
    auto starfall = RulesetDeclaration::fromJson(OrderedJson::parse(kStarfall));
    REQUIRE(starfall.has_value());
    CHECK(catalog.add(*starfall).has_value());
    CHECK_FALSE(catalog.add(*starfall).has_value());   // never half-added twice
    RulesetDeclaration second = *starfall;
    second.id = "starfall-2";
    CHECK(catalog.add(second).has_value());
    REQUIRE(catalog.all().size() == 2);
    CHECK(catalog.all()[0].id == "starfall-1");
    CHECK(catalog.find("starfall-2") != nullptr);
    CHECK(catalog.find("nothing") == nullptr);
    REQUIRE(catalog.games().size() == 1);   // the game once
    CHECK(catalog.games()[0].second == "Starfall RPG");
}

TEST_CASE("the application's catalog has the D&D editions, each with its own words and stages", "[ruleset][dnd5e][mig019]") {
    const RulesetCatalog catalog = buildAppRulesetCatalog({});
    const RulesetDeclaration* old = catalog.find("dnd5e-2014");
    const RulesetDeclaration* revised = catalog.find("dnd5e-2024");
    REQUIRE(old != nullptr);
    REQUIRE(revised != nullptr);
    CHECK(old->term("origin") == "Race");
    CHECK(old->term("origins") == "races");
    CHECK(revised->term("origin") == "Species");
    CHECK(revised->term("origins") == "species");
    CHECK(old->playable);
    CHECK(revised->playable);
    // the stages are the Builder's, in order, and the origin stage takes its label from the ruleset's own word
    std::vector<std::string> ids;
    for (const auto& s : old->creationStages) ids.push_back(s.id);
    CHECK(ids == std::vector<std::string>(
                     {"basics", "species", "class", "subclass", "levels", "background", "scores", "skills", "equipment", "spells", "features", "feats"}));
    CHECK(old->creationStages[1].label == "Race");
    CHECK(revised->creationStages[1].label == "Species");
    // the subclass is a stage of its own right after the class, offered only when the starting level unlocks one (CRE-08)
    for (const RulesetDeclaration* r : {old, revised}) {
        CHECK(r->creationStages[3].id == "subclass");
        CHECK(r->creationStages[3].label == "Subclass");
        CHECK(r->creationStages[3].when == "subclassUnlocked");
        CHECK(r->creationStages[3].group.empty());   // it is a decision about who the character is, not a group of pending choices
    }
    // the choice stages name their groups, and the feats stage has its table-rule variant
    // the levels are a stage of their own after the subclass, shown once there is more than the first level (CRE-01)
    for (const RulesetDeclaration* r : {old, revised}) {
        CHECK(r->creationStages[4].id == "levels");
        CHECK(r->creationStages[4].when == "levelsAhead");
        CHECK(r->creationStages[4].group.empty());
    }
    CHECK(old->creationStages[7].group == "skills");
    CHECK(old->creationStages[11].introWhen.count("freeFeat") == 1);
}

TEST_CASE("the other games a record can be tagged with are declared, and not playable", "[ruleset][dnd5e][mig019]") {
    const RulesetCatalog catalog = buildAppRulesetCatalog({});
    for (const char* id : {"dnd4e", "dnd3.5e", "adnd1e", "adnd2e", "pf1e", "pf2e", "ose"}) {
        const RulesetDeclaration* r = catalog.find(id);
        REQUIRE(r != nullptr);
        CHECK_FALSE(r->playable);
    }
    CHECK(catalog.find("pf2e")->gameId == "pathfinder");
    CHECK(catalog.games().size() == 3);   // Dungeons & Dragons, Pathfinder, Old-School Essentials
}

TEST_CASE("a ruleset added as data appears beside the shipped ones, and a bad one is set aside", "[ruleset][mig019]") {
    const RulesetCatalog catalog = buildAppRulesetCatalog({OrderedJson::parse(kStarfall), OrderedJson::parse(R"({"id": "broken"})")});
    CHECK(catalog.find("starfall-1") != nullptr);
    CHECK(catalog.find("broken") == nullptr);
    CHECK(catalog.find("dnd5e-2014") != nullptr);   // the shipped ones are untouched
    // a declaration cannot take a shipped id
    OrderedJson hijack = OrderedJson::parse(kStarfall);
    hijack["id"] = "dnd5e-2014";
    hijack["label"] = "Not D&D";
    CHECK(buildAppRulesetCatalog({hijack}).find("dnd5e-2014")->label != "Not D&D");
}

TEST_CASE("a ruleset declared as data is never playable: this build has the mechanics of no game but D&D 5e", "[ruleset][mig019]") {
    const RulesetCatalog catalog = buildAppRulesetCatalog({OrderedJson::parse(kStarfall)});   // the declaration says playable
    const RulesetDeclaration* r = catalog.find("starfall-1");
    REQUIRE(r != nullptr);
    CHECK_FALSE(r->playable);
    CHECK(r->term("origin") == "Homeworld");   // its words are still its own
    CHECK(catalog.find("dnd5e-2014")->playable);
}

// backlog 3/06: the abilities, the standard array and the highest level were written into the pages (13, 3 and 9 times); a ruleset declares them
TEST_CASE("a ruleset declares its abilities, its standard array and its highest level, and a page reads them from there", "[ruleset][mig019]") {
    auto parsed = RulesetDeclaration::fromJson(OrderedJson::parse(R"({"id": "starfall-1", "label": "Starfall", "gameId": "starfall",
        "abilities": ["grit", "wits", "nerve"], "standardArray": [3, 2, 1], "maxLevel": 12})"));
    REQUIRE(parsed.has_value());
    CHECK(parsed->abilities == std::vector<std::string>({"grit", "wits", "nerve"}));
    CHECK(parsed->standardArray == std::vector<int>({3, 2, 1}));
    CHECK(parsed->maxLevel == 12);
    auto again = RulesetDeclaration::fromJson(parsed->toJson());
    REQUIRE(again.has_value());
    CHECK(again->toJson() == parsed->toJson());

    // not declared: nothing, and the page shows no list rather than another game's
    auto bare = RulesetDeclaration::fromJson(OrderedJson::parse(R"({"id": "x", "label": "X", "gameId": "g"})"));
    REQUIRE(bare.has_value());
    CHECK(bare->abilities.empty());
    CHECK(bare->standardArray.empty());
    CHECK(bare->maxLevel == 0);

    auto refuse = [](const char* text) { return RulesetDeclaration::fromJson(OrderedJson::parse(text)).has_value(); };
    CHECK_FALSE(refuse(R"({"id": "x", "label": "X", "gameId": "g", "abilities": ["a", "a"]})"));    // twice
    CHECK_FALSE(refuse(R"({"id": "x", "label": "X", "gameId": "g", "abilities": ["a", 3]})"));
    CHECK_FALSE(refuse(R"({"id": "x", "label": "X", "gameId": "g", "standardArray": [15, "x"]})"));
    CHECK_FALSE(refuse(R"({"id": "x", "label": "X", "gameId": "g", "maxLevel": -1})"));

    const RulesetCatalog catalog = buildAppRulesetCatalog({});
    for (const char* id : {"dnd5e-2014", "dnd5e-2024"}) {
        const RulesetDeclaration* d = catalog.find(id);
        REQUIRE(d != nullptr);
        CHECK(d->abilities == std::vector<std::string>({"str", "dex", "con", "int", "wis", "cha"}));
        CHECK(d->standardArray == std::vector<int>({15, 14, 13, 12, 10, 8}));
        CHECK(d->maxLevel == 20);
    }
}

TEST_CASE("a declaration carries its facts unread", "[ruleset][facts]") {
    OrderedJson doc = OrderedJson::parse(kStarfall);
    doc["facts"] = OrderedJson{{"anything", OrderedJson::array({1, 2})}};
    auto parsed = RulesetDeclaration::fromJson(doc);
    REQUIRE(parsed);
    CHECK(parsed->facts["anything"] == OrderedJson::array({1, 2}));
    CHECK(parsed->toJson()["facts"] == doc["facts"]);
    auto plain = RulesetDeclaration::fromJson(OrderedJson::parse(kStarfall));
    REQUIRE(plain);
    CHECK(plain->facts.is_object());
    CHECK(plain->facts.empty());
    CHECK_FALSE(plain->toJson().contains("facts"));
}

TEST_CASE("facts that are not an object are refused", "[ruleset][facts]") {
    OrderedJson doc = OrderedJson::parse(kStarfall);
    doc["facts"] = OrderedJson::array({1});
    CHECK_FALSE(RulesetDeclaration::fromJson(doc));
}
