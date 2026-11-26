// The info page: what a character has chosen, laid out to read (found 2026-11-13: nothing on the sheet said it in one place).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/CharacterInfo.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

const ItemCatalog& packs() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c;
        for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) c.addPack(OrderedJson::parse(testsupport::readFixture(file)));
        return c;
    }();
    return catalog;
}

CharacterDocument load(const char* name) {
    const auto parsed = CharacterDocument::parse(testsupport::readFixture(std::string("characters/") + name));
    REQUIRE(parsed.document.has_value());
    return *parsed.document;
}

// the rows of one section, or nothing when the page has no such section
OrderedJson rowsOf(const OrderedJson& info, const std::string& title) {
    for (const auto& s : info["sections"])
        if (s["title"] == title) return s["rows"];
    return OrderedJson::array();
}

// the value of the first row with this label in a section, "" when there is none
std::string valueOf(const OrderedJson& info, const std::string& title, const std::string& label) {
    for (const auto& r : rowsOf(info, title))
        if (r["label"] == label) return r["value"].get<std::string>();
    return {};
}

bool anyValueContains(const OrderedJson& info, const std::string& title, const std::string& text) {
    for (const auto& r : rowsOf(info, title))
        if (r["value"].get<std::string>().find(text) != std::string::npos) return true;
    return false;
}

} // namespace

TEST_CASE("the info page names the species, the background, the class and the subclass", "[info]") {
    const OrderedJson info = characterInfo(load("TEST-Wizard-2014-L5.json"), packs());
    CHECK(valueOf(info, "Origin", "Species") == "Human");
    CHECK(valueOf(info, "Origin", "Background") == "Acolyte");
    CHECK(valueOf(info, "Class", "Class") == "Wizard, level 5");
    CHECK(valueOf(info, "Class", "Subclass") == "School of Evocation");

    // the rows that can be read in full say which record they are
    const OrderedJson origin = rowsOf(info, "Origin");
    CHECK(origin[0]["kind"] == "species");
    CHECK(origin[0]["id"] == "human");
    CHECK(rowsOf(info, "Class")[0]["kind"] == "class");
    CHECK(rowsOf(info, "Class")[0]["id"] == "wizard");
}

TEST_CASE("the info page lists the choices made, and the ones still waiting", "[info]") {
    const OrderedJson info = characterInfo(load("TEST-Wizard-2014-L5.json"), packs());
    CHECK(valueOf(info, "Choices made", "Skills (Wizard)").find("Arcana") != std::string::npos);
    // the species' extra language has not been picked
    CHECK(anyValueContains(info, "Still to choose", "Not chosen yet"));
    CHECK_FALSE(valueOf(info, "Still to choose", "Choose one extra language").empty());
}

TEST_CASE("a pick a feature asked for shows the option's name, and a feat taken is listed", "[info]") {
    CharacterDocument doc = load("TEST-Wizard-2024-L5.json");
    const OrderedJson info = characterInfo(doc, packs());
    CHECK(anyValueContains(info, "Choices made", "Alert"));   // the Versatile species trait's feat, by its name from the choice's own list

    doc.entity()["features"].push_back(OrderedJson::parse(
        R"({"id":"feat_grappler","name":"Grappler","isActive":true,"source":{"kind":"feat","refId":"grappler"},"effects":[],"actions":[],"choices":[],"passive":true})"));
    doc.entity()["features"].push_back(OrderedJson::parse(
        R"({"id":"feat_grappler","name":"Grappler","isActive":true,"source":{"kind":"feat","refId":"grappler"},"effects":[],"actions":[],"choices":[],"passive":true})"));
    const OrderedJson withFeat = characterInfo(doc, packs());
    CHECK(rowsOf(withFeat, "Feats").size() == 1);   // once, however many copies of the feature there are
    CHECK(valueOf(withFeat, "Feats", "Feat") == "Grappler");
}

TEST_CASE("a subrace is named, and a second class is listed with its own subclass line", "[info]") {
    CharacterDocument doc = load("TEST-Wizard-2014-L5.json");
    doc.entity()["identity"]["raceId"] = "dwarf";
    doc.entity()["identity"]["subRaceId"] = "hill_dwarf";
    doc.entity()["identity"]["classes"].push_back(OrderedJson{{"classId", "fighter"}, {"level", 2}});
    const OrderedJson info = characterInfo(doc, packs());
    CHECK(valueOf(info, "Origin", "Species") == "Dwarf");
    CHECK(valueOf(info, "Origin", "Subrace") == "Hill Dwarf");
    const OrderedJson classes = rowsOf(info, "Class");
    int classRows = 0;
    for (const auto& r : classes) classRows += r["label"] == "Class" ? 1 : 0;
    CHECK(classRows == 2);
    CHECK(valueOf(info, "Class", "Subclass (Wizard)") == "School of Evocation");
    CHECK(anyValueContains(info, "Class", "Fighter, level 2"));
}

TEST_CASE("content the catalog does not know is named by its id made readable, and a character with nothing chosen gives an empty page", "[info]") {
    CharacterDocument doc = load("TEST-Wizard-2014-L5.json");
    doc.entity()["identity"]["raceId"] = "my_homebrew_race";
    doc.entity()["identity"]["backgroundId"] = "wandering_scholar";
    doc.entity()["identity"]["classes"][0]["classId"] = "my_class";
    doc.entity()["identity"]["classes"][0]["subclassId"] = "my_class.the_path";
    const OrderedJson info = characterInfo(doc, packs());
    CHECK(valueOf(info, "Origin", "Species") == "My Homebrew Race");
    CHECK(valueOf(info, "Origin", "Background") == "Wandering Scholar");
    CHECK(valueOf(info, "Class", "Class") == "My Class, level 5");
    CHECK(valueOf(info, "Class", "Subclass") == "The Path");

    CharacterDocument bare = load("TEST-Wizard-2014-L5.json");
    bare.entity()["identity"] = OrderedJson::object();
    bare.entity()["features"] = OrderedJson::array();
    bare.entity()["choices"] = OrderedJson::array();
    CHECK(characterInfo(bare, packs())["sections"].empty());
}
