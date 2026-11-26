#pragma once

#include "core/io/CharacterDocument.h"
#include "core/schema/Result.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace grimoire {

// Which packages a campaign permits (ADR-007, CMP-001 to CMP-003). Installing a package never authorizes it in a campaign; there are three
// states, installed, then campaign-permitted, then selected or approved for a character. This file is the contract and its decision function; only the add item, spell and feat actions
// consult it so far (core/app/CampaignContent). The prose contract is docs/architecture/CAMPAIGN_PACKAGE_PERMISSIONS.md.

// What a package says about itself (provenance, CNT-07). "official" and "homebrew" are provenance; they are not how access is decided.
struct PackageDependency {
    std::string packageId;
    std::string versionConstraint;   // "" = any, "1.2.3" = exactly, "1.x" or "1.2.x" = that line
};

struct PackageInfo {
    std::string id;
    std::string version = "1.0.0";
    std::string name;
    std::string owner;   // who published it
    std::string provenance;   // "official" | "homebrew" | "third_party": information only
    std::vector<std::string> categories;   // the kinds of content it carries
    std::vector<PackageDependency> dependencies;
    std::vector<std::string> compatibleRulesets;   // empty = any
};

// One entry of a policy list: a package, optionally only a line of its versions.
struct PackageRef {
    std::string packageId;
    std::string versionConstraint;
};

struct ApprovalRecord {
    std::string packageId;
    std::string version;
    std::string characterId;   // "" = for the whole campaign
    std::string status = "pending";   // "pending" | "approved" | "denied"
    int64_t requestedAt = 0;
    int64_t decidedAt = 0;
    std::string note;
};

enum class PackageMode {
    AllowAll,
    Allowlist,
    Blocklist,
    Approval,
    CoreOnly,
};

struct PackagePolicy {
    PackageMode mode = PackageMode::AllowAll;
    std::vector<PackageRef> required;   // always permitted, cannot be disabled
    std::vector<PackageRef> core;   // the campaign's designated core packages (CoreOnly)
    std::vector<PackageRef> allowed;   // Allowlist
    std::vector<PackageRef> blocked;   // AllowAll and Blocklist: permitted unless listed here
    std::vector<ApprovalRecord> approvals;   // Approval
    OrderedJson extra = nullptr;   // members this version does not know, kept and written back

    static Result<PackagePolicy> fromJson(const OrderedJson& json);
    OrderedJson toJson() const;
};

// Why a package can or cannot be used in a campaign.
enum class PackageState {
    Permitted,   // the policy lets it in
    Required,   // the campaign requires it; it cannot be disabled
    Grandfathered,   // no longer permitted, but a character already holds content from it: it stays on that character, flagged, and nobody new can take it
    NotListed,   // an allowlist or core-only campaign that does not list it
    Blocked,   // on the block list
    NeedsApproval,   // an approval campaign, nobody has asked
    Pending,   // asked, undecided
    Denied,   // asked and refused
    IncompatibleRuleset,   // written for another ruleset
    MissingDependency,   // a package it needs is not installed, or not at an accepted version
    DependencyNotPermitted   // a package it needs is installed but the campaign does not permit it
};

struct PackageDecision {
    PackageState state = PackageState::NotListed;
    bool selectable = false;   // a character may newly take content from it
    bool retained = false;   // content a character already holds from it keeps working
    std::string message;   // one line for the person
    std::string dependencyId;   // the package that is the reason, for the two dependency states
};

struct EvaluationContext {
    std::string campaignRulesetId;   // "" = not checked
    std::map<std::string, PackageInfo> installed;   // by id: what is installed here
    std::string characterId;   // whose selection is asked ("" = the campaign in general)
    bool alreadyHeld = false;   // the character already holds content from this package
};

// The decision for one package under a policy. Pure: it reads, it changes nothing.
PackageDecision evaluatePackage(const PackagePolicy& policy, const PackageInfo& package, const EvaluationContext& context);

// A player asks to use a package under an approval policy. Asking twice for the same package, version and character adds nothing.
void requestApproval(PackagePolicy& policy, const PackageInfo& package, const std::string& characterId, int64_t now);
// The DM answers a request (`characterId` "" answers the campaign-wide one). False when there is no such request.
bool decideApproval(PackagePolicy& policy, const std::string& packageId, const std::string& version, const std::string& characterId, bool approve, int64_t now,
                    const std::string& note = std::string());

// A required package cannot be disabled (taken off an allowlist, added to the block list).
bool canDisable(const PackagePolicy& policy, const std::string& packageId);

// What is wrong with a policy given what is installed: a required package that is not installed, a package both required and blocked.
std::vector<std::string> policyProblems(const PackagePolicy& policy, const std::map<std::string, PackageInfo>& installed);

// Whether `version` is accepted by a constraint ("" any, "1.2.3" exactly, "1.x" or "1.2.x").
bool versionMatches(const std::string& constraint, const std::string& version);

// The campaign policy the live-session protocol already carries (bannedPackIds, requiredPacks, homebrewNeedsApproval), read as a package
// policy, and written back, so the two stay in step. The wire fields are unchanged; the new policy rides in the same blob under `packagePolicy`.
PackagePolicy packagePolicyFromCampaignRules(const OrderedJson& campaignRules);
void writePackagePolicyToCampaignRules(const PackagePolicy& policy, OrderedJson& campaignRules);

}   // namespace grimoire
