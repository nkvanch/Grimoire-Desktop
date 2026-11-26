// MIG-018 steps 3 and 4 (ADR-005, VER-001..VER-003), the parts that are true of any game: definitions are stored by what they say and never change; a
// lock names the exact revision of each definition; a pinned operation revision is checked where steps are run. Kernel cases on an invented game.
#include "tests/TestSupport.h"
#include "core/io/CanonicalJson.h"
#include "core/state/DependencyLock.h"
#include "core/state/RevisionStore.h"
#include "core/state/StateService.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

OperationRegistry starfall() {
    OperationRegistry registry;
    OperationInfo shields;
    shields.id = "starfall.shield_damage";
    shields.current = 2;
    shields.available = {1, 2};
    REQUIRE(registry.add(shields).has_value());
    OperationInfo jump;
    jump.id = "starfall.jump_drive";
    jump.current = 3;
    jump.available = {3};
    REQUIRE(registry.add(jump).has_value());
    OperationInfo manual;
    manual.id = "starfall.free_edit";
    manual.automatic = false;   // done by hand: never refused
    manual.available = {1};
    REQUIRE(registry.add(manual).has_value());
    return registry;
}

DependencyLock lockedAt(int shields, int jump) {
    DependencyLock lock;
    lock.rulesetId = "starfall-1";
    lock.operations = {{"starfall.shield_damage", shields}, {"starfall.jump_drive", jump}, {"starfall.free_edit", 1}};
    return lock;
}

std::string textOf(const char* name, int hull) { return canonicalJson(OrderedJson{{"id", "cutter"}, {"name", name}, {"hull", hull}}); }

} // namespace

// ── the store ───────────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a revision is stored under the hash of what it says", "[revisions][mig018]") {
    MemoryRevisionStore store;
    const std::string text = textOf("Cutter", 4);
    const std::string key = store.put(text);
    CHECK(key == revisionKeyOf(text));
    CHECK(key.rfind("sha256:", 0) == 0);
    CHECK(key.size() == 7 + 64);

    const RevisionLookup found = store.get(key);
    CHECK(found.status == RevisionStatus::Found);
    CHECK(found.text == text);
}

TEST_CASE("storing the same revision again changes nothing, and another text is another revision", "[revisions][mig018]") {
    MemoryRevisionStore store;
    const std::string a = textOf("Cutter", 4);
    const std::string b = textOf("Cutter", 5);
    const std::string keyA = store.put(a);
    CHECK(store.put(a) == keyA);
    const std::string keyB = store.put(b);
    CHECK(keyA != keyB);
    CHECK(store.size() == 2);
    // updating a definition keeps the earlier revision
    CHECK(store.get(keyA).status == RevisionStatus::Found);
    CHECK(store.get(keyA).text == a);
    CHECK(store.get(keyB).text == b);
}

TEST_CASE("a revision that is not there is missing, not an empty definition", "[revisions][mig018]") {
    MemoryRevisionStore store;
    const RevisionLookup lookup = store.get(revisionKeyOf("never stored"));
    CHECK(lookup.status == RevisionStatus::Missing);
    CHECK(lookup.text.empty());
    CHECK_FALSE(lookup.message.empty());
}

TEST_CASE("a revision whose text no longer matches its hash is invalid and its text is not handed out", "[revisions][mig018]") {
    MemoryRevisionStore store;
    const std::string key = store.put(textOf("Cutter", 4));
    store.corruptForTest(key, textOf("Cutter", 9));   // a damaged or edited store
    const RevisionLookup lookup = store.get(key);
    CHECK(lookup.status == RevisionStatus::Invalid);
    CHECK(lookup.text.empty());
    CHECK(lookup.message.find("does not match") != std::string::npos);
}

TEST_CASE("a malformed revision key is invalid, however it is spelled", "[revisions][mig018]") {
    MemoryRevisionStore store;
    for (const char* key : {"", "sha256:", "sha256:xyz", "md5:00000000000000000000000000000000", "sha256:ABCDEF", "cutter"}) {
        INFO(key);
        CHECK(store.get(key).status == RevisionStatus::Invalid);
    }
}

TEST_CASE("a key is exactly sha256: and 64 lowercase hex characters", "[revisions][mig018]") {
    CHECK(isRevisionKey(revisionKeyOf("x")));
    CHECK_FALSE(isRevisionKey("sha256:" + std::string(63, 'a')));
    CHECK_FALSE(isRevisionKey("sha256:" + std::string(64, 'A')));
    CHECK_FALSE(isRevisionKey("sha256:" + std::string(64, 'g')));
    CHECK(isRevisionKey("sha256:" + std::string(64, 'a')));
}

// ── the lock names definitions ──────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a lock names the revision of each definition, and writes it back with what it does not know", "[revisions][mig018]") {
    DependencyLock lock = lockedAt(2, 3);
    lock.definitions = {{"ship:cutter", revisionKeyOf(textOf("Cutter", 4))}};
    OrderedJson json = lock.toJson();
    json["someFutureMember"] = 7;
    const auto read = DependencyLock::fromJson(json);
    REQUIRE(read.has_value());
    CHECK(read->definitions.at("ship:cutter") == lock.definitions.at("ship:cutter"));
    CHECK(read->toJson()["someFutureMember"] == 7);
    CHECK(read->toJson()["definitions"]["ship:cutter"] == lock.definitions.at("ship:cutter"));

    CHECK_FALSE(DependencyLock::fromJson(OrderedJson::parse(R"({"ruleset": {"id": "x"}, "definitions": {"a:b": 3}})")).has_value());
    CHECK_FALSE(DependencyLock::fromJson(OrderedJson::parse(R"({"ruleset": {"id": "x"}, "definitions": []})")).has_value());
}

TEST_CASE("a lock from before definitions were named loads, and writes no definitions member", "[revisions][mig018]") {
    const DependencyLock lock = lockedAt(2, 3);
    CHECK_FALSE(lock.toJson().contains("definitions"));   // an old lock is byte for byte what it was
    const auto read = DependencyLock::fromJson(lock.toJson());
    REQUIRE(read.has_value());
    CHECK(read->definitions.empty());
}

TEST_CASE("an edited definition is a changed one and a removed one is missing", "[revisions][mig018]") {
    DependencyLock pinned = lockedAt(2, 3);
    pinned.definitions = {{"ship:cutter", revisionKeyOf(textOf("Cutter", 4))}, {"ship:tug", revisionKeyOf(textOf("Tug", 1))}};
    DependencyLock now = pinned;
    now.definitions["ship:cutter"] = revisionKeyOf(textOf("Cutter", 5));
    now.definitions.erase("ship:tug");
    now.definitions["ship:barge"] = revisionKeyOf(textOf("Barge", 2));   // new content the character does not use is not a difference

    const auto found = compareLock(pinned, now, starfall());
    REQUIRE(found.size() == 2);
    bool changed = false, missing = false;
    for (const auto& m : found) {
        changed = changed || (m.kind == LockMismatchKind::ContentChanged && m.key == "ship:cutter");
        missing = missing || (m.kind == LockMismatchKind::ContentMissing && m.key == "ship:tug");
    }
    CHECK(changed);
    CHECK(missing);
}

// ── step 4: the gate ────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("an operation pinned to the current revision may run", "[gate][mig018]") {
    const auto check = checkOperations(lockedAt(2, 3), starfall(), {"starfall.shield_damage", "starfall.jump_drive"});
    CHECK(check.allowed);
    CHECK(check.problems.empty());
}

TEST_CASE("an operation pinned to an older revision this build still runs may run", "[gate][mig018]") {
    const auto check = checkOperations(lockedAt(1, 3), starfall(), {"starfall.shield_damage"});
    CHECK(check.allowed);
}

TEST_CASE("an operation pinned to a revision this build cannot run is refused, with the reason", "[gate][mig018]") {
    const auto check = checkOperations(lockedAt(2, 2), starfall(), {"starfall.jump_drive"});
    CHECK_FALSE(check.allowed);
    REQUIRE(check.problems.size() == 1);
    CHECK(check.problems[0].kind == LockMismatchKind::OperationUnavailable);
    CHECK(check.problems[0].key == "starfall.jump_drive");
    CHECK(check.message.find("starfall.jump_drive") != std::string::npos);
    CHECK(check.message.find("revision 2") != std::string::npos);
    CHECK(check.message.find("by hand") != std::string::npos);   // says what can still be done
}

TEST_CASE("one unavailable operation among several refuses the step and names only that one", "[gate][mig018]") {
    const auto check = checkOperations(lockedAt(1, 2), starfall(), {"starfall.shield_damage", "starfall.jump_drive"});
    CHECK_FALSE(check.allowed);
    REQUIRE(check.problems.size() == 1);
    CHECK(check.problems[0].key == "starfall.jump_drive");
}

TEST_CASE("a character that was never pinned runs the current revision", "[gate][mig018]") {
    const auto check = checkOperations(std::nullopt, starfall(), {"starfall.shield_damage", "starfall.jump_drive"});
    CHECK(check.allowed);
}

TEST_CASE("an operation the lock does not mention runs the current revision", "[gate][mig018]") {
    DependencyLock lock = lockedAt(2, 3);
    lock.operations.erase("starfall.jump_drive");   // added after the character was pinned
    CHECK(checkOperations(lock, starfall(), {"starfall.jump_drive"}).allowed);
}

TEST_CASE("an operation done by hand is never refused", "[gate][mig018]") {
    DependencyLock lock = lockedAt(2, 3);
    lock.operations["starfall.free_edit"] = 99;
    CHECK(checkOperations(lock, starfall(), {"starfall.free_edit"}).allowed);
}

TEST_CASE("a step that names no operation is a manual one and is not checked", "[gate][mig018]") {
    CHECK(checkOperations(lockedAt(2, 2), starfall(), {}).allowed);
}

TEST_CASE("an operation this build does not know at all is refused rather than guessed at", "[gate][mig018]") {
    const auto check = checkOperations(lockedAt(2, 3), starfall(), {"starfall.nothing"});
    CHECK_FALSE(check.allowed);
    REQUIRE(check.problems.size() == 1);
    CHECK(check.problems[0].kind == LockMismatchKind::OperationUnavailable);
}

TEST_CASE("the state service asks the gate before running a step, and the document stays as it was when it says no", "[gate][mig018]") {
    state::StateService service;
    service.setGate([](const CharacterDocument&, const std::vector<std::string>& operations) -> std::string {
        for (const auto& id : operations) {
            if (id == "starfall.jump_drive") return "Cannot jump automatically.";
        }
        return std::string();
    });
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    const std::string before = doc.serialize();
    bool ran = false;
    const auto op = [&](CharacterDocument& working) {
        ran = true;
        working.entity()["name"] = "B";
        return state::OperationResult{true, std::string()};
    };

    const auto refused = service.run(doc, "Jump", "other", op, {"starfall.jump_drive"});
    CHECK(refused.refused);
    CHECK_FALSE(refused.committed);
    CHECK(refused.note == "Cannot jump automatically.");
    CHECK_FALSE(ran);                      // the operation was not run at all
    CHECK(doc.serialize() == before);
    CHECK_FALSE(service.canUndo());        // and left no step behind

    const auto allowed = service.run(doc, "Shield", "other", op, {"starfall.shield_damage"});
    CHECK(allowed.committed);
    CHECK(ran);
    const auto manual = service.run(doc, "Note", "other", [](CharacterDocument& working) {   // no operations named: a manual step
        working.entity()["name"] = "C";
        return state::OperationResult{true, std::string()};
    });
    CHECK(manual.committed);
}

TEST_CASE("a finalizer runs on the working copy after a step succeeded, and is part of the same step", "[revisions][mig018]") {
    state::StateService service;
    service.addFinalizer([](CharacterDocument& working) { working.entity()["finalized"] = true; });
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;

    const auto result = service.run(doc, "Rename", "other", [](CharacterDocument& working) {
        working.entity()["name"] = "B";
        return state::OperationResult{true, std::string()};
    });
    REQUIRE(result.committed);
    CHECK(doc.entity()["finalized"] == true);
    REQUIRE(service.undo(doc));
    CHECK_FALSE(doc.entity().contains("finalized"));   // undone together with the step

    // a step that said no is not finalized
    CharacterDocument other = *parsed.document;
    const auto no = service.run(other, "Refuse", "other", [](CharacterDocument&) { return state::OperationResult{false, "no"}; });
    CHECK(no.refused);
    CHECK_FALSE(other.entity().contains("finalized"));
}
