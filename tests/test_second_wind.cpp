#include "core/prototype/ProofSliceContent.h"
#include "core/prototype/Abilities.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

const ResourceState* findSecondWindResource(const Entity& entity) {
    auto it = std::find_if(entity.resources.begin(), entity.resources.end(),
                           [](const ResourceState& r) { return r.definitionId == ProofSlice::kSecondWindUsesResourceId; });
    return it == entity.resources.end() ? nullptr : &*it;
}

} // namespace

TEST_CASE("Second Wind spends its resource and heals within the expected range", "[abilities]") {
    ContentRegistry registry;
    Entity entity = ProofSlice::buildHumanFighterLevel1(registry);
    Rng rng{42};

    REQUIRE(entity.currentHp == 5);
    const ResourceState* resourceBefore = findSecondWindResource(entity);
    REQUIRE(resourceBefore != nullptr);
    CHECK(resourceBefore->current == 1);

    auto [afterFirstUse, firstEvent] = useAbility(entity, ProofSlice::kSecondWindAbilityId, registry, rng);

    CHECK(firstEvent.healedAmount >= 1 + 1); // 1d10 (min 1) + fighter level (1)
    CHECK(firstEvent.healedAmount <= 10 + 1);
    CHECK(afterFirstUse.currentHp == entity.currentHp + firstEvent.healedAmount);

    const ResourceState* resourceAfter = findSecondWindResource(afterFirstUse);
    REQUIRE(resourceAfter != nullptr);
    CHECK(resourceAfter->current == 0);

    auto [afterSecondUse, secondEvent] = useAbility(afterFirstUse, ProofSlice::kSecondWindAbilityId, registry, rng);
    CHECK(secondEvent.healedAmount == 0);
    CHECK(afterSecondUse.currentHp == afterFirstUse.currentHp);
}
