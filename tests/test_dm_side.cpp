// A game's DM side declared as data (D7 Task 6; decision 6 of 2026-11-25, the shape agreed with the phone, the phone app's src/engine/dmSide.ts):
// what players see of each kind of thing, a stand-in's fields, what session prep holds, the fight's initiative. Checked whole, in the
// phone's words: a malformed one is refused with its reason, never half used.
#include "core/schema/DmSide.h"
#include "core/schema/RulesetDeclaration.h"
#include "core/app/AppRulesets.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {
// why a DM side is refused, as "<why> (<path>)"; empty when it is accepted
std::string problemOf(const OrderedJson& side) {
    const auto parsed = DmSide::fromJson(side);
    return parsed ? std::string() : parsed.error().message + " (" + parsed.error().path + ")";
}
} // namespace

TEST_CASE("the d20 template is a whole DM side and reads back as it was written", "[dm-side]") {
    const DmSide side = DmSide::d20Template();
    CHECK(side.prepParts == std::vector<std::string>{"preparedFights", "quests", "sessionLog", "notes", "liveFight"});
    CHECK(side.initiativeDie == "d20");
    CHECK(side.initiativeField == "initBonus");
    CHECK(side.payloadFormat == 1);
    REQUIRE(side.standIn.size() == 5);
    CHECK(side.standIn[2].id == "hp");
    const auto again = DmSide::fromJson(side.toJson());
    REQUIRE(again);
    CHECK(again->toJson() == side.toJson());
    // the phone's template, member for member
    CHECK(side.toJson() == OrderedJson::parse(R"({
        "hidden": {"combatant": [{"field": "hp", "level": "band", "band": 0.5}, {"field": "ac", "level": "hidden"}, {"field": "initBonus", "level": "hidden"}]},
        "standIn": [{"id": "name", "label": "Name", "kind": "text", "constraints": {"default": ""}},
                    {"id": "level", "label": "Level", "kind": "number", "constraints": {"default": 1}},
                    {"id": "hp", "label": "Hit points", "kind": "number", "constraints": {"default": 10}},
                    {"id": "ac", "label": "Armor class", "kind": "number", "constraints": {"default": 10}},
                    {"id": "initBonus", "label": "Initiative bonus", "kind": "number", "constraints": {"default": 0}}],
        "prepParts": ["preparedFights", "quests", "sessionLog", "notes", "liveFight"],
        "initiativeDie": "d20", "initiativeField": "initBonus", "payloadFormat": 1})"));
}

TEST_CASE("a malformed DM side is refused whole, in the phone's words", "[dm-side]") {
    CHECK(problemOf(OrderedJson::array()) == "the DM side must be an object (/dmSide)");
    CHECK(problemOf({{"hidden", OrderedJson::array()}}) == "hidden must be an object of lists (/dmSide/hidden)");
    CHECK(problemOf({{"hidden", {{"monster", OrderedJson::array()}}}}) ==
          "the kind \"monster\" is not combatant, reward, roll or category:<type> (/dmSide/hidden/monster)");
    CHECK(problemOf({{"hidden", {{"combatant", 3}}}}) == "hidden must be an object of lists (/dmSide/hidden/combatant)");
    CHECK(problemOf({{"hidden", {{"combatant", {{{"level", "hidden"}}}}}}}) == "each entry needs a field (/dmSide/hidden/combatant/0)");
    CHECK(problemOf({{"hidden", {{"combatant", {{{"field", "hp"}, {"level", "hidden"}}, {{"field", "hp"}, {"level", "shown"}}}}}}}) ==
          "the field \"hp\" is listed twice (/dmSide/hidden/combatant/1)");
    CHECK(problemOf({{"hidden", {{"combatant", {{{"field", "hp"}, {"level", "secret"}}}}}}}) ==
          "the level \"secret\" is not hidden, shown or band (/dmSide/hidden/combatant/0/level)");
    CHECK(problemOf({{"hidden", {{"combatant", {{{"field", "hp"}, {"level", "band"}, {"band", 1}}}}}}}) ==
          "a band must be a number above 0 and below 1 (/dmSide/hidden/combatant/0/band)");
    CHECK(problemOf({{"standIn", {{{"id", "hp"}, {"kind", "dice"}}}}}) == "a stand-in field is a number or text (/dmSide/standIn/0/kind)");
    CHECK(problemOf({{"standIn", {{{"id", "hp"}, {"kind", "number"}, {"constraints", {{"default", "ten"}}}}}}}) ==
          "the default of \"hp\" must be a number (/dmSide/standIn/0/constraints/default)");
    CHECK(problemOf({{"standIn", {{{"id", "hp"}, {"kind", "number"}}, {{"id", "hp"}, {"kind", "text"}}}}}) ==
          "the stand-in field \"hp\" is listed twice (/dmSide/standIn/1)");
    CHECK(problemOf({{"prepParts", {"quests", "maps"}}}) == "the prep part \"maps\" is not one the app knows (/dmSide/prepParts/1)");
    CHECK(problemOf({{"initiativeDie", "d1"}}) == "the initiative die must be d2 to d100 (/dmSide/initiativeDie)");
    CHECK(problemOf({{"standIn", {{{"id", "name"}, {"kind", "text"}}, {{"id", "hp"}, {"kind", "number"}}}}, {"initiativeField", "name"}}) ==
          "the initiative field \"name\" is not a number field of the stand-in (/dmSide/initiativeField)");
    CHECK(problemOf({{"standIn", {{{"id", "name"}, {"kind", "text"}}}}, {"initiativeField", "name"}}).empty());   // no number field to name: as the phone
    CHECK(problemOf({{"payloadFormat", 2}}) == "payload format 2 is not one this app reads (/dmSide/payloadFormat)");
    // what is well formed
    CHECK(problemOf({{"hidden", {{"category:secret", {{{"field", "weakness"}, {"level", "hidden"}}}}}}, {"prepParts", {"category:secret"}}}).empty());
    CHECK(problemOf(OrderedJson::object()).empty());   // every part optional
}

TEST_CASE("a part left out takes its default", "[dm-side]") {
    const auto side = DmSide::fromJson({{"prepParts", {"quests"}}});
    REQUIRE(side);
    CHECK(side->hidden.empty());
    CHECK(side->standIn.empty());
    CHECK(side->initiativeDie == "d20");
    CHECK(side->initiativeField == "initBonus");
    CHECK(side->payloadFormat == 1);
}

TEST_CASE("a player sees a thing with its hidden fields taken out and its banded ones as a word", "[dm-side]") {
    const DmSide side = DmSide::d20Template();
    const OrderedJson ogre = {{"name", "Ogre"}, {"hp", 15}, {"maxHp", 30}, {"ac", 11}, {"initBonus", -1}, {"note", "angry"}};
    const OrderedJson seen = playersView(ogre, "combatant", side);
    CHECK(seen == OrderedJson{{"name", "Ogre"}, {"hp", "bloodied"}, {"note", "angry"}});   // half of 30 is bloodied; ac, initBonus and maxHp gone
    CHECK(playersView({{"hp", 16}, {"maxHp", 30}}, "combatant", side)["hp"] == "healthy");
    CHECK(playersView({{"hp", 0}, {"maxHp", 30}}, "combatant", side)["hp"] == "down");
    CHECK_FALSE(playersView({{"hp", 7}}, "combatant", side).contains("hp"));   // no maximum to compare with: left out, not guessed
    CHECK(playersView(ogre, "reward", side) == ogre);   // a kind the side does not declare is shown as it is
}

TEST_CASE("a ruleset declaration carries its DM side, and a malformed one refuses the declaration", "[dm-side]") {
    OrderedJson decl = {{"id", "mygame"}, {"label", "My game"}, {"gameId", "mygame"}, {"dmSide", DmSide::d20Template().toJson()}};
    const auto parsed = RulesetDeclaration::fromJson(decl);
    REQUIRE(parsed);
    REQUIRE(parsed->dmSide);
    CHECK(parsed->dmSide->toJson() == DmSide::d20Template().toJson());
    CHECK(parsed->toJson()["dmSide"] == DmSide::d20Template().toJson());
    decl["dmSide"]["initiativeDie"] = "d1000";
    const auto refused = RulesetDeclaration::fromJson(decl);
    REQUIRE_FALSE(refused);
    CHECK(refused.error().message == "the initiative die must be d2 to d100");
    CHECK(refused.error().path == "/dmSide/initiativeDie");
    decl.erase("dmSide");
    const auto none = RulesetDeclaration::fromJson(decl);
    REQUIRE(none);
    CHECK_FALSE(none->dmSide);   // a ruleset with no DM side has none
    CHECK_FALSE(none->toJson().contains("dmSide"));
}

TEST_CASE("D&D 5e's editions declare a DM side, the d20 template, so their campaigns can hand over session prep", "[dm-side]") {
    const RulesetCatalog catalog = buildAppRulesetCatalog({});
    for (const char* id : {"dnd5e-2014", "dnd5e-2024"}) {
        INFO(id);
        const RulesetDeclaration* ruleset = catalog.find(id);
        REQUIRE(ruleset);
        REQUIRE(ruleset->dmSide);
        CHECK(ruleset->dmSide->toJson() == DmSide::d20Template().toJson());   // the JSON the phone ships too
    }
}
