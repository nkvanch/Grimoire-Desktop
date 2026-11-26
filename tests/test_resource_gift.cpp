// Giving a resource to another character (engine gaps, Task 5): a use of a giftable pool leaves the giver and is held by the receiver, both
// changed or neither; the receiver spends it, gives it back, or loses it at the rest it names.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/ResourceGift.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument character(const std::string& id, const std::string& name) {
    auto parsed = CharacterDocument::parse(testsupport::readFixture("synthetic/choices-5e-fighter-L1.json"));
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["id"] = id;
    doc.entity()["identity"]["name"] = name;
    return doc;
}

// a bard-like pool that can be given away
void addInspiration(CharacterDocument& doc, int current, int maximum, const std::string& endsOn = "long_rest") {
    doc.entity()["resources"]["custom"].push_back(OrderedJson{{"id", "inspiration"},
                                                              {"name", "Bardic Inspiration"},
                                                              {"current", current},
                                                              {"maximum", maximum},
                                                              {"recharge", "long_rest"},
                                                              {"giftable", OrderedJson{{"label", "Bardic Inspiration die"}, {"endsOn", endsOn}}}});
}

int current(const CharacterDocument& doc, const std::string& id) {
    for (const auto& r : doc.entity()["resources"]["custom"])
        if (r.value("id", std::string()) == id) return r.value("current", -1);
    return -1;
}

OrderedJson gifts(const CharacterDocument& doc) { return receivedGiftsOf(doc.entity()); }

} // namespace

TEST_CASE("a gift moves uses from one character to another", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 3, 3);
    const GiftResult r = giveResource(bard, fighter, "inspiration", 1);
    INFO(r.reason);
    REQUIRE(r.ok);
    CHECK(current(bard, "inspiration") == 2);
    const OrderedJson held = gifts(fighter);
    REQUIRE(held.size() == 1);
    CHECK(held[0].value("label", std::string()) == "Bardic Inspiration die");
    CHECK(held[0].value("fromName", std::string()) == "Lyra");
    CHECK(held[0].value("fromId", std::string()) == "bard");
    CHECK(held[0].value("uses", 0) == 1);
    CHECK(held[0].value("endsText", std::string()) == "until a long rest");
}

TEST_CASE("a gift cannot be more than is left, nothing, or from a pool that cannot be given", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 1, 3);
    bard.entity()["resources"]["custom"].push_back(OrderedJson{{"id", "ki"}, {"name", "Ki"}, {"current", 4}, {"maximum", 4}});
    CHECK_FALSE(giveResource(bard, fighter, "inspiration", 2).ok);
    CHECK_FALSE(giveResource(bard, fighter, "inspiration", 0).ok);
    CHECK_FALSE(giveResource(bard, fighter, "inspiration", -1).ok);
    const GiftResult ki = giveResource(bard, fighter, "ki", 1);
    CHECK_FALSE(ki.ok);
    CHECK(ki.reason.find("cannot be given") != std::string::npos);
    CHECK_FALSE(giveResource(bard, fighter, "nothing", 1).ok);
}

TEST_CASE("a failed gift changes neither character", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 1, 3);
    const OrderedJson bardBefore = bard.entity();
    const OrderedJson fighterBefore = fighter.entity();
    REQUIRE_FALSE(giveResource(bard, fighter, "inspiration", 5).ok);
    CHECK(bard.entity() == bardBefore);
    CHECK(fighter.entity() == fighterBefore);
}

TEST_CASE("a character cannot give to themselves", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument same = character("bard", "Lyra");
    addInspiration(bard, 3, 3);
    CHECK_FALSE(giveResource(bard, same, "inspiration", 1).ok);
    CHECK(current(bard, "inspiration") == 3);
}

TEST_CASE("a received gift is spent one use at a time and goes when used up", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 3, 3);
    REQUIRE(giveResource(bard, fighter, "inspiration", 2).ok);
    const std::string id = gifts(fighter)[0].value("id", std::string());
    REQUIRE(useGift(fighter, id));
    CHECK(gifts(fighter)[0].value("uses", 0) == 1);
    REQUIRE(useGift(fighter, id));
    CHECK(gifts(fighter).empty());
    CHECK_FALSE(useGift(fighter, id));
}

TEST_CASE("received gifts end at the rest they name", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 3, 3, "long_rest");
    REQUIRE(giveResource(bard, fighter, "inspiration", 1).ok);
    bard.entity()["resources"]["custom"][bard.entity()["resources"]["custom"].size() - 1]["giftable"]["endsOn"] = "short_rest";
    REQUIRE(giveResource(bard, fighter, "inspiration", 1).ok);
    REQUIRE(gifts(fighter).size() == 2);
    REQUIRE(takeRest(fighter, RestKind::Short, &srdItems()).changed);
    REQUIRE(gifts(fighter).size() == 1);
    CHECK(gifts(fighter)[0].value("endsText", std::string()) == "until a long rest");
    REQUIRE(takeRest(fighter, RestKind::Long, &srdItems()).changed);
    CHECK(gifts(fighter).empty());
}

TEST_CASE("a gift that lasts until it is used survives both rests", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 3, 3, "manual");
    REQUIRE(giveResource(bard, fighter, "inspiration", 1).ok);
    REQUIRE(takeRest(fighter, RestKind::Short, &srdItems()).changed);
    REQUIRE(takeRest(fighter, RestKind::Long, &srdItems()).changed);
    REQUIRE(gifts(fighter).size() == 1);
    CHECK(gifts(fighter)[0].value("endsText", std::string()) == "until it is used");
}

TEST_CASE("a gift given back returns its uses to the giver, never past the maximum", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 3, 3);
    REQUIRE(giveResource(bard, fighter, "inspiration", 2).ok);
    REQUIRE(current(bard, "inspiration") == 1);
    const std::string id = gifts(fighter)[0].value("id", std::string());
    const GiftResult back = returnGift(fighter, bard, id);
    INFO(back.reason);
    REQUIRE(back.ok);
    CHECK(gifts(fighter).empty());
    CHECK(current(bard, "inspiration") == 3);

    // the giver rested in the meantime: what comes back stops at the maximum
    REQUIRE(giveResource(bard, fighter, "inspiration", 2).ok);
    for (auto& r : bard.entity()["resources"]["custom"])
        if (r.value("id", std::string()) == "inspiration") r["current"] = 3;
    REQUIRE(returnGift(fighter, bard, gifts(fighter)[0].value("id", std::string())).ok);
    CHECK(current(bard, "inspiration") == 3);
}

TEST_CASE("a gift can only be given back to the one who gave it", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    CharacterDocument other = character("rogue", "Nim");
    addInspiration(bard, 3, 3);
    addInspiration(other, 3, 3);
    REQUIRE(giveResource(bard, fighter, "inspiration", 1).ok);
    const std::string id = gifts(fighter)[0].value("id", std::string());
    const OrderedJson fighterBefore = fighter.entity();
    CHECK_FALSE(returnGift(fighter, other, id).ok);
    CHECK(fighter.entity() == fighterBefore);
    CHECK(current(other, "inspiration") == 3);
}

TEST_CASE("two gifts are two entries with their own ids", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 3, 3);
    REQUIRE(giveResource(bard, fighter, "inspiration", 1).ok);
    REQUIRE(giveResource(bard, fighter, "inspiration", 1).ok);
    const OrderedJson held = gifts(fighter);
    REQUIRE(held.size() == 2);
    CHECK(held[0].value("id", std::string()) != held[1].value("id", std::string()));
}

TEST_CASE("a gift survives a save and a reload, and unknown members are kept", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    addInspiration(bard, 3, 3);
    REQUIRE(giveResource(bard, fighter, "inspiration", 1).ok);
    auto reread = CharacterDocument::parse(fighter.serialize());
    REQUIRE(reread.ok());
    REQUIRE(receivedGiftsOf(reread.document->entity()).size() == 1);
    CHECK(reread.document->serialize() == fighter.serialize());
}

TEST_CASE("a trait marked giftable makes a pool that can be given", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    CharacterDocument fighter = character("fighter", "Brom");
    OrderedJson t = newDraftTrait("Inspire", "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = "2";
    t["canGive"] = true;
    t["giftLabel"] = "Inspiration die";
    t["giftEndsOn"] = "short_rest";
    const std::string feature = addCustomFeature(bard, t, "player", 1, &srdItems());
    REQUIRE_FALSE(feature.empty());
    std::string poolId;
    for (const auto& r : bard.entity()["resources"]["custom"]) {
        if (r.value("sourceId", std::string()) == feature) poolId = r.value("id", std::string());
    }
    REQUIRE_FALSE(poolId.empty());
    REQUIRE(giveResource(bard, fighter, poolId, 1).ok);
    CHECK(gifts(fighter)[0].value("label", std::string()) == "Inspiration die");
    CHECK(gifts(fighter)[0].value("endsText", std::string()) == "until a short rest");
}

TEST_CASE("a trait that is not giftable compiles as before", "[gifts]") {
    CharacterDocument bard = character("bard", "Lyra");
    OrderedJson t = newDraftTrait("Inspire", "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = "2";
    const std::string feature = addCustomFeature(bard, t, "player", 1, &srdItems());
    for (const auto& r : bard.entity()["resources"]["custom"]) {
        if (r.value("sourceId", std::string()) == feature) CHECK_FALSE(r.contains("giftable"));
    }
}
