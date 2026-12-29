// A class can bring its own levels (rawProgression). The hit die is the class's: a level says it only when it is another one. The import checks every level, so
// a file with a broken one is refused with the place named (the phone app's classLevels.test.ts).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace grimoire;

namespace {

using Errors = std::vector<std::string>;

OrderedJson warden(const std::string& levels) {
    return OrderedJson{{"id", "warden"},
                       {"name", "Warden"},
                       {"hitDie", 10},
                       {"features", OrderedJson::array()},
                       {"rawProgression", OrderedJson{{"classId", "warden"}, {"entries", OrderedJson::parse(levels)}}}};
}

Errors classErrors(const std::string& levels) { return validateClass(warden(levels)).errors; }

Errors subclassErrors(const std::string& levels) {
    return validateSubclass(OrderedJson{{"id", "order"}, {"name", "Order"}, {"classId", "warden"}, {"entries", OrderedJson::parse(levels)}}).errors;
}

}   // namespace

TEST_CASE("a level that names no hit die has its class's", "[class-levels][hp]") {
    ItemCatalog catalog;
    catalog.setHomebrew("class", warden(R"([{"level":1,"choices":[],"grants":[]},{"level":2,"hpDie":8},{"level":3},{"level":4,"hpDie":0}])"));
    // level 5 only its subclass has
    catalog.setHomebrew("subclass", OrderedJson::parse(R"({"id":"order","name":"Order","classId":"warden","entries":[{"level":5,"choices":[],"grants":[]}]})"));
    auto parsed = CharacterDocument::parse(scratchCharacter().dump());
    REQUIRE(parsed.ok());
    CharacterDocument doc = *parsed.document;
    doc.entity()["identity"]["level"] = 0;
    doc.entity()["resources"]["hp"] = OrderedJson{{"current", 0}, {"maximum", 0}, {"temp", 0}};
    LevelRules rules;
    rules.hpMode = "max";
    const auto up = [&] {
        const LevelUpResult step = levelUpClass(doc, testsupport::ids(), "warden", catalog, rules);
        INFO(step.note);
        REQUIRE(step.done);
    };
    for (int i = 0; i < 4; ++i) up();
    CHECK(testsupport::maxHp(doc) == 10 + 8 + 10 + 10);   // Constitution 10
    doc.entity()["identity"]["classes"][0]["subclassId"] = "order";
    up();
    CHECK(testsupport::maxHp(doc) == 10 + 8 + 10 + 10 + 10);
}

TEST_CASE("the levels a class brings are checked one by one", "[class-levels][homebrew]") {
    CHECK(classErrors(R"([{"level":1,"choices":[],"grants":[]},{"level":2,"choices":[],"grants":[]}])").empty());
    CHECK(classErrors(R"([{"level":1},{"level":2},{"level":3,"hpDie":0}])").empty());   // a level with nothing in it, one that names no die
    CHECK(classErrors(R"("none")") == Errors{"rawProgression.entries: must be a list of levels"});
    CHECK(classErrors("[]") == Errors{"rawProgression.entries: has no level 1"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"hpDie":7}])") == Errors{"level 2: the hit die must be 4, 6, 8, 10, or 12"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"hpDie":"d8"}])") == Errors{"level 2: the hit die must be 4, 6, 8, 10, or 12"});
    CHECK(classErrors(R"([{"level":1},{"level":1}])") == Errors{"level 1: is there twice"});
    CHECK(classErrors(R"([{"level":1},{"level":21}])") == Errors{"rawProgression.entries[1]: the level must be a whole number from 1 to 20"});
    CHECK(classErrors(R"([{"level":1},{"level":1.5}])") == Errors{"rawProgression.entries[1]: the level must be a whole number from 1 to 20"});
    CHECK(classErrors(R"([{"level":1},null])") == Errors{"rawProgression.entries[1]: must be a level"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"grants":{}}])") == Errors{"level 2: grants must be a list"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"choices":"x"}])") == Errors{"level 2: choices must be a list"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"grants":[null]}])") == Errors{"level 2: grants[0] must have a kind and a value"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"grants":[{"kind":"resource","value":{"resourceId":"x","name":"X"}}]}])") ==
          Errors{"level 2: grants[0] must say how many uses \"X\" has"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"grants":[{"kind":"feature","value":{"id":"x","name":"X","effects":[]}}]}])") ==
          Errors{"level 2: grants[0] has a feature that is not complete: source: required"});
    CHECK(classErrors(R"([{"level":1},{"level":2,"choices":[{"id":"a"}]}])") == Errors{"level 2: choices[0] must have an id, a kind and a count"});
    CHECK(classErrors(R"([{"level":1,"grants":[{"kind":"starting_item","value":"dagger"}]}])").empty());   // an item is given by its id
}

TEST_CASE("the levels of a subclass are checked too, and may start later", "[class-levels][homebrew]") {
    CHECK(subclassErrors(R"([{"level":3},{"level":7}])").empty());
    CHECK(subclassErrors(R"([{"level":3},{"level":3}])") == Errors{"level 3: is there twice"});
    CHECK(subclassErrors(R"([{"level":3},{"level":7,"grants":[{"kind":"resource","value":{"resourceId":"x","name":"X"}}]}])") ==
          Errors{"level 7: grants[0] must say how many uses \"X\" has"});
}
