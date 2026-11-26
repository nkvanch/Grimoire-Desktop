// The SRD 5.1 Warlock's Eldritch Invocations and Mystic Arcanum are real picks in the shipped pack (found 2026-11-13: both were text
// only, while the 2024 Warlock offered them). The pack is built from the phone repo's src/content/classes/srd51Options.ts.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

#include <set>
#include <string>

using namespace grimoire;

namespace {

using testsupport::srd51Items;

CharacterDocument warlock(int level) {
    CharacterSpec s;
    s.id = "srd51-warlock-" + std::to_string(level);
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = "warlock";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 10}, {"dex", 14}, {"con", 14}, {"int", 10}, {"wis", 12}, {"cha", 16}};
    s.level = level;
    const CreationResult r = createCharacter(s, testsupport::ids(), srd51Items(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    return *r.character;
}

// the waiting choices whose id has these words in it
std::vector<OrderedJson> pendingWith(const CharacterDocument& doc, const std::string& part) {
    std::vector<OrderedJson> out;
    for (const auto& row : describePendingChoices(doc, srd51Items())) {
        if (row.value("id", std::string()).find(part) != std::string::npos) out.push_back(row);
    }
    return out;
}

const OrderedJson* optionOf(const OrderedJson& row, const std::string& id) {
    for (const auto& o : row["options"]) {
        if (o.value("id", std::string()) == id) return &o;
    }
    return nullptr;
}

} // namespace

TEST_CASE("a 5th-level SRD 5.1 warlock is asked for its three invocations, and a pact invocation waits for its pact", "[srd51][warlock]") {
    CharacterDocument doc = warlock(5);
    const auto picks = pendingWith(doc, "invocations");
    REQUIRE(picks.size() == 2);   // two at 2nd level, one more at 5th
    int count = 0;
    for (const auto& p : picks) count += p.value("count", 0);
    CHECK(count == 3);
    REQUIRE(picks[0]["options"].size() == 32);

    const OrderedJson* thirsting = optionOf(picks[0], "invocation_thirsting_blade");
    REQUIRE(thirsting);
    CHECK((*thirsting)["unmet"] == OrderedJson::array({"Pact of the Blade"}));   // the level is met; the pact is not chosen yet
    const OrderedJson* armor = optionOf(picks[0], "invocation_armor_of_shadows");
    REQUIRE(armor);
    CHECK((*armor)["unmet"].empty());

    // the pact chosen, the invocation is open
    const auto pact = pendingWith(doc, "pact_boon");
    REQUIRE(pact.size() == 1);
    REQUIRE(applyPoolChoice(doc, pact[0]["id"].get<std::string>(), {"pact_of_the_blade"}, srd51Items()).done);
    const auto after = pendingWith(doc, "invocations");
    CHECK((*optionOf(after[0], "invocation_thirsting_blade"))["unmet"].empty());

    // an invocation that casts a spell at will puts the spell on the sheet
    REQUIRE(applyPoolChoice(doc, after[0]["id"].get<std::string>(), {"invocation_armor_of_shadows", "invocation_thirsting_blade"}, srd51Items()).done);
    bool hasMageArmor = false;
    for (const auto& f : doc.entity()["features"]) {
        for (const auto& e : f["effects"]) {
            if (e.value("type", std::string()) == "grant_spell" && e.contains("spellIds") && e["spellIds"].dump().find("mage_armor") != std::string::npos)
                hasMageArmor = true;
        }
    }
    CHECK(hasMageArmor);
}

TEST_CASE("an 11th-level SRD 5.1 warlock picks one 6th-level warlock spell as its Mystic Arcanum, cast free once per long rest", "[srd51][warlock]") {
    const CharacterDocument doc = warlock(11);
    const auto arcanum = pendingWith(doc, "arcanum");
    REQUIRE(arcanum.size() == 1);
    CHECK(arcanum[0]["count"] == 1);
    const auto options = arcanum[0]["options"];
    REQUIRE(options.size() == 7);   // the SRD's 6th-level warlock spells
    for (const auto& o : options) CHECK(o.value("detail", std::string()).rfind("Level 6", 0) == 0);

    bool pool = false;
    for (const auto& r : doc.entity()["resources"]["custom"]) {
        if (r.value("id", std::string()) == "mystic_arcanum_6") pool = r.value("max", 0) == 1 || r.value("maximum", 0) == 1;
    }
    CHECK(pool);
    CHECK(pendingWith(warlock(10), "arcanum").empty());
}

// found 2026-11-14: Plane Shift had no class list in the pack (so no arcanum offered it) and Gate listed the warlock, which it is only in 2024
TEST_CASE("the 7th-level arcanum offers Plane Shift, and the 9th-level one does not offer Gate", "[srd51][warlock]") {
    auto offered = [](int level, const std::string& part) {
        std::set<std::string> ids;
        for (const auto& row : pendingWith(warlock(level), part)) {
            for (const auto& o : row["options"]) ids.insert(o.value("id", std::string()));
        }
        return ids;
    };
    const auto seventh = offered(13, "arcanum_7");
    CHECK(seventh.count("plane_shift") == 1);
    CHECK(seventh.count("forcecage") == 1);
    CHECK(seventh.count("teleport") == 0);   // a bard, sorcerer and wizard spell
    const auto ninth = offered(17, "arcanum_9");
    CHECK_FALSE(ninth.empty());
    CHECK(ninth.count("gate") == 0);
}
