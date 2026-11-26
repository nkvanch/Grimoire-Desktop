#pragma once

#include "core/ruleset/dnd5e/live/Encounter.h"
#include "core/io/CharacterDocument.h"

#include <string>
#include <vector>

namespace grimoire {

// The fight the DM runs here, as the room sees it. Encounter is the DM's own tracker (exact hit points, notes, everyone); the room gets
// the live encounter of the session protocol: who is in it, the order, whose turn, and for each combatant only what the DM lets show.
// `encounterOps` compares what the room currently holds with what the tracker says and returns the ops (dm.*) that make the room match,
// in order and no more than needed. The host applies them as the DM, so every rule about who may be told what stays in one place.

// The id the room knows this fight by.
extern const char* const kLiveEncounterId;

// How much of a monster the campaign lets the players see (ADR-006, MIG-027). The defaults are what the room showed before the campaign could say: the exact hit
// points when the DM allows it, and the AC always.
struct MonsterVisibility {
    std::string hpDisplay = "exact";   // "off" | "bloodied" | "percent" | "exact": the most of its hit points the players may be shown
    double bloodiedThreshold = 0.5;   // a fraction of the maximum: at or below it, a monster is bloodied
    std::string acReveal = "always";   // "never" | "after_hit" | "always"
};
// Read from a campaign's rules or policy (monsterHpDisplay, bloodiedThreshold as a number or text, revealMonsterAc); a member that is absent or not one of the
// values above is left at its default.
MonsterVisibility monsterVisibilityFrom(const OrderedJson& campaignRules);

// `hostState` is SessionHost::state(): its participants say which players are connected (a player combatant whose character a connected
// participant plays is that participant in the turn order; any other is a combatant of its own, shown with its hit points).
std::vector<OrderedJson> encounterOps(const Encounter& encounter, const OrderedJson& hostState, const MonsterVisibility& policy = MonsterVisibility());

// How hurt a combatant is, as the room is told: "healthy", "bloodied" (at half or less) or "down".
std::string hpStateOf(int hp, int maxHp, double bloodiedThreshold = 0.5);

}   // namespace grimoire
