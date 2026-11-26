// CRE-01: new characters began from a placeholder of ten hit points, to which the levels were added, so every character made so has ten too many. New ones no
// longer do (character_creation revision 3); a character that was made so is told of it, once, and the ten can be taken off or kept.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/HitPointPlaceholder.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

// a character made the way it was before: from the placeholder of ten (the phone app's own way), or the corrected way
CharacterDocument made(const std::string& classId, int level, int startingHitPoints, const std::string& hpMode = "fixed") {
    CharacterSpec s;
    s.id = "hp-" + classId;
    s.name = "Hit points";
    s.rulesetId = "dnd5e-2014";
    s.classId = classId;
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    s.level = level;
    LevelRules rules;
    rules.startingHitPoints = startingHitPoints;
    rules.hpMode = hpMode;
    CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), rules);
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

LevelRules table(const std::string& hpMode = "fixed") {
    LevelRules rules;
    rules.hpMode = hpMode;
    return rules;
}

int maxHp(const CharacterDocument& doc) { return doc.entity()["resources"]["hp"]["maximum"].get<int>(); }
int currentHp(const CharacterDocument& doc) { return doc.entity()["resources"]["hp"]["current"].get<int>(); }

} // namespace

TEST_CASE("a character made from the placeholder has ten hit points too many, and a new one does not", "[hitpoints][cre-01]") {
    for (const char* cls : {"fighter", "wizard", "barbarian", "cleric"}) {
        for (int level : {1, 5, 11, 20}) {
            if (std::string(cls) == "barbarian" && level == 20) continue;   // see below
            INFO(cls << " level " << level);
            CHECK(hitPointPlaceholderExcess(made(cls, level, 10), srdItems(), table()) == 10);   // as the phone app makes it
            CHECK(hitPointPlaceholderExcess(made(cls, level, 0), srdItems(), table()) == 0);     // as it is made now
        }
    }
}

TEST_CASE("a Constitution raised by a feature is counted in the maximum, so the ten too many is found at the capstone too", "[hitpoints][cre-01]") {
    // until 2026-11-15 the barbarian's twentieth level raised Constitution without moving the maximum, so the exact finding missed it; max hit points now
    // follow Constitution from any source, and the figure is exact again
    CHECK(hitPointPlaceholderExcess(made("barbarian", 20, 10), srdItems(), table()) == 10);
    CHECK(hitPointPlaceholderExcess(made("barbarian", 19, 10), srdItems(), table()) == 10);
}

TEST_CASE("the excess is found under the table's own way of taking hit points, and not guessed at when they were rolled", "[hitpoints][cre-01]") {
    // made on a table that gives the maximum: found under that table, and not under one that gives the average
    const CharacterDocument maxed = made("fighter", 5, 10, "max");
    CHECK(hitPointPlaceholderExcess(maxed, srdItems(), table("max")) == 10);
    CHECK(hitPointPlaceholderExcess(maxed, srdItems(), table("fixed")) == 0);
    // a table that rolls: what was rolled cannot be known, so nothing is claimed
    CHECK(hitPointPlaceholderExcess(made("fighter", 5, 10), srdItems(), table("rolled")) == 0);
    // even when the numbers happen to fit: a fighter whose four later levels gave 5 each (the least a die gives on a table that floors it at half), with the
    // placeholder, is what a rolled table's arithmetic would call ten too many; it cannot be known that nothing else was rolled, so it is not claimed
    CharacterDocument rolledLike = made("fighter", 5, 10);
    rolledLike.entity()["resources"]["hp"]["maximum"] = maxHp(rolledLike) - 4;
    LevelRules flooring = table("rolled");
    flooring.hpMinHalfDie = true;
    CHECK(hitPointPlaceholderExcess(rolledLike, srdItems(), flooring) == 0);
}

TEST_CASE("the excess is still found after the character has gained levels and raised its Constitution", "[hitpoints][cre-01]") {
    CharacterDocument doc = made("fighter", 3, 10);
    REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), table(), std::nullopt).done);
    REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), table(), std::nullopt).done);
    CHECK(hitPointPlaceholderExcess(doc, srdItems(), table()) == 10);
    // a +2 Constitution improvement at the fourth level raises the maximum by a point a level
    std::string asi;
    for (const auto& c : describePendingChoices(doc, srdItems()))
        if (c.value("kind", std::string()) == "asi") asi = c.value("id", std::string());
    REQUIRE_FALSE(asi.empty());
    REQUIRE(applyAsi(doc, asi, {{"con", 2}}, std::nullopt, srdItems()).done);
    CHECK(hitPointPlaceholderExcess(doc, srdItems(), table()) == 10);
}

TEST_CASE("a bonus to the maximum from an effect is not mistaken for the placeholder", "[hitpoints][cre-01]") {
    // the 2024 Draconic sorcerer gains a point a level from its subclass: that is not ten too many
    CharacterSpec s;
    s.id = "draconic";
    s.name = "Draconic";
    s.rulesetId = "dnd5e-2024";
    s.classId = "sorcerer_2024";
    s.raceId = "human_2024";
    s.backgroundId = "acolyte_2024";
    s.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    s.level = 5;
    s.subclassId = srdItems().subclassesOf("sorcerer_2024").front()->value("id", std::string());
    for (int start : {0, 10}) {
        LevelRules rules;
        rules.startingHitPoints = start;
        CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), rules);
        REQUIRE(r.character.has_value());
        INFO("starting from " << start);
        CHECK(hitPointPlaceholderExcess(*r.character, srdItems(), table()) == start);
    }
}

TEST_CASE("taking the placeholder off lowers the maximum by ten, keeps what is current within it, and is not offered again", "[hitpoints][cre-01]") {
    CharacterDocument doc = made("fighter", 5, 10);
    const int before = maxHp(doc);
    REQUIRE(currentHp(doc) == before);   // at full health

    const HitPointFix fixed = removeHitPointPlaceholder(doc, srdItems(), table());
    CHECK(fixed.done);
    CHECK(maxHp(doc) == before - 10);
    CHECK(currentHp(doc) == before - 10);   // still at full health
    CHECK(hitPointPlaceholderExcess(doc, srdItems(), table()) == 0);
    // nothing more to take off
    CHECK_FALSE(removeHitPointPlaceholder(doc, srdItems(), table()).done);

    // a character that is hurt keeps being hurt, and is never above its new maximum
    CharacterDocument hurt = made("fighter", 5, 10);
    hurt.entity()["resources"]["hp"]["current"] = 20;
    REQUIRE(removeHitPointPlaceholder(hurt, srdItems(), table()).done);
    CHECK(currentHp(hurt) == 20);
    CharacterDocument low = made("fighter", 1, 10);
    low.entity()["resources"]["hp"]["current"] = 3;
    REQUIRE(removeHitPointPlaceholder(low, srdItems(), table()).done);
    CHECK(currentHp(low) == 3);
    CharacterDocument nearlyFull = made("fighter", 1, 10);   // 22 -> 12; 15 current is above the new maximum
    nearlyFull.entity()["resources"]["hp"]["current"] = 15;
    REQUIRE(removeHitPointPlaceholder(nearlyFull, srdItems(), table()).done);
    CHECK(currentHp(nearlyFull) == maxHp(nearlyFull));
}

TEST_CASE("keeping the hit points as they are settles the question for good", "[hitpoints][cre-01]") {
    CharacterDocument doc = made("wizard", 3, 10);
    const int before = maxHp(doc);
    REQUIRE(hitPointPlaceholderExcess(doc, srdItems(), table()) == 10);
    const HitPointFix kept = keepHitPoints(doc);
    CHECK(kept.done);
    CHECK(maxHp(doc) == before);   // nothing changed
    CHECK(hitPointPlaceholderExcess(doc, srdItems(), table()) == 0);   // and it is not offered again
    // taking them off afterwards is refused: it was decided
    CHECK_FALSE(removeHitPointPlaceholder(doc, srdItems(), table()).done);
    CHECK(maxHp(doc) == before);
}

TEST_CASE("a character that is not a match for the placeholder is left alone", "[hitpoints][cre-01]") {
    CharacterDocument doc = made("fighter", 5, 0);
    doc.entity()["resources"]["hp"]["maximum"] = maxHp(doc) + 7;   // some other difference, edited by hand
    doc.entity()["resources"]["hp"]["current"] = maxHp(doc);
    CHECK(hitPointPlaceholderExcess(doc, srdItems(), table()) == 0);
    CHECK_FALSE(removeHitPointPlaceholder(doc, srdItems(), table()).done);
}
