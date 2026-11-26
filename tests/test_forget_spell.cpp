// Removing a spell after creation: gone from the lists, its grants taken back, a choice that picked it no longer records it, and nothing later (a
// reconcile, another spell being granted) brings it back. As the phone app since b951f5b (forgetSpell.test.ts); found 2026-11-15: the desktop had no
// way to remove a spell.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace grimoire;

namespace {

using testsupport::srd51Items;

CharacterDocument sorcerer() {
    CharacterSpec s;
    s.id = "s";
    s.name = "S";
    s.rulesetId = "dnd5e-2014";
    s.classId = "sorcerer";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 8}, {"dex", 14}, {"con", 14}, {"int", 10}, {"wis", 10}, {"cha", 16}};
    s.level = 3;
    CreationResult r = createCharacter(s, testsupport::ids(), srd51Items(), LevelRules{});
    REQUIRE(r.character.has_value());
    reconcileEntity(*r.character, &srd51Items());
    return std::move(*r.character);
}

bool holds(const CharacterDocument& d, const std::string& id) {
    const OrderedJson& e = d.entity();
    for (const char* list : {"cantrips", "known", "prepared"})
        for (const auto& s : e["spellcasting"].value(list, OrderedJson::array()))
            if (s.is_string() && s.get<std::string>() == id) return true;
    for (const auto& x : e.value("entitlements", OrderedJson::array()))
        if (x.value("key", std::string()) == id) return true;
    return false;
}

void grant(CharacterDocument& d, const std::string& kind, const std::string& id, const std::string& choiceId = std::string()) {
    OrderedJson rec{{"kind", kind}, {"key", id}, {"sourceKind", "class"}, {"sourceId", "sorcerer"}};
    if (!choiceId.empty()) rec["choiceId"] = choiceId;
    grantEntitlement(d.entity(), rec, &srd51Items());
    reconcileEntity(d, &srd51Items());
}

} // namespace

TEST_CASE("a spell added after creation is removed, and stays removed", "[spells][forget]") {
    CharacterDocument d = sorcerer();
    grant(d, "spell_access", "magic_missile");
    REQUIRE(holds(d, "magic_missile"));
    REQUIRE(forgetSpell(d.entity(), "magic_missile", &srd51Items()));
    reconcileEntity(d, &srd51Items());
    CHECK_FALSE(holds(d, "magic_missile"));
    grant(d, "spell_access", "shield");
    CHECK_FALSE(holds(d, "magic_missile"));
    CHECK(holds(d, "shield"));
}

TEST_CASE("a spell a resolved choice picked leaves the choice record too; its other picks stay", "[spells][forget]") {
    CharacterDocument d = sorcerer();
    d.entity()["choices"].push_back(
        OrderedJson::parse(R"({"id":"c1","resolved":true,"selections":["fire_bolt","light"],"sourceKind":"class","sourceId":"sorcerer",
        "definition":{"id":"c1","prompt":"Choose 2 cantrips","kind":"spell","count":2,"pool":"all","grants":[],"required":true,"resolved":true}})"));
    for (const char* id : {"fire_bolt", "light"}) grant(d, "cantrip_access", id, "c1");
    REQUIRE(forgetSpell(d.entity(), "fire_bolt", &srd51Items()));
    reconcileEntity(d, &srd51Items());
    CHECK_FALSE(holds(d, "fire_bolt"));
    CHECK(holds(d, "light"));
    for (const auto& c : d.entity()["choices"])
        if (c.value("id", std::string()) == "c1") CHECK(c["selections"] == OrderedJson::array({"light"}));
}

TEST_CASE("a spell the character does not hold changes nothing", "[spells][forget]") {
    CharacterDocument d = sorcerer();
    const std::string before = d.serialize();
    CHECK_FALSE(forgetSpell(d.entity(), "wish", &srd51Items()));
    CHECK(d.serialize() == before);
}
