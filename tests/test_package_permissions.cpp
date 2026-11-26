// MIG-025 (ADR-007, CMP-001 to CMP-003): which packages a campaign permits. Installing is not permitting; a policy decides, per package and version,
// and what a character already holds is never silently lost. The packages here are invented (a game called Starfall).
#include "core/homebrew/PackagePermissions.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {

PackageInfo pkg(const std::string& id, const std::string& version = "1.0.0", const std::string& provenance = "homebrew") {
    PackageInfo p;
    p.id = id;
    p.version = version;
    p.name = id;
    p.provenance = provenance;
    return p;
}

PackageRef ref(const std::string& id, const std::string& constraint = std::string()) { return PackageRef{id, constraint}; }

EvaluationContext installedWith(const std::vector<PackageInfo>& packages) {
    EvaluationContext c;
    for (const auto& p : packages) c.installed[p.id] = p;
    return c;
}

PackageState stateOf(const PackagePolicy& policy, const PackageInfo& p, const EvaluationContext& c) { return evaluatePackage(policy, p, c).state; }

} // namespace

// ── installing is not permitting ──────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a package that is installed is not thereby permitted in a campaign that lists its own", "[packages][permissions][mig025]") {
    const PackageInfo core = pkg("starfall-core", "1.0.0", "official");
    const PackageInfo fan = pkg("fan-ships");
    const EvaluationContext c = installedWith({core, fan});

    PackagePolicy allowlist;
    allowlist.mode = PackageMode::Allowlist;
    allowlist.allowed = {ref("starfall-core")};
    CHECK(stateOf(allowlist, core, c) == PackageState::Permitted);
    CHECK(stateOf(allowlist, fan, c) == PackageState::NotListed);
    CHECK_FALSE(evaluatePackage(allowlist, fan, c).selectable);
}

// ── the five modes ────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("allow-all and blocklist permit every compatible package except the ones blocked", "[packages][permissions][mig025]") {
    const PackageInfo a = pkg("a"), b = pkg("b");
    const EvaluationContext c = installedWith({a, b});
    for (PackageMode mode : {PackageMode::AllowAll, PackageMode::Blocklist}) {
        PackagePolicy policy;
        policy.mode = mode;
        policy.blocked = {ref("b")};
        CHECK(stateOf(policy, a, c) == PackageState::Permitted);
        CHECK(stateOf(policy, b, c) == PackageState::Blocked);
        CHECK_FALSE(evaluatePackage(policy, b, c).selectable);
    }
}

TEST_CASE("an allowlist permits only what it lists, and the required packages with it", "[packages][permissions][mig025]") {
    const PackageInfo core = pkg("core"), extra = pkg("extra"), other = pkg("other");
    const EvaluationContext c = installedWith({core, extra, other});
    PackagePolicy policy;
    policy.mode = PackageMode::Allowlist;
    policy.required = {ref("core")};
    policy.allowed = {ref("extra")};
    CHECK(stateOf(policy, core, c) == PackageState::Required);
    CHECK(stateOf(policy, extra, c) == PackageState::Permitted);
    CHECK(stateOf(policy, other, c) == PackageState::NotListed);
}

TEST_CASE("core-only permits the designated core packages and the required ones, nothing else", "[packages][permissions][mig025]") {
    const PackageInfo core = pkg("core"), req = pkg("req"), extra = pkg("extra");
    const EvaluationContext c = installedWith({core, req, extra});
    PackagePolicy policy;
    policy.mode = PackageMode::CoreOnly;
    policy.core = {ref("core")};
    policy.required = {ref("req")};
    policy.allowed = {ref("extra")};   // an allowlist entry means nothing in this mode
    CHECK(stateOf(policy, core, c) == PackageState::Permitted);
    CHECK(stateOf(policy, req, c) == PackageState::Required);
    CHECK(stateOf(policy, extra, c) == PackageState::NotListed);
}

TEST_CASE("under approval nothing is usable until the DM approves it, and a denial stays a denial", "[packages][permissions][mig025]") {
    const PackageInfo fan = pkg("fan-ships", "1.2.0");
    const EvaluationContext c = installedWith({fan});
    PackagePolicy policy;
    policy.mode = PackageMode::Approval;

    CHECK(stateOf(policy, fan, c) == PackageState::NeedsApproval);
    requestApproval(policy, fan, "", 1000);
    CHECK(stateOf(policy, fan, c) == PackageState::Pending);
    requestApproval(policy, fan, "", 2000);   // asking again adds nothing
    CHECK(policy.approvals.size() == 1);

    REQUIRE(decideApproval(policy, "fan-ships", "1.2.0", "", true, 3000, "fine"));
    CHECK(stateOf(policy, fan, c) == PackageState::Permitted);
    CHECK(policy.approvals[0].decidedAt == 3000);
    CHECK(policy.approvals[0].note == "fine");

    // an approval is for a version: the next one is asked about again
    const PackageInfo next = pkg("fan-ships", "1.3.0");
    EvaluationContext c2 = installedWith({next});
    CHECK(stateOf(policy, next, c2) == PackageState::NeedsApproval);

    REQUIRE(decideApproval(policy, "fan-ships", "1.2.0", "", false, 4000));
    CHECK(stateOf(policy, fan, c) == PackageState::Denied);
    CHECK_FALSE(decideApproval(policy, "nothing", "1.0.0", "", true, 5000));   // no such request
}

TEST_CASE("an approval can be for one character only", "[packages][permissions][mig025]") {
    const PackageInfo fan = pkg("fan-ships");
    PackagePolicy policy;
    policy.mode = PackageMode::Approval;
    requestApproval(policy, fan, "mira", 1000);
    REQUIRE(decideApproval(policy, "fan-ships", "1.0.0", "mira", true, 2000));

    EvaluationContext mira = installedWith({fan});
    mira.characterId = "mira";
    EvaluationContext rowan = installedWith({fan});
    rowan.characterId = "rowan";
    EvaluationContext table = installedWith({fan});   // the campaign in general
    CHECK(stateOf(policy, fan, mira) == PackageState::Permitted);
    CHECK(stateOf(policy, fan, rowan) == PackageState::NeedsApproval);
    CHECK(stateOf(policy, fan, table) == PackageState::NeedsApproval);
}

TEST_CASE("a campaign-wide approval covers every character", "[packages][permissions][mig025]") {
    const PackageInfo fan = pkg("fan-ships");
    PackagePolicy policy;
    policy.mode = PackageMode::Approval;
    requestApproval(policy, fan, "", 1000);
    REQUIRE(decideApproval(policy, "fan-ships", "1.0.0", "", true, 2000));
    EvaluationContext rowan = installedWith({fan});
    rowan.characterId = "rowan";
    CHECK(stateOf(policy, fan, rowan) == PackageState::Permitted);
}

// ── compatibility and dependencies ────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a package written for another ruleset is not usable in the campaign", "[packages][permissions][mig025]") {
    PackageInfo ship = pkg("ships");
    ship.compatibleRulesets = {"starfall-1"};
    PackagePolicy policy;
    EvaluationContext c = installedWith({ship});
    c.campaignRulesetId = "starfall-1";
    CHECK(stateOf(policy, ship, c) == PackageState::Permitted);
    c.campaignRulesetId = "other-game";
    CHECK(stateOf(policy, ship, c) == PackageState::IncompatibleRuleset);
    c.campaignRulesetId = "";   // not asked
    CHECK(stateOf(policy, ship, c) == PackageState::Permitted);
    PackageInfo anyRuleset = pkg("any");
    c.campaignRulesetId = "other-game";
    CHECK(stateOf(policy, anyRuleset, c) == PackageState::Permitted);   // it names none: any
}

TEST_CASE("a package needs its dependencies installed at an accepted version and themselves permitted", "[packages][permissions][mig025]") {
    PackageInfo expansion = pkg("expansion");
    expansion.dependencies = {{"base", "1.x"}};
    PackagePolicy policy;

    EvaluationContext none = installedWith({expansion});
    const PackageDecision missing = evaluatePackage(policy, expansion, none);
    CHECK(missing.state == PackageState::MissingDependency);
    CHECK(missing.dependencyId == "base");
    CHECK_FALSE(missing.selectable);

    EvaluationContext oldBase = installedWith({expansion, pkg("base", "2.0.0")});   // installed, but not at 1.x
    CHECK(stateOf(policy, expansion, oldBase) == PackageState::MissingDependency);

    EvaluationContext ok = installedWith({expansion, pkg("base", "1.4.0")});
    CHECK(stateOf(policy, expansion, ok) == PackageState::Permitted);

    policy.blocked = {ref("base")};   // installed and right, but this campaign blocks it
    const PackageDecision blockedBase = evaluatePackage(policy, expansion, ok);
    CHECK(blockedBase.state == PackageState::DependencyNotPermitted);
    CHECK(blockedBase.dependencyId == "base");
}

TEST_CASE("dependencies that loop do not hang the decision", "[packages][permissions][mig025]") {
    PackageInfo a = pkg("a"), b = pkg("b");
    a.dependencies = {{"b", ""}};
    b.dependencies = {{"a", ""}};
    PackagePolicy policy;
    const EvaluationContext c = installedWith({a, b});
    CHECK(stateOf(policy, a, c) == PackageState::Permitted);   // a cycle is not a missing package
}

// ── versions ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a version constraint is exact or a line", "[packages][permissions][mig025]") {
    CHECK(versionMatches("", "3.4.5"));
    CHECK(versionMatches("1.2.3", "1.2.3"));
    CHECK_FALSE(versionMatches("1.2.3", "1.2.4"));
    CHECK(versionMatches("1.x", "1.9.0"));
    CHECK_FALSE(versionMatches("1.x", "2.0.0"));
    CHECK(versionMatches("1.2.x", "1.2.7"));
    CHECK_FALSE(versionMatches("1.2.x", "1.3.0"));
}

TEST_CASE("a list entry can be only a line of a package's versions", "[packages][permissions][mig025]") {
    PackagePolicy policy;
    policy.mode = PackageMode::Allowlist;
    policy.allowed = {ref("ships", "1.x")};
    const PackageInfo v1 = pkg("ships", "1.5.0"), v2 = pkg("ships", "2.0.0");
    CHECK(stateOf(policy, v1, installedWith({v1})) == PackageState::Permitted);
    CHECK(stateOf(policy, v2, installedWith({v2})) == PackageState::NotListed);
}

// ── characters keep what they hold ────────────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("content a character already holds survives its package being no longer permitted", "[packages][permissions][mig025]") {
    const PackageInfo fan = pkg("fan-ships");
    PackagePolicy policy;
    policy.mode = PackageMode::Allowlist;   // it is not listed
    EvaluationContext holder = installedWith({fan});
    holder.alreadyHeld = true;
    const PackageDecision kept = evaluatePackage(policy, fan, holder);
    CHECK(kept.state == PackageState::Grandfathered);
    CHECK_FALSE(kept.selectable);   // nobody new can take it
    CHECK(kept.retained);           // the character that has it keeps it

    EvaluationContext newcomer = installedWith({fan});
    const PackageDecision refused = evaluatePackage(policy, fan, newcomer);
    CHECK(refused.state == PackageState::NotListed);
    CHECK_FALSE(refused.retained);
}

TEST_CASE("a held package that cannot run for a technical reason is not kept as if it could", "[packages][permissions][mig025]") {
    PackageInfo ship = pkg("ships");
    ship.compatibleRulesets = {"starfall-1"};
    EvaluationContext c = installedWith({ship});
    c.campaignRulesetId = "other-game";
    c.alreadyHeld = true;
    const PackageDecision d = evaluatePackage(PackagePolicy(), ship, c);
    CHECK(d.state == PackageState::IncompatibleRuleset);
    CHECK_FALSE(d.retained);
}

// ── required packages and a sound policy ──────────────────────────────────────────────────────────────────────────────────────

TEST_CASE("a required package cannot be disabled, and a policy that disables one is a problem", "[packages][permissions][mig025]") {
    PackagePolicy policy;
    policy.required = {ref("core")};
    CHECK_FALSE(canDisable(policy, "core"));
    CHECK(canDisable(policy, "other"));

    policy.blocked = {ref("core")};
    const auto problems = policyProblems(policy, {{"core", pkg("core")}});
    REQUIRE_FALSE(problems.empty());
    CHECK(problems[0].find("core") != std::string::npos);

    PackagePolicy missing;
    missing.required = {ref("not-installed")};
    const auto notThere = policyProblems(missing, {});
    REQUIRE_FALSE(notThere.empty());
    CHECK(notThere[0].find("not-installed") != std::string::npos);

    CHECK(policyProblems(PackagePolicy(), {}).empty());
}

TEST_CASE("a required package is permitted whatever the mode says", "[packages][permissions][mig025]") {
    const PackageInfo core = pkg("core");
    const EvaluationContext c = installedWith({core});
    for (PackageMode mode : {PackageMode::Allowlist, PackageMode::Approval, PackageMode::CoreOnly, PackageMode::Blocklist, PackageMode::AllowAll}) {
        PackagePolicy policy;
        policy.mode = mode;
        policy.required = {ref("core")};
        CHECK(stateOf(policy, core, c) == PackageState::Required);
    }
}

// ── the policy as stored, and its relation to what the live-session protocol already carries ──────────────────────────────────

TEST_CASE("a policy survives being written and read, and keeps members it does not know", "[packages][permissions][mig025]") {
    PackagePolicy policy;
    policy.mode = PackageMode::Approval;
    policy.required = {ref("core", "1.x")};
    policy.blocked = {ref("bad")};
    requestApproval(policy, pkg("fan"), "mira", 10);
    OrderedJson json = policy.toJson();
    json["someFutureMember"] = OrderedJson{{"a", 1}};

    auto read = PackagePolicy::fromJson(json);
    REQUIRE(read.has_value());
    CHECK(read->mode == PackageMode::Approval);
    CHECK(read->required.size() == 1);
    CHECK(read->required[0].versionConstraint == "1.x");
    CHECK(read->approvals.size() == 1);
    CHECK(read->toJson()["someFutureMember"]["a"] == 1);

    CHECK_FALSE(PackagePolicy::fromJson(OrderedJson::parse(R"({"mode": "everything"})")).has_value());
    CHECK_FALSE(PackagePolicy::fromJson(OrderedJson::parse("[1]")).has_value());
}

TEST_CASE("the campaign policy the live protocol carries is read as a package policy and written back", "[packages][permissions][mig025]") {
    OrderedJson rules = OrderedJson::parse(R"({
        "bannedPackIds": ["bad-pack"], "requiredPacks": [{"id": "core", "name": "Core Rules"}],
        "homebrewNeedsApproval": true, "freeEditAllowed": false, "bannedSubclassIds": ["x"] })");
    PackagePolicy policy = packagePolicyFromCampaignRules(rules);
    CHECK(policy.mode == PackageMode::Approval);          // homebrew needs the DM's approval
    REQUIRE(policy.blocked.size() == 1);
    CHECK(policy.blocked[0].packageId == "bad-pack");
    REQUIRE(policy.required.size() == 1);
    CHECK(policy.required[0].packageId == "core");

    // a change made to the policy is written to both: the new member and the fields the phone app reads
    policy.mode = PackageMode::Allowlist;
    policy.blocked.push_back(ref("worse"));
    writePackagePolicyToCampaignRules(policy, rules);
    CHECK(rules["homebrewNeedsApproval"] == false);
    CHECK(rules["bannedPackIds"] == OrderedJson::parse(R"(["bad-pack", "worse"])"));
    CHECK(rules["requiredPacks"][0]["id"] == "core");
    CHECK(rules["requiredPacks"][0]["name"] == "Core Rules");   // the name it had is kept
    CHECK(rules["freeEditAllowed"] == false);                   // fields it does not own are untouched
    CHECK(rules["bannedSubclassIds"][0] == "x");
    // and the new member wins when it is there
    CHECK(packagePolicyFromCampaignRules(rules).mode == PackageMode::Allowlist);
}

TEST_CASE("a campaign with no package settings permits everything compatible", "[packages][permissions][mig025]") {
    const PackagePolicy policy = packagePolicyFromCampaignRules(OrderedJson::object());
    CHECK(policy.mode == PackageMode::AllowAll);
    CHECK(policy.blocked.empty());
    CHECK(policy.required.empty());
}
