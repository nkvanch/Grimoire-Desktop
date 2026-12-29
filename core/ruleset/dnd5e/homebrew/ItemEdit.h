#pragma once

#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

namespace grimoire {

// Editing an item in the builder: the phone app's src/content/itemEdit.ts (tests/fixtures/parity/item-edits.json holds both to the same results).
// The form shows a part of the record: what the person changes there goes back to where the record keeps it (a pack keeps a text and an attack
// apart, the builder puts both in one feature), and everything else stays as it was.

// What the form opens with: the draft the builder saved, or what the record itself says when the builder did not make it.
OrderedJson itemDraftOf(const OrderedJson& item, const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());
// The item an edit saves: `original` with what the person changed since the form opened.
OrderedJson editItemFields(const OrderedJson& original, const OrderedJson& edited, const dnd5e::Vocabulary& vocabulary = dnd5e::bookVocabulary());

// What a feature does beside its text, for the row of a trait the builder keeps as it is: "Mechanics kept: Fly 80 ft"; empty for a plain text.
std::string mechanicsKept(const OrderedJson& feature);

} // namespace grimoire
