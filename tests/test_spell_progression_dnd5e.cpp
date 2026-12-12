// CRE-05: what a spellcaster is offered to choose at every level, for both rulesets, checked against the class tables themselves.
//
// The tables below are written out here on purpose, apart from the rule under test: each is the "Cantrips Known" / "Spells Known" column of the SRD
// class table (2014 SRD 5.1), or the "Cantrips" / "Prepared Spells" column of the 2024 one (SRD 5.2.1). A class that prepares from its whole list
// (cleric, druid, and the 2014 paladin) picks no spells, only cantrips; the sheet prepares them.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/ruleset/dnd5e/SpellProgression.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <map>
#include <string>

using namespace grimoire;

namespace {

using testsupport::srdItems;

// the same packs as they were before they carried these choices (tests/fixtures/packs-before-spell-fix/README.md): what the fill is for
const ItemCatalog& srdWithGaps() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c;
        for (const char* file : {"packs-before-spell-fix/grimoire.srd.5.1.json", "packs-before-spell-fix/grimoire.srd.5.2.1.json"})
            c.addPack(OrderedJson::parse(testsupport::readFixture(file)));
        return c;
    }();
    return catalog;
}

using Totals = std::array<int, 20>;   // the total known at class level 1..20

struct CasterTable {
    Totals cantrips{};
    Totals spells{};
};

// ── 2014 (SRD 5.1) ───────────────────────────────────────────────────────────────────────────────────────────────────────────
const std::map<std::string, CasterTable>& table2014() {
    static const std::map<std::string, CasterTable> t = {
        {"bard", {{2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}, {4, 5, 6, 7, 8, 9, 10, 11, 12, 14, 15, 15, 16, 18, 19, 19, 20, 22, 22, 22}}},
        {"cleric", {{3, 3, 3, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5}, {}}},
        {"druid", {{2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}, {}}},
        {"paladin", {{}, {}}},
        {"ranger", {{}, {0, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11}}},
        {"sorcerer", {{4, 4, 4, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6}, {2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 12, 13, 13, 14, 14, 15, 15, 15, 15}}},
        {"warlock", {{2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}, {2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15}}},
        // the wizard's spellbook: six at the first level, two more at every level after
        {"wizard",
         {{3, 3, 3, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5}, {6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34, 36, 38, 40, 42, 44}}},
    };
    return t;
}

// ── 2024 (SRD 5.2.1) ─────────────────────────────────────────────────────────────────────────────────────────────────────────
const std::map<std::string, CasterTable>& table2024() {
    static const std::map<std::string, CasterTable> t = {
        {"bard_2024",
         {{2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}, {4, 5, 6, 7, 9, 10, 11, 12, 14, 15, 16, 16, 17, 17, 18, 18, 19, 20, 21, 22}}},
        {"cleric_2024", {{3, 3, 3, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5}, {}}},
        {"druid_2024", {{2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}, {}}},
        {"paladin_2024", {{}, {2, 3, 4, 5, 6, 6, 7, 7, 9, 9, 10, 10, 11, 11, 12, 12, 14, 14, 15, 15}}},
        {"ranger_2024", {{}, {2, 3, 4, 5, 6, 6, 7, 7, 9, 9, 10, 10, 11, 11, 12, 12, 14, 14, 15, 15}}},
        {"sorcerer_2024",
         {{4, 4, 4, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6}, {2, 4, 6, 7, 9, 10, 11, 12, 14, 15, 16, 16, 17, 17, 18, 18, 19, 20, 21, 22}}},
        {"warlock_2024",
         {{2, 2, 2, 3, 3, 3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4}, {2, 3, 4, 5, 6, 7, 8, 9, 10, 10, 11, 11, 12, 12, 13, 13, 14, 14, 15, 15}}},
        {"wizard_2024",
         {{3, 3, 3, 4, 4, 4, 4, 4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5}, {6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34, 36, 38, 40, 42, 44}}},
    };
    return t;
}

CharacterSpec specFor(const std::string& classId, const std::string& ruleset, int level) {
    const bool is2024 = ruleset == "dnd5e-2024";
    CharacterSpec s;
    s.id = "cre05-" + classId + "-" + std::to_string(level);
    s.name = "Probe";
    s.rulesetId = ruleset;
    s.classId = classId;
    s.raceId = is2024 ? "human_2024" : "human";
    s.backgroundId = is2024 ? "acolyte_2024" : "acolyte";
    s.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    s.level = level;
    return s;
}

struct Pending {
    int cantrips = 0;
    int spells = 0;
};

// what the character made at `level` still has to choose in spells (cantrips and the rest) from the class's own choices
Pending pendingSpellPicks(const std::string& classId, const std::string& ruleset, int level, const ItemCatalog& pack = srdItems(),
                          LevelRules rules = LevelRules{}) {
    const CreationResult made = createCharacter(specFor(classId, ruleset, level), testsupport::ids(), pack, rules);
    INFO(classId << " level " << level << ": " << made.error);
    REQUIRE(made.character.has_value());
    Pending p;
    const OrderedJson pending = describePendingChoices(*made.character, pack);
    for (const auto& c : pending) {
        if (c.value("kind", std::string()) != "spell") continue;
        if (c.value("forClassId", std::string()) != classId) continue;   // the class's own, not a species' or a feat's
        const std::string id = c.value("id", std::string());
        (id.find("cantrip") != std::string::npos ? p.cantrips : p.spells) += c.value("count", 0);
    }
    return p;
}

void checkTable(const std::map<std::string, CasterTable>& tables, const std::string& ruleset, const ItemCatalog& pack = srdItems(),
                LevelRules rules = LevelRules{}) {
    for (const auto& [classId, expected] : tables) {
        for (int level = 1; level <= 20; ++level) {
            const Pending got = pendingSpellPicks(classId, ruleset, level, pack, rules);
            INFO(ruleset << " " << classId << " level " << level);
            CHECK(got.cantrips == expected.cantrips[level - 1]);
            CHECK(got.spells == expected.spells[level - 1]);
        }
    }
}

} // namespace

TEST_CASE("every 2014 spellcaster is offered the cantrips and spells its class table gives, at every level", "[spells][cre-05]") {
    checkTable(table2014(), "dnd5e-2014");
}

TEST_CASE("every 2024 spellcaster is offered the cantrips and prepared spells its class table gives, at every level", "[spells][cre-05]") {
    checkTable(table2024(), "dnd5e-2024");
}

TEST_CASE("the shipped packs carry every choice themselves: the tables hold with the fill switched off", "[spells][cre-05]") {
    // The phone app's pack was corrected (docs/phone/PHONE_APP_SRD_SPELL_CHOICE_GAPS.md), so the ruleset's table of missing choices has nothing left to add.
    LevelRules none;
    none.fillSrdSpellGaps = false;
    checkTable(table2014(), "dnd5e-2014", srdItems(), none);
    checkTable(table2024(), "dnd5e-2024", srdItems(), none);
}

TEST_CASE("a pack that still has the gaps is filled from the ruleset's table, in both rulesets", "[spells][cre-05]") {
    // a pack made before the correction (a third party's, or an older install) is topped up; with the fill off it is short, as the phone app was
    checkTable(table2014(), "dnd5e-2014", srdWithGaps(), LevelRules{});
    checkTable(table2024(), "dnd5e-2024", srdWithGaps(), LevelRules{});
    LevelRules none;
    none.fillSrdSpellGaps = false;
    const Pending short20 = pendingSpellPicks("cleric", "dnd5e-2014", 20, srdWithGaps(), none);
    CHECK(short20.cantrips == 0);   // the gap is real in that pack: none of the cleric's cantrips are in it
}

TEST_CASE("a class that is not a caster is offered no spells", "[spells][cre-05]") {
    for (const char* classId : {"fighter", "rogue", "barbarian", "monk"}) {
        const Pending p = pendingSpellPicks(classId, "dnd5e-2014", 5);
        CHECK(p.cantrips == 0);
        CHECK(p.spells == 0);
    }
}

// ── the stop-gap itself: it fills a gap, and never overrides a record that has its own choice ────────────────────────────────

TEST_CASE("the SRD spell table gives a choice only where the class record gives none", "[spells][cre-05]") {
    // a level whose record already has a cantrip choice and a spells choice: nothing is added
    OrderedJson entry = OrderedJson::object();
    entry["choices"] = OrderedJson::array();
    entry["choices"].push_back(OrderedJson{{"id", "wizard_cantrips_4"}, {"kind", "spell"}, {"count", 1}});
    entry["choices"].push_back(OrderedJson{{"id", "wizard_spellbook_4"}, {"kind", "spell"}, {"count", 2}});
    CHECK(dnd5eMissingSpellChoices("wizard", 4, entry).empty());

    // the cantrip choice is missing: only that one is added, with the table's count
    entry["choices"].erase(0);
    const OrderedJson added = dnd5eMissingSpellChoices("wizard", 4, entry);
    REQUIRE(added.size() == 1);
    CHECK(added[0].value("id", std::string()) == "wizard_cantrips_4");
    CHECK(added[0].value("kind", std::string()) == "spell");
    CHECK(added[0].value("count", 0) == 1);
    CHECK(added[0].value("resolved", true) == false);

    // an empty level 3 for a wizard gains only the spellbook's two spells (the cantrips do not grow until the fourth level)
    const OrderedJson third = dnd5eMissingSpellChoices("wizard", 3, OrderedJson::object());
    REQUIRE(third.size() == 1);
    CHECK(third[0].value("id", std::string()) == "wizard_spellbook_3");
    CHECK(third[0].value("count", 0) == 2);

    // a class the table does not cover, a 2024 class, and a level that gains nothing: nothing
    CHECK(dnd5eMissingSpellChoices("fighter", 4, OrderedJson::object()).empty());
    CHECK(dnd5eMissingSpellChoices("wizard_2024", 4, OrderedJson::object()).empty());
    CHECK(dnd5eMissingSpellChoices("cleric", 2, OrderedJson::object()).empty());   // cleric: cantrips at 1, 4 and 10 only
}

// ── a character pinned to the earlier revision of level_up goes on as it was (ADR-005) ─────────────────────────────────────────

namespace {

int cantripsWaiting(const CharacterDocument& doc) {
    int n = 0;
    for (const auto& c : describePendingChoices(doc, srdWithGaps())) {
        if (c.value("kind", std::string()) == "spell" && c.value("forClassId", std::string()) == "cleric" &&
            c.value("id", std::string()).find("cantrip") != std::string::npos)
            n += c.value("count", 0);
    }
    return n;
}

// a cleric made without the spell gaps filled (as before this revision), resolved of every spell choice, then pinned or not, and taken to level 4
int cantripsAtFourth(std::optional<int> pinnedLevelUpRevision) {
    LevelRules before;
    before.fillSrdSpellGaps = false;
    CreationResult made = createCharacter(specFor("cleric", "dnd5e-2014", 3), testsupport::ids(), srdWithGaps(), before);
    REQUIRE(made.character.has_value());
    if (pinnedLevelUpRevision) {
        DependencyLock lock;
        lock.rulesetId = "dnd5e-2014";
        lock.operations["dnd5e.level_up"] = *pinnedLevelUpRevision;
        attachLock(*made.character, lock);
    }
    const EffectiveRules effective = resolveEffectiveRules(made.character->entity(), {}, "fixed");
    const LevelRules rules = levelRulesFor(made.character->entity(), effective);
    REQUIRE(levelUpClass(*made.character, testsupport::ids(), "cleric", srdWithGaps(), rules, std::nullopt).done);
    return cantripsWaiting(*made.character);
}

}   // namespace

TEST_CASE("the revision of level_up a character is pinned to decides whether the SRD spell choices are filled in", "[spells][cre-05][mig018]") {
    const OperationRegistry registry = dnd5eOperations();
    const OperationInfo* levelUp = registry.find("dnd5e.level_up");
    REQUIRE(levelUp != nullptr);
    CHECK(levelUp->current == kSoleCasterOwnTableRevision);   // later revisions keep what the earlier ones added
    CHECK(levelUp->available.count(1) == 1);   // the earlier behavior can still be run, so a pinned character is not locked out of levelling
    CHECK(levelUp->available.count(kSpellGapFillRevision) == 1);

    // not pinned, or pinned to the current revision: a cleric's fourth level asks for its fourth cantrip
    CHECK(cantripsAtFourth(std::nullopt) == 1);
    CHECK(cantripsAtFourth(kSpellGapFillRevision) == 1);
    // pinned to the first revision: it goes on without, exactly as it did when it was pinned
    CHECK(cantripsAtFourth(1) == 0);
}

TEST_CASE("a character pinned to the earlier revision is not refused for it", "[spells][cre-05][mig018]") {
    const OperationRegistry registry = dnd5eOperations();
    DependencyLock pinned;
    pinned.rulesetId = "dnd5e-2014";
    pinned.operations["dnd5e.level_up"] = 1;
    pinned.operations["dnd5e.character_creation"] = 1;
    const OperationCheck check = checkOperations(pinned, registry, {"dnd5e.level_up"});
    CHECK(check.allowed);
    CHECK(check.problems.empty());
}

TEST_CASE("a subclass's own bonus cantrip does not hide the class's missing cantrips", "[spells][cre-05]") {
    // a domain that gives a cantrip choice of its own at the fourth level, the level the cleric's own table adds a cantrip
    ItemCatalog catalog = srdWithGaps();
    OrderedJson domain = *srdWithGaps().findSubclass("cleric", "life_domain");
    domain["id"] = "bonus_cantrip_domain";
    domain["name"] = "Bonus Cantrip Domain";
    bool added = false;
    for (auto& entry : domain["entries"]) {
        if (entry.value("level", 0) != 4) continue;
        if (!entry.contains("choices") || !entry["choices"].is_array()) entry["choices"] = OrderedJson::array();
        entry["choices"].push_back(OrderedJson{{"id", "domain_bonus_cantrip"},
                                               {"prompt", "Choose a bonus cantrip."},
                                               {"kind", "spell"},
                                               {"count", 1},
                                               {"pool", "all"},
                                               {"grants", OrderedJson::array()},
                                               {"required", true},
                                               {"resolved", false}});
        added = true;
    }
    if (!added)
        domain["entries"].push_back(OrderedJson{{"level", 4},
                                                {"hpDie", 8},
                                                {"grants", OrderedJson::array()},
                                                {"choices", OrderedJson::array({OrderedJson{{"id", "domain_bonus_cantrip"},
                                                                                            {"prompt", "Choose a bonus cantrip."},
                                                                                            {"kind", "spell"},
                                                                                            {"count", 1},
                                                                                            {"pool", "all"},
                                                                                            {"grants", OrderedJson::array()},
                                                                                            {"required", true},
                                                                                            {"resolved", false}}})}});
    catalog.setHomebrew("subclass", domain);

    CharacterSpec spec = specFor("cleric", "dnd5e-2014", 3);
    spec.subclassId = "bonus_cantrip_domain";
    CreationResult made = createCharacter(spec, testsupport::ids(), catalog, LevelRules{});
    REQUIRE(made.character.has_value());
    REQUIRE(
        levelUpClass(*made.character, testsupport::ids(), "cleric", catalog, LevelRules{}, std::nullopt).done);   // the fourth level, with the domain merged in
    int cantrips = 0;
    for (const auto& c : describePendingChoices(*made.character, catalog)) {
        if (c.value("kind", std::string()) == "spell" && c.value("id", std::string()).find("cantrip") != std::string::npos) cantrips += c.value("count", 0);
    }
    CHECK(cantrips == 5);   // the class's three at the first level, its fourth at the fourth, and the domain's own
}
