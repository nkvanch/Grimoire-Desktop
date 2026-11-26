// CRE-05: browsing a spell list. A spell shown in full (its detail), what a list can be narrowed by (its facets), and the narrowing itself (the filter). The figures
// are the SRD's, written out apart from the code.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/SpellBrowse.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using namespace grimoire;

namespace {

using testsupport::srdItems;

const std::vector<std::string> kSome = {"light", "bless", "fireball", "detect_magic", "magic_missile", "hold_person", "not-a-spell"};

std::set<std::string> idsOf(const std::vector<std::string>& v) { return std::set<std::string>(v.begin(), v.end()); }

}   // namespace

TEST_CASE("a spell's detail is told in full", "[spells][browse][cre-05]") {
    const OrderedJson d = spellDetail("fireball", "dnd5e-2014", srdItems());
    REQUIRE(d.value("found", false));
    CHECK(d.value("name", std::string()) == "Fireball");
    CHECK(d.value("levelText", std::string()) == "3rd-level evocation");
    CHECK(d.value("castingTime", std::string()) == "1 action");
    CHECK(d.value("range", std::string()) == "150 feet");
    CHECK(d.value("components", std::string()) == "V, S, M");
    CHECK(d.value("duration", std::string()) == "Instantaneous");
    CHECK_FALSE(d.value("concentration", true));
    CHECK_FALSE(d.value("ritual", true));
    CHECK(d.value("classes", std::string()) == "Sorcerer, Wizard");
    CHECK(d.value("description", std::string()).find("bright streak") != std::string::npos);
    CHECK(d.value("upcast", std::string()).find("1d6") != std::string::npos);
}

TEST_CASE("a cantrip, a ritual and a concentration spell say so, and the 2024 material is named", "[spells][browse][cre-05]") {
    CHECK(spellDetail("light", "dnd5e-2014", srdItems()).value("levelText", std::string()) == "Evocation cantrip");
    const OrderedJson detect = spellDetail("detect_magic", "dnd5e-2014", srdItems());
    CHECK(detect.value("ritual", false));
    CHECK(detect.value("concentration", false));
    CHECK(detect.value("tags", std::string()) == "Ritual, Concentration");
    CHECK(spellDetail("fireball", "dnd5e-2014", srdItems()).value("tags", std::string()).empty());
    // the 2024 record carries the material, which the components then spell out; its classes lose the ruleset suffix
    const OrderedJson f24 = spellDetail("fireball", "dnd5e-2024", srdItems());
    REQUIRE(f24.value("found", false));
    CHECK(f24.value("components", std::string()) == "V, S, M (a ball of bat guano and sulfur)");
    CHECK(f24.value("classes", std::string()) == "Sorcerer, Wizard");
}

TEST_CASE("a spell that is not there is found false and nothing else", "[spells][browse][cre-05]") {
    const OrderedJson d = spellDetail("not-a-spell", "dnd5e-2014", srdItems());
    CHECK_FALSE(d.value("found", true));
    CHECK(d.value("name", std::string()).empty());
}

TEST_CASE("the facets of a list are the levels and schools it has, in order", "[spells][browse][cre-05]") {
    const OrderedJson f = spellFacets(kSome, "dnd5e-2014", srdItems());
    std::vector<std::string> levels, schools;
    for (const auto& l : f["levels"]) levels.push_back(l.value("label", std::string()));
    for (const auto& s : f["schools"]) schools.push_back(s.get<std::string>());
    CHECK(levels == std::vector<std::string>({"Cantrip", "1st", "2nd", "3rd"}));
    CHECK(f["levels"][0].value("value", -1) == 0);
    CHECK(f["levels"][3].value("value", -1) == 3);
    CHECK(schools ==
          std::vector<std::string>({"Divination", "Enchantment", "Evocation"}));   // light, bless, fireball and magic missile; hold person; detect magic
}

TEST_CASE("an empty filter keeps every spell there is, in order", "[spells][browse][cre-05]") {
    const auto kept = filterSpells(kSome, SpellFilter{}, "dnd5e-2014", srdItems());
    CHECK(kept ==
          std::vector<std::string>({"light", "bless", "fireball", "detect_magic", "magic_missile", "hold_person"}));   // the one that is not a spell is dropped
}

TEST_CASE("a filter narrows by name, level, school, concentration and ritual, and by all of them together", "[spells][browse][cre-05]") {
    SpellFilter f;
    f.text = "BALL";   // not case sensitive
    CHECK(filterSpells(kSome, f, "dnd5e-2014", srdItems()) == std::vector<std::string>({"fireball"}));

    f = SpellFilter{};
    f.levels = {0, 3};
    CHECK(idsOf(filterSpells(kSome, f, "dnd5e-2014", srdItems())) == std::set<std::string>({"light", "fireball"}));

    f = SpellFilter{};
    f.schools = {"Evocation"};
    CHECK(idsOf(filterSpells(kSome, f, "dnd5e-2014", srdItems())) == std::set<std::string>({"light", "fireball", "magic_missile"}));

    f = SpellFilter{};
    f.concentration = 1;
    CHECK(idsOf(filterSpells(kSome, f, "dnd5e-2014", srdItems())) == std::set<std::string>({"bless", "detect_magic", "hold_person"}));
    f.concentration = 0;
    CHECK(idsOf(filterSpells(kSome, f, "dnd5e-2014", srdItems())) == std::set<std::string>({"light", "fireball", "magic_missile"}));

    f = SpellFilter{};
    f.ritual = 1;
    CHECK(filterSpells(kSome, f, "dnd5e-2014", srdItems()) == std::vector<std::string>({"detect_magic"}));

    f = SpellFilter{};   // together: a first-level or higher evocation that needs no concentration
    f.schools = {"Evocation"};
    f.concentration = 0;
    f.levels = {1, 2, 3};
    CHECK(idsOf(filterSpells(kSome, f, "dnd5e-2014", srdItems())) == std::set<std::string>({"fireball", "magic_missile"}));

    f.text = "missile";
    CHECK(filterSpells(kSome, f, "dnd5e-2014", srdItems()) == std::vector<std::string>({"magic_missile"}));
    f.text = "nothing matches this";
    CHECK(filterSpells(kSome, f, "dnd5e-2014", srdItems()).empty());
}

// ── by class and by casting time ─────────────────────────────────────────────────────────────────────────────────────────────

namespace {
const std::vector<std::string> kTimes = {"light", "bless", "fireball", "healing_word", "shield", "counterspell", "identify"};
}

TEST_CASE("the casting times of a list are sorted into action, bonus action, reaction and longer", "[spells][browse][cre-05]") {
    const OrderedJson f = spellFacets(kTimes, "dnd5e-2014", srdItems());
    std::vector<std::string> times;
    for (const auto& t : f["castingTimes"]) times.push_back(t.get<std::string>());
    CHECK(times == std::vector<std::string>({"Action", "Bonus action", "Reaction", "Longer"}));

    SpellFilter filter;
    filter.castingTimes = {"Bonus action"};
    CHECK(filterSpells(kTimes, filter, "dnd5e-2014", srdItems()) == std::vector<std::string>({"healing_word"}));
    filter.castingTimes = {"Reaction"};   // a reaction with a trigger written after it is still a reaction
    CHECK(filterSpells(kTimes, filter, "dnd5e-2014", srdItems()) == std::vector<std::string>({"shield", "counterspell"}));
    filter.castingTimes = {"Longer"};
    CHECK(filterSpells(kTimes, filter, "dnd5e-2014", srdItems()) == std::vector<std::string>({"identify"}));
    filter.castingTimes = {"Action", "Longer"};   // any one of them
    CHECK(idsOf(filterSpells(kTimes, filter, "dnd5e-2014", srdItems())) == std::set<std::string>({"light", "bless", "fireball", "identify"}));
}

TEST_CASE("the same casting times are found in the 2024 wording", "[spells][browse][cre-05]") {
    SpellFilter filter;
    filter.castingTimes = {"Reaction"};
    CHECK(idsOf(filterSpells(kTimes, filter, "dnd5e-2024", srdItems())) == std::set<std::string>({"shield", "counterspell"}));
    filter.castingTimes = {"Bonus action"};
    CHECK(filterSpells(kTimes, filter, "dnd5e-2024", srdItems()) == std::vector<std::string>({"healing_word"}));
    filter.castingTimes = {"Action"};
    CHECK(idsOf(filterSpells(kTimes, filter, "dnd5e-2024", srdItems())) == std::set<std::string>({"light", "bless", "fireball"}));
}

TEST_CASE("a list is narrowed to the spells of a class, in either ruleset's naming", "[spells][browse][cre-05]") {
    const std::vector<std::string> ids = {"fireball", "bless", "magic_missile", "healing_word"};
    SpellFilter filter;
    filter.classId = "cleric";
    CHECK(idsOf(filterSpells(ids, filter, "dnd5e-2014", srdItems())) == std::set<std::string>({"bless", "healing_word"}));
    filter.classId = "wizard";
    CHECK(idsOf(filterSpells(ids, filter, "dnd5e-2014", srdItems())) == std::set<std::string>({"fireball", "magic_missile"}));
    // the 2024 records name their classes "wizard_2024"; the filter does not care which it is given
    filter.classId = "wizard";
    CHECK(idsOf(filterSpells(ids, filter, "dnd5e-2024", srdItems())) == std::set<std::string>({"fireball", "magic_missile"}));
    filter.classId = "wizard_2024";
    CHECK(idsOf(filterSpells(ids, filter, "dnd5e-2024", srdItems())) == std::set<std::string>({"fireball", "magic_missile"}));
    filter.classId = "barbarian";
    CHECK(filterSpells(ids, filter, "dnd5e-2014", srdItems()).empty());
}

TEST_CASE("the classes a list has are offered by name, once each", "[spells][browse][cre-05]") {
    const OrderedJson f = spellFacets({"fireball", "bless"}, "dnd5e-2014", srdItems());
    std::vector<std::string> labels, ids;
    for (const auto& c : f["classes"]) {
        labels.push_back(c.value("label", std::string()));
        ids.push_back(c.value("id", std::string()));
    }
    CHECK(labels == std::vector<std::string>({"Cleric", "Paladin", "Sorcerer", "Wizard"}));
    CHECK(ids == std::vector<std::string>({"cleric", "paladin", "sorcerer", "wizard"}));
    const OrderedJson f24 = spellFacets({"fireball", "bless"}, "dnd5e-2024", srdItems());
    std::vector<std::string> ids24;
    for (const auto& c : f24["classes"]) ids24.push_back(c.value("id", std::string()));
    CHECK(ids24 == ids);   // the same ids whichever ruleset names them
}

TEST_CASE("class, casting time and the rest narrow together", "[spells][browse][cre-05]") {
    SpellFilter filter;
    filter.classId = "wizard";
    filter.castingTimes = {"Reaction"};
    filter.levels = {3};
    CHECK(filterSpells(kTimes, filter, "dnd5e-2014", srdItems()) == std::vector<std::string>({"counterspell"}));
}
