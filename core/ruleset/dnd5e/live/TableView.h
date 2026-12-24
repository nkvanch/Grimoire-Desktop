#pragma once

#include "core/ruleset/dnd5e/live/EncounterBridge.h"

#include <string>
#include <vector>

namespace grimoire {

// The fight as the players' own screen at the table shows it (a television, a second monitor).
struct TableRow {
    std::string name;
    std::string hp;           // "9 / 20", or "Healthy", "Bloodied", "Down" where the number is the DM's; empty when nothing may be shown
    std::string ac;           // empty when it may not be shown
    std::string conditions;   // "prone, poisoned"
    bool active = false;      // it is this one's turn
};
struct TableView {   // without the fight's name, which can give away what waits ("Ambush at the mill")
    int round = 1;
    std::vector<TableRow> rows;   // in turn order; none when there is no fight
};

// Read from the room's own view for a player, made for a room that no one joins: what players may know is decided there and only there, so
// this screen can never show more than a player's phone does.
TableView tableViewOf(const Encounter& encounter, const MonsterVisibility& policy);

}   // namespace grimoire
