// MIG-020, the conformance suite (constitution section 12a): the scenarios that show the kernel and the reusable mechanics depend on nothing of D&D.
// The game here is invented ("Starfall": a crew member with no levels and no hit points, a fuel pool, a heat effect) and the services are the real
// ones, so each case would fail if a class, a level or a hit point had crept into the state service, the validators, or a mechanic.
// The last cases are the D&D ones: two editions side by side, and a module a character was resolved with that this build can no longer run.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/mechanics/Recharge.h"
#include "core/mechanics/Stacking.h"
#include "core/mechanics/Timed.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/StateRules.h"
#include "core/state/DependencyLock.h"
#include "core/state/KernelInvariants.h"
#include "core/state/StateService.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

// a crew member of Starfall: no identity block, no class, no level, no hit points; what it has is stress, a fuel pool and a list of effects
CharacterDocument crewMember() {
    auto parsed = CharacterDocument::parse(R"({
      "format": "grimoire-character", "version": 1, "exportedAt": 0,
      "entity": {
        "id": "starfall-ensign", "kind": "crew", "name": "Ensign Vael", "rulesetId": "starfall-1",
        "stress": {"current": 0, "limit": 6},
        "pools": [{"id": "fuel", "current": 2, "maximum": 5, "refill": "dock"}],
        "effects": [], "traits": []
      }})");
    REQUIRE(parsed.ok());
    return *parsed.document;
}

const mechanics::RechargePolicy kStarfallEvents{{}, 6};
const mechanics::TimedLayout kHeatLayout{{"/effects"}, "traits", "effect"};

} // namespace

TEST_CASE("a game with no character levels runs through the state service, validators and undo", "[acceptance][mig020][state][nolevels]") {
    CharacterDocument doc = crewMember();
    CHECK(doc.level() == 0);   // nothing says a level; the kernel does not ask
    CHECK_FALSE(doc.entity().contains("identity"));

    // the kernel's own checks, and then everything the application installs (the D&D 5e constraints among them): neither wants a level
    for (const bool withTheRuleset : {false, true}) {
        state::StateService service;
        if (withTheRuleset) installStateValidation(service);
        else state::addKernelInvariants(service);
        const auto result = service.run(doc, "Take stress", "stress", [](CharacterDocument& working) {
            working.entity()["stress"]["current"] = working.entity()["stress"]["current"].get<int>() + 1;
            return state::OperationResult{true, std::string()};
        });
        INFO(result.note);
        CHECK(result.committed);
        REQUIRE(service.canUndo());
        CHECK(service.undo(doc));
    }
    CHECK(doc.entity()["stress"]["current"] == 0);   // each step was taken and undone
    CHECK(doc.level() == 0);
}

TEST_CASE("a game with no hit points has nothing the D&D rules need, and the kernel forbids no number", "[acceptance][mig020][state][nohp]") {
    CharacterDocument doc = crewMember();
    state::StateService kernelOnly;
    state::addKernelInvariants(kernelOnly);
    // stress can go below zero in this game (relief): the kernel has no opinion about what a number may be
    auto setStress = [](int value) {
        return [value](CharacterDocument& working) {
            working.entity()["stress"]["current"] = value;
            return state::OperationResult{true, std::string()};
        };
    };
    CHECK(kernelOnly.run(doc, "Relief", "stress", setStress(-3)).committed);
    CHECK(doc.entity()["stress"]["current"] == -3);

    // the ruleset's validator speaks only of what it knows (hit points, hit dice, slots, level...), so a document without them is not refused either
    state::StateService full;
    installStateValidation(full);
    CHECK(full.run(doc, "More relief", "stress", setStress(-4)).committed);

    // and where a document does have hit points, the D&D constraint holds: the same service says no to a negative number
    CharacterDocument withHp = crewMember();
    withHp.entity()["resources"] = OrderedJson{{"hp", OrderedJson{{"current", 5}, {"maximum", 10}}}};
    const auto refused = full.run(withHp, "Too low", "hp", [](CharacterDocument& working) {
        working.entity()["resources"]["hp"]["current"] = -1;
        return state::OperationResult{true, std::string()};
    });
    CHECK(refused.refused);
    CHECK(withHp.entity()["resources"]["hp"]["current"] == 5);   // untouched
}

TEST_CASE("a custom resource system runs on generic state: pools, a timed effect and stacking, each a step that can be undone",
          "[acceptance][mig020][state][resources]") {
    CharacterDocument doc = crewMember();
    state::StateService service;
    state::addKernelInvariants(service);

    // the fuel pool comes back when the crew docks (an event of this game, with no detail to read)
    const auto docked = service.run(doc, "Dock", "pools", [](CharacterDocument& working) {
        bool any = false;
        for (auto& pool : working.entity()["pools"]) any = mechanics::recharge(pool, {"dock"}, kStarfallEvents, nullptr, "refill") || any;
        return state::OperationResult{any, std::string()};
    });
    CHECK(docked.committed);
    CHECK(doc.entity()["pools"][0]["current"] == 5);
    CHECK_FALSE(service
                    .run(doc, "Dock again", "pools",
                         [](CharacterDocument& working) {
                             bool any = false;
                             for (auto& pool : working.entity()["pools"]) any = mechanics::recharge(pool, {"dock"}, kStarfallEvents, nullptr, "refill") || any;
                             return state::OperationResult{any, std::string()};
                         })
                    .committed);   // already full: nothing to commit, and no step recorded for it

    // an overheating effect lasts three beats and ends by itself, taking what it granted
    const auto heated = service.run(doc, "Overheat", "effects", [](CharacterDocument& working) {
        const OrderedJson record = OrderedJson{{"id", "overheat"}, {"duration", OrderedJson{{"unit", "beat"}, {"remaining", 2}}}};
        const OrderedJson granted = OrderedJson::array({OrderedJson{{"id", "sluggish"}, {"name", "Sluggish"}}});
        return state::OperationResult{mechanics::begin(working.entity(), kHeatLayout, record, granted), std::string()};
    });
    CHECK(heated.committed);
    CHECK(mechanics::running(doc.entity(), kHeatLayout, "beat") == std::vector<std::string>{"overheat"});
    for (int beat = 0; beat < 2; ++beat) {
        service.run(doc, "A beat", "effects", [](CharacterDocument& working) {
            mechanics::countDown(working.entity(), kHeatLayout, "beat");
            return state::OperationResult{true, std::string()};
        });
    }
    CHECK(mechanics::running(doc.entity(), kHeatLayout, "beat").empty());
    CHECK(doc.entity()["traits"].empty());   // what it granted went with it

    // stress thresholds stack by the game's own rule
    using mechanics::Modifier;
    const std::vector<Modifier> onThrust = {{"add", 2.0, "engine", 1, false}, {"add", -1.0, "heat", 2, false}, {"scale", 2.0, "boost", 3, false}};
    CHECK(mechanics::stat(3, onThrust) == 8);   // (3 + 2 - 1) scaled by 2

    // every one of those steps, taken back in turn, returns the document to how it began
    while (service.canUndo()) REQUIRE(service.undo(doc));
    CHECK(doc.entity()["pools"][0]["current"] == 2);
    CHECK(doc.entity()["effects"].empty());
}

TEST_CASE("two D&D editions side by side do not touch each other", "[acceptance][mig020][editions]") {
    ItemCatalog catalog;
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"})
        catalog.addPack(OrderedJson::parse(testsupport::readFixture(file)));

    auto make = [&](bool is2024) {
        CharacterSpec s;
        s.id = is2024 ? "both-new" : "both-old";
        s.name = s.id;
        s.rulesetId = is2024 ? "dnd5e-2024" : "dnd5e-2014";
        s.classId = is2024 ? "fighter_2024" : "fighter";
        s.raceId = is2024 ? "human_2024" : "human";
        s.backgroundId = is2024 ? "acolyte_2024" : "acolyte";
        s.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
        s.level = 5;
        CreationResult r = createCharacter(s, testsupport::ids(), catalog, LevelRules{});
        REQUIRE(r.character.has_value());
        return *r.character;
    };
    const CharacterDocument oldOne = make(false);
    const CharacterDocument newOne = make(true);
    CHECK(oldOne.entity()["rulesetId"] == "dnd5e-2014");
    CHECK(newOne.entity()["rulesetId"] == "dnd5e-2024");

    const std::string oldBefore = oldOne.serialize();
    const std::string newBefore = newOne.serialize();
    const auto oldDerived = recomputeDerived(oldOne, &catalog).derived.dump();
    const auto newDerived = recomputeDerived(newOne, &catalog).derived.dump();
    const size_t oldItems = catalog.itemsFor("dnd5e-2014").size();
    const size_t newItems = catalog.itemsFor("dnd5e-2024").size();

    // a person's item for one edition appears in that edition's list only, and moves neither character
    catalog.setHomebrew("item", OrderedJson{{"id", "hb_only_old"},
                                            {"name", "Only Old"},
                                            {"rulesetId", "dnd5e-2014"},
                                            {"weight", 1},
                                            {"cost", "1 gp"},
                                            {"properties", OrderedJson::array()},
                                            {"features", OrderedJson::array()}});
    CHECK(catalog.itemsFor("dnd5e-2014").size() == oldItems + 1);
    CHECK(catalog.itemsFor("dnd5e-2024").size() == newItems);
    CHECK(recomputeDerived(oldOne, &catalog).derived.dump() == oldDerived);
    CHECK(recomputeDerived(newOne, &catalog).derived.dump() == newDerived);
    CHECK(oldOne.serialize() == oldBefore);
    CHECK(newOne.serialize() == newBefore);

    // each edition's characters answer with their own edition's content: the same class name is two different records
    CHECK(catalog.findClass("fighter") != catalog.findClass("fighter_2024"));
    CHECK(catalog.spellsFor("dnd5e-2014").size() != catalog.spellsFor("dnd5e-2024").size());
}

TEST_CASE("a module a character was resolved with, which this build can no longer run, gives a diagnostic that names it", "[acceptance][mig020][modules]") {
    OperationRegistry registry;
    OperationInfo jump;
    jump.id = "starfall.jump";
    jump.current = 2;
    jump.available = {2};   // revision 1 is gone
    jump.description = "Jump between systems";
    REQUIRE(registry.add(jump).has_value());

    DependencyLock lock;
    lock.rulesetId = "starfall-1";
    lock.operations["starfall.jump"] = 1;
    const OperationCheck check = checkOperations(lock, registry, {"starfall.jump"});
    CHECK_FALSE(check.allowed);
    REQUIRE(check.problems.size() == 1);
    CHECK(check.problems[0].kind == LockMismatchKind::OperationUnavailable);
    CHECK(check.problems[0].key == "starfall.jump");
    CHECK(check.problems[0].pinned == "1");
    CHECK(check.problems[0].installed == "2");
    CHECK(check.message.find("starfall.jump") != std::string::npos);   // the person is told which module, not that "something failed"

    // not a guess at a replacement: the step is refused, and a character not pinned to the old revision is not affected
    DependencyLock current = lock;
    current.operations["starfall.jump"] = 2;
    CHECK(checkOperations(current, registry, {"starfall.jump"}).allowed);
    CHECK(checkOperations(std::nullopt, registry, {"starfall.jump"}).allowed);

    // a module this build does not have at all is a diagnostic too
    const OperationCheck unknown = checkOperations(current, registry, {"starfall.warp"});
    CHECK_FALSE(unknown.allowed);
    CHECK(unknown.message.find("starfall.warp") != std::string::npos);
}
