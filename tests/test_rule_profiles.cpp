// Custom rule profiles (G03): storage/resolution/compatibility logic in core/ruleset/dnd5e/rules/RuleProfiles.cpp. Mobile source read for this
// phase: src/engine/types.ts (CampaignRules/CustomRuleProfile), src/engine/customRuleProfiles.ts (resolution + compatibility),
// src/engine/houseRules.ts (the HOUSE_RULES catalog), src/content/rulePresets.ts (the two built-in presets).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::loadCharacter;

using testsupport::srdItems;

RuleProfile makeProfile(const std::string& id, const std::string& baseRulesetId, const OrderedJson& rules) {
    RuleProfile p;
    p.id = id;
    p.name = "Test profile";
    p.baseRulesetId = baseRulesetId;
    p.rules = rules;
    return p;
}

} // namespace

TEST_CASE("the two built-in presets are 'as written' for 2014 and 2024, stable ids, never editable", "[ruleprofiles][req-G03]") {
    const auto presets = builtinRuleProfiles();
    REQUIRE(presets.size() == 2);
    CHECK(presets[0].id == "preset-dnd5e-2014");
    CHECK(presets[1].id == "preset-dnd5e-2024");
    for (const auto& p : presets) {
        CHECK(p.sourceKind == "preset");
        CHECK(isPresetProfileId(p.id));
        CHECK(p.rules.value("hpMode", std::string()) == "fixed");
    }
    CHECK_FALSE(isPresetProfileId("my-house-rules"));
}

TEST_CASE("compatibility gating is at the game-family level, not the exact ruleset", "[ruleprofiles][req-G03]") {
    CHECK(gameFamilyOf("dnd5e-2014") == "dnd");
    CHECK(gameFamilyOf("dnd5e-2024") == "dnd");
    CHECK(gameFamilyOf("pf2e") == "pf2e");   // an unrecognized family is its own singleton, matching nothing else

    const RuleProfile builtOn2014 = makeProfile("p1", "dnd5e-2014", OrderedJson::object());
    CHECK(isRuleProfileCompatible(builtOn2014, "dnd5e-2024"));   // same game family
    CHECK(isRuleProfileCompatible(builtOn2014, "dnd5e-2014"));
    CHECK_FALSE(isRuleProfileCompatible(builtOn2014, "pf2e"));   // different family entirely
}

TEST_CASE("resolveEffectiveRules falls back safely and never throws", "[ruleprofiles][req-G03]") {
    OrderedJson entity = OrderedJson::object();
    entity["rulesetId"] = "dnd5e-2014";

    SECTION("no profile selected: the fallback hpMode, everything else default") {
        const EffectiveRules eff = resolveEffectiveRules(entity, {}, "rolled");
        CHECK(eff.hpMode == "rolled");
        CHECK_FALSE(eff.hpMinHalfDie);
        CHECK_FALSE(eff.bonusFeatEveryLevel);
        REQUIRE(eff.maxAbilityScore.has_value());
        CHECK(*eff.maxAbilityScore == 20);
    }

    SECTION("a profile id that does not exist falls back, does not throw") {
        entity["customRuleProfileId"] = "no-such-profile";
        const EffectiveRules eff = resolveEffectiveRules(entity, {}, "fixed");
        CHECK(eff.hpMode == "fixed");
    }

    SECTION("an incompatible profile (different game family) falls back") {
        entity["customRuleProfileId"] = "p1";
        const RuleProfile pf2eProfile = makeProfile("p1", "pf2e", OrderedJson{{"hpMode", "max"}});
        const EffectiveRules eff = resolveEffectiveRules(entity, {pf2eProfile}, "fixed");
        CHECK(eff.hpMode == "fixed");   // the profile's "max" is ignored: wrong game family
    }

    SECTION("a selected, compatible profile overrides every field this phase enforces") {
        entity["customRuleProfileId"] = "p1";
        OrderedJson rules = OrderedJson::object();
        rules["hpMode"] = "max";
        rules["maxAbilityScore"] = nullptr;   // no cap
        rules["customRules"] = OrderedJson{{"hpMinHalfDie", true}, {"bonusFeatEveryLevel", true}};
        const RuleProfile p = makeProfile("p1", "dnd5e-2024", rules);   // 2024, character is 2014 -- still the same family
        const EffectiveRules eff = resolveEffectiveRules(entity, {p}, "fixed");
        CHECK(eff.hpMode == "max");
        CHECK(eff.hpMinHalfDie);
        CHECK(eff.bonusFeatEveryLevel);
        CHECK_FALSE(eff.maxAbilityScore.has_value());
    }
}

TEST_CASE("setCharacterRuleProfile refuses an unknown or incompatible id, clearCharacterRuleProfile always succeeds", "[ruleprofiles][req-G03]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");   // rulesetId "dnd5e-2014"
    const RuleProfile compatible = makeProfile("p1", "dnd5e-2024", OrderedJson::object());
    const RuleProfile incompatible = makeProfile("p2", "pf2e", OrderedJson::object());

    CHECK_FALSE(setCharacterRuleProfile(doc, "no-such-id", {compatible, incompatible}));
    CHECK(doc.entity().value("customRuleProfileId", std::string()).empty());

    CHECK_FALSE(setCharacterRuleProfile(doc, "p2", {compatible, incompatible}));
    CHECK(doc.entity().value("customRuleProfileId", std::string()).empty());

    CHECK(setCharacterRuleProfile(doc, "p1", {compatible, incompatible}));
    CHECK(doc.entity().value("customRuleProfileId", std::string()) == "p1");

    clearCharacterRuleProfile(doc);
    CHECK(doc.entity()["customRuleProfileId"].is_null());
}

TEST_CASE("the house rule catalog carries every setting a profile can hold, each with a valid kind", "[ruleprofiles][req-G03]") {
    const auto& catalog = houseRuleCatalog();
    CHECK(catalog.size() == 27);   // the 26 HOUSE_RULES entries plus featsEnabled
    int reminderOnlyCount = 0;
    for (const auto& def : catalog) {
        INFO(def.key);
        CHECK_FALSE(def.key.empty());
        CHECK((def.kind == "boolean" || def.kind == "choice" || def.kind == "number"));
        if (def.kind == "choice") CHECK_FALSE(def.options.empty());
        if (def.reminderOnly) ++reminderOnlyCount;
    }
    CHECK(reminderOnlyCount == 5);   // critMaxPlusRoll + the 4 table-reminder entries
}

TEST_CASE("a selected profile's hpMode and house rules actually change what level-up produces", "[ruleprofiles][leveling][req-G03]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const int hpBefore = doc.entity()["resources"]["hp"]["maximum"].get<int>();

    OrderedJson rules = OrderedJson::object();
    rules["hpMode"] = "max";
    rules["customRules"] = OrderedJson{{"hpMinHalfDie", true}, {"bonusFeatEveryLevel", true}};
    const RuleProfile profile = makeProfile("house-rules", "dnd5e-2014", rules);

    REQUIRE(setCharacterRuleProfile(doc, "house-rules", {profile}));
    const EffectiveRules effective = resolveEffectiveRules(doc.entity(), {profile}, "fixed");
    REQUIRE(effective.hpMode == "max");

    const LevelUpResult result = levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), toLevelRules(effective), std::nullopt);
    REQUIRE(result.done);
    CHECK(result.classLevel == 2);

    // fighter's hit die is d10; the human racial ASI brings Con to 15 (+2); "max" hpMode takes the full die every level
    const int hpAfter = doc.entity()["resources"]["hp"]["maximum"].get<int>();
    CHECK(hpAfter - hpBefore == 12);

    // the bonus-feat house rule queues an extra ASI/feat choice at the new level
    bool sawBonusFeatChoice = false;
    for (const auto& c : doc.entity()["choices"]) {
        if (c.value("id", std::string()).rfind("bonus_feat_lvl", 0) == 0) sawBonusFeatChoice = true;
    }
    CHECK(sawBonusFeatChoice);
}
