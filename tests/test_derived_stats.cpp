#include "core/prototype/ProofSliceContent.h"
#include "core/prototype/DerivedStats.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

TEST_CASE("Human Fighter 1 proof-slice AC is 17 with the expected contribution breakdown", "[derived][req-PARITY-001]") {
    ContentRegistry registry;
    Entity entity = ProofSlice::buildHumanFighterLevel1(registry);

    DerivedStats derived = recomputeDerived(entity, registry);

    CHECK(derived.proficiencyBonus == 2);
    CHECK(derived.armorClass.value == 17);

    const auto& contributions = derived.armorClass.contributions;
    REQUIRE(contributions.size() == 4);
    CHECK(contributions[0].label == "Studded Leather");
    CHECK(contributions[0].value == 12);
    CHECK(contributions[1].label == "Dexterity modifier");
    CHECK(contributions[1].value == 2);
    CHECK(contributions[2].label == "Shield");
    CHECK(contributions[2].value == 2);
    CHECK(contributions[3].label == "Defense Fighting Style");
    CHECK(contributions[3].value == 1);

    int total = 0;
    for (const auto& c : contributions) total += c.value;
    CHECK(total == derived.armorClass.value);
}
