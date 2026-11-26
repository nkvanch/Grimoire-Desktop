#include "core/state/DependencyLock.h"

#include <algorithm>

namespace grimoire {

namespace {

std::string stringIn(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return std::string();
    const auto it = o.find(key);
    return (it != o.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

} // namespace

Result<void> OperationRegistry::add(OperationInfo info) {
    if (info.id.empty()) return fail(ErrorCode::InvalidSchema, "an operation needs an id", "/id");
    if (info.current < 1) return fail(ErrorCode::InvalidSchema, "the revision of \"" + info.id + "\" must be 1 or more", "/current");
    if (!info.available.count(info.current))
        return fail(ErrorCode::InvalidSchema, "the current revision of \"" + info.id + "\" must be one this build can run", "/available");
    if (find(info.id)) return fail(ErrorCode::StateConflict, "the operation \"" + info.id + "\" is already registered", "/id");
    operations_.push_back(std::move(info));
    return {};
}

const OperationInfo* OperationRegistry::find(const std::string& id) const {
    for (const auto& o : operations_) {
        if (o.id == id) return &o;
    }
    return nullptr;
}

Result<DependencyLock> DependencyLock::fromJson(const OrderedJson& json) {
    if (!json.is_object()) return fail(ErrorCode::InvalidSchema, "a dependency lock must be an object");
    DependencyLock out;
    const OrderedJson ruleset = json.contains("ruleset") ? json["ruleset"] : OrderedJson::object();
    out.rulesetId = stringIn(ruleset, "id");
    out.rulesetRevision = stringIn(ruleset, "revision");
    if (out.rulesetId.empty()) return fail(ErrorCode::InvalidSchema, "a lock names its ruleset", "/ruleset/id");
    if (json.contains("content")) {
        if (!json["content"].is_object()) return fail(ErrorCode::InvalidSchema, "content must be an object", "/content");
        for (const auto& [key, value] : json["content"].items()) {
            if (!value.is_string()) return fail(ErrorCode::InvalidSchema, "\"" + key + "\" must be a version", "/content/" + key);
            out.content[key] = value.get<std::string>();
        }
    }
    if (json.contains("definitions")) {
        if (!json["definitions"].is_object()) return fail(ErrorCode::InvalidSchema, "definitions must be an object", "/definitions");
        for (const auto& [key, value] : json["definitions"].items()) {
            if (!value.is_string()) return fail(ErrorCode::InvalidSchema, "\"" + key + "\" must be a revision key", "/definitions/" + key);
            out.definitions[key] = value.get<std::string>();
        }
    }
    if (json.contains("operations")) {
        if (!json["operations"].is_object()) return fail(ErrorCode::InvalidSchema, "operations must be an object", "/operations");
        for (const auto& [key, value] : json["operations"].items()) {
            if (!value.is_number_integer()) return fail(ErrorCode::InvalidSchema, "\"" + key + "\" must be a revision number", "/operations/" + key);
            out.operations[key] = value.get<int>();
        }
    }
    if (json.contains("lockedAt") && json["lockedAt"].is_number()) out.lockedAt = json["lockedAt"].get<int64_t>();
    static const std::set<std::string> known = {"ruleset", "content", "definitions", "operations", "lockedAt"};
    for (const auto& [key, value] : json.items()) {
        if (known.count(key)) continue;
        if (out.extra.is_null()) out.extra = OrderedJson::object();
        out.extra[key] = value;
    }
    return out;
}

OrderedJson DependencyLock::toJson() const {
    OrderedJson out = OrderedJson::object();
    out["ruleset"] = OrderedJson{{"id", rulesetId}, {"revision", rulesetRevision}};
    OrderedJson contentJson = OrderedJson::object();
    for (const auto& [key, value] : content) contentJson[key] = value;
    out["content"] = contentJson;
    if (!definitions.empty()) {
        OrderedJson definitionsJson = OrderedJson::object();
        for (const auto& [key, value] : definitions) definitionsJson[key] = value;
        out["definitions"] = definitionsJson;
    }
    OrderedJson operationsJson = OrderedJson::object();
    for (const auto& [key, value] : operations) operationsJson[key] = value;
    out["operations"] = operationsJson;
    out["lockedAt"] = lockedAt;
    if (extra.is_object()) {
        for (const auto& [key, value] : extra.items()) out[key] = value;
    }
    return out;
}

std::vector<LockMismatch> compareLock(const DependencyLock& pinned, const DependencyLock& installedNow, const OperationRegistry& operations) {
    std::vector<LockMismatch> out;
    if (pinned.rulesetId != installedNow.rulesetId || pinned.rulesetRevision != installedNow.rulesetRevision) {
        LockMismatch m;
        m.kind = LockMismatchKind::RulesetChanged;
        m.key = pinned.rulesetId;
        m.pinned = pinned.rulesetId + " " + pinned.rulesetRevision;
        m.installed = installedNow.rulesetId + " " + installedNow.rulesetRevision;
        m.message = "This character was made with " + m.pinned + ", and this build has " + m.installed + ".";
        out.push_back(m);
    }
    for (const auto& [key, version] : pinned.content) {
        const auto now = installedNow.content.find(key);
        LockMismatch m;
        m.key = key;
        m.pinned = version;
        if (now == installedNow.content.end()) {
            m.kind = LockMismatchKind::ContentMissing;
            m.message = key + " (" + version + ") is not installed now.";
            out.push_back(m);
        } else if (now->second != version) {
            m.kind = LockMismatchKind::ContentChanged;
            m.installed = now->second;
            m.message = key + " is installed at " + now->second + "; this character was resolved with " + version + ".";
            out.push_back(m);
        }
    }
    for (const auto& [key, revision] : pinned.definitions) {
        const auto now = installedNow.definitions.find(key);
        LockMismatch m;
        m.key = key;
        m.pinned = revision;
        if (now == installedNow.definitions.end()) {
            m.kind = LockMismatchKind::ContentMissing;
            m.message = key + " is not installed now.";
            out.push_back(m);
        } else if (now->second != revision) {
            m.kind = LockMismatchKind::ContentChanged;
            m.installed = now->second;
            m.message = key + " has been changed since this character was resolved with it.";
            out.push_back(m);
        }
    }
    for (const auto& [id, revision] : pinned.operations) {
        const OperationInfo* info = operations.find(id);
        if (!info || !info->available.count(revision)) {
            LockMismatch m;
            m.kind = LockMismatchKind::OperationUnavailable;
            m.key = id;
            m.pinned = std::to_string(revision);
            m.installed = info ? std::to_string(info->current) : std::string();
            m.message = "This build can no longer run " + id + " as it was when this character was resolved (revision " + m.pinned +
                        "), so that automation is unavailable.";
            out.push_back(m);
        }
    }
    return out;
}

namespace {

std::string kindOf(const std::string& key) {
    const size_t colon = key.find(':');
    return colon == std::string::npos ? std::string() : key.substr(0, colon);
}

std::string baseKind(const std::string& read) { return read.substr(0, read.find('.')); }

std::string shortRevision(const std::string& revision) { return revision.size() > 19 ? revision.substr(0, 19) : revision; }

const char* reasonFor(ContentState state) {
    switch (state) {
    case ContentState::Missing: return "that revision is not kept";
    case ContentState::Invalid: return "that revision is damaged or its key is not valid";
    case ContentState::NotPinned: return "the lock does not name it";
    default: return "";
    }
}

} // namespace

OperationCheck checkOperations(const std::optional<DependencyLock>& pinned, const OperationRegistry& registry, const std::vector<std::string>& operationIds,
                               const ContentProbe* content) {
    OperationCheck out;
    for (const auto& id : operationIds) {
        const OperationInfo* info = registry.find(id);
        LockMismatch m;
        m.kind = LockMismatchKind::OperationUnavailable;
        m.key = id;
        if (!info) {
            // a step that names an operation this build does not have is a mistake in the build, not something to run on a guess
            m.message = id + " is not an operation this build knows.";
            out.problems.push_back(m);
            continue;
        }
        if (!info->automatic || !pinned) continue;
        const auto at = pinned->operations.find(id);
        if (at == pinned->operations.end()) continue;   // added after this character was pinned: it runs the current revision
        if (info->available.count(at->second)) continue;
        m.pinned = std::to_string(at->second);
        m.installed = std::to_string(info->current);
        m.message = id + " was resolved at revision " + m.pinned + ", which this build can no longer run.";
        out.problems.push_back(m);
    }
    // the content each automatic operation reads
    if (content && content->roots && content->state && pinned && !pinned->definitions.empty()) {
        std::set<std::pair<std::string, std::string>> reported;
        for (const auto& id : operationIds) {
            const OperationInfo* info = registry.find(id);
            if (!info || !info->automatic || info->reads.empty()) continue;
            // a character's roots are the kinds read, narrowed by a qualifier; what content names is followed only to a kind read without one
            std::set<std::string> rootKinds, followKinds;
            for (const auto& read : info->reads) {
                rootKinds.insert(baseKind(read));
                if (read.find('.') == std::string::npos) followKinds.insert(read);
            }
            std::vector<std::pair<std::string, bool>> queue;   // key, is a root
            for (const auto& read : info->reads) {
                for (const auto& key : content->roots(read)) queue.push_back({key, true});
            }
            std::set<std::string> visited;
            for (size_t i = 0; i < queue.size() && visited.size() < 5000; ++i) {
                const std::string key = queue[i].first;
                const std::set<std::string>& accepted = queue[i].second ? rootKinds : followKinds;
                if (!accepted.count(kindOf(key)) || !visited.insert(key).second) continue;
                const auto at = pinned->definitions.find(key);
                const std::string revision = at == pinned->definitions.end() ? std::string() : at->second;
                const ContentState state = content->state(key, revision);
                if (state == ContentState::Absent) continue;
                if (state == ContentState::Exact) {
                    if (content->dependencies) {
                        for (const auto& next : content->dependencies(key, revision)) queue.push_back({next, false});
                    }
                    continue;
                }
                if (!reported.insert({id, key}).second) continue;
                LockMismatch m;
                m.kind = LockMismatchKind::ContentUnavailable;
                m.key = key;
                m.operation = id;
                m.pinned = revision;
                m.message = id + " needs " + key +
                            (revision.empty() ? std::string() : " as this character was pinned to it (" + shortRevision(revision) + ")") + ", and " +
                            reasonFor(state) + ".";
                out.problems.push_back(m);
            }
        }
    }
    if (out.problems.empty()) return out;
    out.allowed = false;
    std::string revisions, contents;
    for (const auto& p : out.problems) {
        if (p.kind == LockMismatchKind::ContentUnavailable) {
            contents += (contents.empty() ? "" : " ") + p.message;
        } else {
            revisions +=
                (revisions.empty() ? "" : ", ") + p.key + (p.pinned.empty() ? std::string(" (not known to this version)") : " (revision " + p.pinned + ")");
        }
    }
    out.message = "This step is automatic and cannot run:";
    if (!revisions.empty()) out.message += " this character was resolved with " + revisions + ", which this version can no longer run.";
    if (!contents.empty()) out.message += " " + contents + " The installed version, where there is one, can be looked at but is never used in place of it.";
    out.message += " Nothing was changed, and the character's pinned versions were left as they are. You can still view the sheet and make the change by hand.";
    return out;
}

} // namespace grimoire
