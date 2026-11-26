#include "core/prototype/ProofSliceContent.h"
#include "core/prototype/Abilities.h"
#include "core/prototype/DerivedStats.h"

#include <iostream>
#include <random>

using namespace grimoire;

namespace {

void printResolvedValue(const ResolvedValue<int>& resolved, const std::string& label) {
    std::cout << label << " = " << resolved.value << "\n";
    for (const auto& contribution : resolved.contributions) {
        std::cout << "  " << contribution.label << " (" << contribution.sourceKind << "): " << (contribution.value >= 0 ? "+" : "") << contribution.value
                  << "\n";
    }
}

} // namespace

int main() {
    ContentRegistry registry;
    Entity entity = ProofSlice::buildHumanFighterLevel1(registry);

    std::cout << "=== Human Fighter, Level 1 ===\n";
    DerivedStats derived = recomputeDerived(entity, registry);
    printResolvedValue(derived.armorClass, "Armor Class");
    std::cout << "Proficiency Bonus: +" << derived.proficiencyBonus << "\n";
    std::cout << "HP: " << entity.currentHp << " / " << entity.maxHp << "\n\n";

    std::cout << "=== Using Second Wind ===\n";
    Rng rng{std::random_device{}()};
    auto [healed, event] = useAbility(entity, ProofSlice::kSecondWindAbilityId, registry, rng);
    std::cout << "Healed " << event.healedAmount << " HP\n";
    std::cout << "HP: " << healed.currentHp << " / " << healed.maxHp << "\n";

    return 0;
}
