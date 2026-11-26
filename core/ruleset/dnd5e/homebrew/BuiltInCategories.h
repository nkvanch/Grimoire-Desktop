#pragma once

#include "core/homebrew/PackageImport.h"

namespace grimoire {

// The twelve D&D 5e content categories a package carries under `homebrew` (race, subrace, class, subclass, spell, background,
// feature, item, feat, monster, condition, spellList): how each is checked (the same checks the builders use), what it refers to
// and how those references are rewritten. This is the ruleset's knowledge of its own content; the package engine (PackageImport.h)
// only asks for it through PackageCategories.
const PackageCategories& builtInCategories();

// The engine with the D&D categories, for callers that work with the application's own content. Each is the function of the same
// name in PackageImport.h with builtInCategories() passed.
PackagePreview previewPackage(const std::string& text, const std::set<std::string>& knownRulesets, const LocalLookup& local, const OfficialLookup& official,
                              const GenericCheck& generic = nullptr, const GenericDescribes& described = nullptr);
PackagePreview previewPackage(const OrderedJson& pack, const std::set<std::string>& knownRulesets, const LocalLookup& local, const OfficialLookup& official,
                              const GenericCheck& generic = nullptr, const GenericDescribes& described = nullptr);
ImportPlan planImport(const PackagePreview& preview, const std::map<std::string, ImportChoice>& choices,
                      const std::function<std::string(const std::string& type, const std::string& id)>& newIdFor);
OrderedJson rewriteReferences(const std::string& type, const OrderedJson& item, const std::map<std::string, std::string>& remap);
std::vector<std::pair<std::string, std::string>> dependenciesOf(const std::string& type, const OrderedJson& item);
ExportPlan planExport(const std::vector<std::pair<std::string, std::string>>& explicitRefs, const LocalLookup& local, const OfficialLookup& official);

} // namespace grimoire
