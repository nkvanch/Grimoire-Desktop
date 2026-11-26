#pragma once
// A character's favorite cards: the abilities, weapons and spells the person starred to keep at hand on the sheet. Kept as the phone app keeps them
// (src/components/sheet/actionCardUi.ts, TabActions.tsx toggleFavoriteTag), so a character moves between the apps with its stars.
#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// The id a card is starred by in Entity.favoriteActionIds: its featureId, or "item:<copy id>:<feature id>" for a card an owned item gives.
std::string favoriteIdentity(const OrderedJson& card);
// Whether the card is starred: by its id, by the bare feature id an older save kept for an item card, or by an older save's Feature.favoriteTag.
bool isFavoriteCard(const OrderedJson& entity, const OrderedJson& card);
// Stars the card, or takes its star away (every form of it, so it does not stay lit through an older one). Returns whether it is starred now.
bool toggleFavoriteCard(OrderedJson& entity, const OrderedJson& card);

} // namespace grimoire
