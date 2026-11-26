// MIG-018 step 4, content half (ADR-005, VER-001): an automatic operation runs only when the pinned revisions of the content it reads can be had exactly.
// Kernel cases on an invented game: ships carry weapons and a hull names the weapons it mounts; nothing here is D&D.
#include "core/state/DependencyLock.h"

#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace grimoire;

namespace {

// the game's content: a key is "kind:id"; each has a pinned revision in the lock and a state, and names other content
struct Armory {
    std::map<std::string, ContentState> states;                 // by key; absent: Exact
    std::map<std::string, std::vector<std::string>> names;     // key -> keys it names
    std::vector<std::string> mounted;                           // what the ship carries, as roots of "weapon"
    std::vector<std::string> crew;                              // roots of "pilot"
    std::set<std::string> installedOnly;                        // keys the lock does not name but that are installed
    mutable int asked = 0;

    ContentProbe probe() const {
        ContentProbe p;
        p.roots = [this](const std::string& read) {
            if (read == "weapon") return mounted;
            if (read == "pilot") return crew;
            return std::vector<std::string>();
        };
        p.state = [this](const std::string& key, const std::string& revision) {
            ++asked;
            if (revision.empty()) return installedOnly.count(key) ? ContentState::NotPinned : ContentState::Absent;
            const auto it = states.find(key);
            return it == states.end() ? ContentState::Exact : it->second;
        };
        p.dependencies = [this](const std::string& key, const std::string&) {
            const auto it = names.find(key);
            return it == names.end() ? std::vector<std::string>() : it->second;
        };
        return p;
    }
};

OperationRegistry starfall() {
    OperationRegistry registry;
    OperationInfo fire;
    fire.id = "starfall.fire_weapons";
    fire.reads = {"weapon"};
    REQUIRE(registry.add(fire).has_value());
    OperationInfo rest;
    rest.id = "starfall.refuel";   // reads no content at all
    REQUIRE(registry.add(rest).has_value());
    OperationInfo launch;
    launch.id = "starfall.launch";
    launch.reads = {"pilot", "weapon"};
    REQUIRE(registry.add(launch).has_value());
    OperationInfo scan;
    scan.id = "starfall.scan";
    scan.reads = {"pilot"};
    REQUIRE(registry.add(scan).has_value());
    OperationInfo manual;
    manual.id = "starfall.override";
    manual.automatic = false;
    manual.reads = {"weapon"};
    REQUIRE(registry.add(manual).has_value());
    return registry;
}

std::string rev(char c) { return "sha256:" + std::string(64, c); }

DependencyLock pinned() {
    DependencyLock lock;
    lock.rulesetId = "starfall-1";
    lock.definitions = {
        {"weapon:laser", rev('a')}, {"weapon:torpedo", rev('b')}, {"pilot:ada", rev('c')}, {"module:targeting", rev('d')}, {"weapon:flare", rev('e')}};
    return lock;
}

OperationCheck check(const Armory& armory, const std::vector<std::string>& ops, const DependencyLock& lock = pinned()) {
    const ContentProbe probe = armory.probe();
    return checkOperations(lock, starfall(), ops, &probe);
}

} // namespace

TEST_CASE("an operation whose pinned content can all be had exactly runs", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser", "weapon:torpedo"};
    armory.crew = {"pilot:ada"};
    const auto result = check(armory, {"starfall.fire_weapons", "starfall.launch"});
    CHECK(result.allowed);
    CHECK(result.problems.empty());
}

TEST_CASE("a missing weapon revision blocks the operation that reads weapons, and names the operation, the definition, the revision and why",
          "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser", "weapon:torpedo"};
    armory.states["weapon:torpedo"] = ContentState::Missing;
    const auto result = check(armory, {"starfall.fire_weapons"});
    CHECK_FALSE(result.allowed);
    REQUIRE(result.problems.size() == 1);
    const LockMismatch& p = result.problems[0];
    CHECK(p.kind == LockMismatchKind::ContentUnavailable);
    CHECK(p.operation == "starfall.fire_weapons");
    CHECK(p.key == "weapon:torpedo");
    CHECK(p.pinned == rev('b'));
    CHECK(p.message.find("not kept") != std::string::npos);
    CHECK(result.message.find("starfall.fire_weapons") != std::string::npos);
    CHECK(result.message.find("weapon:torpedo") != std::string::npos);
    CHECK(result.message.find("sha256:bbbbbbbbbbbb") != std::string::npos);   // the expected revision, shortened
    CHECK(result.message.find("installed version") != std::string::npos);     // says it is not used in its place
    CHECK(result.message.find("by hand") != std::string::npos);
}

TEST_CASE("a missing weapon revision does not block an operation that reads no weapon", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Missing;
    CHECK(check(armory, {"starfall.refuel"}).allowed);
    CHECK(check(armory, {"starfall.scan"}).allowed);   // reads the pilot, who is fine
    CHECK_FALSE(check(armory, {"starfall.fire_weapons"}).allowed);
}

TEST_CASE("one step naming several operations is refused for the affected one only, and names only that", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Invalid;
    const auto result = check(armory, {"starfall.refuel", "starfall.fire_weapons"});
    CHECK_FALSE(result.allowed);
    REQUIRE(result.problems.size() == 1);
    CHECK(result.problems[0].operation == "starfall.fire_weapons");
    CHECK(result.message.find("damaged") != std::string::npos);
    CHECK(result.message.find("starfall.refuel") == std::string::npos);
}

TEST_CASE("a damaged or unavailable revision is told apart in the reason", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Missing;
    CHECK(check(armory, {"starfall.fire_weapons"}).problems[0].message.find("not kept") != std::string::npos);
    armory.states["weapon:laser"] = ContentState::Invalid;
    CHECK(check(armory, {"starfall.fire_weapons"}).problems[0].message.find("damaged") != std::string::npos);
}

TEST_CASE("content the operation reaches through what it names is checked too", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.names["weapon:laser"] = {"module:targeting"};   // the laser names a targeting module
    armory.names["module:targeting"] = {"weapon:flare"};   // which names a flare
    // the module is not a kind this operation reads, so it is not followed: the flare is reached only through it
    CHECK(check(armory, {"starfall.fire_weapons"}).allowed);
    armory.names["weapon:laser"] = {"weapon:flare"};
    armory.states["weapon:flare"] = ContentState::Missing;
    const auto result = check(armory, {"starfall.fire_weapons"});
    CHECK_FALSE(result.allowed);
    REQUIRE(result.problems.size() == 1);
    CHECK(result.problems[0].key == "weapon:flare");
}

TEST_CASE("a missing dependency two steps away is detected", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.names["weapon:laser"] = {"weapon:torpedo"};
    armory.names["weapon:torpedo"] = {"weapon:flare"};
    armory.states["weapon:flare"] = ContentState::Missing;
    const auto result = check(armory, {"starfall.fire_weapons"});
    CHECK_FALSE(result.allowed);
    REQUIRE(result.problems.size() == 1);
    CHECK(result.problems[0].key == "weapon:flare");
}

TEST_CASE("what a missing definition would have named cannot be read, so it is not followed", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Missing;
    armory.names["weapon:laser"] = {"weapon:torpedo"};
    armory.states["weapon:torpedo"] = ContentState::Missing;
    const auto result = check(armory, {"starfall.fire_weapons"});
    REQUIRE(result.problems.size() == 1);   // the laser; its dependencies are unknown, not guessed
    CHECK(result.problems[0].key == "weapon:laser");
}

TEST_CASE("a reference cycle in content does not hang the check", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.names["weapon:laser"] = {"weapon:torpedo"};
    armory.names["weapon:torpedo"] = {"weapon:laser"};
    CHECK(check(armory, {"starfall.fire_weapons"}).allowed);
}

TEST_CASE("content the character uses that its lock does not name is not assumed compatible", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser", "weapon:plasma"};   // plasma was never pinned
    armory.installedOnly = {"weapon:plasma"};
    const auto result = check(armory, {"starfall.fire_weapons"});
    CHECK_FALSE(result.allowed);
    REQUIRE(result.problems.size() == 1);
    CHECK(result.problems[0].key == "weapon:plasma");
    CHECK(result.problems[0].message.find("does not name") != std::string::npos);
}

TEST_CASE("a reference to content that exists nowhere has nothing to substitute, and is not a block", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:ghost"};   // not in the lock, not installed
    CHECK(check(armory, {"starfall.fire_weapons"}).allowed);
}

TEST_CASE("a lock that names no definitions at all is a legacy lock and does not gate content", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.installedOnly = {"weapon:laser"};
    DependencyLock legacy = pinned();
    legacy.definitions.clear();
    CHECK(check(armory, {"starfall.fire_weapons"}, legacy).allowed);
}

TEST_CASE("a character that was never pinned runs, and the content is not even looked at", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Missing;
    const ContentProbe probe = armory.probe();
    const auto result = checkOperations(std::nullopt, starfall(), {"starfall.fire_weapons"}, &probe);
    CHECK(result.allowed);
    CHECK(armory.asked == 0);
}

TEST_CASE("an operation done by hand is never blocked by content", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Missing;
    CHECK(check(armory, {"starfall.override"}).allowed);
}

TEST_CASE("a step that names no operation is manual and is not checked", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Missing;
    CHECK(check(armory, {}).allowed);
}

TEST_CASE("with no way to look at content the check is the revision check alone", "[content-gate][mig018]") {
    DependencyLock lock = pinned();
    lock.operations["starfall.fire_weapons"] = 1;
    CHECK(checkOperations(lock, starfall(), {"starfall.fire_weapons"}).allowed);
}

TEST_CASE("an operation revision problem and a content problem are both reported", "[content-gate][mig018]") {
    Armory armory;
    armory.mounted = {"weapon:laser"};
    armory.states["weapon:laser"] = ContentState::Missing;
    DependencyLock lock = pinned();
    lock.operations["starfall.launch"] = 9;   // a revision this build cannot run
    armory.crew = {"pilot:ada"};
    const auto result = check(armory, {"starfall.launch", "starfall.fire_weapons"}, lock);
    CHECK_FALSE(result.allowed);
    bool revision = false, content = false;
    for (const auto& p : result.problems) {
        revision = revision || p.kind == LockMismatchKind::OperationUnavailable;
        content = content || p.kind == LockMismatchKind::ContentUnavailable;
    }
    CHECK(revision);
    CHECK(content);
}

TEST_CASE("a read may qualify a kind: the qualifier narrows the character's roots, and what content names is followed only to a kind read without one",
          "[content-gate][mig018]") {
    Armory armory;
    armory.states["weapon:flare"] = ContentState::Missing;
    armory.states["weapon:torpedo"] = ContentState::Missing;
    armory.names["weapon:laser"] = {"weapon:flare"};
    ContentProbe probe = armory.probe();
    probe.roots = [](const std::string& read) {
        if (read == "weapon.mounted") return std::vector<std::string>{"weapon:laser"};
        if (read == "weapon") return std::vector<std::string>{"weapon:laser", "weapon:torpedo"};
        return std::vector<std::string>();
    };
    OperationRegistry registry;
    OperationInfo mounted;
    mounted.id = "starfall.fire_mounted";
    mounted.reads = {"weapon.mounted"};   // only the mounted ones; what they name is not followed
    REQUIRE(registry.add(mounted).has_value());
    OperationInfo all;
    all.id = "starfall.inventory";
    all.reads = {"weapon"};               // every weapon, and what they name
    REQUIRE(registry.add(all).has_value());

    CHECK(checkOperations(pinned(), registry, {"starfall.fire_mounted"}, &probe).allowed);   // the laser is fine; the flare is not followed
    const auto result = checkOperations(pinned(), registry, {"starfall.inventory"}, &probe);
    CHECK_FALSE(result.allowed);
    std::set<std::string> keys;
    for (const auto& p : result.problems) keys.insert(p.key);
    CHECK(keys == std::set<std::string>({"weapon:flare", "weapon:torpedo"}));
}
