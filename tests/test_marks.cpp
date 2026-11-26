// A lasting mark on a target (engine gaps, Task 3): an ability puts a named effect on a target, and the character keeps it through fights, rests
// of the other kind, closing the app, until its end comes or the player ends it.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/Marks.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fighter() {
    CharacterSpec spec;
    spec.id = "mark-fighter";
    spec.name = "Mark Fighter";
    spec.rulesetId = "dnd5e-2014";
    spec.classId = "fighter";
    spec.raceId = "human";
    spec.backgroundId = "acolyte";
    spec.level = 3;
    spec.stats = {{"str", 15}, {"dex", 12}, {"con", 14}, {"int", 8}, {"wis", 10}, {"cha", 10}};
    CreationResult made = createCharacter(spec, testsupport::ids(), srdItems(), LevelRules{});
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

// an ability that puts "Marked" on a target; `until` is a trackUntil value, `records` adds up the damage
std::string addMarker(CharacterDocument& doc, const std::string& until, bool records = false, const std::string& recordUntil = "none") {
    OrderedJson t = newDraftTrait("Mark Prey", "t1");
    t["effectKind"] = "resource_ability";
    t["uses"] = "9";
    t["trackEffectName"] = "Marked";
    t["trackUntil"] = until;
    if (records) {
        t["trackRecords"] = true;
        t["trackRecordUntil"] = recordUntil;
    }
    const std::string id = addCustomFeature(doc, t, "player", 1, &srdItems());
    REQUIRE_FALSE(id.empty());
    return id;
}

void use(CharacterDocument& doc, const std::string& featureId) {
    CardUse u;
    u.featureId = featureId;
    const CardUseResult r = useActionCard(doc, u, &srdItems());
    INFO(r.note);
    REQUIRE(r.used);
    doc.entity()["turnState"] = OrderedJson::object();   // a fresh turn, so the next use is not blocked by the action just spent
}

OrderedJson marks(const CharacterDocument& doc) { return marksOf(doc.entity()); }

} // namespace

TEST_CASE("using the ability puts a mark on the character", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "long_rest"));
    const OrderedJson list = marks(doc);
    REQUIRE(list.size() == 1);
    CHECK(list[0].value("name", std::string()) == "Marked");
    CHECK(list[0].value("status", std::string()) == "active");
    CHECK(list[0].value("endsText", std::string()) == "until a long rest");
    CHECK(list[0].value("targetName", std::string()).empty());
}

TEST_CASE("a mark until a long rest survives a short rest", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "long_rest"));
    REQUIRE(takeRest(doc, RestKind::Short, &srdItems()).changed);
    CHECK(marks(doc).size() == 1);
    REQUIRE(takeRest(doc, RestKind::Long, &srdItems()).changed);
    CHECK(marks(doc).empty());
}

TEST_CASE("a mark until a short rest ends at either rest", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "short_rest"));
    REQUIRE(takeRest(doc, RestKind::Short, &srdItems()).changed);
    CHECK(marks(doc).empty());

    use(doc, addMarker(doc, "short_rest"));
    REQUIRE(takeRest(doc, RestKind::Long, &srdItems()).changed);
    CHECK(marks(doc).empty());
}

TEST_CASE("a mark that is ended by hand stays through both rests", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "none"));
    REQUIRE(takeRest(doc, RestKind::Short, &srdItems()).changed);
    REQUIRE(takeRest(doc, RestKind::Long, &srdItems()).changed);
    const OrderedJson list = marks(doc);
    REQUIRE(list.size() == 1);
    CHECK(list[0].value("endsText", std::string()) == "until you end it");
    const std::string id = list[0].value("id", std::string());
    REQUIRE(endMark(doc, id));
    CHECK(marks(doc).empty());
    CHECK_FALSE(endMark(doc, id));   // already gone
}

TEST_CASE("a mark timed by turn is due when its turn comes and stays until ended", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "end_of_this_turn"));
    CHECK(marks(doc)[0].value("status", std::string()) == "active");
    doc.entity()["turnCounter"] = doc.entity().value("turnCounter", 0) + 1;
    const OrderedJson list = marks(doc);
    REQUIRE(list.size() == 1);
    CHECK(list[0].value("status", std::string()) == "due");
    REQUIRE(endMark(doc, list[0].value("id", std::string())));
    CHECK(marks(doc).empty());
}

TEST_CASE("a long rest ends the marks that were timed by turn", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "end_of_next_turn"));
    REQUIRE(takeRest(doc, RestKind::Long, &srdItems()).changed);
    CHECK(marks(doc).empty());   // the turn counter starts over, so the mark could never come due again
}

TEST_CASE("a mark survives a save and a reload", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "long_rest", true));
    REQUIRE(setMarkTarget(doc, marks(doc)[0].value("id", std::string()), "Orc chief"));
    REQUIRE(addMarkDamage(doc, marks(doc)[0].value("id", std::string()), 7));
    auto reread = CharacterDocument::parse(doc.serialize());
    REQUIRE(reread.ok());
    const OrderedJson list = marksOf(reread.document->entity());
    REQUIRE(list.size() == 1);
    CHECK(list[0].value("targetName", std::string()) == "Orc chief");
    CHECK(list[0].value("recordedDamage", 0) == 7);
    CHECK(list[0].value("endsText", std::string()) == "until a long rest");
}

TEST_CASE("a mark is named for its target and the name can change", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "none"));
    const std::string id = marks(doc)[0].value("id", std::string());
    REQUIRE(setMarkTarget(doc, id, "  Orc chief "));
    CHECK(marks(doc)[0].value("targetName", std::string()) == "Orc chief");
    REQUIRE(setMarkTarget(doc, id, "Goblin"));
    CHECK(marks(doc)[0].value("targetName", std::string()) == "Goblin");
    CHECK_FALSE(setMarkTarget(doc, "te_99", "x"));
    CHECK_FALSE(setMarkTarget(doc, id, " Goblin "));   // the same name once trimmed: nothing changes
}

TEST_CASE("damage the target takes is added up across fights", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "long_rest", true));
    const std::string id = marks(doc)[0].value("id", std::string());
    REQUIRE(addMarkDamage(doc, id, 5));
    REQUIRE(takeRest(doc, RestKind::Short, &srdItems()).changed);   // a fight ended, a rest went by
    REQUIRE(addMarkDamage(doc, id, 3));
    CHECK(marks(doc)[0].value("recordedDamage", 0) == 8);
    CHECK_FALSE(addMarkDamage(doc, id, 0));
    CHECK_FALSE(addMarkDamage(doc, id, -4));
    CHECK(marks(doc)[0].value("recordedDamage", 0) == 8);
}

TEST_CASE("a mark that does not add up damage refuses it", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "none"));
    CHECK_FALSE(addMarkDamage(doc, marks(doc)[0].value("id", std::string()), 5));
}

TEST_CASE("adding up damage stops when its window closes, and the total is kept", "[marks]") {
    CharacterDocument doc = fighter();
    use(doc, addMarker(doc, "none", true, "end_of_this_turn"));
    const std::string id = marks(doc)[0].value("id", std::string());
    REQUIRE(addMarkDamage(doc, id, 4));
    doc.entity()["turnCounter"] = doc.entity().value("turnCounter", 0) + 1;
    CHECK_FALSE(addMarkDamage(doc, id, 4));
    const OrderedJson list = marks(doc);
    CHECK(list[0].value("recordedDamage", 0) == 4);
    CHECK_FALSE(list[0].value("recording", true));
}

TEST_CASE("marks of two uses are two marks with their own ids", "[marks]") {
    CharacterDocument doc = fighter();
    const std::string id = addMarker(doc, "none");
    use(doc, id);
    use(doc, id);
    const OrderedJson list = marks(doc);
    REQUIRE(list.size() == 2);
    CHECK(list[0].value("id", std::string()) != list[1].value("id", std::string()));
}

TEST_CASE("the effect written to the feature keeps the phone's shape", "[marks]") {
    // the phone reads the same effect and would turn any "until" it does not know into a turn count, so the rest-based end is another member
    CharacterDocument doc = fighter();
    const std::string id = addMarker(doc, "long_rest");
    bool found = false;
    for (const auto& f : doc.entity()["features"]) {
        if (f.value("id", std::string()) != id) continue;
        for (const auto& e : f["abilityEffects"]) {
            if (e.value("type", std::string()) != "track_effect") continue;
            found = true;
            CHECK_FALSE(e.contains("until"));
            CHECK(e.value("endsOn", std::string()) == "long_rest");
        }
    }
    CHECK(found);
}

TEST_CASE("ending a mark takes every entry with its id", "[marks][review]") {
    CharacterDocument doc = fighter();
    doc.entity()["trackedEffects"] = OrderedJson::array(
        {OrderedJson{{"id", "te_1"}, {"name", "A"}}, OrderedJson{{"id", "te_1"}, {"name", "B"}}, OrderedJson{{"id", "te_2"}, {"name", "C"}}});
    REQUIRE(endMark(doc, "te_1"));
    const OrderedJson list = marks(doc);
    REQUIRE(list.size() == 1);
    CHECK(list[0].value("name", std::string()) == "C");
}
