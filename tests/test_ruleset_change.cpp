// Changing a character's ruleset (phone features, Task 6; the phone's engine/rulesetChange.ts).
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/RulesetChange.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

const std::vector<KnownRuleset>& known() {
    static const std::vector<KnownRuleset> list = {{"dnd5e-2014", "D&D 5e (2014)", "dnd", "Dungeons & Dragons"},
                                                   {"dnd5e-2024", "D&D 5e (2024)", "dnd", "Dungeons & Dragons"},
                                                   {"dnd4e", "D&D 4th Edition", "dnd", "Dungeons & Dragons", false},
                                                   {"pf2e", "Pathfinder 2e", "pathfinder", "Pathfinder", false}};
    return list;
}

// one pack for each edition: the 2014 one has a spell the 2024 one lacks, and both have the same race
const ItemCatalog& catalog() {
    static const ItemCatalog c = [] {
        ItemCatalog out;
        out.addPack(OrderedJson::parse(R"({"manifest":{"id":"old","version":"1.0.0","name":"Old","ruleset":"dnd5e-2014"},
            "homebrew":{"races":[{"id":"elf_t","name":"Elf T"}],"classes":[{"id":"wiz_t","name":"Wizard T","hitDie":6},{"id":"old_class","name":"Old Class","hitDie":8}],"subclasses":[{"id":"old_sub","name":"Old Sub","classId":"old_class","entries":[]}],"backgrounds":[{"id":"bg_t","name":"Bg T"}],
                        "spells":[{"id":"only_old","name":"Only Old","level":1},{"id":"both","name":"Both","level":1}],"feats":[{"id":"old_feat","name":"Old Feat"}]}})"));
        out.addPack(OrderedJson::parse(R"({"manifest":{"id":"new","version":"1.0.0","name":"New","ruleset":"dnd5e-2024"},
            "homebrew":{"races":[{"id":"elf_t","name":"Elf T","rulesetId":"dnd5e-2024"}],"classes":[{"id":"wiz_t","name":"Wizard T","hitDie":6,"rulesetId":"dnd5e-2024"}],
                        "backgrounds":[{"id":"bg_t","name":"Bg T","rulesetId":"dnd5e-2024"}],"spells":[{"id":"both","name":"Both","level":1,"rulesetId":"dnd5e-2024"}]}})"));
        return out;
    }();
    return c;
}

CharacterDocument character() {
    auto parsed = CharacterDocument::parse(
        R"({"format":"grimoire-character","version":1,"entity":{"kind":"character","id":"c1","rulesetId":"dnd5e-2014","identity":{"name":"Mira","raceId":"elf_t","classId":"old_class","subclassId":"old_sub","level":1,"backgroundId":"bg_t"},
        "spellcasting":{"cantrips":[],"known":["only_old","both","ghost"],"prepared":[]},"inventory":{"equipped":[],"carried":[]},"features":[],
        "choices":[{"id":"c_feat","resolved":true,"definition":{"kind":"feat","prompt":"Pick a feat"},"selections":["old_feat"]},{"id":"c_open","resolved":false,"definition":{"kind":"skill","prompt":"Pick a skill"},"selections":[]}],
        "skills":{"skills":{}},"conditionMonitor":{"active":[]}}})");
    INFO(parsed.error);
    REQUIRE(parsed.ok());
    return *parsed.document;
}

std::string categoryOf(const RulesetChangePreview& p, const char* type, const char* id) {
    for (const auto& i : p.content)
        if (i.type == type && i.id == id) return i.category;
    return "(not listed)";
}

} // namespace

TEST_CASE("the picker offers the rulesets of the character's own game, the current one first", "[ruleset-change]") {
    const auto offered = sameGameRulesets(known(), "dnd5e-2024");
    REQUIRE(offered.size() == 2);   // 4th Edition is a game record can be tagged with, not one this app runs
    CHECK(offered[0].id == "dnd5e-2024");
    CHECK(offered[1].id == "dnd5e-2014");
    for (const auto& r : offered) CHECK(r.gameId == "dnd");
    CHECK(sameGameRulesets(known(), "").size() == 2);   // no ruleset is read as 2014: never offered Pathfinder
}

TEST_CASE("the same ruleset is nothing to do, and another game is blocked and never applied", "[ruleset-change]") {
    CharacterDocument doc = character();
    const std::string before = doc.serialize();
    const auto same = simulateRulesetChange(doc, "dnd5e-2014", known(), catalog());
    CHECK(same.sameRuleset);
    CHECK_FALSE(canApplyRulesetChange(same));
    const auto other = simulateRulesetChange(doc, "pf2e", known(), catalog());
    CHECK(other.blocked);
    CHECK(other.blockedReason.find("different games") != std::string::npos);
    CHECK_FALSE(canApplyRulesetChange(other));
    const auto unknown = simulateRulesetChange(doc, "made_up", known(), catalog());
    CHECK(unknown.blocked);
    std::string why;
    CHECK_FALSE(applyRulesetChange(doc, "pf2e", known(), catalog(), &why));
    CHECK_FALSE(why.empty());
    CHECK(doc.serialize() == before);
}

TEST_CASE("what no longer fits is listed as incompatible or unresolved, and what fits is compatible", "[ruleset-change]") {
    const auto p = simulateRulesetChange(character(), "dnd5e-2024", known(), catalog());
    REQUIRE_FALSE(p.blocked);
    CHECK(categoryOf(p, "race", "elf_t") == "compatible");
    CHECK(categoryOf(p, "spell", "both") == "compatible");
    CHECK(categoryOf(p, "spell", "only_old") == "incompatible");   // it is a real spell, of the other edition
    CHECK(categoryOf(p, "spell", "ghost") == "unresolved");        // in no installed pack
    CHECK(categoryOf(p, "feat", "old_feat") == "incompatible");
    CHECK(p.content.front().category == "unresolved");              // the worst first
}

TEST_CASE("the issues name feats that do not fit, and an answered choice with one is invalidated; open choices are only reported", "[ruleset-change]") {
    const auto p = simulateRulesetChange(character(), "dnd5e-2024", known(), catalog());
    bool featIssue = false;
    for (const auto& i : p.issues) featIssue = featIssue || i.code == "missing_feat";
    CHECK(featIssue);
    REQUIRE(p.invalidatedChoices.size() == 1);
    CHECK(p.invalidatedChoices[0].id == "c_feat");
    REQUIRE(p.pendingChoices.size() == 1);
    CHECK(p.pendingChoices[0].id == "c_open");
}

TEST_CASE("applying changes only the ruleset: nothing is removed or swapped", "[ruleset-change]") {
    CharacterDocument doc = character();
    CharacterDocument expected = character();
    expected.entity()["rulesetId"] = "dnd5e-2024";
    std::string why;
    REQUIRE(applyRulesetChange(doc, "dnd5e-2024", known(), catalog(), &why));
    CHECK(doc.serialize() == expected.serialize());
    // and back again
    REQUIRE(applyRulesetChange(doc, "dnd5e-2014", known(), catalog()));
    CHECK(doc.serialize() == character().serialize());
}

TEST_CASE("a character with no ruleset can move to a known one", "[ruleset-change]") {
    CharacterDocument doc = character();
    doc.entity().erase("rulesetId");
    CHECK(canApplyRulesetChange(simulateRulesetChange(doc, "dnd5e-2024", known(), catalog())));
}

TEST_CASE("a class and a subclass belong to the pack they come from, though the 2014 pack tags neither", "[ruleset-change]") {
    const auto p = simulateRulesetChange(character(), "dnd5e-2024", known(), catalog());
    CHECK(categoryOf(p, "class", "old_class") == "incompatible");
    CHECK(categoryOf(p, "subclass", "old_sub") == "incompatible");
    const auto back = simulateRulesetChange(character(), "dnd5e-2014", known(), catalog());
    CHECK(back.sameRuleset);
}

TEST_CASE("a ruleset the app cannot run is not a target, and a character with no ruleset is not offered another game", "[ruleset-change]") {
    CharacterDocument doc = character();
    const auto p = simulateRulesetChange(doc, "dnd4e", known(), catalog());
    CHECK(p.blocked);
    CHECK_FALSE(canApplyRulesetChange(p));
    doc.entity().erase("rulesetId");
    CHECK(simulateRulesetChange(doc, "pf2e", known(), catalog()).blocked);
}

TEST_CASE("switching clears the custom rule profile, which belongs to the ruleset it was picked under", "[ruleset-change]") {
    CharacterDocument doc = character();
    doc.entity()["customRuleProfileId"] = "my_table";
    REQUIRE(applyRulesetChange(doc, "dnd5e-2024", known(), catalog()));
    CHECK_FALSE(doc.entity().contains("customRuleProfileId"));
}
