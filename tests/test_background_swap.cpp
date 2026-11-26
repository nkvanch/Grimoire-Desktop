// Background swap (G06 remainder, part 2): changing which background a character has -- src/engine/leveling.ts's
// swapBackground, ported in core/ruleset/dnd5e/rules/Background.cpp, sharing the new generic core/ruleset/dnd5e/rules/Leveling.cpp::removeFeaturesFromSource
// primitive with Phase 7's pool-option replacement. See the Phase 8 plan.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Background.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::loadCharacter;

using testsupport::srdItems;

bool hasFeature(const OrderedJson& entity, const std::string& featureId) {
    if (!entity.contains("features") || !entity["features"].is_array()) return false;
    for (const auto& f : entity["features"]) {
        if (f.value("id", std::string()) == featureId) return true;
    }
    return false;
}

bool isTrained(const OrderedJson& entity, const std::string& skill) {
    return entity["skills"]["skills"].contains(skill) && entity["skills"]["skills"][skill].value("trained", false);
}

OrderedJson featureValue(const std::string& id, const std::string& sourceKind) {
    return OrderedJson{{"id", id},
                       {"name", id},
                       {"source", OrderedJson{{"kind", sourceKind}, {"refId", "x"}}},
                       {"level", 1},
                       {"isActive", true},
                       {"effects", OrderedJson::array()},
                       {"actions", OrderedJson::array()},
                       {"choices", OrderedJson::array()}};
}

} // namespace

TEST_CASE("removeFeaturesFromSource sweeps every feature tagged a source, plus directly-tagged entitlements/resources", "[background][req-G06]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    OrderedJson& entity = doc.entity();
    entity["features"].push_back(featureValue("bg_feature_1", "background"));
    entity["features"].push_back(featureValue("bg_feature_2", "background"));
    entity["features"].push_back(featureValue("class_feature", "class"));
    entity["entitlements"].push_back(OrderedJson{{"kind", "resource_grant"}, {"key", "x"}, {"sourceKind", "feature"}, {"sourceId", "bg_feature_1"}});
    entity["entitlements"].push_back(OrderedJson{{"kind", "resource_grant"}, {"key", "y"}, {"sourceKind", "background"}, {"sourceId", "x"}});
    entity["entitlements"].push_back(OrderedJson{{"kind", "weapon_proficiency"}, {"key", "martial"}, {"sourceKind", "class"}, {"sourceId", "fighter"}});

    removeFeaturesFromSource(entity, "background", "x");

    CHECK_FALSE(hasFeature(entity, "bg_feature_1"));
    CHECK_FALSE(hasFeature(entity, "bg_feature_2"));
    CHECK(hasFeature(entity, "class_feature"));
    bool sawClassEntitlement = false;
    for (const auto& e : entity["entitlements"]) {
        CHECK_FALSE(e.value("sourceId", std::string()) == "bg_feature_1");
        CHECK_FALSE((e.value("sourceKind", std::string()) == "background" && e.value("sourceId", std::string()) == "x"));
        if (e.value("sourceKind", std::string()) == "class") sawClassEntitlement = true;
    }
    CHECK(sawClassEntitlement);
}

TEST_CASE("backgroundSkillRetrainSuggestions only suggests a skill nothing else still grants", "[background][req-G06]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    OrderedJson& entity = doc.entity();

    OrderedJson bgFeature = featureValue("bg_feat", "background");
    bgFeature["effects"].push_back(OrderedJson{{"type", "grant_proficiency"}, {"operation", "add"}, {"target", "skill:insight"}});
    bgFeature["effects"].push_back(OrderedJson{{"type", "grant_proficiency"}, {"operation", "add"}, {"target", "skill:religion"}});
    entity["features"].push_back(bgFeature);

    OrderedJson classFeature = featureValue("class_feat", "class");
    classFeature["effects"].push_back(OrderedJson{{"type", "grant_proficiency"}, {"operation", "add"}, {"target", "skill:insight"}});
    entity["features"].push_back(classFeature);

    const auto suggestions = backgroundSkillRetrainSuggestions(entity);
    REQUIRE(suggestions.size() == 1);
    CHECK(suggestions[0] == "religion");   // insight: still granted elsewhere, not suggested
}

TEST_CASE("swapBackground: a real swap against the bundled 2024 SRD content, with flexible ASI and a clamp", "[background][req-G06]") {
    CharacterSpec spec;
    spec.id = "test-bg-swap";
    spec.name = "Test Sorcerer";
    spec.rulesetId = "dnd5e-2024";
    spec.classId = "sorcerer_2024";
    spec.raceId = "human_2024";
    spec.backgroundId = "acolyte_2024";
    spec.level = 1;
    spec.stats = {{"str", 10}, {"dex", 19}, {"con", 14}, {"int", 10}, {"wis", 10}, {"cha", 10}};
    LevelRules rules;
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), rules);
    REQUIRE(made.character.has_value());
    CharacterDocument doc = std::move(*made.character);

    REQUIRE(isTrained(doc.entity(), "insight"));
    REQUIRE(isTrained(doc.entity(), "religion"));
    REQUIRE(hasFeature(doc.entity(), "acolyte_2024_origin_magic_initiate_cleric_2024"));

    SECTION("plain swap, no flex ASI picks") {
        const BackgroundSwapResult result = swapBackground(doc, "criminal_2024", {}, {}, 20, srdItems());
        REQUIRE(result.done);
        CHECK(doc.entity()["identity"].value("backgroundId", std::string()) == "criminal_2024");

        CHECK_FALSE(isTrained(doc.entity(), "insight"));    // nothing else grants it: untrained
        CHECK_FALSE(isTrained(doc.entity(), "religion"));
        CHECK(isTrained(doc.entity(), "sleight_of_hand"));
        CHECK(isTrained(doc.entity(), "stealth"));

        CHECK_FALSE(hasFeature(doc.entity(), "acolyte_2024_origin_magic_initiate_cleric_2024"));
        CHECK(hasFeature(doc.entity(), "criminal_2024_origin_alert_2024"));
    }

    SECTION("a retrain override keeps a suggested skill trained") {
        const BackgroundSwapResult result = swapBackground(doc, "criminal_2024", {}, {{"insight", true}}, 20, srdItems());
        REQUIRE(result.done);
        CHECK(isTrained(doc.entity(), "insight"));    // kept, per the override
        CHECK_FALSE(isTrained(doc.entity(), "religion"));   // no override: follows the computed suggestion
    }

    SECTION("flexible ASI compiles a clamped stat bonus, tagged to the new background so a later swap removes it") {
        // dex's base is 19 (headroom 1 under a cap of 20): the intended +2 clamps to +1; con (base 14, headroom 6) gets its full +1.
        // the clamp reads the BASE score (a disclosed simplification -- see Background.h), but the bonus itself is an effect on a
        // compiled feature, not a base-stat edit, so it shows up in the EFFECTIVE score recomputeDerived produces, not entity["stats"]
        const BackgroundSwapResult result = swapBackground(doc, "criminal_2024", {"dex", "con"}, {}, 20, srdItems());
        REQUIRE(result.done);
        CHECK(doc.entity()["stats"].value("dex", 0) == 19);   // base is untouched
        CHECK(doc.entity()["stats"].value("con", 0) == 14);
        const NativeDerived derived = recomputeDerived(doc, &srdItems());
        CHECK(derived.abilityScores.value("dex", 0) == 20);   // 19 + clamped(+1)
        CHECK(derived.abilityScores.value("con", 0) == 15);   // 14 + full(+1)
        CHECK(hasFeature(doc.entity(), "criminal_2024_flexible_asi"));

        // swapping away again removes the flex-ASI feature along with everything else tagged this background
        const BackgroundSwapResult second = swapBackground(doc, "sage_2024", {}, {}, 20, srdItems());
        REQUIRE(second.done);
        CHECK_FALSE(hasFeature(doc.entity(), "criminal_2024_flexible_asi"));
    }

    SECTION("refuses an unknown background, character untouched") {
        const BackgroundSwapResult result = swapBackground(doc, "no-such-background", {}, {}, 20, srdItems());
        CHECK_FALSE(result.done);
        CHECK(doc.entity()["identity"].value("backgroundId", std::string()) == "acolyte_2024");
        CHECK(hasFeature(doc.entity(), "acolyte_2024_origin_magic_initiate_cleric_2024"));
    }
}
