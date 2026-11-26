#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/Dnd5eSchemas.h"
#include "core/schema/FieldKinds.h"
#include "core/schema/SchemaRegistry.h"

#include <memory>

namespace grimoire {

namespace {

using Ref = std::pair<std::string, std::string>;
using Remap = std::map<std::string, std::string>;

bool hasArray(const OrderedJson& o, const char* key) { return o.is_object() && o.contains(key) && o[key].is_array(); }

std::vector<std::string> strings(const OrderedJson& o, const char* key) {
    std::vector<std::string> out;
    if (hasArray(o, key)) {
        for (const auto& s : o[key]) {
            if (s.is_string()) out.push_back(s.get<std::string>());
        }
    }
    return out;
}

// ── what a record refers to ────────────────────────────────────────────────────────────────────────────────────────────────────

void walkFeatures(const OrderedJson& features, std::vector<Ref>& refs) {
    if (!features.is_array()) return;
    for (const auto& f : features) {
        if (!f.is_object()) continue;
        if (hasArray(f, "effects")) {
            for (const auto& e : f["effects"]) {
                if (textMember(e, "type") != "grant_spell") continue;
                for (const auto& id : strings(e, "spellIds")) refs.push_back({"spell", id});
                for (const auto& id : strings(e, "cantripIds")) refs.push_back({"spell", id});
            }
        }
        if (hasArray(f, "abilityEffects")) {
            for (const auto& ae : f["abilityEffects"]) {
                const std::string type = textMember(ae, "type");
                if (type == "cast_spell" && !textMember(ae, "spellId").empty()) refs.push_back({"spell", textMember(ae, "spellId")});
                if ((type == "apply_condition" || type == "remove_condition") && !textMember(ae, "conditionId").empty()) {
                    refs.push_back({"condition", textMember(ae, "conditionId")});
                }
            }
        }
    }
}

void walkGrant(const OrderedJson& grant, std::vector<Ref>& refs) {
    const std::string kind = textMember(grant, "kind");
    if (!grant.is_object() || !grant.contains("value")) return;
    const OrderedJson& value = grant["value"];
    if (kind == "known_spells" && value.is_object()) {
        for (const auto& id : strings(value, "spellIds")) refs.push_back({"spell", id});
        for (const auto& id : strings(value, "cantripIds")) refs.push_back({"spell", id});
    } else if (kind == "starting_item" && value.is_string()) {
        refs.push_back({"item", value.get<std::string>()});
    } else if (kind == "feature" && value.is_object()) {
        walkFeatures(OrderedJson::array({value}), refs);
    }
}

void walkEntries(const OrderedJson& entries, std::vector<Ref>& refs) {
    if (!entries.is_array()) return;
    for (const auto& entry : entries) {
        if (!hasArray(entry, "grants")) continue;
        for (const auto& g : entry["grants"]) walkGrant(g, refs);
    }
}

// ── rewriting references ───────────────────────────────────────────────────────────────────────────────────────────────────

std::string remapId(const Remap& remap, const std::string& type, const std::string& id) {
    auto it = remap.find(type + ":" + id);
    return it != remap.end() ? it->second : id;
}

void remapStringArray(OrderedJson& o, const char* key, const char* type, const Remap& remap) {
    if (!hasArray(o, key)) return;
    for (auto& s : o[key]) {
        if (s.is_string()) s = remapId(remap, type, s.get<std::string>());
    }
}

void rewriteFeature(OrderedJson& f, const Remap& remap) {
    if (!f.is_object()) return;
    // the phone app rebuilds both lists, so a feature without them gains empty ones
    if (!hasArray(f, "effects")) f["effects"] = OrderedJson::array();
    for (auto& e : f["effects"]) {
        if (textMember(e, "type") != "grant_spell") continue;
        remapStringArray(e, "spellIds", "spell", remap);
        remapStringArray(e, "cantripIds", "spell", remap);
    }
    if (!hasArray(f, "abilityEffects")) f["abilityEffects"] = OrderedJson::array();
    for (auto& ae : f["abilityEffects"]) {
        const std::string type = textMember(ae, "type");
        if (type == "cast_spell" && ae.contains("spellId") && ae["spellId"].is_string()) {
            ae["spellId"] = remapId(remap, "spell", ae["spellId"].get<std::string>());
        } else if ((type == "apply_condition" || type == "remove_condition") && ae.contains("conditionId") && ae["conditionId"].is_string()) {
            ae["conditionId"] = remapId(remap, "condition", ae["conditionId"].get<std::string>());
        }
    }
}

void rewriteFeatureList(OrderedJson& o, const char* key, const Remap& remap) {
    if (!hasArray(o, key)) return;
    for (auto& f : o[key]) rewriteFeature(f, remap);
}

void rewriteGrant(OrderedJson& grant, const Remap& remap) {
    const std::string kind = textMember(grant, "kind");
    if (!grant.is_object() || !grant.contains("value")) return;
    OrderedJson& value = grant["value"];
    if (kind == "known_spells" && value.is_object()) {
        // the phone app rebuilds this value from its two lists alone
        OrderedJson rebuilt = OrderedJson::object();
        if (hasArray(value, "spellIds")) {
            OrderedJson list = OrderedJson::array();
            for (const auto& s : value["spellIds"]) list.push_back(s.is_string() ? OrderedJson(remapId(remap, "spell", s.get<std::string>())) : s);
            rebuilt["spellIds"] = list;
        }
        if (hasArray(value, "cantripIds")) {
            OrderedJson list = OrderedJson::array();
            for (const auto& s : value["cantripIds"]) list.push_back(s.is_string() ? OrderedJson(remapId(remap, "spell", s.get<std::string>())) : s);
            rebuilt["cantripIds"] = list;
        }
        value = rebuilt;
    } else if (kind == "starting_item" && value.is_string()) {
        value = remapId(remap, "item", value.get<std::string>());
    } else if (kind == "feature" && value.is_object()) {
        rewriteFeature(value, remap);
    }
}

void rewriteEntries(OrderedJson& entries, const Remap& remap) {
    if (!entries.is_array()) return;
    for (auto& entry : entries) {
        if (!hasArray(entry, "grants")) continue;
        for (auto& g : entry["grants"]) rewriteGrant(g, remap);
    }
}

// ── the categories ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

// the schemas of the twelve categories, built once (dnd5e v1: what the app has always produced and read)
const SchemaRegistry& shapes() {
    // made in this order and so freed in the reverse one: the schemas, which point at the kinds, go first
    static const std::unique_ptr<FieldKindRegistry> kinds = [] {
        auto k = std::make_unique<FieldKindRegistry>();
        addBuiltinFieldKinds(*k);
        k->freeze();
        return k;
    }();
    static const std::unique_ptr<SchemaRegistry> schemas = [] {
        auto s = std::make_unique<SchemaRegistry>(*kinds);
        addDnd5eV1Schemas(*s);
        s->freeze();
        return s;
    }();
    return *schemas;
}

class BuiltInCategories final : public PackageCategories {
public:
    // the order the phone app flattens a package (the order records are saved in)
    const std::vector<PackageCategory>& saveOrder() const override {
        static const std::vector<PackageCategory> list = {
            {"races", "race"},   {"subraces", "subrace"},       {"classes", "class"},        {"subclasses", "subclass"},
            {"spells", "spell"}, {"backgrounds", "background"}, {"features", "feature"},     {"items", "item"},
            {"feats", "feat"},   {"monsters", "monster"},       {"conditions", "condition"}, {"spellLists", "spellList"},
        };
        return list;
    }

    // the order the phone app checks content in (it differs from the order above)
    const std::vector<PackageCategory>& checkOrder() const override {
        static const std::vector<PackageCategory> list = {
            {"races", "race"}, {"subraces", "subrace"}, {"classes", "class"},          {"subclasses", "subclass"},
            {"items", "item"}, {"spells", "spell"},     {"backgrounds", "background"}, {"features", "feature"},
            {"feats", "feat"}, {"monsters", "monster"}, {"conditions", "condition"},   {"spellLists", "spellList"},
        };
        return list;
    }

    std::vector<std::string> check(const std::string& type, const OrderedJson& record) const override {
        const ValidationResult verdict = validateContent(type, record);
        if (verdict.valid) return {};
        if (verdict.errors.empty()) return {"is not valid"};
        return verdict.errors;
    }

    std::vector<std::string> shape(const std::string& type, const OrderedJson& record) const override {
        const std::string schemaId = dnd5eV1SchemaIdFor(type);
        if (schemaId.empty()) return {};
        Definition d;
        d.id = textMember(record, "id");
        d.schemaId = schemaId;
        d.properties = record;
        std::vector<std::string> lines;
        for (const auto& issue : shapes().validateDefinition(d)) {
            if (issue.severity != Severity::Error) continue;
            lines.push_back((issue.path.empty() ? std::string() : issue.path + ": ") + issue.message);
        }
        return lines;
    }

    std::vector<std::string> checkReferences(const std::string& type, const OrderedJson& record) const override {
        if (type == "subrace" && textMember(record, "parentId").empty()) {
            return {"subrace \"" + textMember(record, "id") + "\": parentId must be a non-empty string reference to its parent Race."};
        }
        if (type == "subclass" && textMember(record, "classId").empty()) {
            return {"subclass \"" + textMember(record, "id") + "\": classId must be a non-empty string reference to its parent Class."};
        }
        return {};
    }

    std::vector<Ref> dependenciesOf(const std::string& type, const OrderedJson& item) const override {
        std::vector<Ref> refs;
        if (type == "race" || type == "background" || type == "item" || type == "monster" || type == "condition") {
            if (item.is_object() && item.contains("features")) walkFeatures(item["features"], refs);
        } else if (type == "subrace") {
            if (!textMember(item, "parentId").empty()) refs.push_back({"race", textMember(item, "parentId")});
            if (item.is_object() && item.contains("features")) walkFeatures(item["features"], refs);
        } else if (type == "feat") {
            if (item.is_object() && item.contains("feature") && item["feature"].is_object()) walkFeatures(OrderedJson::array({item["feature"]}), refs);
        } else if (type == "feature") {
            walkFeatures(OrderedJson::array({item}), refs);
        } else if (type == "class") {
            for (const auto& id : strings(item, "startingEquipment")) refs.push_back({"item", id});
            if (item.is_object() && item.contains("spellListSource") && item["spellListSource"].is_object()) {
                const OrderedJson& src = item["spellListSource"];
                if (textMember(src, "kind") == "list") refs.push_back({"spellList", textMember(src, "listId")});
                if (textMember(src, "kind") == "class") refs.push_back({"class", textMember(src, "classId")});
            }
            if (hasArray(item, "levelFeatures")) {
                for (const auto& trait : item["levelFeatures"]) {
                    if (textMember(trait, "effectKind") != "spell_grant") continue;
                    if (!textMember(trait, "spellGrantCantripId").empty()) refs.push_back({"spell", textMember(trait, "spellGrantCantripId")});
                    if (hasArray(trait, "spellGrants")) {
                        for (const auto& g : trait["spellGrants"]) {
                            if (g.is_object() && g.contains("spellId") && g["spellId"].is_string()) refs.push_back({"spell", g["spellId"].get<std::string>()});
                        }
                    }
                }
            }
            if (item.is_object() && item.contains("rawProgression") && item["rawProgression"].is_object() && item["rawProgression"].contains("entries")) {
                walkEntries(item["rawProgression"]["entries"], refs);
            }
        } else if (type == "subclass") {
            if (!textMember(item, "classId").empty()) refs.push_back({"class", textMember(item, "classId")});
            if (item.is_object() && item.contains("entries")) walkEntries(item["entries"], refs);
        } else if (type == "spellList") {
            for (const auto& id : strings(item, "spellIds")) refs.push_back({"spell", id});
        }
        return refs;
    }

    OrderedJson rewriteReferences(const std::string& type, const OrderedJson& original, const Remap& remap) const override {
        OrderedJson item = original;
        if (type == "race" || type == "background" || type == "item" || type == "monster" || type == "condition") {
            rewriteFeatureList(item, "features", remap);
        } else if (type == "subrace") {
            if (item.contains("parentId") && item["parentId"].is_string()) item["parentId"] = remapId(remap, "race", item["parentId"].get<std::string>());
            rewriteFeatureList(item, "features", remap);
        } else if (type == "feat") {
            if (item.contains("feature") && item["feature"].is_object()) rewriteFeature(item["feature"], remap);
        } else if (type == "feature") {
            rewriteFeature(item, remap);
        } else if (type == "class") {
            remapStringArray(item, "startingEquipment", "item", remap);
            if (item.contains("spellListSource") && item["spellListSource"].is_object()) {
                const OrderedJson src = item["spellListSource"];
                OrderedJson next = OrderedJson::object();
                if (textMember(src, "kind") == "list") {
                    next["kind"] = "list";
                    next["listId"] = remapId(remap, "spellList", textMember(src, "listId"));
                } else {
                    next["kind"] = "class";
                    next["classId"] = remapId(remap, "class", textMember(src, "classId"));
                }
                item["spellListSource"] = next;
            }
            if (hasArray(item, "levelFeatures")) {
                for (auto& trait : item["levelFeatures"]) {
                    if (textMember(trait, "effectKind") != "spell_grant") continue;
                    if (!textMember(trait, "spellGrantCantripId").empty())
                        trait["spellGrantCantripId"] = remapId(remap, "spell", textMember(trait, "spellGrantCantripId"));
                    if (hasArray(trait, "spellGrants")) {
                        for (auto& g : trait["spellGrants"]) {
                            if (g.is_object() && g.contains("spellId") && g["spellId"].is_string())
                                g["spellId"] = remapId(remap, "spell", g["spellId"].get<std::string>());
                        }
                    }
                }
            }
            if (item.contains("rawProgression") && item["rawProgression"].is_object() && item["rawProgression"].contains("entries")) {
                rewriteEntries(item["rawProgression"]["entries"], remap);
            }
        } else if (type == "subclass") {
            if (item.contains("classId") && item["classId"].is_string()) item["classId"] = remapId(remap, "class", item["classId"].get<std::string>());
            if (item.contains("entries")) rewriteEntries(item["entries"], remap);
        } else if (type == "spellList") {
            remapStringArray(item, "spellIds", "spell", remap);
        }
        return item;
    }

    // a missing spell or item is never flagged: too common, and not worth a note on its own
    bool reportsMissing(const std::string& type) const override { return type != "spell" && type != "item"; }

    // the schemas the application itself ships: the standard library, the application's own, and the D&D 5e ones
    bool isBuiltInSchema(const std::string& schemaId) const override {
        return schemaId.rfind("std.", 0) == 0 || schemaId.rfind("grimoire.", 0) == 0 || schemaId.rfind("dnd5e.", 0) == 0;
    }
};

} // namespace

const PackageCategories& builtInCategories() {
    static const BuiltInCategories categories;
    return categories;
}

PackagePreview previewPackage(const std::string& text, const std::set<std::string>& knownRulesets, const LocalLookup& local, const OfficialLookup& official,
                              const GenericCheck& generic, const GenericDescribes& described) {
    return previewPackage(text, builtInCategories(), knownRulesets, local, official, generic, described);
}

PackagePreview previewPackage(const OrderedJson& pack, const std::set<std::string>& knownRulesets, const LocalLookup& local, const OfficialLookup& official,
                              const GenericCheck& generic, const GenericDescribes& described) {
    return previewPackage(pack, builtInCategories(), knownRulesets, local, official, generic, described);
}

ImportPlan planImport(const PackagePreview& preview, const std::map<std::string, ImportChoice>& choices,
                      const std::function<std::string(const std::string&, const std::string&)>& newIdFor) {
    return planImport(preview, builtInCategories(), choices, newIdFor);
}

OrderedJson rewriteReferences(const std::string& type, const OrderedJson& item, const std::map<std::string, std::string>& remap) {
    return rewriteReferences(builtInCategories(), type, item, remap);
}

std::vector<std::pair<std::string, std::string>> dependenciesOf(const std::string& type, const OrderedJson& item) {
    return dependenciesOf(builtInCategories(), type, item);
}

ExportPlan planExport(const std::vector<std::pair<std::string, std::string>>& explicitRefs, const LocalLookup& local, const OfficialLookup& official) {
    return planExport(builtInCategories(), explicitRefs, local, official);
}

} // namespace grimoire
