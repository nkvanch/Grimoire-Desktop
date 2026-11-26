#include "core/ruleset/dnd5e/rules/CharacterDiagnostics.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/rules/ContentRefs.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <map>
#include <set>

namespace grimoire {

namespace {

// a stored flag, whatever the file wrote: true/false or a number; anything else is off (a hand-edited or imported file must not stop the sheet opening)
bool flagOf(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return false;
    const auto it = o.find(key);
    if (it == o.end()) return false;
    if (it->is_boolean()) return it->get<bool>();
    if (it->is_number()) return it->get<double>() != 0;
    return false;
}

const OrderedJson& arrayIn(const OrderedJson& o, const char* key) {
    static const OrderedJson none = OrderedJson::array();
    if (!o.is_object()) return none;
    const auto it = o.find(key);
    return it != o.end() && it->is_array() ? *it : none;
}

bool registryHas(const std::vector<dnd5e::VocabularyEntry>& registry, const std::string& id) {
    for (const auto& e : registry)
        if (e.id == id) return true;
    return false;
}

} // namespace

std::vector<RequiredPack> mergeRequiredPacks(const std::vector<RequiredPack>& base, const std::vector<RequiredPack>& more) {
    std::map<std::string, RequiredPack> byId;
    for (const auto* list : {&base, &more}) {
        for (const auto& r : *list) {
            auto it = byId.find(r.id);
            if (it == byId.end()) byId[r.id] = r;
            else if (!r.minVersion.empty() && (it->second.minVersion.empty() || compareVersions(r.minVersion, it->second.minVersion) > 0))
                it->second.minVersion = r.minVersion;
        }
    }
    std::vector<RequiredPack> out;
    for (auto& [id, r] : byId) out.push_back(r);   // a map is sorted by id
    return out;
}

std::vector<RequiredPack> storedRequiredPacks(const OrderedJson& entity) {
    std::vector<RequiredPack> out;
    for (const auto& r : arrayIn(entity, "requiredPacks")) {
        if (!textMember(r, "id").empty()) out.push_back({textMember(r, "id"), textMember(r, "minVersion")});
    }
    return out;
}

std::vector<RequiredPack> requiredPacksFor(const OrderedJson& entity, const ItemCatalog& catalog) {
    std::vector<RequiredPack> out;
    if (catalog.packs().empty()) return out;
    std::string own = textMember(entity, "rulesetId");
    if (own.empty()) own = dnd5e::defaultRulesetId();
    std::vector<ContentRef> refs = contentReferencesOf(entity);
    for (const auto& f : arrayIn(entity, "features")) {
        const OrderedJson& source = f.is_object() && f.contains("source") ? f["source"] : OrderedJson::object();
        if (textMember(source, "kind") == "feat" && !textMember(source, "refId").empty()) refs.push_back({"feat", textMember(source, "refId")});
    }
    std::set<std::string> needed;
    std::map<std::string, std::string> versions;
    for (const auto& ref : refs) {
        const auto carrying = catalog.packsCarrying(ref.type, ref.id);
        if (carrying.empty()) continue;
        const ItemCatalog::PackInfo* chosen = carrying.front();
        for (const auto* p : carrying) {
            if (p->ruleset == own) {
                chosen = p;
                break;
            }
        }
        needed.insert(chosen->id);
        versions[chosen->id] = chosen->version;
    }
    for (const auto& id : needed) out.push_back({id, versions[id]});
    return out;
}

bool recordRequiredPacks(OrderedJson& entity, const ItemCatalog& catalog) {
    if (textMember(entity, "kind") != "character") return false;
    const auto wanted = requiredPacksFor(entity, catalog);
    if (wanted.empty()) return false;
    // the list is only added to: a row already there (with whatever else it carries) is kept as it is unless a higher version is needed
    OrderedJson list = entity.contains("requiredPacks") && entity["requiredPacks"].is_array() ? entity["requiredPacks"] : OrderedJson::array();
    bool changed = !(entity.contains("requiredPacks") && entity["requiredPacks"].is_array());
    for (const auto& w : wanted) {
        OrderedJson* row = nullptr;
        for (auto& r : list) {
            if (textMember(r, "id") == w.id) {
                row = &r;
                break;
            }
        }
        if (!row) {
            OrderedJson fresh = OrderedJson::object();
            fresh["id"] = w.id;
            if (!w.minVersion.empty()) fresh["minVersion"] = w.minVersion;
            list.push_back(fresh);
            changed = true;
        } else if (!w.minVersion.empty() && (textMember(*row, "minVersion").empty() || compareVersions(w.minVersion, textMember(*row, "minVersion")) > 0)) {
            (*row)["minVersion"] = w.minVersion;
            changed = true;
        }
    }
    if (changed) entity["requiredPacks"] = list;
    return changed;
}

std::vector<PackShortfall> packShortfalls(const std::vector<RequiredPack>& required, const ItemCatalog& catalog) {
    std::vector<PackShortfall> out;
    if (catalog.packs().empty()) return out;
    std::map<std::string, std::string> installed;
    for (const auto& p : catalog.packs()) installed[p.id] = p.version;
    for (const auto& r : required) {
        PackShortfall s;
        s.id = r.id;
        s.minVersion = r.minVersion;
        const auto it = installed.find(r.id);
        if (it == installed.end()) {
            s.problem = "missing";
            s.text = r.id + (r.minVersion.empty() ? "" : " " + r.minVersion + "+") + " is not installed";
        } else if (!r.minVersion.empty() && compareVersions(it->second, r.minVersion) < 0) {
            s.problem = "too_old";
            s.installedVersion = it->second;
            s.text = r.id + " " + it->second + " is older than the " + r.minVersion + " this needs";
        } else {
            continue;
        }
        out.push_back(s);
    }
    return out;
}

std::vector<Issue> validateCharacter(const OrderedJson& entity, const ItemCatalog& catalog) {
    std::vector<Issue> issues;
    if (textMember(entity, "kind") != "character") return issues;   // a monster or companion reuses these ids for templates
    std::string ruleset = textMember(entity, "rulesetId");
    if (ruleset.empty()) ruleset = dnd5e::defaultRulesetId();

    // content the installed packs and the person's homebrew cannot resolve
    std::set<std::string> gone;
    for (const auto& ref : unresolvedReferences(entity, catalog)) gone.insert(ref.type + ":" + ref.id);
    auto missing = [&](const char* type, const std::string& id) { return gone.count(std::string(type) + ":" + id) > 0; };
    const OrderedJson& identity = entity.contains("identity") ? entity["identity"] : OrderedJson::object();
    struct Row {
        const char* type;
        const char* code;
        const char* label;
        const char* source;
        const char* fix;
        const char* severity;
    };
    const Row rows[] = {
        {"race", "missing_race", "Race", "identity.raceId", "Reinstall the pack that provides this race, or pick a different one.", "error"},
        {"class", "missing_class", "Class", "identity.classes[].classId", "Reinstall the pack that provides this class.", "error"},
        {"background", "missing_background", "Background", "identity.backgroundId",
         "Reinstall the pack that provides this background, or pick a different one.", "error"},
    };
    auto push = [&](const Row& row, const std::string& id) {
        issues.push_back({row.severity, row.code, std::string(row.label) + " \"" + id + "\" isn't in the current content library.", id, row.source, row.fix});
    };
    const bool raceGone = missing("race", textMember(identity, "raceId"));
    if (raceGone) push(rows[0], textMember(identity, "raceId"));
    if (!raceGone && !textMember(identity, "raceId").empty() && missing("subrace", textMember(identity, "subRaceId"))) {
        issues.push_back({"error", "missing_subrace", "Subrace \"" + textMember(identity, "subRaceId") + "\" isn't found under its race.",
                          textMember(identity, "subRaceId"), "identity.subRaceId", "Reinstall the pack that provides this subrace, or pick a different one."});
    }
    for (const auto& ref : contentReferencesOf(entity)) {
        if (ref.type == "class" && missing("class", ref.id)) {
            push(rows[1], ref.id);
        }
    }
    {
        // each class entry with its subclass: report the subclass only when its class is there
        std::vector<std::pair<std::string, std::string>> held;
        const OrderedJson& classes = arrayIn(identity, "classes");
        if (!classes.empty()) {
            for (const auto& c : classes) held.push_back({textMember(c, "classId"), textMember(c, "subclassId")});
        } else if (!textMember(identity, "classId").empty()) {
            held.push_back({textMember(identity, "classId"), textMember(identity, "subclassId")});
        }
        for (const auto& [classId, subclassId] : held) {
            // the subclass is looked up under its own class, as the sheet does
            if (subclassId.empty() || missing("class", classId) || catalog.findSubclass(classId, subclassId) != nullptr) continue;
            issues.push_back({"error", "missing_subclass", "Subclass \"" + subclassId + "\" isn't found under class \"" + classId + "\".", subclassId,
                              "identity.classes[].subclassId", "Reinstall the pack that provides this subclass, or pick a different one."});
        }
    }
    if (missing("background", textMember(identity, "backgroundId"))) push(rows[2], textMember(identity, "backgroundId"));
    for (const auto& ref : contentReferencesOf(entity)) {
        if (ref.type == "spell" && missing("spell", ref.id)) {
            issues.push_back({"warning", "missing_spell", "Spell \"" + ref.id + "\" isn't in the current content library.", ref.id, "spellcasting",
                              "Reinstall the pack that provides this spell, or remove it."});
        } else if (ref.type == "item" && missing("item", ref.id)) {
            issues.push_back({"warning", "missing_item", "Item \"" + ref.id + "\" isn't in the current content library.", ref.id, "inventory",
                              "Reinstall the pack that provides this item, or remove it."});
        }
    }

    // answered choices that point at content or a skill that is no longer there
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(catalog);
    for (const auto& choice : arrayIn(entity, "choices")) {
        if (!choice.is_object() || !flagOf(choice, "resolved")) continue;
        const OrderedJson& definition = choice.contains("definition") ? choice["definition"] : OrderedJson::object();
        const std::string kind = textMember(definition, "kind");
        const std::string source = "choices[\"" + textMember(choice, "id") + "\"]";
        for (const auto& s : arrayIn(choice, "selections")) {
            if (!s.is_string()) continue;
            const std::string sel = s.get<std::string>();
            if (kind == "feat" || kind == "spell") {
                const bool absent = kind == "feat" ? catalog.findFeat(sel, ruleset) == nullptr : catalog.findSpell(sel, ruleset) == nullptr;
                if (absent) {
                    issues.push_back({"warning", "orphaned_choice_selection",
                                      "A previously-chosen " + kind + " (\"" + sel + "\") isn't in the current content library.", sel, source,
                                      "Reinstall the pack that provides this content, or revisit the choice."});
                }
            } else if (kind == "tool" || kind == "language") {
                if (!registryHas(kind == "tool" ? vocabulary.tools : vocabulary.languages, sel)) {
                    issues.push_back({"warning", kind == "tool" ? "missing_tool_definition" : "missing_language_definition",
                                      "A previously-chosen " + kind + " (\"" + sel + "\") isn't in the current registry.", sel, source,
                                      "Reinstall the pack that provides this content, or revisit the choice."});
                }
            } else if (kind == "expertise") {
                const OrderedJson& skills = entity.contains("skills") && entity["skills"].is_object() && entity["skills"].contains("skills")
                                                ? entity["skills"]["skills"]
                                                : OrderedJson::object();
                const bool trained = skills.is_object() && skills.contains(sel) && skills[sel].is_object() && flagOf(skills[sel], "trained");
                if (!trained) {
                    issues.push_back({"warning", "invalid_expertise_target",
                                      "Expertise was chosen in \"" + sel + "\", but this character is no longer proficient in that skill.", sel, source,
                                      "Regain proficiency in this skill, or have your DM adjust this Expertise choice manually."});
                }
            }
        }
    }

    // a waiting choice of a kind with no picker in the app
    static const std::set<std::string> supported = {
        "skill",     "spell", "subclass", "infusion", "feature_pool", "asi", "feat", "equipment", "spellcasting_ability",
        "expertise", "tool",  "language", "allocate"};
    for (const auto& choice : arrayIn(entity, "choices")) {
        if (!choice.is_object() || flagOf(choice, "resolved")) continue;
        const OrderedJson& definition = choice.contains("definition") ? choice["definition"] : OrderedJson::object();
        const std::string kind = textMember(definition, "kind");
        if (supported.count(kind)) continue;
        issues.push_back({"info", "unresolved_choice_kind",
                          "\"" + textMember(definition, "prompt") + "\" has no in-app picker for its choice type (\"" + kind + "\") yet.",
                          textMember(choice, "id"), "choices[\"" + textMember(choice, "id") + "\"]", "Resolve this with your DM for now."});
    }
    return issues;
}

} // namespace grimoire
