// MIG-018 steps 1 and 2 (ADR-005, VER-001, VER-002): operations have stable identifiers and revisions; a character keeps a lock of the revisions it was
// resolved with; comparing the lock with what is installed says what differs and what can no longer run. Kernel cases on an invented game.
#include "core/state/DependencyLock.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

OperationRegistry starfallOperations() {
    OperationRegistry registry;
    OperationInfo shields;
    shields.id = "starfall.shield_damage";
    shields.current = 2;
    shields.available = {1, 2};   // revision 1 can still be run
    REQUIRE(registry.add(shields).has_value());
    OperationInfo jump;
    jump.id = "starfall.jump_drive";
    jump.current = 3;
    jump.available = {3};         // earlier revisions are gone
    REQUIRE(registry.add(jump).has_value());
    return registry;
}

DependencyLock lockOf(int shieldRevision, int jumpRevision) {
    DependencyLock lock;
    lock.rulesetId = "starfall-1";
    lock.rulesetRevision = "4";
    lock.content = {{"pack:starfall-core", "1.2.0"}, {"homebrew:ship:my_cutter", "sha256:aaa"}};
    lock.operations = {{"starfall.shield_damage", shieldRevision}, {"starfall.jump_drive", jumpRevision}};
    lock.lockedAt = 1700000000;
    return lock;
}

} // namespace

TEST_CASE("an operation is registered with an id and a revision that can be run", "[pinning][mig018]") {
    OperationRegistry registry;
    OperationInfo ok;
    ok.id = "starfall.scan";
    CHECK(registry.add(ok).has_value());
    CHECK_FALSE(registry.add(ok).has_value());   // never twice

    OperationInfo noId;
    CHECK_FALSE(registry.add(noId).has_value());
    OperationInfo zero;
    zero.id = "starfall.zero";
    zero.current = 0;
    CHECK_FALSE(registry.add(zero).has_value());
    OperationInfo unrunnable;
    unrunnable.id = "starfall.unrunnable";
    unrunnable.current = 3;
    unrunnable.available = {1, 2};   // the current revision must be one that can be run
    CHECK_FALSE(registry.add(unrunnable).has_value());

    REQUIRE(registry.find("starfall.scan") != nullptr);
    CHECK(registry.find("starfall.scan")->current == 1);
    CHECK(registry.find("nothing") == nullptr);
    CHECK(registry.all().size() == 1);
}

TEST_CASE("a lock is written and read back, keeping members it does not know", "[pinning][mig018]") {
    OrderedJson json = lockOf(2, 3).toJson();
    json["someFutureMember"] = OrderedJson{{"a", 1}};
    auto read = DependencyLock::fromJson(json);
    REQUIRE(read.has_value());
    CHECK(read->rulesetId == "starfall-1");
    CHECK(read->rulesetRevision == "4");
    CHECK(read->content.at("pack:starfall-core") == "1.2.0");
    CHECK(read->operations.at("starfall.jump_drive") == 3);
    CHECK(read->lockedAt == 1700000000);
    CHECK(read->toJson()["someFutureMember"]["a"] == 1);

    CHECK_FALSE(DependencyLock::fromJson(OrderedJson::parse("[]")).has_value());
    CHECK_FALSE(DependencyLock::fromJson(OrderedJson::parse(R"({"content": {}})")).has_value());                        // names no ruleset
    CHECK_FALSE(DependencyLock::fromJson(OrderedJson::parse(R"({"ruleset": {"id": "x"}, "content": {"a": 3}})")).has_value());
    CHECK_FALSE(DependencyLock::fromJson(OrderedJson::parse(R"({"ruleset": {"id": "x"}, "operations": {"a": "one"}})")).has_value());
}

TEST_CASE("a lock that matches what is installed has nothing to say", "[pinning][mig018]") {
    CHECK(compareLock(lockOf(2, 3), lockOf(2, 3), starfallOperations()).empty());
}

TEST_CASE("another revision of the ruleset is reported", "[pinning][mig018]") {
    DependencyLock now = lockOf(2, 3);
    now.rulesetRevision = "5";
    const auto found = compareLock(lockOf(2, 3), now, starfallOperations());
    REQUIRE(found.size() == 1);
    CHECK(found[0].kind == LockMismatchKind::RulesetChanged);
    CHECK(found[0].message.find("starfall-1 4") != std::string::npos);
    CHECK(found[0].message.find("starfall-1 5") != std::string::npos);
}

TEST_CASE("a package installed at another version, or an edited record, is a changed dependency", "[pinning][mig018]") {
    DependencyLock now = lockOf(2, 3);
    now.content["pack:starfall-core"] = "1.3.0";
    now.content["homebrew:ship:my_cutter"] = "sha256:bbb";
    const auto found = compareLock(lockOf(2, 3), now, starfallOperations());
    REQUIRE(found.size() == 2);
    for (const auto& m : found) CHECK(m.kind == LockMismatchKind::ContentChanged);
    for (const auto& m : found) {
        if (m.key == "pack:starfall-core") CHECK(m.installed == "1.3.0");
    }
}

TEST_CASE("content the character was resolved with that is no longer installed is reported missing", "[pinning][mig018]") {
    DependencyLock now = lockOf(2, 3);
    now.content.erase("pack:starfall-core");
    const auto found = compareLock(lockOf(2, 3), now, starfallOperations());
    REQUIRE(found.size() == 1);
    CHECK(found[0].kind == LockMismatchKind::ContentMissing);
    CHECK(found[0].key == "pack:starfall-core");
}

TEST_CASE("content installed now that the character never used is not a difference", "[pinning][mig018]") {
    DependencyLock now = lockOf(2, 3);
    now.content["pack:new-expansion"] = "1.0.0";
    CHECK(compareLock(lockOf(2, 3), now, starfallOperations()).empty());
}

TEST_CASE("an older operation revision the build can still run is not a difference, one it cannot is unavailable", "[pinning][mig018]") {
    // shield damage was resolved at revision 1, which this build still runs; the jump drive at revision 2, which it does not
    const auto found = compareLock(lockOf(1, 2), lockOf(2, 3), starfallOperations());
    REQUIRE(found.size() == 1);
    CHECK(found[0].kind == LockMismatchKind::OperationUnavailable);
    CHECK(found[0].key == "starfall.jump_drive");
    CHECK(found[0].pinned == "2");
    CHECK(found[0].installed == "3");
    CHECK(found[0].message.find("unavailable") != std::string::npos);
}

TEST_CASE("an operation that is not registered at all is unavailable", "[pinning][mig018]") {
    DependencyLock pinned = lockOf(2, 3);
    pinned.operations["starfall.removed"] = 1;
    const auto found = compareLock(pinned, lockOf(2, 3), starfallOperations());
    REQUIRE(found.size() == 1);
    CHECK(found[0].kind == LockMismatchKind::OperationUnavailable);
    CHECK(found[0].installed.empty());
}
