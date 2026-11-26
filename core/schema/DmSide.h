#pragma once

#include "core/io/CharacterDocument.h"
#include "core/schema/Result.h"
#include "core/schema/Schema.h"

#include <map>
#include <string>
#include <vector>

namespace grimoire {

// A game's DM side, declared as data in its ruleset (D7 Task 6; decision 6 of 2026-11-25, the shape agreed with the phone's
// src/engine/dmSide.ts): for each kind of thing at the table the fields players see hidden, shown or as a band ("bloodied" rather than
// hit points); what a stand-in is; what session prep holds; the fight's initiative die and the stand-in field that adds to it. It names no
// game: one engine reads every game's. Every part is optional; a part left out takes the default below.

struct FieldVisibility {
    std::string field;
    std::string level;   // "hidden" | "shown" | "band"
    double band = 0.5;   // for "band": at or below this share of the maximum reads "bloodied"
};

struct DmSide {
    // a kind of thing ("combatant", "reward", "roll", or "category:<type>") to its fields' visibility; a field not listed is shown
    std::map<std::string, std::vector<FieldVisibility>> hidden;
    std::vector<SchemaField> standIn;   // kind "number" or "text", a default in constraints
    std::vector<std::string> prepParts;   // "preparedFights" | "quests" | "sessionLog" | "notes" | "liveFight" | "category:<type>"
    std::string initiativeDie = "d20";
    std::string initiativeField = "initBonus";
    int payloadFormat = 1;

    // What a person's own game starts from: a d20 stand-in, hit points as a band at half, armor class and initiative bonus hidden, every part
    // of prep. The phone's d20Template, member for member.
    static DmSide d20Template();
    // Refused whole with the phone's words, the path from "/dmSide".
    static Result<DmSide> fromJson(const OrderedJson& json);
    OrderedJson toJson() const;
};

// The session prep payload formats this app reads.
inline constexpr int kDmSidePayloadFormat = 1;

// A thing as a player sees it: the declared hidden fields of its kind removed; a banded field replaced by "down", "bloodied" or "healthy"
// (EncounterBridge's hpStateOf rule) and its maximum ("hp" -> "maxHp") removed; a band with no usable maximum removes the field rather
// than guess. Fields and kinds not declared are shown as they are.
OrderedJson playersView(const OrderedJson& thing, const std::string& kind, const DmSide& side);

}   // namespace grimoire
