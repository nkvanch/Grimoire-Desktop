#include "core/ruleset/dnd5e/Dnd5eRulesets.h"
#include "core/schema/DmSide.h"

namespace grimoire {

namespace {

OrderedJson stage(const char* id, const std::string& label) { return OrderedJson{{"id", id}, {"label", label}}; }

// a stage offered only when something is so: "subclassUnlocked" is whether the starting level already unlocks a subclass of the class
OrderedJson stageWhen(const char* id, const std::string& label, const char* when) { return OrderedJson{{"id", id}, {"label", label}, {"when", when}}; }

OrderedJson choiceStage(const char* id, const char* label, const char* group, const char* accent, const char* title, const std::string& intro) {
    return OrderedJson{{"id", id}, {"label", label}, {"group", group}, {"accent", accent}, {"title", title}, {"intro", intro}};
}

OrderedJson edition(const char* id, const char* label, const char* description, const char* accent, const std::string& origin, const std::string& origins) {
    OrderedJson stages = OrderedJson::array();
    stages.push_back(stage("basics", "Name and rules"));
    stages.push_back(stage("species", origin));   // the origin stage keeps its internal id; its words are the ruleset's
    stages.push_back(stage("class", "Class"));
    stages.push_back(stageWhen("subclass", "Subclass", "subclassUnlocked"));
    stages.push_back(stageWhen("levels", "Levels", "levelsAhead"));   // what each level gave, once there is more than the first
    stages.push_back(stage("background", "Background"));
    stages.push_back(stage("scores", "Ability scores"));
    stages.push_back(choiceStage("skills", "Skills & proficiencies", "skills", "green", "Choose skills and proficiencies",
                                 "What the character is trained in: skills from the class, languages and tools from the " + origins + " and background."));
    stages.push_back(choiceStage("equipment", "Equipment", "equipment", "orange", "Choose starting equipment",
                                 "The class offers a choice of weapons, a focus and a pack. Everything else it starts with is added for you."));
    stages.push_back(
        choiceStage("spells", "Spells", "spells", "violet", "Choose spells", "Cantrips and the spells the class starts with, or keeps in its spellbook."));
    stages.push_back(choiceStage("features", "Class features", "features", "gold", "Choose class features",
                                 "A subclass, and options a class makes you pick: fighting styles, invocations, maneuvers."));
    OrderedJson feats = choiceStage("feats", "Feats & improvements", "feats", "green", "Ability improvements and feats",
                                    "At higher starting levels: raise ability scores or take a feat, as the class allows.");
    feats["introWhen"] =
        OrderedJson{{"freeFeat", "Your table gives a free feat at the first level: add it here. A character that starts higher also raises ability "
                                 "scores or takes a feat, as the class allows."}};
    stages.push_back(feats);

    OrderedJson doc = OrderedJson::object();
    doc["id"] = id;
    doc["label"] = label;
    doc["gameId"] = "dnd";
    doc["gameLabel"] = "Dungeons & Dragons";
    doc["description"] = description;
    doc["revision"] = "1";
    doc["accent"] = accent;
    doc["playable"] = true;
    doc["terminology"] = OrderedJson{{"origin", origin}, {"origins", origins}};
    doc["creationStages"] = stages;
    // the DM side (decision 3 of 2026-11-25): the d20 template, so a D&D campaign can hand over its session prep; the phone ships the same.
    // The room's players' view is still the room's own projection (per-combatant switches, the campaign's policy) until decision 2's parity
    // work reads `hidden` from here.
    doc["dmSide"] = DmSide::d20Template().toJson();
    doc["abilities"] = OrderedJson::array({"str", "dex", "con", "int", "wis", "cha"});
    doc["standardArray"] = OrderedJson::array({15, 14, 13, 12, 10, 8});
    doc["maxLevel"] = 20;
    return doc;
}

// how each class casts, the multiclass needs, and the class features the rules read by id
OrderedJson bookClassCasting() {
    return OrderedJson::parse(R"json({
  "casting": {
    "bard": {"style": "full", "table": "full"}, "cleric": {"style": "full", "table": "full"}, "druid": {"style": "full", "table": "full"},
    "sorcerer": {"style": "full", "table": "full"}, "wizard": {"style": "full", "table": "full"},
    "paladin": {"style": "half", "table": "half"}, "ranger": {"style": "half", "table": "half"},
    "warlock": {"style": "pact", "table": "pact"}
  },
  "pactTables": {},
  "thirdCasters": {},
  "halfPreparers": ["paladin"],
  "multiclass": {
    "minimum": 13,
    "needs": {
      "barbarian": [["str"]], "bard": [["cha"]], "cleric": [["wis"]], "druid": [["wis"]], "fighter": [["str"], ["dex"]],
      "monk": [["dex", "wis"]], "paladin": [["str", "cha"]], "ranger": [["dex", "wis"]], "rogue": [["dex"]], "sorcerer": [["cha"]],
      "warlock": [["cha"]], "wizard": [["int"]]
    }
  },
  "martialArts": {"martial_arts": {"classId": "monk", "dieByLevel": [[1, "1d4"], [5, "1d6"], [11, "1d8"], [17, "1d10"]], "kiSaveDC": true}},
  "halfProficiency": {"jack_of_all_trades": {"initiative": true}, "remarkable_athlete": {"roundUp": true, "abilities": ["str", "dex", "con"], "initiative": true}},
  "extraActionFeatures": ["action_surge"],
  "armouredDefenceStyles": ["fighting_style_defense_armored"],
  "wildShapeClasses": ["druid"]
})json");
}

// the words the rules read names by: weapons, armour and magic armour, conditions, card kinds, ammunition
OrderedJson bookNameWords() {
    return OrderedJson::parse(R"json({
  "weaponWords": [
    {"id": "sword", "martial": true, "ranged": false}, {"id": "blade", "martial": true, "ranged": false},
    {"id": "axe", "martial": true, "ranged": false}, {"id": "hammer", "martial": true, "ranged": false},
    {"id": "bow", "martial": true, "ranged": true}
  ],
  "weaponsWithoutBase": ["net", "yklwa"],
  "weaponsOnlyAsWords": ["net", "pike"],
  "swordHeadingBases": ["sword", "scimitar", "rapier"],
  "armorNameWords": ["armor", "mail", "plate", "cuirass", "breastplate", "chain"],
  "namedMagicArmor": [
    {"words": "adamantine armor", "bonus": 0, "anyOf": "medium heavy", "except": "hide"},
    {"words": "mithral armor", "bonus": 0, "anyOf": "medium heavy", "except": "hide"},
    {"words": "dragon scale mail", "bonus": 1}, {"words": "dwarven", "bonus": 2}, {"words": "efreeti chain", "bonus": 3},
    {"words": "elven chain", "bonus": 1, "base": "chain shirt"}, {"words": "demon armor", "bonus": 1, "base": "plate"},
    {"words": "armor of invulnerability", "bonus": 0, "base": "plate"}, {"words": "armor of vulnerability", "bonus": 0, "base": "plate"}
  ],
  "incapacitatingConditions": ["unconscious", "paralyzed", "stunned", "petrified", "incapacitated"],
  "blankTraitConditionImmunity": "poisoned",
  "cardKindNames": {
    "healing": ["heal", "cure", "restoration"],
    "damage": ["bolt", "blast", "fire", "lightning", "frost", "thunder"],
    "buff": ["bless", "haste", "shield", "stoneskin", "mage armor", "invisib"]
  },
  "ammunitionLaunchers": {
    "arrows": ["longbow", "shortbow"], "bolts": ["crossbow"], "sling bullets": ["sling"], "firearm bullets": ["musket", "pistol"],
    "needles": ["blowgun"]
  }
})json");
}

// the skills, tools, languages, armour and weapons of the books, which a pack adds to
OrderedJson bookVocabularyFacts() {
    return OrderedJson::parse(R"json({
  "vocabulary": {
    "skills": [
      {"id": "athletics", "name": "Athletics", "ability": "str"},
      {"id": "acrobatics", "name": "Acrobatics", "ability": "dex"},
      {"id": "sleight_of_hand", "name": "Sleight of Hand", "ability": "dex"},
      {"id": "stealth", "name": "Stealth", "ability": "dex"},
      {"id": "arcana", "name": "Arcana", "ability": "int"},
      {"id": "history", "name": "History", "ability": "int"},
      {"id": "investigation", "name": "Investigation", "ability": "int"},
      {"id": "nature", "name": "Nature", "ability": "int"},
      {"id": "religion", "name": "Religion", "ability": "int"},
      {"id": "animal_handling", "name": "Animal Handling", "ability": "wis"},
      {"id": "insight", "name": "Insight", "ability": "wis"},
      {"id": "medicine", "name": "Medicine", "ability": "wis"},
      {"id": "perception", "name": "Perception", "ability": "wis"},
      {"id": "survival", "name": "Survival", "ability": "wis"},
      {"id": "deception", "name": "Deception", "ability": "cha"},
      {"id": "intimidation", "name": "Intimidation", "ability": "cha"},
      {"id": "performance", "name": "Performance", "ability": "cha"},
      {"id": "persuasion", "name": "Persuasion", "ability": "cha"}
    ],
    "tools": [
      {"id": "alchemists_supplies", "name": "Alchemist's Supplies", "group": "artisan"},
      {"id": "brewers_supplies", "name": "Brewer's Supplies", "group": "artisan"},
      {"id": "calligraphers_supplies", "name": "Calligrapher's Supplies", "group": "artisan"},
      {"id": "carpenters_tools", "name": "Carpenter's Tools", "group": "artisan"},
      {"id": "cartographers_tools", "name": "Cartographer's Tools", "group": "artisan"},
      {"id": "cobblers_tools", "name": "Cobbler's Tools", "group": "artisan"},
      {"id": "cooks_utensils", "name": "Cook's Utensils", "group": "artisan"},
      {"id": "glassblowers_tools", "name": "Glassblower's Tools", "group": "artisan"},
      {"id": "jewelers_tools", "name": "Jeweler's Tools", "group": "artisan"},
      {"id": "leatherworkers_tools", "name": "Leatherworker's Tools", "group": "artisan"},
      {"id": "masons_tools", "name": "Mason's Tools", "group": "artisan"},
      {"id": "painters_supplies", "name": "Painter's Supplies", "group": "artisan"},
      {"id": "potters_tools", "name": "Potter's Tools", "group": "artisan"},
      {"id": "smiths_tools", "name": "Smith's Tools", "group": "artisan"},
      {"id": "tinkers_tools", "name": "Tinker's Tools", "group": "artisan"},
      {"id": "weavers_tools", "name": "Weaver's Tools", "group": "artisan"},
      {"id": "woodcarvers_tools", "name": "Woodcarver's Tools", "group": "artisan"},
      {"id": "dice_set", "name": "Dice Set", "group": "gaming_set"},
      {"id": "dragonchess_set", "name": "Dragonchess Set", "group": "gaming_set"},
      {"id": "playing_card_set", "name": "Playing Card Set", "group": "gaming_set"},
      {"id": "three_dragon_ante_set", "name": "Three-Dragon Ante Set", "group": "gaming_set"},
      {"id": "bagpipes", "name": "Bagpipes", "group": "musical_instrument"},
      {"id": "drum", "name": "Drum", "group": "musical_instrument"},
      {"id": "dulcimer", "name": "Dulcimer", "group": "musical_instrument"},
      {"id": "flute", "name": "Flute", "group": "musical_instrument"},
      {"id": "lute", "name": "Lute", "group": "musical_instrument"},
      {"id": "lyre", "name": "Lyre", "group": "musical_instrument"},
      {"id": "horn", "name": "Horn", "group": "musical_instrument"},
      {"id": "pan_flute", "name": "Pan Flute", "group": "musical_instrument"},
      {"id": "shawm", "name": "Shawm", "group": "musical_instrument"},
      {"id": "viol", "name": "Viol", "group": "musical_instrument"},
      {"id": "disguise_kit", "name": "Disguise Kit", "group": "other"},
      {"id": "forgery_kit", "name": "Forgery Kit", "group": "other"},
      {"id": "herbalism_kit", "name": "Herbalism Kit", "group": "other"},
      {"id": "navigators_tools", "name": "Navigator's Tools", "group": "other"},
      {"id": "poisoners_kit", "name": "Poisoner's Kit", "group": "other"},
      {"id": "thieves_tools", "name": "Thieves' Tools", "group": "other"},
      {"id": "vehicles_land", "name": "Vehicles (Land)", "group": "other"},
      {"id": "vehicles_water", "name": "Vehicles (Water)", "group": "other"}
    ],
    "languages": [
      {"id": "common", "name": "Common", "group": "common"},
      {"id": "dwarvish", "name": "Dwarvish", "group": "common"},
      {"id": "elvish", "name": "Elvish", "group": "common"},
      {"id": "giant", "name": "Giant", "group": "common"},
      {"id": "gnomish", "name": "Gnomish", "group": "common"},
      {"id": "goblin", "name": "Goblin", "group": "common"},
      {"id": "halfling", "name": "Halfling", "group": "common"},
      {"id": "orc", "name": "Orc", "group": "common"},
      {"id": "abyssal", "name": "Abyssal", "group": "exotic"},
      {"id": "celestial", "name": "Celestial", "group": "exotic"},
      {"id": "draconic", "name": "Draconic", "group": "exotic"},
      {"id": "deep_speech", "name": "Deep Speech", "group": "exotic"},
      {"id": "infernal", "name": "Infernal", "group": "exotic"},
      {"id": "primordial", "name": "Primordial", "group": "exotic"},
      {"id": "sylvan", "name": "Sylvan", "group": "exotic"},
      {"id": "undercommon", "name": "Undercommon", "group": "exotic"},
      {"id": "thieves_cant", "name": "Thieves' Cant", "group": "secret"},
      {"id": "druidic", "name": "Druidic", "group": "secret"}
    ],
    "armorTypes": [
      {"id": "padded", "name": "Padded", "weight": "light", "ac": 11, "dexCap": null, "needsArmorWord": true},
      {"id": "leather", "name": "Leather", "weight": "light", "ac": 11, "dexCap": null, "needsArmorWord": true},
      {"id": "studded_leather", "name": "Studded Leather", "weight": "light", "ac": 12, "dexCap": null, "needsArmorWord": true},
      {"id": "hide", "name": "Hide", "weight": "medium", "ac": 12, "dexCap": 2, "needsArmorWord": true},
      {"id": "chain_shirt", "name": "Chain Shirt", "weight": "medium", "ac": 13, "dexCap": 2},
      {"id": "scale_mail", "name": "Scale Mail", "weight": "medium", "ac": 14, "dexCap": 2},
      {"id": "breastplate", "name": "Breastplate", "weight": "medium", "ac": 14, "dexCap": 2},
      {"id": "half_plate", "name": "Half Plate", "weight": "medium", "ac": 15, "dexCap": 2},
      {"id": "ring_mail", "name": "Ring Mail", "weight": "heavy", "ac": 14, "dexCap": 0},
      {"id": "chain_mail", "name": "Chain Mail", "weight": "heavy", "ac": 16, "dexCap": 0},
      {"id": "splint", "name": "Splint", "weight": "heavy", "ac": 17, "dexCap": 0},
      {"id": "plate", "name": "Plate", "weight": "heavy", "ac": 18, "dexCap": 0}
    ],
    "weaponTypes": [
      {"id": "club", "name": "Club", "martial": false, "ranged": false},
      {"id": "dagger", "name": "Dagger", "martial": false, "ranged": false},
      {"id": "greatclub", "name": "Greatclub", "martial": false, "ranged": false},
      {"id": "handaxe", "name": "Handaxe", "martial": false, "ranged": false},
      {"id": "javelin", "name": "Javelin", "martial": false, "ranged": false},
      {"id": "light_hammer", "name": "Light Hammer", "martial": false, "ranged": false},
      {"id": "mace", "name": "Mace", "martial": false, "ranged": false},
      {"id": "quarterstaff", "name": "Quarterstaff", "martial": false, "ranged": false},
      {"id": "sickle", "name": "Sickle", "martial": false, "ranged": false},
      {"id": "spear", "name": "Spear", "martial": false, "ranged": false},
      {"id": "yklwa", "name": "Yklwa", "martial": false, "ranged": false},
      {"id": "light_crossbow", "name": "Light Crossbow", "martial": false, "ranged": true},
      {"id": "dart", "name": "Dart", "martial": false, "ranged": true},
      {"id": "shortbow", "name": "Shortbow", "martial": false, "ranged": true},
      {"id": "sling", "name": "Sling", "martial": false, "ranged": true},
      {"id": "battleaxe", "name": "Battleaxe", "martial": true, "ranged": false},
      {"id": "flail", "name": "Flail", "martial": true, "ranged": false},
      {"id": "glaive", "name": "Glaive", "martial": true, "ranged": false},
      {"id": "greataxe", "name": "Greataxe", "martial": true, "ranged": false},
      {"id": "greatsword", "name": "Greatsword", "martial": true, "ranged": false},
      {"id": "halberd", "name": "Halberd", "martial": true, "ranged": false},
      {"id": "lance", "name": "Lance", "martial": true, "ranged": false},
      {"id": "longsword", "name": "Longsword", "martial": true, "ranged": false},
      {"id": "maul", "name": "Maul", "martial": true, "ranged": false},
      {"id": "morningstar", "name": "Morningstar", "martial": true, "ranged": false},
      {"id": "pike", "name": "Pike", "martial": true, "ranged": false},
      {"id": "rapier", "name": "Rapier", "martial": true, "ranged": false},
      {"id": "scimitar", "name": "Scimitar", "martial": true, "ranged": false},
      {"id": "shortsword", "name": "Shortsword", "martial": true, "ranged": false},
      {"id": "trident", "name": "Trident", "martial": true, "ranged": false},
      {"id": "war_pick", "name": "War Pick", "martial": true, "ranged": false},
      {"id": "warhammer", "name": "Warhammer", "martial": true, "ranged": false},
      {"id": "whip", "name": "Whip", "martial": true, "ranged": false},
      {"id": "blowgun", "name": "Blowgun", "martial": true, "ranged": true},
      {"id": "hand_crossbow", "name": "Hand Crossbow", "martial": true, "ranged": true},
      {"id": "heavy_crossbow", "name": "Heavy Crossbow", "martial": true, "ranged": true},
      {"id": "longbow", "name": "Longbow", "martial": true, "ranged": true},
      {"id": "net", "name": "Net", "martial": true, "ranged": true}
    ],
    "toolGroups": ["artisan", "gaming_set", "musical_instrument", "other"],
    "languageGroups": ["common", "exotic", "secret", "other"],
    "selectableLanguageGroups": ["common", "exotic", "other"]
  }
})json");
}

// how many cantrips and spells a class knows at each level (SRD 5.1's columns)
OrderedJson bookKnownSpells() {
    return OrderedJson::parse(R"json({
  "knownSpells": {
    "bard": {"cantrips": [2,2,2,3,3,3,3,3,3,4,4,4,4,4,4,4,4,4,4,4], "spells": [4,5,6,7,8,9,10,11,12,14,15,15,16,18,19,19,20,22,22,22]},
    "cleric": {"cantrips": [3,3,3,4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,5,5]},
    "druid": {"cantrips": [2,2,2,3,3,3,3,3,3,4,4,4,4,4,4,4,4,4,4,4]},
    "ranger": {"spells": [0,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11]},
    "sorcerer": {"cantrips": [4,4,4,5,5,5,5,5,5,6,6,6,6,6,6,6,6,6,6,6], "spells": [2,3,4,5,6,7,8,9,10,11,12,12,13,13,14,14,15,15,15,15]},
    "warlock": {"cantrips": [2,2,2,3,3,3,3,3,3,4,4,4,4,4,4,4,4,4,4,4], "spells": [2,3,4,5,6,7,8,9,10,10,11,11,12,12,13,13,14,14,15,15]},
    "wizard": {"cantrips": [3,3,3,4,4,4,4,4,4,5,5,5,5,5,5,5,5,5,5,5], "spells": [6,8,10,12,14,16,18,20,22,24,26,28,30,32,34,36,38,40,42,44],
               "spellbook": true}
  }
})json");
}

// What the rules must know about the books' classes (and the bundled homebrew classes the rules have always known), read through
// Dnd5eFacts, and the game's vocabulary a pack adds to (dnd5eVocabulary). Slot tables are named by shape; the multiclass needs are the 2014 Player's Handbook's; the spells-known columns are SRD 5.1's.
OrderedJson bookClassFacts() {
    OrderedJson facts = bookClassCasting();
    facts.update(bookNameWords());
    facts.update(bookVocabularyFacts());
    facts.update(bookKnownSpells());
    return facts;
}

}   // namespace

std::vector<OrderedJson> dnd5eRulesetDocuments() {
    OrderedJson classic =
        edition("dnd5e-2014", "D&D 5e (2014)", "The 2014 Player's Handbook rules: races, subraces, the classic feats.", "gold", "Race", "races");
    OrderedJson revised =
        edition("dnd5e-2024", "D&D 5e (2024)", "The 2024 revised rules: species, origin feats, weapon mastery.", "rules", "Species", "species");
    // What the D&D rules must know about each edition, read through Dnd5eFacts (rules A-18 and A-20): the rules name no edition themselves.
    // A document without a rulesetId is a 2014 one; the 2024 records of something both editions have carry the "_2024" suffix.
    classic["facts"] = OrderedJson{{"default", true}, {"idSuffix", ""}, {"rules", OrderedJson{{"greatWeaponFighting", "reroll_1_2"}}}};
    classic["facts"].update(bookClassFacts());
    revised["facts"] = OrderedJson{{"idSuffix", "_2024"},
                                   {"rules", OrderedJson{{"concentrationDcStopsAt30", true},
                                                         {"noOtherToolForOneHadTwice", true},   // the 2014 rules let the background's be another
                                                         {"exhaustionCostsSpeed", true},   // 5 ft of speed per level of exhaustion
                                                         {"halfCastersRoundUp", true},   // when the table's rule for it is on
                                                         {"heroicInspirationForAll", true},
                                                         {"longRestRestoresAllHitDice", true},   // SRD 5.2.1; SRD 5.1 gives back half the level
                                                         {"wildShapeKeepsOwnHitPoints", true},   // and gives temporary ones; a 2014 form has its own
                                                         {"greatWeaponFighting", "min_3"}}},
                                   {"martialArts", OrderedJson::parse(R"json({"monk_2024_martial_arts": {"classId": "monk",
                                        "dieByLevel": [[1, "1d6"], [5, "1d8"], [11, "1d10"], [17, "1d12"]]}})json")},
                                   {"halfProficiency", OrderedJson{{"bard_2024_jack_of_all_trades", OrderedJson::object()}}},
                                   {"extraActionFeatures", OrderedJson::array({"fighter_2024_action_surge"})}};
    return {classic, revised};
}

}   // namespace grimoire
