// CRE-05: how many spells a class that prepares may prepare. The 2014 classes: the casting ability's modifier plus the class level (the paladin's half), at least
// one; the 2024 classes: the Prepared Spells column of the class table. The figures here are written out apart from the rule, from the SRD tables.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/ruleset/dnd5e/rules/PreparedSpells.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <set>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument made(const std::string& classId, int level, bool is2024 = false, std::map<std::string, int> stats = {}, std::vector<ExtraClass> extra = {}) {
    CharacterSpec s;
    s.id = "prep-" + classId;
    s.name = "Prepared";
    s.rulesetId = is2024 ? "dnd5e-2024" : "dnd5e-2014";
    s.classId = classId;
    s.raceId = is2024 ? "human_2024" : "human";   // the 2014 human adds one to every score; the 2024 does not
    s.backgroundId = is2024 ? "acolyte_2024" : "acolyte";
    s.stats = stats.empty() ? std::map<std::string, int>{{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}} : stats;
    s.level = level;
    s.extraClasses = extra;
    CreationResult r = createCharacter(s, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

int limitOf(const CharacterDocument& doc, const std::string& classId) {
    for (const auto& a : preparedAllowances(doc, srdItems()))
        if (a.classId == classId) return a.limit;
    return -1;
}

// the Prepared Spells column of the 2024 class table by class level: the cleric's and the druid's, and the wizard's own, which runs ahead of
// theirs from the 14th level (found 2026-11-18: the desktop gave the wizard the cleric's column)
const int kTable2024[20] = {4, 5, 6, 7, 9, 10, 11, 12, 14, 15, 16, 16, 17, 17, 18, 18, 19, 20, 21, 22};
const int kWizardTable2024[20] = {4, 5, 6, 7, 9, 10, 11, 12, 14, 15, 16, 16, 17, 18, 19, 21, 22, 23, 24, 25};

}   // namespace

TEST_CASE("a 2014 cleric, druid and wizard may prepare their ability modifier plus their level", "[spells][prepared][cre-05]") {
    // the 2014 human adds one to every score: Wisdom 16 (+3), Intelligence 14 (+2)
    for (int level : {1, 5, 11, 20}) {
        INFO("level " << level);
        CHECK(limitOf(made("cleric", level), "cleric") == 3 + level);
        CHECK(limitOf(made("druid", level), "druid") == 3 + level);
        CHECK(limitOf(made("wizard", level), "wizard") == 2 + level);
    }
}

TEST_CASE("a 2014 paladin prepares its Charisma modifier plus half its level, once it casts at all", "[spells][prepared][cre-05]") {
    // Charisma 12 (+1)
    CHECK(limitOf(made("paladin", 1), "paladin") == 0);   // a paladin has no spells at the first level
    CHECK(limitOf(made("paladin", 2), "paladin") == 1 + 1);
    CHECK(limitOf(made("paladin", 5), "paladin") == 1 + 2);
    CHECK(limitOf(made("paladin", 11), "paladin") == 1 + 5);
    CHECK(limitOf(made("paladin", 20), "paladin") == 1 + 10);
}

TEST_CASE("a class that prepares may always prepare at least one spell", "[spells][prepared][cre-05]") {
    // Wisdom 6 (+0 with the human's one, a score of 7 is -2): the sum is under one, and one it is
    const std::map<std::string, int> weak = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 3}, {"cha", 11}};
    CHECK(limitOf(made("cleric", 1, false, weak), "cleric") == 1);   // Wisdom 4 (-3) + 1 is -2
}

TEST_CASE("a 2024 cleric, druid and wizard prepare what the class table gives, whatever their scores", "[spells][prepared][cre-05]") {
    for (int level : {1, 5, 11, 14, 16, 20}) {
        INFO("level " << level);
        CHECK(limitOf(made("cleric_2024", level, true), "cleric_2024") == kTable2024[level - 1]);
        CHECK(limitOf(made("druid_2024", level, true), "druid_2024") == kTable2024[level - 1]);
        CHECK(limitOf(made("wizard_2024", level, true), "wizard_2024") == kWizardTable2024[level - 1]);
    }
    const std::map<std::string, int> weak = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 3}, {"cha", 11}};
    CHECK(limitOf(made("cleric_2024", 5, true, weak), "cleric_2024") == 9);
}

TEST_CASE("a class that knows its spells has no number to prepare", "[spells][prepared][cre-05]") {
    // the known casters, the non-casters, and the 2024 classes whose prepared spells the pack asks for as choices
    for (const char* cls : {"fighter", "rogue", "barbarian", "monk", "bard", "sorcerer", "warlock", "ranger"}) {
        INFO(cls);
        CHECK(preparedAllowances(made(cls, 5), srdItems()).empty());
    }
    for (const char* cls : {"bard_2024", "sorcerer_2024", "warlock_2024", "paladin_2024", "ranger_2024"}) {
        INFO(cls);
        CHECK(preparedAllowances(made(cls, 5, true), srdItems()).empty());
    }
}

TEST_CASE("a character with two classes that prepare has an allowance for each, by its own class level", "[spells][prepared][cre-05]") {
    const CharacterDocument doc = made("cleric", 3, false, {}, {{"wizard", 2, ""}});
    const auto allowances = preparedAllowances(doc, srdItems());
    REQUIRE(allowances.size() == 2);
    CHECK(allowances[0].classId == "cleric");
    CHECK(allowances[0].limit == 3 + 3);   // Wisdom +3, class level 3
    CHECK(allowances[1].classId == "wizard");
    CHECK(allowances[1].limit == 2 + 2);   // Intelligence +2, class level 2
    CHECK(allowances[0].policy == "full_list_prepared");
    CHECK(allowances[1].policy == "spellbook_prepared");
}

// ── what may be prepared, what is prepared, and preparing from the class list ────────────────────────────────────────────

namespace {

std::set<std::string> idsOf(const OrderedJson& options) {
    std::set<std::string> out;
    for (const auto& o : options) out.insert(o.value("id", std::string()));
    return out;
}

// spells learned into a wizard's spellbook, as the class's own spell choices give them
void learn(CharacterDocument& doc, const std::vector<std::string>& ids) {
    for (const auto& id : ids) {
        grantEntitlement(doc.entity(),
                         OrderedJson{{"kind", "spell_access"}, {"key", id}, {"sourceKind", "class"}, {"sourceId", "wizard"}, {"choiceId", "learned"}},
                         &srdItems());
    }
    reconcileEntity(doc, &srdItems());
}

int spellLevel(const std::string& id) {
    const OrderedJson* spell = srdItems().findSpell(id, "dnd5e-2014");
    return spell ? spell->value("level", -1) : -1;
}

}   // namespace

TEST_CASE("a class's list offers the leveled spells of its list that the character can cast", "[spells][prepared][cre-05]") {
    const CharacterDocument first = made("cleric", 1);
    const auto level1 = idsOf(classPreparableSpells(first, "cleric", srdItems()));
    CHECK(level1.count("bless") == 1);
    CHECK(level1.count("cure_wounds") == 1);
    CHECK(level1.count("guiding_bolt") == 1);
    CHECK(level1.count("sacred_flame") == 0);   // a cantrip is not prepared
    CHECK(level1.count("fireball") == 0);   // not on a cleric's list
    CHECK(level1.count("magic_missile") == 0);   // not on a cleric's list
    for (const auto& id : level1) CHECK(spellLevel(id) == 1);   // nothing above the slots it has
    CHECK(level1.size() == 15);

    const CharacterDocument fifth = made("cleric", 5);   // third-level slots
    const auto level5 = idsOf(classPreparableSpells(fifth, "cleric", srdItems()));
    int highest = 0;
    for (const auto& id : level5) highest = std::max(highest, spellLevel(id));
    CHECK(highest == 3);
    CHECK(level5.size() > level1.size());
    CHECK(level5.count("sacred_flame") == 0);
}

TEST_CASE("a wizard prepares from its spellbook, at the levels its slots reach", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("wizard", 5);   // third-level slots
    CHECK(classPreparableSpells(doc, "wizard", srdItems()).empty());   // an empty book offers nothing
    learn(doc, {"magic_missile", "fireball", "cone_of_cold"});   // a fifth-level spell is in the book but out of reach
    const auto offered = idsOf(classPreparableSpells(doc, "wizard", srdItems()));
    CHECK(offered == std::set<std::string>({"magic_missile", "fireball"}));
    // not the whole wizard list: a spell the wizard has not learned is not offered
    CHECK(offered.count("shield") == 0);
}

TEST_CASE("what is prepared is counted against what may be, leaving out spells a subclass always prepares", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("cleric", 3);
    PreparedStatus status = preparedStatus(doc, srdItems());
    CHECK(status.applies);
    CHECK(status.limit == 6);
    CHECK(status.prepared == 0);

    // two chosen, and one the subclass always prepares (a domain spell)
    OrderedJson& sc = doc.entity()["spellcasting"];
    sc["prepared"] = OrderedJson::array({"bless", "cure_wounds", "guiding_bolt"});
    doc.entity()["entitlements"] =
        OrderedJson::array({OrderedJson{{"kind", "spell_access"}, {"key", "guiding_bolt"}, {"sourceKind", "subclass"}, {"sourceId", "life_domain"}}});
    status = preparedStatus(doc, srdItems());
    CHECK(status.prepared == 2);
    CHECK(status.limit == 6);

    // a fighter has nothing to prepare
    const PreparedStatus none = preparedStatus(made("fighter", 5), srdItems());
    CHECK_FALSE(none.applies);
    CHECK(none.limit == 0);
}

TEST_CASE("spells are prepared from the class list, up to the allowance, and again replace the earlier choice", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("cleric", 1);   // may prepare 4
    const ChoiceResult r = setPreparedFromClassList(doc, "cleric", {"bless", "cure_wounds", "guiding_bolt"}, srdItems());
    INFO(r.note);
    CHECK(r.done);
    CHECK(preparedStatus(doc, srdItems()).prepared == 3);
    // they are prepared and the character has access to them
    std::set<std::string> prepared;
    for (const auto& id : doc.entity()["spellcasting"]["prepared"]) prepared.insert(id.get<std::string>());
    CHECK(prepared == std::set<std::string>({"bless", "cure_wounds", "guiding_bolt"}));
    int access = 0;
    for (const auto& e : doc.entity()["entitlements"])
        if (e.value("kind", std::string()) == "spell_access" && (e.value("key", std::string()) == "bless" || e.value("key", std::string()) == "cure_wounds"))
            ++access;
    CHECK(access == 2);

    // a new choice replaces the old: only what is named is prepared from the list now
    REQUIRE(setPreparedFromClassList(doc, "cleric", {"bless", "shield_of_faith"}, srdItems()).done);
    prepared.clear();
    for (const auto& id : doc.entity()["spellcasting"]["prepared"]) prepared.insert(id.get<std::string>());
    CHECK(prepared == std::set<std::string>({"bless", "shield_of_faith"}));
    // none at all is allowed: nothing prepared, and the same call again changes nothing
    REQUIRE(setPreparedFromClassList(doc, "cleric", {}, srdItems()).done);
    CHECK(doc.entity()["spellcasting"]["prepared"].empty());
    CHECK_FALSE(setPreparedFromClassList(doc, "cleric", {}, srdItems()).done);
}

TEST_CASE("preparing from the class list refuses what the class cannot do", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("cleric", 1);   // may prepare 4, and cast first-level spells
    auto refused = [&](const std::string& classId, std::vector<std::string> ids) {
        const ChoiceResult r = setPreparedFromClassList(doc, classId, ids, srdItems());
        return !r.done ? r.note : std::string();
    };
    CHECK(refused("cleric", {"bless", "cure_wounds", "guiding_bolt", "shield_of_faith", "command"}).find("4") !=
          std::string::npos);   // five is over the allowance, unless overruled
    CHECK_FALSE(refused("cleric", {"fireball"}).empty());   // not on the list
    CHECK_FALSE(refused("cleric", {"sacred_flame"}).empty());   // a cantrip
    CHECK_FALSE(refused("cleric", {"bless", "bless"}).empty());   // the same twice
    CHECK_FALSE(refused("cleric", {"not-a-spell"}).empty());
    CHECK_FALSE(refused("fighter", {"bless"}).empty());   // a class that does not prepare
    CHECK_FALSE(refused("wizard", {"magic_missile"}).empty());   // a class the character does not have
    CHECK(doc.entity()["spellcasting"]["prepared"].empty());   // nothing was done by any refusal
}

// the person's decision (2026-11-15, as the phone app's "Prepare anyway?"): more than the allowance is a stop the table may go past, not a wall
TEST_CASE("more spells than the allowance are refused naming the limit, and prepared when the limit is overruled", "[spells][prepared][cre-05][overrule]") {
    CharacterDocument doc = made("cleric", 1);   // may prepare 4
    const std::vector<std::string> five = {"bless", "cure_wounds", "guiding_bolt", "shield_of_faith", "command"};
    const ChoiceResult refused = setPreparedFromClassList(doc, "cleric", five, srdItems());
    REQUIRE_FALSE(refused.done);
    REQUIRE(refused.blockedBy.size() == 1);
    CHECK(refused.blockedBy[0].id == restriction::kPreparedLimit);
    CHECK(doc.entity()["spellcasting"]["prepared"].empty());

    const ChoiceResult anyway = setPreparedFromClassList(doc, "cleric", five, srdItems(), mechanics::OverruleSet::of({restriction::kPreparedLimit}));
    INFO(anyway.note);
    REQUIRE(anyway.done);
    CHECK(preparedStatus(doc, srdItems()).prepared == 5);
    REQUIRE(anyway.overruled.size() == 1);
    CHECK(anyway.overruled[0].id == restriction::kPreparedLimit);
}

TEST_CASE("each class of a character with two preparing classes prepares from its own list", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("cleric", 3, false, {}, {{"wizard", 2, ""}});
    learn(doc, {"magic_missile"});
    REQUIRE(setPreparedFromClassList(doc, "cleric", {"bless", "cure_wounds"}, srdItems()).done);
    REQUIRE(setPreparedFromClassList(doc, "wizard", {"magic_missile"}, srdItems()).done);
    // the second does not undo the first
    std::set<std::string> prepared;
    for (const auto& id : doc.entity()["spellcasting"]["prepared"]) prepared.insert(id.get<std::string>());
    CHECK(prepared == std::set<std::string>({"bless", "cure_wounds", "magic_missile"}));
    // and a spell of the other class's list is refused
    CHECK_FALSE(setPreparedFromClassList(doc, "wizard", {"bless"}, srdItems()).done);
    // a wizard's choice replaces only what was prepared from the spellbook: the cleric's stay
    learn(doc, {"shield"});
    REQUIRE(setPreparedFromClassList(doc, "wizard", {"shield"}, srdItems()).done);
    prepared.clear();
    for (const auto& id : doc.entity()["spellcasting"]["prepared"]) prepared.insert(id.get<std::string>());
    CHECK(prepared == std::set<std::string>({"bless", "cure_wounds", "shield"}));
}

TEST_CASE("the picker lists what a class may prepare with what it has prepared marked, so a choice can be changed", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("cleric", 3);
    auto rows = classPreparePicker(doc, "cleric", srdItems());
    REQUIRE(rows.is_array());
    REQUIRE_FALSE(rows.empty());
    for (const auto& r : rows) CHECK_FALSE(r.value("chosen", true));   // nothing is prepared from the list yet
    // the first level comes before the second, and a name comes before a later one inside a level
    int lastLevel = 0;
    std::string lastName;
    for (const auto& r : rows) {
        const int level = spellLevel(r.value("id", std::string()));
        CHECK(level >= lastLevel);
        if (level == lastLevel) CHECK(r.value("label", std::string()) >= lastName);
        lastLevel = level;
        lastName = r.value("label", std::string());
    }
    REQUIRE(setPreparedFromClassList(doc, "cleric", {"bless", "cure_wounds"}, srdItems()).done);
    rows = classPreparePicker(doc, "cleric", srdItems());
    std::set<std::string> chosen, all;
    for (const auto& r : rows) {
        all.insert(r.value("id", std::string()));
        if (r.value("chosen", false)) chosen.insert(r.value("id", std::string()));
    }
    CHECK(chosen == std::set<std::string>({"bless", "cure_wounds"}));   // still on the list, so they can be swapped out
    CHECK(all.count("bless") == 1);
    CHECK(all.count("guiding_bolt") == 1);
    // a row is the same whether chosen or not: it has a name and a level to show
    for (const auto& r : rows) {
        CHECK_FALSE(r.value("label", std::string()).empty());
        CHECK_FALSE(r.value("detail", std::string()).empty());
    }
}

TEST_CASE("a wizard's picker is its spellbook, with what it has prepared marked", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("wizard", 5);
    CHECK(classPreparePicker(doc, "wizard", srdItems()).empty());
    learn(doc, {"magic_missile", "fireball", "shield"});
    REQUIRE(setPreparedFromClassList(doc, "wizard", {"fireball"}, srdItems()).done);
    std::set<std::string> chosen, all;
    for (const auto& r : classPreparePicker(doc, "wizard", srdItems())) {
        all.insert(r.value("id", std::string()));
        if (r.value("chosen", false)) chosen.insert(r.value("id", std::string()));
    }
    CHECK(all == std::set<std::string>({"magic_missile", "fireball", "shield"}));
    CHECK(chosen == std::set<std::string>({"fireball"}));
}

TEST_CASE("the classes that may be prepared for are listed with their allowance and what is prepared from each", "[spells][prepared][cre-05]") {
    CharacterDocument doc = made("cleric", 3, false, {}, {{"wizard", 2, ""}});
    learn(doc, {"magic_missile"});
    REQUIRE(setPreparedFromClassList(doc, "cleric", {"bless", "cure_wounds"}, srdItems()).done);
    const auto rows = preparedClassRows(doc, srdItems());
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].value("classId", std::string()) == "cleric");
    CHECK(rows[0].value("limit", 0) == limitOf(doc, "cleric"));
    CHECK(rows[0].value("prepared", -1) == 2);
    CHECK(rows[0].value("fromList", false));
    CHECK(rows[1].value("classId", std::string()) == "wizard");
    CHECK(rows[1].value("prepared", -1) == 0);
    CHECK_FALSE(rows[1].value("fromList", true));   // the wizard prepares from its book
    CHECK_FALSE(rows[0].value("label", std::string()).empty());
}

// the column is the class record's own member (preparedSpellsByLevel, as the phone app since 6999aa7), so a class made at the table has one too
TEST_CASE("a class that carries its own prepared spells column is held to it, and one without falls back to modifier plus level",
          "[spells][prepared][cre-05]") {
    ItemCatalog catalog = srdItems();
    OrderedJson own = *catalog.findClass("cleric");
    own["preparedSpellsByLevel"] = OrderedJson::array({2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11});
    catalog.setHomebrew("class", own);
    const CharacterDocument doc = made("cleric", 5);
    int limit = -1;
    for (const auto& a : preparedAllowances(doc, catalog))
        if (a.classId == "cleric") limit = a.limit;
    CHECK(limit == 4);
    CHECK(limitOf(doc, "cleric") == 3 + 5);   // the shipped 2014 cleric has no column: Wisdom 16 (+3) plus its level
}
