#include "core/ruleset/dnd5e/rules/BrowseFacts.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

// What the creation lists are filtered by, read from effects and grants (the phone app's raceBrowse, subraceBrowse and subclassBrowse).

namespace {

using Words = std::vector<std::string>;

OrderedJson with(const OrderedJson& effect) {
    return {{"name", "Something"}, {"features", OrderedJson::array({OrderedJson{{"name", "A gift"}, {"effects", OrderedJson::array({effect})}}})}};
}

}   // namespace

TEST_CASE("what a species gives is read from its effects, its picks and its subraces", "[browse-facts]") {
    CHECK(speciesGives({with({{"type", "grant_resistance"}, {"target", "fire"}})}) == Words{"resistances"});
    CHECK(speciesGives({with({{"type", "grant_proficiency"}, {"target", "skill:stealth"}}), with({{"type", "grant_spell"}, {"target", "light"}})}) ==
          Words{"proficiencies", "spells"});
    CHECK(speciesGives({{{"pendingChoices", OrderedJson::array({OrderedJson{{"kind", "tool"}}, OrderedJson{{"kind", "spell"}}})}}}) ==
          Words{"proficiencies", "spells"});
    CHECK(speciesGives({{{"pendingChoices", OrderedJson::array({OrderedJson{{"kind", "language"}}})}}}).empty());
    const OrderedJson cantrip = {{"value", {{"effects", OrderedJson::array({OrderedJson{{"type", "grant_spell"}}})}}}};
    CHECK(speciesGives({{{"pendingChoices", OrderedJson::array({OrderedJson{{"kind", "feature_pool"}, {"pool", OrderedJson::array({cantrip})}}})}}}) ==
          Words{"spells"});
    // a dragon's kind brings its resistance, and an option can ask for skills
    const OrderedJson dragon = {{"feature", {{"effects", OrderedJson::array({OrderedJson{{"type", "grant_resistance"}, {"target", "acid"}}})}}}};
    const OrderedJson versatile = {{"pendingChoice", {{"kind", "skill"}}}};
    CHECK(speciesGives({{{"ancestryChoice", {{"options", OrderedJson::array({dragon, versatile})}}}}}) == Words{"resistances", "proficiencies"});
    // a name says nothing
    CHECK(speciesGives({{{"features", OrderedJson::array({OrderedJson{{"name", "Fire Resistance"}, {"effects", OrderedJson::array()}}})}}}).empty());
}

TEST_CASE("senses and movement are read from effects", "[browse-facts]") {
    CHECK(givesDarkvision(with({{"type", "grant_sense"}, {"senseType", "darkvision"}, {"senseRange", 60}})));
    CHECK_FALSE(givesDarkvision(with({{"type", "grant_sense"}, {"senseType", "tremorsense"}})));
    CHECK(movementTypesOf(with({{"type", "grant_movement"}, {"movementType", "swim"}, {"value", 30}})) == Words{"swim"});
    CHECK(movementTypesOf(OrderedJson::object()).empty());
}

TEST_CASE("what a subrace changes and a subclass adds", "[browse-facts]") {
    OrderedJson subrace = with({{"type", "grant_immunity"}, {"target", "poison"}});
    subrace["size"] = "Small";
    subrace["flexibleAsi"] = OrderedJson::object();
    CHECK(subraceOwnTraits(subrace) == Words{"size_override", "asi", "defensive"});

    const auto grant = [](const OrderedJson& feature) { return OrderedJson{{"kind", "feature"}, {"value", feature}}; };
    const OrderedJson subclass = {
        {"entries",
         OrderedJson::array(
             {OrderedJson{{"level", 1}, {"grants", OrderedJson::array({OrderedJson{{"kind", "init_spellcasting"}}})}},
              OrderedJson{{"level", 3},
                          {"grants", OrderedJson::array({grant({{"description", "These are your Domain Spells."}, {"effects", OrderedJson::array()}}),
                                                         grant({{"effects", OrderedJson::array({OrderedJson{{"type", "grant_proficiency"},
                                                                                                            {"target", "armor:heavy"}}})}})})}}})}};
    CHECK(subclassAdditions(subclass) == Words{"spellcasting", "expands_spell_list", "armor_prof"});
}
