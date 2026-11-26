// A 2014 background gives its starting equipment and gold (the phone app since 6a48992; found on the desktop 2026-11-18: no 2014 background
// gave any gear or gold). The kit is a choice the background queues, in the pack; taking it puts the items in the bag and the gold in the purse.
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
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

CharacterDocument acolyteFighter() {
    CharacterSpec s;
    s.id = "kit-2014";
    s.name = "Probe";
    s.rulesetId = "dnd5e-2014";
    s.classId = "fighter";
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 15}, {"dex", 13}, {"con", 13}, {"int", 9}, {"wis", 9}, {"cha", 7}};
    s.level = 1;
    const CreationResult r = createCharacter(s, testsupport::ids(), srd51Items(), LevelRules{});
    INFO(r.error);
    REQUIRE(r.character.has_value());
    return *r.character;
}

int goldOf(const CharacterDocument& doc) {
    const OrderedJson& inventory = doc.entity()["inventory"];
    return inventory.contains("currency") && inventory["currency"].is_object() ? intMember(inventory["currency"], "gp") : 0;
}

std::set<std::string> carriedBy(const CharacterDocument& doc) {
    std::set<std::string> ids;
    for (const auto& item : doc.entity()["inventory"]["carried"]) ids.insert(textMember(item, "itemId"));
    return ids;
}

} // namespace

TEST_CASE("a new 2014 acolyte is offered its background's kit, and taking it gives the items and 15 gold pieces", "[creation][background][kit-2014]") {
    CharacterDocument doc = acolyteFighter();
    const int goldBefore = goldOf(doc);
    const std::set<std::string> carriedBefore = carriedBy(doc);

    std::string choiceId, optionId;
    for (const auto& choice : describePendingChoices(doc, srd51Items())) {
        if (textMember(choice, "id").find("acolyte_equipment") == std::string::npos) continue;
        choiceId = textMember(choice, "id");
        CHECK(textMember(choice, "mode") != "unsupported");
        REQUIRE(choice.contains("options"));
        REQUIRE(choice["options"].size() == 1);
        optionId = textMember(choice["options"][0], "id");
    }
    REQUIRE_FALSE(choiceId.empty());

    const ChoiceResult taken = resolveEquipmentChoice(doc, testsupport::ids(), choiceId, optionId, {}, srd51Items());
    INFO(taken.note);
    REQUIRE(taken.done);
    CHECK(goldOf(doc) == goldBefore + 15);
    const std::set<std::string> carried = carriedBy(doc);
    for (const char* id : {"holy_symbol", "book", "pouch"}) {
        INFO(id);
        CHECK(carried.count(id) == 1);
    }
    CHECK(carried.size() >= carriedBefore.size());
    for (const auto& choice : describePendingChoices(doc, srd51Items())) CHECK(textMember(choice, "id") != choiceId);   // it no longer waits
}
