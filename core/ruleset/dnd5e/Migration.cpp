#include "core/ruleset/dnd5e/Migration.h"
#include "core/io/JsonMembers.h"

#include <set>

namespace grimoire {

namespace {

const std::set<std::string> kAbilities = {"str", "dex", "con", "int", "wis", "cha"};
const std::set<std::string> kSizes = {"Tiny", "Small", "Medium", "Large", "Huge", "Gargantuan"};
const std::set<std::string> kStyles = {"full", "half", "pact"};
const std::set<std::string> kLearning = {"known", "spellbook_prepared", "full_list_prepared"};
const std::set<std::string> kRitual = {"known", "prepared", "spellbook"};

const char* const kAbilityChoice = "primary.ability";
const char* const kAbilityPrompt = "Spellcasting ability";

std::string quoted(const std::string& text) { return "'" + text + "'"; }

// the text at `key`, which must be one of `allowed`
Result<std::string> oneOf(const OrderedJson& record, const char* key, const std::set<std::string>& allowed) {
    const OrderedJson& v = record.at(key);
    if (!v.is_string() || !allowed.count(v.get<std::string>())) {
        return fail(ErrorCode::InvalidSchema, std::string(key) + " has a value the v2 vocabulary does not include: " + v.dump(), key);
    }
    return v.get<std::string>();
}

OrderedJson fixedValue(OrderedJson value) {
    OrderedJson wrapped = OrderedJson::object();
    wrapped["fixed"] = std::move(value);
    return wrapped;
}

// v2 -> v1: the plain value of a fixed-or-choice member, refusing a player choice
Result<OrderedJson> plainValue(const OrderedJson& record, const char* key) {
    const OrderedJson& v = record.at(key);
    if (!v.is_object() || v.size() != 1 || !v.contains("fixed")) {
        return fail(ErrorCode::InvalidOperation, "cannot downgrade: " + quoted(key) + " is chosen by the player, and v1 holds only a plain value", key);
    }
    return v["fixed"];
}

Result<void> refuseIfPresent(const OrderedJson& record, std::initializer_list<const char*> keys, const char* why) {
    for (const char* key : keys) {
        if (record.contains(key)) return fail(ErrorCode::InvalidOperation, std::string("cannot downgrade: ") + quoted(key) + " " + why, key);
    }
    return {};
}

Result<void> refuseIfCollides(const OrderedJson& record, std::initializer_list<const char*> keys) {
    for (const char* key : keys) {
        if (record.contains(key)) {
            return fail(
                ErrorCode::InvalidOperation,
                std::string("the record already has a member named ") + quoted(key) + ", which v2 uses for something else; migrating would overwrite it", key);
        }
    }
    return {};
}

// ---- class ----------------------------------------------------------------------------------------------------------

Result<OrderedJson> classToV2(const OrderedJson& v1) {
    if (auto clear = refuseIfCollides(v1, {"health", "casting", "choices"}); !clear) return tl::unexpected<Error>(clear.error());
    if (!v1.contains("hitDie") || !v1["hitDie"].is_number_integer() || v1["hitDie"].get<long long>() < 1) {
        return fail(ErrorCode::InvalidSchema, "hitDie must be a whole number of at least 1", "hitDie");
    }
    static const std::set<std::string> consumed = {"hitDie",
                                                   "hpAbility",
                                                   "startingEquipment",
                                                   "spellcastingAbility",
                                                   "spellcastingAbilityOptions",
                                                   "spellcastingStyle",
                                                   "spellPreparationPolicy",
                                                   "ritualCastingPolicy",
                                                   "spellcastingStartLevel",
                                                   "spellListSource"};
    OrderedJson out = OrderedJson::object();
    for (const auto& [key, member] : v1.items()) {
        if (!consumed.count(key)) out[key] = member;
    }

    OrderedJson health = OrderedJson::object();
    health["hitDie"] = v1["hitDie"];
    if (v1.contains("hpAbility")) {
        auto ability = oneOf(v1, "hpAbility", kAbilities);
        if (!ability) return tl::unexpected<Error>(ability.error());
        health["hpAbility"] = *ability;
    }
    out["health"] = std::move(health);

    if (v1.contains("startingEquipment")) {
        if (!v1["startingEquipment"].is_array()) return fail(ErrorCode::InvalidSchema, "startingEquipment must be a list of item ids", "startingEquipment");
        OrderedJson fixed = OrderedJson::array();
        for (size_t i = 0; i < v1["startingEquipment"].size(); ++i) {
            const OrderedJson& item = v1["startingEquipment"][i];
            if (!item.is_string()) return fail(ErrorCode::InvalidSchema, "an item id must be text", "startingEquipment[" + std::to_string(i) + "]");
            OrderedJson entry = OrderedJson::object();
            entry["item"] = item;
            entry["qty"] = 1;
            fixed.push_back(std::move(entry));
        }
        OrderedJson equipment = OrderedJson::object();
        equipment["fixed"] = std::move(fixed);
        out["startingEquipment"] = std::move(equipment);
    }

    bool casts = false;
    for (const char* key : {"spellcastingAbility", "spellcastingAbilityOptions", "spellcastingStyle", "spellPreparationPolicy", "ritualCastingPolicy",
                            "spellcastingStartLevel", "spellListSource"}) {
        casts = casts || v1.contains(key);
    }
    if (casts) {
        if (v1.contains("spellcastingAbility") && v1.contains("spellcastingAbilityOptions")) {
            return fail(
                ErrorCode::InvalidOperation,
                "the record states both a fixed spellcasting ability and a list of allowed ones; nothing records which one applies, so it is not migrated",
                "spellcastingAbility");
        }
        OrderedJson entry = OrderedJson::object();
        OrderedJson choices = OrderedJson::array();
        entry["id"] = "primary";
        if (v1.contains("spellcastingStyle")) {
            auto style = oneOf(v1, "spellcastingStyle", kStyles);
            if (!style) return tl::unexpected<Error>(style.error());
            entry["style"] = *style;
        }
        if (v1.contains("spellcastingAbility")) {
            auto ability = oneOf(v1, "spellcastingAbility", kAbilities);
            if (!ability) return tl::unexpected<Error>(ability.error());
            entry["ability"] = fixedValue(*ability);
        }
        if (v1.contains("spellcastingAbilityOptions")) {
            const OrderedJson& options = v1["spellcastingAbilityOptions"];
            bool ok = options.is_array() && !options.empty();
            if (ok)
                for (const auto& o : options) ok = ok && o.is_string() && kAbilities.count(o.get<std::string>());
            if (!ok) return fail(ErrorCode::InvalidSchema, "spellcastingAbilityOptions must be a non-empty list of abilities", "spellcastingAbilityOptions");
            OrderedJson output = OrderedJson::object();
            output["kind"] = "enum";
            output["constraints"] = OrderedJson::object();
            output["constraints"]["options"] = options;
            OrderedJson choice = OrderedJson::object();
            choice["id"] = kAbilityChoice;
            choice["prompt"] = kAbilityPrompt;
            choice["output"] = std::move(output);
            choices.push_back(std::move(choice));
            OrderedJson pick = OrderedJson::object();
            pick["choiceId"] = kAbilityChoice;
            entry["ability"] = std::move(pick);
        }
        if (v1.contains("spellPreparationPolicy")) {
            auto policy = oneOf(v1, "spellPreparationPolicy", kLearning);
            if (!policy) return tl::unexpected<Error>(policy.error());
            entry["learningModel"] = *policy;
        }
        if (v1.contains("ritualCastingPolicy")) {
            auto ritual = oneOf(v1, "ritualCastingPolicy", kRitual);
            if (!ritual) return tl::unexpected<Error>(ritual.error());
            entry["ritualCasting"] = *ritual;
        }
        if (v1.contains("spellcastingStartLevel")) {
            const OrderedJson& level = v1["spellcastingStartLevel"];
            if (!level.is_number_integer() || level.get<long long>() < 1) {
                return fail(ErrorCode::InvalidSchema, "spellcastingStartLevel must be a whole number of at least 1", "spellcastingStartLevel");
            }
            entry["startLevel"] = level;
        }
        if (v1.contains("spellListSource")) entry["spellListSource"] = v1["spellListSource"];
        OrderedJson list = OrderedJson::array();
        list.push_back(std::move(entry));
        out["casting"] = std::move(list);
        if (!choices.empty()) out["choices"] = std::move(choices);
    }
    return out;
}

Result<OrderedJson> classToV1(const OrderedJson& v2) {
    if (auto clear = refuseIfPresent(v2, {"parentClass", "entryRequirements", "multiclassEntryRequirements"}, "is not something v1 can hold"); !clear) {
        return tl::unexpected<Error>(clear.error());
    }
    if (!v2.contains("health") || !v2["health"].is_object() || !v2["health"].contains("hitDie")) {
        return fail(ErrorCode::InvalidSchema, "a v2 class needs health.hitDie", "health");
    }
    const OrderedJson& health = v2["health"];
    for (const auto& [key, member] : health.items()) {
        (void)member;
        if (key == "hitDie" || key == "hpAbility") continue;
        return fail(ErrorCode::InvalidOperation,
                    "cannot downgrade: health." + key + " is set, and v1 takes a class's hit points from the die and the campaign's hit-point mode",
                    "health." + key);
    }

    static const std::set<std::string> removed = {"health", "startingEquipment", "casting", "choices"};
    OrderedJson out = OrderedJson::object();
    for (const auto& [key, member] : v2.items()) {
        if (!removed.count(key)) out[key] = member;
    }
    out["hitDie"] = health["hitDie"];
    if (health.contains("hpAbility")) out["hpAbility"] = health["hpAbility"];

    if (v2.contains("startingEquipment")) {
        const OrderedJson& equipment = v2["startingEquipment"];
        if (!equipment.is_object()) return fail(ErrorCode::InvalidSchema, "startingEquipment must be an object", "startingEquipment");
        for (const auto& [key, member] : equipment.items()) {
            (void)member;
            if (key != "fixed") {
                return fail(ErrorCode::InvalidOperation, "cannot downgrade: startingEquipment." + key + " is set, and v1 holds only a plain list of items",
                            "startingEquipment." + key);
            }
        }
        OrderedJson ids = OrderedJson::array();
        const OrderedJson fixed = equipment.contains("fixed") ? equipment["fixed"] : OrderedJson::array();
        if (!fixed.is_array()) return fail(ErrorCode::InvalidSchema, "startingEquipment.fixed must be a list", "startingEquipment.fixed");
        for (size_t i = 0; i < fixed.size(); ++i) {
            const OrderedJson& entry = fixed[i];
            const std::string at = "startingEquipment.fixed[" + std::to_string(i) + "]";
            if (!entry.is_object() || !entry.contains("item") || !entry["item"].is_string())
                return fail(ErrorCode::InvalidSchema, "an entry needs an item id", at);
            if (!entry.contains("qty") || entry["qty"] != 1 || entry.size() != 2) {
                return fail(ErrorCode::InvalidOperation, "cannot downgrade: the entry is not a single item, and v1 has no quantities", at);
            }
            ids.push_back(entry["item"]);
        }
        out["startingEquipment"] = std::move(ids);
    }

    bool abilityChoiceUsed = false;
    if (v2.contains("casting")) {
        const OrderedJson& casting = v2["casting"];
        if (!casting.is_array() || casting.size() != 1) {
            return fail(ErrorCode::InvalidOperation,
                        "cannot downgrade: v1 holds exactly one casting system, and this class has " + std::to_string(casting.is_array() ? casting.size() : 0),
                        "casting");
        }
        const OrderedJson& entry = casting[0];
        if (!entry.is_object() || textMember(entry, "id") != "primary") {
            return fail(ErrorCode::InvalidOperation, "cannot downgrade: v1 has no id for a casting system, and this one is not the primary one",
                        "casting[0].id");
        }
        if (entry.contains("learningModel") && entry["learningModel"] == "custom") {
            return fail(ErrorCode::InvalidOperation, "cannot downgrade: a custom learning model has no v1 equivalent", "casting[0].learningModel");
        }
        for (const auto& [key, member] : entry.items()) {
            (void)member;
            static const std::set<std::string> known = {"id", "style", "ability", "learningModel", "ritualCasting", "startLevel", "spellListSource"};
            if (!known.count(key)) {
                return fail(ErrorCode::InvalidOperation, "cannot downgrade: casting[0]." + key + " is not something v1 can hold", "casting[0]." + key);
            }
        }
        if (entry.contains("style")) out["spellcastingStyle"] = entry["style"];
        if (entry.contains("learningModel")) out["spellPreparationPolicy"] = entry["learningModel"];
        if (entry.contains("ritualCasting")) out["ritualCastingPolicy"] = entry["ritualCasting"];
        if (entry.contains("startLevel")) out["spellcastingStartLevel"] = entry["startLevel"];
        if (entry.contains("spellListSource")) out["spellListSource"] = entry["spellListSource"];
        if (entry.contains("ability")) {
            const OrderedJson& ability = entry["ability"];
            if (ability.is_object() && ability.size() == 1 && ability.contains("fixed")) {
                out["spellcastingAbility"] = ability["fixed"];
            } else if (ability.is_object() && ability.size() == 1 && ability.contains("choiceId") && ability["choiceId"] == kAbilityChoice) {
                // the one choice this migration creates, in exactly the shape it creates it
                const OrderedJson& choices = v2.contains("choices") ? v2["choices"] : OrderedJson::array();
                bool matches = choices.is_array() && choices.size() == 1 && choices[0].is_object() && textMember(choices[0], "id") == kAbilityChoice;
                if (matches) {
                    const OrderedJson& choice = choices[0];
                    matches = (choice.size() == 2 || (choice.size() == 3 && textMember(choice, "prompt") == kAbilityPrompt)) && choice.contains("output") &&
                              choice["output"].is_object() && choice["output"].size() == 2 && textMember(choice["output"], "kind") == "enum" &&
                              choice["output"].contains("constraints") && choice["output"]["constraints"].is_object() &&
                              choice["output"]["constraints"].size() == 1 && choice["output"]["constraints"].contains("options");
                    if (matches) out["spellcastingAbilityOptions"] = choice["output"]["constraints"]["options"];
                }
                if (!matches) {
                    return fail(ErrorCode::InvalidOperation,
                                "cannot downgrade: the player-chosen spellcasting ability is not a plain list of allowed abilities", "casting[0].ability");
                }
                abilityChoiceUsed = true;
            } else {
                return fail(ErrorCode::InvalidOperation, "cannot downgrade: the spellcasting ability is chosen by a choice v1 cannot express",
                            "casting[0].ability");
            }
        }
    }
    if (v2.contains("choices") && !abilityChoiceUsed) {
        return fail(ErrorCode::InvalidOperation, "cannot downgrade: v1 has nowhere to keep player choices", "choices");
    }
    return out;
}

// ---- race -----------------------------------------------------------------------------------------------------------

Result<OrderedJson> raceToV2(const OrderedJson& v1) {
    if (auto clear = refuseIfCollides(v1, {"choices", "creatureType", "ageMechanics", "parentRace"}); !clear) return tl::unexpected<Error>(clear.error());
    OrderedJson out = OrderedJson::object();
    for (const auto& [key, member] : v1.items()) {
        if (key == "size") {
            auto size = oneOf(v1, "size", kSizes);
            if (!size) return tl::unexpected<Error>(size.error());
            out[key] = fixedValue(*size);
        } else if (key == "languages") {
            bool ok = member.is_array();
            if (ok)
                for (const auto& l : member) ok = ok && l.is_string();
            if (!ok) return fail(ErrorCode::InvalidSchema, "languages must be a list of text", "languages");
            out[key] = fixedValue(member);
        } else {
            out[key] = member;
        }
    }
    return out;
}

Result<OrderedJson> raceToV1(const OrderedJson& v2) {
    if (auto clear = refuseIfPresent(v2, {"choices", "creatureType", "ageMechanics", "parentRace"}, "is not something v1 can hold"); !clear) {
        return tl::unexpected<Error>(clear.error());
    }
    OrderedJson out = OrderedJson::object();
    for (const auto& [key, member] : v2.items()) {
        if (key == "size" || key == "languages") {
            auto plain = plainValue(v2, key.c_str());
            if (!plain) return plain;
            out[key] = *plain;
        } else {
            out[key] = member;
        }
    }
    return out;
}

Result<void> requireRecordType(const std::string& recordType, const OrderedJson& record) {
    if (recordType != "race" && recordType != "class") {
        return fail(ErrorCode::UnsupportedCapability, "only race and class have a v2 shape, not " + quoted(recordType));
    }
    if (!record.is_object()) return fail(ErrorCode::InvalidSchema, "a " + recordType + " record must be an object");
    return {};
}

} // namespace

Result<OrderedJson> migrateToV2(const std::string& recordType, const OrderedJson& v1) {
    if (auto ok = requireRecordType(recordType, v1); !ok) return tl::unexpected<Error>(ok.error());
    return recordType == "class" ? classToV2(v1) : raceToV2(v1);
}

Result<OrderedJson> downgradeToV1(const std::string& recordType, const OrderedJson& v2) {
    if (auto ok = requireRecordType(recordType, v2); !ok) return tl::unexpected<Error>(ok.error());
    return recordType == "class" ? classToV1(v2) : raceToV1(v2);
}

} // namespace grimoire
