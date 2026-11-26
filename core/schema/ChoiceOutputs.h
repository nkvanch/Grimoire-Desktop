#pragma once

#include "core/schema/FieldKinds.h"

namespace grimoire {

// A definition that offers player choices lists them in a `choices` member: [{id, prompt?, output:{kind, constraints?}}].
// `output` is the contract the choice's result honors (std.choice). This returns the lookup a `fixed_or_choice` field needs
// to confirm that a `{"choiceId": ...}` points at a choice that exists and produces something the field accepts.
// The record is copied, so the lookup may outlive it. A malformed `choices` member simply yields no choices; the schema
// check of that member is what reports it.
ChoiceLookup choiceLookupFor(const OrderedJson& record);

} // namespace grimoire
