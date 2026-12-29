#include "core/ruleset/dnd5e/Dnd5eSchemasV2.h"
#include "core/io/JsonParse.h"

namespace grimoire {

namespace {

#define ABILITIES R"(["str","dex","con","int","wis","cha"])"
#define SIZES R"(["Tiny","Small","Medium","Large","Huge","Gargantuan"])"
#define OPTIONAL_FLAG R"("optional":true)"
// where a requirement tree may appear: each predicate is checked against the mechanic registry (kRequirementPredicateKind)
#define REQUIREMENT_MECHANIC R"("mechanicKind":"requirement_predicate","mechanicOperatorKey":"predicate","mechanicChildrenKey":"children")"

// the variables an HP formula may use; anything else is reported
#define HP_VARIABLES R"("variables":["con_modifier","level","hit_die"])"

const char* const kValueContract = R"({"id":"std.value_contract","version":1,"fields":[
    {"id":"kind","kind":"text"},
    {"id":"constraints","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}}]})";

const char* const kChoice = R"({"id":"std.choice","version":1,"fields":[
    {"id":"id","kind":"text"},
    {"id":"prompt","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"output","kind":"object","constraints":{"schema":"std.value_contract"}}]})";

// A node names a predicate, combines its children, or both; one with neither says nothing and is refused. A predicate is only
// ever evaluated if the mechanic registry knows it (Requirements.h); the class schema marks where one may appear.
const char* const kRequirement = R"({"id":"std.requirement","version":1,"requireAnyOf":[["predicate","children"]],"fields":[
    {"id":"id","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"predicate","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"combine","kind":"enum","constraints":{"options":["all","any","not"],)" OPTIONAL_FLAG R"(}},
    {"id":"parameters","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"children","kind":"list","constraints":{"itemSchema":"std.requirement",)" OPTIONAL_FLAG R"(}}]})";

const char* const kHealth = R"({"id":"dnd5e.class.v2.health","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"hitDie","kind":"number","constraints":{"integer":true,"min":1}},
    {"id":"hpAbility","kind":"enum","constraints":{"options":)" ABILITIES R"(,)" OPTIONAL_FLAG R"(}},
    {"id":"startingHp","kind":"fixed_or_choice","constraints":{"valueKind":"formula","valueConstraints":{)" HP_VARIABLES R"(,"min":1},)" OPTIONAL_FLAG R"(}},
    {"id":"hpPerLevel","kind":"fixed_or_choice","constraints":{"valueKind":"formula","valueConstraints":{)" HP_VARIABLES R"(,"min":1},)" OPTIONAL_FLAG
                            R"(}}]})";

const char* const kEquipmentEntry = R"({"id":"dnd5e.class.v2.equipment_entry","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"item","kind":"text"},
    {"id":"qty","kind":"number","constraints":{"integer":true,"min":1}}]})";

const char* const kEquipmentPackage = R"({"id":"dnd5e.class.v2.equipment_package","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"id","kind":"text"},
    {"id":"label","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"items","kind":"list","constraints":{"itemSchema":"dnd5e.class.v2.equipment_entry"}}]})";

const char* const kEquipmentAlternative = R"({"id":"dnd5e.class.v2.equipment_alternative","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"id","kind":"text"},
    {"id":"label","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"choose","kind":"number","constraints":{"integer":true,"min":1,)" OPTIONAL_FLAG R"(}},
    {"id":"options","kind":"list","constraints":{"itemSchema":"dnd5e.class.v2.equipment_package","uniqueBy":"id","minItems":2}}]})";

const char* const kEquipment = R"({"id":"dnd5e.class.v2.equipment","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"fixed","kind":"list","constraints":{"itemSchema":"dnd5e.class.v2.equipment_entry",)" OPTIONAL_FLAG R"(}},
    {"id":"packages","kind":"list","constraints":{"itemSchema":"dnd5e.class.v2.equipment_package","uniqueBy":"id",)" OPTIONAL_FLAG R"(}},
    {"id":"alternatives","kind":"list","constraints":{"itemSchema":"dnd5e.class.v2.equipment_alternative","uniqueBy":"id",)" OPTIONAL_FLAG R"(}},
    {"id":"wealth","kind":"formula","constraints":{)" OPTIONAL_FLAG R"(}}]})";

// A casting system. `learningModel` names how spells are acquired; the three built-in models are the ones the app
// implements. "custom" is for a model it does not: the rule is then written in `customLearning`, which may only be a
// manual instruction, so the engine never pretends to run it.
const char* const kCasting = R"({"id":"dnd5e.class.v2.casting","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"id","kind":"text"},
    {"id":"style","kind":"enum","constraints":{"options":["full","half","pact"],)" OPTIONAL_FLAG R"(}},
    {"id":"ability","kind":"fixed_or_choice","constraints":{"valueKind":"enum","valueConstraints":{"options":)" ABILITIES R"(},)" OPTIONAL_FLAG R"(}},
    {"id":"learningModel","kind":"enum","constraints":{"options":["known","spellbook_prepared","full_list_prepared","custom"],)" OPTIONAL_FLAG R"(}},
    {"id":"customLearning","kind":"object","constraints":{"mechanicKind":"casting_learning",)" OPTIONAL_FLAG R"(}},
    {"id":"ritualCasting","kind":"enum","constraints":{"options":["known","prepared","spellbook"],)" OPTIONAL_FLAG R"(}},
    {"id":"startLevel","kind":"number","constraints":{"integer":true,"min":1,)" OPTIONAL_FLAG R"(}},
    {"id":"spellListSource","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}}]})";

const char* const kClass = R"({"id":"dnd5e.class.v2","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"description","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"rulesetId","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"equipmentNotes","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"health","kind":"object","constraints":{"schema":"dnd5e.class.v2.health"}},
    {"id":"savingThrows","kind":"list","constraints":{"itemKind":"enum","itemConstraints":{"options":)" ABILITIES R"(},)" OPTIONAL_FLAG R"(}},
    {"id":"armorProfs","kind":"list","constraints":{"itemKind":"text",)" OPTIONAL_FLAG R"(}},
    {"id":"weaponProfs","kind":"list","constraints":{"itemKind":"text",)" OPTIONAL_FLAG R"(}},
    {"id":"toolProfs","kind":"list","constraints":{"itemKind":"text",)" OPTIONAL_FLAG R"(}},
    {"id":"asiLevels","kind":"list","constraints":{"itemKind":"number",)" OPTIONAL_FLAG R"(}},
    {"id":"startingEquipment","kind":"object","constraints":{"schema":"dnd5e.class.v2.equipment",)" OPTIONAL_FLAG R"(}},
    {"id":"casting","kind":"list","constraints":{"itemSchema":"dnd5e.class.v2.casting","uniqueBy":"id",)" OPTIONAL_FLAG R"(}},
    {"id":"choices","kind":"list","constraints":{"itemSchema":"std.choice","uniqueBy":"id",)" OPTIONAL_FLAG R"(}},
    {"id":"parentClass","kind":"reference","constraints":{"schema":"dnd5e.class.v2",)" OPTIONAL_FLAG R"(}},
    {"id":"entryRequirements","kind":"object","constraints":{"schema":"std.requirement",)" REQUIREMENT_MECHANIC R"(,)" OPTIONAL_FLAG R"(}},
    {"id":"multiclassEntryRequirements","kind":"object","constraints":{"schema":"std.requirement",)" REQUIREMENT_MECHANIC R"(,)" OPTIONAL_FLAG R"(}},
    {"id":"levelFeatures","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"levelChoices","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"multiclassProficiencies","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"features","kind":"list","constraints":{"itemKind":"opaque",)" OPTIONAL_FLAG R"(}},
    {"id":"rawProgression","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"origin","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"provenance","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"srd","kind":"boolean","constraints":{)" OPTIONAL_FLAG R"(}}]})";

const char* const kRace = R"({"id":"dnd5e.race.v2","rulesetId":"dnd5e","version":2,"fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"features","kind":"list","constraints":{"itemKind":"opaque"}},
    {"id":"description","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"rulesetId","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"age","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"ageMechanics","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"creatureType","kind":"text","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"size","kind":"fixed_or_choice","constraints":{"valueKind":"enum","valueConstraints":{"options":)" SIZES R"(},)" OPTIONAL_FLAG R"(}},
    {"id":"languages","kind":"fixed_or_choice","constraints":{"valueKind":"list","valueConstraints":{"itemKind":"text"},)" OPTIONAL_FLAG R"(}},
    {"id":"parentRace","kind":"reference","constraints":{"schema":"dnd5e.race.v2",)" OPTIONAL_FLAG R"(}},
    {"id":"choices","kind":"list","constraints":{"itemSchema":"std.choice","uniqueBy":"id",)" OPTIONAL_FLAG R"(}},
    {"id":"subraces","kind":"list","constraints":{"itemKind":"opaque",)" OPTIONAL_FLAG R"(}},
    {"id":"resources","kind":"list","constraints":{"itemKind":"opaque",)" OPTIONAL_FLAG R"(}},
    {"id":"pendingChoices","kind":"list","constraints":{"itemKind":"opaque",)" OPTIONAL_FLAG R"(}},
    {"id":"ancestryChoice","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"flexibleAsi","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"origin","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"homebrewDraft","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"provenance","kind":"opaque","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"subracesOptional","kind":"boolean","constraints":{)" OPTIONAL_FLAG R"(}},
    {"id":"srd","kind":"boolean","constraints":{)" OPTIONAL_FLAG R"(}}]})";

// The game's vocabulary a pack adds to (Dnd5eFacts dnd5eVocabulary): a record with a books' id renames that entry.
const char* const kSkill = R"({"id":"dnd5e.skill","rulesetId":"dnd5e","version":1,"fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"ability","kind":"enum","constraints":{"options":["str","dex","con","int","wis","cha"]}}]})";

const char* const kTool = R"({"id":"dnd5e.tool","rulesetId":"dnd5e","version":1,"fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"group","kind":"text"}]})";

const char* const kLanguage = R"({"id":"dnd5e.language","rulesetId":"dnd5e","version":1,"fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"group","kind":"text"}]})";

const char* const kWeaponType = R"({"id":"dnd5e.weapon_type","rulesetId":"dnd5e","version":1,"fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"martial","kind":"boolean"},
    {"id":"ranged","kind":"boolean"}]})";

const char* const kArmorType = R"({"id":"dnd5e.armor_type","rulesetId":"dnd5e","version":1,"fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"weight","kind":"enum","constraints":{"options":["light","medium","heavy"]}},
    {"id":"ac","kind":"number","constraints":{"integer":true,"min":0,"max":30}},
    {"id":"dexCap","kind":"number","constraints":{"integer":true,"min":0,"max":10,"optional":true}},
    {"id":"needsArmorWord","kind":"boolean","constraints":{"optional":true}}]})";

// An infusion, and an option added to lists a class picks from (rules/OptionLists.h reads them); the phone app's categories of the same names.
const char* const kInfusion = R"({"id":"dnd5e.infusion","rulesetId":"dnd5e","version":1,"label":"Infusion","fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"description","kind":"text","constraints":{"optional":true}},
    {"id":"minLevel","kind":"number","constraints":{"integer":true,"min":1,"max":20,"optional":true}},
    {"id":"feature","kind":"opaque","constraints":{"optional":true}},
    {"id":"homebrewDraft","kind":"opaque","constraints":{"optional":true}},
    {"id":"itemType","kind":"text","constraints":{"optional":true}}]})";

const char* const kOption = R"({"id":"dnd5e.option","rulesetId":"dnd5e","version":1,"label":"Class option","fields":[
    {"id":"id","kind":"text"},
    {"id":"name","kind":"text"},
    {"id":"description","kind":"text","constraints":{"optional":true}},
    {"id":"minLevel","kind":"number","constraints":{"integer":true,"min":1,"max":20,"optional":true}},
    {"id":"feature","kind":"opaque","constraints":{"optional":true}},
    {"id":"homebrewDraft","kind":"opaque","constraints":{"optional":true}},
    {"id":"lists","kind":"list","constraints":{"itemKind":"text"}}]})";

} // namespace

std::vector<SchemaDefinition> dnd5eV2Schemas() {
    std::vector<SchemaDefinition> out;
    for (const char* text : {kValueContract, kChoice, kRequirement, kHealth, kEquipmentEntry, kEquipmentPackage, kEquipmentAlternative, kEquipment, kCasting,
                             kClass, kRace, kSkill, kTool, kLanguage, kWeaponType, kArmorType, kInfusion, kOption}) {
        auto parsed = SchemaDefinition::fromJson(parseJson(text));
        if (parsed) out.push_back(std::move(*parsed));
    }
    return out;
}

Result<void> addDnd5eV2Schemas(SchemaRegistry& registry) {
    for (auto& schema : dnd5eV2Schemas()) {
        auto added = registry.add(std::move(schema));
        if (!added) return added;
    }
    return {};
}

std::string dnd5eV2SchemaIdFor(const std::string& recordType) {
    if (recordType == "race" || recordType == "class") return "dnd5e." + recordType + ".v2";
    return std::string();
}

Result<void> addDnd5eRequirementPredicates(MechanicRegistry& registry) {
    for (const char* predicate : {"ability_score_at_least", "level_at_least", "has_feature", "has_proficiency"}) {
        MechanicDescriptor d;
        d.operatorId = predicate;
        d.appliesToKind = "requirement_predicate";
        d.support = MechanicSupport::ManualOnly;
        d.label = "checked at the table";
        auto added = registry.add(std::move(d));
        if (!added) return added;
    }
    return {};
}

} // namespace grimoire
