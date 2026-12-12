#include "core/ruleset/dnd5e/Dnd5eOperations.h"

#include "core/ruleset/dnd5e/SpellProgression.h"

#include <sstream>

namespace grimoire {

namespace {

// What an operation reads (MIG-018 step 4): the kinds of content whose pinned revision it needs exact. "item.equipped" and "item.carried" narrow the
// character's roots to what is worn, or to everything carried; what content names (a class's starting equipment, a spell a class grants) is followed
// only to a kind read without a qualifier, so a sword a class once started with is not the concern of an operation that never reads items.
//
// This is the one place each operation says what it reads. The graph below it (what a class, a species, an item names) is not repeated here: it comes
// from the content itself. An operation whose result does not depend on any definition (a formula, a counter in the character's own file) reads none.
const char* kFeatureSources = "race subrace class subclass background feat";

struct Row {
    const char* id;
    const char* description;
    const char* reads;   // space separated; empty for none
    int revision = 1;    // the current revision; every one below it can still be run
};

std::set<std::string> split(const std::string& text) {
    std::set<std::string> out;
    std::istringstream in(text);
    for (std::string word; in >> word;) out.insert(word);
    return out;
}

} // namespace

OperationRegistry dnd5eOperations() {
    // revision 1 of each: the behavior as of the first lock (2026-10-29). Revision 2 of level_up and character_creation (2026-11-02, CRE-05) also queues
    // the spell choices the SRD 5.1 pack leaves out (SpellProgression.h); revision 1 is still run, for a character pinned to it, with that switched off.
    static const std::string features = kFeatureSources;
    static const std::string effects = features + " item.equipped";   // what recomputes a character from everything that gives it effects
    static const std::string featuresAndSpells = features + " spell";
    static const Row rows[] = {
        {"dnd5e.ability_modifier", "an ability score's modifier", ""},
        {"dnd5e.proficiency_bonus", "the proficiency bonus for a level", ""},
        {"dnd5e.hit_point_gain", "the hit points a level gives", ""},
        {"dnd5e.derived_stats", "armor class, saves, skills, speed and the other derived statistics", effects.c_str()},
        {"dnd5e.damage_modifiers", "resistance, immunity and vulnerability stacking", effects.c_str()},
        {"dnd5e.apply_damage", "damage, temporary hit points and dropping to zero", effects.c_str(), kDamageReductionFirstRevision},
        {"dnd5e.apply_healing", "healing, and what it does to death saves", ""},
        {"dnd5e.temp_hp", "temporary hit points", ""},
        {"dnd5e.wild_shape_damage", "damage taken in a beast form", effects.c_str(), kDamageReductionFirstRevision},
        {"dnd5e.death_saves", "recording and setting death saves", ""},
        {"dnd5e.short_rest", "a short rest and spending hit dice", kFeatureSources, kHitDieOwnConRevision},
        {"dnd5e.long_rest", "a long rest", kFeatureSources, kLongRestAllHitDiceRevision},
        {"dnd5e.dawn_recharge", "resources that recharge at dawn or at the end of a turn", kFeatureSources},
        {"dnd5e.level_up", "taking a class level and what it grants", featuresAndSpells.c_str(), kSoleCasterOwnTableRevision},
        {"dnd5e.choice_resolution", "making the choices a class, species or background offers", featuresAndSpells.c_str()},
        {"dnd5e.ability_score_improvement", "ability score improvements and feats", kFeatureSources, kAsiCapAskedRevision},
        {"dnd5e.spell_slots", "spending and restoring spell slots", ""},
        {"dnd5e.spell_access", "which spells a character may cast or prepare", featuresAndSpells.c_str()},
        {"dnd5e.equipment", "equipping, attunement and the loadouts", "race subrace class subclass background feat item.carried"},
        {"dnd5e.conditions", "conditions, durations and exhaustion", ""},
        {"dnd5e.weapon_mastery", "weapon mastery", "race class subclass feat item.carried"},
        {"dnd5e.wild_shape", "starting and ending a beast form", "race class subclass feat"},
        {"dnd5e.companion", "an animal companion", "class subclass feat"},
        {"dnd5e.free_edit", "a player's and a DM's manual overrides", ""},
        {"dnd5e.background_swap", "changing a background and what it granted", "background feat"},
        {"dnd5e.point_buy", "point-buy costs and limits", ""},
        {"dnd5e.character_creation", "making a new character", "", kHitPointStartRevision},
    };
    OperationRegistry registry;
    for (const auto& row : rows) {
        OperationInfo info;
        info.id = row.id;
        info.description = row.description;
        info.current = row.revision;
        info.available.clear();
        for (int revision = 1; revision <= row.revision; ++revision) info.available.insert(revision);
        // a player's and a DM's manual overrides are done by hand: no revision can make them unavailable, so a character can always be played
        info.automatic = std::string(row.id) != "dnd5e.free_edit";
        info.reads = split(row.reads);
        (void)registry.add(std::move(info));
    }
    return registry;
}

} // namespace grimoire
