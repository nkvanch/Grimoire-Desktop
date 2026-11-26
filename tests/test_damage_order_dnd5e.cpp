// The order damage is worked out in (backlog 2/03, part 2, found 2026-11-16). The SRD: a reduction of the damage comes first, then resistance or
// vulnerability ("25 bludgeoning damage, reduced by 5, then halved: 10"). The engine, like the phone app, halved first and took the reduction after,
// and a character in a beast form got no reduction at all. Revision 2 of apply_damage and wild_shape_damage; a character pinned to revision 1, and the
// parity comparison, keep the old order (docs/CONTRACTS.md).
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

using testsupport::srdItems;

CharacterDocument fixture(const char* file) { return testsupport::loadCharacter(file); }

int hpOf(const CharacterDocument& doc) { return doc.entity()["resources"]["hp"].value("current", -1); }

} // namespace

TEST_CASE("a flat reduction is taken before resistance halves the damage", "[damage][order]") {
    // a wizard at 30 with slashing resistance and 3 off every slashing hit
    {
        CharacterDocument doc = fixture("synthetic/hp-damage-resist-then-flat.json");
        REQUIRE(hpOf(doc) == 30);
        const HpChange c = applyDamage(doc, 25, "slashing", &srdItems());
        CHECK(c.applied == 11);   // 25 - 3 = 22, halved: 11
        CHECK(hpOf(doc) == 19);
    }
    {
        // the order before revision 2 (and the phone app's): halved to 12, then 3 off: 9
        CharacterDocument doc = fixture("synthetic/hp-damage-resist-then-flat.json");
        const HpChange c = applyDamage(doc, 25, "slashing", &srdItems(), false, false);
        CHECK(c.applied == 9);
    }
    CHECK(dnd5eOperations().find("dnd5e.apply_damage")->current == 2);
}

TEST_CASE("a flat reduction counts in a beast form too", "[damage][order][wildshape]") {
    CharacterDocument doc = fixture("characters/TEST-Druid-4.json");
    const auto shell = testsupport::readJsonFixture("synthetic/hp-damage-resist-then-flat.json")["entity"]["features"];
    for (const auto& f : shell)
        if (f.value("id", std::string()) == "shell") doc.entity()["features"].push_back(OrderedJson::parse(f.dump()));
    REQUIRE(startWildShape(doc, "wolf", &srdItems()));
    const int formHp = doc.entity()["wildShapeState"].value("beastHp", 0);
    REQUIRE(formHp > 5);
    CharacterDocument old = doc;
    const HpChange c = applyWildShapeDamage(doc, 5, "slashing", false, &srdItems());
    CHECK(c.applied == 2);
    CHECK(doc.entity()["wildShapeState"].value("beastHp", 0) == formHp - 2);
    // before revision 2: no reduction in a form
    const HpChange before = applyWildShapeDamage(old, 5, "slashing", false, &srdItems(), false, false);
    CHECK(before.applied == 5);
    CHECK(dnd5eOperations().find("dnd5e.wild_shape_damage")->current == 2);
}
