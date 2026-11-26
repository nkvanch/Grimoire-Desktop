#pragma once
// Prepared fights (D6): a fight built from the monster library ahead of time and kept as a campaign's saved fight (marked `prepared`), and its export in
// the phone app's PreparedEncounter shape (src/engine/types.ts). The phone cannot open such a file yet: it has no prepared-encounter import.
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/live/Encounter.h"

#include <cstdint>
#include <string>
#include <vector>

namespace grimoire {

struct FightMonster {
    std::string monsterId;
    int count = 1;
    std::string wave;     // the id of the reinforcement wave they come in with; empty: in the fight from the start
};

// A reinforcement wave as the builder defines it (the phone's EncounterWave): when it comes is a reminder for the DM, who presses Deploy.
struct FightWave {
    std::string id;
    std::string name;
    std::string trigger = "manual";   // "manual" | "round" | "descriptive"
    int triggerRound = 0;
    std::string triggerNote;
};

// these monsters at their average hit points, each count clamped to 1..20 (the tracker's own limit); an id the catalog does not know is kept as a
// combatant named by its id, 1 hit point, note "Not installed", so nothing is lost
// A monster whose wave is one of `waves` waits in that wave until it is deployed; one with no wave, or with a wave that is not defined, is in the fight.
Encounter prepareFight(const std::string& name, const std::vector<FightMonster>& monsters, const ItemCatalog& catalog,
                       const std::vector<FightWave>& waves = {});
// the monsters of a fight (Encounter::toJson), grouped by id (and wave) in the order they first appear, those in the order first and then those waiting in
// each wave; players are left out
std::vector<FightMonster> fightMonsters(const OrderedJson& encounter);
std::vector<FightWave> fightWaves(const OrderedJson& encounter);
// the phone's PreparedEncounter for a saved fight
OrderedJson toPreparedEncounter(const SavedEncounter& fight, const std::string& campaignId);
// the file: {"format":"grimoire-prepared-encounter","version":1,"exportedAt":nowMs,"encounter":...}
std::string exportPreparedEncounter(const SavedEncounter& fight, const std::string& campaignId, int64_t nowMs);

} // namespace grimoire
