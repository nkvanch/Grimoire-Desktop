// MIG-010: "Lock players out of Free Edit" is enforced where a player's Free Edit is applied (core/ruleset/dnd5e/rules/Overrides), not in a view model.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Overrides.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighter() {
    CharacterSpec spec;
    spec.id = "free-edit";
    spec.name = "Edit";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.stats = {{"str", 15}, {"dex", 14}, {"con", 13}, {"int", 12}, {"wis", 10}, {"cha", 8}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules());
    REQUIRE(made.character);
    return std::move(*made.character);
}

OverrideSpec speedTo(double v) {
    OverrideSpec s;
    s.stat = "speed";
    s.operation = "set";
    s.value = v;
    s.label = "Speed";
    return s;
}

EffectiveRules locked() {
    EffectiveRules r;
    r.lockPlayerFreeEdit = true;
    return r;
}

} // namespace

TEST_CASE("a table that locks Free Edit refuses a player's override and leaves the sheet as it was", "[overrides][mig010]") {
    CharacterDocument character = fighter();
    const std::string before = character.serialize();

    const OverrideResult refused = applyFreeEdit(character, testsupport::ids(), speedTo(60), locked(), &srdItems());
    CHECK_FALSE(refused.done);
    CHECK(refused.note == "Free Edit is locked at this table.");
    CHECK(character.serialize() == before);
    CHECK(activeCharacterOverrides(character.entity()).empty());
}

TEST_CASE("a table that allows Free Edit applies the override and can cancel it", "[overrides][mig010]") {
    CharacterDocument character = fighter();
    EffectiveRules open;   // as written: not locked

    const OverrideResult applied = applyFreeEdit(character, testsupport::ids(), speedTo(60), open, &srdItems());
    CHECK(applied.done);
    REQUIRE(activeCharacterOverrides(character.entity()).size() == 1);
    const std::string id = activeCharacterOverrides(character.entity())[0].value("id", std::string());

    const OverrideResult cancelled = cancelFreeEdit(character, id, open, &srdItems());
    CHECK(cancelled.done);
    CHECK(activeCharacterOverrides(character.entity()).empty());

    const OverrideResult again = cancelFreeEdit(character, id, open, &srdItems());
    CHECK_FALSE(again.done);
    CHECK(again.note == "That override is no longer active.");
}

TEST_CASE("the lock also refuses cancelling a player's override", "[overrides][mig010]") {
    CharacterDocument character = fighter();
    REQUIRE(applyFreeEdit(character, testsupport::ids(), speedTo(60), EffectiveRules(), &srdItems()).done);
    const std::string id = activeCharacterOverrides(character.entity())[0].value("id", std::string());
    const std::string before = character.serialize();

    const OverrideResult refused = cancelFreeEdit(character, id, locked(), &srdItems());
    CHECK_FALSE(refused.done);
    CHECK(refused.note == "Free Edit is locked at this table.");
    CHECK(character.serialize() == before);
    CHECK(activeCharacterOverrides(character.entity()).size() == 1);
}

TEST_CASE("the lock is a player's: the DM's overrides are not touched by it", "[overrides][mig010]") {
    CharacterDocument character = fighter();
    applyDmOverride(character, testsupport::ids(), speedTo(10), &srdItems());
    CHECK(activeDmOverrides(character.entity()).size() == 1);
}

TEST_CASE("whether Free Edit is allowed is one question, asked of the table's rules", "[overrides][mig010]") {
    CHECK(freeEditAllowed(EffectiveRules()));
    CHECK_FALSE(freeEditAllowed(locked()));
}
