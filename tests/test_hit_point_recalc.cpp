// CRE-01: the correction of hit points, on request. The automatic finding of the placeholder ten is exact on purpose and leaves alone a character whose maximum
// differs from the figure for any other reason (a homebrew class, a
// maximum set by hand). Asked for, the sheet can say what the levels give and set the maximum to it, as one step that Undo takes back.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/HitPointPlaceholder.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>

using testsupport::maxHp;

using namespace grimoire;

namespace {

using testsupport::srdItems;

// a homebrew class with a d10, as the window writes one
const ItemCatalog& withRunesmith() {
    static const ItemCatalog catalog = [] {
        ItemCatalog c = srdItems();
        OrderedJson draft = OrderedJson::object();
        draft["name"] = "Runesmith";
        draft["hitDie"] = 10;
        draft["hpAbility"] = "con";
        draft["isCaster"] = false;
        draft["levelFeatures"] = OrderedJson::array();
        OrderedJson cls = compileClassFields(draft, "runesmith");
        cls["features"] = OrderedJson::array();
        c.setHomebrew("class", cls);
        return c;
    }();
    return catalog;
}

CharacterDocument made(const ItemCatalog& catalog, const std::string& classId, int level, int startingHitPoints) {
    CharacterSpec s;
    s.id = "recalc-" + classId;
    s.name = "Recalc";
    s.rulesetId = "dnd5e-2014";
    s.classId = classId;
    s.raceId = "human";
    s.backgroundId = "acolyte";
    s.stats = {{"str", 10}, {"dex", 12}, {"con", 14}, {"int", 13}, {"wis", 15}, {"cha", 11}};
    s.level = level;
    LevelRules rules;
    rules.startingHitPoints = startingHitPoints;
    CreationResult r = createCharacter(s, testsupport::ids(), catalog, rules);
    REQUIRE(r.character.has_value());
    return std::move(*r.character);
}

int currentHp(const CharacterDocument& d) { return d.entity()["resources"]["hp"]["current"].get<int>(); }

LevelRules table(const std::string& mode = "fixed") {
    LevelRules r;
    r.hpMode = mode;
    return r;
}

}   // namespace

TEST_CASE("a character whose maximum is what its levels give is told so, and nothing is offered", "[hitpoints][cre-01][recalc]") {
    const CharacterDocument doc = made(srdItems(), "fighter", 5, 0);
    const HitPointCheck check = checkHitPoints(doc, srdItems(), table());
    CHECK(check.known);
    CHECK(check.difference == 0);
    CHECK(check.fromLevels == maxHp(doc));
    CharacterDocument copy = doc;
    CHECK_FALSE(recalculateHitPoints(copy, srdItems(), table()).done);
    CHECK(copy.serialize() == doc.serialize());
}

TEST_CASE("a maximum the automatic finding leaves alone can be recalculated on request", "[hitpoints][cre-01][recalc]") {
    // a maximum changed by hand differs from the levels' figure by something other than the placeholder ten: not claimed on its own
    CharacterDocument doc = made(srdItems(), "fighter", 5, 0);
    doc.entity()["resources"]["hp"]["maximum"] = maxHp(doc) + 7;
    CHECK(hitPointPlaceholderExcess(doc, srdItems(), table()) == 0);
    const HitPointCheck check = checkHitPoints(doc, srdItems(), table());
    REQUIRE(check.known);
    CHECK(check.difference == 7);

    const HitPointFix fix = recalculateHitPoints(doc, srdItems(), table());
    REQUIRE(fix.done);
    CHECK(maxHp(doc) == check.fromLevels);
    CHECK(currentHp(doc) <= maxHp(doc));
    CHECK(checkHitPoints(doc, srdItems(), table()).difference == 0);
    CHECK(doc.entity()["hpPlaceholderReviewed"] == true);   // settled: it is not asked again
}

TEST_CASE("a character at full health stays at full health when the maximum rises, and is held to the new maximum when it falls",
          "[hitpoints][cre-01][recalc]") {
    CharacterDocument up = made(srdItems(), "fighter", 5, 0);
    up.entity()["resources"]["hp"]["maximum"] = maxHp(up) - 6;   // six short, by hand, and at full health
    up.entity()["resources"]["hp"]["current"] = maxHp(up);
    const int oldMax = maxHp(up);
    REQUIRE(currentHp(up) == oldMax);
    const HitPointCheck check = checkHitPoints(up, srdItems(), table());
    REQUIRE(check.fromLevels > oldMax);   // the maximum rises
    REQUIRE(recalculateHitPoints(up, srdItems(), table()).done);
    CHECK(currentHp(up) == maxHp(up));

    CharacterDocument hurt = made(srdItems(), "fighter", 5, 10);   // ten too many, and wounded below the corrected maximum
    hurt.entity()["resources"]["hp"]["current"] = 4;
    REQUIRE(recalculateHitPoints(hurt, srdItems(), table()).done);
    CHECK(currentHp(hurt) == 4);   // not healed by a recalculation

    CharacterDocument full = made(srdItems(), "fighter", 5, 10);   // ten too many, at full health: held to the lower maximum
    REQUIRE(recalculateHitPoints(full, srdItems(), table()).done);
    CHECK(currentHp(full) == maxHp(full));
}

TEST_CASE("a homebrew class is recalculated from its own die", "[hitpoints][cre-01][recalc]") {
    CharacterDocument doc = made(withRunesmith(), "runesmith", 4, 0);
    doc.entity()["resources"]["hp"]["maximum"] = maxHp(doc) + 7;   // set by hand: the automatic finding claims only the placeholder ten
    CHECK(hitPointPlaceholderExcess(doc, withRunesmith(), table()) == 0);
    const HitPointCheck check = checkHitPoints(doc, withRunesmith(), table());
    REQUIRE(check.known);
    CHECK(check.fromLevels == (10 + 2) + 3 * (6 + 2));   // a d10 with Constitution 15's +2: the whole die, then the average of 6
    CHECK(check.difference == 7);
    REQUIRE(recalculateHitPoints(doc, withRunesmith(), table()).done);
    CHECK(maxHp(doc) == check.fromLevels);
}

TEST_CASE("a bonus an effect gives is kept, and what cannot be known is refused with the reason", "[hitpoints][cre-01][recalc]") {
    CharacterDocument doc = made(srdItems(), "fighter", 5, 10);
    doc.entity()["resources"]["hp"]["bonusApplied"] = 5;
    doc.entity()["resources"]["hp"]["maximum"] = maxHp(doc) + 5;
    const int base = checkHitPoints(doc, srdItems(), table()).fromLevels;
    REQUIRE(recalculateHitPoints(doc, srdItems(), table()).done);
    CHECK(maxHp(doc) == base + 5);   // the bonus stays on top

    // rolled: what was rolled is not known
    CharacterDocument rolled = made(srdItems(), "fighter", 5, 0);
    const HitPointCheck unknown = checkHitPoints(rolled, srdItems(), table("rolled"));
    CHECK_FALSE(unknown.known);
    CHECK(unknown.note.find("rolled") != std::string::npos);
    const std::string before = rolled.serialize();
    const HitPointFix refused = recalculateHitPoints(rolled, srdItems(), table("rolled"));
    CHECK_FALSE(refused.done);
    CHECK(rolled.serialize() == before);

    // a class that is not installed: nothing to calculate from
    const HitPointCheck gone = checkHitPoints(made(withRunesmith(), "runesmith", 3, 0), srdItems(), table());
    CHECK_FALSE(gone.known);
    CHECK_FALSE(gone.note.empty());
}
