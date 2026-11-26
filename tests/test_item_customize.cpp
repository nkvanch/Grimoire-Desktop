// An owned item made the person's own (found 2026-11-13: a Belt of Giant Strength could not be made 22, no item's text or uses could be changed, and a
// character could not be renamed once made). The item is copied under a new id with the edits, and the copy takes the place of the one the character holds.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/ItemCustomize.h"
#include "core/ruleset/dnd5e/rules/Overrides.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

OrderedJson belt() {
    return OrderedJson::parse(
        R"({"id":"belt_of_giant_strength","name":"Belt of Giant Strength","weight":0,"cost":"-","properties":["magic item","rare"],
      "srd":true,"homebrewDraft":{"x":1},
      "features":[
        {"id":"belt_of_giant_strength_desc","name":"Belt of Giant Strength","description":"Sets Strength score to 21 while worn.",
         "source":{"kind":"item","refId":"belt_of_giant_strength"},"level":null,"effects":[],"actions":[],"choices":[],"passive":true},
        {"id":"belt_of_giant_strength_bonus","name":"Strength bonus","description":"Sets Strength score to 21 while worn.",
         "source":{"kind":"item","refId":"belt_of_giant_strength"},"level":null,"actions":[],"choices":[],"passive":true,
         "effects":[{"type":"stat_modifier","target":"str","operation":"set","value":21,"condition":null}]}]})");
}

OrderedJson wand() {
    OrderedJson w = belt();
    w["id"] = "wand_x";
    w["resources"] = OrderedJson::array({OrderedJson{{"resourceId", "wand_x_charges"}, {"name", "Charges"}, {"maximum", 7}, {"recharge", "dawn"}}});
    return w;
}

CharacterDocument fighter() {
    const auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.document.has_value());
    return *parsed.document;
}

// a fighter with the item in the bag, worn or not; the catalog holds it as the person's own item
struct Holder {
    ItemCatalog catalog;
    CharacterDocument doc = fighter();
    std::string instance;
    Holder(const OrderedJson& item, bool worn) {
        catalog.setHomebrew("item", item);
        doc.entity()["stats"]["str"] = 10;
        REQUIRE(addItem(doc, testsupport::ids(), item["id"].get<std::string>(), &catalog).changed);
        instance = doc.entity()["inventory"]["carried"].back()["id"].get<std::string>();
        if (worn) REQUIRE(equipItem(doc, testsupport::ids(), item["id"].get<std::string>(), instance, &catalog).changed);
    }
    int str() const { return static_cast<int>(recomputeDerived(doc, &catalog).abilityScores["str"].get<double>()); }
};

} // namespace

TEST_CASE("a character can be renamed after it is made", "[customize][rename]") {
    CharacterDocument doc = fighter();
    REQUIRE(renameCharacter(doc, "  Brakka Stonehand  ", nullptr).changed);
    CHECK(doc.name() == "Brakka Stonehand");
    CHECK_FALSE(renameCharacter(doc, "   ", nullptr).changed);                  // a blank name is refused
    CHECK(doc.name() == "Brakka Stonehand");
    CHECK_FALSE(renameCharacter(doc, "Brakka Stonehand", nullptr).changed);     // already that
    REQUIRE(renameCharacter(doc, std::string(500, 'x'), nullptr).changed);
    CHECK(doc.name().size() == 80);
}

TEST_CASE("the numbers in an item's stat effects can be listed", "[customize]") {
    const auto effects = editableEffects(belt());
    REQUIRE(effects.size() == 1);
    CHECK(effects[0].label == "Strength");
    CHECK(effects[0].operation == "set");
    CHECK(effects[0].value == 21);
}

TEST_CASE("a copy of an item with Strength 22, and the original left alone", "[customize]") {
    const OrderedJson original = belt();
    ItemEdits edits = itemEditsOf(original);
    CHECK_FALSE(hasEdits(original, edits));
    edits.effects[editableEffects(original)[0].key] = 22;
    CHECK(hasEdits(original, edits));

    const OrderedJson copy = customizedCopy(original, edits, "belt__custom_a");
    CHECK(copy["id"] == "belt__custom_a");
    CHECK(editableEffects(copy)[0].value == 22);
    CHECK(belt().dump() == original.dump());

    // the text that said 21 says 22; every feature belongs to the copy
    for (const auto& f : copy["features"]) {
        CHECK(f["description"].get<std::string>() == "Sets Strength score to 22 while worn.");
        CHECK(f["source"]["refId"] == "belt__custom_a");
        CHECK(f["id"].get<std::string>().rfind("belt__custom_a", 0) == 0);
    }
    CHECK(copy["features"][0]["id"] != copy["features"][1]["id"]);
    CHECK_FALSE(copy.contains("homebrewDraft"));
    CHECK(copy["srd"] == false);
    bool marked = false;
    for (const auto& p : copy["properties"]) marked = marked || p == "customized";
    CHECK(marked);
}

TEST_CASE("a new name and description, and uses added, changed and taken away", "[customize]") {
    ItemEdits edits = itemEditsOf(belt());
    edits.name = "Gorrak's Belt";
    edits.description = "Won from a giant.";
    edits.usesMaximum = 3;
    edits.usesRecharge = "dawn";
    const OrderedJson copy = customizedCopy(belt(), edits, "belt__custom_a");
    CHECK(copy["name"] == "Gorrak's Belt");
    CHECK(copy["features"][0]["description"] == "Won from a giant.");
    REQUIRE(copy["resources"].size() == 1);
    CHECK(copy["resources"][0]["resourceId"] == "belt__custom_a_uses");
    CHECK(copy["resources"][0]["maximum"] == 3);
    CHECK(copy["resources"][0]["recharge"] == "dawn");

    // an item that already had a pool: the copy's pool is its own, never the original's
    ItemEdits bigger = itemEditsOf(wand());
    bigger.usesMaximum = 10;
    bigger.usesRecharge = "long_rest";
    const OrderedJson changed = customizedCopy(wand(), bigger, "wand_x__custom_a");
    CHECK(changed["resources"][0]["resourceId"] == "wand_x__custom_a_uses");
    CHECK(changed["resources"][0]["maximum"] == 10);
    CHECK(changed["resources"][0]["recharge"] == "long_rest");

    // 0 uses takes the pool away
    bigger.usesMaximum = 0;
    CHECK_FALSE(customizedCopy(wand(), bigger, "wand_x__custom_b").contains("resources"));

    // a blank name is not an edit
    ItemEdits blank = itemEditsOf(belt());
    blank.name = "   ";
    CHECK_FALSE(hasEdits(belt(), blank));
}

// the character is a human (+1 to every score); a "set" is the final score, so the belt makes Strength exactly 21 and the copy exactly 22, the species' bonus not
// being added to either
TEST_CASE("a worn belt gives one more Strength once the copy (21 made 22) takes its place", "[customize]") {
    Holder h(belt(), true);
    CHECK(h.str() == 21);

    ItemEdits edits = itemEditsOf(belt());
    edits.effects[editableEffects(belt())[0].key] = 22;
    const OrderedJson copy = customizedCopy(belt(), edits, "belt__custom_a");
    h.catalog.setHomebrew("item", copy);
    const OrderedJson old = belt();
    REQUIRE(swapItem(h.doc, h.instance, copy, &old, &h.catalog).changed);

    CHECK(h.str() == 22);
    const auto& worn = h.doc.entity()["inventory"]["equipped"];
    REQUIRE(worn.size() == 1);
    CHECK(worn[0]["itemId"] == "belt__custom_a");
    CHECK(worn[0]["id"] == h.instance);   // the same owned copy
}

TEST_CASE("a belt in the bag becomes the copy and gives its Strength once it is worn", "[customize]") {
    Holder h(belt(), false);
    const int bare = h.str();
    ItemEdits edits = itemEditsOf(belt());
    edits.effects[editableEffects(belt())[0].key] = 22;
    const OrderedJson copy = customizedCopy(belt(), edits, "belt__custom_a");
    h.catalog.setHomebrew("item", copy);
    const OrderedJson old = belt();
    REQUIRE(swapItem(h.doc, h.instance, copy, &old, &h.catalog).changed);
    CHECK(h.doc.entity()["inventory"]["carried"][0]["itemId"] == "belt__custom_a");
    CHECK(h.str() == bare);
    REQUIRE(equipItem(h.doc, testsupport::ids(), "belt__custom_a", h.instance, &h.catalog).changed);
    CHECK(h.str() == 22);
}

TEST_CASE("what was spent from an item's uses stays spent when the number of uses changes", "[customize]") {
    Holder h(wand(), true);
    auto poolNamed = [&](const std::string& id) -> const OrderedJson* {
        for (const auto& r : h.doc.entity()["resources"]["custom"])
            if (r["id"] == id) return &r;
        return nullptr;
    };
    auto pool = [&]() { return poolNamed("wand_x__custom_a_uses"); };
    REQUIRE(poolNamed("wand_x_charges") != nullptr);
    for (auto& r : h.doc.entity()["resources"]["custom"])
        if (r["id"] == "wand_x_charges") r["current"] = 3;   // 4 of 7 spent

    ItemEdits bigger = itemEditsOf(wand());
    bigger.usesMaximum = 10;
    const OrderedJson copy = customizedCopy(wand(), bigger, "wand_x__custom_a");
    h.catalog.setHomebrew("item", copy);
    const OrderedJson old = wand();
    REQUIRE(swapItem(h.doc, h.instance, copy, &old, &h.catalog).changed);
    REQUIRE(pool() != nullptr);
    CHECK((*pool())["maximum"] == 10);
    CHECK((*pool())["current"] == 6);
    CHECK(poolNamed("wand_x_charges") == nullptr);   // the original's pool is gone with the original

    // no uses at all: the pool goes
    ItemEdits none = itemEditsOf(copy);
    none.usesMaximum = 0;
    const OrderedJson plain = customizedCopy(copy, none, "wand_x__custom_b");
    h.catalog.setHomebrew("item", plain);
    REQUIRE(swapItem(h.doc, h.instance, plain, &copy, &h.catalog).changed);
    CHECK(pool() == nullptr);
}

TEST_CASE("an item that gains uses gets its pool when it is worn", "[customize]") {
    Holder h(belt(), true);
    ItemEdits edits = itemEditsOf(belt());
    edits.usesMaximum = 2;
    edits.usesRecharge = "long_rest";
    const OrderedJson copy = customizedCopy(belt(), edits, "belt__custom_a");
    h.catalog.setHomebrew("item", copy);
    const OrderedJson old = belt();
    REQUIRE(swapItem(h.doc, h.instance, copy, &old, &h.catalog).changed);
    bool found = false;
    for (const auto& r : h.doc.entity()["resources"]["custom"]) {
        if (r["id"] == "belt__custom_a_uses") {
            found = true;
            CHECK(r["maximum"] == 2);
            CHECK(r["current"] == 2);
        }
    }
    CHECK(found);
}

TEST_CASE("swapping an owned copy the character does not have changes nothing", "[customize]") {
    Holder h(belt(), true);
    const OrderedJson copy = customizedCopy(belt(), itemEditsOf(belt()), "belt__custom_a");
    const OrderedJson old = belt();
    CHECK_FALSE(swapItem(h.doc, "no-such-copy", copy, &old, &h.catalog).changed);
    CHECK_FALSE(swapItem(h.doc, "", copy, &old, &h.catalog).changed);
}

TEST_CASE("Free Edit sets the total score: what the species and class give is not added on top", "[customize][freeedit]") {
    CharacterDocument doc = fighter();
    doc.entity()["stats"]["con"] = 14;
    doc.entity()["features"].push_back(
        OrderedJson::parse(R"({"id":"dwarf_con","name":"Dwarven toughness","isActive":true,"passive":true,"actions":[],"choices":[],
        "effects":[{"type":"stat_modifier","target":"con","operation":"add","value":2,"condition":null}]})"));
    const double before = recomputeDerived(doc).abilityScores["con"].get<double>();   // 14, the species' bonus and the feature's +2
    doc.entity()["features"].erase(doc.entity()["features"].end() - 1);
    CHECK(recomputeDerived(doc).abilityScores["con"].get<double>() == before - 2);
    doc.entity()["features"].push_back(
        OrderedJson::parse(R"({"id":"dwarf_con","name":"Dwarven toughness","isActive":true,"passive":true,"actions":[],"choices":[],
        "effects":[{"type":"stat_modifier","target":"con","operation":"add","value":2,"condition":null}]})"));
    const EffectiveRules rules;
    OverrideSpec spec;
    spec.stat = "con";
    spec.operation = "set";
    spec.value = 18;
    spec.label = "a blessing";
    REQUIRE(applyFreeEdit(doc, testsupport::ids(), spec, rules).done);
    CHECK(recomputeDerived(doc).abilityScores["con"].get<double>() == 18);   // the total it was set to, not 18 plus what the species and the feature give
}

// ── what the review found (2026-11-13) ───────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a copy and the item it was made from never share one pool of uses", "[customize]") {
    // two wands in the bag, one made the person's own: the other keeps its seven charges
    Holder h(wand(), true);
    REQUIRE(addItem(h.doc, testsupport::ids(), "wand_x", &h.catalog).changed);
    const std::string second = h.doc.entity()["inventory"]["carried"].back()["id"].get<std::string>();
    ItemEdits bigger = itemEditsOf(wand());
    bigger.usesMaximum = 10;
    const OrderedJson copy = customizedCopy(wand(), bigger, "wand_x__custom_a");
    h.catalog.setHomebrew("item", copy);
    const OrderedJson old = wand();
    REQUIRE(swapItem(h.doc, h.instance, copy, &old, &h.catalog).changed);
    int original = -1, mine = -1;
    for (const auto& r : h.doc.entity()["resources"]["custom"]) {
        if (r["id"] == "wand_x_charges") original = r["maximum"].get<int>();
        if (r["id"] == "wand_x__custom_a_uses") mine = r["maximum"].get<int>();
    }
    CHECK(original == 7);   // the other wand's pool, as it was
    CHECK(mine == 10);

    // and wearing the original after the copy was made gives it its own pool, the copy's untouched
    REQUIRE(equipItem(h.doc, testsupport::ids(), "wand_x", second, &h.catalog).changed);
    int pools = 0;
    for (const auto& r : h.doc.entity()["resources"]["custom"]) pools += r["id"] == "wand_x_charges" || r["id"] == "wand_x__custom_a_uses" ? 1 : 0;
    CHECK(pools == 2);
}

TEST_CASE("what spends a pool follows it to the copy's own pool", "[customize]") {
    OrderedJson w = wand();
    w["features"][1]["activation"] = OrderedJson{{"actionType", "action"}, {"resourceCost", OrderedJson{{"resourceId", "wand_x_charges"}, {"quantity", 1}}}};
    ItemEdits e = itemEditsOf(w);
    e.name = "Mine";
    const OrderedJson copy = customizedCopy(w, e, "wand_x__custom_a");
    CHECK(copy["features"][1]["activation"]["resourceCost"]["resourceId"] == "wand_x__custom_a_uses");
    CHECK(copy["resources"][0]["resourceId"] == "wand_x__custom_a_uses");
    CHECK(w["features"][1]["activation"]["resourceCost"]["resourceId"] == "wand_x_charges");   // the original is untouched
}

TEST_CASE("a changed number is changed in the text only where it is clear which number is meant", "[customize]") {
    auto itemWith = [](const std::string& text, std::initializer_list<std::pair<const char*, int>> effects) {
        OrderedJson i = OrderedJson::parse(
            R"json({"id":"cloak","name":"Cloak","properties":[],"features":[{"id":"cloak_f","name":"Cloak","description":"","source":{"kind":"item","refId":"cloak"},"level":null,"actions":[],"choices":[],"passive":true,"effects":[]}]})json");
        i["features"][0]["description"] = text;
        for (const auto& [target, value] : effects)
            i["features"][0]["effects"].push_back(
                OrderedJson{{"type", "stat_modifier"}, {"target", target}, {"operation", "add"}, {"value", value}, {"condition", nullptr}});
        return i;
    };
    auto described = [](const OrderedJson& original, const std::map<std::string, double>& effects) {
        ItemEdits e = itemEditsOf(original);
        for (const auto& [k, v] : effects) e.effects[k] = v;
        return customizedCopy(original, e, "cloak__custom_a")["features"][0]["description"].get<std::string>();
    };
    // a die and an ordinal are not the number that changed
    CHECK(described(itemWith("Grants +1 to AC. Deals 1d6 fire damage. Usable at 1st level.", {{"ac", 1}}), {{"0.0", 2}}) ==
          "Grants +2 to AC. Deals 1d6 fire damage. Usable at 1st level.");
    // two effects share the number, one is edited: the text is left for the person to word
    CHECK(described(itemWith("+1 bonus to AC and saving throws.", {{"ac", 1}, {"savingThrows.str", 1}}), {{"0.0", 2}}) == "+1 bonus to AC and saving throws.");
    // both are changed to the same number: the text follows
    CHECK(described(itemWith("+1 bonus to AC and saving throws.", {{"ac", 1}, {"savingThrows.str", 1}}), {{"0.0", 2}, {"0.1", 2}}) ==
          "+2 bonus to AC and saving throws.");
    // a replacement is never replaced again: 1 to 2 and 2 to 3 in one pass
    CHECK(described(itemWith("+1 to AC and +2 to speed.", {{"ac", 1}, {"speed", 2}}), {{"0.0", 2}, {"0.1", 3}}) == "+2 to AC and +3 to speed.");
    // a number inside a longer number is not the number
    CHECK(described(itemWith("Sets Strength to 21 (the belt weighs 121 lb, 21.5 stone).", {{"str", 21}}), {{"0.0", 22}}) ==
          "Sets Strength to 22 (the belt weighs 121 lb, 21.5 stone).");
}

TEST_CASE("uses are touched only when they were edited, only the pool the form showed, and not at all when they scale", "[customize]") {
    // an item with a pool that grows with the proficiency bonus keeps it through a rename, and its uses are not a plain number to edit
    OrderedJson scaling = belt();
    scaling["resources"] = OrderedJson::array(
        {OrderedJson{{"resourceId", "belt_dice"}, {"name", "Dice"}, {"maximum", 2}, {"recharge", "long_rest"}, {"perProficiencyBonus", true}}});
    CHECK_FALSE(usesEditable(scaling));
    ItemEdits e = itemEditsOf(scaling);
    e.name = "Renamed";
    e.usesMaximum = 0;   // typed into a field that should not have been offered: ignored
    CHECK(hasEdits(scaling, e));   // the name
    const OrderedJson copy = customizedCopy(scaling, e, "belt__custom_a");
    REQUIRE(copy.contains("resources"));
    CHECK(copy["resources"][0]["perProficiencyBonus"] == true);
    CHECK(copy["resources"][0]["maximum"] == 2);
    ItemEdits justUses = itemEditsOf(scaling);
    justUses.usesMaximum = 5;
    CHECK_FALSE(hasEdits(scaling, justUses));

    // a rename alone leaves any pool as it was
    ItemEdits rename = itemEditsOf(wand());
    rename.name = "Rowan's wand";
    CHECK(customizedCopy(wand(), rename, "wand_x__custom_a")["resources"][0]["maximum"] == 7);

    // two pools: 0 uses takes away the first (the one shown), not both
    OrderedJson two = wand();
    two["resources"].push_back(OrderedJson{{"resourceId", "wand_x_other"}, {"name", "Other"}, {"maximum", 1}, {"recharge", "dawn"}});
    ItemEdits none = itemEditsOf(two);
    none.usesMaximum = 0;
    const OrderedJson one = customizedCopy(two, none, "wand_x__custom_a");
    REQUIRE(one["resources"].size() == 1);
    CHECK(one["resources"][0]["name"] == "Other");
}

TEST_CASE("a long name is cut without splitting a character", "[customize][rename]") {
    CharacterDocument doc = fighter();
    REQUIRE(renameCharacter(doc, std::string(79, 'a') + "\xC3\xA9" + "tail", nullptr)
                .changed);   // 79 letters, then an e with an acute accent (two bytes) that would end at byte 81
    CHECK(doc.name() == std::string(79, 'a'));
    REQUIRE(renameCharacter(doc, std::string(78, 'b') + "\xC3\xA9" + "tail", nullptr).changed);   // the accent fits: it ends at byte 80
    CHECK(doc.name() == std::string(78, 'b') + "\xC3\xA9");
}

// the person's decision (2026-11-15): modes are made in Customize, as on the phone: each a name and its own ability changes, kept on the first feature
TEST_CASE("a copy can be given modes, each with its own ability changes, read back as they were made, and taken away", "[customize][modes]") {
    ItemEdits edits = itemEditsOf(belt());
    REQUIRE(edits.modes.empty());
    edits.modes.push_back(ModeEdits{"worn", "Worn", {{"str", AbilityChange{"set", 21, std::nullopt}}}});
    edits.modes.push_back(ModeEdits{"twisted", "  ", {{"str", AbilityChange{"add", -10, 4.0}}, {"con", AbilityChange{"add", -6, 4.0}}}});
    CHECK(hasEdits(belt(), edits));

    const OrderedJson copy = customizedCopy(belt(), edits, "belt_custom_1");
    const OrderedJson& modes = copy["features"][0]["modes"];
    REQUIRE(modes.size() == 2);
    CHECK(modes[0]["name"] == "Worn");
    CHECK(modes[0]["effects"] ==
          OrderedJson::parse(R"([{"type":"stat_modifier","target":"str","operation":"set","value":21,"condition":null,"atLeast":true}])"));
    CHECK(modes[1]["name"] == "Mode 2");   // no name typed
    // an add with its minimum as a floor after it
    CHECK(modes[1]["effects"].size() == 4);
    CHECK(modes[1]["effects"][0] == OrderedJson::parse(R"({"type":"stat_modifier","target":"str","operation":"add","value":-10,"condition":null})"));
    CHECK(modes[1]["effects"][1] ==
          OrderedJson::parse(R"({"type":"stat_modifier","target":"str","operation":"set","value":4,"condition":null,"atLeast":true})"));
    CHECK(modes[1]["effects"][2]["target"] == "con");

    // the form reads them back as they were made
    const ItemEdits again = itemEditsOf(copy);
    REQUIRE(again.modes.size() == 2);
    CHECK(again.modes[1].abilities.at("str").operation == "add");
    CHECK(again.modes[1].abilities.at("str").value == -10);
    CHECK(again.modes[1].abilities.at("str").minimum == 4.0);
    CHECK_FALSE(hasEdits(copy, again));

    // and taken away
    ItemEdits none = again;
    none.modes.clear();
    CHECK_FALSE(customizedCopy(copy, none, "belt_custom_2")["features"][0].contains("modes"));
}
