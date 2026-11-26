// A spell pick authored in the builder (found 2026-11-13: the choice editor had feature pools for invocation-like picks, but no spell
// pick, so a Mystic-Arcanum-like "one 6th-level spell from the warlock list" or a High Elf's "one wizard cantrip" could not be made).
// The draft compiles to the same spellFilter the engine reads for the SRD's own picks; the free casting, where wanted, is a trait.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <set>

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

OrderedJson draft(const std::string& count, const OrderedJson& lists, const OrderedJson& levels, const std::string& prompt = "") {
    return OrderedJson{{"localId", "arcanum"}, {"kind", "spell"}, {"count", count}, {"prompt", prompt}, {"spellLists", lists}, {"spellLevels", levels}};
}

} // namespace

TEST_CASE("a spell pick compiles to the filter the engine reads: these lists, these levels", "[homebrew][spellpick]") {
    const OrderedJson def = draftChoiceToDefinition(draft("1", {"warlock"}, {6}), "cls_");
    CHECK(def["id"] == "cls_arcanum");
    CHECK(def["kind"] == "spell");
    CHECK(def["count"] == 1);
    CHECK(def["pool"] == "all");
    CHECK(def["required"] == true);
    // a level named outright is offered whatever the character's slots reach (an arcanum is above them)
    CHECK(def["spellFilter"] == OrderedJson{{"lists", {"warlock"}}, {"levels", {6}}, {"ignoreSlotCap", true}});
    CHECK_FALSE(def["prompt"].get<std::string>().empty());
}

TEST_CASE("a spell pick with no lists and no levels is the class's own list at the levels its slots reach", "[homebrew][spellpick]") {
    const OrderedJson def = draftChoiceToDefinition(draft("2", OrderedJson::array(), OrderedJson::array(), "Learn two spells."), "cls_");
    CHECK_FALSE(def.contains("spellFilter"));
    CHECK(def["count"] == 2);
    CHECK(def["prompt"] == "Learn two spells.");
}

TEST_CASE("a spell pick of cantrips from another class's list", "[homebrew][spellpick]") {
    const OrderedJson def = draftChoiceToDefinition(draft("1", {"wizard"}, {0}), "race_");
    CHECK(def["spellFilter"]["levels"] == OrderedJson::array({0}));
    CHECK(def["spellFilter"]["lists"] == OrderedJson::array({"wizard"}));
    // a level written by the window arrives as a double: 0.0 is the cantrip level all the same
    const OrderedJson fromWindow = draftChoiceToDefinition(draft("1", {"wizard"}, {0.0}), "race_");
    CHECK(validateDraftChoice(draft("1", {"wizard"}, {0.0})).empty());
    CHECK(fromWindow["spellFilter"]["levels"] == OrderedJson::array({0}));
    CHECK_FALSE(validateDraftChoice(draft("1", {"wizard"}, {6.5})).empty());
}

TEST_CASE("a spell pick with no spells to pick, or a level past 9th, is refused", "[homebrew][spellpick]") {
    CHECK(validateDraftChoice(draft("1", {"warlock"}, {6})).empty());
    CHECK_FALSE(validateDraftChoice(draft("0", {"warlock"}, {6})).empty());
    CHECK_FALSE(validateDraftChoice(draft("1", {"warlock"}, {10})).empty());
    CHECK_FALSE(validateDraftChoice(draft("1", {"warlock"}, {-1})).empty());
    CHECK_FALSE(validateDraftChoice(draft("1", {""}, {6})).empty());   // a list with no name
}

TEST_CASE("a saved spell pick reopens in the editor as it was written", "[homebrew][spellpick]") {
    const OrderedJson written = draft("1", {"warlock", "sorcerer"}, {6, 7}, "Pick your arcanum.");
    const auto reopened = definitionToDraftChoice(draftChoiceToDefinition(written, "cls_"), "cls_");
    REQUIRE(reopened.has_value());
    CHECK((*reopened)["localId"] == "arcanum");
    CHECK((*reopened)["kind"] == "spell");
    CHECK((*reopened)["count"] == "1");
    CHECK((*reopened)["prompt"] == "Pick your arcanum.");
    CHECK((*reopened)["spellLists"] == OrderedJson::array({"warlock", "sorcerer"}));
    CHECK((*reopened)["spellLevels"] == OrderedJson::array({6, 7}));
}

TEST_CASE("a spell choice the builder did not write (a class's own 'one more spell known') is not reopened as a pick, so it is kept as it is",
          "[homebrew][spellpick]") {
    const OrderedJson classOwn = OrderedJson{{"id", "cls_spells_3"}, {"prompt", "Choose 1 more warlock spell known."},
                                             {"kind", "spell"},      {"count", 1},
                                             {"pool", "all"},        {"grants", OrderedJson::array()},
                                             {"required", true},     {"resolved", false}};
    CHECK_FALSE(definitionToDraftChoice(classOwn, "cls_").has_value());
}

// found by review: a filter that names levels but no lists used the class tags only, skipping the class's own list source and the spell list the player
// picked, so a homebrew class's "one 6th-level spell from my own list" could come up empty
TEST_CASE("a spell pick that names levels but no lists draws on the class's own pool: here the spell list the player picked", "[homebrew][spellpick]") {
    ItemCatalog c;
    c.addPack(OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json")));
    c.setHomebrew("spellList", OrderedJson{{"id", "short_list"}, {"name", "Short list"}, {"spellIds", {"magic_missile", "shield", "fireball"}}});
    CharacterSpec s;
    s.id = "pick-own-pool";
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = "sorcerer";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 10}, {"dex", 14}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 16}};
    s.level = 5;
    CreationResult made = createCharacter(s, testsupport::ids(), c, LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument doc = *made.character;
    const OrderedJson def = draftChoiceToDefinition(draft("1", OrderedJson::array(), {1}), "cls_");
    doc.entity()["choices"].push_back(OrderedJson{{"id", "cls_arcanum"},
                                                  {"definition", def},
                                                  {"grantedAt", 5},
                                                  {"resolved", false},
                                                  {"selections", OrderedJson::array()},
                                                  {"sourceKind", "class"},
                                                  {"sourceId", "sorcerer"}});
    std::set<std::string> offered;
    for (const auto& o : spellChoiceOptions(doc, "cls_arcanum", "short_list", c)) offered.insert(o.value("id", std::string()));
    CHECK(offered == std::set<std::string>{"magic_missile", "shield"});   // the list's 1st-level spells; fireball is 3rd
}
