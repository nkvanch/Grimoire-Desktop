#include "core/ruleset/dnd5e/live/SessionPeerClient.h"
#include "core/ruleset/dnd5e/live/ProtocolWords.h"
#include "core/ruleset/dnd5e/live/RoomReducer.h"
#include "core/io/JsonMembers.h"
#include "core/io/JsonParse.h"

#include <algorithm>
#include <random>
#include <stdexcept>

namespace grimoire {

namespace {

OrderedJson object() { return OrderedJson::object(); }
OrderedJson array() { return OrderedJson::array(); }
bool isObj(const OrderedJson& j) { return j.is_object(); }
bool has(const OrderedJson& o, const char* key) { return o.is_object() && o.contains(key); }
std::string text(const OrderedJson& j) { return j.is_string() ? j.get<std::string>() : std::string(); }

} // namespace

SessionPeerClient::SessionPeerClient(Config config) : config_(std::move(config)), token_(config_.token) {
    std::random_device source;
    static const char* digits = "0123456789abcdef";
    for (int i = 0; i < 10; ++i) copyId_ += digits[source() % 16];
}

void SessionPeerClient::connecting() {
    status_ = Status::Connecting;
    resyncRequested_ = false;
    bufferedEvents_.clear();
    stage_ = Stage::Plain;   // a new connection settles its own channel
    ephemeral_.reset();
    channel_.reset();
    roomKey_.clear();
    broken_ = false;
    keyChanged_ = false;
    lastError_.clear();   // what the room says is about this connection
}

std::string SessionPeerClient::openingFrame() {
    if (!config_.sealed) return helloFrame();
    ephemeral_ = sealed::freshKeyPair();
    stage_ = Stage::AwaitingSecure;
    return OrderedJson{{"type", "secure_hello"}, {"publicKey", sealed::base64Encode(ephemeral_->publicKey.data(), ephemeral_->publicKey.size())}}.dump();
}

std::string SessionPeerClient::wire(const std::string& frame) {
    if (broken_ || stage_ == Stage::AwaitingSecure) return {};
    // an action goes out only once the room has welcomed this app, not between the hello and the welcome: it is kept and sent again at the welcome (every action not yet
    // answered is), after the app knows where the room's numbering stands
    if (status_ != Status::Connected) {
        try {
            if (textMember(parseJson(frame), "type") == "op") return {};
        } catch (const std::exception&) {}
    }
    return stage_ == Stage::Sealed && channel_ ? channel_->seal(frame) : frame;
}

std::vector<std::string> SessionPeerClient::fail(const std::string& why) {
    lastError_ = why;
    broken_ = true;
    return {};
}

// the room answered the secure_hello: check who signed it, and that it is the room this app remembers, then settle the keys and send the real hello, sealed
std::vector<std::string> SessionPeerClient::finishHandshake(const OrderedJson& welcome) {
    const auto roomPublic = memberOrNull(welcome, "publicKey").is_string() ? sealed::key32FromBase64(welcome["publicKey"].get<std::string>()) : std::nullopt;
    const auto hostKey = memberOrNull(welcome, "hostKey").is_string() ? sealed::key32FromBase64(welcome["hostKey"].get<std::string>()) : std::nullopt;
    const auto signatureBytes = memberOrNull(welcome, "signature").is_string() ? sealed::base64Decode(welcome["signature"].get<std::string>()) : std::nullopt;
    if (!roomPublic || !hostKey || !signatureBytes || signatureBytes->size() != 64 || !ephemeral_)
        return fail("The room's reply to a protected connection was not understood, so the connection was dropped.");
    sealed::Signature signature;
    std::copy(signatureBytes->begin(), signatureBytes->end(), signature.begin());
    if (!sealed::checkHandshake(*hostKey, signature, ephemeral_->publicKey, *roomPublic))
        return fail("The room's reply to a protected connection was not signed by the room's key, so the connection was dropped.");
    const std::string keyText = sealed::base64Encode(hostKey->data(), hostKey->size());
    if (config_.knownRoomKey && !config_.knownRoomKey->empty() && *config_.knownRoomKey != keyText) {
        keyChanged_ = true;
        return fail("This room's key has changed since you last joined it. That happens when the host starts a new room, and it is also what it looks like "
                    "when someone else answers in the host's place. Join only if you expect it.");
    }
    const auto keys = sealed::deriveKeys(ephemeral_->secret, *roomPublic, ephemeral_->publicKey, *roomPublic);
    if (!keys) return fail("The room's reply to a protected connection was not valid, so the connection was dropped.");
    channel_.emplace(sealed::Channel::Side::Client, *keys);
    roomKey_ = keyText;
    stage_ = Stage::Sealed;
    ephemeral_.reset();
    if (config_.peekOnly) return {OrderedJson{{"type", "peek"}}.dump()};
    return {helloFrame()};   // the caller sends it through wire(), which seals it
}

// the room does not read secure_hello (the phone app's host, or a room with the transport off): join plain, unless this room is remembered as one that sealed
std::vector<std::string> SessionPeerClient::fallBackToPlain() {
    if (config_.knownRoomKey && !config_.knownRoomKey->empty()) return fail("This room used to be protected and is not now. Join only if you expect that.");
    if (config_.peekOnly) return fail("This room does not offer a protected connection.");
    if (!config_.allowPlain) return fail("This room does not offer a protected connection, and you chose to join only protected rooms.");
    stage_ = Stage::Plain;
    ephemeral_.reset();
    return {helloFrame()};
}

std::string SessionPeerClient::helloFrame() const {
    OrderedJson caps = array();
    for (const auto& c : config_.requestedCapabilities) caps.push_back(c);
    OrderedJson msg = object();
    msg["type"] = "hello";
    msg["participantId"] = config_.participantId;
    msg["token"] = token_ ? OrderedJson(*token_) : OrderedJson(nullptr);
    msg["nickname"] = config_.nickname;
    msg["requestedCapabilities"] = caps;
    msg["characterId"] = config_.characterId ? OrderedJson(*config_.characterId) : OrderedJson(nullptr);
    msg["lastRevision"] = revision_;
    // only to a room whose key is known and over the sealed channel, and made for that room alone: never in a plain hello, and never one a room could use in another
    if (stage_ == Stage::Sealed && config_.resumeSecret.size() >= 16) {
        if (const auto roomKey = sealed::key32FromBase64(roomKey_)) msg["resumeKey"] = sealed::deriveResumeKey(config_.resumeSecret, *roomKey);
    }
    msg["packets"] = announcedPackets();   // which packet formats this app reads; a room that has no such idea ignores it
    if (!config_.deviceId.empty()) msg["deviceId"] = config_.deviceId;
    if (!config_.devicePublicKey.empty()) msg["devicePublicKey"] = config_.devicePublicKey;
    return msg.dump();
}

std::string SessionPeerClient::resyncFrame() const { return OrderedJson{{"type", "resync"}}.dump(); }

std::string SessionPeerClient::buildOp(const OrderedJson& body) {
    const int seq = ++opCounter_;
    OrderedJson op = object();
    op["opId"] = config_.participantId + ":" + std::to_string(seq);
    op["seq"] = seq;
    op["body"] = body;
    unacked_[text(op["opId"])] = op;   // the whole op, not just the body -- replay must resend the exact original seq
    if (!sessionId_.empty() && config_.keepOpCounter) config_.keepOpCounter(sessionId_, opCounter_);
    return OrderedJson{{"type", "op"}, {"op", op}}.dump();
}

// This copy of the app has just been welcomed by a room it may have been in before: the room remembers the operations it answered, by number, so an app that started
// counting from 1 again (it was left and joined again, or closed and opened again) would have its new actions taken for old ones and dropped. The number it had reached,
// kept between runs, is where it goes on from; actions taken before this welcome were never sent, so they are numbered after it.
void SessionPeerClient::renumberPendingFrom(int floor) {
    if (floor <= 0) return;   // a room this app has not sent to before: its numbers are free
    std::vector<OrderedJson> pending;
    for (const auto& [opId, op] : unacked_) pending.push_back(op);
    std::sort(pending.begin(), pending.end(), [](const OrderedJson& a, const OrderedJson& b) { return intMember(a, "seq", 0) < intMember(b, "seq", 0); });
    unacked_.clear();
    opCounter_ = floor;
    for (OrderedJson op : pending) {
        const int seq = ++opCounter_;
        op["seq"] = seq;
        op["opId"] = config_.participantId + ":" + std::to_string(seq);
        unacked_[text(op["opId"])] = op;
    }
}

std::string SessionPeerClient::respondFrame(const std::string& requestId, const std::string& decision, const OrderedJson& modified, bool acknowledgeStale) {
    OrderedJson body = object();
    body["kind"] = protocol::op::kPlayerRespond;
    body["requestId"] = requestId;
    body["decision"] = decision;
    body["currentRevision"] = characterRevision_;
    if (decision == "modify" && !modified.is_null()) body["modified"] = modified;
    if (acknowledgeStale) body["acknowledgeStale"] = true;
    return buildOp(body);
}

// An id this app gives a thing it makes (a suggestion): with a part chosen at random for this copy of the app, so that no two copies, and no two runs, ever make the same.
// A counter alone started again with every copy, and a suggestion made after rejoining a room was refused as the one made before.
std::string SessionPeerClient::nextId(const std::string& prefix) {
    return prefix + "_" + config_.participantId + "_" + copyId_ + "_" + std::to_string(++domainIdCounter_);
}

std::string SessionPeerClient::setPersonaFrame(bool enabled, const std::string& name, int hp, int maxHp, int ac) {
    OrderedJson body = object();
    body["kind"] = protocol::op::kPlayerSetPersona;
    body["persona"] = OrderedJson{{"enabled", enabled}, {"name", name}, {"hp", hp}, {"maxHp", maxHp}, {"ac", ac}};
    return buildOp(body);
}

std::string SessionPeerClient::suggestRuleFrame(const std::string& rule, const std::string& proposedValue, const std::string& note) {
    OrderedJson body = object();
    body["kind"] = protocol::op::kPlayerSuggestRule;
    body["suggestionId"] = nextId("sug");
    body["rule"] = rule;
    body["proposedValue"] = proposedValue;
    body["note"] = note;
    return buildOp(body);
}

std::string SessionPeerClient::respondRewardFrame(const std::string& rewardId, const std::string& decision, const std::string& note) {
    OrderedJson body = object();
    body["kind"] = protocol::op::kPlayerRespondReward;
    body["rewardId"] = rewardId;
    body["decision"] = decision;
    if (!note.empty()) body["note"] = note;
    return buildOp(body);
}

std::string SessionPeerClient::reportCharacterFrame(const OrderedJson& summary, const OrderedJson& vitals, const std::string& rulesetId,
                                                    const OrderedJson& notAllowed) {
    ++characterRevision_;
    OrderedJson body = object();
    body["kind"] = protocol::op::kPlayerReportCharacter;
    body["characterId"] = config_.characterId ? OrderedJson(*config_.characterId) : OrderedJson(nullptr);
    body["revision"] = characterRevision_;
    body["summary"] = summary;
    if (!vitals.is_null()) body["vitals"] = vitals;
    if (!rulesetId.empty()) body["rulesetId"] = rulesetId;
    if (!notAllowed.is_null()) body["notAllowed"] = notAllowed;
    return buildOp(body);
}

void SessionPeerClient::adoptView(const OrderedJson& newView) {
    view_ = newView.is_object() ? newView : OrderedJson::object();   // everything that reads the view reads members of an object
    revision_ = memberOrNull(view_, "revision").is_number_integer() ? view_["revision"].get<int>() : revision_;
    // The room counts this participant's character reports and refuses one numbered below its count. A new copy of the app starts counting from nothing, so it
    // takes the room's count from the view, or its first reports would all be refused as older than what the room holds.
    const OrderedJson& mine = memberOrNull(memberOrNull(view_, "characters"), config_.participantId.c_str());
    if (memberOrNull(mine, "revision").is_number_integer()) characterRevision_ = std::max(characterRevision_, mine["revision"].get<int>());
    status_ = Status::Connected;
    resyncRequested_ = false;
    // a gap that was waiting on a resync is moot now: the fresh view already reflects everything up to this revision
    bufferedEvents_.clear();
}

// What a room sends is another machine's data. A frame whose shape is not what the code below reads (a view that is a list, a member of the wrong kind) ends
// the connection with a reason, and never throws into the caller.
std::vector<std::string> SessionPeerClient::onFrame(const std::string& frame) {
    try {
        return handleFrame(frame);
    } catch (const std::exception&) {
        return fail("The room sent something this app could not read, so the connection was dropped.");
    }
}

std::vector<std::string> SessionPeerClient::handleFrame(const std::string& frame) {
    OrderedJson msg;
    try {
        msg = parseJson(frame);
    } catch (const std::exception&) {
        lastError_ = "Could not understand what the room sent.";
        return {};
    }
    if (!isObj(msg)) return {};
    std::string type = text(memberOrNull(msg, "type"));

    // the sealed transport (LIVE-SEC-003): a sealed connection carries only sealed packets, each opened here; one that does not open, or a plain one, ends it
    if (broken_) return {};
    if (stage_ == Stage::Sealed) {
        if (type != "sealed" || !channel_)
            return fail("The room sent a packet that was not protected on a protected connection, so the connection was dropped.");
        const auto inner = channel_->open(msg);
        if (!inner) return fail("A packet from the room did not verify, so the connection was dropped.");
        try {
            msg = parseJson(*inner);
        } catch (const std::exception&) {
            return fail("A packet from the room could not be read, so the connection was dropped.");
        }
        if (!isObj(msg)) return {};
        type = text(memberOrNull(msg, "type"));
    } else if (stage_ == Stage::AwaitingSecure) {
        if (type == "secure_welcome") return finishHandshake(msg);
        if (type == "error") return fallBackToPlain();
        return {};   // nothing else is expected before the room answers
    }

    if (type == "welcome" || type == "snapshot") {
        if (type == "welcome" && memberOrNull(msg, "token").is_string()) token_ = msg["token"].get<std::string>();
        if (type == "welcome") roomPackets_ = readPacketFormats(msg).value_or(PacketFormats());
        if (type == "welcome" && !welcomed_) {
            welcomed_ = true;
            sessionId_ = text(memberOrNull(msg, "sessionId"));
            // The room says which number it takes next from this participant (a room that reads packets does). That is the truth: the number this app kept can be
            // ahead of it (an action built while the connection was down and gone with the last run), and the room would then wait for the missing one for good.
            const OrderedJson& roomNext = memberOrNull(msg, "nextSeq");
            if (roomNext.is_number_integer() && roomNext.get<int>() >= 1) renumberPendingFrom(roomNext.get<int>() - 1);
            else if (!sessionId_.empty() && config_.keptOpCounter) renumberPendingFrom(config_.keptOpCounter(sessionId_));
            if (!sessionId_.empty() && config_.keepOpCounter) config_.keepOpCounter(sessionId_, opCounter_);
        }
        adoptView(memberOrNull(msg, "view"));
        forgetReplicaUnlessCohost();
        if (type != "welcome") return {};
        // replay every op that never got a result, in the order they were originally sent -- mirrors peer.ts's own
        // behaviour right after a fresh welcome (a new connection, possibly after a reconnect). Each op keeps its
        // own original seq (assigned once, in buildOp); map key order is by opId string, not seq, so this sorts
        // explicitly rather than trusting it.
        std::vector<OrderedJson> ordered;
        for (const auto& [opId, op] : unacked_) ordered.push_back(op);
        std::sort(ordered.begin(), ordered.end(), [](const OrderedJson& a, const OrderedJson& b) { return intMember(a, "seq", 0) < intMember(b, "seq", 0); });
        std::vector<std::string> replays;
        for (const auto& op : ordered) replays.push_back(OrderedJson{{"type", "op"}, {"op", op}}.dump());
        return replays;
    }
    if (type == "result") {
        const OrderedJson& result = memberOrNull(msg, "result");
        const std::string opId = text(memberOrNull(result, "opId"));
        if (!opId.empty()) {
            const auto waiting = unacked_.find(opId);
            const int seq = waiting != unacked_.end() ? intMember(waiting->second, "seq", 0) : 0;
            // only what the room applied: one it refused had no effect to keep, and sent again to a new room it could be taken after all
            if (waiting != unacked_.end() && text(memberOrNull(result, "status")) == protocol::answer::kApplied) {
                recentlyAnswered_.push_back(waiting->second);
                if (recentlyAnswered_.size() > 20) recentlyAnswered_.erase(recentlyAnswered_.begin());
            }
            unacked_.erase(opId);
            outcomes_[opId] =
                OpOutcome{text(memberOrNull(result, "status")), text(memberOrNull(result, "reason")), memberOrNull(result, "duplicate") == true, seq};
        }
        return {};
    }
    if (type == "error") {
        // the room cannot be joined by this app at all (its packets, or its protection): trying again would only be refused again
        if (text(memberOrNull(msg, "code")) == "unsupported-packet") return fail(text(memberOrNull(msg, "message")));
        lastError_ = text(memberOrNull(msg, "message"));
        return {};
    }
    if (type == "replica") {   // only ever on a sealed connection; a malformed one is ignored and the one before kept
        if (stage_ != Stage::Sealed || intMember(msg, "format", 0) != kReplicaFormat) return {};
        if (auto r = replicaFromJson(memberOrNull(msg, "replica"))) replica_ = std::move(*r);
        forgetReplicaUnlessCohost();
        return {};
    }
    if (type == "cohost") {   // where to go if the host goes: only sealed, and only what the room signed
        if (stage_ != Stage::Sealed || intMember(msg, "format", 0) != 1) return {};
        if (memberOrNull(msg, "participantId").is_null()) {
            announcement_.reset();
            return {};
        }
        const auto key = sealed::key32FromBase64(roomKey_);
        if (key && checkCohostAnnouncement(*key, sessionId_, msg)) announcement_ = msg;   // signed by this room, for this session
        return {};
    }
    // the room asks this device to prove it is the campaign's DM device: only on a sealed connection, only for the room it verified, else nothing is said
    if (type == "dm_challenge") {
        if (stage_ != Stage::Sealed || intMember(msg, "format", 0) != 1 || !config_.answerDmChallenge || roomPackets_.highestOf("dm_answer") < 1) return {};
        const auto nonce = config_.answerDmChallenge(text(memberOrNull(msg, "box")), roomKey_);
        if (!nonce) return {};
        return {OrderedJson{{"type", "dm_answer"}, {"format", 1}, {"nonce", *nonce}}.dump()};
    }
    if (type == "prep") {   // a session prep sealed to this device: kept sealed for the app to open with the device's secret
        if (text(memberOrNull(msg, "sealed")).empty()) return {};
        if (receivedPreps_.size() >= 8) receivedPreps_.erase(receivedPreps_.begin());
        receivedPreps_.push_back({text(memberOrNull(msg, "from")), text(memberOrNull(msg, "sealed"))});
        return {};
    }
    if (type == "peek_result") {   // an answer to a look counts only through the seal
        if (config_.peekOnly && stage_ == Stage::Sealed) peekAnswer_ = msg;
        return {};
    }
    if (type != "event") return {};

    const OrderedJson& eventRevision = memberOrNull(msg, "revision");
    if (!eventRevision.is_number_integer()) return {};
    const int revision = eventRevision.get<int>();
    const OrderedJson& event = memberOrNull(msg, "event");   // {revision,at,actorId,body,audit} wrapper, or null (an invisible tick)

    if (revision <= revision_) return {};   // already applied, or stale
    if (revision > revision_ + 1) {
        bufferedEvents_[revision] = event;
        if (resyncRequested_) return {};
        resyncRequested_ = true;
        return {resyncFrame()};
    }

    revision_ = revision;
    if (!event.is_null()) applyRoomEvent(view_, event);   // the room's own reducer, the one the host runs
    // drain whatever is now contiguous
    while (true) {
        auto it = bufferedEvents_.find(revision_ + 1);
        if (it == bufferedEvents_.end()) break;
        revision_ = it->first;
        if (!it->second.is_null()) applyRoomEvent(view_, it->second);
        bufferedEvents_.erase(it);
    }
    if (bufferedEvents_.empty()) resyncRequested_ = false;
    if (view_.is_object()) view_["revision"] = revision_;
    forgetReplicaUnlessCohost();
    return {};
}

std::optional<std::pair<std::string, int>> SessionPeerClient::followCohost() {
    if (!announcement_) return std::nullopt;
    const OrderedJson a = *announcement_;
    announcement_.reset();
    config_.knownRoomKey = textMember(a, "roomPublicKey");   // vouched for by the room this app trusted: no "key changed" stop
    for (const auto& op : recentlyAnswered_) unacked_[textMember(op, "opId")] = op;   // sent again at the welcome, in order
    recentlyAnswered_.clear();
    return std::make_pair(textMember(a, "address"), intMember(a, "port", 0));
}

void SessionPeerClient::forgetReplicaUnlessCohost() {
    if (!replica_) return;
    const OrderedJson& caps = memberOrNull(memberOrNull(memberOrNull(view_, "participants"), config_.participantId.c_str()), "capabilities");
    if (!caps.is_array() || std::find(caps.begin(), caps.end(), OrderedJson(protocol::role::kCohost)) == caps.end()) replica_.reset();
}

std::vector<SessionPeerClient::ReceivedPrep> SessionPeerClient::drainReceivedPreps() {
    std::vector<ReceivedPrep> out;
    out.swap(receivedPreps_);
    return out;
}

std::vector<std::pair<std::string, OrderedJson>> SessionPeerClient::drainAcceptedRequests() {
    std::vector<std::pair<std::string, OrderedJson>> out;
    if (!view_["requests"].is_object()) return out;
    for (auto it = view_["requests"].begin(); it != view_["requests"].end(); ++it) {
        const OrderedJson& r = it.value();
        if (text(memberOrNull(r, "targetId")) != config_.participantId) continue;
        const std::string status = text(memberOrNull(r, "status"));
        if (status != "ACCEPTED" && status != "MODIFIED") continue;
        if (memberOrNull(r, "finalApplied").is_null()) continue;
        const std::string id = it.key();
        if (std::find(drainedRequestIds_.begin(), drainedRequestIds_.end(), id) != drainedRequestIds_.end()) continue;
        drainedRequestIds_.push_back(id);
        out.emplace_back(id, r["finalApplied"]);
    }
    return out;
}

void SessionPeerClient::closed() { status_ = Status::Disconnected; }

}   // namespace grimoire
