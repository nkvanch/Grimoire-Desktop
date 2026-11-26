#include "core/prototype/DerivedStats.h"

#include "core/ruleset/dnd5e/Ruleset5e.h"
#include "core/prototype/EffectResolver.h"

#include <algorithm>

namespace grimoire {

namespace {

std::array<int, kAbilityCount> effectiveAbilityScores(const Entity& entity, const std::vector<Effect>& activeEffects) {
    std::array<int, kAbilityCount> scores = entity.abilityScores;
    for (const Effect& effect : activeEffects) {
        if (const auto* mod = std::get_if<StatModifierEffect>(&effect)) {
            scores[static_cast<size_t>(mod->stat)] += mod->delta;
        }
    }
    return scores;
}

ResolvedValue<int> resolveArmorClass(const Entity& entity, const std::vector<Effect>& activeEffects, const std::array<int, kAbilityCount>& abilityModifiers) {
    std::vector<Contribution> contributions;
    int total = 0;
    const int dexMod = abilityModifiers[static_cast<size_t>(Ability::Dex)];

    if (entity.equippedArmor) {
        const ArmorFormulaEffect& armor = *entity.equippedArmor;
        contributions.push_back({armor.label, armor.base, "item"});
        total += armor.base;

        if (armor.addDex) {
            const int cappedDex = armor.dexCap ? std::min(dexMod, *armor.dexCap) : dexMod;
            contributions.push_back({"Dexterity modifier", cappedDex, "ability"});
            total += cappedDex;
        }
    } else {
        contributions.push_back({"Base", 10, "base"});
        contributions.push_back({"Dexterity modifier", dexMod, "ability"});
        total += 10 + dexMod;
    }

    for (const FlatDefenseBonusEffect& bonus : entity.equippedBonuses) {
        contributions.push_back({bonus.label, bonus.value, "item"});
        total += bonus.value;
    }

    for (const Effect& effect : activeEffects) {
        if (const auto* bonus = std::get_if<FlatDefenseBonusEffect>(&effect)) {
            contributions.push_back({bonus->label, bonus->value, "feature"});
            total += bonus->value;
        }
    }

    return ResolvedValue<int>{total, std::move(contributions)};
}

} // namespace

DerivedStats recomputeDerived(const Entity& entity, const ContentRegistry& registry) {
    const std::vector<Effect> activeEffects = collectActiveEffects(entity, registry);
    const std::array<int, kAbilityCount> effectiveScores = effectiveAbilityScores(entity, activeEffects);

    DerivedStats derived;
    for (size_t i = 0; i < kAbilityCount; ++i) {
        derived.abilityModifiers[i] = Ruleset5e::modifier(effectiveScores[i]);
    }
    derived.proficiencyBonus = Ruleset5e::proficiencyBonus(entity.level);
    derived.armorClass = resolveArmorClass(entity, activeEffects, derived.abilityModifiers);
    return derived;
}

} // namespace grimoire
