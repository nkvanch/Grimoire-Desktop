#pragma once

#include "core/ruleset/dnd5e/content/Items.h"
#include "core/dice/Dice.h"
#include "core/io/CharacterDocument.h"

#include <functional>
#include <string>
#include <vector>

namespace grimoire {

// A fight being run at the table: who is in it, in what order, how hurt, and what has happened. State and consequences only; there is no
// map or grid (the product boundaries). It is plain data, saved as JSON, so a session survives closing the program.

struct Combatant {
    std::string id;                       // stable within the encounter ("c1", "c2", ...)
    std::string name;
    std::string kind;                     // "player" | "monster"
    std::string refId;                    // the kept character's id, or the monster's id in the library
    std::string info;                     // one line under the name ("Small humanoid, challenge 1/4")
    int initiative = 0;
    bool rolled = false;                  // initiative has been rolled or set: a total of 0 is a roll too (saved as "initiativeRolled" only when
                                          // that differs from what an older save means by its number: 0 not rolled, anything else rolled)
    int initBonus = 0;                    // added to the d20 when initiative is rolled; also breaks ties
    int hp = 0;
    int maxHp = 0;
    int tempHp = 0;
    int ac = 10;
    bool hideHp = false;                  // the players are not shown the exact hit points
    bool acRevealed = false;              // the DM has shown the players this monster's armor class (what "after a hit" waits for)
    std::vector<std::string> conditions;
    std::vector<int> passives;            // passive Perception, Insight (players)
    OrderedJson conditionsExtra = nullptr;   // entries of those lists of another type, kept and written back
    OrderedJson passivesExtra = nullptr;
    std::string note;
    std::vector<std::string> spent;       // rechargeable abilities used and not yet recharged, by the monster feature's name (phone features, Task 5)
    OrderedJson extra = nullptr;          // members this version does not know, kept and written back
};

// A reinforcement wave (phone features, Task 5; the phone's EncounterWave): monsters that are not in the fight until the DM deploys them. The trigger is
// a reminder, never fired by itself: "manual", "round" (at triggerRound) or "descriptive" (the note says when).
struct Wave {
    std::string id;
    std::string name;
    std::string trigger = "manual";
    int triggerRound = 0;
    std::string triggerNote;
    std::vector<Combatant> waiting;       // not yet in the order: they have no id until they come in
    OrderedJson extra = nullptr;          // members this version does not know, kept and written back
};

struct LogLine {
    int round = 1;
    std::string text;
    bool hidden = false;                  // a check the DM made that the players are not told about
    OrderedJson extra = nullptr;          // members this version does not know, kept and written back
};

struct HpResult {
    bool changed = false;
    int applied = 0;                      // hit points actually lost or regained
    bool down = false;                    // this change took the combatant to 0
    std::string note;
};

struct AreaTarget {
    std::string id;
    bool saved = false;                   // made the saving throw
};

struct AreaPreviewRow {
    std::string id;
    std::string name;
    int takes = 0;
    int hpAfter = 0;
    bool down = false;
};

class Encounter {
public:
    std::string name = "Encounter";
    int round = 1;
    std::string activeId;                 // whose turn it is; empty before the first turn
    std::vector<Combatant> combatants;    // in turn order
    std::vector<LogLine> log;             // oldest first
    std::vector<Wave> waves;              // reinforcements still waiting (a deployed wave is gone from here)
    OrderedJson extra = nullptr;          // members this version does not know, kept and written back

    // Adds a combatant (a monster of a name already in the fight is lettered: Goblin A, Goblin B). Returns its id.
    std::string add(Combatant c);
    bool remove(const std::string& id);
    Combatant* find(const std::string& id);
    const Combatant* find(const std::string& id) const;
    const Combatant* active() const { return find(activeId); }

    // d20 + bonus for everyone (or only those still at 0), then ordered; the active combatant stays active.
    void rollInitiative(Rng& rng, bool onlyUnrolled);
    void setInitiative(const std::string& id, int value);
    void sortByInitiative();

    // Ends the current turn: the next combatant who can act (a monster at 0 hit points is passed over); a new round starts when the order
    // wraps. Returns the id now active.
    std::string nextTurn();

    // Hit points. Temporary hit points go first; a monster that reaches 0 is "down".
    HpResult damage(const std::string& id, int amount, const std::string& damageType = {});
    HpResult heal(const std::string& id, int amount);
    HpResult setHp(const std::string& id, int hp);
    void toggleCondition(const std::string& id, const std::string& condition);

    // Damage to several at once with a save that halves it: what each would take, then the same applied.
    std::vector<AreaPreviewRow> previewArea(int amount, bool halfOnSave, const std::vector<AreaTarget>& targets) const;
    // `elsewhere` (optional) takes a target's damage over by returning true: a player in the room, who is asked instead
    void applyArea(int amount, bool halfOnSave, const std::vector<AreaTarget>& targets, const std::string& damageType, const std::string& what,
                   const std::function<bool(const AreaPreviewRow&)>& elsewhere = {});

    void note(const std::string& text, bool hidden = false);

    // Brings a wave into the fight: each monster is added (lettered against those already there), rolls d20 + its bonus for initiative and takes its place in
    // the order; whose turn it is does not change. The wave is then gone and the fight's log says it arrived. Returns the new ids; nothing happens (empty) for
    // a wave that is not waiting.
    std::vector<std::string> deployWave(const std::string& waveId, Rng& rng);

    // A rechargeable ability: used (spent) and restored. Spending one already spent is still one mark. False when nothing changed (no such combatant, or
    // nothing to restore).
    bool markSpent(const std::string& combatantId, const std::string& ability);
    bool markRecharged(const std::string& combatantId, const std::string& ability);

    OrderedJson toJson() const;
    static Encounter fromJson(const OrderedJson& json);

private:
    int nextNumber_ = 1;
};

// A monster of the library as a combatant (hit points at the average, hidden from the players).
Combatant monsterCombatant(const OrderedJson& monster);
// A character as a combatant, with their numbers as they stand now.
Combatant characterCombatant(const CharacterDocument& character, const ItemCatalog* items);

}   // namespace grimoire
