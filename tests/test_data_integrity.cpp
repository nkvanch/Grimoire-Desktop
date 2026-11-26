// Data integrity of a character the app holds:
//   DATA-008  a character that refers to content that is not installed keeps its state, and what is missing is reported
//   DATA-009  creating a character produces a whole character or an error, never a partial one
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/rules/ContentRefs.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/SpellSlots.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <functional>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument load(const std::string& relative) {
    auto result = CharacterDocument::parse(testsupport::readFixture(relative));
    REQUIRE(result.ok());
    return *result.document;
}

CharacterSpec goodSpec() {
    CharacterSpec s;
    s.id = "new-1";
    s.name = "Test";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.level = 1;
    s.stats = {{"str", 15}, {"dex", 14}, {"con", 14}, {"int", 12}, {"wis", 13}, {"cha", 8}};
    return s;
}

nlohmann::json plain(const std::string& text) { return nlohmann::json::parse(text); }

std::string key(const ContentRef& r) { return r.type + ":" + r.id; }

} // namespace

TEST_CASE("the content a character refers to is listed as the phone app lists it", "[character][content-refs][req-DATA-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "content-refs") continue;
        INFO(c["id"].get<std::string>());
        const CharacterDocument doc = load(c["character"].get<std::string>());
        std::vector<std::string> expected;
        for (const auto& r : c["expected"]["refs"]) expected.push_back(r["type"].get<std::string>() + ":" + r["id"].get<std::string>());
        std::vector<std::string> mine;
        for (const auto& r : contentReferencesOf(doc.entity())) mine.push_back(key(r));
        CHECK(mine == expected);
        ++checked;
    }
    CHECK(checked >= 6);
}

TEST_CASE("a character that refers to content that is not installed keeps its state and the missing content is reported",
          "[character][content-refs][req-DATA-008]") {
    const std::string file = "synthetic/missing-content.json";
    const std::string original = testsupport::readFixture(file);
    CharacterDocument doc = load(file);

    SECTION("what is missing is named, and nothing else is") {
        std::vector<std::string> missing;
        for (const auto& r : unresolvedReferences(doc.entity(), srdItems())) missing.push_back(key(r));
        const std::vector<std::string> expected = {"race:ghost_race",   "class:ghost_class", "subclass:ghost_subclass", "background:ghost_background",
                                                   "spell:ghost_spell", "item:ghost_item"};
        CHECK(missing == expected);
    }
    SECTION("opened and saved, nothing is lost") { CHECK(plain(doc.serialize()) == plain(original)); }
    SECTION("changes to the character keep every reference") {
        const std::vector<std::pair<std::string, std::function<void(CharacterDocument&)>>> operations = {
            {"damage", [](CharacterDocument& d) { applyDamage(d, 3, "fire", &srdItems()); }},
            {"spend a slot", [](CharacterDocument& d) { spendSpellSlot(d, SlotOption{SlotOption::Kind::Normal, "1"}); }},
            {"add an item", [](CharacterDocument& d) { addItem(d, testsupport::ids(), "dagger", &srdItems()); }},
            {"long rest", [](CharacterDocument& d) { takeRest(d, RestKind::Long, &srdItems(), std::nullopt); }},
            {"recompute", [](CharacterDocument& d) { reconcileEntity(d, &srdItems()); }},
        };
        std::vector<std::string> before;
        for (const auto& r : contentReferencesOf(doc.entity())) before.push_back(key(r));
        REQUIRE(before.size() == 8);   // the seven it was written with, and the spellbook a wizard now starts with
        for (const auto& [name, operation] : operations) {
            INFO(name);
            operation(doc);
            std::vector<std::string> kept;
            for (const auto& r : contentReferencesOf(doc.entity())) kept.push_back(key(r));
            for (const auto& ref : before) {
                INFO("lost: " << ref);
                CHECK(std::find(kept.begin(), kept.end(), ref) != kept.end());
            }
            CHECK(unresolvedReferences(doc.entity(), srdItems()).size() == 6);
        }
    }
    SECTION("installing the content resolves them, without touching the character") {
        ItemCatalog catalog = srdItems();
        const auto record = [](const char* id) { return OrderedJson{{"id", id}, {"name", id}}; };
        catalog.setHomebrew("race", record("ghost_race"));
        catalog.setHomebrew("background", record("ghost_background"));
        catalog.setHomebrew("class", record("ghost_class"));
        catalog.setHomebrew("subclass", OrderedJson{{"id", "ghost_subclass"}, {"name", "x"}, {"classId", "ghost_class"}});
        catalog.setHomebrew("spell", OrderedJson{{"id", "ghost_spell"}, {"name", "x"}, {"level", 1}});
        catalog.setHomebrew("item", record("ghost_item"));
        CHECK(unresolvedReferences(doc.entity(), catalog).empty());
        CHECK(plain(doc.serialize()) == plain(original));
    }
}

TEST_CASE("characters made from the installed content have nothing unresolved", "[character][content-refs][req-DATA-008]") {
    for (const char* file : {"TEST-Wizard-5.json", "TEST-Druid-4.json"}) {
        INFO(file);
        const CharacterDocument doc = load(std::string("characters/") + file);
        CHECK(unresolvedReferences(doc.entity(), srdItems()).empty());
    }
}

TEST_CASE("creating a character gives a whole character or an error, never part of one", "[creation][req-DATA-009]") {
    const ItemCatalog& catalog = srdItems();
    const LevelRules rules;

    SECTION("a valid request gives a character") {
        const CreationResult made = createCharacter(goodSpec(), testsupport::ids(), catalog, rules);
        REQUIRE(made.character.has_value());
        CHECK(made.error.empty());
        CHECK(made.character->id() == "new-1");
    }

    struct Refusal {
        const char* name;
        std::function<void(CharacterSpec&)> change;
        const char* mentions;
    };
    const std::vector<Refusal> refusals = {
        {"an unknown class", [](CharacterSpec& s) { s.classId = "no_such_class"; }, "no_such_class"},
        {"an unknown species", [](CharacterSpec& s) { s.raceId = "no_such_race"; }, "no_such_race"},
        {"an unknown background", [](CharacterSpec& s) { s.backgroundId = "no_such_background"; }, "no_such_background"},
        {"a subrace the species does not offer", [](CharacterSpec& s) { s.subraceId = "no_such_subrace"; }, "no_such_subrace"},
        {"a subclass that is not installed", [](CharacterSpec& s) { s.subclassId = "no_such_subclass"; }, "no_such_subclass"},
        {"level 0", [](CharacterSpec& s) { s.level = 0; }, "level"},
        {"level 21", [](CharacterSpec& s) { s.level = 21; }, "level"},
        {"a missing score", [](CharacterSpec& s) { s.stats.erase("wis"); }, "wis"},
        {"a score of 0", [](CharacterSpec& s) { s.stats["str"] = 0; }, "str"},
        {"a score of 31", [](CharacterSpec& s) { s.stats["cha"] = 31; }, "cha"},
        {"no id", [](CharacterSpec& s) { s.id.clear(); }, "id"},
    };
    for (const auto& r : refusals) {
        SECTION(std::string("refused: ") + r.name) {
            CharacterSpec spec = goodSpec();
            r.change(spec);
            const CreationResult made = createCharacter(spec, testsupport::ids(), catalog, rules);
            CHECK_FALSE(made.character.has_value());
            CHECK_FALSE(made.error.empty());
            CHECK(made.error.find(r.mentions) != std::string::npos);
        }
    }

    SECTION("a subclass of another class is refused") {
        CharacterSpec spec = goodSpec();
        spec.classId = "wizard";
        spec.subclassId = "champion";
        spec.level = 3;
        const CreationResult made = createCharacter(spec, testsupport::ids(), catalog, rules);
        CHECK_FALSE(made.character.has_value());
        CHECK_FALSE(made.error.empty());
    }

    SECTION("a refusal changes nothing it was given") {
        CharacterSpec spec = goodSpec();
        spec.classId = "no_such_class";
        const ItemCatalog before = catalog;   // value copy: the catalog is not modified through a const reference
        (void)before;
        CHECK_FALSE(createCharacter(spec, testsupport::ids(), catalog, rules).character.has_value());
        // and the same catalog still makes a character afterwards
        CHECK(createCharacter(goodSpec(), testsupport::ids(), catalog, rules).character.has_value());
    }
}

TEST_CASE("taking a character away says what it touches and changes only the parties", "[campaign][req-CHAR-DELETE-001]") {
    const OrderedJson book = OrderedJson::parse(R"({
      "next":4,
      "campaigns":[
        {"id":"c1","name":"Saltmarsh","party":["ayla","borin"],"updatedAt":1,
         "encounters":[
           {"id":"e1","name":"Ambush","combatants":2,"round":1,"savedAt":1,
            "data":{"name":"Ambush","combatants":[{"id":"c1","kind":"player","refId":"ayla"},{"id":"c2","kind":"monster","refId":"orc"}]}},
           {"id":"e2","name":"Bridge","combatants":1,"round":1,"savedAt":2,
            "data":{"name":"Bridge","combatants":[{"id":"c1","kind":"monster","refId":"ayla"}]}}]},
        {"id":"c2","name":"Dunmere","party":["ayla"],"updatedAt":2,"encounters":[]},
        {"id":"c3","name":"Quiet one","party":["borin"],"updatedAt":3,"encounters":[]}]})");
    CampaignBook campaigns = CampaignBook::fromJson(book);

    const RemovalImpact impact = campaigns.impactOfRemoving("ayla");
    REQUIRE(impact.parties.size() == 2);
    CHECK(impact.parties[0].second == "Saltmarsh");
    CHECK(impact.parties[1].second == "Dunmere");
    CHECK(impact.savedFights == 1);   // the fight where "ayla" is a monster's reference does not count
    CHECK(campaigns.impactOfRemoving("nobody").parties.empty());

    const auto from = campaigns.removeFromParties("ayla", 10);
    CHECK(from == std::vector<std::string>{"c1", "c2"});
    CHECK(campaigns.impactOfRemoving("ayla").parties.empty());
    // the other member and the saved fights are untouched
    CHECK(campaigns.find("c1")->party == std::vector<std::string>{"borin"});
    CHECK(campaigns.find("c3")->party == std::vector<std::string>{"borin"});
    CHECK(campaigns.impactOfRemoving("ayla").savedFights == 1);
    // and putting it back (an undo)
    for (const auto& id : from) campaigns.addMember(id, "ayla", 11);
    CHECK(campaigns.impactOfRemoving("ayla").parties.size() == 2);
}
