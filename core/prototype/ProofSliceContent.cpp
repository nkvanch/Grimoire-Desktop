#include "core/prototype/ProofSliceContent.h"

#include "core/dice/Dice.h"

namespace grimoire::ProofSlice {

const FeatureId kHumanAbilityScoreIncreaseId{"feature.human.ability_score_increase"};
const FeatureId kDefenseFightingStyleId{"feature.fighter.fighting_style.defense"};
const FeatureId kSecondWindFeatureId{"feature.fighter.second_wind"};
const AbilityId kSecondWindAbilityId{"ability.fighter.second_wind"};
const ResourceId kSecondWindUsesResourceId{"resource.fighter.second_wind_uses"};

namespace {

FeatureDefinition humanAbilityScoreIncrease() {
    FeatureDefinition def;
    def.header =
        ContentHeader{kHumanAbilityScoreIncreaseId.value, "Ability Score Increase", "Your ability scores each increase by 1.", "SRD", {"race", "human"}};
    for (int i = 0; i < kAbilityCount; ++i) {
        def.passiveEffects.push_back(StatModifierEffect{static_cast<Ability>(i), 1});
    }
    return def;
}

FeatureDefinition defenseFightingStyle() {
    FeatureDefinition def;
    def.header = ContentHeader{kDefenseFightingStyleId.value,
                               "Fighting Style: Defense",
                               "While wearing armor, you gain a +1 bonus to AC.",
                               "SRD",
                               {"class", "fighter", "fighting_style"}};
    def.passiveEffects.push_back(FlatDefenseBonusEffect{1, "Defense Fighting Style"});
    return def;
}

AbilityDefinition secondWindAbility() {
    AbilityDefinition def;
    def.header = ContentHeader{kSecondWindAbilityId.value, "Second Wind", "Regain 1d10 + fighter level hit points.", "SRD", {"class", "fighter"}};
    def.cost = ActionCost::BonusAction;
    def.resourceCost = ResourceCost{kSecondWindUsesResourceId, 1};
    def.effects.push_back(HealEffect{parseDice("1d10")});
    return def;
}

FeatureDefinition secondWindFeature() {
    FeatureDefinition def;
    def.header = ContentHeader{kSecondWindFeatureId.value,
                               "Second Wind",
                               "You have a limited well of stamina you can draw on to protect yourself from harm.",
                               "SRD",
                               {"class", "fighter"}};
    def.abilities.push_back(kSecondWindAbilityId);
    def.grantedResources.push_back(ResourceDefinition{kSecondWindUsesResourceId, "Second Wind Uses", 1});
    return def;
}

} // namespace

void registerContent(ContentRegistry& registry) {
    registry.addFeature(kHumanAbilityScoreIncreaseId, humanAbilityScoreIncrease());
    registry.addFeature(kDefenseFightingStyleId, defenseFightingStyle());
    registry.addFeature(kSecondWindFeatureId, secondWindFeature());
    registry.addAbility(kSecondWindAbilityId, secondWindAbility());
}

ArmorFormulaEffect studdedLeather() { return ArmorFormulaEffect{12, true, std::nullopt, "Studded Leather"}; }

FlatDefenseBonusEffect shield() { return FlatDefenseBonusEffect{2, "Shield"}; }

Entity buildHumanFighterLevel1(ContentRegistry& registry) {
    registerContent(registry);

    Entity entity;
    entity.id = EntityId{"entity.proof_slice.human_fighter"};
    entity.abilityScores = {15, 14, 13, 12, 10, 8}; // STR DEX CON INT WIS CHA
    entity.level = 1;
    entity.maxHp = 20;
    entity.currentHp = 5;
    entity.equippedArmor = studdedLeather();
    entity.equippedBonuses = {shield()};

    entity = applyGrant(entity, FeatureGrant{kHumanAbilityScoreIncreaseId, "race:human"});
    entity = applyGrant(entity, FeatureGrant{kDefenseFightingStyleId, "class:fighter:1"});
    entity = applyGrant(entity, FeatureGrant{kSecondWindFeatureId, "class:fighter:1"});

    const FeatureDefinition& secondWind = registry.feature(kSecondWindFeatureId);
    for (const ResourceDefinition& resourceDef : secondWind.grantedResources) {
        entity = applyGrant(entity, ResourceGrant{resourceDef, "class:fighter:1"});
    }

    return entity;
}

} // namespace grimoire::ProofSlice
