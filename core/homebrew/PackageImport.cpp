#include "core/homebrew/PackageImport.h"
#include "core/io/JsonMembers.h"
#include "core/io/JsonParse.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <deque>
#include <random>

namespace grimoire {

namespace {

constexpr int kFormatVersion = 1;
constexpr int kSchemaVersion = 1;
constexpr int kMaxEntries = 2000;
constexpr size_t kMaxFileBytes = 25u * 1024u * 1024u;

bool isObject(const OrderedJson& o) { return o.is_object(); }
bool hasArray(const OrderedJson& o, const char* key) { return o.is_object() && o.contains(key) && o[key].is_array(); }

// A JavaScript number as JSON.stringify writes it: 2.0 is "2".
std::string numberText(const OrderedJson& n) {
    if (n.is_number_float()) {
        const double d = n.get<double>();
        if (std::isfinite(d) && d == std::floor(d) && std::fabs(d) < 1e15) {
            char buf[32];
            std::snprintf(buf, sizeof buf, "%lld", static_cast<long long>(d));
            return buf;
        }
    }
    return n.dump();
}

// JSON.stringify of a value (object members in insertion order): what the phone app compares arrays and leaves by.
std::string jsonText(const OrderedJson& j) {
    if (j.is_number()) return numberText(j);
    if (j.is_array()) {
        std::string out = "[";
        bool first = true;
        for (const auto& x : j) {
            if (!first) out += ",";
            first = false;
            out += jsonText(x);
        }
        return out + "]";
    }
    if (j.is_object()) {
        std::string out = "{";
        bool first = true;
        for (auto it = j.begin(); it != j.end(); ++it) {
            if (!first) out += ",";
            first = false;
            out += OrderedJson(it.key()).dump() + ":" + jsonText(it.value());
        }
        return out + "}";
    }
    return j.dump();
}

// deepDiff(previous, next) === undefined: objects are compared member by member, arrays and leaves by their JSON text
bool sameContent(const OrderedJson& a, const OrderedJson& b) {
    if (a.is_object() && b.is_object()) {
        for (auto it = a.begin(); it != a.end(); ++it) {
            auto other = b.find(it.key());
            if (other == b.end()) return false;
            if (!sameContent(it.value(), *other)) return false;
        }
        for (auto it = b.begin(); it != b.end(); ++it) {
            if (a.find(it.key()) == a.end()) return false;
        }
        return true;
    }
    return jsonText(a) == jsonText(b);
}

std::string numberLabel(const OrderedJson& n) { return numberText(n); }

// ── the checks ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

std::vector<PackageEntry> flatten(const PackageCategories& categories, const OrderedJson& homebrew) {
    std::vector<PackageEntry> out;
    if (!homebrew.is_object()) return out;
    for (const auto& [key, type] : categories.saveOrder()) {
        auto it = homebrew.find(key);
        if (it == homebrew.end() || !it->is_array()) continue;
        for (const auto& item : *it) out.push_back(PackageEntry{type, item});
    }
    return out;
}

using Ref = std::pair<std::string, std::string>;

using Remap = std::map<std::string, std::string>;

std::string keyOf(const std::string& type, const std::string& id) { return type + ":" + id; }

bool isBuiltInType(const PackageCategories& categories, const std::string& type) {
    for (const auto& c : categories.saveOrder()) {
        if (type == c.type) return true;
    }
    return false;
}

} // namespace

std::string PackageEntry::id() const { return textMember(item, "id"); }
std::string PackageEntry::name() const { return textMember(item, "name"); }

std::vector<std::pair<std::string, std::string>> dependenciesOf(const PackageCategories& categories, const std::string& type, const OrderedJson& item) {
    std::vector<Ref> refs;
    if (type == "schema") {
        // a category definition depends on the other categories (shapes) it uses; the application's own schemas are always there
        std::function<void(const OrderedJson&)> scan = [&](const OrderedJson& node) {
            if (node.is_object()) {
                for (const auto& [key, value] : node.items()) {
                    if ((key == "schema" || key == "itemSchema") && value.is_string()) {
                        const std::string target = value.get<std::string>();
                        if (!categories.isBuiltInSchema(target)) refs.push_back({"schema", target});
                    } else {
                        scan(value);
                    }
                }
            } else if (node.is_array()) {
                for (const auto& element : node) scan(element);
            }
        };
        if (item.is_object() && item.contains("fields")) scan(item["fields"]);
    } else if (isBuiltInType(categories, type)) {
        refs = categories.dependenciesOf(type, item);
    } else if (!type.empty()) {
        // content of a category the person defined (a generic record, whose type is the id of its schema) depends on that definition
        refs.push_back({"schema", type});
    }
    // de-duplicated, and never the record itself
    std::vector<Ref> out;
    std::set<std::string> seen;
    const std::string self = textMember(item, "id");
    for (const auto& r : refs) {
        if (r.second == self) continue;
        if (!seen.insert(keyOf(r.first, r.second)).second) continue;
        out.push_back(r);
    }
    return out;
}

std::string interchangeWarning(const PackageCategories& categories, const std::vector<std::pair<std::string, std::string>>& records) {
    std::vector<std::string> types;
    int count = 0;
    for (const auto& [type, id] : records) {
        (void)id;
        if (isBuiltInType(categories, type)) continue;
        ++count;
        if (std::find(types.begin(), types.end(), type) == types.end()) types.push_back(type);
    }
    if (count == 0) return std::string();
    std::string names;
    for (size_t i = 0; i < types.size(); ++i) names += (i ? ", " : "") + types[i];
    return std::to_string(count) + (count == 1 ? " record" : " records") + " of your own categories (" + names +
           ") will be in this file, in a part the phone app does not read. It skips them when it imports, and a package it exports again comes back "
           "without them. Keep this copy.";
}

ExportPlan planExport(const PackageCategories& categories, const std::vector<std::pair<std::string, std::string>>& explicitRefs, const LocalLookup& local,
                      const OfficialLookup& official) {
    ExportPlan plan;
    std::set<std::string> seen;   // already accounted for: selected, missing, dependency, externalized, or warned
    std::map<std::string, OrderedJson> cache;
    auto resolve = [&](const Ref& ref) -> const OrderedJson* {
        const std::string key = keyOf(ref.first, ref.second);
        auto it = cache.find(key);
        if (it != cache.end()) return &it->second;
        if (auto record = local(ref.first, ref.second)) return &cache.emplace(key, *record).first->second;
        return nullptr;
    };

    std::deque<Ref> queue;
    for (const auto& ref : explicitRefs) {
        if (!seen.insert(keyOf(ref.first, ref.second)).second) continue;   // de-dup the explicit list itself
        if (const OrderedJson* item = resolve(ref)) {
            plan.selected.push_back(ref);
            queue.push_back(ref);
            (void)item;
        } else {
            plan.missingSelected.push_back(ref);
        }
    }
    while (!queue.empty()) {
        const Ref ref = queue.front();
        queue.pop_front();
        const OrderedJson* item = resolve(ref);
        if (!item) continue;   // already resolved when queued
        for (const auto& dep : dependenciesOf(categories, ref.first, *item)) {
            const std::string key = keyOf(dep.first, dep.second);
            if (!seen.insert(key).second) continue;
            if (const OrderedJson* depItem = resolve(dep)) {
                (void)depItem;
                plan.dependencies.push_back(dep);
                queue.push_back(dep);
            } else if (!categories.reportsMissing(dep.first)) {
                // never warned about on the import side either (previewPackage's own precedent) -- too common to
                // flag, and not worth an externalized-content note on its own
            } else if (official && official(dep.first, dep.second)) {
                plan.externalized.push_back(dep);
            } else {
                PackageIssue issue;
                issue.severity = "warning";
                issue.code = "package_missing_dependency";
                issue.message = "This package references a \"" + dep.first + "\" (\"" + dep.second +
                                "\") that isn't included in the selection and doesn't already exist on this device. The export may be incomplete.";
                issue.affectedId = dep.second;
                plan.warnings.push_back(issue);
            }
        }
    }
    return plan;
}

OrderedJson rewriteReferences(const PackageCategories& categories, const std::string& type, const OrderedJson& original,
                              const std::map<std::string, std::string>& remap) {
    if (remap.empty()) return original;
    return categories.rewriteReferences(type, original, remap);
}

PackagePreview previewPackage(const std::string& text, const PackageCategories& categories, const std::set<std::string>& knownRulesets,
                              const LocalLookup& local, const OfficialLookup& official, const GenericCheck& generic, const GenericDescribes& described,
                              bool ownBackup) {
    PackagePreview out;
    if (!ownBackup && text.size() > kMaxFileBytes) {
        const long mb = std::lround(static_cast<double>(text.size()) / 1024.0 / 1024.0);
        out.blocking.push_back("That file is " + std::to_string(mb) + "MB, which is larger than a real homebrew package should be (limit: " +
                               std::to_string(kMaxFileBytes / 1024 / 1024) + "MB). It may be corrupted.");
        return out;
    }
    OrderedJson pack;
    try {
        pack = parseJson(text);
    } catch (const std::exception&) {
        out.blocking.push_back("That file isn\xE2\x80\x99t valid JSON \xE2\x80\x94 is it really a .grimoire-pack file?");
        return out;
    }
    if (pack.is_object() && textMember(pack, "format") == "grimoire-character") {
        out.blocking.push_back("This is a Grimoire Character file, not a Homebrew package. Import it from Characters \xE2\x86\x92 Import Character.");
        return out;
    }
    if (pack.is_object() && pack.contains("manifest") && pack["manifest"].is_object() && pack["manifest"].contains("officialFirstPartyPack") &&
        pack["manifest"]["officialFirstPartyPack"] == true) {
        out.blocking.push_back("This is an official content pack. This app already includes the official content, so there is nothing to import.");
        return out;
    }
    return previewPackage(pack, categories, knownRulesets, local, official, generic, described, ownBackup);
}

PackagePreview previewPackage(const OrderedJson& pack, const PackageCategories& categories, const std::set<std::string>& knownRulesets,
                              const LocalLookup& local, const OfficialLookup& official, const GenericCheck& generic, const GenericDescribes& described,
                              bool ownBackup) {
    PackagePreview out;
    auto block = [&](const std::string& message) {
        out.blocking.push_back(message);
        return out;
    };

    // the envelope
    if (!pack.is_object() && !pack.is_array()) return block("That doesn't look like a Grimoire pack file.");
    if (!pack.is_object() || !pack.contains("formatVersion") || !pack["formatVersion"].is_number()) {
        return block("Missing or invalid formatVersion \xE2\x80\x94 this file may be corrupted.");
    }
    if (pack["formatVersion"].get<double>() > kFormatVersion) {
        return block("This pack was created by a newer version of Grimoire (format v" + numberLabel(pack["formatVersion"]) + "). Update the app to import it.");
    }
    const std::string packType = textMember(pack, "packType");
    if (packType != "backup" && packType != "content-pack") {
        return block("Unknown pack type \xE2\x80\x94 this file may be corrupted or from a future Grimoire version.");
    }
    if (!pack.contains("characters") || !pack["characters"].is_array()) return block("Missing characters list \xE2\x80\x94 this file may be corrupted.");
    if (pack.contains("schemaVersion") && pack["schemaVersion"].is_number() && pack["schemaVersion"].get<double>() > kSchemaVersion) {
        return block("This package's content schema (v" + numberLabel(pack["schemaVersion"]) + ") is newer than this app understands (v" +
                     std::to_string(kSchemaVersion) + "). Update the app to import it.");
    }

    const OrderedJson homebrew = pack.contains("homebrew") && pack["homebrew"].is_object() ? pack["homebrew"] : OrderedJson::object();
    if (pack.contains("homebrew") && pack["homebrew"].is_object()) {
        std::vector<std::string> unknown;
        for (auto it = homebrew.begin(); it != homebrew.end(); ++it) {
            bool known = false;
            for (const auto& c : categories.saveOrder()) known = known || it.key() == c.key;
            if (!known) unknown.push_back(it.key());
        }
        if (!unknown.empty()) {
            std::string joined;
            for (size_t i = 0; i < unknown.size(); ++i) joined += (i ? "\", \"" : "") + unknown[i];
            return block("This package contains an unrecognized content type: \"" + joined + "\" \xE2\x80\x94 it may be from a newer version of Grimoire.");
        }
    }

    std::vector<PackageEntry> entries = flatten(categories, homebrew);

    // content of a type with no table here: read as ordinary entries, after the built-in ones
    std::vector<std::string> genericTypes;
    if (pack.contains("genericDefinitions")) {
        const OrderedJson& list = pack["genericDefinitions"];
        if (!list.is_array()) {
            out.blocking.push_back("genericDefinitions must be a list.");
        } else {
            size_t index = 0;
            for (const auto& d : list) {
                const std::string at = "genericDefinitions[" + std::to_string(index++) + "]";
                const std::string type = textMember(d, "type"), id = textMember(d, "id");
                if (type.empty() || id.empty() || !d.contains("record") || !d["record"].is_object()) {
                    out.blocking.push_back(at + " needs a type, an id and a record.");
                    continue;
                }
                if (isBuiltInType(categories, type)) {
                    out.blocking.push_back(at + ": \"" + type + "\" is a built-in content type and belongs under homebrew, not genericDefinitions.");
                    continue;
                }
                if (textMember(d["record"], "id") != id) {
                    out.blocking.push_back(at + ": the record's id does not match \"" + id + "\".");
                    continue;
                }
                if (std::find(genericTypes.begin(), genericTypes.end(), type) == genericTypes.end()) genericTypes.push_back(type);
                entries.push_back(PackageEntry{type, d["record"]});
                if (generic) {
                    for (const auto& problem : generic(type, d["record"])) out.blocking.push_back(problem);
                }
            }
        }
    }
    if (!ownBackup && static_cast<int>(entries.size()) > kMaxEntries) {
        return block("This package contains " + std::to_string(entries.size()) +
                     " content entries, which is far more than a real homebrew package should have (limit: " + std::to_string(kMaxEntries) +
                     "). It may be corrupted or malformed.");
    }

    // every record against the same checks the builders use
    std::vector<std::string> problems;
    for (const auto& [key, type] : categories.checkOrder()) {
        auto it = homebrew.find(key);
        if (it == homebrew.end() || !it->is_array()) continue;
        for (const auto& record : *it) {
            const std::vector<std::string> errors = categories.check(type, record);
            if (errors.empty()) continue;
            std::string label = textMember(record, "id");
            if (label.empty()) label = textMember(record, "name");
            if (label.empty()) label = "(unknown)";
            std::string joined;
            for (size_t i = 0; i < errors.size(); ++i) joined += (i ? "; " : "") + errors[i];
            problems.push_back(std::string(type) + " \"" + label + "\": " + joined);
        }
    }
    for (const auto& p : problems) out.blocking.push_back(p);

    // an id used twice inside the package
    std::set<std::string> seen;
    for (const auto& e : entries) {
        if (!seen.insert(keyOf(e.type, e.id())).second) {
            out.blocking.push_back("This package contains more than one \"" + e.type + "\" definition with id \"" + e.id() + "\".");
        }
    }
    // the references a record cannot do without
    for (const auto& e : entries) {
        if (!isBuiltInType(categories, e.type)) continue;
        for (const auto& line : categories.checkReferences(e.type, e.item)) out.blocking.push_back(line);
    }
    if (!out.blocking.empty()) return out;

    // nothing was available to check generic content against (no check at all, or no schema for its type): import it as
    // carried, and say so
    std::vector<std::string> uncheckedTypes;
    for (const auto& type : genericTypes) {
        if (!generic || (described && !described(type))) uncheckedTypes.push_back(type);
    }
    if (!uncheckedTypes.empty()) {
        std::string joined;
        for (size_t i = 0; i < uncheckedTypes.size(); ++i) joined += (i ? ", " : "") + uncheckedTypes[i];
        PackageIssue issue;
        issue.severity = "warning";
        issue.code = "package_unchecked_generic";
        issue.message = "This package includes content of type " + joined +
                        ", which this build has no schema to check. It will be imported as the "
                        "package carries it and its data preserved, but it has not been validated.";
        out.issues.push_back(issue);
    }

    // records of the built-in categories that differ from the shape their schema describes: said, never refused
    for (const auto& e : entries) {
        if (!isBuiltInType(categories, e.type)) continue;
        for (const auto& line : categories.shape(e.type, e.item)) {
            PackageIssue issue;
            issue.severity = "warning";
            issue.code = "package_record_shape";
            issue.message = e.type + " \"" + e.id() + "\": " + line;
            issue.affectedId = e.id();
            out.issues.push_back(issue);
        }
    }

    // rulesets this build does not know
    std::vector<std::string> rulesets;
    if (hasArray(pack, "compatibleRulesets") && !pack["compatibleRulesets"].empty()) {
        for (const auto& r : pack["compatibleRulesets"]) {
            if (r.is_string()) rulesets.push_back(r.get<std::string>());
        }
    } else {
        for (const auto& e : entries) {
            const std::string r = textMember(e.item, "rulesetId");
            if (!r.empty() && std::find(rulesets.begin(), rulesets.end(), r) == rulesets.end()) rulesets.push_back(r);
        }
    }
    for (const auto& rid : rulesets) {
        if (knownRulesets.count(rid)) continue;
        PackageIssue issue;
        issue.severity = "warning";
        issue.code = "package_unsupported_ruleset";
        issue.message = "This package includes content tagged for ruleset \"" + rid +
                        "\", which this device's Grimoire build doesn't recognize. That content will still be imported and its data preserved \xE2\x80\x94 it "
                        "just may not be usable in character creation until support for that ruleset is added.";
        out.issues.push_back(issue);
    }

    // references to anything that is neither in the package, nor on the device, nor official
    {
        std::map<std::string, const OrderedJson*> inPack;
        for (const auto& e : entries) inPack[keyOf(e.type, e.id())] = &e.item;
        std::map<std::string, OrderedJson> localCache;
        std::set<std::string> resolved, unresolvedSeen;
        std::vector<Ref> unresolved;
        std::deque<Ref> queue;
        for (const auto& e : entries) queue.push_back({e.type, e.id()});
        while (!queue.empty()) {
            const Ref ref = queue.front();
            queue.pop_front();
            const std::string key = keyOf(ref.first, ref.second);
            if (resolved.count(key)) continue;
            const OrderedJson* found = nullptr;
            auto p = inPack.find(key);
            if (p != inPack.end()) {
                found = p->second;
            } else if (local) {
                auto c = localCache.find(key);
                if (c == localCache.end()) {
                    if (auto record = local(ref.first, ref.second)) c = localCache.emplace(key, *record).first;
                }
                if (c != localCache.end()) found = &c->second;
            }
            if (!found) {
                if (unresolvedSeen.insert(key).second) unresolved.push_back(ref);
                continue;
            }
            resolved.insert(key);
            for (const auto& dep : dependenciesOf(categories, ref.first, *found)) queue.push_back(dep);
        }
        for (const auto& ref : unresolved) {
            if (!categories.reportsMissing(ref.first)) continue;
            if (ref.first == "schema")
                continue;   // a category definition is checked where generic content is (genericCheck); a missing one is not a missing record
            if (official && official(ref.first, ref.second)) continue;
            PackageIssue issue;
            issue.severity = "warning";
            issue.code = "package_missing_dependency";
            issue.message = "This package references a \"" + ref.first + "\" (\"" + ref.second +
                            "\") that isn't included in the package and doesn't already exist on this device. Content depending on it may not work "
                            "correctly until that dependency is also available.";
            issue.affectedId = ref.second;
            out.issues.push_back(issue);
        }
    }

    // what already exists here: the person's own record, or official content, which a record of the same id would take the place of
    // everywhere (homebrew wins by id), so that is the person's choice too, as on the phone (audit finding 19); a backup's own records
    // are restored as they were
    for (const auto& e : entries) {
        const auto record = local ? local(e.type, e.id()) : std::nullopt;
        if (record) {
            PackageConflictRow row{e.type, e.id(), textMember(*record, "name"), e.name()};
            if (sameContent(*record, e.item)) out.identical.push_back(row);
            else out.conflicts.push_back(row);
        } else if (!ownBackup && official && official(e.type, e.id())) {
            out.conflicts.push_back(PackageConflictRow{e.type, e.id(), "Official content", e.name(), true});   // the phone's words
        }
    }

    out.entries = std::move(entries);
    out.pack = pack;
    out.name = textMember(pack, "name");
    out.suggestedName = out.name.empty() ? std::string("Imported package") : out.name;
    out.version = textMember(pack, "packageVersion");
    out.author = textMember(pack, "author");
    out.description = textMember(pack, "description");
    out.rulesets = rulesets;
    out.charactersInFile = static_cast<int>(pack["characters"].size());
    if (hasArray(pack, "contents")) {
        for (const auto& c : pack["contents"]) {
            if (c.is_object() && !textMember(c, "type").empty()) out.included[keyOf(textMember(c, "type"), textMember(c, "id"))] = textMember(c, "included");
        }
    }
    return out;
}

namespace {

// every pointer at a category ("schema", "itemSchema" members, anywhere in a category's fields, as dependenciesOf reads them) that names a
// copied category moved to the copy
void repointAtCopies(OrderedJson& node, const std::map<std::string, std::string>& copies) {
    if (node.is_array())
        for (auto& element : node) repointAtCopies(element, copies);
    if (!node.is_object()) return;
    for (auto it = node.begin(); it != node.end(); ++it) {
        if ((it.key() == "schema" || it.key() == "itemSchema") && it.value().is_string()) {
            if (auto to = copies.find(it.value().get<std::string>()); to != copies.end()) it.value() = to->second;
        } else {
            repointAtCopies(it.value(), copies);
        }
    }
}

}   // namespace

std::string copyIdFrom(const std::string& id, IdSource& ids) {
    std::string unique = ids.next();
    unique.erase(std::remove(unique.begin(), unique.end(), ':'), unique.end());
    return id + "_copy_" + unique;
}

ImportPlan planImport(const PackagePreview& preview, const PackageCategories& categories, const std::map<std::string, ImportChoice>& choices,
                      const std::function<std::string(const std::string&, const std::string&)>& newIdFor) {
    std::set<std::string> conflictKeys, identicalKeys;
    for (const auto& c : preview.conflicts) conflictKeys.insert(keyOf(c.type, c.id));
    for (const auto& c : preview.identical) identicalKeys.insert(keyOf(c.type, c.id));
    auto choiceFor = [&](const std::string& key) {
        auto it = choices.find(key);
        return it != choices.end() ? it->second : ImportChoice::KeepLocal;
    };

    // every copy gets its new id first, so a record that refers to another copy sees that one's new id too. A category (a
    // "schema" record) copied takes the package's records of it along under the copy's id as their type: nothing can clash under
    // a new category, so they keep their ids whatever was chosen for them (backlog 2/03, as the phone app does)
    Remap remap;
    std::map<std::string, std::string> copiedCategory;   // category id -> its copy's id
    for (const auto& c : preview.conflicts) {
        const std::string key = keyOf(c.type, c.id);
        if (c.type == "schema" && choiceFor(key) == ImportChoice::Copy) copiedCategory[c.id] = remap[key] = newIdFor(c.type, c.id);
    }
    for (const auto& c : preview.conflicts) {
        const std::string key = keyOf(c.type, c.id);
        if (c.type != "schema" && !copiedCategory.count(c.type) && choiceFor(key) == ImportChoice::Copy) remap[key] = newIdFor(c.type, c.id);
    }

    ImportPlan plan;
    for (const auto& e : preview.entries) {
        const std::string key = keyOf(e.type, e.id());
        PlanEntry entry;
        entry.type = e.type;
        entry.originalId = e.id();
        entry.finalId = e.id();
        auto moved = copiedCategory.find(e.type);
        if (moved != copiedCategory.end()) {
            entry.type = moved->second;
            entry.item = rewriteReferences(categories, e.type, e.item, remap);
            entry.resolution = conflictKeys.count(key) || identicalKeys.count(key) ? "copy" : "no_conflict";
            plan.toSave.push_back(entry);
            continue;
        }
        if (identicalKeys.count(key)) {
            entry.resolution = "identical";
            plan.skipped.push_back(entry);
            continue;
        }
        std::string resolution = "no_conflict";
        if (conflictKeys.count(key)) {
            const ImportChoice choice = choiceFor(key);
            resolution = choice == ImportChoice::Copy ? "copy" : choice == ImportChoice::Replace ? "replace" : "keep_local";
        }
        if (resolution == "keep_local") {
            entry.resolution = resolution;
            plan.skipped.push_back(entry);
            continue;
        }
        entry.item = rewriteReferences(categories, e.type, e.item, remap);
        auto copy = remap.find(key);
        if (copy != remap.end()) {
            entry.finalId = copy->second;
            entry.item["id"] = copy->second;
        }
        entry.resolution = resolution;
        plan.toSave.push_back(entry);
    }
    // the package's categories were written against its version of a copied one, which is now the copy (as the phone app does)
    if (!copiedCategory.empty())
        for (auto& entry : plan.toSave)
            if (entry.type == "schema" && entry.item.contains("fields")) repointAtCopies(entry.item["fields"], copiedCategory);
    return plan;
}

}   // namespace grimoire
