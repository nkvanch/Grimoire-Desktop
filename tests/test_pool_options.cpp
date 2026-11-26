// Pool-option replacement (G06 remainder): swapping an already-held Fighting Style / Metamagic / Eldritch Invocation / similar
// feature_pool pick for another from the same choice's pool -- src/engine/leveling.ts's replacePoolOption/dependentsOf, ported in
// core/ruleset/dnd5e/rules/Choices.cpp, backed by the new core/ruleset/dnd5e/rules/Leveling.cpp::removeFeature primitive. See the Phase 7 plan.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using testsupport::featureValue;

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

const OrderedJson* findChoiceConst(const OrderedJson& entity, const std::string& id) {
    if (!entity.contains("choices") || !entity["choices"].is_array()) return nullptr;
    for (const auto& c : entity["choices"]) {
        if (c.value("id", std::string()) == id) return &c;
    }
    return nullptr;
}

// a minimal feature value, as applyGrant's "feature" branch would have granted it for a pool pick

OrderedJson poolOption(const std::string& id, const OrderedJson& requires_, const std::string& featureId) {
    OrderedJson o = OrderedJson::object();
    o["id"] = id;
    o["label"] = id;
    if (!requires_.empty()) o["requires"] = requires_;
    o["value"] = featureValue(featureId);
    return o;
}

// splices a resolved, swappable feature_pool choice onto a loaded fixture, with its options' features already granted --
// the post-resolution state applyPoolChoice would have produced, without needing to run the whole creation/leveling pipeline
void spliceResolvedPoolChoice(CharacterDocument& doc, const std::string& choiceId, const std::vector<OrderedJson>& pool,
                              const std::vector<std::string>& selections) {
    OrderedJson& entity = doc.entity();
    OrderedJson def = OrderedJson::object();
    def["id"] = choiceId;
    def["kind"] = "feature_pool";
    def["count"] = static_cast<int>(selections.size());
    def["pool"] = OrderedJson::array();
    for (const auto& o : pool) def["pool"].push_back(o);
    def["grants"] = OrderedJson::array();
    def["required"] = true;
    def["resolved"] = true;
    def["replace"] = OrderedJson{{"timing", "level_up"}, {"rule", "test rule"}};

    OrderedJson state = OrderedJson::object();
    state["id"] = choiceId;
    state["definition"] = def;
    state["grantedAt"] = 1;
    state["resolved"] = true;
    state["selections"] = OrderedJson::array();
    for (const auto& s : selections) state["selections"].push_back(s);
    entity["choices"].push_back(state);

    for (const auto& sel : selections) {
        for (const auto& o : pool) {
            if (o.value("id", std::string()) == sel) entity["features"].push_back(o["value"]);
        }
    }
}

} // namespace

TEST_CASE("removeFeature drops the feature, its sourced entitlements/resources, and only its unresolved choices", "[pooloptions][req-G06]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    OrderedJson& entity = doc.entity();
    entity["features"].push_back(featureValue("test_feature"));
    entity["entitlements"].push_back(OrderedJson{{"kind", "resource_grant"}, {"key", "test_pool"}, {"sourceKind", "feature"}, {"sourceId", "test_feature"}});
    entity["entitlements"].push_back(OrderedJson{{"kind", "weapon_proficiency"}, {"key", "martial"}, {"sourceKind", "class"}, {"sourceId", "fighter"}});
    entity["resources"]["custom"].push_back(
        OrderedJson{{"id", "test_pool"}, {"current", 1}, {"maximum", 1}, {"sourceKind", "feature"}, {"sourceId", "test_feature"}});
    entity["choices"].push_back(OrderedJson{
        {"id", "test_feature:unresolved_pick_1"}, {"resolved", false}, {"definition", OrderedJson::object()}, {"selections", OrderedJson::array()}});
    entity["choices"].push_back(OrderedJson{
        {"id", "test_feature:already_done_1"}, {"resolved", true}, {"definition", OrderedJson::object()}, {"selections", OrderedJson::array({"x"})}});

    removeFeature(entity, "test_feature");

    CHECK_FALSE(hasFeature(entity, "test_feature"));
    bool kept = false;
    for (const auto& e : entity["entitlements"]) {
        CHECK_FALSE(e.value("sourceId", std::string()) == "test_feature");
        if (e.value("sourceKind", std::string()) == "class") kept = true;
    }
    CHECK(kept);   // an entitlement sourced elsewhere survives
    for (const auto& r : entity["resources"]["custom"]) CHECK_FALSE(r.value("id", std::string()) == "test_pool");
    CHECK(findChoiceConst(entity, "test_feature:unresolved_pick_1") == nullptr);
    CHECK(findChoiceConst(entity, "test_feature:already_done_1") != nullptr);   // resolved: left as history

    removeFeature(entity, "no-such-feature");   // a no-op, not a crash
}

TEST_CASE("dependentsOf finds a blocker only when a held option's own requires names the target", "[pooloptions][req-G06]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    spliceResolvedPoolChoice(
        doc, "dep_choice",
        {poolOption("opt_a", OrderedJson::array(), "feat_opt_a"),
         poolOption("opt_b", OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", "opt_a"}, {"label", "Option A"}}}), "feat_opt_b")},
        {"opt_a", "opt_b"});
    const auto blockers = dependentsOf(doc.entity(), "opt_a");
    REQUIRE(blockers.size() == 1);
    CHECK(blockers[0] == "opt_b");
    CHECK(dependentsOf(doc.entity(), "opt_b").empty());
}

TEST_CASE("replacePoolOption refuses when another held option depends on the one being replaced", "[pooloptions][req-G06]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    spliceResolvedPoolChoice(
        doc, "dep_choice",
        {poolOption("opt_a", OrderedJson::array(), "feat_opt_a"),
         poolOption("opt_b", OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", "opt_a"}, {"label", "Option A"}}}), "feat_opt_b"),
         poolOption("opt_c", OrderedJson::array(), "feat_opt_c")},
        {"opt_a", "opt_b"});
    const ChoiceResult result = replacePoolOption(doc, "dep_choice", "opt_a", "opt_c", srdItems());
    CHECK_FALSE(result.done);
    CHECK(result.note.find("opt_b") != std::string::npos);
    CHECK(hasFeature(doc.entity(), "feat_opt_a"));   // untouched
}

TEST_CASE("replacePoolOption rechecks the new option's own prerequisites against the state AFTER removal", "[pooloptions][req-G06]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    spliceResolvedPoolChoice(
        doc, "recheck_choice",
        {poolOption("opt_a", OrderedJson::array(), "feat_opt_a"),
         poolOption("opt_f", OrderedJson::array({OrderedJson{{"kind", "has_option"}, {"optionId", "opt_a"}, {"label", "Option A"}}}), "feat_opt_f")},
        {"opt_a"});
    // nothing depends on opt_a (dependentsOf passes), but opt_f itself requires opt_a -- which this very swap removes
    const ChoiceResult result = replacePoolOption(doc, "recheck_choice", "opt_a", "opt_f", srdItems());
    CHECK_FALSE(result.done);
    CHECK(result.note.find("requires") != std::string::npos);
    CHECK(hasFeature(doc.entity(), "feat_opt_a"));   // refused: untouched, not half-swapped
    CHECK_FALSE(hasFeature(doc.entity(), "feat_opt_f"));
}

TEST_CASE("replacePoolOption refuses a choice whose definition carries no replace rule", "[pooloptions][req-G06]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    // the fixture's own resolved skill choice ("fighter_skills_lvl_1" is unresolved there, so use a hand-made resolved,
    // non-replaceable one instead)
    OrderedJson& entity = doc.entity();
    OrderedJson def = OrderedJson{{"id", "plain"},
                                  {"kind", "skill"},
                                  {"count", 1},
                                  {"pool", OrderedJson::array({poolOption("s", OrderedJson::array(), "feat_s")})},
                                  {"grants", OrderedJson::array()},
                                  {"required", true},
                                  {"resolved", true}};
    entity["choices"].push_back(
        OrderedJson{{"id", "plain"}, {"definition", def}, {"grantedAt", 1}, {"resolved", true}, {"selections", OrderedJson::array({"s"})}});
    const ChoiceResult result = replacePoolOption(doc, "plain", "s", "anything", srdItems());
    CHECK_FALSE(result.done);
    CHECK(result.note.find("cannot be swapped") != std::string::npos);
}

TEST_CASE("Sorcerer Metamagic: a real pool-option swap against the bundled 2024 SRD content", "[pooloptions][req-G06]") {
    CharacterSpec spec;
    spec.id = "test-pool-sorcerer";
    spec.name = "Test Sorcerer";
    spec.rulesetId = "dnd5e-2024";
    spec.classId = "sorcerer_2024";
    spec.raceId = "human_2024";
    spec.backgroundId = "acolyte_2024";
    spec.level = 10;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) spec.stats[a] = 14;
    LevelRules rules;   // hpMode "fixed"
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), rules);
    REQUIRE(made.character.has_value());
    CharacterDocument doc = std::move(*made.character);

    // the class-level progression namespaces a queued choice "<classId>:<definitionId>_<level>"
    REQUIRE(findChoiceConst(doc.entity(), "sorcerer_2024:sorcerer_2024_metamagic_10_10") != nullptr);
    const ChoiceResult resolved = applyPoolChoice(doc, "sorcerer_2024:sorcerer_2024_metamagic_10_10", {"metamagic_careful", "metamagic_distant"}, srdItems());
    REQUIRE(resolved.done);
    CHECK(hasFeature(doc.entity(), "sorcerer_2024_metamagic_careful"));
    CHECK(hasFeature(doc.entity(), "sorcerer_2024_metamagic_distant"));

    SECTION("refuses swapping in an option already held") {
        const ChoiceResult result = replacePoolOption(doc, "sorcerer_2024:sorcerer_2024_metamagic_10_10", "metamagic_careful", "metamagic_distant", srdItems());
        CHECK_FALSE(result.done);
    }

    SECTION("swaps the option, updates selections, and the old feature is gone") {
        const ChoiceResult result =
            replacePoolOption(doc, "sorcerer_2024:sorcerer_2024_metamagic_10_10", "metamagic_careful", "metamagic_empowered", srdItems());
        REQUIRE(result.done);
        CHECK_FALSE(hasFeature(doc.entity(), "sorcerer_2024_metamagic_careful"));
        CHECK(hasFeature(doc.entity(), "sorcerer_2024_metamagic_empowered"));
        CHECK(hasFeature(doc.entity(), "sorcerer_2024_metamagic_distant"));   // the other pick is untouched

        const OrderedJson* choice = findChoiceConst(doc.entity(), "sorcerer_2024:sorcerer_2024_metamagic_10_10");
        REQUIRE(choice != nullptr);
        bool sawNew = false, sawOld = false;
        for (const auto& s : (*choice)["selections"]) {
            sawNew = sawNew || s.get<std::string>() == "metamagic_empowered";
            sawOld = sawOld || s.get<std::string>() == "metamagic_careful";
        }
        CHECK(sawNew);
        CHECK_FALSE(sawOld);
    }
}

// ── repeatable, target-bearing feature_pool options (C26) ──────────────────────────────────────────────────────────────

namespace {

CharacterDocument warlockWithEldritchBlast() {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e24-warlock_2024-L8.json");
    const ChoiceResult cantrip = applySpellChoice(doc, "warlock_2024:warlock_2024_cantrips_1_1", {"eldritch_blast"}, srdItems());
    REQUIRE(cantrip.done);
    return doc;
}

} // namespace

TEST_CASE("describePendingChoices lists a repeatable option once per eligible, not-yet-taken target", "[pooloptions][req-C26]") {
    CharacterDocument doc = warlockWithEldritchBlast();
    const OrderedJson described = describePendingChoices(doc, srdItems());
    const OrderedJson* invocations = nullptr;
    for (const auto& row : described) {
        if (row.value("id", std::string()) == "warlock_2024:warlock_2024_invocations_1_1") {
            invocations = &row;
            break;
        }
    }
    REQUIRE(invocations != nullptr);
    CHECK((*invocations)["mode"] == "pool");
    bool sawAgonizing = false, sawLessons = false;
    for (const auto& o : (*invocations)["options"]) {
        const std::string id = o.value("id", std::string());
        if (id == "invocation_agonizing_blast::eldritch_blast") {
            sawAgonizing = true;
            CHECK(o["unmet"].empty());
        }
        if (id.rfind("invocation_lessons_of_the_first_ones::", 0) == 0) sawLessons = true;
    }
    CHECK(sawAgonizing);
    CHECK(sawLessons);   // at least one real Origin feat is offered as a target
}

TEST_CASE("a repeatable option taken for a cantrip grants a per-target feature, and can be taken again for another", "[pooloptions][req-C26]") {
    CharacterDocument doc = warlockWithEldritchBlast();
    ChoiceResult result = applyPoolChoice(doc, "warlock_2024:warlock_2024_invocations_1_1", {"invocation_agonizing_blast::eldritch_blast"}, srdItems());
    INFO(result.note);
    REQUIRE(result.done);
    REQUIRE(hasFeature(doc.entity(), "warlock_2024_invocation_agonizing_blast::eldritch_blast"));
    bool named = false;
    for (const auto& f : doc.entity()["features"]) {
        if (f.value("id", std::string()) == "warlock_2024_invocation_agonizing_blast::eldritch_blast") {
            named = f.value("name", std::string()).find("Eldritch Blast") != std::string::npos;
        }
    }
    CHECK(named);

    // taking the SAME invocation again for the SAME target is refused (not a fresh pick, no second cantrip known)
    const ChoiceResult dup = applyPoolChoice(doc, "warlock_2024:warlock_2024_invocations_2_2", {"invocation_agonizing_blast::eldritch_blast"}, srdItems());
    CHECK_FALSE(dup.done);

    // an unknown cantrip, or one that doesn't qualify (no "damage" trait), is refused
    const ChoiceResult notKnown = applyPoolChoice(doc, "warlock_2024:warlock_2024_invocations_2_2", {"invocation_agonizing_blast::fire_bolt"}, srdItems());
    CHECK_FALSE(notKnown.done);
}

TEST_CASE("a repeatable option targeting an Origin feat also grants that feat's own feature", "[pooloptions][req-C26]") {
    CharacterDocument doc = warlockWithEldritchBlast();
    const ChoiceResult result =
        applyPoolChoice(doc, "warlock_2024:warlock_2024_invocations_1_1", {"invocation_lessons_of_the_first_ones::alert_2024"}, srdItems());
    INFO(result.note);
    REQUIRE(result.done);
    CHECK(hasFeature(doc.entity(), "warlock_2024_invocation_lessons_of_the_first_ones::alert_2024"));
    CHECK(hasFeature(doc.entity(), "warlock_2024_invocation_lessons_of_the_first_ones::alert_2024::feat"));

    // picking a non-Origin feat (or a made-up id) as the target is refused
    const ChoiceResult notOrigin =
        applyPoolChoice(doc, "warlock_2024:warlock_2024_invocations_2_2", {"invocation_lessons_of_the_first_ones::not_a_real_feat"}, srdItems());
    CHECK_FALSE(notOrigin.done);
}
