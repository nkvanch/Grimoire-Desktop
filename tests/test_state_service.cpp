// MIG-017 (ADR-002): a state service runs a named operation on a working copy of the document, validates the result and commits it
// atomically, or leaves the document exactly as it was. Undo is a snapshot, and every commit comes with a summary of what changed.
// These cases use the service on an invented operation set; nothing here is D&D.
#include "tests/TestSupport.h"
#include "core/state/StateService.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using namespace grimoire::state;

namespace {

int hp(const CharacterDocument& doc) { return doc.entity()["resources"]["hp"].value("current", -1); }

StateService::Operation setHp(int value) {
    return [value](CharacterDocument& working) {
        working.entity()["resources"]["hp"]["current"] = value;
        return OperationResult{true, std::string()};
    };
}

} // namespace

TEST_CASE("an operation is run on a copy and committed as one step", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const int before = hp(doc);
    StateService service;

    const CommitResult result = service.run(doc, "Set hit points", "hp", setHp(before - 3));
    CHECK(result.committed);
    CHECK_FALSE(result.refused);
    CHECK(hp(doc) == before - 3);
    REQUIRE(service.history().size() == 1);
    CHECK(service.history()[0].name == "Set hit points");
    CHECK(service.history()[0].category == "hp");
}

TEST_CASE("an operation that refuses leaves the document exactly as it was, and no history", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const std::string before = doc.serialize();
    StateService service;

    const CommitResult result = service.run(doc, "Nothing doing", "other", [](CharacterDocument& working) {
        working.entity()["resources"]["hp"]["current"] = 999;   // changed on the copy before it refuses
        return OperationResult{false, "Not allowed."};
    });
    CHECK_FALSE(result.committed);
    CHECK(result.refused);
    CHECK(result.note == "Not allowed.");
    CHECK(doc.serialize() == before);
    CHECK(service.history().empty());
    CHECK_FALSE(service.canUndo());
}

TEST_CASE("an operation that throws leaves the document exactly as it was", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const std::string before = doc.serialize();
    StateService service;

    const CommitResult result = service.run(doc, "Breaks", "other", [](CharacterDocument& working) -> OperationResult {
        working.entity()["resources"]["hp"]["current"] = 1;
        throw std::runtime_error("half way");
    });
    CHECK(result.refused);
    CHECK(result.note.find("half way") != std::string::npos);
    CHECK(doc.serialize() == before);
    CHECK(service.history().empty());
}

TEST_CASE("a result that fails validation is not committed, and the problems are reported", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const std::string before = doc.serialize();
    StateService service([](const CharacterDocument& candidate) {
        std::vector<std::string> problems;
        if (candidate.entity()["resources"]["hp"].value("current", 0) < 0) problems.push_back("Hit points cannot be below zero.");
        return problems;
    });

    const CommitResult bad = service.run(doc, "Too far", "hp", setHp(-5));
    CHECK(bad.refused);
    CHECK_FALSE(bad.committed);
    REQUIRE(bad.problems.size() == 1);
    CHECK(bad.problems[0] == "Hit points cannot be below zero.");
    CHECK(doc.serialize() == before);

    CHECK(service.run(doc, "Fine", "hp", setHp(2)).committed);   // the same service still works
    CHECK(hp(doc) == 2);
}

TEST_CASE("a commit comes with a summary of what changed", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    StateService service;
    const CommitResult result = service.run(doc, "Edit", "other", [](CharacterDocument& working) {
        working.entity()["resources"]["hp"]["current"] = 1;                       // changed
        working.entity()["aNewMember"] = OrderedJson{{"general", "hello"}};       // added
        return OperationResult{true, std::string()};
    });
    REQUIRE(result.committed);
    CHECK(result.summary.changed >= 1);
    CHECK(result.summary.added >= 1);
    bool sawHp = false;
    for (const auto& path : result.summary.paths) sawHp = sawHp || path == "entity.resources.hp.current";
    CHECK(sawHp);
    CHECK(service.history()[0].summary.changed == result.summary.changed);   // the history keeps it
}

TEST_CASE("an operation that changes nothing is done but adds no step", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    StateService service;
    const CommitResult result = service.run(doc, "Same", "hp", setHp(hp(doc)));
    CHECK_FALSE(result.committed);
    CHECK_FALSE(result.refused);
    CHECK(service.history().empty());
}

TEST_CASE("undo and redo move through the snapshots, and a new step ends the redo line", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const int start = hp(doc);
    StateService service;
    REQUIRE(service.run(doc, "One", "hp", setHp(start - 1)).committed);
    REQUIRE(service.run(doc, "Two", "hp", setHp(start - 2)).committed);

    REQUIRE(service.canUndo());
    CHECK(service.undo(doc));
    CHECK(hp(doc) == start - 1);
    CHECK(service.undo(doc));
    CHECK(hp(doc) == start);
    CHECK_FALSE(service.canUndo());
    CHECK_FALSE(service.undo(doc));

    REQUIRE(service.canRedo());
    CHECK(service.redo(doc));
    CHECK(hp(doc) == start - 1);

    REQUIRE(service.run(doc, "Three", "hp", setHp(start - 7)).committed);
    CHECK_FALSE(service.canRedo());   // a new step ends the redo line
    CHECK(service.undo(doc));
    CHECK(hp(doc) == start - 1);
}

TEST_CASE("undo keeps only the most recent steps", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    StateService service(nullptr, 3);
    for (int i = 1; i <= 6; ++i) REQUIRE(service.run(doc, "Step", "hp", setHp(100 + i)).committed);
    int undone = 0;
    while (service.undo(doc)) ++undone;
    CHECK(undone == 3);
    CHECK(hp(doc) == 103);
}

TEST_CASE("a snapshot taken before an edit made elsewhere is undoable too", "[state][mig017]") {
    // the transition path: code that still changes the document itself asks for a step first, and the undo is the same one
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const int start = hp(doc);
    StateService service;
    service.snapshot(doc, "Edited in place", "other");
    doc.entity()["resources"]["hp"]["current"] = start - 4;
    CHECK(service.canUndo());
    CHECK(service.history().size() == 1);
    CHECK(service.undo(doc));
    CHECK(hp(doc) == start);
}

TEST_CASE("every step is announced to the recorder, so a timeline can be kept", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    StateService service;
    std::vector<std::string> recorded;
    service.setRecorder([&](const StateService::Entry& entry) { recorded.push_back(entry.name + "/" + entry.category); });
    service.snapshot(doc, "By hand", "other");
    REQUIRE(service.run(doc, "By service", "hp", setHp(hp(doc) - 1)).committed);
    service.run(doc, "Refused", "hp", [](CharacterDocument&) { return OperationResult{false, "no"}; });
    CHECK(recorded == std::vector<std::string>({"By hand/other", "By service/hp"}));   // a refusal is not a step
}

TEST_CASE("clearing the history forgets the steps", "[state][mig017]") {
    CharacterDocument doc = testsupport::loadCharacter("synthetic/choices-5e-fighter-L1.json");
    StateService service;
    REQUIRE(service.run(doc, "One", "hp", setHp(hp(doc) - 1)).committed);
    service.clear();
    CHECK_FALSE(service.canUndo());
    CHECK_FALSE(service.canRedo());
    CHECK(service.history().empty());
}

TEST_CASE("a summary is told on one line for a history", "[state][mig017]") {
    ChangeSummary summary;
    CHECK(describeChange(summary).empty());
    summary.changed = 2;
    summary.added = 1;
    summary.paths = {"entity.resources.hp.current", "entity.notes", "entity.a", "entity.b"};
    CHECK(describeChange(summary) == "2 changed, 1 added: resources.hp.current, notes, a");   // the first three, without "entity."
    ChangeSummary onlyRemoved;
    onlyRemoved.removed = 1;
    CHECK(describeChange(onlyRemoved) == "1 removed");
}
