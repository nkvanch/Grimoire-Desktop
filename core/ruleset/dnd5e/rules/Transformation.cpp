#include "core/ruleset/dnd5e/rules/Transformation.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>

namespace grimoire {

namespace {

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

// a number, or the number inside {value} / {average}
double numberIn(const OrderedJson& o, const char* key, const char* inner) {
    if (!o.is_object()) return 0;
    const auto it = o.find(key);
    if (it == o.end()) return 0;
    if (it->is_number()) return it->get<double>();
    if (it->is_object() && it->contains(inner) && (*it)[inner].is_number()) return (*it)[inner].get<double>();
    return 0;
}

const OrderedJson* templateOf(const OrderedJson& entity, const std::string& featureId) {
    const auto features = entity.find("features");
    if (features == entity.end() || !features->is_array()) return nullptr;
    for (const auto& f : *features) {
        if (!f.is_object() || textMember(f, "id") != featureId || !flagMember(f, "isActive", true)) continue;
        const auto t = f.find("transformation");
        if (t != f.end() && t->is_object()) return &*t;
    }
    return nullptr;
}

std::optional<double> numberFrom(const OrderedJson& value, const FormulaInputs& inputs) {
    if (value.is_number()) return value.get<double>();
    if (!value.is_string()) return std::nullopt;
    const auto v = evaluateFormula(value.get<std::string>(), inputs);
    if (!v || !v->isPlainNumber()) return std::nullopt;
    return v->flat;
}

// the final scores, as the sheet's list uses them
FormulaInputs inputsOf(const CharacterDocument& character, const ItemCatalog* items) {
    return formulaInputsFrom(character.entity(), recomputeDerived(character, items).abilityScores);
}

} // namespace

OrderedJson beastFormFromMonster(const OrderedJson& monster) {
    OrderedJson form = OrderedJson::object();
    form["id"] = textMember(monster, "id");
    form["name"] = textMember(monster, "name");
    form["challengeRating"] = monster.contains("challengeRating") ? numberIn(monster, "challengeRating", "value") : numberIn(monster, "cr", "value");
    form["size"] = textMember(monster, "size");
    form["creatureType"] = textMember(monster, "type").empty() ? textMember(monster, "creatureType") : textMember(monster, "type");
    form["stats"] = monster.contains("stats") && monster["stats"].is_object() ? monster["stats"] : OrderedJson::object();
    form["ac"] = numberIn(monster, "ac", "value");
    form["hp"] = std::max(1.0, numberIn(monster, "hp", "average"));
    form["speed"] = numberIn(monster, "speed", "walk");
    for (const auto& [key, out] : std::vector<std::pair<const char*, const char*>>{{"climb", "climbSpeed"}, {"swim", "swimSpeed"}, {"fly", "flySpeed"}}) {
        if (const OrderedJson& speed = objectOrEmpty(monster, "speed"); speed.contains(key) && speed[key].is_number()) form[out] = speed[key];
        // a 2024 record gives one speed, the walking one, and the others as what a feature grants
        for (const auto& f : arrayOrEmpty(monster, "features"))
            for (const auto& e : arrayOrEmpty(f, "effects"))
                if (textMember(e, "type") == "grant_movement" && textMember(e, "movementType") == key) form[out] = intMember(e, "movementRange");
        if (monster.contains(out) && monster[out].is_number()) form[out] = monster[out];
    }
    OrderedJson attacks = OrderedJson::array();
    if (monster.contains("attacks") && monster["attacks"].is_array()) {
        attacks = monster["attacks"];
    } else if (monster.contains("features") && monster["features"].is_array()) {
        for (const auto& f : monster["features"]) {
            if (!f.contains("abilityEffects") || !f["abilityEffects"].is_array()) continue;
            for (const auto& e : f["abilityEffects"]) {
                if (textMember(e, "type") != "damage") continue;
                attacks.push_back(
                    OrderedJson{{"name", textMember(f, "name")},
                                {"effect", OrderedJson{{"type", "damage"}, {"dice", textMember(e, "dice")}, {"damageType", textMember(e, "damageType")}}}});
                break;
            }
        }
    }
    form["attacks"] = attacks;
    form["traits"] = OrderedJson::array();
    return form;
}

OrderedJson transformationsOf(const OrderedJson& entity) {
    OrderedJson out = OrderedJson::array();
    const auto features = entity.find("features");
    if (features == entity.end() || !features->is_array()) return out;
    for (const auto& f : *features) {
        if (!f.is_object() || !flagMember(f, "isActive", true)) continue;
        const auto t = f.find("transformation");
        if (t == f.end() || !t->is_object()) continue;
        out.push_back(OrderedJson{{"featureId", textMember(f, "id")},
                                  {"name", textMember(*t, "name").empty() ? textMember(f, "name") : textMember(*t, "name")},
                                  {"bonusAction", flagMember(*t, "bonusAction", false)}});
    }
    return out;
}

std::vector<OrderedJson> eligibleForms(const OrderedJson& entity, const std::string& featureId, const ItemCatalog* catalog, const FormulaInputs& inputs) {
    std::vector<OrderedJson> out;
    const OrderedJson* tmpl = templateOf(entity, featureId);
    if (!tmpl || !catalog) return out;
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();
    const OrderedJson forms = tmpl->contains("forms") && (*tmpl)["forms"].is_object() ? (*tmpl)["forms"] : OrderedJson::object();
    std::vector<std::string> wanted;
    if (forms.contains("ids") && forms["ids"].is_array()) {
        for (const auto& id : forms["ids"])
            if (id.is_string()) wanted.push_back(lower(id.get<std::string>()));
    }
    const OrderedJson filter = forms.contains("filter") && forms["filter"].is_object() ? forms["filter"] : OrderedJson::object();
    const std::string type = lower(textMember(filter, "creatureType"));
    std::optional<double> maxCr;
    if (filter.contains("maxCr")) maxCr = numberFrom(filter["maxCr"], inputs);
    if (wanted.empty() && filter.empty()) return out;
    for (const OrderedJson* monster : catalog->monstersFor(ruleset)) {
        const OrderedJson form = beastFormFromMonster(*monster);
        if (!wanted.empty()) {
            const bool listed = std::find(wanted.begin(), wanted.end(), lower(textMember(form, "id"))) != wanted.end() ||
                                std::find(wanted.begin(), wanted.end(), lower(textMember(form, "name"))) != wanted.end();
            if (!listed) continue;
        } else {
            if (!type.empty() && lower(textMember(form, "creatureType")).rfind(type, 0) != 0) continue;
            if (filter.contains("maxCr") && (!maxCr || form["challengeRating"].get<double>() > *maxCr)) continue;
        }
        out.push_back(form);
    }
    std::stable_sort(out.begin(), out.end(), [](const OrderedJson& a, const OrderedJson& b) {
        if (a["challengeRating"].get<double>() != b["challengeRating"].get<double>())
            return a["challengeRating"].get<double>() < b["challengeRating"].get<double>();
        return lower(textMember(a, "name")) < lower(textMember(b, "name"));
    });
    return out;
}

TransformResult startTransformation(CharacterDocument& character, const std::string& featureId, const std::string& formId, const ItemCatalog* catalog) {
    TransformResult result;
    OrderedJson& entity = character.entity();
    const auto ws = entity.find("wildShapeState");
    if (ws != entity.end() && ws->is_object() && flagMember(*ws, "active", false)) {
        result.reason = "Already in another form: end it first.";
        return result;
    }
    const OrderedJson* tmpl = templateOf(entity, featureId);
    if (!tmpl) {
        result.reason = "There is no such way to change shape.";
        return result;
    }
    const FormulaInputs inputs = inputsOf(character, catalog);
    OrderedJson form;
    for (const auto& f : eligibleForms(entity, featureId, catalog, inputs)) {
        if (textMember(f, "id") == formId) form = f;
    }
    if (!form.is_object()) {
        result.reason = "That form is not one this allows.";
        return result;
    }

    // the cost, paid once
    OrderedJson* pool = nullptr;
    int amount = 0;
    if (tmpl->contains("cost") && (*tmpl)["cost"].is_object()) {
        const std::string resourceId = textMember((*tmpl)["cost"], "resourceId");
        amount = std::max(1, static_cast<int>(numberIn(*tmpl, "cost", "amount")));
        if (!resourceId.empty()) {
            if (entity.contains("resources") && entity["resources"].contains("custom") && entity["resources"]["custom"].is_array()) {
                for (auto& r : entity["resources"]["custom"]) {
                    if (textMember(r, "id") == resourceId) pool = &r;
                }
            }
            if (!pool) {
                result.reason = "The pool it spends from is not on this character.";
                return result;
            }
            if (intMember(*pool, "current") < amount) {
                result.reason = "Not enough left in " + textMember(*pool, "name") + ".";
                return result;
            }
        }
    }
    if (pool) (*pool)["current"] = intMember(*pool, "current") - amount;

    double hours = 1;
    if (tmpl->contains("durationHours")) hours = numberFrom((*tmpl)["durationHours"], inputs).value_or(1);
    const int hp = static_cast<int>(form["hp"].get<double>());
    entity["wildShapeState"] = OrderedJson{{"active", true},
                                           {"formId", formId},
                                           {"beastHp", hp},
                                           {"beastHpMax", hp},
                                           {"expiresAt", OrderedJson{{"unit", "hours"}, {"remaining", std::max(1, static_cast<int>(std::floor(hours)))}}},
                                           {"source", OrderedJson{{"featureId", featureId}}},
                                           {"form", form}};
    reconcileEntity(character, catalog);
    result.ok = true;
    return result;
}

const OrderedJson* activeFormOf(const OrderedJson& entity, const ItemCatalog* catalog) {
    const auto ws = entity.find("wildShapeState");
    if (ws == entity.end() || !ws->is_object() || !flagMember(*ws, "active", false)) return nullptr;
    const auto form = ws->find("form");
    if (form != ws->end() && form->is_object()) return &*form;
    return catalog ? catalog->findBeastForm(textMember(*ws, "formId")) : nullptr;
}

void syncTransformation(OrderedJson& entity) {
    const auto ws = entity.find("wildShapeState");
    if (ws == entity.end() || !ws->is_object() || !flagMember(*ws, "active", false)) return;
    const std::string featureId = ws->contains("source") && (*ws)["source"].is_object() ? textMember((*ws)["source"], "featureId") : std::string();
    if (featureId.empty()) return;   // the Druid's own Wild Shape
    if (!templateOf(entity, featureId)) entity["wildShapeState"] = nullptr;
}

} // namespace grimoire
