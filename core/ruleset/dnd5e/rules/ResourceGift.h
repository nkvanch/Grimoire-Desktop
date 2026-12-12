#pragma once

#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// Giving a resource to another character (engine gaps, Task 5): a pool marked `giftable: {label, endsOn}` (a bard's inspiration, a blessing) can
// give uses to another kept character. The giver's pool loses them and the receiver holds them as a received gift, `receivedGifts`
// [{id, label, fromId, fromName, resourceId, uses, endsOn}], that it spends one use at a time, gives back, or loses at the rest it names
// ("short_rest", "long_rest", or "manual": until it is used). The app never rolls the die a gift stands for; the table does.

struct [[nodiscard]] GiftResult {
    bool ok = false;
    std::string reason;   // why not, when not
};

// Both documents are changed, or neither: everything is checked first.
GiftResult giveResource(CharacterDocument& giver, CharacterDocument& receiver, const std::string& resourceId, int amount);

// The gifts as the sheet shows them: [{id, label, fromId, fromName, uses, endsText}].
OrderedJson receivedGiftsOf(const OrderedJson& entity);

// One use of a received gift; it goes when its uses are spent. False for an unknown gift.
bool useGift(CharacterDocument& receiver, const std::string& giftId);

// Gives a gift back to the one who gave it: its uses return to the giver's pool, never past its maximum. Refused (nothing changes) when `giver`
// is not who gave it or no longer has the pool.
GiftResult returnGift(CharacterDocument& receiver, CharacterDocument& giver, const std::string& giftId);

// Takes a received gift away (its uses go back to no one); false when the character has no gift of that id.
bool removeGift(OrderedJson& entity, const std::string& giftId);

// Ends what a rest ends; the caller recomputes.
void endGiftsAtRest(OrderedJson& entity, bool longRest);

} // namespace grimoire
