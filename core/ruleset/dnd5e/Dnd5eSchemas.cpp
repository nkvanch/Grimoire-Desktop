#include "core/ruleset/dnd5e/Dnd5eSchemas.h"
#include "core/io/JsonParse.h"

namespace grimoire {

namespace {

// field shorthands, kept as JSON so the whole set reads as the data it is
#define OPTIONAL_CONSTRAINT R"("constraints":{"optional":true})"
#define F_TEXT(id) R"({"id":")" id R"(","kind":"text",)" OPTIONAL_CONSTRAINT "}"
#define F_TEXT_REQ(id) R"({"id":")" id R"(","kind":"text"})"
#define F_BOOL(id) R"({"id":")" id R"(","kind":"boolean",)" OPTIONAL_CONSTRAINT "}"
#define F_NUM(id) R"({"id":")" id R"(","kind":"number",)" OPTIONAL_CONSTRAINT "}"
#define F_OPAQUE(id) R"({"id":")" id R"(","kind":"opaque",)" OPTIONAL_CONSTRAINT "}"
#define F_LIST_TEXT(id) R"({"id":")" id R"(","kind":"list","constraints":{"itemKind":"text","optional":true}})"
#define F_LIST_NUM(id) R"({"id":")" id R"(","kind":"list","constraints":{"itemKind":"number","optional":true}})"
#define F_LIST_OPAQUE(id) R"({"id":")" id R"(","kind":"list","constraints":{"itemKind":"opaque","optional":true}})"
#define F_LIST_OPAQUE_REQ(id) R"({"id":")" id R"(","kind":"list","constraints":{"itemKind":"opaque"}})"
#define F_NUM_REQ(id) R"({"id":")" id R"(","kind":"number"})"
#define F_INT_REQ(id) R"({"id":")" id R"(","kind":"number","constraints":{"integer":true,"min":0}})"
#define F_BOOL_REQ(id) R"({"id":")" id R"(","kind":"boolean"})"
#define F_OPAQUE_REQ(id) R"({"id":")" id R"(","kind":"opaque"})"
#define F_TEXT_NULLABLE_REQ(id) R"({"id":")" id R"(","kind":"text","constraints":{"nullable":true}})"
#define F_LIST_TEXT_REQ(id) R"({"id":")" id R"(","kind":"list","constraints":{"itemKind":"text"}})"

const char* const kClass =
    R"({"id":"dnd5e.class.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ(
        "id") "," F_TEXT_REQ("name") ","
                                     R"({"id":"hitDie","kind":"number","constraints":{"integer":true,"min":1}},)" F_TEXT("description") "," F_TEXT("hpAbility") "," F_TEXT("equipmentNotes") "," F_TEXT("rulesetId") "," F_LIST_TEXT("savingThrows") "," F_LIST_TEXT("armorProfs") "," F_LIST_TEXT("weaponProfs") "," F_LIST_TEXT("toolProfs") "," F_LIST_TEXT("startingEquipment") "," F_LIST_NUM(
                                         "asiLevels") "," F_TEXT("spellcastingAbility") "," F_TEXT("spellcastingStyle") "," F_TEXT("spellPreparationPolicy") "," F_TEXT("ritualCastingPolicy") "," F_NUM("spellcastingStartLevel") "," F_LIST_TEXT("spellcastingAbilityOptions") "," F_OPAQUE("levelFeatures") "," F_OPAQUE("levelChoices") "," F_OPAQUE("multiclassProficiencies") "," F_OPAQUE("spellListSource") "," F_OPAQUE("origin") "," F_LIST_OPAQUE("features") "," F_OPAQUE("rawProgression") "," F_OPAQUE("provenance") "," F_BOOL("srd") "]}";

const char* const kSubclass = R"({"id":"dnd5e.subclass.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ("name") "," F_TEXT_REQ(
    "classId") "," F_LIST_OPAQUE_REQ("entries") "," F_TEXT("rulesetId") "," F_OPAQUE("origin") "," F_OPAQUE("provenance") "," F_BOOL("srd") "]}";

const char* const kRace =
    R"({"id":"dnd5e.race.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ("name") "," F_LIST_OPAQUE_REQ("features") "," F_TEXT("size") "," F_TEXT("age") "," F_TEXT("description") "," F_LIST_TEXT("languages") "," F_TEXT("rulesetId") "," F_LIST_OPAQUE(
        "subraces") "," F_LIST_OPAQUE("resources") "," F_LIST_OPAQUE("pendingChoices") "," F_OPAQUE("ancestryChoice") "," F_OPAQUE("flexibleAsi") "," F_OPAQUE("origin") "," F_OPAQUE("homebr"
                                                                                                                                                                                      "ewDraf"
                                                                                                                                                                                      "t") "," F_OPAQUE("provenance") "," F_BOOL("subracesOptional") "," F_BOOL("srd") "]}";

const char* const kSubrace =
    R"({"id":"dnd5e.subrace.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ("name") "," F_TEXT_REQ("parentId") "," F_LIST_OPAQUE_REQ(
        "features") "," F_LIST_OPAQUE("resources") "," F_LIST_OPAQUE("pendingChoices") "," F_LIST_TEXT("languages") "," F_TEXT("rulesetId") "," F_OPAQUE("origi"
                                                                                                                                                         "n") "," F_OPAQUE("homebrewDra"
                                                                                                                                                                           "ft") "]}";

const char* const kBackground =
    R"({"id":"dnd5e.background.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ("name") "," F_LIST_OPAQUE_REQ("features") "," F_LIST_OPAQUE("pendingChoices") "," F_TEXT("rulesetId") "," F_TEXT(
        "originFeat") "," F_LIST_TEXT("toolProficiencies") "," F_LIST_TEXT("languages") "," F_OPAQUE("origin") "," F_OPAQUE("homebrewDr"
                                                                                                                            "aft") "," F_OPAQUE("provenanc"
                                                                                                                                                "e") "," F_OPAQUE("flexibleAsi") "," F_BOOL("srd") "]}";

// the other seven: what is in every real record of the type is required, the rest is optional (measured on both SRD packs and the phone app's compiled records)
const char* const kItem =
    R"({"id":"dnd5e.item.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ("name") "," F_TEXT_REQ("cost") "," F_NUM_REQ("weight") "," F_LIST_OPAQUE_REQ("features") "," F_LIST_TEXT_REQ(
        "properties") "," F_TEXT("rulesetId") "," F_TEXT("imageUri") "," F_OPAQUE("origin") "," F_OPAQUE("homebrewDraft") "," F_OPAQUE("provenance") "," F_BOOL("srd") "]}";

const char* const kSpell =
    R"({"id":"dnd5e.spell.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ(
        "id") "," F_TEXT_REQ("name") "," F_INT_REQ("level") "," F_TEXT_REQ("s"
                                                                           "c"
                                                                           "h"
                                                                           "o"
                                                                           "o"
                                                                           "l") "," F_TEXT_REQ("castingTime") "," F_TEXT_REQ("range") "," F_TEXT_REQ("duration") "," F_TEXT_REQ("description") "," F_LIST_TEXT_REQ("components") "," F_BOOL_REQ("ritual") "," F_BOOL_REQ("concentration") "," F_TEXT_NULLABLE_REQ("upcast") "," F_LIST_TEXT("classes") "," F_TEXT("material") "," F_LIST_TEXT("spellType") "," F_LIST_OPAQUE("cantripScaling") "," F_TEXT("rulesetId") "," F_OPAQUE("origin") "," F_OPAQUE("provenance") "," F_BOOL("srd") "]}";

// a feat, and a standalone feature, which is a bare feat (the same record is compiled for both)
#define FEAT_FIELDS(schemaId)                                                                                                                                                                                                        \
    R"({"id":")" schemaId                                                                                                                                                                                                            \
    R"(","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ("name") "," F_TEXT_REQ("description") "," F_TEXT_REQ("source") "," F_OPAQUE_REQ("feature") "," F_TEXT_NULLABLE_REQ("prerequisite") "," F_TEXT( \
        "category") "," F_OPAQUE("abilityChoice") "," F_OPAQUE("skillChoice") "," F_LIST_OPAQUE("pendingChoices") "," F_LIST_OPAQUE("resources") "," F_TEXT("rulesetId") "," F_OPAQUE("origin") "," F_OPAQUE("provenance") "," F_BOOL("srd") "]}"
const char* const kFeat = FEAT_FIELDS("dnd5e.feat.v1");
const char* const kFeature = FEAT_FIELDS("dnd5e.feature.v1");

const char* const
    kMonster = R"({"id":"dnd5e.monster.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ("name") "," F_TEXT_REQ("alignment") "," F_TEXT_REQ("size") "," F_TEXT_REQ("type") "," F_NUM_REQ(
        "cr") "," F_NUM_REQ("speed") "," F_OPAQUE_REQ("ac") "," F_OPAQUE_REQ("hp") "," F_OPAQUE_REQ("stats") "," F_OPAQUE_REQ("skills") "," F_LIST_OPAQUE_REQ("features") "," F_LIST_TEXT_REQ("languages") "," F_LIST_TEXT_REQ("savingThrows") "," F_LIST_TEXT_REQ("senses") "," F_NUM("legendaryActions") "," F_LIST_OPAQUE("resources") "," F_TEXT("rulesetId") "," F_OPAQUE("origin") "," F_OPAQUE("provenance") "," F_BOOL("srd") "]}";

const char* const kCondition = R"({"id":"dnd5e.condition.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ(
    "name") "," F_TEXT_REQ("description") "," F_LIST_OPAQUE_REQ("features") "," F_TEXT("rulesetId") "," F_OPAQUE("origin") "," F_OPAQUE("provenance") "]}";

const char* const kSpellList = R"({"id":"dnd5e.spellList.v1","rulesetId":"dnd5e","version":1,"fields":[)" F_TEXT_REQ("id") "," F_TEXT_REQ(
    "name") "," F_LIST_TEXT_REQ("spellIds") "," F_TEXT("classId") "," F_TEXT("description") "," F_TEXT("rulesetId") "]}";

}   // namespace

std::vector<SchemaDefinition> dnd5eV1Schemas() {
    std::vector<SchemaDefinition> out;
    for (const char* text : {kRace, kSubrace, kClass, kSubclass, kBackground, kItem, kSpell, kFeat, kFeature, kMonster, kCondition, kSpellList}) {
        auto parsed = SchemaDefinition::fromJson(parseJson(text));
        if (parsed) out.push_back(std::move(*parsed));
    }
    return out;
}

Result<void> addDnd5eV1Schemas(SchemaRegistry& registry) {
    for (auto& schema : dnd5eV1Schemas()) {
        auto added = registry.add(std::move(schema));
        if (!added) return added;
    }
    return {};
}

std::string dnd5eV1SchemaIdFor(const std::string& recordType) {
    static const char* const types[] = {"race",  "subrace", "class",   "subclass", "background", "item",
                                        "spell", "feat",    "feature", "monster",  "condition",  "spellList"};
    for (const char* type : types) {
        if (recordType == type) return "dnd5e." + recordType + ".v1";
    }
    return std::string();
}

}   // namespace grimoire
