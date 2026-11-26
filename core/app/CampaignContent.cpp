#include "core/app/CampaignContent.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <map>

namespace grimoire {

std::vector<std::string> packagesCarrying(const std::vector<InstalledPackage>& installed, const std::string& type, const std::string& id) {
    std::vector<std::string> out;
    for (const auto& pack : installed) {
        if (!pack.itemRefs.is_array()) continue;
        for (const auto& ref : pack.itemRefs) {
            if (ref.is_object() && textMember(ref, "type") == type && textMember(ref, "id") == id) {
                out.push_back(pack.id);
                break;
            }
        }
    }
    return out;
}

ContentPermission contentPermission(const Campaign& campaign, const std::vector<InstalledPackage>& installed, const std::string& type, const std::string& id,
                                    const std::string& characterId) {
    ContentPermission out;
    // the campaign's banned subclasses, in the room check's words (roomPolicyIssues), wherever the content comes from
    if (type == "subclass" && campaign.rules.is_object() && campaign.rules.contains("bannedSubclassIds") && campaign.rules["bannedSubclassIds"].is_array()) {
        for (const auto& banned : campaign.rules["bannedSubclassIds"]) {
            if (banned.is_string() && banned.get<std::string>() == id) {
                out.allowed = false;
                out.message = "\"" + campaign.name + "\": " + campaign.name + " does not allow this subclass";
                out.campaignIds = {campaign.id};
                return out;
            }
        }
    }
    const std::vector<std::string> carriers = packagesCarrying(installed, type, id);
    if (carriers.empty()) return out;   // not from a package: outside the policy
    const PackagePolicy policy = packagePolicyFromCampaignRules(campaign.rules);

    std::map<std::string, PackageInfo> known;
    for (const auto& pack : installed) {
        PackageInfo info;
        info.id = pack.id;
        info.name = pack.name;
        info.owner = pack.author;
        if (!pack.packageVersion.empty()) info.version = pack.packageVersion;
        known[pack.id] = info;
    }
    EvaluationContext context;
    context.installed = known;
    context.characterId = characterId;
    context.campaignRulesetId = campaign.lockedRulesetId;

    std::string firstReason;
    for (const auto& carrier : carriers) {
        const PackageDecision decision = evaluatePackage(policy, known.at(carrier), context);
        if (decision.selectable) return out;   // one permitted package is enough
        if (firstReason.empty()) firstReason = decision.message;
    }
    out.allowed = false;
    out.message = "\"" + campaign.name + "\": " + firstReason;
    out.campaignIds = {campaign.id};
    return out;
}

ContentPermission contentPermissionFor(const CampaignBook& book, const std::vector<InstalledPackage>& installed, const std::string& characterId,
                                       const std::string& type, const std::string& id) {
    ContentPermission out;
    for (const auto& campaign : book.campaigns) {
        if (std::find(campaign.party.begin(), campaign.party.end(), characterId) == campaign.party.end()) continue;
        const ContentPermission one = contentPermission(campaign, installed, type, id, characterId);
        if (one.allowed) continue;
        if (out.allowed) out = one;
        else out.campaignIds.push_back(campaign.id);
    }
    return out;
}

ContentPermission contentPermissionInCampaign(const CampaignBook& book, const std::vector<InstalledPackage>& installed, const std::string& campaignId,
                                              const std::string& type, const std::string& id) {
    const Campaign* campaign = book.find(campaignId);
    return campaign ? contentPermission(*campaign, installed, type, id, std::string()) : ContentPermission{};
}

void markCampaignRefusals(OrderedJson& choices, const ContentAsk& ask) {
    if (!choices.is_array()) return;
    for (auto& choice : choices) {
        if (!choice.is_object() || !choice.contains("options") || !choice["options"].is_array()) continue;
        const std::string mode = textMember(choice, "mode");
        const std::string type = mode == "spell" ? "spell" : mode == "subclass" ? "subclass" : mode == "pool" ? "feature" : mode == "pick" ? "item" : "";
        if (type.empty()) continue;
        for (auto& option : choice["options"]) {
            if (!option.is_object()) continue;
            std::vector<std::string> ids;
            if (type == "item" && option.contains("items") && option["items"].is_array()) {
                for (const auto& item : option["items"]) {
                    if (item.is_string()) ids.push_back(item.get<std::string>());
                    else if (item.is_object() && item.contains("id") && item["id"].is_string()) ids.push_back(item["id"].get<std::string>());
                }
            } else {
                ids.push_back(textMember(option, "id"));
            }
            for (const auto& id : ids) {
                const ContentPermission permission = ask(type, id);
                if (!permission.allowed) {
                    option["campaignRefusal"] = permission.message;
                    option["campaignIds"] = permission.campaignIds;
                    break;
                }
            }
        }
    }
}

std::string heldRecordName(const ItemCatalog& catalog, const std::string& rulesetId, const std::string& type, const std::string& id) {
    const OrderedJson* record = type == "spell"   ? catalog.findSpell(id, rulesetId)
                                : type == "item"  ? catalog.find(id)
                                : type == "class" ? catalog.findClass(id)
                                                  : nullptr;
    std::string name = record ? textMember(*record, "name") : catalog.nameOf(type, id);
    return name.empty() ? id : name;
}

OrderedJson roomPolicyIssues(const OrderedJson& characterEntity, const OrderedJson& roomPolicy, const std::vector<InstalledPackage>& installed) {
    OrderedJson issues = OrderedJson::array();
    if (!roomPolicy.is_object() || !characterEntity.is_object()) return issues;
    auto strings = [](const OrderedJson& list) {
        std::vector<std::string> out;
        if (list.is_array())
            for (const auto& v : list)
                if (v.is_string()) out.push_back(v.get<std::string>());
        return out;
    };
    const auto bannedPacks = strings(roomPolicy.value("bannedPackIds", OrderedJson::array()));
    const auto bannedSubclasses = strings(roomPolicy.value("bannedSubclassIds", OrderedJson::array()));
    const std::string campaign =
        roomPolicy.contains("name") && roomPolicy["name"].is_string() ? roomPolicy["name"].get<std::string>() : std::string("this campaign");
    auto packageName = [&](const std::string& id) {
        for (const auto& p : installed)
            if (p.id == id) return p.name.empty() ? id : p.name;
        return id;
    };
    auto check = [&](const std::string& type, const std::string& id) {
        if (id.empty()) return;
        if (type == "subclass" && std::find(bannedSubclasses.begin(), bannedSubclasses.end(), id) != bannedSubclasses.end()) {
            issues.push_back({{"type", type}, {"id", id}, {"why", campaign + " does not allow this subclass"}});
            return;
        }
        const auto carriers = packagesCarrying(installed, type, id);
        if (carriers.empty()) return;
        for (const auto& c : carriers)
            if (std::find(bannedPacks.begin(), bannedPacks.end(), c) == bannedPacks.end()) return;   // one allowed package is enough
        issues.push_back({{"type", type}, {"id", id}, {"why", "from " + packageName(carriers.front()) + ", which " + campaign + " does not allow"}});
    };
    const OrderedJson identity = characterEntity.value("identity", OrderedJson::object());
    auto text = [](const OrderedJson& j, const char* key) {
        return j.is_object() && j.contains(key) && j[key].is_string() ? j[key].get<std::string>() : std::string();
    };
    check("race", text(identity, "raceId"));
    check("subrace", text(identity, "subRaceId"));
    check("background", text(identity, "backgroundId"));
    if (identity.contains("classes") && identity["classes"].is_array()) {
        for (const auto& c : identity["classes"]) {
            check("class", text(c, "classId"));
            check("subclass", text(c, "subclassId"));
        }
    }
    const OrderedJson casting = characterEntity.value("spellcasting", OrderedJson::object());
    std::vector<std::string> spells;
    for (const char* key : {"cantrips", "known", "prepared"}) {
        for (const auto& id : strings(casting.is_object() ? casting.value(key, OrderedJson::array()) : OrderedJson::array())) {
            if (std::find(spells.begin(), spells.end(), id) == spells.end()) spells.push_back(id);
        }
    }
    for (const auto& id : spells) check("spell", id);
    const OrderedJson inventory = characterEntity.value("inventory", OrderedJson::object());
    std::vector<std::string> items;
    for (const char* key : {"equipped", "carried"}) {
        const OrderedJson list = inventory.is_object() ? inventory.value(key, OrderedJson::array()) : OrderedJson::array();
        if (!list.is_array()) continue;
        for (const auto& i : list) {
            const std::string id = text(i, "itemId");
            if (!id.empty() && std::find(items.begin(), items.end(), id) == items.end()) items.push_back(id);
        }
    }
    for (const auto& id : items) check("item", id);
    return issues;
}

void markCampaignRefusedFeats(OrderedJson& feats, const ContentAsk& ask) {
    if (!feats.is_array()) return;
    for (auto& feat : feats) {
        if (!feat.is_object()) continue;
        const ContentPermission permission = ask("feat", textMember(feat, "id"));
        if (!permission.allowed) feat["campaignRefusal"] = permission.message;
    }
}

} // namespace grimoire
