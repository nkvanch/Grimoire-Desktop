#include "core/state/KernelInvariants.h"

namespace grimoire::state {

namespace {

std::string stringAt(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return std::string();
    const auto it = o.find(key);
    return (it != o.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

} // namespace

void addKernelInvariants(StateService& service) {
    service.addStateValidator([](const CharacterDocument& document) {
        std::vector<std::string> problems;
        const OrderedJson& entity = document.entity();
        if (!entity.is_object()) {
            problems.push_back("The document has no entity.");
        } else if (stringAt(entity, "id").empty()) {
            problems.push_back("The document has no usable id.");
        }
        return problems;
    });
    service.addTransitionValidator([](const CharacterDocument& before, const CharacterDocument& after) {
        std::vector<std::string> problems;
        if (stringAt(before.entity(), "id") != stringAt(after.entity(), "id") || stringAt(before.entity(), "kind") != stringAt(after.entity(), "kind")) {
            problems.push_back("A step cannot change the identity of the document (its id or kind).");
        }
        return problems;
    });
}

} // namespace grimoire::state
