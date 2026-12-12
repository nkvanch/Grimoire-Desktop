#include "core/ruleset/dnd5e/live/RoomReplica.h"
#include "core/io/JsonMembers.h"

#include <algorithm>
#include <cctype>

namespace grimoire {

namespace {

bool isProof(const OrderedJson& j) {
    if (!j.is_string()) return false;
    const std::string& s = j.get_ref<const std::string&>();
    return s.size() == 64 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isxdigit(c) != 0; });
}

// an object of strings, each passing `ok`; false when it is anything else
template <typename Ok> bool readStrings(const OrderedJson& j, std::map<std::string, std::string>& out, Ok ok) {
    if (!j.is_object()) return false;
    for (auto it = j.begin(); it != j.end(); ++it) {
        if (!ok(*it)) return false;
        out[it.key()] = it->get<std::string>();
    }
    return true;
}

OrderedJson writeStrings(const std::map<std::string, std::string>& m) {
    OrderedJson out = OrderedJson::object();
    for (const auto& [k, v] : m) out[k] = v;
    return out;
}

}   // namespace

OrderedJson replicaToJson(const RoomReplica& r) {
    OrderedJson out = OrderedJson::object();
    out["state"] = r.state;
    out["tokenProofs"] = writeStrings(r.tokenProofs);
    out["deviceIds"] = writeStrings(r.deviceIds);
    out["entryOrder"] = r.entryOrder;
    OrderedJson seq = OrderedJson::object();
    for (const auto& [k, n] : r.nextSeq) seq[k] = n;
    out["nextSeq"] = seq;
    OrderedJson answered = OrderedJson::object();
    for (const auto& [k, list] : r.answered) answered[k] = list;
    out["answered"] = answered;
    out["revision"] = r.revision;
    return out;
}

std::optional<RoomReplica> replicaFromJson(const OrderedJson& j) {
    if (!j.is_object()) return std::nullopt;
    RoomReplica r;
    if (!j.contains("state") || !j["state"].is_object()) return std::nullopt;
    r.state = j["state"];
    if (!readStrings(j.value("tokenProofs", OrderedJson()), r.tokenProofs, isProof)) return std::nullopt;
    const auto nonEmpty = [](const OrderedJson& v) { return v.is_string() && !v.get_ref<const std::string&>().empty(); };
    if (!readStrings(j.value("deviceIds", OrderedJson()), r.deviceIds, nonEmpty)) return std::nullopt;
    const OrderedJson order = j.value("entryOrder", OrderedJson());
    if (!order.is_array()) return std::nullopt;
    for (const auto& id : order) {
        if (!nonEmpty(id)) return std::nullopt;
        r.entryOrder.push_back(id.get<std::string>());
    }
    const OrderedJson seq = j.value("nextSeq", OrderedJson());
    if (!seq.is_object()) return std::nullopt;
    for (auto it = seq.begin(); it != seq.end(); ++it) {
        if (!it->is_number_integer() || it->get<int64_t>() < 1 || it->get<int64_t>() > 2000000000) return std::nullopt;
        r.nextSeq[it.key()] = it->get<int>();
    }
    const OrderedJson answered = j.value("answered", OrderedJson());
    if (!answered.is_object()) return std::nullopt;
    for (auto it = answered.begin(); it != answered.end(); ++it) {
        if (!it->is_array()) return std::nullopt;
        for (const auto& a : *it) {
            if (!a.is_object() || !nonEmpty(a.value("opId", OrderedJson())) || !nonEmpty(a.value("status", OrderedJson()))) return std::nullopt;
            r.answered[it.key()].push_back(a);
        }
    }
    if (!j.contains("revision") || !j["revision"].is_number_integer()) return std::nullopt;
    r.revision = j["revision"].get<int64_t>();
    return r;
}

namespace {
std::string announcementMessage(const std::string& sessionId, const std::string& participantId, const std::string& address, int port,
                                const std::string& roomPublicKey) {
    const std::string nl = "\n";
    return "grimoire-cohost-v2" + nl + sessionId + nl + participantId + nl + address + nl + std::to_string(port) + nl + roomPublicKey;
}
}   // namespace

OrderedJson signedCohostAnnouncement(const sealed::RoomKey& room, const std::string& sessionId, const std::string& participantId, const std::string& address,
                                     int port, const std::string& roomPublicKey) {
    const sealed::Signature signature = sealed::signWithRoom(room, announcementMessage(sessionId, participantId, address, port, roomPublicKey));
    return OrderedJson{
        {"type", "cohost"},   {"format", 1},  {"sessionId", sessionId},         {"participantId", participantId},
        {"address", address}, {"port", port}, {"roomPublicKey", roomPublicKey}, {"signature", sealed::base64Encode(signature.data(), signature.size())}};
}

namespace {
bool holds(const OrderedJson& participant, const char* capability) {
    const OrderedJson caps = participant.is_object() ? participant.value("capabilities", OrderedJson::array()) : OrderedJson::array();
    return caps.is_array() && std::find(caps.begin(), caps.end(), OrderedJson(capability)) != caps.end();
}
const OrderedJson& participantsOf(const OrderedJson& view) {
    static const OrderedJson none = OrderedJson::object();
    return view.is_object() && view.contains("participants") && view["participants"].is_object() ? view["participants"] : none;
}
}   // namespace

std::string trustedRestoreHost(const OrderedJson& viewBefore, const std::string& announcedCohost) {
    const OrderedJson& ps = participantsOf(viewBefore);
    return !announcedCohost.empty() && ps.contains(announcedCohost) && holds(ps[announcedCohost], "dm") ? announcedCohost : std::string();
}

bool restoreGoesToDm(const OrderedJson& viewNow, const std::string& selfId, const std::string& trustedHostId) {
    std::string host;
    for (const auto& [id, p] : participantsOf(viewNow).items()) {
        if (!holds(p, "host")) continue;
        if (!host.empty()) return false;   // more than one host: not a room to trust
        host = id;
    }
    // a guest is never its own host: a view that says so is forged (selfId is kept to say so plainly)
    return !trustedHostId.empty() && host == trustedHostId && host != selfId;
}

bool peekShowsRoom(const OrderedJson& peekAnswer, const std::string& sessionId) {
    return !sessionId.empty() && textMember(peekAnswer, "type") == "peek_result" && textMember(peekAnswer, "sessionId") == sessionId &&
           !flagMember(peekAnswer, "ended", false);
}

bool checkCohostAnnouncement(const sealed::Key32& roomPublicKey, const std::string& sessionId, const OrderedJson& a) {
    if (!a.is_object() || sessionId.empty() || textMember(a, "sessionId") != sessionId) return false;
    const std::string pid = textMember(a, "participantId"), address = textMember(a, "address"), key = textMember(a, "roomPublicKey"),
                      sig = textMember(a, "signature");
    for (const std::string* field : {&pid, &address})
        if (field->empty() || field->find('\n') != std::string::npos) return false;
    if (!sealed::key32FromBase64(key) || !a.contains("port") || !a["port"].is_number_integer()) return false;
    const int port = a["port"].get<int>();
    if (port < 1 || port > 65535) return false;
    const auto bytes = sealed::base64Decode(sig);
    if (!bytes || bytes->size() != 64) return false;
    sealed::Signature signature;
    std::copy(bytes->begin(), bytes->end(), signature.begin());
    return sealed::checkRoomSignature(roomPublicKey, signature, announcementMessage(sessionId, pid, address, port, key));
}

}   // namespace grimoire
