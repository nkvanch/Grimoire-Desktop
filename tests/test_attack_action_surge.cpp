// A 7th-level Fighter uses a weapon card on its own: with Extra Attack that is one attack of the Attack action, so the second use is the second
// attack, not a blocked second Action. Action Surge gives one more action. (As the phone app since f6c5c0f, attackActionAndSurge.test.ts; found
// 2026-11-15: the desktop spent a whole Action on one attack, and Action Surge only spent its use.)
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace grimoire;

namespace {

using testsupport::srd51Items;

// a 7th-level fighter holding a longsword, with a turn under way
CharacterDocument fighter() {
    CharacterSpec s;
    s.id = "f7";
    s.name = "F";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 11}, {"con", 13}, {"int", 9}, {"wis", 9}, {"cha", 7}};
    s.level = 7;
    CreationResult r = createCharacter(s, testsupport::ids(), srd51Items(), LevelRules{});
    REQUIRE(r.character.has_value());
    CharacterDocument doc = std::move(*r.character);
    REQUIRE(addItem(doc, testsupport::ids(), "longsword", &srd51Items()).changed);
    std::string inst;
    for (const auto& it : doc.entity()["inventory"]["carried"])
        if (it.value("itemId", std::string()) == "longsword") inst = it.value("id", std::string());
    REQUIRE(equipItem(doc, testsupport::ids(), "longsword", inst, &srd51Items()).changed);
    doc.entity()["turnState"] = OrderedJson{{"actionUsed", false}, {"bonusActionUsed", false}, {"reactionUsed", false}};
    return doc;
}

OrderedJson cardOf(const CharacterDocument& doc, const std::string& part) {
    const CardSet set = generateActionCards(doc, &srd51Items());   // held: a loop over a member of the temporary would read freed memory
    for (const auto& c : set.cards)
        if (c.value("featureId", std::string()).find(part) != std::string::npos) return c;
    FAIL("no card " << part);
    return {};
}

bool use(CharacterDocument& doc, const std::string& part) {
    const OrderedJson c = cardOf(doc, part);
    CardUse u;
    u.featureId = c.value("featureId", std::string());
    if (c.contains("sourceId") && c["sourceId"].is_string()) u.sourceId = c["sourceId"].get<std::string>();
    return useActionCard(doc, u, &srd51Items()).used;
}

const std::string kSword = "longsword_attack";
bool swordReady(const CharacterDocument& doc) { return cardOf(doc, kSword).value("available", false); }
int extraActions(const CharacterDocument& doc) { return doc.entity()["turnState"].value("extraActions", 0); }

} // namespace

TEST_CASE("a 7th-level Fighter has two attacks in the Attack action and Action Surge", "[cards][extra-attack]") {
    const CharacterDocument f = fighter();
    CHECK(f.entity()["derived"].value("attackActionAttacks", 0) == 2);
    CHECK(swordReady(f));
    CHECK(cardOf(f, "action_surge").value("available", false));
}

TEST_CASE("using the weapon twice is the two attacks of one Attack action; a third is refused", "[cards][extra-attack]") {
    CharacterDocument f = fighter();
    REQUIRE(use(f, kSword));
    CHECK(f.entity()["turnState"].value("actionUsed", false));
    CHECK(swordReady(f));   // the second attack is still there, not an Overrule
    REQUIRE(use(f, kSword));
    CHECK_FALSE(swordReady(f));   // the Attack action is over
    CHECK_FALSE(use(f, kSword));
}

TEST_CASE("Action Surge gives one more action: another two attacks, then no more", "[cards][extra-attack][action-surge]") {
    CharacterDocument f = fighter();
    REQUIRE(use(f, kSword));
    REQUIRE(use(f, kSword));
    REQUIRE(use(f, "action_surge"));
    CHECK(extraActions(f) == 1);
    CHECK(swordReady(f));
    REQUIRE(use(f, kSword));
    REQUIRE(use(f, kSword));
    CHECK(extraActions(f) == 0);
    CHECK_FALSE(swordReady(f));
    CHECK_FALSE(use(f, kSword));
}

TEST_CASE("Action Surge before acting still leaves room for two Attack actions, and a new turn clears it", "[cards][extra-attack][action-surge]") {
    CharacterDocument f = fighter();
    REQUIRE(use(f, "action_surge"));
    for (int i = 0; i < 4; ++i) {
        INFO("attack " << i + 1);
        REQUIRE(use(f, kSword));
    }
    CHECK_FALSE(swordReady(f));
    resetTurnEconomy(f.entity());
    CHECK(extraActions(f) == 0);
    CHECK(swordReady(f));
}
