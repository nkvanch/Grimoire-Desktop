// Changing an existing spell or weapon (engine gaps, Task 6): a feature lays changes over matching records while the character has it; the
// catalog is never written, and taking the feature away puts the original back.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/RecordOverlay.h"
#include "core/ruleset/dnd5e/rules/SpellBrowse.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighterWithLongsword() {
    CharacterSpec spec;
    spec.id = "overlay-fighter";
    spec.name = "Overlay Fighter";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = 1;
    spec.stats = {{"str", 15}, {"dex", 18}, {"con", 14}, {"int", 8}, {"wis", 10}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    CharacterDocument doc = std::move(*made.character);
    doc.entity()["inventory"]["equipped"] = OrderedJson::array({OrderedJson{{"id", "inst_longsword"}, {"itemId", "longsword"}, {"quantity", 1}}});
    return doc;
}

// a trait that changes records: `changes` is [{property, op, value}]
OrderedJson changer(const std::string& name, const std::string& type, const OrderedJson& match, const OrderedJson& changes) {
    OrderedJson t = newDraftTrait(name, "t_" + name);
    t["effectKind"] = "modify_record";
    t["recordType"] = type;
    t["recordMatch"] = match;
    t["recordChanges"] = changes;
    return t;
}

OrderedJson change(const std::string& property, const std::string& op, const std::string& value) {
    return OrderedJson{{"property", property}, {"op", op}, {"value", value}};
}

const OrderedJson* attackFor(const OrderedJson& derived, const std::string& itemId) {
    for (const auto& a : derived["attackBonuses"])
        if (a.value("id", std::string()) == itemId) return &a;
    return nullptr;
}

} // namespace

TEST_CASE("a feature changes a spell's range, and the spell detail shows it", "[overlay]") {
    CharacterDocument doc = fighterWithLongsword();
    const OrderedJson before = spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity());
    REQUIRE(before.value("range", std::string()) == "30 feet");
    const std::string id = addCustomFeature(doc,
                                            changer("Far Blessing", "spell", OrderedJson{{"id", "bless"}},
                                                    OrderedJson::array({change("range", "set", "60 feet"), change("concentration", "set", "false")})),
                                            "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    const OrderedJson after = spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity());
    CHECK(after.value("range", std::string()) == "60 feet");
    CHECK_FALSE(after.value("concentration", true));
    REQUIRE(after.contains("changedBy"));
    CHECK(after["changedBy"][0] == "Far Blessing");
    // the catalog itself is untouched
    CHECK(srdItems().findSpell("bless", "dnd5e-2014")->value("range", std::string()) == "30 feet");
    // a spell the feature does not match is as it was
    CHECK_FALSE(spellDetail("fire_bolt", "dnd5e-2014", srdItems(), &doc.entity()).contains("changedBy"));
}

TEST_CASE("a feature can change every spell of a school", "[overlay]") {
    CharacterDocument doc = fighterWithLongsword();
    addCustomFeature(doc, changer("Quiet Charms", "spell", OrderedJson{{"school", "enchantment"}}, OrderedJson::array({change("components", "remove", "V")})),
                     "player", 1, &srdItems());
    const OrderedJson bless = spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity());
    CHECK(bless.value("components", std::string()).find('V') == std::string::npos);
}

TEST_CASE("a feature changes a weapon: a property, its dice and damage type, its attack bonus", "[overlay]") {
    CharacterDocument doc = fighterWithLongsword();
    const OrderedJson plain = recomputeDerived(doc, &srdItems()).derived;
    const OrderedJson* a = attackFor(plain, "longsword");
    REQUIRE(a);
    REQUIRE(a->value("ability", std::string()) == "str");
    const int strBonus = a->value("bonus", 0);

    const std::string id = addCustomFeature(doc,
                                            changer("Flame Blade", "weapon", OrderedJson{{"id", "longsword"}},
                                                    OrderedJson::array({change("properties", "add", "finesse"), change("damageDice", "set", "1d10"),
                                                                        change("damageType", "set", "Fire"), change("attackBonus", "add", "1")})),
                                            "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    const OrderedJson changed = recomputeDerived(doc, &srdItems()).derived;
    a = attackFor(changed, "longsword");
    REQUIRE(a);
    CHECK(a->value("ability", std::string()) == "dex");   // finesse: the better of Strength and Dexterity
    CHECK(a->value("damageDice", std::string()) == "1d10");
    CHECK(a->value("damageType", std::string()) == "fire");
    CHECK(a->value("bonus", 0) == strBonus + 1 + 1);       // dex is one better than str here, plus the +1
    // the catalog's longsword is untouched
    CHECK(srdItems().find("longsword")->value("properties", OrderedJson::array()).size() == 1);

    REQUIRE(removeCustomFeature(doc, id, &srdItems()));
    const OrderedJson restored = recomputeDerived(doc, &srdItems()).derived;
    a = attackFor(restored, "longsword");
    REQUIRE(a);
    CHECK(a->value("ability", std::string()) == "str");
    CHECK(a->value("damageDice", std::string()) == "1d8");
    CHECK(a->value("bonus", 0) == strBonus);
}

TEST_CASE("two changes to one property apply in feature order and both are named", "[overlay]") {
    CharacterDocument doc = fighterWithLongsword();
    addCustomFeature(doc, changer("First", "spell", OrderedJson{{"id", "bless"}}, OrderedJson::array({change("range", "set", "60 feet")})), "player", 1,
                     &srdItems());
    addCustomFeature(doc, changer("Second", "spell", OrderedJson{{"all", true}}, OrderedJson::array({change("range", "set", "90 feet")})), "player", 2,
                     &srdItems());
    const OrderedJson after = spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity());
    CHECK(after.value("range", std::string()) == "90 feet");
    REQUIRE(after["changedBy"].size() == 2);
    CHECK(after["changedBy"][0] == "First");
    CHECK(after["changedBy"][1] == "Second");
}

TEST_CASE("a change outside the list is refused when written and never applied", "[overlay]") {
    const auto problems = recordChangeProblems(change("level", "set", "9"), "spell");
    REQUIRE_FALSE(problems.empty());
    CHECK(problems[0].find("range") != std::string::npos);   // says what can change
    CHECK_FALSE(recordChangeProblems(change("range", "add", "x"), "spell").empty());
    CHECK_FALSE(recordChangeProblems(change("components", "remove", "Q"), "spell").empty());
    CHECK_FALSE(recordChangeProblems(change("damageDice", "set", "lots"), "weapon").empty());
    CHECK_FALSE(recordChangeProblems(change("attackBonus", "add", "1-2"), "weapon").empty());
    CHECK_FALSE(recordChangeProblems(change("range", "set", ""), "spell").empty());
    CHECK(recordChangeProblems(change("range", "set", "60 feet"), "spell").empty());

    // compiled, a change that is not allowed is dropped
    CharacterDocument doc = fighterWithLongsword();
    addCustomFeature(doc, changer("Bad", "spell", OrderedJson{{"id", "bless"}}, OrderedJson::array({change("level", "set", "9")})), "player", 1, &srdItems());
    CHECK_FALSE(spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity()).contains("changedBy"));
}

TEST_CASE("a trait that changes nothing compiles as before", "[overlay]") {
    CharacterDocument doc = fighterWithLongsword();
    OrderedJson t = newDraftTrait("Plain", "t1");
    t["effectKind"] = "stat_bonus";
    const std::string id = addCustomFeature(doc, t, "player", 1, &srdItems());
    for (const auto& f : doc.entity()["features"]) {
        if (f.value("id", std::string()) == id) CHECK_FALSE(f.contains("recordChanges"));
    }
}

TEST_CASE("a change applies only while its feature's own effects would", "[overlay][review]") {
    CharacterDocument doc = fighterWithLongsword();
    const std::string id = addCustomFeature(
        doc, changer("Far Blessing", "spell", OrderedJson{{"id", "bless"}}, OrderedJson::array({change("range", "set", "60 feet")})), "player", 1, &srdItems());
    REQUIRE(spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity()).value("range", std::string()) == "60 feet");
    auto feature = [&]() -> OrderedJson& {
        for (auto& f : doc.entity()["features"])
            if (f.value("id", std::string()) == id) return f;
        FAIL("no feature");
        return doc.entity();
    };
    feature()["isActive"] = false;   // switched off
    CHECK(spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity()).value("range", std::string()) == "30 feet");
    feature()["isActive"] = true;
    doc.entity()["suspensions"] = OrderedJson::array({OrderedJson{{"featureId", id}, {"until", 99}}});   // suspended for now
    CHECK(spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity()).value("range", std::string()) == "30 feet");
    doc.entity().erase("suspensions");
    feature()["source"] = OrderedJson{{"kind", "race"}, {"refId", "human"}};
    feature()["level"] = 5;   // a species feature of a later level
    CHECK(spellDetail("bless", "dnd5e-2014", srdItems(), &doc.entity()).value("range", std::string()) == "30 feet");
}

TEST_CASE("a weapon card says which feature changed the weapon", "[overlay][review]") {
    CharacterDocument doc = fighterWithLongsword();
    addCustomFeature(doc, changer("Flame Blade", "weapon", OrderedJson{{"id", "longsword"}}, OrderedJson::array({change("attackBonus", "add", "1")})), "player",
                     1, &srdItems());
    bool found = false;
    for (const auto& c : generateActionCards(doc, &srdItems()).cards) {
        if (c.value("isWeaponAttack", false) && c.value("name", std::string()) == "Longsword") {
            found = true;
            CHECK(c.value("layer2", std::string()).find("changed by Flame Blade") != std::string::npos);
        }
    }
    CHECK(found);
    CHECK_FALSE(recordChangeProblems(change("properties", "add", "+3"), "weapon").empty());
}
