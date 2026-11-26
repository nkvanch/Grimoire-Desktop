#include "core/app/AppRulesets.h"

#include "core/ruleset/KnownRulesets.h"
#include "core/ruleset/dnd5e/Dnd5eRulesets.h"

namespace grimoire {

RulesetCatalog buildAppRulesetCatalog(const std::vector<OrderedJson>& userDeclarations) {
    RulesetCatalog catalog;
    auto addAll = [&](const std::vector<OrderedJson>& documents, bool declaredAsData) {
        for (const auto& document : documents) {
            auto parsed = RulesetDeclaration::fromJson(document);
            if (!parsed) continue;   // a refused one is simply not there
            // this build has the mechanics of no game but D&D 5e, so a ruleset that arrives as data can be tagged and named but not played yet (RST-01)
            if (declaredAsData) parsed->playable = false;
            (void)catalog.add(std::move(*parsed));
        }
    };
    addAll(dnd5eRulesetDocuments(), false);
    addAll(taggableRulesetDocuments(), false);
    addAll(userDeclarations, true);
    return catalog;
}

}   // namespace grimoire
