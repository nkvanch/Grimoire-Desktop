#include "core/ruleset/dnd5e/rules/SpellSlots.h"

namespace grimoire {

namespace {

// The slot object for the option, or nullptr when the character has no such pool or tier.
OrderedJson* findSlot(CharacterDocument& character, const SlotOption& option) {
    OrderedJson& entity = character.entity();
    auto sc = entity.find("spellcasting");
    if (sc == entity.end() || !sc->is_object()) return nullptr;
    auto pool = sc->find(option.kind == SlotOption::Kind::Pact ? "pactSlots" : "slots");
    if (pool == sc->end() || !pool->is_object()) return nullptr;
    auto slot = pool->find(option.tier);
    if (slot == pool->end() || !slot->is_object()) return nullptr;
    if (!slot->contains("used") || !slot->contains("total") || !(*slot)["used"].is_number() || !(*slot)["total"].is_number()) {
        return nullptr;
    }
    return &*slot;
}

} // namespace

bool spendSpellSlot(CharacterDocument& character, const SlotOption& option) {
    OrderedJson* slot = findSlot(character, option);
    if (!slot) return false;
    const double used = (*slot)["used"].get<double>();
    const double total = (*slot)["total"].get<double>();
    if (used < 0 || used >= total) return false;
    (*slot)["used"] = (*slot)["used"].get<int>() + 1;
    return true;
}

bool restoreSpellSlot(CharacterDocument& character, const SlotOption& option) {
    OrderedJson* slot = findSlot(character, option);
    if (!slot) return false;
    if ((*slot)["used"].get<double>() <= 0) return false;
    (*slot)["used"] = (*slot)["used"].get<int>() - 1;
    return true;
}

} // namespace grimoire
