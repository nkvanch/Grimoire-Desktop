// CharacterViewModel, the open character's rules resolved: every rule profile (the two built in and the saved ones) and the rules in effect.
// Choosing and editing them is CharacterRules' (ui/CharacterRules.cpp).
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"
#include "core/io/JsonParse.h"

using namespace grimoire;

EffectiveRules CharacterViewModel::effectiveRules() const {
    if (!document_) return EffectiveRules{};
    return resolveEffectiveRules(document_->entity(), allRuleProfiles(), rules_->hpMode().toStdString());
}

std::vector<RuleProfile> CharacterViewModel::allRuleProfiles() const {
    std::vector<RuleProfile> out = builtinRuleProfiles();
    if (!store_) return out;
    for (const std::string& text : store_->ruleProfileRecords()) {
        try {
            const OrderedJson j = grimoire::parseJson(text);
            RuleProfile p;
            p.id = textMember(j, "id");
            if (p.id.empty()) continue;
            p.name = textMember(j, "name");
            p.baseRulesetId = textMember(j, "baseRulesetId");
            p.sourceKind = textMember(j, "sourceKind", "local");
            p.rules = j.contains("rules") && j["rules"].is_object() ? j["rules"] : OrderedJson::object();
            p.createdAt = longMember(j, "createdAt");
            p.updatedAt = longMember(j, "updatedAt");
            if (j.contains("changes") && j["changes"].is_array()) p.changes = j["changes"];
            out.push_back(p);
        } catch (const std::exception&) {
            // a record this build cannot parse is skipped, not fatal -- same tolerance HomebrewStore's own records get
        }
    }
    return out;
}
