#include "tests/TestSupport.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"
#include "core/ruleset/dnd5e/rules/SpellSlots.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>

using namespace grimoire;

namespace {

std::vector<std::string> characterFiles() {
    std::vector<std::string> files;
    for (const auto& entry : std::filesystem::directory_iterator(testsupport::fixturePath("characters"))) {
        if (entry.path().extension() == ".json") files.push_back(entry.path().filename().string());
    }
    std::sort(files.begin(), files.end());
    return files;
}

CharacterDocument load(const std::string& file) {
    auto result = CharacterDocument::parse(testsupport::readFixture("characters/" + file));
    REQUIRE(result.ok());
    return *result.document;
}

} // namespace

TEST_CASE("every character file the phone app exported opens", "[character][req-DATA-001]") {
    const auto files = characterFiles();
    REQUIRE(files.size() >= 5);
    for (const auto& file : files) {
        INFO(file);
        const CharacterDocument doc = load(file);
        CHECK_FALSE(doc.id().empty());
        CHECK_FALSE(doc.name().empty());
        CHECK(doc.level() >= 1);
    }
}

TEST_CASE("import, save without changes, and nothing is lost", "[character][roundtrip][req-DATA-002]") {
    for (const auto& file : characterFiles()) {
        INFO(file);
        const std::string original = testsupport::readFixture("characters/" + file);
        const CharacterDocument doc = load(file);
        const std::string saved = doc.serialize();
        // same document, member order and all
        CHECK(nlohmann::json::parse(saved) == nlohmann::json::parse(original));
        // and saving the saved text again changes nothing
        auto again = CharacterDocument::parse(saved);
        REQUIRE(again.ok());
        CHECK(again.document->serialize() == saved);
    }
}

TEST_CASE("fields the native app does not know are carried through a change", "[character][roundtrip][req-DATA-007]") {
    CharacterDocument doc = load("TEST-Wizard-5.json");
    // a field a future phone-app version adds, at the top and nested deep inside the entity
    doc.envelope()["futureTopLevel"] = nlohmann::ordered_json{{"a", 1}, {"b", {1, 2, 3}}};
    doc.entity()["resources"]["hp"]["futureNested"] = "keep me";
    const auto before = nlohmann::json::parse(doc.serialize());

    REQUIRE(spendSpellSlot(doc, SlotOption{SlotOption::Kind::Normal, "1"}));

    const auto after = nlohmann::json::parse(doc.serialize());
    CHECK(after["futureTopLevel"] == before["futureTopLevel"]);
    CHECK(after["entity"]["resources"]["hp"]["futureNested"] == "keep me");
    // exactly one thing differs: the slot's `used`
    const auto diff = nlohmann::json::diff(before, after);
    REQUIRE(diff.size() == 1);
    CHECK(diff[0]["path"] == "/entity/spellcasting/slots/1/used");
    CHECK(diff[0]["value"] == 1);
}

TEST_CASE("files this app cannot read safely are refused with a plain message", "[character][req-DATA-003]") {
    CHECK_FALSE(CharacterDocument::parse("{not json").ok());
    CHECK_FALSE(CharacterDocument::parse("[1,2]").ok());
    CHECK_FALSE(CharacterDocument::parse(R"({"format":"something-else","version":1})").ok());
    const auto newer = CharacterDocument::parse(R"({"format":"grimoire-character","version":2,"entity":{"id":"x"}})");
    CHECK_FALSE(newer.ok());
    CHECK(newer.error.find("version 2") != std::string::npos);
    CHECK_FALSE(CharacterDocument::parse(R"({"format":"grimoire-character","version":1})").ok());
}

TEST_CASE("a character from outside gets the members every character has, and keeps its own", "[character][robustness]") {
    // a file made by hand or by another tool: the sheet and the rules read these members without checking for them
    OrderedJson entity = {{"id", "bare"}, {"identity", {{"name", "Bare"}}}, {"resources", {{"hp", {{"current", 7}}}}}, {"homebrewNote", "kept"}};
    completeCharacterShape(entity);
    CHECK(entity["id"] == "bare");
    CHECK(entity["identity"]["name"] == "Bare");   // what it had stays
    CHECK(entity["identity"]["level"] == 1);       // what it lacked comes from the empty character
    CHECK(entity["resources"]["hp"]["current"] == 7);
    CHECK(entity["resources"]["hp"]["maximum"] == 0);
    CHECK(entity["resources"]["deathSaves"]["failures"] == 0);
    CHECK(entity["homebrewNote"] == "kept");   // a member this app does not know is left alone
    for (const auto& [key, value] : scratchCharacter()["entity"].items()) CHECK(entity.contains(key));

    OrderedJson whole = scratchCharacter()["entity"];
    whole["id"] = "whole";
    const OrderedJson before = whole;
    completeCharacterShape(whole);
    CHECK(whole == before);   // a character Grimoire made is not changed
}

TEST_CASE("spending a slot is capped by its total", "[character][spells]") {
    CharacterDocument doc = load("TEST-Wizard-5.json");
    const SlotOption tier3{SlotOption::Kind::Normal, "3"};   // two third-level slots
    CHECK(spendSpellSlot(doc, tier3));
    CHECK(spendSpellSlot(doc, tier3));
    CHECK_FALSE(spendSpellSlot(doc, tier3));   // already fully spent: unchanged
    CHECK(doc.entity()["spellcasting"]["slots"]["3"]["used"] == 2);
    CHECK_FALSE(spendSpellSlot(doc, SlotOption{SlotOption::Kind::Normal, "4"}));   // none of that tier
    CHECK(restoreSpellSlot(doc, tier3));
    CHECK(doc.entity()["spellcasting"]["slots"]["3"]["used"] == 1);
    CHECK_FALSE(spendSpellSlot(doc, SlotOption{SlotOption::Kind::Pact, "1"}));   // no pact pool
}
