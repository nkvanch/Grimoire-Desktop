// MIG-018 step 4, content half, for D&D 5e (ADR-005, VER-001): an automatic operation runs only when the pinned revisions of the content it reads can be
// had exactly. Nothing silently uses an installed definition in place of a pinned one that is gone; the operations that do not read it go on.
#include "tests/TestSupport.h"
#include "core/io/CanonicalJson.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/DefinitionRevisions.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/app/AppRulesets.h"
#include "core/state/RevisionStore.h"

#include <catch2/catch_test_macros.hpp>

using testsupport::rulesets;

using namespace grimoire;

namespace {

ItemCatalog installedCatalog() {
    ItemCatalog c;
    c.addPack(OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.1.json")));
    c.addPack(OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd.5.2.1.json")));
    return c;
}

OrderedJson blade(const char* name) { return OrderedJson{{"id", "hb_blade"}, {"name", name}, {"rulesetId", "dnd5e-2014"}, {"category", "weapon"}}; }

OrderedJson instance(const std::string& itemId) {
    return OrderedJson{{"id", "i_" + itemId}, {"itemId", itemId}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}};
}

CharacterDocument fighter(const ItemCatalog& catalog) {
    CharacterSpec spec;
    spec.id = "gate";
    spec.name = "Gate";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(spec, testsupport::ids(), catalog, LevelRules());
    REQUIRE(made.character);
    return std::move(*made.character);
}

// a fighter wielding a homebrew blade, pinned with its revisions kept
struct Armed {
    ItemCatalog installed = installedCatalog();
    CharacterDocument doc = [this] {
        installed.setHomebrew("item", blade("Blade"));
        CharacterDocument d = fighter(installed);
        d.entity()["inventory"]["equipped"].push_back(instance("hb_blade"));
        return d;
    }();
    MemoryRevisionStore archive;

    Armed() { attachLock(doc, currentLockFor(doc.entity(), installed, rulesets(), dnd5eOperations(), 1, &archive)); }
    void editBlade() { installed.setHomebrew("item", blade("Blade, sharpened")); }
    OperationCheck check(const std::vector<std::string>& ops, const RevisionStore& store) const {
        return checkOperationsFor(doc.entity(), dnd5eOperations(), ops, installed, store);
    }
    OperationCheck check(const std::vector<std::string>& ops) const { return check(ops, archive); }
};

const std::vector<std::string> kAllOperations = [] {
    std::vector<std::string> ids;
    for (const auto& op : dnd5eOperations().all()) ids.push_back(op.id);
    return ids;
}();

} // namespace

// ── a pinned revision that is kept runs, whatever is installed now ─────────────────────────────────────────────────────────────────

TEST_CASE("valid pinned revisions run even when newer versions are installed", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.editBlade();   // the person edited it afterwards
    const OperationCheck result = armed.check(kAllOperations);
    CHECK(result.allowed);
    CHECK(result.problems.empty());
}

TEST_CASE("an updated SRD class does not stop the operations that read it while its pinned revision is kept", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    OrderedJson updated = *armed.installed.findClass("fighter");
    updated["name"] = "Fighter, second printing";
    REQUIRE(armed.installed.pinRecord("class", "dnd5e-2014", "fighter", updated));
    CHECK(armed.check({"dnd5e.level_up", "dnd5e.long_rest"}).allowed);
}

// ── a revision that is gone stops the operations that read it, and only those ──────────────────────────────────────────────────

TEST_CASE("a missing weapon revision blocks the operations that read equipped items, naming the operation, the definition, the revision and the reason",
          "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.editBlade();
    const MemoryRevisionStore lost;
    for (const char* op : {"dnd5e.apply_damage", "dnd5e.damage_modifiers", "dnd5e.equipment", "dnd5e.derived_stats", "dnd5e.wild_shape_damage"}) {
        INFO(op);
        const OperationCheck result = armed.check({op}, lost);
        CHECK_FALSE(result.allowed);
        REQUIRE(result.problems.size() == 1);
        CHECK(result.problems[0].kind == LockMismatchKind::ContentUnavailable);
        CHECK(result.problems[0].operation == op);
        CHECK(result.problems[0].key == "item:hb_blade");
        CHECK(result.problems[0].pinned == revisionKeyOf(canonicalJson(blade("Blade"))));
        CHECK(result.message.find(op) != std::string::npos);
        CHECK(result.message.find("item:hb_blade") != std::string::npos);
        CHECK(result.message.find("not kept") != std::string::npos);
        CHECK(result.message.find(result.problems[0].pinned.substr(0, 19)) != std::string::npos);
    }
}

TEST_CASE("a missing weapon revision does not block a long rest, or anything else that does not read items", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.editBlade();
    const MemoryRevisionStore lost;
    for (const char* op : {"dnd5e.long_rest", "dnd5e.short_rest", "dnd5e.dawn_recharge", "dnd5e.apply_healing", "dnd5e.temp_hp", "dnd5e.death_saves",
                           "dnd5e.spell_slots", "dnd5e.conditions", "dnd5e.free_edit", "dnd5e.level_up", "dnd5e.ability_modifier", "dnd5e.proficiency_bonus"}) {
        INFO(op);
        CHECK(armed.check({op}, lost).allowed);
    }
}

TEST_CASE("an item that is carried but not worn does not stop what only reads what is worn", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    // move the blade from worn to carried
    armed.doc.entity()["inventory"]["equipped"] = OrderedJson::array();
    armed.doc.entity()["inventory"]["carried"].push_back(instance("hb_blade"));
    armed.editBlade();
    const MemoryRevisionStore lost;
    CHECK(armed.check({"dnd5e.apply_damage"}, lost).allowed);          // damage reads what is worn
    CHECK_FALSE(armed.check({"dnd5e.equipment"}, lost).allowed);        // equipping reads what is carried too
}

TEST_CASE("a missing class revision blocks the operations that read the class, and only those", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    OrderedJson updated = *armed.installed.findClass("fighter");
    updated["name"] = "Fighter, second printing";
    REQUIRE(armed.installed.pinRecord("class", "dnd5e-2014", "fighter", updated));
    const MemoryRevisionStore lost;
    for (const char* op : {"dnd5e.level_up", "dnd5e.long_rest", "dnd5e.short_rest", "dnd5e.apply_damage"}) {
        INFO(op);
        const OperationCheck result = armed.check({op}, lost);
        CHECK_FALSE(result.allowed);
        bool named = false;
        for (const auto& p : result.problems) named = named || p.key == "class:fighter";
        CHECK(named);
    }
    for (const char* op : {"dnd5e.apply_healing", "dnd5e.temp_hp", "dnd5e.spell_slots", "dnd5e.free_edit", "dnd5e.conditions"}) {
        INFO(op);
        CHECK(armed.check({op}, lost).allowed);
    }
}

TEST_CASE("a pinned revision that was damaged is refused like one that is gone, with its own reason", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.editBlade();
    const std::string key = revisionKeyOf(canonicalJson(blade("Blade")));
    armed.archive.corruptForTest(key, canonicalJson(blade("Blade, tampered")));
    const OperationCheck result = armed.check({"dnd5e.equipment"});
    CHECK_FALSE(result.allowed);
    CHECK(result.message.find("damaged") != std::string::npos);
}

TEST_CASE("a pinned item that was deleted and whose revision is gone cannot be resolved, and blocks what reads it", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.installed.removeHomebrew("item", "hb_blade");
    const MemoryRevisionStore lost;
    CHECK_FALSE(armed.check({"dnd5e.equipment"}, lost).allowed);
    CHECK(armed.check({"dnd5e.equipment"}).allowed);   // kept: the pinned revision stands in, and it is exact
}

// ── what the content names ──────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a spell a pinned class names is a dependency of the operations that read spells, when its revision is gone", "[content-gate][dnd5e][mig018]") {
    ItemCatalog installed = installedCatalog();
    OrderedJson klass = *installed.findClass("fighter");
    klass["id"] = "hb_caster";
    klass["levelFeatures"] = OrderedJson::array({OrderedJson{{"effectKind", "spell_grant"}, {"spellGrantCantripId", "firebolt"}}});
    installed.setHomebrew("class", klass);
    CharacterDocument doc = fighter(installed);
    doc.entity()["identity"]["classes"][0]["classId"] = "hb_caster";
    MemoryRevisionStore archive;
    attachLock(doc, currentLockFor(doc.entity(), installed, rulesets(), dnd5eOperations(), 1, &archive));
    REQUIRE(pinnedLockOf(doc.entity())->definitions.count("spell:firebolt") == 1);   // reached through the class

    OrderedJson changed = *installed.findSpell("firebolt", "dnd5e-2014");
    changed["name"] = "Firebolt, reworked";
    REQUIRE(installed.pinRecord("spell", "dnd5e-2014", "firebolt", changed));
    const MemoryRevisionStore lost;

    const OperationCheck levelUp = checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.level_up"}, installed, lost);
    CHECK_FALSE(levelUp.allowed);
    REQUIRE(levelUp.problems.size() == 1);
    CHECK(levelUp.problems[0].key == "spell:firebolt");   // two steps from the character: it never named the spell itself
    // the operations that read the class but not spells go on
    CHECK(checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.long_rest"}, installed, lost).allowed);
    // and with the revision kept it all runs
    CHECK(checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.level_up"}, installed, archive).allowed);
}

TEST_CASE("an item a pinned class names is not followed by an operation that reads items only as a character carries them", "[content-gate][dnd5e][mig018]") {
    ItemCatalog installed = installedCatalog();
    OrderedJson klass = *installed.findClass("fighter");
    klass["id"] = "hb_veteran";
    klass["startingEquipment"] = OrderedJson::array({"dagger"});   // the class names a dagger; this character does not carry one
    installed.setHomebrew("class", klass);
    CharacterDocument doc = fighter(installed);
    doc.entity()["identity"]["classes"][0]["classId"] = "hb_veteran";
    MemoryRevisionStore archive;
    attachLock(doc, currentLockFor(doc.entity(), installed, rulesets(), dnd5eOperations(), 1, &archive));
    REQUIRE(pinnedLockOf(doc.entity())->definitions.count("item:dagger") == 1);   // reached through the class, so it is pinned

    OrderedJson changed = *installed.find("dagger");
    changed["name"] = "Dagger, reforged";
    REQUIRE(installed.pinRecord("item", "dnd5e-2014", "dagger", changed));
    const MemoryRevisionStore lost;
    // nothing here reads the dagger as an item the character has: the class merely named it once
    CHECK(checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.long_rest"}, installed, lost).allowed);
    CHECK(checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.apply_damage"}, installed, lost).allowed);
    CHECK(checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.equipment"}, installed, lost).allowed);

    // but once the character carries it, equipping it reads it
    doc.entity()["inventory"]["carried"].push_back(instance("dagger"));
    CHECK_FALSE(checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.equipment"}, installed, lost).allowed);
    CHECK(checkOperationsFor(doc.entity(), dnd5eOperations(), {"dnd5e.apply_damage"}, installed, lost).allowed);   // not worn
}

// ── locks that cannot settle it ─────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("an item the character took on that its lock does not name blocks the operations that read it, and only those", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.installed.setHomebrew("item", OrderedJson{{"id", "hb_axe"}, {"name", "Axe"}, {"rulesetId", "dnd5e-2014"}, {"category", "weapon"}});
    armed.doc.entity()["inventory"]["equipped"].push_back(instance("hb_axe"));   // taken on without the lock being told
    const OperationCheck result = armed.check({"dnd5e.apply_damage"});
    CHECK_FALSE(result.allowed);
    REQUIRE(result.problems.size() == 1);
    CHECK(result.problems[0].key == "item:hb_axe");
    CHECK(result.message.find("does not name") != std::string::npos);
    CHECK(armed.check({"dnd5e.long_rest"}).allowed);
}

TEST_CASE("a lock from before definitions were named does not gate content, and a character never pinned does not either", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.editBlade();
    DependencyLock legacy = *pinnedLockOf(armed.doc.entity());
    legacy.definitions.clear();
    attachLock(armed.doc, legacy);
    const MemoryRevisionStore lost;
    CHECK(armed.check(kAllOperations, lost).allowed);

    armed.doc.entity().erase("pins");
    CHECK(armed.check(kAllOperations, lost).allowed);
}

TEST_CASE("a reference to content that exists nowhere has nothing to substitute and does not block", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.doc.entity()["inventory"]["carried"].push_back(instance("nothing_like_this"));
    CHECK(armed.check({"dnd5e.equipment"}).allowed);
}

TEST_CASE("checking never changes the character, its lock or the store", "[content-gate][dnd5e][mig018]") {
    Armed armed;
    armed.editBlade();
    const std::string before = armed.doc.serialize();
    const MemoryRevisionStore lost;
    (void)armed.check(kAllOperations, lost);
    CHECK(armed.doc.serialize() == before);
}

// ── what each operation reads ──────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("every read an operation declares is a kind of content a D&D character can be pinned to", "[content-gate][dnd5e][mig018]") {
    static const std::set<std::string> kinds = {"race", "subrace", "class", "subclass", "background", "spell", "item", "feat"};
    for (const auto& op : dnd5eOperations().all()) {
        for (const auto& read : op.reads) {
            INFO(op.id << " reads " << read);
            CHECK(kinds.count(read.substr(0, read.find('.'))) == 1);
        }
    }
}

TEST_CASE("an operation done by hand reads nothing, and the formulas read nothing", "[content-gate][dnd5e][mig018]") {
    const OperationRegistry registry = dnd5eOperations();
    for (const char* id : {"dnd5e.free_edit", "dnd5e.ability_modifier", "dnd5e.proficiency_bonus", "dnd5e.hit_point_gain", "dnd5e.point_buy"}) {
        INFO(id);
        CHECK(registry.find(id)->reads.empty());
    }
}

TEST_CASE("the operations that recompute a character from its features and items read both", "[content-gate][dnd5e][mig018]") {
    const OperationRegistry registry = dnd5eOperations();
    for (const char* id : {"dnd5e.derived_stats", "dnd5e.damage_modifiers", "dnd5e.apply_damage", "dnd5e.wild_shape_damage"}) {
        INFO(id);
        const auto& reads = registry.find(id)->reads;
        CHECK(reads.count("item.equipped") == 1);
        CHECK(reads.count("class") == 1);
        CHECK(reads.count("race") == 1);
    }
}
