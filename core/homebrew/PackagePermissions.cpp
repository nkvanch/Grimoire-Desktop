#include "core/homebrew/PackagePermissions.h"

#include <algorithm>
#include <set>
#include <sstream>

namespace grimoire {

namespace {

std::vector<std::string> splitDots(const std::string& text) {
    std::vector<std::string> out;
    std::stringstream stream(text);
    std::string part;
    while (std::getline(stream, part, '.')) out.push_back(part);
    return out;
}

bool refMatches(const PackageRef& ref, const PackageInfo& package) {
    return ref.packageId == package.id && versionMatches(ref.versionConstraint, package.version);
}

bool listed(const std::vector<PackageRef>& refs, const PackageInfo& package) {
    return std::any_of(refs.begin(), refs.end(), [&](const PackageRef& r) { return refMatches(r, package); });
}

const char* modeName(PackageMode mode) {
    switch (mode) {
    case PackageMode::AllowAll: return "allow_all";
    case PackageMode::Allowlist: return "allowlist";
    case PackageMode::Blocklist: return "blocklist";
    case PackageMode::Approval: return "approval";
    case PackageMode::CoreOnly: return "core_only";
    }
    return "allow_all";
}

std::string stringIn(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return std::string();
    const auto it = o.find(key);
    return (it != o.end() && it->is_string()) ? it->get<std::string>() : std::string();
}

int64_t numberIn(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return 0;
    const auto it = o.find(key);
    return (it != o.end() && it->is_number()) ? it->get<int64_t>() : 0;
}

Result<std::vector<PackageRef>> refsIn(const OrderedJson& json, const char* key) {
    std::vector<PackageRef> out;
    if (!json.contains(key)) return out;
    if (!json[key].is_array()) return fail(ErrorCode::InvalidSchema, std::string(key) + " must be a list", std::string("/") + key);
    size_t index = 0;
    for (const auto& r : json[key]) {
        const std::string at = std::string("/") + key + "/" + std::to_string(index++);
        if (!r.is_object() || stringIn(r, "packageId").empty()) return fail(ErrorCode::InvalidSchema, "an entry needs a packageId", at);
        out.push_back({stringIn(r, "packageId"), stringIn(r, "versionConstraint")});
    }
    return out;
}

OrderedJson refsJson(const std::vector<PackageRef>& refs) {
    OrderedJson out = OrderedJson::array();
    for (const auto& r : refs) {
        OrderedJson entry = OrderedJson{{"packageId", r.packageId}};
        if (!r.versionConstraint.empty()) entry["versionConstraint"] = r.versionConstraint;
        out.push_back(entry);
    }
    return out;
}

PackageDecision decide(PackageState state, bool selectable, bool retained, std::string message, std::string dependencyId = std::string()) {
    PackageDecision d;
    d.state = state;
    d.selectable = selectable;
    d.retained = retained;
    d.message = std::move(message);
    d.dependencyId = std::move(dependencyId);
    return d;
}

PackageDecision evaluate(const PackagePolicy& policy, const PackageInfo& package, const EvaluationContext& context, std::set<std::string>& visiting) {
    const std::string who = package.name.empty() ? package.id : package.name;

    // can it run here at all: the ruleset it is written for, then what it needs
    if (!context.campaignRulesetId.empty() && !package.compatibleRulesets.empty() &&
        std::find(package.compatibleRulesets.begin(), package.compatibleRulesets.end(), context.campaignRulesetId) == package.compatibleRulesets.end()) {
        return decide(PackageState::IncompatibleRuleset, false, false, who + " is written for a different ruleset than this campaign.");
    }
    visiting.insert(package.id);
    for (const auto& dependency : package.dependencies) {
        const auto found = context.installed.find(dependency.packageId);
        if (found == context.installed.end() || !versionMatches(dependency.versionConstraint, found->second.version)) {
            return decide(PackageState::MissingDependency, false, false,
                          who + " needs " + dependency.packageId + (dependency.versionConstraint.empty() ? std::string() : " " + dependency.versionConstraint) +
                              ", which is not installed.",
                          dependency.packageId);
        }
        if (visiting.count(dependency.packageId)) continue;   // a loop of dependencies is not a missing package
        EvaluationContext asked = context;
        asked.alreadyHeld = false;
        const PackageDecision inner = evaluate(policy, found->second, asked, visiting);
        if (inner.state != PackageState::Permitted && inner.state != PackageState::Required) {
            return decide(PackageState::DependencyNotPermitted, false, false, who + " needs " + dependency.packageId + ", which this campaign does not permit.",
                          dependency.packageId);
        }
    }

    // then whether the campaign lets it in
    if (listed(policy.required, package)) return decide(PackageState::Required, true, true, who + " is required by this campaign.");

    PackageState state = PackageState::Permitted;
    std::string message = who + " is permitted in this campaign.";
    if (listed(policy.blocked, package)) {
        state = PackageState::Blocked;
        message = who + " is blocked in this campaign.";
    } else {
        switch (policy.mode) {
        case PackageMode::AllowAll:
        case PackageMode::Blocklist: break;
        case PackageMode::Allowlist:
            if (!listed(policy.allowed, package)) {
                state = PackageState::NotListed;
                message = who + " is not on this campaign's list of allowed packages.";
            }
            break;
        case PackageMode::CoreOnly:
            if (!listed(policy.core, package)) {
                state = PackageState::NotListed;
                message = "This campaign uses its core packages only, and " + who + " is not one of them.";
            }
            break;
        case PackageMode::Approval: {
            const ApprovalRecord* chosen = nullptr;
            // one for this character wins over one for the whole campaign
            for (const auto& record : policy.approvals) {
                if (record.packageId != package.id || record.version != package.version) continue;
                if (!context.characterId.empty() && record.characterId == context.characterId) {
                    chosen = &record;
                    break;
                }
                if (record.characterId.empty() && !chosen) chosen = &record;
            }
            if (!chosen) {
                state = PackageState::NeedsApproval;
                message = who + " needs the DM's approval before it can be used.";
            } else if (chosen->status == "approved") {
                state = PackageState::Permitted;
            } else if (chosen->status == "denied") {
                state = PackageState::Denied;
                message = "The DM did not approve " + who + ".";
            } else {
                state = PackageState::Pending;
                message = "The DM has not yet answered the request to use " + who + ".";
            }
            break;
        }
        }
    }
    if (state == PackageState::Permitted) return decide(state, true, true, message);
    // content already on a character stays there, flagged; nobody new can take it
    if (context.alreadyHeld) return decide(PackageState::Grandfathered, false, true, message + " This character keeps what it already has from it.");
    return decide(state, false, false, message);
}

} // namespace

bool versionMatches(const std::string& constraint, const std::string& version) {
    if (constraint.empty()) return true;
    if (constraint.find('x') == std::string::npos) return constraint == version;
    const std::vector<std::string> wanted = splitDots(constraint), have = splitDots(version);
    for (size_t i = 0; i < wanted.size(); ++i) {
        if (wanted[i] == "x") return true;
        if (i >= have.size() || wanted[i] != have[i]) return false;
    }
    return true;
}

PackageDecision evaluatePackage(const PackagePolicy& policy, const PackageInfo& package, const EvaluationContext& context) {
    std::set<std::string> visiting;
    return evaluate(policy, package, context, visiting);
}

void requestApproval(PackagePolicy& policy, const PackageInfo& package, const std::string& characterId, int64_t now) {
    for (const auto& record : policy.approvals) {
        if (record.packageId == package.id && record.version == package.version && record.characterId == characterId) return;
    }
    ApprovalRecord record;
    record.packageId = package.id;
    record.version = package.version;
    record.characterId = characterId;
    record.requestedAt = now;
    policy.approvals.push_back(record);
}

bool decideApproval(PackagePolicy& policy, const std::string& packageId, const std::string& version, const std::string& characterId, bool approve, int64_t now,
                    const std::string& note) {
    for (auto& record : policy.approvals) {
        if (record.packageId == packageId && record.version == version && record.characterId == characterId) {
            record.status = approve ? "approved" : "denied";
            record.decidedAt = now;
            record.note = note;
            return true;
        }
    }
    return false;
}

bool canDisable(const PackagePolicy& policy, const std::string& packageId) {
    return std::none_of(policy.required.begin(), policy.required.end(), [&](const PackageRef& r) { return r.packageId == packageId; });
}

std::vector<std::string> policyProblems(const PackagePolicy& policy, const std::map<std::string, PackageInfo>& installed) {
    std::vector<std::string> problems;
    for (const auto& required : policy.required) {
        const auto found = installed.find(required.packageId);
        if (found == installed.end() || !versionMatches(required.versionConstraint, found->second.version)) {
            problems.push_back("The required package " + required.packageId + " is not installed" +
                               (required.versionConstraint.empty() ? std::string() : " at " + required.versionConstraint) + ".");
        }
        for (const auto& blocked : policy.blocked) {
            if (blocked.packageId == required.packageId) problems.push_back("The package " + required.packageId + " is both required and blocked.");
        }
    }
    return problems;
}

Result<PackagePolicy> PackagePolicy::fromJson(const OrderedJson& json) {
    if (!json.is_object()) return fail(ErrorCode::InvalidSchema, "a package policy must be an object");
    PackagePolicy out;
    const std::string mode = stringIn(json, "mode");
    if (mode.empty() || mode == "allow_all") out.mode = PackageMode::AllowAll;
    else if (mode == "allowlist") out.mode = PackageMode::Allowlist;
    else if (mode == "blocklist") out.mode = PackageMode::Blocklist;
    else if (mode == "approval") out.mode = PackageMode::Approval;
    else if (mode == "core_only") out.mode = PackageMode::CoreOnly;
    else return fail(ErrorCode::InvalidSchema, "\"" + mode + "\" is not a package mode", "/mode");

    for (auto [key, target] : {std::pair<const char*, std::vector<PackageRef>*>{"required", &out.required},
                               {"core", &out.core},
                               {"allowed", &out.allowed},
                               {"blocked", &out.blocked}}) {
        auto refs = refsIn(json, key);
        if (!refs) return tl::unexpected<Error>(refs.error());
        *target = *refs;
    }
    if (json.contains("approvals")) {
        if (!json["approvals"].is_array()) return fail(ErrorCode::InvalidSchema, "approvals must be a list", "/approvals");
        for (const auto& a : json["approvals"]) {
            if (!a.is_object() || stringIn(a, "packageId").empty()) return fail(ErrorCode::InvalidSchema, "an approval needs a packageId", "/approvals");
            ApprovalRecord record;
            record.packageId = stringIn(a, "packageId");
            record.version = stringIn(a, "version");
            record.characterId = stringIn(a, "characterId");
            record.status = stringIn(a, "status").empty() ? std::string("pending") : stringIn(a, "status");
            record.requestedAt = numberIn(a, "requestedAt");
            record.decidedAt = numberIn(a, "decidedAt");
            record.note = stringIn(a, "note");
            out.approvals.push_back(record);
        }
    }
    static const std::set<std::string> known = {"mode", "required", "core", "allowed", "blocked", "approvals"};
    for (const auto& [key, value] : json.items()) {
        if (known.count(key)) continue;
        if (out.extra.is_null()) out.extra = OrderedJson::object();
        out.extra[key] = value;
    }
    return out;
}

OrderedJson PackagePolicy::toJson() const {
    OrderedJson out = OrderedJson::object();
    out["mode"] = modeName(mode);
    out["required"] = refsJson(required);
    out["core"] = refsJson(core);
    out["allowed"] = refsJson(allowed);
    out["blocked"] = refsJson(blocked);
    OrderedJson list = OrderedJson::array();
    for (const auto& a : approvals) {
        list.push_back(OrderedJson{{"packageId", a.packageId},
                                   {"version", a.version},
                                   {"characterId", a.characterId},
                                   {"status", a.status},
                                   {"requestedAt", a.requestedAt},
                                   {"decidedAt", a.decidedAt},
                                   {"note", a.note}});
    }
    out["approvals"] = list;
    if (extra.is_object()) {
        for (const auto& [key, value] : extra.items()) out[key] = value;
    }
    return out;
}

PackagePolicy packagePolicyFromCampaignRules(const OrderedJson& rules) {
    if (rules.is_object() && rules.contains("packagePolicy") && rules["packagePolicy"].is_object()) {
        if (auto own = PackagePolicy::fromJson(rules["packagePolicy"])) return *own;
    }
    PackagePolicy policy;
    if (!rules.is_object()) return policy;
    if (rules.contains("bannedPackIds") && rules["bannedPackIds"].is_array()) {
        for (const auto& id : rules["bannedPackIds"]) {
            if (id.is_string()) policy.blocked.push_back({id.get<std::string>(), std::string()});
        }
    }
    if (rules.contains("requiredPacks") && rules["requiredPacks"].is_array()) {
        for (const auto& p : rules["requiredPacks"]) {
            if (!stringIn(p, "id").empty()) policy.required.push_back({stringIn(p, "id"), std::string()});
        }
    }
    if (rules.contains("homebrewNeedsApproval") && rules["homebrewNeedsApproval"] == true) policy.mode = PackageMode::Approval;
    return policy;
}

void writePackagePolicyToCampaignRules(const PackagePolicy& policy, OrderedJson& rules) {
    if (!rules.is_object()) rules = OrderedJson::object();
    std::map<std::string, std::string> names;
    if (rules.contains("requiredPacks") && rules["requiredPacks"].is_array()) {
        for (const auto& p : rules["requiredPacks"]) names[stringIn(p, "id")] = stringIn(p, "name");
    }
    rules["packagePolicy"] = policy.toJson();
    OrderedJson banned = OrderedJson::array();
    for (const auto& b : policy.blocked) banned.push_back(b.packageId);
    rules["bannedPackIds"] = banned;
    OrderedJson required = OrderedJson::array();
    for (const auto& r : policy.required) {
        const auto name = names.find(r.packageId);
        required.push_back(OrderedJson{{"id", r.packageId}, {"name", name != names.end() && !name->second.empty() ? name->second : r.packageId}});
    }
    rules["requiredPacks"] = required;
    rules["homebrewNeedsApproval"] = policy.mode == PackageMode::Approval;
}

} // namespace grimoire
