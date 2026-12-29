#include "core/ruleset/dnd5e/rules/WildShape.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace grimoire {

namespace {

// the druid's level: the class entry, or the character's whole level when the class is not tracked on its own
int druidLevelOf(const OrderedJson& entity, bool include2024) {
    const OrderedJson& identity = entity.contains("identity") ? entity["identity"] : OrderedJson::object();
    if (identity.contains("classes") && identity["classes"].is_array()) {
        for (const auto& c : identity["classes"]) {
            const std::string id = textMember(c, "classId");
            if (dnd5e::isWildShapeClass(id) && (include2024 || dnd5e::baseRecordId(id) == id)) return static_cast<int>(numberMember(c, "level"));
        }
    }
    return -1;
}

std::string crText(double cr) {
    if (cr == 0.125) return "1/8";
    if (cr == 0.25) return "1/4";
    if (cr == 0.5) return "1/2";
    std::ostringstream out;
    out << cr;
    return out.str();
}

} // namespace

std::optional<WildShapeLimits> wildShapeLimits(const OrderedJson& entity, const ItemCatalog* catalog) {
    // getClassLevels: the class list, or the single class the identity names
    int level = druidLevelOf(entity, false);
    if (level < 0) {
        const OrderedJson& identity = entity["identity"];
        const bool listed = identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty();
        if (!listed && dnd5e::isWildShapeClass(textMember(identity, "classId")) &&
            dnd5e::baseRecordId(textMember(identity, "classId")) == textMember(identity, "classId"))
            level = static_cast<int>(numberMember(identity, "level"));
    }
    if (level < 2) return std::nullopt;

    double floorCr = 0, divisor = 0;
    bool bonusAction = false;
    for (const ActiveEffectView& view : activeEffectsOfEntity(entity, catalog)) {
        const std::string target = textMember(view.effect, "target");
        const auto value = view.effect.find("value");
        const bool numeric = value != view.effect.end() && value->is_number();
        if (target == "wild_shape_cr_floor" && numeric) floorCr = std::max(floorCr, value->get<double>());
        else if (target == "wild_shape_cr_divisor" && numeric) divisor = std::max(divisor, value->get<double>());
        else if (target == "wild_shape_bonus_action") bonusAction = true;
    }
    WildShapeLimits out;
    out.druidLevel = level;
    const double base = level >= 8 ? 1 : level >= 4 ? 0.5 : 0.25;
    out.maxCr = std::max({base, floorCr, divisor > 0 ? std::floor(level / divisor) : 0.0});
    out.swim = level >= 4;
    out.fly = level >= 8;
    out.bonusAction = bonusAction;
    return out;
}

namespace {
// why a 2014 beast form is past these limits; empty when it is within them
std::string pastLimitsReason(const OrderedJson& form, const WildShapeLimits& limits) {
    std::string why;
    const double cr = numberMember(form, "challengeRating");
    if (cr > limits.maxCr) why += "CR " + crText(cr) + " is over your limit of CR " + crText(limits.maxCr) + ".";
    if (!limits.swim && numberMember(form, "swimSpeed") != 0) why += std::string(why.empty() ? "" : " ") + "A swimming speed needs Druid level 4.";
    if (!limits.fly && numberMember(form, "flySpeed") != 0) why += std::string(why.empty() ? "" : " ") + "A flying speed needs Druid level 8.";
    return why;
}

// the 2014 beast forms, each with why it is past the limits (empty when it is not), in the picker's order: by Challenge Rating, then name
std::vector<std::pair<const OrderedJson*, std::string>> classifiedForms(const OrderedJson& entity, const ItemCatalog* catalog) {
    std::vector<std::pair<const OrderedJson*, std::string>> out;
    const auto limits = wildShapeLimits(entity, catalog);
    if (!limits || !catalog) return out;
    for (const OrderedJson* form : catalog->beastForms()) {
        const std::string id = textMember(*form, "id");
        const std::string type = textMember(*form, "creatureType");
        const bool is2014 = type != "elemental" && dnd5e::baseRecordId(id) == id;   // a form with an edition's suffix is that edition's
        if (is2014) out.emplace_back(form, pastLimitsReason(*form, *limits));
    }
    std::stable_sort(out.begin(), out.end(), [](const auto& left, const auto& right) {
        const OrderedJson* a = left.first;
        const OrderedJson* b = right.first;
        const double ca = numberMember(*a, "challengeRating"), cb = numberMember(*b, "challengeRating");
        if (ca != cb) return ca < cb;
        std::string na = textMember(*a, "name"), nb = textMember(*b, "name");
        std::transform(na.begin(), na.end(), na.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::transform(nb.begin(), nb.end(), nb.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return na < nb;
    });
    return out;
}
}   // namespace

std::vector<const OrderedJson*> eligibleWildShapeForms(const OrderedJson& entity, const ItemCatalog* catalog) {
    std::vector<const OrderedJson*> out;
    for (const auto& [form, why] : classifiedForms(entity, catalog))
        if (why.empty()) out.push_back(form);
    return out;
}

std::vector<std::pair<const OrderedJson*, std::string>> wildShapeFormsPastLimits(const OrderedJson& entity, const ItemCatalog* catalog) {
    std::vector<std::pair<const OrderedJson*, std::string>> out;
    for (const auto& entry : classifiedForms(entity, catalog))
        if (!entry.second.empty()) out.push_back(entry);
    return out;
}

OrderedJson wildShapeOptions(const std::vector<const OrderedJson*>& forms) {
    OrderedJson out = OrderedJson::array();
    for (const OrderedJson* f : forms) {
        std::string speeds = std::to_string(static_cast<int>(numberMember(*f, "speed"))) + " ft.";
        if (numberMember(*f, "climbSpeed") != 0) speeds += ", climb " + std::to_string(static_cast<int>(numberMember(*f, "climbSpeed")));
        if (numberMember(*f, "swimSpeed") != 0) speeds += ", swim " + std::to_string(static_cast<int>(numberMember(*f, "swimSpeed")));
        if (numberMember(*f, "flySpeed") != 0) speeds += ", fly " + std::to_string(static_cast<int>(numberMember(*f, "flySpeed")));
        std::string attacks;
        if (f->contains("attacks") && (*f)["attacks"].is_array()) {
            for (const auto& a : (*f)["attacks"]) {
                if (!attacks.empty()) attacks += ", ";
                const OrderedJson& effect = a.contains("effect") ? a["effect"] : OrderedJson::object();
                attacks += textMember(a, "name");
                if (textMember(effect, "type") == "damage") attacks += " " + textMember(effect, "dice");
            }
        }
        OrderedJson row = OrderedJson::object();
        row["id"] = "form:" + textMember(*f, "id");
        row["label"] = textMember(*f, "name") + " (CR " + crText(numberMember(*f, "challengeRating")) + ", " + textMember(*f, "size") + ")";
        row["description"] = "AC " + std::to_string(static_cast<int>(numberMember(*f, "ac"))) + " \xC2\xB7 HP " +
                             std::to_string(static_cast<int>(numberMember(*f, "hp"))) + " \xC2\xB7 " + speeds + (attacks.empty() ? "" : " \xC2\xB7 " + attacks);
        row["transformFormId"] = textMember(*f, "id");
        out.push_back(row);
    }
    return out;
}

OrderedJson wildShapeOptions(const std::vector<std::pair<const OrderedJson*, std::string>>& pastLimits) {
    std::vector<const OrderedJson*> forms;
    for (const auto& entry : pastLimits) forms.push_back(entry.first);
    OrderedJson out = wildShapeOptions(forms);
    for (size_t i = 0; i < out.size(); ++i) out[i]["overruleReason"] = pastLimits[i].second;
    return out;
}

bool startWildShape(CharacterDocument& character, const std::string& formId, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    const auto ws = entity.find("wildShapeState");
    if (ws != entity.end() && ws->is_object() && flagMember(*ws, "active", false)) return false;
    const OrderedJson* form = catalog ? catalog->findBeastForm(formId) : nullptr;
    if (!form) return false;

    // half the druid level in hours, at least 1
    int level = druidLevelOf(entity, true);
    if (level < 0) level = static_cast<int>(numberMember(entity["identity"], "level"));
    const int hours = std::max(1, level / 2);
    const bool ownHitPoints = dnd5e::editionRule(textMember(entity, "rulesetId"), "wildShapeKeepsOwnHitPoints");
    const int hp = ownHitPoints ? 0 : static_cast<int>(numberMember(*form, "hp"));   // 0: the form has none (docs/CONTRACTS.md)
    if (ownHitPoints) {
        OrderedJson& pool = entity["resources"]["hp"];
        pool["temp"] = std::max(intMember(pool, "temp"), level);
    }
    entity["wildShapeState"] = OrderedJson{
        {"active", true}, {"formId", formId}, {"beastHp", hp}, {"beastHpMax", hp}, {"expiresAt", OrderedJson{{"unit", "hours"}, {"remaining", hours}}}};
    reconcileEntity(character, catalog);
    return true;
}

bool formHasHitPoints(const OrderedJson& entity) {
    const auto ws = entity.find("wildShapeState");
    return ws != entity.end() && ws->is_object() && flagMember(*ws, "active", false) && intMember(*ws, "beastHpMax", intMember(*ws, "beastHp")) > 0;
}

bool endWildShape(CharacterDocument& character, const ItemCatalog* catalog) {
    OrderedJson& entity = character.entity();
    const auto ws = entity.find("wildShapeState");
    if (ws == entity.end() || !ws->is_object() || !flagMember(*ws, "active", false)) return false;
    entity["wildShapeState"] = nullptr;
    reconcileEntity(character, catalog);
    return true;
}

} // namespace grimoire
