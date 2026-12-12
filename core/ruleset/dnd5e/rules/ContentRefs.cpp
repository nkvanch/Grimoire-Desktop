#include "core/ruleset/dnd5e/rules/ContentRefs.h"
#include "core/io/JsonMembers.h"

#include <set>

namespace grimoire {

namespace {} // namespace

std::vector<ContentRef> contentReferencesOf(const OrderedJson& entity) {
    std::vector<ContentRef> refs;
    if (textMember(entity, "kind") != "character") return refs;
    const OrderedJson& identity = memberOrNull(entity, "identity");
    auto add = [&](const char* type, const std::string& id) {
        if (!id.empty()) refs.push_back({type, id});
    };
    add("race", textMember(identity, "raceId"));
    add("subrace", textMember(identity, "subRaceId"));
    const OrderedJson& classes = memberOrNull(identity, "classes");
    if (classes.is_array() && !classes.empty()) {
        for (const auto& c : classes) {
            refs.push_back({"class", textMember(c, "classId")});
            add("subclass", textMember(c, "subclassId"));
        }
    } else if (!textMember(identity, "classId").empty()) {
        refs.push_back({"class", textMember(identity, "classId")});
        add("subclass", textMember(identity, "subclassId"));
    }
    add("background", textMember(identity, "backgroundId"));

    // spells: the lists, the access records, and what features grant or come from
    const OrderedJson& spellcasting = memberOrNull(entity, "spellcasting");
    if (spellcasting.is_object()) {
        std::set<std::string> seen;
        auto spell = [&](const std::string& id) {
            if (!id.empty() && seen.insert(id).second) refs.push_back({"spell", id});
        };
        for (const char* list : {"cantrips", "known", "prepared"}) {
            const OrderedJson& l = memberOrNull(spellcasting, list);
            if (l.is_array()) {
                for (const auto& id : l) {
                    if (id.is_string()) spell(id.get<std::string>());
                }
            }
        }
        const OrderedJson& entitlements = memberOrNull(entity, "entitlements");
        if (entitlements.is_array()) {
            for (const auto& r : entitlements) {
                const std::string kind = textMember(r, "kind");
                if (kind == "spell_access" || kind == "cantrip_access") spell(textMember(r, "key"));
            }
        }
        const OrderedJson& features = memberOrNull(entity, "features");
        if (features.is_array()) {
            for (const auto& f : features) {
                const OrderedJson& source = memberOrNull(f, "source");
                if (textMember(source, "kind") == "spell") spell(textMember(source, "refId"));
                const OrderedJson& effects = memberOrNull(f, "abilityEffects");
                if (effects.is_array()) {
                    for (const auto& e : effects) {
                        if (textMember(e, "type") == "cast_spell") spell(textMember(e, "spellId"));
                    }
                }
            }
        }
    }

    const OrderedJson& inventory = memberOrNull(entity, "inventory");
    for (const char* side : {"carried", "equipped"}) {
        const OrderedJson& list = memberOrNull(inventory, side);
        if (!list.is_array()) continue;
        for (const auto& item : list) refs.push_back({"item", textMember(item, "itemId")});
    }
    return refs;
}

std::vector<ContentRef> unresolvedReferences(const OrderedJson& entity, const ItemCatalog& catalog) {
    const std::string ruleset = textMember(entity, "rulesetId");
    std::vector<ContentRef> missing;
    std::set<std::string> seen;
    for (const auto& ref : contentReferencesOf(entity)) {
        bool found = false;
        if (ref.type == "race" || ref.type == "background") {
            found = catalog.findRecord(ref.type, ref.id) != nullptr;
        } else if (ref.type == "subrace") {
            found = catalog.findRecord("subrace", ref.id) != nullptr;
            if (!found) {
                const std::string raceId = textMember(memberOrNull(entity, "identity"), "raceId");
                for (const OrderedJson* sr : catalog.subracesOf(raceId)) found = found || textMember(*sr, "id") == ref.id;
            }
        } else if (ref.type == "class") {
            found = catalog.findClass(ref.id) != nullptr;
        } else if (ref.type == "subclass") {
            found = catalog.findSubclass(std::string(), ref.id) != nullptr;
        } else if (ref.type == "spell") {
            found = catalog.findSpell(ref.id, ruleset) != nullptr;
        } else if (ref.type == "item") {
            found = catalog.find(ref.id) != nullptr;
        }
        if (!found && seen.insert(ref.type + ":" + ref.id).second) missing.push_back(ref);
    }
    return missing;
}

} // namespace grimoire
