// Every character plays by the corrected rules (the person's decision 1 of 2026-11-25, as the phone's withCurrentOperations does): a character
// pinned to older revisions of the engine's operations is moved to the current ones. Only the operations move, and only upward; the content it was
// made with stays pinned. The ability cap is not frozen at creation: it is read from the character's house rules each time (resolveEffectiveRules).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {
OrderedJson pinnedTo(int applyDamage, int levelUp) {
    OrderedJson e = OrderedJson::object();
    e["id"] = "c1";
    e["pins"] = OrderedJson{{"ruleset", {{"id", "dnd5e-2014"}, {"revision", "1"}}},
                            {"content", {{"pack:grimoire.srd.5.1", "1.0.0"}}},
                            {"definitions", {{"spell:fireball", "sha256:abc"}}},
                            {"operations", {{"dnd5e.apply_damage", applyDamage}, {"dnd5e.level_up", levelUp}, {"dnd5e.someone_elses", 1}}},
                            {"lockedAt", 5}};
    return e;
}
} // namespace

TEST_CASE("a character pinned to older operation revisions moves to the current ones, and nothing else in its lock changes", "[pinning][decision1]") {
    OrderedJson entity = pinnedTo(1, 1);
    REQUIRE_FALSE(damageReductionFirst(entity, "dnd5e.apply_damage"));   // the old order, before
    const OrderedJson before = entity;
    CHECK(moveToCurrentOperations(entity, dnd5eOperations()));
    CHECK(entity["pins"]["operations"]["dnd5e.apply_damage"] == dnd5eOperations().find("dnd5e.apply_damage")->current);
    CHECK(entity["pins"]["operations"]["dnd5e.level_up"] == dnd5eOperations().find("dnd5e.level_up")->current);
    CHECK(entity["pins"]["operations"]["dnd5e.someone_elses"] == 1);   // an operation this build does not know is left as it is
    CHECK(damageReductionFirst(entity, "dnd5e.apply_damage"));        // the corrected order, after
    // the content and everything else stay as they were, in the same order
    for (const char* key : {"ruleset", "content", "definitions", "lockedAt"}) CHECK(entity["pins"][key] == before["pins"][key]);
    std::vector<std::string> keys;
    for (const auto& [k, v] : entity["pins"].items()) keys.push_back(k);
    CHECK(keys == std::vector<std::string>{"ruleset", "content", "definitions", "operations", "lockedAt"});
}

TEST_CASE("a character already on the current operations, or a newer one, or one with no lock, is left alone", "[pinning][decision1]") {
    const int current = dnd5eOperations().find("dnd5e.apply_damage")->current;
    OrderedJson same = pinnedTo(current, dnd5eOperations().find("dnd5e.level_up")->current);
    CHECK_FALSE(moveToCurrentOperations(same, dnd5eOperations()));
    OrderedJson newer = pinnedTo(current + 5, dnd5eOperations().find("dnd5e.level_up")->current);
    CHECK_FALSE(moveToCurrentOperations(newer, dnd5eOperations()));   // never down
    CHECK(newer["pins"]["operations"]["dnd5e.apply_damage"] == current + 5);
    OrderedJson unpinned = OrderedJson{{"id", "c2"}};
    CHECK_FALSE(moveToCurrentOperations(unpinned, dnd5eOperations()));
    CHECK_FALSE(unpinned.contains("pins"));
}
