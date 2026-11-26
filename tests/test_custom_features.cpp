// A feature added by hand (phone-parity wave 2, Task 8, D9): a grant with source "custom", marked as added by hand, removable, kept through a
// level-up.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/FeatureModes.h"
#include "core/ruleset/dnd5e/rules/ItemCustomize.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"

#include <catch2/catch_test_macros.hpp>

#include <set>

using testsupport::hasFeature;

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighter(int level = 1) {
    CharacterSpec spec;
    spec.id = "custom-fighter";
    spec.name = "Custom Fighter";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = level;
    spec.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 8}, {"wis", 10}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

// +2 Dexterity: 12 -> 14 moves the modifier, so initiative shows it
OrderedJson dexTrait(const std::string& name) {
    OrderedJson t = newDraftTrait(name, "t1");
    t["effectKind"] = "ability_score";
    t["abilityTarget"] = "dex";
    t["abilityAmount"] = "2";
    return t;
}

// a use-limited ability with its own pool
OrderedJson poolTrait(const std::string& name, const std::string& uses, const std::string& scaling = "") {
    OrderedJson t = newDraftTrait(name, "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = uses;
    if (!scaling.empty()) t["usesScaling"] = scaling;
    return t;
}

// the pools a hand-added feature owns: their maximums
std::vector<int> poolsOf(const CharacterDocument& doc, const std::string& featureId) {
    std::vector<int> out;
    for (const auto& r : doc.entity()["resources"].value("custom", OrderedJson::array())) {
        if (r.value("sourceKind", std::string()) == "custom" && r.value("sourceId", std::string()) == featureId) out.push_back(r.value("maximum", 0));
    }
    return out;
}

int initiative(const CharacterDocument& doc) { return recomputeDerived(doc, &srdItems()).derived.value("initiative", 0); }

} // namespace

TEST_CASE("a feature added by hand is the character's, marked as added by hand, and stays through a level-up", "[custom-feature]") {
    CharacterDocument doc = fighter();
    const int before = initiative(doc);
    const std::string id = addCustomFeature(doc, dexTrait("Lucky Charm"), "player", 1000, &srdItems());
    REQUIRE_FALSE(id.empty());

    const auto custom = customFeaturesOf(doc.entity());
    REQUIRE(custom.size() == 1);
    CHECK(custom[0].value("id", std::string()) == id);
    CHECK(custom[0].value("name", std::string()) == "Lucky Charm");
    CHECK(custom[0]["source"].value("kind", std::string()) == "custom");
    CHECK(custom[0].value("addedBy", std::string()) == "player");
    CHECK(custom[0].value("addedAt", int64_t(0)) == 1000);
    CHECK(initiative(doc) == before + 1);

    REQUIRE(levelUpClass(doc, testsupport::ids(), "fighter", srdItems(), LevelRules{}).done);
    CHECK(customFeaturesOf(doc.entity()).size() == 1);
    CHECK(initiative(doc) == before + 1);
}

TEST_CASE("removing a hand-added feature takes away exactly it", "[custom-feature]") {
    CharacterDocument doc = fighter();
    const int before = initiative(doc);
    const size_t classFeatures = doc.entity()["features"].size();
    const std::string first = addCustomFeature(doc, dexTrait("Charm"), "player", 1, &srdItems());
    const std::string second = addCustomFeature(doc, dexTrait("Charm"), "player", 2, &srdItems());   // the same name: its own id
    REQUIRE(first != second);

    CHECK(removeCustomFeature(doc, first));
    CHECK_FALSE(hasFeature(doc, first));
    CHECK(hasFeature(doc, second));
    CHECK(doc.entity()["features"].size() == classFeatures + 1);
    CHECK(initiative(doc) == before + 1);   // only the second one's bonus is left

    CHECK_FALSE(removeCustomFeature(doc, "nope"));
    CHECK(removeCustomFeature(doc, second));
    CHECK(initiative(doc) == before);
}

TEST_CASE("two hand-added features with the same name keep a pool each, and removing one leaves the other's", "[custom-feature]") {
    CharacterDocument doc = fighter();
    const std::string first = addCustomFeature(doc, poolTrait("Charm", "1"), "player", 1, &srdItems());
    const std::string second = addCustomFeature(doc, poolTrait("Charm", "3"), "player", 2, &srdItems());
    REQUIRE(first != second);
    CHECK(poolsOf(doc, first) == std::vector<int>{1});
    CHECK(poolsOf(doc, second) == std::vector<int>{3});
    REQUIRE(removeCustomFeature(doc, first, &srdItems()));
    CHECK(poolsOf(doc, first).empty());
    CHECK(poolsOf(doc, second) == std::vector<int>{3});
}

TEST_CASE("a hand-added pool that scales with the proficiency bonus is right as soon as it is added", "[custom-feature]") {
    CharacterDocument doc = fighter(5);   // proficiency bonus 3
    const std::string id = addCustomFeature(doc, poolTrait("Grit", "1", "proficiency"), "player", 1, &srdItems());
    CHECK(poolsOf(doc, id) == std::vector<int>{3});
}

TEST_CASE("a hand-added feature's name is kept without stray spaces, and no description stays empty", "[custom-feature][cleanup]") {
    CharacterDocument doc = fighter();
    OrderedJson t = dexTrait("  Lucky Charm  ");
    t["description"] = "";
    const std::string id = addCustomFeature(doc, t, "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    const auto f = customFeaturesOf(doc.entity());
    REQUIRE(f.size() == 1);
    CHECK(f[0].value("name", std::string()) == "Lucky Charm");
    CHECK(f[0].value("description", std::string()).empty());
}

// ── a DM's ruling (phone features, Task 4) ─────────────────────────────────────────────────────────────────────────────────

bool onAsCondition(const CharacterDocument& doc, const std::string& id) {
    for (const auto& c : doc.entity()["conditionMonitor"]["active"])
        if (c.value("id", std::string()) == id) return true;
    return false;
}

TEST_CASE("a permanent ruling is the DM's, stays, and is removed like a hand-added feature", "[custom-feature][ruling]") {
    CharacterDocument doc = fighter();
    const int before = initiative(doc);
    const std::string id = addRuling(doc, dexTrait("Blessed altar"), RulingDuration{"permanent", 0}, 2000, &srdItems());
    REQUIRE_FALSE(id.empty());
    const auto custom = customFeaturesOf(doc.entity());
    REQUIRE(custom.size() == 1);
    CHECK(custom[0].value("addedBy", std::string()) == "dm");
    CHECK(initiative(doc) == before + 1);
    REQUIRE(removeCustomFeature(doc, id, &srdItems()));
    CHECK(initiative(doc) == before);
}

TEST_CASE("a ruling for rounds is a timed condition: it counts down and ends with its effect", "[custom-feature][ruling]") {
    CharacterDocument doc = fighter();
    const int before = initiative(doc);
    const std::string id = addRuling(doc, dexTrait("Slippery floor"), RulingDuration{"rounds", 2}, 2000, &srdItems());
    REQUIRE_FALSE(id.empty());
    CHECK(onAsCondition(doc, id));
    CHECK(customFeaturesOf(doc.entity()).empty());   // it is a condition, not a hand-added feature
    CHECK(initiative(doc) == before + 1);
    tickDurations(doc, &srdItems());
    CHECK(onAsCondition(doc, id));
    CHECK(initiative(doc) == before + 1);
    tickDurations(doc, &srdItems());
    CHECK_FALSE(onAsCondition(doc, id));
    CHECK_FALSE(hasFeature(doc, id));
    CHECK(initiative(doc) == before);
}

TEST_CASE("a ruling until the next rest ends at a rest, and not at a short rest of nothing", "[custom-feature][ruling]") {
    CharacterDocument doc = fighter();
    const int before = initiative(doc);
    const std::string id = addRuling(doc, dexTrait("Blessing"), RulingDuration{"until_rest", 0}, 2000, &srdItems());
    REQUIRE_FALSE(id.empty());
    CHECK(initiative(doc) == before + 1);
    takeRest(doc, RestKind::Long, &srdItems());
    CHECK_FALSE(onAsCondition(doc, id));
    CHECK(initiative(doc) == before);
}

TEST_CASE("a timed ruling can be ended by hand", "[custom-feature][ruling]") {
    CharacterDocument doc = fighter();
    const int before = initiative(doc);
    const std::string id = addRuling(doc, dexTrait("Slippery floor"), RulingDuration{"rounds", 5}, 2000, &srdItems());
    REQUIRE_FALSE(id.empty());
    removeCondition(doc, id, &srdItems());
    CHECK_FALSE(onAsCondition(doc, id));
    CHECK(initiative(doc) == before);
}

TEST_CASE("a ruling with no name, or for no rounds, is refused and changes nothing", "[custom-feature][ruling]") {
    CharacterDocument doc = fighter();
    const std::string before = doc.serialize();
    CHECK(addRuling(doc, dexTrait("   "), RulingDuration{"permanent", 0}, 1, &srdItems()).empty());
    CHECK(addRuling(doc, dexTrait("Fog"), RulingDuration{"rounds", 0}, 1, &srdItems()).empty());
    CHECK(addRuling(doc, dexTrait("Fog"), RulingDuration{"minutes", 3}, 1, &srdItems()).empty());
    CHECK(doc.serialize() == before);
}

TEST_CASE("the same ruling given to several characters is one change on each", "[custom-feature][ruling]") {
    std::vector<CharacterDocument> party;
    for (int i = 0; i < 3; ++i) party.push_back(fighter());
    const int before = initiative(party[0]);
    for (auto& doc : party) REQUIRE_FALSE(addRuling(doc, dexTrait("Altar"), RulingDuration{"rounds", 3}, 5, &srdItems()).empty());
    for (const auto& doc : party) {
        CHECK(initiative(doc) == before + 1);
        CHECK(doc.entity()["conditionMonitor"]["active"].size() == 1);
    }
}

// modes made with the feature (the phone app since 1172904; found on the desktop 2026-11-18: modes could be made only on an item)
TEST_CASE("a feature added by hand can be given modes, the first in force until another is picked", "[custom-feature][modes]") {
    CharacterDocument doc = fighter();
    OrderedJson plain = newDraftTrait("Stance", "t1");
    const std::vector<ModeEdits> modes = {ModeEdits{"mode1", "Braced", {{"str", AbilityChange{"set", 19, std::nullopt}}}},
                                          ModeEdits{"mode2", "", {{"str", AbilityChange{"add", -4, 8.0}}}}};
    const std::string id = addCustomFeature(doc, plain, "player", 1000, &srdItems(), modes);
    REQUIRE_FALSE(id.empty());
    const std::vector<OrderedJson> added = customFeaturesOf(doc.entity());
    REQUIRE(added.size() == 1);
    REQUIRE(added[0].contains("modes"));
    REQUIRE(added[0]["modes"].size() == 2);
    CHECK(added[0]["modes"][0]["name"] == "Braced");
    CHECK(added[0]["modes"][1]["name"] == "Mode 2");   // a mode left unnamed is numbered

    const auto strOf = [&] {
        const auto derived = recomputeDerived(doc, &srdItems());
        return derived.abilityScores["str"].get<int>();
    };
    CHECK(strOf() == 19);   // the first mode: Strength set to 19 (16 with the human's +1)
    REQUIRE(setFeatureMode(doc.entity(), added[0], modeKey(id, ""), "mode2"));
    CHECK(strOf() == 12);   // the second: 16 changed by -4

    // none asked for: none made
    const std::string other = addCustomFeature(doc, newDraftTrait("Plain", "t1"), "player", 2000, &srdItems());
    for (const auto& f : customFeaturesOf(doc.entity()))
        if (f.value("id", std::string()) == other) CHECK_FALSE(f.contains("modes"));
}

// asked 2026-11-19: "add another language" beside "add another skill" and "add another tool" when making a character. A hand-added feature whose
// source grants the language, so removing it takes the language back.
TEST_CASE("another language is added by hand, and removing it takes the language away", "[custom-feature][language]") {
    CharacterDocument doc = fighter();
    auto languages = [&] {
        std::set<std::string> out;
        const auto native = recomputeDerived(doc, &srdItems());   // held: a loop over a member of the temporary would read freed memory
        for (const auto& l : native.languages) out.insert(l.get<std::string>());
        return out;
    };
    REQUIRE(languages().count("draconic") == 0);
    const std::string id = addExtraLanguage(doc, "draconic", 1000, &srdItems());
    REQUIRE_FALSE(id.empty());
    CHECK(languages().count("draconic") == 1);
    const std::vector<OrderedJson> added = customFeaturesOf(doc.entity());
    REQUIRE(added.size() == 1);
    CHECK(added[0]["name"] == "Extra language: Draconic");

    CHECK(addExtraLanguage(doc, "draconic", 2000, &srdItems()).empty());    // already spoken
    CHECK(addExtraLanguage(doc, "druidic", 2000, &srdItems()).empty());     // a secret language is not picked
    CHECK(addExtraLanguage(doc, "not_a_tongue", 2000, &srdItems()).empty());
    CHECK(customFeaturesOf(doc.entity()).size() == 1);

    REQUIRE(removeCustomFeature(doc, id, &srdItems()));
    CHECK(languages().count("draconic") == 0);
}
