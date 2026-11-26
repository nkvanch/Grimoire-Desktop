// Great Weapon Fighting (roll a 1 or 2 again once in 2014, count it as a 3 in 2024) and two-weapon fighting (an off-hand Bonus Action attack with
// two light weapons, adding the ability modifier to its damage only with the Two-Weapon Fighting style), from the weapon attack to the card.
// As the phone app since 7727e8c (fightingStyleDice.test.ts); found on the desktop 2026-11-18: both were text only. The desktop rolls no dice,
// so Great Weapon Fighting is a rule the attack and its card state for the person rolling.
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

OrderedJson weapon(const std::string& id, const std::vector<std::string>& properties, const std::string& dice) {
    return OrderedJson{
        {"id", id},
        {"name", id},
        {"weight", 1},
        {"cost", "1 gp"},
        {"properties", properties},
        {"features", OrderedJson::array({OrderedJson{
                         {"id", id + "_attack"},
                         {"name", id},
                         {"description", ""},
                         {"source", {{"kind", "item"}, {"refId", id}}},
                         {"level", nullptr},
                         {"effects", OrderedJson::array()},
                         {"actions", OrderedJson::array()},
                         {"choices", OrderedJson::array()},
                         {"passive", false},
                         {"abilityEffects", OrderedJson::array({OrderedJson{{"type", "damage"}, {"dice", dice}, {"damageType", "slashing"}}})}}})}};
}

const ItemCatalog& catalog() {
    static const ItemCatalog made = [] {
        ItemCatalog c = testsupport::srd51Items();
        c.setHomebrew("item", weapon("t_greatsword", {"heavy", "two-handed"}, "2d6"));
        c.setHomebrew("item", weapon("t_sword", {"versatile (1d10)"}, "1d8"));
        c.setHomebrew("item", weapon("t_dagger", {"finesse", "light", "thrown (range 20/60)"}, "1d4"));
        c.setHomebrew("item", weapon("t_shortsword", {"finesse", "light"}, "1d6"));
        c.setHomebrew(
            "item",
            OrderedJson{
                {"id", "t_shield"}, {"name", "t_shield"}, {"weight", 6}, {"cost", "10 gp"}, {"properties", {"shield"}}, {"features", OrderedJson::array()}});
        return c;
    }();
    return made;
}

// a 1st-level fighter, STR 17 (+3) and DEX 15 (+2), with these fighting styles (by feature name), wielding exactly these, a turn under way
CharacterDocument fighter(const std::vector<std::string>& styles, const std::vector<std::string>& wielding, const std::string& rulesetId = "dnd5e-2014") {
    CharacterSpec s;
    s.id = "style-dice";
    s.name = "F";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 16}, {"dex", 14}, {"con", 13}, {"int", 9}, {"wis", 9}, {"cha", 7}};
    s.level = 1;
    const CreationResult r = createCharacter(s, testsupport::ids(), catalog(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    CharacterDocument doc = *r.character;
    OrderedJson& entity = doc.entity();
    entity["rulesetId"] = rulesetId;
    for (const auto& name : styles)
        entity["features"].push_back(OrderedJson{{"id", "fs_" + name},
                                                 {"name", name},
                                                 {"description", ""},
                                                 {"source", {{"kind", "class"}, {"refId", "x"}}},
                                                 {"level", 1},
                                                 {"effects", OrderedJson::array()},
                                                 {"actions", OrderedJson::array()},
                                                 {"choices", OrderedJson::array()},
                                                 {"passive", true},
                                                 {"isActive", true}});
    OrderedJson worn = OrderedJson::array();
    for (const auto& id : wielding)
        worn.push_back(OrderedJson{{"id", "inst-" + id}, {"itemId", id}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});
    entity["inventory"]["carried"] = OrderedJson::array();
    entity["inventory"]["equipped"] = worn;
    entity["turnState"] = OrderedJson{{"actionUsed", false}, {"bonusActionUsed", false}, {"reactionUsed", false}};
    const auto derived = recomputeDerived(doc, &catalog());
    entity["derived"] = derived.derived;
    return doc;
}

OrderedJson attackOf(const CharacterDocument& doc, const std::string& id) {
    for (const auto& a : doc.entity()["derived"]["attackBonuses"])
        if (textMember(a, "id") == id) return a;
    FAIL("no attack " << id);
    return {};
}

std::vector<OrderedJson> cardsOf(const CharacterDocument& doc) {
    const CardSet set = generateActionCards(doc, &catalog());   // held: a loop over a member of the temporary would read freed memory
    return set.cards;
}

const std::string kGreatWeapon = "Fighting Style: Great Weapon Fighting";

} // namespace

TEST_CASE("Great Weapon Fighting marks a weapon held in two hands, and the edition picks the rule", "[fighting-style][great-weapon]") {
    CHECK(textMember(attackOf(fighter({kGreatWeapon}, {"t_greatsword"}), "t_greatsword"), "damageDieRule") == "reroll_1_2");
    CHECK(textMember(attackOf(fighter({kGreatWeapon}, {"t_greatsword"}, "dnd5e-2024"), "t_greatsword"), "damageDieRule") == "min_3");
    CHECK(textMember(attackOf(fighter({kGreatWeapon}, {"t_sword"}), "t_sword"), "damageDieRule") == "reroll_1_2");   // versatile, nothing else in hand
    CHECK_FALSE(attackOf(fighter({kGreatWeapon}, {"t_sword", "t_shield"}), "t_sword").contains("damageDieRule"));   // the shield takes the other hand
    CHECK_FALSE(attackOf(fighter({kGreatWeapon}, {"t_sword", "t_dagger"}), "t_sword").contains("damageDieRule"));   // so does a second weapon
    CHECK_FALSE(attackOf(fighter({}, {"t_greatsword"}), "t_greatsword").contains("damageDieRule"));
}

TEST_CASE("a Great Weapon Fighting weapon's card carries the rule and says it", "[fighting-style][great-weapon][cards]") {
    for (const auto& [ruleset, words] : std::vector<std::pair<std::string, std::string>>{{"dnd5e-2014", "rolled again once"}, {"dnd5e-2024", "counts as 3"}}) {
        INFO(ruleset);
        OrderedJson card;
        for (const auto& c : cardsOf(fighter({kGreatWeapon}, {"t_greatsword"}, ruleset)))
            if (textMember(c, "name") == "t_greatsword") card = c;
        REQUIRE(card.is_object());
        CHECK(textMember(card, "damageDieRule") == (ruleset == "dnd5e-2014" ? "reroll_1_2" : "min_3"));
        CHECK(textMember(card, "layer3").find("Great Weapon Fighting") != std::string::npos);
        CHECK(textMember(card, "layer3").find(words) != std::string::npos);
        CHECK(damageDieRuleNote(textMember(card, "damageDieRule")) == textMember(card, "layer3"));
    }
    for (const auto& c : cardsOf(fighter({}, {"t_greatsword"}))) CHECK_FALSE(c.contains("damageDieRule"));
    CHECK(damageDieRuleNote("").empty());
}

TEST_CASE("two light weapons give an off-hand attack, with the ability modifier only under Two-Weapon Fighting", "[fighting-style][two-weapon]") {
    const CharacterDocument plain = fighter({}, {"t_dagger", "t_shortsword"});
    CHECK(intMember(attackOf(plain, "t_dagger"), "damageBonus") == 3);   // finesse: the better of STR +3 and DEX +2
    REQUIRE(attackOf(plain, "t_dagger").contains("offHandDamageBonus"));
    CHECK(intMember(attackOf(plain, "t_dagger"), "offHandDamageBonus", -1) == 0);
    CHECK(intMember(attackOf(fighter({"Two-Weapon Fighting"}, {"t_dagger", "t_shortsword"}), "t_dagger"), "offHandDamageBonus", -1) == 3);
    CHECK_FALSE(attackOf(fighter({}, {"t_dagger"}), "t_dagger").contains("offHandDamageBonus"));   // one light weapon: no off-hand attack
    CHECK_FALSE(attackOf(fighter({}, {"t_dagger", "t_sword"}), "t_dagger").contains("offHandDamageBonus"));   // the other is not light
}

TEST_CASE("each of two light weapons has an off-hand card, a Bonus Action that is not part of the Attack action", "[fighting-style][two-weapon][cards]") {
    CharacterDocument doc = fighter({}, {"t_dagger", "t_shortsword"});
    std::vector<std::string> names;
    OrderedJson dagger;
    for (const auto& c : cardsOf(doc)) {
        const std::string name = textMember(c, "name");
        if (name.size() < 10 || name.compare(name.size() - 10, 10, "(off-hand)") != 0) continue;
        names.push_back(name);
        CHECK(textMember(c["activation"], "actionType") == "bonus_action");
        CHECK_FALSE(truthyMember(c, "isWeaponAttack"));
        CHECK(truthyMember(c, "available"));
        if (name == "t_dagger (off-hand)") dagger = c;
    }
    std::sort(names.begin(), names.end());
    CHECK(names == std::vector<std::string>{"t_dagger (off-hand)", "t_shortsword (off-hand)"});
    REQUIRE(dagger.is_object());
    CHECK(textMember(dagger, "layer2").find("1d4 Slashing") != std::string::npos);   // no modifier without the style
    CHECK(textMember(dagger, "layer2").find("1d4+") == std::string::npos);

    // using it spends the Bonus Action, so neither off-hand attack can be made again this turn; the Action is untouched
    CardUse use;
    use.featureId = textMember(dagger, "featureId");
    use.sourceId = textMember(dagger, "sourceId");
    const CardUseResult used = useActionCard(doc, use, &catalog());
    INFO(used.note);
    REQUIRE(used.used);
    CHECK(truthyMember(doc.entity()["turnState"], "bonusActionUsed"));
    CHECK_FALSE(truthyMember(doc.entity()["turnState"], "actionUsed"));
    for (const auto& c : cardsOf(doc)) {
        const std::string name = textMember(c, "name");
        if (name.find("(off-hand)") != std::string::npos) CHECK_FALSE(truthyMember(c, "available"));
    }

    // with the style, the modifier is on the card
    for (const auto& c : cardsOf(fighter({"Two-Weapon Fighting"}, {"t_dagger", "t_shortsword"})))
        if (textMember(c, "name") == "t_dagger (off-hand)") CHECK(textMember(c, "layer2").find("1d4+3 Slashing") != std::string::npos);
}
