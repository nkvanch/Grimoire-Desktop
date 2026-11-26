// MIG-015: overruling, as a mechanic that belongs to no game. The tests run on an invented one, a ray gun with a charge, a safety catch and a cooldown: the mechanic
// knows nothing of what these mean, only that a rule stopped an attempt and that a person may set aside the restrictions it names.
#include "core/mechanics/Overrule.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire::mechanics;

namespace {

const Restriction kNoCharge{"rayguns.no_charge", "The gun has no charge left."};
const Restriction kSafety{"rayguns.safety_on", "The safety catch is on."};
const Restriction kCooling{"rayguns.cooling", "The gun is still cooling."};

struct Ray {
    int charge = 0;
    bool safety = false;
    bool cooling = false;
    int fired = 0;

    // fires if no restriction stands; an overruled one lets it through, and the rule decides what that costs (here: nothing is spent from an empty gun)
    bool fire(const OverruleSet& overrule, std::vector<Restriction>* stood = nullptr, std::vector<Restriction>* set = nullptr) {
        Gate gate(overrule);
        if (charge <= 0) gate.pass(kNoCharge);
        if (safety) gate.pass(kSafety);
        if (cooling) gate.pass(kCooling);
        if (stood) *stood = gate.blocked();
        if (set) *set = gate.overruled();
        if (!gate.open()) return false;
        if (charge > 0) --charge;
        ++fired;
        return true;
    }
};

}   // namespace

TEST_CASE("an attempt with nothing in its way goes ahead and overrules nothing", "[mechanics][overrule]") {
    Ray ray;
    ray.charge = 2;
    std::vector<Restriction> stood, set;
    CHECK(ray.fire(OverruleSet{}, &stood, &set));
    CHECK(stood.empty());
    CHECK(set.empty());
    CHECK(ray.charge == 1);
}

TEST_CASE("a restriction stands unless the person named it", "[mechanics][overrule]") {
    Ray ray;   // no charge
    std::vector<Restriction> stood;
    CHECK_FALSE(ray.fire(OverruleSet{}, &stood));
    REQUIRE(stood.size() == 1);
    CHECK(stood[0].id == "rayguns.no_charge");
    CHECK(stood[0].reason == "The gun has no charge left.");
    CHECK(ray.fired == 0);
    // naming another restriction does not help
    CHECK_FALSE(ray.fire(OverruleSet::of({"rayguns.safety_on"}), &stood));
    CHECK(ray.fired == 0);
}

TEST_CASE("naming a restriction lets the attempt go ahead, and tells what was set aside", "[mechanics][overrule]") {
    Ray ray;
    std::vector<Restriction> stood, set;
    CHECK(ray.fire(OverruleSet::of({"rayguns.no_charge"}), &stood, &set));
    CHECK(stood.empty());
    REQUIRE(set.size() == 1);
    CHECK(set[0].id == "rayguns.no_charge");
    CHECK(ray.fired == 1);
    CHECK(ray.charge == 0);   // the rule decides the rest: nothing was taken from an empty gun
}

TEST_CASE("every restriction in the way is named at once, and all must be overruled", "[mechanics][overrule]") {
    Ray ray;
    ray.safety = true;
    ray.cooling = true;   // and no charge
    std::vector<Restriction> stood, set;
    CHECK_FALSE(ray.fire(OverruleSet{}, &stood));
    CHECK(stood.size() == 3);   // none hid the others

    // two of the three are not enough: the one left stands and the others are still told as set aside
    CHECK_FALSE(ray.fire(OverruleSet::of({"rayguns.no_charge", "rayguns.safety_on"}), &stood, &set));
    REQUIRE(stood.size() == 1);
    CHECK(stood[0].id == "rayguns.cooling");
    CHECK(set.size() == 2);
    CHECK(ray.fired == 0);

    CHECK(ray.fire(OverruleSet::of({"rayguns.no_charge", "rayguns.safety_on", "rayguns.cooling"}), &stood, &set));
    CHECK(stood.empty());
    CHECK(set.size() == 3);
}

TEST_CASE("the reasons that stand are told in the order met, and a gate with none says nothing", "[mechanics][overrule]") {
    const OverruleSet none;
    Gate gate(none);
    CHECK(gate.reasons().empty());
    CHECK(gate.open());
    gate.pass(kNoCharge);
    gate.pass(kSafety);
    CHECK_FALSE(gate.open());
    CHECK(gate.reasons() == "The gun has no charge left. The safety catch is on.");
    CHECK(gate.reasons("; ") == "The gun has no charge left.; The safety catch is on.");
}

TEST_CASE("the same restriction met twice is told once", "[mechanics][overrule]") {
    const OverruleSet only = OverruleSet::of({"rayguns.safety_on"});
    Gate gate(only);
    gate.pass(kNoCharge);
    gate.pass(kNoCharge);
    gate.pass(kSafety);
    gate.pass(kSafety);
    CHECK(gate.blocked().size() == 1);
    CHECK(gate.overruled().size() == 1);
}

TEST_CASE("an overrule set holds only real ids, and an empty id permits nothing", "[mechanics][overrule]") {
    OverruleSet set = OverruleSet::of({"", "rayguns.safety_on"});
    CHECK(set.ids().size() == 1);
    CHECK(set.permits("rayguns.safety_on"));
    CHECK_FALSE(set.permits(""));
    CHECK_FALSE(set.permits("rayguns.no_charge"));
    set.add("");
    CHECK(set.ids().size() == 1);
    CHECK(OverruleSet{}.empty());
    CHECK_FALSE(OverruleSet{}.permits(""));
}
