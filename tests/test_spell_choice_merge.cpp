// A caster made at a higher level is owed one spell choice for each level of its class (the class table's "1 more spell known" at every level).
// Those that differ only in how many they ask for are one pick: "Choose 8 Sorcerer spells", not eight rows of "Choose 1 more".
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument made(const std::string& classId, int level) {
    CharacterSpec s;
    s.id = "merge-" + classId + "-" + std::to_string(level);
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = classId;
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 16}};
    s.level = level;
    const CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    return *r.character;
}

const OrderedJson* choiceById(const OrderedJson& entity, const std::string& id) {
    for (const auto& c : entity["choices"]) {
        if (c.value("id", std::string()) == id) return &c;
    }
    return nullptr;
}

// the first `n` spells the choice offers
std::vector<std::string> firstOptions(const CharacterDocument& doc, const std::string& choiceId, size_t n) {
    std::vector<std::string> out;
    for (const auto& o : spellChoiceOptions(doc, choiceId, std::string(), srdItems())) {
        if (out.size() == n) break;
        out.push_back(o.value("id", std::string()));
    }
    REQUIRE(out.size() == n);
    return out;
}

} // namespace

TEST_CASE("a sorcerer made at level 7 is asked for its cantrips once and its spells once", "[spells][merge]") {
    const CharacterDocument doc = made("sorcerer", 7);
    const auto groups = mergedSpellChoices(doc, srdItems());
    REQUIRE(groups.size() == 2);

    const SpellChoiceGroup& cantrips = groups[0].prompt.find("cantrip") != std::string::npos ? groups[0] : groups[1];
    const SpellChoiceGroup& spells = &cantrips == &groups[0] ? groups[1] : groups[0];
    CHECK(cantrips.count == 5);              // four at the first level, one more at the fourth
    CHECK(cantrips.ids.size() == 2);
    CHECK(cantrips.prompt == "Choose 5 Sorcerer cantrips.");
    CHECK(spells.count == 8);                // two at the first level, one more at each level after
    CHECK(spells.ids.size() == 7);
    CHECK(spells.prompt == "Choose 8 Sorcerer spells.");
    CHECK_FALSE(spells.resolved);
    // the member ids, joined, name the group, and come apart again into the same ids
    CHECK(choiceGroupMembers(choiceGroupId(spells.ids)) == spells.ids);
}

TEST_CASE("a level 1 caster and a fighter have nothing to merge", "[spells][merge]") {
    CHECK(mergedSpellChoices(made("sorcerer", 1), srdItems()).empty());
    CHECK(mergedSpellChoices(made("fighter", 7), srdItems()).empty());
    // a lone id is its own group id, and its own only member
    CHECK(choiceGroupId({"a"}) == "a");
    CHECK(choiceGroupMembers("a") == std::vector<std::string>{"a"});
}

TEST_CASE("one pick for a merged group learns every spell and settles every choice it stands for", "[spells][merge]") {
    CharacterDocument doc = made("sorcerer", 7);
    const auto groups = mergedSpellChoices(doc, srdItems());
    REQUIRE(groups.size() == 2);
    const SpellChoiceGroup spells = groups[0].prompt.find("cantrip") != std::string::npos ? groups[1] : groups[0];
    const std::vector<std::string> picks = firstOptions(doc, spells.ids.front(), 8);

    const ChoiceResult r = applySpellChoices(doc, spells.ids, picks, srdItems());
    INFO(r.note);
    REQUIRE(r.done);
    std::set<std::string> taken;
    for (const auto& id : spells.ids) {
        const OrderedJson* c = choiceById(doc.entity(), id);
        REQUIRE(c);
        CHECK(c->value("resolved", false));
        CHECK(static_cast<int>((*c)["selections"].size()) == (*c)["definition"].value("count", 0));
        for (const auto& s : (*c)["selections"]) taken.insert(s.get<std::string>());
    }
    CHECK(taken == std::set<std::string>(picks.begin(), picks.end()));
    std::set<std::string> known;
    for (const auto& s : doc.entity()["spellcasting"]["known"]) known.insert(s.get<std::string>());
    for (const auto& p : picks) CHECK(known.count(p) == 1);

    // made, the choices still show as one row
    const auto after = mergedSpellChoices(doc, srdItems());
    bool shown = false;
    for (const auto& g : after) shown = shown || (g.ids == spells.ids && g.resolved);
    CHECK(shown);
}

TEST_CASE("a merged pick of more spells than asked for, or with a spell twice, is refused and changes nothing", "[spells][merge]") {
    CharacterDocument doc = made("sorcerer", 7);
    const auto groups = mergedSpellChoices(doc, srdItems());
    REQUIRE(groups.size() == 2);
    const SpellChoiceGroup spells = groups[0].prompt.find("cantrip") != std::string::npos ? groups[1] : groups[0];
    const std::string before = doc.entity().dump();

    std::vector<std::string> picks = firstOptions(doc, spells.ids.front(), 9);
    CHECK_FALSE(applySpellChoices(doc, spells.ids, picks, srdItems()).done);
    picks.resize(7);
    picks.push_back(picks.front());
    CHECK_FALSE(applySpellChoices(doc, spells.ids, picks, srdItems()).done);
    CHECK(doc.entity().dump() == before);
}

// a short list (a homebrew class, a small spell list, or most of it already known) offers fewer spells than the group asks for: as each level's choice took a
// short pick on its own, the group takes one too, the earlier levels first, and every member is made
TEST_CASE("a merged pick shorter than the group is taken, the earlier levels first", "[spells][merge]") {
    CharacterDocument doc = made("sorcerer", 7);
    const auto groups = mergedSpellChoices(doc, srdItems());
    REQUIRE(groups.size() == 2);
    const SpellChoiceGroup spells = groups[0].prompt.find("cantrip") != std::string::npos ? groups[1] : groups[0];
    const std::vector<std::string> picks = firstOptions(doc, spells.ids.front(), 5);

    const ChoiceResult r = applySpellChoices(doc, spells.ids, picks, srdItems());
    INFO(r.note);
    REQUIRE(r.done);
    size_t seen = 0;
    for (const auto& id : spells.ids) {
        const OrderedJson* c = choiceById(doc.entity(), id);
        REQUIRE(c);
        CHECK(c->value("resolved", false));
        seen += (*c)["selections"].size();
    }
    CHECK(seen == 5);
    CHECK(choiceById(doc.entity(), spells.ids.front())->at("selections").size() == 2);   // the first level's two
    CHECK(choiceById(doc.entity(), spells.ids.back())->at("selections").empty());        // the last level got none
}

// found by review: a choice id from a pack may itself contain a "|", and was then split as if it were a group
TEST_CASE("a choice whose own id contains a bar is itself, not a group", "[spells][merge]") {
    CharacterDocument doc = made("sorcerer", 1);
    OrderedJson state = doc.entity()["choices"][0];
    state["id"] = "pack|spell_pick";
    doc.entity()["choices"].push_back(state);
    CHECK(choiceGroupMembersIn(doc, "pack|spell_pick") == std::vector<std::string>{"pack|spell_pick"});
    CHECK(choiceGroupMembersIn(doc, "a|b") == std::vector<std::string>{"a", "b"});   // no choice has that id: a group
}

// a group after levels of choices already made asks for "more", as each level's own choice does
TEST_CASE("a group the class has made picks of before asks for more", "[spells][merge]") {
    CharacterDocument doc = made("sorcerer", 1);
    // the first level's picks made
    for (const auto& g : describePendingChoices(doc, srdItems())) {
        if (g.value("kind", std::string()) != "spell") continue;
        std::vector<std::string> picks;
        for (const auto& o : g["options"])
            if (picks.size() < static_cast<size_t>(g.value("count", 0))) picks.push_back(o.value("id", std::string()));
        REQUIRE(applySpellChoice(doc, g.value("id", std::string()), picks, srdItems()).done);
    }
    // two more levels' "one more spell known", waiting
    for (int level : {2, 3}) {
        OrderedJson state = OrderedJson::object();
        state["id"] = "sorcerer:sorcerer_spells_" + std::to_string(level) + "_" + std::to_string(level);
        state["definition"] = OrderedJson{{"id", "sorcerer_spells_" + std::to_string(level)},
                                          {"prompt", "Choose 1 more sorcerer spell known."},
                                          {"kind", "spell"},
                                          {"count", 1},
                                          {"pool", "all"},
                                          {"grants", OrderedJson::array()},
                                          {"required", true},
                                          {"resolved", false},
                                          {"forClassId", "sorcerer"}};
        state["grantedAt"] = level;
        state["resolved"] = false;
        state["selections"] = OrderedJson::array();
        state["sourceKind"] = "class";
        state["sourceId"] = "sorcerer";
        doc.entity()["choices"].push_back(state);
    }
    bool asked = false;
    for (const auto& g : mergedSpellChoices(doc, srdItems())) {
        if (g.resolved) continue;
        CHECK(g.prompt == "Choose 2 more Sorcerer spells.");
        asked = true;
    }
    CHECK(asked);
}
