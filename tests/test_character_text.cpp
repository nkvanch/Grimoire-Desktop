// A character as readable text (phone features, Task 3): Markdown and plain text, as the phone's io/exportText.ts writes them.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/CharacterText.h"
#include "core/ruleset/dnd5e/rules/Creation.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument wizard() {
    CharacterSpec spec;
    spec.id = "texty";
    spec.name = "Mira Vale";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "wizard";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = 1;
    spec.stats = {{"str", 8}, {"dex", 14}, {"con", 13}, {"int", 16}, {"wis", 12}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

bool has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

} // namespace

TEST_CASE("the Markdown has the phone's sections and the numbers the sheet shows", "[text]") {
    const CharacterDocument doc = wizard();
    const std::string md = characterMarkdown(doc, srdItems());
    CHECK(md.rfind("# Mira Vale\n", 0) == 0);
    for (const char* section : {"## Ability Scores", "## Saving Throws", "## Skills", "## Equipment", "## Features & Traits"}) CHECK(has(md, section));
    CHECK(has(md, "*Level 1 Human Wizard"));
    CHECK(has(md, "| Intelligence | 17 | +3 |"));   // the human's +1 is in, as the sheet shows it
    CHECK(has(md, "**AC** "));
    CHECK(has(md, "- ● **Intelligence** +5"));      // a trained save: modifier plus the proficiency bonus
    CHECK(has(md, "- ○ **Strength** "));
}

TEST_CASE("spellcasting is listed for a caster and left out for anyone else", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["spellcasting"]["cantrips"] = OrderedJson::array({"firebolt"});
    doc.entity()["spellcasting"]["known"] = OrderedJson::array({"magic_missile"});
    const std::string md = characterMarkdown(doc, srdItems());
    CHECK(has(md, "## Spellcasting"));
    CHECK(has(md, "- Fire Bolt *(cantrip)*"));
    CHECK(has(md, "- Magic Missile"));
    doc.entity()["spellcasting"] = nullptr;
    CHECK_FALSE(has(characterMarkdown(doc, srdItems()), "## Spellcasting"));
}

TEST_CASE("a name that is not in the library reads as written", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["inventory"]["carried"].push_back(OrderedJson{{"id", "i9"}, {"itemId", "mystery_thing"}, {"quantity", 3}});
    const std::string md = characterMarkdown(doc, srdItems());
    CHECK(has(md, "- mystery_thing ×3"));
}

TEST_CASE("an unnamed character is called Unnamed", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["identity"]["name"] = "";
    CHECK(characterMarkdown(doc, srdItems()).rfind("# Unnamed\n", 0) == 0);
}

TEST_CASE("plain text drops the Markdown marks the phone drops", "[text]") {
    const std::string md = "# Mira Vale\n\n*Level 1 Human Wizard*\n\n**AC** 12\n\n| Ability | Score | Mod |\n|---|---|---|\n| Strength | 8 | -1 |\n\n- ● "
                           "**Intelligence** +5\n\n\n\n[label](http://x)";
    const std::string text = stripMarkdown(md);
    CHECK(has(text, "MIRA VALE"));
    CHECK_FALSE(has(text, "#"));
    CHECK_FALSE(has(text, "**"));
    CHECK(has(text, "Level 1 Human Wizard"));
    CHECK(has(text, "Strength  8  -1"));
    CHECK_FALSE(has(text, "---"));
    CHECK(has(text, "- Intelligence +5"));
    CHECK(has(text, "label"));
    CHECK_FALSE(has(text, "http://x"));
    CHECK_FALSE(has(text, "\n\n\n"));
}

TEST_CASE("the text of a whole character has no Markdown left", "[text]") {
    const std::string text = characterText(wizard(), srdItems());
    CHECK(has(text, "ABILITY SCORES"));
    CHECK_FALSE(has(text, "## "));
    CHECK_FALSE(has(text, "**"));
}

TEST_CASE("the sheet model has the numbers a printed sheet needs", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["spellcasting"]["cantrips"] = OrderedJson::array({"firebolt"});
    const OrderedJson model = characterSheetModel(doc, srdItems());
    CHECK(model.value("name", std::string()) == "Mira Vale");
    CHECK(model.value("prof", std::string()) == "+2");
    REQUIRE(model["abilities"].size() == 6);
    CHECK(model["abilities"][3].value("label", std::string()) == "Intelligence");
    CHECK(model["abilities"][3].value("mod", std::string()) == "+3");
    CHECK(model["abilities"][3].value("save", std::string()) == "+5");
    CHECK(model["abilities"][3].value("saveProf", false));
    REQUIRE(model["skills"].size() == 18);
    CHECK(model.value("passive", 0) == 11);   // 10 + the wisdom modifier of a 12
    CHECK(model.value("hitDice", std::string()) == "1d6");
    REQUIRE(model["casting"].is_object());
    CHECK(model["casting"]["cantrips"][0] == "Fire Bolt");
}

TEST_CASE("a character that casts nothing has no casting block", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["spellcasting"] = nullptr;
    CHECK(characterSheetModel(doc, srdItems())["casting"].is_null());
}

TEST_CASE("saves and passive Perception are what the engine works out, effects included", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["characterOverrides"] = OrderedJson::array({OrderedJson{{"active", true}, {"stat", "savingThrows.str"}, {"operation", "add"}, {"value", 3}},
                                                             OrderedJson{{"active", true}, {"stat", "passivePerception"}, {"operation", "add"}, {"value", 5}}});
    CHECK(has(characterMarkdown(doc, srdItems()), "**Strength** +2"));   // -1 and the 3 an effect adds
    const OrderedJson model = characterSheetModel(doc, srdItems());
    CHECK(model["abilities"][0].value("save", std::string()) == "+2");
    CHECK(model.value("passive", 0) == 16);
}

TEST_CASE("hit dice are the character's own, one pool per class", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["resources"]["hitDice"] =
        OrderedJson{{"pools", OrderedJson::array({OrderedJson{{"die", 10}, {"total", 3}}, OrderedJson{{"die", 6}, {"total", 2}}})}};
    CHECK(characterSheetModel(doc, srdItems()).value("hitDice", std::string()) == "3d10 + 2d6");
}

TEST_CASE("the notes the desktop keeps reach the sheet", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["explorationNotes"] = R"({"scratch":"Owes the baker","objectives":["Find the key","Leave town"]})";
    const std::string notes = characterSheetModel(doc, srdItems()).value("notes", std::string());
    CHECK(has(notes, "Owes the baker"));
    CHECK(has(notes, "Objectives: Find the key; Leave town"));
}

TEST_CASE("a flag written as a number, or something else, is read and not thrown at", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["skills"]["skills"]["arcana"] = OrderedJson{{"trained", 1}, {"expertise", "yes"}};
    doc.entity()["features"].push_back(OrderedJson{{"id", "odd"}, {"name", "Odd one"}, {"description", "text"}, {"passive", "maybe"}});
    CHECK_NOTHROW(characterMarkdown(doc, srdItems()));
    CHECK_NOTHROW(characterSheetModel(doc, srdItems()));
    const OrderedJson model = characterSheetModel(doc, srdItems());
    bool arcanaTrained = false;
    for (const auto& s : model["skills"])
        if (s.value("name", std::string()) == "Arcana") arcanaTrained = s.value("prof", false);
    CHECK(arcanaTrained);
}

TEST_CASE("a feature with its own activation is played from the app, not printed, and known and prepared spells are both listed", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["features"].push_back(
        OrderedJson{{"id", "act"}, {"name", "Active Thing"}, {"description", "x"}, {"activation", OrderedJson{{"type", "action"}}}});
    doc.entity()["spellcasting"]["known"] = OrderedJson::array({"magic_missile"});
    doc.entity()["spellcasting"]["prepared"] = OrderedJson::array({"shield", "magic_missile"});
    const OrderedJson model = characterSheetModel(doc, srdItems());
    for (const auto& f : model["features"]) CHECK(f.value("name", std::string()) != "Active Thing");
    REQUIRE(model["casting"]["spells"].size() == 2);
    CHECK(model["casting"]["spells"][0] == "Magic Missile");
}

TEST_CASE("plain text of a very long line neither throws nor loses the words", "[text]") {
    const std::string long_line = "word *x* " + std::string(200000, 'a') + " **bold** [label](http://x)";
    std::string text;
    CHECK_NOTHROW(text = stripMarkdown(long_line));
    CHECK(has(text, "word x "));
    CHECK(has(text, " bold label"));
    CHECK_FALSE(has(text, "http"));
}

TEST_CASE("the printed sheet names tools and languages as the books do", "[text]") {
    CharacterDocument doc = wizard();
    doc.entity()["proficiencies"]["tools"] = OrderedJson::array({"thieves_tools", "clockwork kit"});
    doc.entity()["proficiencies"]["languages"] = OrderedJson::array({"thieves_cant", "old_gearish"});
    const OrderedJson model = characterSheetModel(doc, srdItems());
    std::map<std::string, std::string> profs;
    for (const auto& p : model["profs"]) profs[p["label"].get<std::string>()] = p["text"].get<std::string>();
    CHECK(profs["Tools"] == "Thieves' Tools, Clockwork Kit");
    CHECK(profs["Languages"] == "Thieves' Cant, Old Gearish");
}
