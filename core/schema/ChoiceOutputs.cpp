#include "core/schema/ChoiceOutputs.h"

namespace grimoire {

ChoiceLookup choiceLookupFor(const OrderedJson& record) {
    return [owned = record](const std::string& choiceId) -> std::optional<ValueContract> {
        if (!owned.is_object() || !owned.contains("choices") || !owned["choices"].is_array()) return std::nullopt;
        for (const auto& choice : owned["choices"]) {
            if (!choice.is_object() || textMember(choice, "id") != choiceId) continue;
            if (!choice.contains("output") || !choice["output"].is_object()) return std::nullopt;
            const OrderedJson& output = choice["output"];
            if (!output.contains("kind") || !output["kind"].is_string()) return std::nullopt;
            ValueContract contract;
            contract.kind = output["kind"].get<std::string>();
            if (output.contains("constraints") && output["constraints"].is_object()) contract.constraints = output["constraints"];
            return contract;
        }
        return std::nullopt;
    };
}

} // namespace grimoire
