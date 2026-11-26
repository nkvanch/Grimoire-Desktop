// A character's favorite abilities, weapons and spells (asked 2026-11-19: favorites in the middle column of the sheet). Kept as the phone app keeps
// them, so a character moves between the apps with its stars: Entity.favoriteActionIds holds a card's id, or for a card an owned item gives,
// "item:<copy id>:<feature id>"; an older save's Feature.favoriteTag still counts, and taking the star away clears it too (actionCardUi.ts).
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/Favorites.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

OrderedJson entityWith(const OrderedJson& favorites = OrderedJson()) {
    OrderedJson e = OrderedJson::object();
    e["features"] = OrderedJson::array({OrderedJson{{"id", "second_wind"}, {"name", "Second Wind"}}});
    e["inventory"] = OrderedJson{
        {"carried", OrderedJson::array()},
        {"equipped", OrderedJson::array({OrderedJson{
                         {"id", "inst-1"}, {"itemId", "longsword"}, {"features", OrderedJson::array({OrderedJson{{"id", "longsword_attack"}}})}}})}};
    if (!favorites.is_null()) e["favoriteActionIds"] = favorites;
    return e;
}

const OrderedJson kAbility = {{"featureId", "second_wind"}};
const OrderedJson kSword = {{"featureId", "longsword_attack"}, {"sourceKind", "item"}, {"sourceId", "inst-1"}};

} // namespace

TEST_CASE("a card's favorite id is its own id, and an item's card names the copy it comes from", "[favorites]") {
    CHECK(favoriteIdentity(kAbility) == "second_wind");
    CHECK(favoriteIdentity(kSword) == "item:inst-1:longsword_attack");
}

TEST_CASE("starring a card marks it, and starring it again takes the star away", "[favorites]") {
    OrderedJson e = entityWith();
    CHECK_FALSE(isFavoriteCard(e, kAbility));
    CHECK(toggleFavoriteCard(e, kSword));
    CHECK(isFavoriteCard(e, kSword));
    CHECK(e["favoriteActionIds"] == OrderedJson::array({"item:inst-1:longsword_attack"}));
    CHECK_FALSE(isFavoriteCard(e, kAbility));
    CHECK_FALSE(toggleFavoriteCard(e, kSword));
    CHECK_FALSE(isFavoriteCard(e, kSword));
    CHECK(e["favoriteActionIds"].empty());
}

TEST_CASE("an older save's star on the feature, or on the item card's bare id, counts, and taking the star away clears both", "[favorites]") {
    OrderedJson e = entityWith(OrderedJson::array({"longsword_attack"}));
    e["features"][0]["favoriteTag"] = true;
    CHECK(isFavoriteCard(e, kAbility));
    CHECK(isFavoriteCard(e, kSword));
    CHECK_FALSE(toggleFavoriteCard(e, kAbility));
    CHECK_FALSE(isFavoriteCard(e, kAbility));
    CHECK_FALSE(flagMember(e["features"][0], "favoriteTag", true));
    CHECK_FALSE(toggleFavoriteCard(e, kSword));
    CHECK_FALSE(isFavoriteCard(e, kSword));
}
