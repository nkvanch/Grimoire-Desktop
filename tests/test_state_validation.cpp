// MIG-024 (ADR-009): a step is atomic, and it must also be valid. Two boundaries: kernel invariants (true of any document) and the ruleset's
// own constraints (here D&D 5e). A step may not leave a document with a problem it did not have before, but a document that already had
// a problem can still be edited in ways that do not make it worse.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/rules/StateRules.h"
#include "core/state/KernelInvariants.h"
#include "core/state/StateService.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;
using namespace grimoire::state;

namespace {

CharacterDocument wizard() {
    auto result = CharacterDocument::parse(testsupport::readFixture("characters/TEST-Wizard-5.json"));
    REQUIRE(result.ok());
    return *result.document;
}

StateService::Operation edit(const std::function<void(OrderedJson& entity)>& change) {
    return [change](CharacterDocument& working) {
        change(working.entity());
        return OperationResult{true, std::string()};
    };
}

// the service as the application builds it
StateService full() {
    StateService service;
    installStateValidation(service);
    return service;
}

bool refusedFor(const CommitResult& r, const std::string& needle) {
    if (!r.refused) return false;
    for (const auto& p : r.problems) {
        if (p.find(needle) != std::string::npos) return true;
    }
    return false;
}

} // namespace

// ── the service's rule: a step may not add a problem ──────────────────────────────────────────────────────────────────────────

TEST_CASE("a step that adds a problem is refused; one that leaves the problems as they were is kept", "[state][validation][mig024]") {
    CharacterDocument doc = wizard();
    StateService service;
    service.addStateValidator([](const CharacterDocument& d) {
        std::vector<std::string> problems;
        if (d.entity()["resources"]["hp"].value("current", 0) > 100) problems.push_back("Too many hit points.");
        return problems;
    });

    CHECK(service.run(doc, "Fine", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 50; })).committed);
    const std::string before = doc.serialize();
    const CommitResult bad = service.run(doc, "Too far", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 500; }));
    CHECK(refusedFor(bad, "Too many hit points."));
    CHECK(doc.serialize() == before);

    // a document that already has the problem (it came that way) can still be edited elsewhere, but not made worse in kind
    doc.entity()["resources"]["hp"]["current"] = 500;
    CHECK(service.run(doc, "Unrelated", "other", edit([](OrderedJson& e) { e["notes"] = OrderedJson{{"general", "hi"}}; })).committed);
    CHECK(service.run(doc, "Fixes it", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 10; })).committed);
}

TEST_CASE("a transition validator sees the document before and after", "[state][validation][mig024]") {
    CharacterDocument doc = wizard();
    StateService service;
    service.addTransitionValidator([](const CharacterDocument& before, const CharacterDocument& after) {
        std::vector<std::string> problems;
        if (before.entity().value("kind", std::string()) != after.entity().value("kind", std::string())) problems.push_back("It changed what this is.");
        return problems;
    });
    const std::string before = doc.serialize();
    CHECK(refusedFor(service.run(doc, "Retype", "other", edit([](OrderedJson& e) { e["kind"] = "monster"; })), "It changed what this is."));
    CHECK(doc.serialize() == before);
}

// ── the kernel's invariants ───────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a step cannot change what the document is", "[state][validation][kernel][mig024]") {
    CharacterDocument doc = wizard();
    StateService service;
    addKernelInvariants(service);
    const std::string before = doc.serialize();

    CHECK(refusedFor(service.run(doc, "New id", "other", edit([](OrderedJson& e) { e["id"] = "someone-else"; })), "identity"));
    CHECK(refusedFor(service.run(doc, "New kind", "other", edit([](OrderedJson& e) { e["kind"] = "monster"; })), "identity"));
    CHECK(doc.serialize() == before);
}

TEST_CASE("a step cannot leave the document without an entity or an id", "[state][validation][kernel][mig024]") {
    CharacterDocument doc = wizard();
    StateService service;
    addKernelInvariants(service);
    const std::string before = doc.serialize();

    CHECK(refusedFor(service.run(doc, "No id", "other", edit([](OrderedJson& e) { e["id"] = ""; })), "id"));
    CHECK(service.run(doc, "Id of the wrong kind", "other", edit([](OrderedJson& e) { e["id"] = 7; })).refused);   // not even a document any more
    CHECK(doc.serialize() == before);
}

TEST_CASE("an ordinary step passes the kernel's invariants", "[state][validation][kernel][mig024]") {
    CharacterDocument doc = wizard();
    StateService service;
    addKernelInvariants(service);
    CHECK(service.run(doc, "Edit", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 1; })).committed);
}

TEST_CASE("the kernel does not forbid what only a game would: negative values are the ruleset's to judge", "[state][validation][kernel][mig024]") {
    CharacterDocument doc = wizard();
    StateService service;
    addKernelInvariants(service);   // no ruleset validators at all
    CHECK(service.run(doc, "Below zero", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = -5; })).committed);
}

// ── D&D 5e's constraints ──────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("hit points stay between zero and the maximum, temporary hit points are not negative", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();   // 42 of 42
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "Below", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = -1; })), "Hit points"));
    CHECK(refusedFor(service.run(doc, "Above", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 43; })), "Hit points"));
    CHECK(refusedFor(service.run(doc, "Negative temp", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["temp"] = -2; })), "Temporary"));
    CHECK(service.run(doc, "At zero", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 0; })).committed);
    CHECK(service.run(doc, "Full", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 42; })).committed);
}

TEST_CASE("hit dice remaining stay between zero and the total", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "More", "rest", edit([](OrderedJson& e) { e["resources"]["hitDice"]["remaining"] = 9; })), "Hit dice"));
    CHECK(refusedFor(service.run(doc, "Fewer", "rest", edit([](OrderedJson& e) { e["resources"]["hitDice"]["remaining"] = -1; })), "Hit dice"));
    CHECK(service.run(doc, "Spent", "rest", edit([](OrderedJson& e) { e["resources"]["hitDice"]["remaining"] = 2; })).committed);
}

TEST_CASE("spell slots used stay between zero and the total, tier by tier", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();   // four first-level slots
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "Overspent", "spells", edit([](OrderedJson& e) { e["spellcasting"]["slots"]["1"]["used"] = 5; })), "slots"));
    CHECK(
        refusedFor(service.run(doc, "A slot that is not there", "spells", edit([](OrderedJson& e) { e["spellcasting"]["slots"]["4"]["used"] = 1; })), "slots"));
    CHECK(service.run(doc, "Spent", "spells", edit([](OrderedJson& e) { e["spellcasting"]["slots"]["1"]["used"] = 4; })).committed);
}

TEST_CASE("limited-use resources stay between zero and their maximum", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();   // Arcane Recovery 1 of 1
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "Over", "other", edit([](OrderedJson& e) { e["resources"]["custom"][0]["current"] = 2; })), "Resource"));
    CHECK(refusedFor(service.run(doc, "Under", "other", edit([](OrderedJson& e) { e["resources"]["custom"][0]["current"] = -1; })), "Resource"));
    CHECK(service.run(doc, "Used", "other", edit([](OrderedJson& e) { e["resources"]["custom"][0]["current"] = 0; })).committed);
}

TEST_CASE("death saves count from zero to three", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "Four", "combat", edit([](OrderedJson& e) { e["resources"]["deathSaves"]["failures"] = 4; })), "Death saves"));
    CHECK(refusedFor(service.run(doc, "Minus", "combat", edit([](OrderedJson& e) { e["resources"]["deathSaves"]["successes"] = -1; })), "Death saves"));
    CHECK(service.run(doc, "Three", "combat", edit([](OrderedJson& e) { e["resources"]["deathSaves"]["failures"] = 3; })).committed);
}

TEST_CASE("ability scores are at least 1; how high they may go is the table's house rule, not the validator's", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "Zero", "other", edit([](OrderedJson& e) { e["stats"]["dex"] = 0; })), "Ability score"));
    CHECK(service.run(doc, "Strong", "other", edit([](OrderedJson& e) { e["stats"]["str"] = 30; })).committed);
    CHECK(service.run(doc, "A table with no cap", "other", edit([](OrderedJson& e) { e["stats"]["str"] = 34; })).committed);
}

TEST_CASE("the level is zero to twenty and agrees with the classes", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();   // wizard 5
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "Twenty-one", "other", edit([](OrderedJson& e) {
                                     e["identity"]["level"] = 21;
                                     e["identity"]["classes"][0]["level"] = 21;
                                 })),
                     "Level"));
    CHECK(refusedFor(service.run(doc, "Disagrees", "other", edit([](OrderedJson& e) { e["identity"]["level"] = 6; })), "Level"));
    CHECK(service
              .run(doc, "Six", "other", edit([](OrderedJson& e) {
                       e["identity"]["level"] = 6;
                       e["identity"]["classes"][0]["level"] = 6;
                   }))
              .committed);
}

TEST_CASE("item quantities and coins are not negative", "[state][validation][dnd5e][mig024]") {
    CharacterDocument doc = wizard();
    StateService service = full();
    CHECK(refusedFor(service.run(doc, "Debt", "inventory", edit([](OrderedJson& e) { e["inventory"]["currency"]["gp"] = -3; })), "Coins"));
    CHECK(service.run(doc, "Pay", "inventory", edit([](OrderedJson& e) { e["inventory"]["currency"]["gp"] = 12; })).committed);
}

TEST_CASE("a real character plays through the same checks without being refused", "[state][validation][dnd5e][mig024]") {
    // the ordinary operations on a real character are never refused by the rules above
    CharacterDocument doc = wizard();
    StateService service = full();
    CHECK(service.run(doc, "Hurt", "hp", edit([](OrderedJson& e) { e["resources"]["hp"]["current"] = 30; })).committed);
    CHECK(service.run(doc, "Slot", "spells", edit([](OrderedJson& e) { e["spellcasting"]["slots"]["2"]["used"] = 1; })).committed);
    CHECK(service.run(doc, "Hit die", "rest", edit([](OrderedJson& e) { e["resources"]["hitDice"]["remaining"] = 4; })).committed);
}
