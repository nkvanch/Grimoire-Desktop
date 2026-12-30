// MIG-018 steps 1 and 2 for D&D 5e (ADR-005): the operations are named with revisions, a character's lock is built from what is installed, kept in
// the character, and compared with what is installed later. The fingerprint cases at the end are the discipline that makes a revision mean something:
// a change in what a named operation does fails them until its revision is raised and the fingerprint renewed on purpose.
#include "tests/TestSupport.h"
#include "core/io/CanonicalJson.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/app/AppRulesets.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

using testsupport::rulesets;

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighter(int level = 1) {
    CharacterSpec spec;
    spec.id = "pin";
    spec.name = "Pin";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    spec.level = level;
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules());
    REQUIRE(made.character);
    return std::move(*made.character);
}

} // namespace

// ── step 1: the operations ────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("the D&D operations are named, in the ruleset's own namespace, and runnable at their current revision", "[pinning][dnd5e][mig018]") {
    const OperationRegistry registry = dnd5eOperations();
    CHECK(registry.all().size() >= 20);
    for (const auto& op : registry.all()) {
        INFO(op.id);
        CHECK(op.id.rfind("dnd5e.", 0) == 0);
        CHECK(op.current >= 1);
        CHECK(op.available.count(op.current) == 1);
        CHECK_FALSE(op.description.empty());
    }
    CHECK(registry.find("dnd5e.apply_damage") != nullptr);
    CHECK(registry.find("dnd5e.wild_shape_damage") != nullptr);
    CHECK(registry.find("dnd5e.ability_modifier") != nullptr);
}

TEST_CASE("the phone app has the same operations at the same revisions, so a character takes its steps in both", "[parity][pinning][dnd5e]") {
    // written by the phone app (parityExport.test.ts); a step one app has at a lower revision is refused there to a character of the other
    const auto phone = testsupport::readJsonFixture("parity/operations.json").get<std::map<std::string, int>>();
    std::map<std::string, int> desktop;
    for (const auto& info : dnd5eOperations().all()) desktop[info.id] = info.current;
    CHECK(desktop == phone);
}

TEST_CASE("the ruleset declarations carry a revision", "[pinning][dnd5e][mig018]") {
    CHECK(rulesets().find("dnd5e-2014")->revision == "1");
    CHECK(rulesets().find("dnd5e-2024")->revision == "1");
}

TEST_CASE("the catalog knows which packs it holds, with their versions", "[pinning][dnd5e][mig018]") {
    std::map<std::string, std::string> byId;
    for (const auto& p : srdItems().packs()) byId[p.id] = p.version;
    REQUIRE(byId.count("grimoire.srd.5.1") == 1);
    REQUIRE(byId.count("grimoire.srd.5.2.1") == 1);
    CHECK_FALSE(byId["grimoire.srd.5.1"].empty());
}

// ── step 2: the lock ──────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a lock is built from what is installed for the character's ruleset", "[pinning][dnd5e][mig018]") {
    const CharacterDocument doc = fighter();
    const DependencyLock lock = currentLockFor(doc.entity(), srdItems(), rulesets(), dnd5eOperations(), 1700000000);
    CHECK(lock.rulesetId == "dnd5e-2014");
    CHECK(lock.rulesetRevision == "1");
    CHECK(lock.lockedAt == 1700000000);
    CHECK(lock.content.count("pack:grimoire.srd.5.1") == 1);
    CHECK(lock.content.count("pack:grimoire.srd.5.2.1") == 0);   // the other edition's pack is not this character's
    CHECK(lock.operations.at("dnd5e.apply_damage") == kDamageReductionFirstRevision);   // the current revision of each
    CHECK(lock.operations.size() == dnd5eOperations().all().size());
}

TEST_CASE("creating a character does not pin it, so the phone app's creation stays the parity target", "[pinning][dnd5e][mig018]") {
    CHECK_FALSE(fighter().entity().contains("pins"));
}

TEST_CASE("a lock is kept in the character, read back, and survives saving", "[pinning][dnd5e][mig018]") {
    CharacterDocument doc = fighter();
    CHECK_FALSE(pinnedLockOf(doc.entity()).has_value());   // not pinned yet
    const DependencyLock lock = currentLockFor(doc.entity(), srdItems(), rulesets(), dnd5eOperations(), 42);
    attachLock(doc, lock);

    auto reparsed = CharacterDocument::parse(doc.serialize());
    REQUIRE(reparsed.ok());
    const auto read = pinnedLockOf(reparsed.document->entity());
    REQUIRE(read.has_value());
    CHECK(read->toJson() == lock.toJson());
}

TEST_CASE("a character pinned to what is installed has nothing to report; one that is not pinned has nothing either", "[pinning][dnd5e][mig018]") {
    CharacterDocument doc = fighter();
    CHECK(lockReport(doc.entity(), srdItems(), rulesets(), dnd5eOperations()).empty());   // not pinned
    attachLock(doc, currentLockFor(doc.entity(), srdItems(), rulesets(), dnd5eOperations(), 1));
    CHECK(lockReport(doc.entity(), srdItems(), rulesets(), dnd5eOperations()).empty());
}

TEST_CASE("a pack installed at another version, or no longer installed, is reported", "[pinning][dnd5e][mig018]") {
    CharacterDocument doc = fighter();
    DependencyLock lock = currentLockFor(doc.entity(), srdItems(), rulesets(), dnd5eOperations(), 1);
    lock.content["pack:grimoire.srd.5.1"] = "0.0.1";             // it was resolved against another version
    lock.content["pack:an-expansion"] = "2.0.0";                // and a pack that is not installed
    attachLock(doc, lock);
    const auto report = lockReport(doc.entity(), srdItems(), rulesets(), dnd5eOperations());
    REQUIRE(report.size() == 2);
    bool changed = false, missing = false;
    for (const auto& m : report) {
        changed = changed || (m.kind == LockMismatchKind::ContentChanged && m.key == "pack:grimoire.srd.5.1");
        missing = missing || (m.kind == LockMismatchKind::ContentMissing && m.key == "pack:an-expansion");
    }
    CHECK(changed);
    CHECK(missing);
}

TEST_CASE("editing a homebrew record the character uses is seen, and the sheet is not changed by it", "[pinning][dnd5e][mig018]") {
    ItemCatalog catalog = srdItems();
    catalog.setHomebrew("item", OrderedJson{{"id", "hb_blade"}, {"name", "Blade"}, {"rulesetId", "dnd5e-2014"}, {"category", "weapon"}});
    CharacterDocument doc = fighter();
    doc.entity()["inventory"]["carried"].push_back(
        OrderedJson{{"id", "inst1"}, {"itemId", "hb_blade"}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});

    const DependencyLock lock = currentLockFor(doc.entity(), catalog, rulesets(), dnd5eOperations(), 1);
    REQUIRE(lock.definitions.count("item:hb_blade") == 1);
    CHECK(lock.definitions.at("item:hb_blade").rfind("sha256:", 0) == 0);
    attachLock(doc, lock);
    CHECK(lockReport(doc.entity(), catalog, rulesets(), dnd5eOperations()).empty());

    const std::string before = doc.serialize();
    catalog.setHomebrew("item", OrderedJson{{"id", "hb_blade"}, {"name", "Blade, sharpened"}, {"rulesetId", "dnd5e-2014"}, {"category", "weapon"}});
    const auto report = lockReport(doc.entity(), catalog, rulesets(), dnd5eOperations());
    REQUIRE(report.size() == 1);
    CHECK(report[0].kind == LockMismatchKind::ContentChanged);
    CHECK(report[0].key == "item:hb_blade");
    CHECK(doc.serialize() == before);   // reporting never changes the character

    catalog.removeHomebrew("item", "hb_blade");
    const auto gone = lockReport(doc.entity(), catalog, rulesets(), dnd5eOperations());
    REQUIRE(gone.size() == 1);
    CHECK(gone[0].kind == LockMismatchKind::ContentMissing);
}

TEST_CASE("a character resolved with an operation revision this build cannot run reports it unavailable", "[pinning][dnd5e][mig018]") {
    CharacterDocument doc = fighter();
    DependencyLock lock = currentLockFor(doc.entity(), srdItems(), rulesets(), dnd5eOperations(), 1);
    lock.operations["dnd5e.apply_damage"] = 0;   // a revision that does not exist now
    attachLock(doc, lock);
    const auto report = lockReport(doc.entity(), srdItems(), rulesets(), dnd5eOperations());
    REQUIRE(report.size() == 1);
    CHECK(report[0].kind == LockMismatchKind::OperationUnavailable);
    CHECK(report[0].key == "dnd5e.apply_damage");
}

// ── MIG-018 step 4: the gate, for D&D 5e's operations ─────────────────────────────────────────────────────────────────────────────

TEST_CASE("the manual override operation is the one D&D operation done by hand, and it is never refused", "[pinning][gate][dnd5e][mig018]") {
    const OperationRegistry registry = dnd5eOperations();
    int manual = 0;
    for (const auto& op : registry.all()) {
        if (!op.automatic) ++manual;
    }
    CHECK(manual == 1);
    REQUIRE(registry.find("dnd5e.free_edit") != nullptr);
    CHECK_FALSE(registry.find("dnd5e.free_edit")->automatic);

    DependencyLock lock;
    lock.rulesetId = "dnd5e-2014";
    lock.operations["dnd5e.free_edit"] = 99;
    CHECK(checkOperations(lock, registry, {"dnd5e.free_edit"}).allowed);
}

TEST_CASE("every automatic D&D operation is refused when the character is pinned to a revision that does not exist, and allowed at the current one",
          "[pinning][gate][dnd5e][mig018]") {
    const OperationRegistry registry = dnd5eOperations();
    for (const auto& op : registry.all()) {
        if (!op.automatic) continue;
        INFO(op.id);
        DependencyLock lock;
        lock.rulesetId = "dnd5e-2014";
        lock.operations[op.id] = op.current;
        CHECK(checkOperations(lock, registry, {op.id}).allowed);
        lock.operations[op.id] = op.current + 1;   // a revision from a newer build than this one
        CHECK_FALSE(checkOperations(lock, registry, {op.id}).allowed);
        lock.operations[op.id] = 0;
        CHECK_FALSE(checkOperations(lock, registry, {op.id}).allowed);
    }
}

TEST_CASE("a D&D operation with an older revision the build still runs allows a character pinned to it", "[pinning][gate][dnd5e][mig018]") {
    OperationRegistry registry;
    OperationInfo damage;
    damage.id = "dnd5e.apply_damage";
    damage.current = 2;
    damage.available = {1, 2};   // revision 1 can still be run
    REQUIRE(registry.add(damage).has_value());
    DependencyLock lock;
    lock.rulesetId = "dnd5e-2014";
    lock.operations["dnd5e.apply_damage"] = 1;
    CHECK(checkOperations(lock, registry, {"dnd5e.apply_damage"}).allowed);
    lock.operations["dnd5e.apply_damage"] = 0;   // one that was dropped
    CHECK_FALSE(checkOperations(lock, registry, {"dnd5e.apply_damage"}).allowed);
}

TEST_CASE("a character made by this build can run every automatic operation of it", "[pinning][gate][dnd5e][mig018]") {
    CharacterDocument doc = fighter();
    attachLock(doc, currentLockFor(doc.entity(), srdItems(), rulesets(), dnd5eOperations(), 1));
    std::vector<std::string> all;
    for (const auto& op : dnd5eOperations().all()) all.push_back(op.id);
    CHECK(checkOperations(pinnedLockOf(doc.entity()), dnd5eOperations(), all).allowed);
}

TEST_CASE("a character from before pinning runs every operation, and checking never pins it", "[pinning][gate][dnd5e][mig018]") {
    const CharacterDocument doc = fighter();
    std::vector<std::string> all;
    for (const auto& op : dnd5eOperations().all()) all.push_back(op.id);
    CHECK(checkOperations(pinnedLockOf(doc.entity()), dnd5eOperations(), all).allowed);
    CHECK_FALSE(doc.entity().contains("pins"));
}
