// A class's casting is read from its record (spellcastingStyle) before the books' list of class ids (backlog 3/06, contract HB-001): a
// class that exists only in a pack casts like the books' classes with no change to the engine.
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/PreparedSpells.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "tests/TestSupport.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

// a class no book has, as a pack would carry it: its record says how it casts
ItemCatalog catalogWithClass(const std::string& id, const std::string& style) {
    ItemCatalog catalog = testsupport::srdItems();
    catalog.setHomebrew("class", OrderedJson{{"id", id}, {"name", "Pack Class"}, {"hitDie", 8}, {"spellcastingAbility", "cha"}, {"spellcastingStyle", style}});
    return catalog;
}

// a level 1 character of that class, its first slot spent
CharacterDocument characterOf(const std::string& classId) {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-bard-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    OrderedJson& identity = doc.entity()["identity"];
    identity["classId"] = classId;
    identity["classes"] = OrderedJson::array({OrderedJson{{"classId", classId}, {"subclassId", nullptr}, {"level", 1}}});
    doc.entity()["spellcasting"]["slots"]["1"] = OrderedJson{{"total", 1}, {"used", 1}};
    return doc;
}

} // namespace

TEST_CASE("a pact-magic class that exists only in a pack gets its slots back on a short rest", "[rest][casting][hb-001]") {
    const ItemCatalog catalog = catalogWithClass("hex_knight", "pact");
    CharacterDocument doc = characterOf("hex_knight");
    takeRest(doc, RestKind::Short, &catalog);
    CHECK(doc.entity()["spellcasting"]["slots"]["1"]["used"] == 0);
}

TEST_CASE("a class whose record casts in full, or by halves, but not by pact keeps its spent slots through a short rest", "[rest][casting][hb-001]") {
    for (const char* style : {"full", "half"}) {
        INFO(style);
        const ItemCatalog catalog = catalogWithClass("pack_caster", style);
        CharacterDocument doc = characterOf("pack_caster");
        takeRest(doc, RestKind::Short, &catalog);
        CHECK(doc.entity()["spellcasting"]["slots"]["1"]["used"] == 1);
    }
}

TEST_CASE("the slots a class gives at a level come from its record's casting style, the books' classes from their table", "[leveling][casting][hb-001]") {
    const ItemCatalog full = catalogWithClass("pack_caster", "full");
    CHECK(classSpellSlotsAtLevel("pack_caster", 1, &full) == std::vector<int>{2, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(classSpellSlotsAtLevel("pack_caster", 5, &full) == std::vector<int>{4, 3, 2, 0, 0, 0, 0, 0, 0});
    const ItemCatalog pact = catalogWithClass("hex_knight", "pact");
    CHECK(classSpellSlotsAtLevel("hex_knight", 3, &pact) == std::vector<int>{0, 2, 0, 0, 0, 0, 0, 0, 0});
    // a class the books name reads its own table, with or without the catalog; one that says nothing gives nothing
    CHECK(classSpellSlotsAtLevel("wizard", 1, &full) == std::vector<int>{2, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(classSpellSlotsAtLevel("wizard", 1, nullptr) == std::vector<int>{2, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(classSpellSlotsAtLevel("unknown_class", 1, &full).empty());
}

TEST_CASE("whether a class casts by pact: its record first, the books' list when the record does not say", "[leveling][casting][hb-001]") {
    const ItemCatalog pact = catalogWithClass("hex_knight", "pact");
    CHECK(isPactClass("hex_knight", "", &pact));
    CHECK_FALSE(isPactClass("hex_knight", "", nullptr));   // no record at hand: the list, which does not know it
    CHECK(isPactClass("warlock", "", &pact));
    const ItemCatalog full = catalogWithClass("pack_caster", "full");
    CHECK_FALSE(isPactClass("pack_caster", "", &full));
}

// The rest: a class that brings its own numbers, as an installed pack's may (backlog 1/01, 2026-12-28). The class is invented, so no
// table in the code knows it, and the public tree runs the same tests.
namespace {

OrderedJson slotGrant(int level, std::vector<int> slots) {
    slots.resize(9);
    return OrderedJson{{"kind", "spell_slots"},
                       {"value", OrderedJson{{"level", level}, {"slotsTable", OrderedJson::array({OrderedJson{{"level", level}, {"slots", slots}}})}}}};
}

// a level for each of the twenty, with a grant of slots at the levels they change
OrderedJson levelsGranting(const std::map<int, std::vector<int>>& slotsFrom, bool startsCasting) {
    OrderedJson entries = OrderedJson::array();
    for (int level = 1; level <= 20; ++level) {
        OrderedJson grants = OrderedJson::array();
        if (startsCasting && level == slotsFrom.begin()->first)
            grants.push_back(OrderedJson{{"kind", "init_spellcasting"}, {"value", OrderedJson{{"ability", "int"}}}});
        if (auto it = slotsFrom.find(level); it != slotsFrom.end()) grants.push_back(slotGrant(level, it->second));
        entries.push_back(OrderedJson{{"level", level}, {"hpDie", 8}, {"choices", OrderedJson::array()}, {"grants", grants}});
    }
    return entries;
}

OrderedJson byLevel(const std::map<int, int>& from) {
    OrderedJson out = OrderedJson::array();
    for (int level = 1; level <= 20; ++level) out.push_back(std::prev(from.upper_bound(level))->second);
    return out;
}

OrderedJson gearwright() {
    return OrderedJson{{"id", "gearwright"},
                       {"name", "Gearwright"},
                       {"hitDie", 8},
                       {"spellcastingAbility", "int"},
                       {"spellcastingStyle", "half"},
                       {"spellPreparationPolicy", "full_list_prepared"},
                       {"attunedItemsByLevel", byLevel({{1, 3}, {10, 4}, {14, 5}, {18, 6}})},
                       {"rawProgression", OrderedJson{{"classId", "gearwright"},
                                                      {"entries", levelsGranting({{1, {2}}, {3, {3}}, {5, {4, 2}}, {7, {4, 3}}, {9, {4, 3, 2}}}, true)}}}};
}

// a fighter's archetype that casts, from the third level, by a third of its levels
OrderedJson runeblade() {
    OrderedJson entries = levelsGranting({{3, {2}}, {4, {3}}, {7, {4, 2}}}, true);
    entries.erase(entries.begin(), entries.begin() + 2);
    return OrderedJson{{"id", "runeblade"}, {"classId", "fighter"}, {"name", "Runeblade"}, {"spellcastingStyle", "third"}, {"entries", entries}};
}

const ItemCatalog& ownNumbers() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c = testsupport::srdItems();
        c.setHomebrew("class", gearwright());
        c.setHomebrew("subclass", runeblade());
        return c;
    }();
    return catalog;
}

LevelRules tableRules() {
    LevelRules rules;
    rules.multiclassPrerequisites = false;
    return rules;
}

// a character of no level yet, with an Intelligence of 19
CharacterDocument unlevelled() {
    CharacterDocument doc = characterOf("gearwright");
    OrderedJson& e = doc.entity();
    e["identity"]["classId"] = nullptr;
    e["identity"]["level"] = 0;
    e["identity"]["classes"] = OrderedJson::array();
    e["spellcasting"] = nullptr;
    e["entitlements"] = OrderedJson::array();
    e["choices"] = OrderedJson::array();
    e["features"] = OrderedJson::array();
    e["stats"]["int"] = 19;
    return doc;
}

void raise(CharacterDocument& doc, const std::string& classId, int times, const ItemCatalog& catalog = ownNumbers()) {
    for (int i = 0; i < times; ++i) {
        const LevelUpResult r = levelUpClass(doc, testsupport::ids(), classId, catalog, tableRules());
        INFO(r.note);
        REQUIRE(r.done);
    }
}

std::vector<int> totals(const CharacterDocument& doc) {
    std::vector<int> out;
    for (const auto& [tier, slot] : doc.entity()["spellcasting"]["slots"].items()) {
        if (slot.value("total", 0) > 0) out.push_back(slot["total"].get<int>());
    }
    return out;
}

void takeRuneblade(CharacterDocument& doc) {
    std::string choice;
    for (const auto& c : doc.entity()["choices"]) {
        if (c["definition"].value("kind", "") == "subclass" && !c.value("resolved", false)) choice = c["id"].get<std::string>();
    }
    const ChoiceResult r = applySubclass(doc, testsupport::ids(), choice, "runeblade", "fighter", ownNumbers());
    INFO(r.note);
    REQUIRE(r.done);
}

} // namespace

TEST_CASE("a pack's class has the slots of its own table at every level", "[leveling][casting][own-numbers]") {
    CharacterDocument doc = unlevelled();
    raise(doc, "gearwright", 1);
    CHECK(totals(doc) == std::vector<int>{2});
    raise(doc, "gearwright", 1);
    CHECK(totals(doc) == std::vector<int>{2});
    raise(doc, "gearwright", 1);
    CHECK(totals(doc) == std::vector<int>{3});
    raise(doc, "gearwright", 2);
    CHECK(totals(doc) == std::vector<int>{4, 2});
    CHECK(classSpellSlotsAtLevel("gearwright", 1, &ownNumbers()) == std::vector<int>{2, 0, 0, 0, 0, 0, 0, 0, 0});
    CHECK(classSpellSlotsAtLevel("gearwright", 6, &ownNumbers()) == std::vector<int>{4, 2, 0, 0, 0, 0, 0, 0, 0});
}

TEST_CASE("a pack's half caster prepares by half its levels, from the first level when it casts from there", "[casting][own-numbers]") {
    CharacterDocument doc = unlevelled();
    raise(doc, "gearwright", 1);
    REQUIRE(preparedAllowances(doc, ownNumbers()).size() == 1);
    CHECK(preparedAllowances(doc, ownNumbers())[0].limit == 4);   // Intelligence 19 and half of one level, rounded down
    raise(doc, "gearwright", 1);
    CHECK(preparedAllowances(doc, ownNumbers())[0].limit == 5);
}

TEST_CASE("a half caster that casts from the first level counts half its levels rounded up beside another caster", "[multiclass][slots][own-numbers]") {
    CharacterDocument doc = unlevelled();
    raise(doc, "gearwright", 3);
    raise(doc, "wizard", 1);
    CHECK(totals(doc) == std::vector<int>{4, 2});   // caster level 2 + 1
}

TEST_CASE("a pack's class attunes to the items its own table names", "[casting][own-numbers]") {
    CharacterDocument doc = unlevelled();
    raise(doc, "gearwright", 9);
    CHECK(attunementCap(doc.entity(), &ownNumbers()) == 3);
    raise(doc, "gearwright", 1);
    CHECK(attunementCap(doc.entity(), &ownNumbers()) == 4);
    // and a feature that says it adds one does
    OrderedJson feature{{"id", "wide_bond"}, {"name", "Wide Bond"}, {"isActive", true}};
    feature["effects"] = OrderedJson::array(
        {OrderedJson{{"type", "stat_modifier"}, {"target", "attunement_slots"}, {"operation", "add"}, {"value", 1}, {"condition", nullptr}}});
    doc.entity()["features"].push_back(feature);
    CHECK(attunementCap(doc.entity(), &ownNumbers()) == 5);
}

TEST_CASE("a subclass that casts gives its slots beside the other classes, and keeps what was spent", "[multiclass][slots][own-numbers]") {
    CharacterDocument alone = unlevelled();
    raise(alone, "fighter", 3);
    takeRuneblade(alone);
    CHECK(totals(alone) == std::vector<int>{2});
    CharacterDocument withRogue = alone;
    raise(alone, "fighter", 1);
    CHECK(totals(alone) == std::vector<int>{3});
    raise(withRogue, "rogue", 1);
    CHECK(totals(withRogue) == std::vector<int>{2});   // a class that does not cast takes nothing away

    CharacterDocument both = unlevelled();
    raise(both, "wizard", 3);
    raise(both, "fighter", 3);
    both.entity()["spellcasting"]["slots"]["1"]["used"] = 2;
    takeRuneblade(both);
    CHECK(totals(both) == std::vector<int>{4, 3});   // caster level 3 + 1
    CHECK(both.entity()["spellcasting"]["slots"]["1"]["used"] == 2);
}

TEST_CASE("a subclass whose record is not installed leaves the slots as they are", "[multiclass][slots][own-numbers]") {
    CharacterDocument doc = unlevelled();
    raise(doc, "fighter", 3);
    takeRuneblade(doc);
    raise(doc, "rogue", 1, testsupport::srdItems());
    CHECK(totals(doc) == std::vector<int>{2});
}

TEST_CASE("a character kept without any slot gets them back, and any other is left alone", "[casting][own-numbers]") {
    CharacterDocument doc = unlevelled();
    raise(doc, "gearwright", 3);
    const OrderedJson good = doc.entity();
    CHECK_FALSE(repairSpellSlots(doc.entity(), ownNumbers()));
    CHECK(doc.entity() == good);
    for (auto& [tier, slot] : doc.entity()["spellcasting"]["slots"].items()) slot["total"] = 0;
    const OrderedJson empty = doc.entity();
    CHECK_FALSE(repairSpellSlots(doc.entity(), testsupport::srdItems()));   // its class is not installed
    CHECK(doc.entity() == empty);
    CHECK(repairSpellSlots(doc.entity(), ownNumbers()));
    CHECK(totals(doc) == std::vector<int>{3});
    CharacterDocument fighter = unlevelled();
    raise(fighter, "fighter", 2);
    CHECK_FALSE(repairSpellSlots(fighter.entity(), ownNumbers()));
}

TEST_CASE("a class kept as an older version is still counted by the numbers of the installed one", "[casting][own-numbers]") {
    ItemCatalog pinned = ownNumbers();
    OrderedJson older = gearwright();
    older.erase("attunedItemsByLevel");
    older.erase("spellcastingStyle");
    for (auto& entry : older["rawProgression"]["entries"]) {
        for (auto& g : entry["grants"]) {
            if (g["kind"] == "spell_slots") g["value"].erase("slotsTable");   // it expected the code to have the table
        }
    }
    REQUIRE(pinned.pinRecord("class", "dnd5e-2014", "gearwright", older));
    CharacterDocument doc = unlevelled();
    raise(doc, "gearwright", 3, pinned);
    CHECK(totals(doc) == std::vector<int>{3});
    CHECK(preparedAllowances(doc, pinned)[0].limit == 5);
    raise(doc, "gearwright", 7, pinned);
    CHECK(attunementCap(doc.entity(), &pinned) == 4);
}
