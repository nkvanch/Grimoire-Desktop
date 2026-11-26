// Fighting styles that change a number on the sheet do change it (found 2026-11-15: Defense waited for an answer to "Are you wearing armor?" that the
// desktop never asks, so it never added its +1).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace grimoire;

namespace {

using testsupport::srd51Items;

// a 1st-level SRD 5.1 fighter (DEX 14) with this fighting style (the option id in the pack's pool, e.g. "fs_defense")
CharacterDocument fighterWith(const std::string& style) {
    CharacterSpec s;
    s.id = "fighter-" + style;
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};   // DEX 14 with the human's +1
    s.level = 1;
    const CreationResult r = createCharacter(s, testsupport::ids(), srd51Items(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    CharacterDocument doc = *r.character;
    std::string choiceId;
    for (const auto& row : describePendingChoices(doc, srd51Items()))
        if (row.value("id", std::string()).find("fighting_style") != std::string::npos) choiceId = row["id"].get<std::string>();
    REQUIRE_FALSE(choiceId.empty());
    REQUIRE(applyPoolChoice(doc, choiceId, {style}, srd51Items()).done);
    return doc;
}

int acOf(const CharacterDocument& doc) { return recomputeDerived(doc, &srd51Items()).derived["ac"].get<int>(); }

void wear(CharacterDocument& doc, const std::string& itemId) {
    REQUIRE(addItem(doc, testsupport::ids(), itemId, &srd51Items()).changed);
    std::string instance;
    for (const auto& it : doc.entity()["inventory"]["carried"])
        if (it.value("itemId", std::string()) == itemId) instance = it.value("id", std::string());
    REQUIRE_FALSE(instance.empty());
    REQUIRE(equipItem(doc, testsupport::ids(), itemId, instance, &srd51Items()).changed);
}

} // namespace

TEST_CASE("Defense adds 1 to AC while armor is worn, and nothing without it", "[fighting-style][defense]") {
    CharacterDocument doc = fighterWith("fs_defense");
    CHECK(acOf(doc) == 12);   // 10 + DEX 2, no armor: no bonus
    wear(doc, "chain_mail");
    CHECK(acOf(doc) == 17);   // chain mail 16, +1
}

// found with the test above: a pick that is not one of the choice's options was recorded as made, and nothing was given
TEST_CASE("a pick that is not one of the choice's options is refused, and the choice still waits", "[fighting-style][choices]") {
    CharacterSpec s;
    s.id = "fighter-unknown";
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 8}};
    s.level = 1;
    CharacterDocument doc = *createCharacter(s, testsupport::ids(), srd51Items(), LevelRules{}).character;
    const ChoiceResult r = applyPoolChoice(doc, "fighter:fighter_fighting_style_1", {"fighting_style_srd51_defense"}, srd51Items());
    CHECK_FALSE(r.done);
    bool waiting = false;
    for (const auto& row : describePendingChoices(doc, srd51Items())) waiting = waiting || row.value("id", std::string()) == "fighter:fighter_fighting_style_1";
    CHECK(waiting);
}

namespace {

// the attack the sheet shows for this weapon
OrderedJson attackWith(const CharacterDocument& doc, const std::string& itemId) {
    const NativeDerived d = recomputeDerived(doc, &srd51Items());   // held: a loop over a member of the temporary would read freed memory
    for (const auto& a : d.derived["attackBonuses"])
        if (a.value("id", std::string()) == itemId) return a;
    FAIL("no attack for " << itemId);
    return {};
}

// a fighter with no style, or with this one, holding these weapons
CharacterDocument wielding(const std::string& style, std::initializer_list<const char*> weapons) {
    CharacterDocument doc = style.empty() ? fighterWith("fs_protection") : fighterWith(style);   // Protection: a style that changes no attack
    for (const char* w : weapons) wear(doc, w);
    return doc;
}

int bonus(const OrderedJson& a) { return a["bonus"].get<int>(); }
int damage(const OrderedJson& a) { return a["damageBonus"].get<int>(); }

} // namespace

// found 2026-11-15 (as on the phone, 9b06540): Archery and Dueling were text only
TEST_CASE("Archery adds 2 to hit with a ranged weapon, and nothing with a melee one", "[fighting-style][archery]") {
    CHECK(bonus(attackWith(wielding("fs_archery", {"longbow"}), "longbow")) == bonus(attackWith(wielding("", {"longbow"}), "longbow")) + 2);
    CHECK(damage(attackWith(wielding("fs_archery", {"longbow"}), "longbow")) == damage(attackWith(wielding("", {"longbow"}), "longbow")));
    CHECK(bonus(attackWith(wielding("fs_archery", {"longsword"}), "longsword")) == bonus(attackWith(wielding("", {"longsword"}), "longsword")));
}

TEST_CASE("Dueling adds 2 damage to a lone one-handed melee weapon, not to a two-handed one or with a second weapon", "[fighting-style][dueling]") {
    CHECK(damage(attackWith(wielding("fs_dueling", {"longsword"}), "longsword")) == damage(attackWith(wielding("", {"longsword"}), "longsword")) + 2);
    CHECK(bonus(attackWith(wielding("fs_dueling", {"longsword"}), "longsword")) == bonus(attackWith(wielding("", {"longsword"}), "longsword")));
    CHECK(damage(attackWith(wielding("fs_dueling", {"greatsword"}), "greatsword")) == damage(attackWith(wielding("", {"greatsword"}), "greatsword")));
    CHECK(damage(attackWith(wielding("fs_dueling", {"longsword", "dagger"}), "longsword")) ==
          damage(attackWith(wielding("", {"longsword", "dagger"}), "longsword")));
}
