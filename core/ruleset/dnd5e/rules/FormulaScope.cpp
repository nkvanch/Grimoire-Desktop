#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <array>
#include <cmath>

namespace grimoire {

namespace {

constexpr std::array<const char*, 6> kAbilities = {"str", "dex", "con", "int", "wis", "cha"};

int scoreOf(const FormulaInputs& in, const std::string& ability) {
    const auto it = in.abilityScores.find(ability);
    return it == in.abilityScores.end() ? 10 : it->second;
}

} // namespace

VariableLookup formulaScope(const FormulaInputs& in) {
    return [in](const std::string& name) -> std::optional<double> {
        if (name == "level") return in.level;
        if (name == "proficiency_bonus") return proficiencyBonusForLevel(in.level);
        for (const char* a : kAbilities) {
            if (name == a) return scoreOf(in, a);
            if (name == std::string(a) + "_modifier") return abilityModifier(scoreOf(in, a));
        }
        const std::string classPrefix = "class.";
        const std::string levelSuffix = ".level";
        if (name.size() > classPrefix.size() + levelSuffix.size() && name.rfind(classPrefix, 0) == 0 &&
            name.compare(name.size() - levelSuffix.size(), levelSuffix.size(), levelSuffix) == 0) {
            const auto it = in.classLevels.find(name.substr(classPrefix.size(), name.size() - classPrefix.size() - levelSuffix.size()));
            if (it != in.classLevels.end()) return it->second;
            return std::nullopt;
        }
        if (name.rfind("points.", 0) == 0) {
            const auto it = in.points.find(name.substr(7));
            if (it != in.points.end()) return it->second;
            return std::nullopt;
        }
        return std::nullopt;
    };
}

std::set<std::string> formulaVariableNames(const FormulaInputs& in) {
    std::set<std::string> names = {"level", "proficiency_bonus"};
    for (const char* a : kAbilities) {
        names.insert(a);
        names.insert(std::string(a) + "_modifier");
    }
    for (const auto& [id, level] : in.classLevels) {
        (void)level;
        names.insert("class." + id + ".level");
    }
    for (const auto& [key, steps] : in.points) {
        (void)steps;
        names.insert("points." + key);
    }
    return names;
}

FormulaInputs formulaInputsFrom(const OrderedJson& entity, const OrderedJson& effectiveScores) {
    FormulaInputs in;
    const auto identityIt = entity.find("identity");
    const OrderedJson identity = identityIt != entity.end() && identityIt->is_object() ? *identityIt : OrderedJson::object();
    auto intOf = [](const OrderedJson& o, const char* key, int fallback) {
        const auto it = o.find(key);
        return it != o.end() && it->is_number() ? static_cast<int>(it->get<double>()) : fallback;
    };
    in.level = intOf(identity, "level", 1);
    const auto classes = identity.find("classes");
    if (classes != identity.end() && classes->is_array() && !classes->empty()) {
        for (const auto& c : *classes) {
            if (!c.is_object()) continue;
            const auto id = c.find("classId");
            if (id != c.end() && id->is_string()) in.classLevels[id->get<std::string>()] += intOf(c, "level", 0);
        }
    } else {
        const auto id = identity.find("classId");
        if (id != identity.end() && id->is_string() && !id->get<std::string>().empty()) in.classLevels[id->get<std::string>()] = in.level;
    }
    // the steps bought in point-budget choices: points.<choice id>.<entry id>
    const auto choices = entity.find("choices");
    if (choices != entity.end() && choices->is_array()) {
        for (const auto& record : *choices) {
            if (!record.is_object() || !flagMember(record, "resolved", false) || !record.contains("definition") || !record["definition"].is_object()) continue;
            const OrderedJson& definition = record["definition"];
            if (textMember(definition, "kind") != "allocate" || !record.contains("selections") || !record["selections"].is_array()) continue;
            const std::string choiceId = textMember(definition, "id");
            for (const auto& s : record["selections"]) {
                if (!s.is_string()) continue;
                const std::string text = s.get<std::string>();
                const size_t colon = text.rfind(':');
                if (colon == std::string::npos || colon + 1 >= text.size()) continue;
                try {
                    in.points[choiceId + "." + text.substr(0, colon)] = std::stoi(text.substr(colon + 1));
                } catch (const std::exception&) {}
            }
        }
    }
    if (effectiveScores.is_object()) {
        for (const char* a : kAbilities) {
            const auto it = effectiveScores.find(a);
            if (it != effectiveScores.end() && it->is_number()) in.abilityScores[a] = static_cast<int>(it->get<double>());
        }
    }
    return in;
}

std::string checkFormulaText(const std::string& text, bool allowDice, bool allowPoints) {
    const auto start = text.find_first_not_of(" \t\r\n");
    if (start == std::string::npos) return {};
    auto parsed = Expression::parse(text);
    if (!parsed) return parsed.error().message;
    for (const auto& name : parsed->variables()) {
        bool known = name == "level" || name == "proficiency_bonus" || (allowPoints && name == "points");
        for (const char* a : kAbilities) known = known || name == a || name == std::string(a) + "_modifier";
        const bool classLevel = name.rfind("class.", 0) == 0 && name.size() > 12 && name.compare(name.size() - 6, 6, ".level") == 0;
        const bool points = name.rfind("points.", 0) == 0 && name.size() > 7;
        if (!known && !classLevel && !points) return "unknown variable '" + name + "'";
    }
    const auto issues = parsed->check(nullptr, allowDice);
    for (const auto& issue : issues) {
        if (issue.severity == Severity::Error) return issue.message;
    }
    return {};
}

std::optional<std::string> computedDiceText(const std::string& text, const FormulaInputs& inputs) {
    auto parsed = Expression::parse(text);
    if (!parsed) return std::nullopt;
    const bool formula = !parsed->variables().empty() || text.find('(') != std::string::npos;
    if (!formula) return std::nullopt;
    auto value = parsed->evaluate(formulaScope(inputs));
    if (!value) return std::nullopt;
    value->flat = std::floor(value->flat);   // a half is not a number to roll: level / 2 at level 3 is 1
    return value->text();
}

Result<FormulaValue> evaluateFormula(const std::string& text, const FormulaInputs& inputs) {
    auto parsed = Expression::parse(text);
    if (!parsed) return tl::unexpected<Error>(parsed.error());
    return parsed->evaluate(formulaScope(inputs));
}

} // namespace grimoire
