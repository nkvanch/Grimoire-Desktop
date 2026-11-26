#pragma once

#include "core/io/CharacterDocument.h"

#include <string>

namespace grimoire {

// Which pool a slot comes from, as the TypeScript app's SpellPaymentOption (src/engine/spellPayment.ts).
struct SlotOption {
    enum class Kind {
        Normal,
        Pact,
    };
    Kind kind = Kind::Normal;
    std::string tier;   // "1" .. "9"
};

// Spends exactly one use of the option, in place on the character document. Same rule as the TypeScript spendSpellSlot: if the slot
// does not exist or is already fully spent, nothing changes. Returns whether anything changed.
bool spendSpellSlot(CharacterDocument& character, const SlotOption& option);

// Gives one use back; does nothing when the slot is missing or has no use spent. Returns whether anything changed.
bool restoreSpellSlot(CharacterDocument& character, const SlotOption& option);

} // namespace grimoire
