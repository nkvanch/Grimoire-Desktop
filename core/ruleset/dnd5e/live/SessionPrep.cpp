#include "core/ruleset/dnd5e/live/SessionPrep.h"
#include "core/io/JsonMembers.h"

#include <algorithm>

namespace grimoire {

namespace {
constexpr const char* kFormat = "grimoire-session-prep";
constexpr int kVersion = 1;
constexpr const char* kBoxLabel = "grimoire-prep-v1";
}   // namespace

OrderedJson buildSessionPrep(const DmSide& side, const OrderedJson& campaign, const OrderedJson& liveFight,
                             const std::map<std::string, OrderedJson>& categories) {
    OrderedJson out = OrderedJson::object();
    auto memberOf = [&](const char* key, OrderedJson fallback) { return campaign.is_object() && campaign.contains(key) ? campaign[key] : fallback; };
    for (const std::string& part : side.prepParts) {
        if (part == "preparedFights") out[part] = memberOf("encounters", OrderedJson::array());
        else if (part == "quests") out[part] = memberOf("quests", OrderedJson::array());
        else if (part == "sessionLog") out[part] = memberOf("sessionLog", OrderedJson::array());
        else if (part == "notes") out[part] = memberOf("notes", "");
        else if (part == "liveFight") {
            if (!liveFight.is_null()) out[part] = liveFight;
        } else if (const auto it = categories.find(part); it != categories.end()) {
            out[part] = it->second;
        }
    }
    return out;
}

OrderedJson PrepEnvelope::toJson() const {
    return OrderedJson{{"format", kFormat},
                       {"version", kVersion},
                       {"campaignId", campaignId},
                       {"campaignName", campaignName},
                       {"rulesetId", rulesetId},
                       {"rulesetRevision", rulesetRevision},
                       {"payloadFormat", payloadFormat},
                       {"revision", revision},
                       {"view", view},
                       {"from", {{"deviceId", fromDeviceId}, {"nickname", fromNickname}}},
                       {"madeAt", madeAt},
                       {"payload", payload}};
}

Result<PrepEnvelope> PrepEnvelope::fromJson(const OrderedJson& json) {
    if (!json.is_object() || textMember(json, "format") != kFormat) return fail(ErrorCode::InvalidSchema, "this is not a session prep");
    if (!json.contains("version") || !json["version"].is_number_integer() || json["version"].get<int>() > kVersion)
        return fail(ErrorCode::InvalidSchema, "this session prep was made by a newer app", "/version");
    PrepEnvelope out;
    out.campaignId = textMember(json, "campaignId");
    out.campaignName = textMember(json, "campaignName");
    out.rulesetId = textMember(json, "rulesetId");
    out.rulesetRevision = textMember(json, "rulesetRevision");
    if (out.campaignId.empty()) return fail(ErrorCode::InvalidSchema, "a session prep names its campaign", "/campaignId");
    if (out.rulesetId.empty()) return fail(ErrorCode::InvalidSchema, "a session prep names its ruleset", "/rulesetId");
    if (!json.contains("payloadFormat") || !json["payloadFormat"].is_number_integer())
        return fail(ErrorCode::InvalidSchema, "a session prep names its payload format", "/payloadFormat");
    out.payloadFormat = json["payloadFormat"].get<int>();
    if (!json.contains("revision") || !json["revision"].is_number_integer() || json["revision"].get<int64_t>() < 1)
        return fail(ErrorCode::InvalidSchema, "a session prep's revision is a whole number from 1", "/revision");
    out.revision = json["revision"].get<int64_t>();
    out.view = textMember(json, "view");
    if (out.view != "full" && out.view != "blocked") return fail(ErrorCode::InvalidSchema, "a session prep's view is full or blocked", "/view");
    const OrderedJson* from = objectMember(json, "from");
    if (from) {
        out.fromDeviceId = textMember(*from, "deviceId");
        out.fromNickname = textMember(*from, "nickname");
    }
    out.madeAt = static_cast<int64_t>(numberMember(json, "madeAt", 0));
    const OrderedJson* payload = objectMember(json, "payload");
    if (!payload) return fail(ErrorCode::InvalidSchema, "a session prep carries its payload", "/payload");
    out.payload = *payload;
    return out;
}

KeepOutcome keepPrep(std::vector<KeptPrep>& kept, const PrepEnvelope& envelope, const std::string& senderKey) {
    bool campaignKept = false;
    for (auto& entry : kept) {
        if (entry.envelope.campaignId != envelope.campaignId) continue;
        campaignKept = true;
        if (entry.senderKey != senderKey || senderKey.empty()) continue;
        if (envelope.revision <= entry.envelope.revision) return KeepOutcome::IgnoredOlder;
        entry.envelope = envelope;
        return KeepOutcome::Replaced;
    }
    kept.push_back({envelope, senderKey});
    return campaignKept ? KeepOutcome::KeptBeside : KeepOutcome::Added;
}

OrderedJson keptPrepsToJson(const std::vector<KeptPrep>& kept) {
    OrderedJson out = OrderedJson::array();
    for (const auto& entry : kept) out.push_back({{"senderKey", entry.senderKey}, {"envelope", entry.envelope.toJson()}});
    return out;
}

std::vector<KeptPrep> keptPrepsFromJson(const OrderedJson& json) {
    std::vector<KeptPrep> out;
    if (!json.is_array()) return out;
    for (const auto& entry : json) {
        const OrderedJson* envelope = objectMember(entry, "envelope");
        if (!envelope) continue;
        auto parsed = PrepEnvelope::fromJson(*envelope);
        if (parsed) out.push_back({std::move(*parsed), textMember(entry, "senderKey")});
    }
    return out;
}

std::string whyNotOpen(const PrepEnvelope& envelope, const RulesetCatalog& rulesets) {
    const RulesetDeclaration* ruleset = rulesets.find(envelope.rulesetId);
    if (!ruleset) return "This session prep is for " + envelope.rulesetId + ", which this app does not have.";
    if (envelope.payloadFormat > kDmSidePayloadFormat)
        return "This session prep is in a newer format (" + std::to_string(envelope.payloadFormat) + ") than this app reads (" +
               std::to_string(kDmSidePayloadFormat) + "). Update the app to open it.";
    if (!ruleset->dmSide) return ruleset->label + " has no DM side in this app, so its session prep cannot be opened.";
    for (const auto& [part, value] : envelope.payload.items())
        if (std::find(ruleset->dmSide->prepParts.begin(), ruleset->dmSide->prepParts.end(), part) == ruleset->dmSide->prepParts.end()) return kUnreadablePrep;
    return std::string();
}

std::string sealPrepToDevice(const std::string& text, const sealed::Key32& devicePublicKey, const sealed::KeyPair& sendingDevice) {
    return sealed::sealBox(kBoxLabel, text, devicePublicKey, sendingDevice);
}

std::optional<sealed::OpenedBox> openPrepFromDevice(const std::string& box, const sealed::Key32& deviceSecret) {
    return sealed::openBox(kBoxLabel, box, deviceSecret);
}

}   // namespace grimoire
