#include "core/ruleset/dnd5e/rules/StateRules.h"

#include "core/state/KernelInvariants.h"

namespace grimoire {

namespace {

bool isNumber(const OrderedJson& o, const char* key) { return o.is_object() && o.contains(key) && o[key].is_number(); }

double numberAt(const OrderedJson& o, const char* key) { return o[key].get<double>(); }

const OrderedJson& member(const OrderedJson& o, const char* key) {
    static const OrderedJson none = OrderedJson::object();
    if (!o.is_object()) return none;
    const auto it = o.find(key);
    return it == o.end() ? none : *it;
}

// a pool with `current` (or `used`) that must stay between zero and a limit
bool outside(const OrderedJson& pool, const char* valueKey, const char* limitKey) {
    if (!isNumber(pool, valueKey) || !isNumber(pool, limitKey)) return false;
    const double value = numberAt(pool, valueKey);
    return value < 0 || value > numberAt(pool, limitKey);
}

std::vector<std::string> dnd5eProblems(const CharacterDocument& document) {
    std::vector<std::string> problems;
    const OrderedJson& entity = document.entity();
    if (!entity.is_object()) return problems;
    const OrderedJson& resources = member(entity, "resources");

    const OrderedJson& hp = member(resources, "hp");
    if (outside(hp, "current", "maximum")) problems.push_back("Hit points must stay between zero and the maximum.");
    if (isNumber(hp, "temp") && numberAt(hp, "temp") < 0) problems.push_back("Temporary hit points cannot be negative.");

    const OrderedJson& hitDice = member(resources, "hitDice");
    if (outside(hitDice, "remaining", "total")) problems.push_back("Hit dice remaining must stay between zero and the total.");
    const OrderedJson& pools = member(hitDice, "pools");
    if (pools.is_array()) {
        for (const auto& pool : pools) {
            if (outside(pool, "remaining", "total")) {
                problems.push_back("Hit dice remaining must stay between zero and the total.");
                break;
            }
        }
    }

    const OrderedJson& slots = member(member(entity, "spellcasting"), "slots");
    if (slots.is_object()) {
        for (const auto& [tier, slot] : slots.items()) {
            if (outside(slot, "used", "total")) problems.push_back("Spell slots used must stay between zero and the total (level " + tier + ").");
        }
    }

    const OrderedJson& custom = member(resources, "custom");
    if (custom.is_array()) {
        for (const auto& resource : custom) {
            if (outside(resource, "current", "maximum")) {
                const std::string name =
                    resource.is_object() && resource.contains("name") && resource["name"].is_string() ? resource["name"].get<std::string>() : std::string("?");
                problems.push_back("Resource \"" + name + "\" must stay between zero and its maximum.");
            }
        }
    }

    const OrderedJson& saves = member(resources, "deathSaves");
    for (const char* key : {"successes", "failures"}) {
        if (isNumber(saves, key) && (numberAt(saves, key) < 0 || numberAt(saves, key) > 3)) {
            problems.push_back("Death saves must count from zero to three.");
            break;
        }
    }

    const OrderedJson& stats = member(entity, "stats");
    if (stats.is_object()) {
        for (const auto& [ability, value] : stats.items()) {
            // the upper limit is the table's (the profile's maximum ability score, enforced where scores are raised), not a fixed 30
            if (value.is_number() && value.get<double>() < 1) problems.push_back("Ability score (" + ability + ") must be at least 1.");
        }
    }

    const OrderedJson& identity = member(entity, "identity");
    if (isNumber(identity, "level")) {
        const double level = numberAt(identity, "level");
        double classLevels = 0;
        bool anyClass = false;
        const OrderedJson& classes = member(identity, "classes");
        if (classes.is_array()) {
            for (const auto& c : classes) {
                if (isNumber(c, "level")) {
                    classLevels += numberAt(c, "level");
                    anyClass = true;
                }
            }
        }
        if (level < 0 || level > 20 || (anyClass && classLevels != level)) problems.push_back("Level must be between 0 and 20 and agree with the classes.");
    }

    const OrderedJson& inventory = member(entity, "inventory");
    const OrderedJson& currency = member(inventory, "currency");
    if (currency.is_object()) {
        for (const auto& [coin, value] : currency.items()) {
            if (value.is_number() && value.get<double>() < 0) {
                problems.push_back("Coins cannot be negative.");
                break;
            }
        }
    }
    const OrderedJson& carried = member(inventory, "carried");
    if (carried.is_array()) {
        for (const auto& item : carried) {
            if (isNumber(item, "quantity") && numberAt(item, "quantity") < 0) {
                problems.push_back("Item quantities cannot be negative.");
                break;
            }
        }
    }
    return problems;
}

} // namespace

void addDnd5eStateRules(state::StateService& service) { service.addStateValidator(dnd5eProblems); }

void installStateValidation(state::StateService& service) {
    state::addKernelInvariants(service);
    addDnd5eStateRules(service);
}

} // namespace grimoire
