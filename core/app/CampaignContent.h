#pragma once

#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/homebrew/PackagePermissions.h"
#include "core/ruleset/dnd5e/content/Items.h"

#include <functional>
#include <string>
#include <vector>

namespace grimoire {

// Whether a character may newly take a piece of content under a campaign's package policy (ADR-007, CMP-001, CMP-003; MIG-025). The campaign's policy is
// the one in its rules (`packagePolicyFromCampaignRules`); the content belongs to the installed packages that list it. Content no installed package
// carries (what ships, and what the person made themselves) is outside the policy. A piece carried by several packages is allowed when any of them is.
// A subclass in the campaign's rules.bannedSubclassIds is not allowed wherever it comes from, in roomPolicyIssues' words.
// Content a character already holds is never touched by this: it keeps working and is flagged by whoever shows it. Since the person's decision of
// 2026-11-25 nothing is refused on this account either: content a campaign does not allow is shown as such, can still be taken, and each campaign
// that does not allow it is told (its session log).
struct ContentPermission {
    bool allowed = true;
    std::string message;                    // one line for the person, when not allowed (the first campaign's)
    std::vector<std::string> campaignIds;   // every campaign that does not allow it, in the book's order
};

// The ids of the installed packages that list this record.
std::vector<std::string> packagesCarrying(const std::vector<InstalledPackage>& installed, const std::string& type, const std::string& id);

ContentPermission contentPermission(const Campaign& campaign, const std::vector<InstalledPackage>& installed, const std::string& type, const std::string& id,
                                    const std::string& characterId);

// The same for a character who may be in several campaigns: not allowed when any campaign they are in does not allow it. The first reason is the
// message; every such campaign is named.
ContentPermission contentPermissionFor(const CampaignBook& book, const std::vector<InstalledPackage>& installed, const std::string& characterId,
                                       const std::string& type, const std::string& id);
// The same for a character being made for a campaign and not yet in its party: the campaign named directly. An unknown campaign allows everything.
ContentPermission contentPermissionInCampaign(const CampaignBook& book, const std::vector<InstalledPackage>& installed, const std::string& campaignId,
                                              const std::string& type, const std::string& id);
using ContentAsk = std::function<ContentPermission(const std::string& type, const std::string& id)>;
// Marks each option of described choices (describePendingChoices' shape) that `ask` does not allow: option["campaignRefusal"] = the message, and
// option["campaignIds"] = the campaigns to tell when it is taken.
// An option's record type follows its choice's mode: "spell" -> spell, "subclass" -> subclass, "pool" -> feature, "pick" -> the items it gives
// (its "items" ids, or its own id). Other modes are not records and are left alone.
void markCampaignRefusals(OrderedJson& choices, const ContentAsk& ask);
// The same for a list of feats (describeFeats' shape): feat["campaignRefusal"].
void markCampaignRefusedFeats(OrderedJson& feats, const ContentAsk& ask);
// What a character holds that a room's campaign rules (the dm.select_campaign policy: bannedPackIds, bannedSubclassIds) do not allow:
// [{type, id, why}], in the order: species, background, classes and subclasses, spells, items. A record is outside the rules when every installed
// package carrying it is banned (content no package carries is never named). Told to the player when joining, never refused (ADR-007: held content keeps working).
OrderedJson roomPolicyIssues(const OrderedJson& characterEntity, const OrderedJson& roomPolicy, const std::vector<InstalledPackage>& installed);
// The name a held record (one of roomPolicyIssues' rows) of a character of `rulesetId` goes by in `catalog`; its id when the catalog does not know it.
std::string heldRecordName(const ItemCatalog& catalog, const std::string& rulesetId, const std::string& type, const std::string& id);

}   // namespace grimoire
