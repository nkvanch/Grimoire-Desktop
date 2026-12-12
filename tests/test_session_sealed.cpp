// The sealed transport between a room and a joining app (LIVE-SEC-003), frames passed between them as a socket would pass them: nothing typed by anyone, a room that
// does not seal still joined, a room that requires it refusing what is not sealed, and a connection that is changed, repeated, replaced or answered in the room's place
// ending.
#include "core/ruleset/dnd5e/live/DmChallenge.h"
#include "core/ruleset/dnd5e/live/SealedTransport.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/ruleset/dnd5e/live/SessionPeerClient.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>

using namespace grimoire;

namespace {

// a connection between one room and one joining app, with what crossed it kept
struct Link {
    SessionHost& host;
    SessionPeerClient& peer;
    std::string conn;
    std::vector<std::string> toRoom, toPeer;
    bool closedByRoom = false;
    std::function<std::string(const std::string&)> beforeWire;   // changes what the app sends, before it is sealed (an older app's hello)

    void sendToRoom(const std::string& wireFrame) {
        toRoom.push_back(wireFrame);
        deliver(host.receive(conn, wireFrame));
    }
    void deliver(const std::vector<Outbound>& outs) {
        for (const auto& out : outs) {
            if (out.conn != conn) continue;
            if (out.close) {
                closedByRoom = true;
                continue;
            }
            toPeer.push_back(out.frame);
            for (const auto& reply : peer.onFrame(out.frame)) sendToRoom(peer.wire(beforeWire ? beforeWire(reply) : reply));
        }
    }
    void start() {
        peer.connecting();
        sendToRoom(peer.openingFrame());
    }
    bool anyFrameHolds(const std::string& text) const {
        for (const auto* list : {&toRoom, &toPeer}) {
            for (const auto& f : *list) {
                if (f.find(text) != std::string::npos) return true;
            }
        }
        return false;
    }
};

SessionHost roomOf(const std::string& sealedMode, std::function<void(SessionHost::Options&)> adjust = nullptr) {
    SessionHost::Options o;
    o.sessionId = "s";
    o.sealed = SessionHost::sealingNamed(sealedMode).value();   // a word that is not a mode fails the case here
    if (adjust) adjust(o);
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table", {"dm"});
    return host;
}

SessionPeerClient::Config config(const char* id, bool sealed, std::optional<std::string> knownKey = std::nullopt) {
    SessionPeerClient::Config c{id, "Quillfeather the Patient", {"player"}, std::nullopt};
    c.sealed = sealed;
    c.knownRoomKey = std::move(knownKey);
    return c;
}

std::string typeOf(const std::string& frame) { return nlohmann::json::parse(frame).value("type", ""); }

}   // namespace

TEST_CASE("a peer and a room settle a sealed channel with nothing typed, and everything after the first two packets is sealed",
          "[session][sealed][req-LIVE-SEC-003]") {
    SessionHost host = roomOf("optional");
    SessionPeerClient peer(config("p1", true));
    Link link{host, peer, "c1"};
    link.start();
    REQUIRE(peer.status() == SessionPeerClient::Status::Connected);
    CHECK(peer.sealedChannel());
    CHECK(host.unprotectedCount() == 0);
    CHECK(peer.roomKey() == host.roomPublicKey());

    REQUIRE(link.toRoom.size() >= 2);
    CHECK(typeOf(link.toRoom[0]) == "secure_hello");
    CHECK(typeOf(link.toPeer[0]) == "secure_welcome");
    for (size_t i = 1; i < link.toRoom.size(); ++i)
        CHECK(typeOf(link.toRoom[i]) == "sealed");   // the hello, the token and the player's name never crossed in the clear
    for (size_t i = 1; i < link.toPeer.size(); ++i) CHECK(typeOf(link.toPeer[i]) == "sealed");   // nor the welcome, the room, or what the DM does

    // the room works as it always did, through the seal: the DM changes the room, the player acts, both are told
    link.deliver(host.localOp("host", OrderedJson{{"kind", "dm.activate_encounter"},
                                                  {"encounter", OrderedJson{{"id", "e1"}, {"name", "Ambush"}, {"combatants", OrderedJson::array()}}}}));
    CHECK(peer.view()["encounters"].contains("e1"));
    link.sendToRoom(peer.wire(peer.buildOp(
        OrderedJson{{"kind", "player.suggest_rule"}, {"suggestionId", "suggestion-xyzzy-7"}, {"rule", "r"}, {"proposedValue", "v"}, {"note", "n"}})));
    CHECK(host.state()["ruleSuggestions"].contains("suggestion-xyzzy-7"));

    REQUIRE(peer.token().has_value());
    CHECK_FALSE(link.anyFrameHolds(*peer.token()));   // the token the room gave it was not seen on the wire
    CHECK_FALSE(link.anyFrameHolds("Quillfeather"));   // long enough that base64 cannot hold it by chance
    CHECK_FALSE(link.anyFrameHolds("Ambush"));
    CHECK_FALSE(link.anyFrameHolds("suggestion-xyzzy-7"));
    CHECK_FALSE(link.closedByRoom);
}

TEST_CASE("a room that seals still lets in a peer that does not, as the phone app does today, and counts it as not protected",
          "[session][sealed][req-LIVE-SEC-003]") {
    SessionHost host = roomOf("optional");
    SessionPeerClient phone(config("phone", false));
    Link plain{host, phone, "c1"};
    plain.start();
    CHECK(phone.status() == SessionPeerClient::Status::Connected);
    CHECK_FALSE(phone.sealedChannel());
    CHECK(typeOf(plain.toRoom[0]) == "hello");   // as it always was
    CHECK(host.unprotectedCount() == 1);

    SessionPeerClient sealedPeer(config("p2", true));
    Link protectedLink{host, sealedPeer, "c2"};
    protectedLink.start();
    CHECK(sealedPeer.sealedChannel());
    CHECK(host.unprotectedCount() == 1);   // still just the one that is not

    // and a peer with no table at all, the phone app's own hello, is let in
    SessionHost phoneHost = roomOf("optional");
    const auto legacy = phoneHost.receive(
        "x", R"({"type":"hello","participantId":"old","token":null,"nickname":"Old","requestedCapabilities":["player"],"characterId":null,"lastRevision":0})");
    bool welcomed = false;
    for (const auto& o : legacy) welcomed = welcomed || (!o.frame.empty() && typeOf(o.frame) == "welcome");
    CHECK(welcomed);
}

TEST_CASE(
    "a room that requires the sealed transport turns away a connection that is not sealed, naming the packet and not an app version, and takes one that is",
    "[session][sealed][req-LIVE-SEC-003]") {
    SessionHost host = roomOf("required");
    // the phone app's hello: it announces nothing, so it reads no sealed packets
    const auto legacy = host.receive(
        "old",
        R"({"type":"hello","participantId":"old","token":null,"nickname":"Old","requestedCapabilities":["player"],"characterId":null,"lastRevision":0})");
    nlohmann::json error;
    bool closed = false;
    for (const auto& o : legacy) {
        if (o.close) closed = true;
        else if (typeOf(o.frame) == "error") error = nlohmann::json::parse(o.frame);
    }
    CHECK(closed);
    CHECK(error["code"] == "unsupported-packet");
    CHECK(error["packet"] == "sealed");
    CHECK(error["has"] == 0);
    CHECK(error["message"].get<std::string>().find("\"sealed\" packets") != std::string::npos);
    CHECK(error["message"].get<std::string>().find("version of Grimoire") == std::string::npos);

    // an app that can seal but chose not to is told the room only takes protected connections
    SessionPeerClient plainChoice(config("p1", false));
    Link plain{host, plainChoice, "c1"};
    plain.start();
    CHECK(plainChoice.status() != SessionPeerClient::Status::Connected);
    CHECK(plain.closedByRoom);
    CHECK(plainChoice.lastError().find("only accepts protected connections") != std::string::npos);
    CHECK(host.participants().size() == 1);   // only the host: nobody was added by either

    SessionPeerClient sealedPeer(config("p2", true));
    Link ok{host, sealedPeer, "c2"};
    ok.start();
    CHECK(sealedPeer.status() == SessionPeerClient::Status::Connected);
    CHECK(sealedPeer.sealedChannel());
}

TEST_CASE("a room with the transport off answers a secure_hello as the phone app's host does, and a peer falls back to plain unless the room used to seal",
          "[session][sealed][req-LIVE-SEC-003]") {
    SessionHost host = roomOf("off");
    SessionPeerClient peer(config("p1", true));
    Link link{host, peer, "c1"};
    link.start();
    CHECK(peer.status() == SessionPeerClient::Status::Connected);   // joined, plain
    CHECK_FALSE(peer.sealedChannel());
    CHECK(host.unprotectedCount() == 1);
    CHECK(typeOf(link.toRoom[0]) == "secure_hello");
    CHECK(typeOf(link.toRoom[1]) == "hello");

    // a room that is remembered as having sealed, and now does not: not joined quietly
    SessionPeerClient remembered(config("p2", true, host.roomPublicKey()));
    Link again{host, remembered, "c2"};
    again.start();
    CHECK(remembered.broken());
    CHECK(remembered.status() != SessionPeerClient::Status::Connected);
    CHECK(remembered.lastError().find("used to be protected") != std::string::npos);

    // a room that is off does not announce the sealed packets
    const auto peeked = host.receive("look", R"({"type":"peek","packets":{"peek_result":2}})");
    const auto reply = nlohmann::json::parse(peeked.front().frame);
    CHECK_FALSE(reply["packets"].contains("sealed"));
    CHECK(reply["sealed"] == "off");
}

TEST_CASE("a sealed connection ends when a plain packet is sent on it, or one that was changed or repeated", "[session][sealed][req-LIVE-SEC-003]") {
    const auto closedAfter = [](const std::function<std::string(Link&)>& inject) {
        SessionHost host = roomOf("optional");
        SessionPeerClient peer(config("p1", true));
        Link link{host, peer, "c1"};
        link.start();
        REQUIRE(peer.sealedChannel());
        const std::string bad = inject(link);
        bool closed = false, saidAnything = false;
        for (const auto& o : host.receive("c1", bad)) {
            if (o.conn != "c1") continue;
            if (o.close) closed = true;
            else saidAnything = true;
        }
        return closed && !saidAnything;   // dropped, and nothing in the clear
    };
    CHECK(closedAfter([](Link&) { return std::string(R"({"type":"resync"})"); }));   // a plain packet
    CHECK(closedAfter([](Link& l) {   // a packet that was changed
        nlohmann::json p = nlohmann::json::parse(l.peer.wire(l.peer.resyncFrame()));
        std::string c = p["c"];
        c[2] = c[2] == 'A' ? 'B' : 'A';
        p["c"] = c;
        return p.dump();
    }));
    CHECK(closedAfter([](Link& l) { return l.toRoom.back(); }));   // the last packet again: a repeat
    CHECK(closedAfter([](Link& l) {   // a packet skipped
        l.peer.wire(l.peer.resyncFrame());
        return l.peer.wire(l.peer.resyncFrame());
    }));
}

TEST_CASE("a room keeps its key with the room, and an app that remembers it notices a different room, or an answer from someone else",
          "[session][sealed][req-LIVE-SEC-003]") {
    SessionHost room = roomOf("optional");
    const std::string key = room.roomPublicKey();
    CHECK(key.size() == 44);   // 32 bytes in base64
    // the same room, brought back from what was kept, has the same key; another room has another
    SessionHost::Options again;
    again.sessionId = "s";
    again.restoreFrom = room.toPersisted();
    CHECK(SessionHost(std::move(again)).roomPublicKey() == key);
    SessionHost other = roomOf("optional");
    CHECK(other.roomPublicKey() != key);

    // an app that remembers the key joins the same room, and refuses a room with another key, saying why and sending nothing of itself
    SessionPeerClient knows(config("p1", true, key));
    Link same{room, knows, "c1"};
    same.start();
    CHECK(knows.status() == SessionPeerClient::Status::Connected);

    SessionPeerClient wary(config("p2", true, key));
    Link changed{other, wary, "c1"};
    changed.start();
    CHECK(wary.keyChanged());
    CHECK(wary.broken());
    CHECK(wary.status() != SessionPeerClient::Status::Connected);
    CHECK(wary.lastError().find("key has changed") != std::string::npos);
    CHECK_FALSE(changed.anyFrameHolds("participantId"));   // it never sent its hello, so no identity and no token went to the room that answered

    // the room's answer made for one connection is no answer to another: replayed, its signature does not fit
    SessionPeerClient first(config("p3", true));
    Link link{room, first, "c3"};
    link.start();
    const std::string recorded = link.toPeer[0];   // a secure_welcome
    SessionPeerClient second(config("p4", true));
    second.connecting();
    second.openingFrame();
    second.onFrame(recorded);
    CHECK(second.broken());
    CHECK(second.lastError().find("not signed by the room's key") != std::string::npos);
}

// A co-host left alone in a room it took over looks whether the old host is back (CONTRACTS.md "The takeover", point 7): over a sealed connection that must show
// the key it kept for that address, since the session id it compares is no secret. The look is a peek, never a hello: it does not join, and a room with another
// key, or one that does not seal, is not asked anything.
TEST_CASE("a sealed look at a room gets only its peek answer, and only from the room whose key this app kept", "[session][sealed][takeover]") {
    const auto look = [](std::optional<std::string> key) {
        auto c = config("p1", true, std::move(key));
        c.peekOnly = true;
        return c;
    };
    SessionHost room = roomOf("optional");
    SessionPeerClient known(look(room.roomPublicKey()));
    Link link{room, known, "c1"};
    link.start();
    REQUIRE(known.peekAnswer().has_value());
    CHECK((*known.peekAnswer())["sessionId"] == "s");
    CHECK((*known.peekAnswer())["ended"] == false);
    REQUIRE(link.toRoom.size() == 2);
    CHECK(typeOf(link.toRoom[1]) == "sealed");   // the peek went through the seal
    CHECK(known.status() != SessionPeerClient::Status::Connected);
    CHECK_FALSE(room.state()["participants"].contains("p1"));   // looked, did not join

    SessionHost other = roomOf("optional");
    SessionPeerClient wary(look(room.roomPublicKey()));
    Link elsewhere{other, wary, "c1"};
    elsewhere.start();
    CHECK(wary.broken());
    CHECK_FALSE(wary.peekAnswer().has_value());
    CHECK(elsewhere.toRoom.size() == 1);   // the secure_hello only

    SessionHost plain = roomOf("off");
    SessionPeerClient unkeyed(look(std::nullopt));   // even with no key kept: a look is only ever sealed
    Link open{plain, unkeyed, "c1"};
    open.start();
    CHECK(unkeyed.broken());
    CHECK_FALSE(unkeyed.peekAnswer().has_value());
    CHECK(open.toRoom.size() == 1);
}

TEST_CASE("a sealed peer turned away by a room that needs a packet it cannot read is told which, through the seal, and the connection ends",
          "[session][sealed][packets][req-LIVE-SEC-003][req-LIVE-SEC-001]") {
    SessionHost host = roomOf("optional", [](SessionHost::Options& o) { o.minPacketFormats = {{"event", 9}}; });
    SessionPeerClient peer(config("p1", true));
    Link link{host, peer, "c1"};
    link.start();
    CHECK(peer.status() != SessionPeerClient::Status::Connected);
    CHECK(link.closedByRoom);
    CHECK(peer.lastError().find("\"event\" packets") != std::string::npos);
    CHECK(peer.lastError().find("Update the app") != std::string::npos);
    CHECK_FALSE(link.anyFrameHolds("event"));   // the reason crossed sealed
    CHECK(host.participants().size() == 1);
}

// ── review findings: nothing goes out in the clear while the channel is being settled, and a joiner can refuse the plain fallback ──────────

TEST_CASE("nothing is sent while the channel is being settled or after it broke, and a joiner that only joins protected rooms never falls back to plain",
          "[session][sealed][req-LIVE-SEC-003]") {
    SECTION("nothing goes out between the secure_hello and the room's answer") {
        SessionPeerClient peer(config("p1", true));
        peer.connecting();
        const std::string opening = peer.openingFrame();
        CHECK(typeOf(opening) == "secure_hello");
        // an action taken now (an op, a reply, a report) produces a packet; none of it may reach the wire
        CHECK(peer.wire(peer.buildOp(OrderedJson{{"kind", "player.suggest_rule"}, {"suggestionId", "x"}, {"rule", "r"}, {"proposedValue", "v"}, {"note", "n"}}))
                  .empty());
        CHECK(peer.wire(peer.resyncFrame()).empty());
        CHECK(peer.wire(peer.helloFrame()).empty());   // not even the hello, with its token, until the channel is sealed or plain was chosen
    }
    SECTION("nothing goes out once the connection is broken") {
        SessionHost host = roomOf("optional");
        SessionPeerClient peer(config("p1", true, std::string("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA=")));   // remembers another key
        Link link{host, peer, "c1"};
        link.start();
        REQUIRE(peer.broken());
        CHECK(peer.wire(peer.resyncFrame()).empty());
        CHECK_FALSE(link.anyFrameHolds("\"type\":\"hello\""));
    }
    SECTION("a plain connection chosen from the start sends as it always did") {
        SessionPeerClient peer(config("p1", false));
        peer.connecting();
        CHECK(typeOf(peer.openingFrame()) == "hello");
        CHECK_FALSE(peer.wire(peer.resyncFrame()).empty());
    }
    SECTION("a joiner that only joins protected rooms refuses a room that does not seal, sending nothing of itself") {
        SessionHost host = roomOf("off");
        SessionPeerClient::Config c = config("p1", true);
        c.allowPlain = false;
        SessionPeerClient peer(c);
        Link link{host, peer, "c1"};
        link.start();
        CHECK(peer.broken());
        CHECK(peer.status() != SessionPeerClient::Status::Connected);
        CHECK(peer.lastError().find("only protected rooms") != std::string::npos);
        CHECK_FALSE(link.anyFrameHolds("participantId"));   // no hello, so no identity and no token went to the room that answered
        CHECK(host.participants().size() == 1);
    }
    SECTION("the same joiner joins a room that seals") {
        SessionHost host = roomOf("optional");
        SessionPeerClient::Config c = config("p1", true);
        c.allowPlain = false;
        SessionPeerClient peer(c);
        Link link{host, peer, "c1"};
        link.start();
        CHECK(peer.status() == SessionPeerClient::Status::Connected);
        CHECK(peer.sealedChannel());
    }
}

// ── review finding: the resume key is per room, sent only sealed, and dropped once the token has done its work ──────────────────────────────

TEST_CASE("the resume key a room sees is its own, sent only inside the sealed hello, and forgotten once the token has been used",
          "[session][sealed][faults][req-LIVE-FAULT-001]") {
    const auto config2 = [](const char* id, bool sealedLink) {
        SessionPeerClient::Config c = config(id, sealedLink);
        c.resumeSecret = "one-secret-for-this-install-0123456789";
        return c;
    };
    const auto resumeKeyIn = [](const std::vector<std::string>& frames, bool sealedFrames) {
        // the key in the clear, in any plain frame (a sealed one is not readable here, which is the point)
        for (const auto& f : frames) {
            if (!sealedFrames && f.find("resumeKey") != std::string::npos) return true;
        }
        return false;
    };

    SECTION("a different room gets a different key, the same room the same") {
        SessionHost one = roomOf("optional"), two = roomOf("optional");
        int connections = 0;
        const auto learned = [&](SessionHost& room, const char* id) {
            SessionPeerClient peer(config2(id, true));
            Link link{room, peer, "c" + std::to_string(++connections) + "-" + id};
            link.start();
            REQUIRE(peer.sealedChannel());
            return nlohmann::json::parse(peer.helloFrame())["resumeKey"].get<std::string>();
        };
        const std::string a1 = learned(one, "p1"), a2 = learned(one, "p1"), b = learned(two, "p1");
        CHECK(a1 == a2);   // the same room: the same key, so the app is recognized
        CHECK(a1 != b);   // another room: not the key the first one saw
        CHECK(a1.size() >= 16);
        CHECK(a1.find("one-secret") == std::string::npos);   // and not the secret it is made from
    }
    SECTION("never in a plain hello, and never before the room's key is known") {
        SessionPeerClient plain(config2("p1", false));
        plain.connecting();
        CHECK_FALSE(nlohmann::json::parse(plain.helloFrame()).contains("resumeKey"));
        SessionPeerClient waiting(config2("p2", true));
        waiting.connecting();
        waiting.openingFrame();
        CHECK_FALSE(nlohmann::json::parse(waiting.helloFrame()).contains("resumeKey"));
        // a room that does not seal (off) is joined plain, and nothing of the key leaves
        SessionHost off = roomOf("off");
        SessionPeerClient fallback(config2("p3", true));
        Link link{off, fallback, "c1"};
        link.start();
        REQUIRE(fallback.status() == SessionPeerClient::Status::Connected);
        CHECK_FALSE(link.anyFrameHolds("resumeKey"));
        CHECK_FALSE(resumeKeyIn(link.toRoom, false));
    }
    SECTION("the room forgets the key once the token has been used, so it cannot be used afterwards") {
        SessionHost host = roomOf("optional");
        SessionPeerClient first(config2("p1", true));
        Link link{host, first, "c1"};
        link.start();
        REQUIRE(first.token().has_value());
        const std::string key = nlohmann::json::parse(first.helloFrame())["resumeKey"];
        // while the app has only the first welcome, the key still opens the identity (the lost-welcome case): no token, right key
        const auto hello = [&](const std::string& conn, const nlohmann::json& token, const std::string& resume) {
            nlohmann::json h = {{"type", "hello"},
                                {"participantId", "p1"},
                                {"token", token},
                                {"nickname", "x"},
                                {"requestedCapabilities", nlohmann::json::array({"player"})},
                                {"characterId", nullptr},
                                {"lastRevision", 0},
                                {"resumeKey", resume}};
            return host.receive(conn, h.dump());
        };
        const auto answered = [](const std::vector<Outbound>& outs, const char* type) {
            for (const auto& o : outs) {
                if (!o.frame.empty() && nlohmann::json::parse(o.frame).value("type", "") == type) return true;
            }
            return false;
        };
        CHECK(answered(hello("r1", nullptr, key), "welcome"));   // opens it
        // the app uses its token: from now on the token is what proves who it is
        CHECK(answered(hello("r2", *first.token(), key), "welcome"));
        CHECK(answered(hello("r3", nullptr, key), "error"));   // the key no longer opens anything
        CHECK(answered(hello("r4", *first.token(), key), "welcome"));   // and the token still does
    }
}

TEST_CASE("a word that is not a protection mode or a DM policy names nothing, and members of JSON someone else wrote are read without throwing",
          "[session][sealed]") {
    CHECK_FALSE(SessionHost::sealingNamed("require").has_value());   // the slip that used to leave a room on "optional"
    for (const char* word : {"off", "optional", "required"}) CHECK(std::string(SessionHost::nameOf(SessionHost::sealingNamed(word).value())) == word);
    CHECK_FALSE(SessionHost::dmPolicyNamed("auto").has_value());
    CHECK(SessionHost::dmPolicyNamed("auto-first") == SessionHost::DmPolicy::AutoFirst);

    const OrderedJson odd = OrderedJson::parse(R"({"name": 7, "level": "three", "big": 1e300, "half": 2.9, "on": "yes", "none": null})");
    CHECK(textMember(odd, "name", "unnamed") == "unnamed");
    CHECK(textMember(odd, "none") == "");
    CHECK(intMember(odd, "level", 1) == 1);
    CHECK(intMember(odd, "big") == 2147483647);
    CHECK(intMember(odd, "half") == 2);
    CHECK(numberMember(odd, "half") == 2.9);
    CHECK(flagMember(odd, "on", false) == false);
    CHECK(textMember(OrderedJson::array(), "name", "unnamed") == "unnamed");   // not an object at all
}

// ── the campaign's DM device seated on proof of its key (CONTRACTS.md "The campaign's DM device", decision of 2026-11-29) ─────────────────

namespace {

// a device that holds the campaign DM's id: its own long-lived key pair, and the answer to a challenge made from it
struct DmDevice {
    sealed::KeyPair keys = sealed::freshKeyPair();
    std::string seen;   // the nonce of the last challenge it could open, whether or not it answered
    bool answers = true;
    std::string publicText() const { return sealed::base64Encode(keys.publicKey.data(), keys.publicKey.size()); }
    SessionPeerClient::Config config(const char* id, bool sealed) {
        SessionPeerClient::Config c{id, id, {"player"}, std::nullopt};
        c.sealed = sealed;
        c.deviceId = "dev-dm";
        c.devicePublicKey = publicText();
        c.answerDmChallenge = [this](const std::string& box, const std::string& roomKey) -> std::optional<std::string> {
            const auto nonce = answerToDmChallenge(box, roomKey, keys.secret);
            if (nonce) seen = *nonce;
            return answers ? nonce : std::nullopt;
        };
        return c;
    }
};

SessionHost campaignRoom(const std::string& dmDeviceKey, SessionHost::DmPolicy policy = SessionHost::DmPolicy::Manual) {
    SessionHost::Options o;
    o.sessionId = "s";
    o.sealed = SessionHost::Sealing::Optional;
    o.dmPolicy = policy;
    SessionHost host(std::move(o));
    host.registerLocalHost("host", "Table", {});   // the host only hosts: the DM's seat is free
    host.setCampaignDmDevice("dev-dm", dmDeviceKey);
    return host;
}

bool holdsDm(const SessionHost& host, const std::string& id) {
    for (const auto& c : host.state()["participants"][id]["capabilities"])
        if (c == "dm") return true;
    return false;
}

}   // namespace

TEST_CASE("the campaign's DM device that proves its key is seated at once, and one that only claims its id is not", "[session][sealed][decision2][dmproof]") {
    DmDevice real, impostor;
    SessionHost host = campaignRoom(real.publicText());
    SessionPeerClient fake(impostor.config("eve", true));   // the DM's device id, with a key of its own
    Link first{host, fake, "c1"};
    first.start();
    REQUIRE(fake.status() == SessionPeerClient::Status::Connected);
    CHECK_FALSE(holdsDm(host, "eve"));
    CHECK(host.state()["participants"]["eve"]["requestedDm"] == true);   // it still asks, for the host to allow
    CHECK(impostor.seen.empty());   // it could not open what was sealed to the DM's key

    SessionPeerClient dm(real.config("morgan", true));
    Link second{host, dm, "c2"};
    second.start();
    REQUIRE(dm.status() == SessionPeerClient::Status::Connected);
    CHECK(holdsDm(host, "morgan"));   // at once: no click
    CHECK_FALSE(host.state()["participants"]["morgan"].contains("requestedDm"));
    bool said = false;
    for (const auto& a : host.state()["audit"]) said = said || a.value("text", std::string()) == "morgan joined as the campaign's DM";
    CHECK(said);
    CHECK(dm.view().contains("devices"));   // it sees the room as the DM does
}

TEST_CASE("the DM proof runs only on a sealed connection, only while the seat is free and the policy allows it, and with a stored key",
          "[session][sealed][decision2][dmproof]") {
    DmDevice real;
    {   // plain: nothing names the room to the device, so it stays on the host's click
        SessionHost host = campaignRoom(real.publicText());
        SessionPeerClient dm(real.config("morgan", false));
        Link link{host, dm, "c1"};
        link.start();
        REQUIRE(dm.status() == SessionPeerClient::Status::Connected);
        CHECK_FALSE(link.anyFrameHolds("\"type\":\"dm_challenge\""));   // (its hello lists the packet among those it reads)
        CHECK_FALSE(holdsDm(host, "morgan"));
        CHECK(host.state()["participants"]["morgan"]["requestedDm"] == true);
    }
    {   // a room set never to seat a DM
        SessionHost host = campaignRoom(real.publicText(), SessionHost::DmPolicy::Never);
        SessionPeerClient dm(real.config("morgan", true));
        Link link{host, dm, "c1"};
        link.start();
        CHECK(real.seen.empty());
        CHECK_FALSE(holdsDm(host, "morgan"));
    }
    {   // a campaign that keeps no key for its DM's device
        SessionHost host = campaignRoom("");
        SessionPeerClient dm(real.config("morgan", true));
        Link link{host, dm, "c1"};
        link.start();
        CHECK(real.seen.empty());
        CHECK_FALSE(holdsDm(host, "morgan"));
        CHECK(host.state()["participants"]["morgan"]["requestedDm"] == true);
    }
}

TEST_CASE("a DM proof answer counts once, on the connection that was asked, and a wrong one seats no one", "[session][sealed][decision2][dmproof]") {
    DmDevice real, other;
    real.answers = false;   // it opens the challenge (the test learns the nonce) but keeps quiet
    SessionHost host = campaignRoom(real.publicText());
    SessionPeerClient dm(real.config("morgan", true));
    Link asked{host, dm, "c1"};
    asked.start();
    REQUIRE_FALSE(real.seen.empty());
    const std::string nonce = real.seen;

    // the right nonce from another connection, which was asked nothing (another device's own sealed connection)
    SessionPeerClient::Config plainPlayer{"pat", "pat", {"player"}, std::nullopt};
    SessionPeerClient pat(plainPlayer);
    Link elsewhere{host, pat, "c2"};
    elsewhere.start();
    REQUIRE(pat.sealedChannel());
    elsewhere.sendToRoom(pat.wire(OrderedJson{{"type", "dm_answer"}, {"format", 1}, {"nonce", nonce}}.dump()));
    CHECK_FALSE(holdsDm(host, "pat"));

    // a wrong answer on the asked connection ends the challenge: the right one after it does nothing
    asked.sendToRoom(dm.wire(OrderedJson{{"type", "dm_answer"}, {"format", 1}, {"nonce", "AAAA"}}.dump()));
    asked.sendToRoom(dm.wire(OrderedJson{{"type", "dm_answer"}, {"format", 1}, {"nonce", nonce}}.dump()));
    CHECK_FALSE(holdsDm(host, "morgan"));
    CHECK(host.state()["participants"]["morgan"]["requestedDm"] == true);
}

TEST_CASE("a device answers a DM challenge only for the room it is connected to", "[session][sealed][decision2][dmproof]") {
    const sealed::KeyPair device = sealed::freshKeyPair();
    const sealed::KeyPair stranger = sealed::freshKeyPair();
    const std::string here = "aGVyZWhlcmVoZXJlaGVyZWhlcmVoZXJlaGVyZWhlcmU=", there = "dGhlcmV0aGVyZXRoZXJldGhlcmV0aGVyZXRoZXJldGg=";
    const std::string box = sealDmChallenge("bm9uY2U=", here, device.publicKey);
    CHECK(answerToDmChallenge(box, here, device.secret) == std::optional<std::string>("bm9uY2U="));
    CHECK_FALSE(answerToDmChallenge(box, there, device.secret).has_value());   // another room's challenge passed along: no answer
    CHECK_FALSE(answerToDmChallenge(box, here, stranger.secret).has_value());   // not sealed to this device
    CHECK_FALSE(answerToDmChallenge("not a box", here, device.secret).has_value());
    const std::string sameText = OrderedJson{{"nonce", "bm9uY2U="}, {"room", here}}.dump();
    const std::string otherLabel = sealed::sealBox("grimoire-prep-v1", sameText, device.publicKey, stranger);
    CHECK_FALSE(answerToDmChallenge(otherLabel, here, device.secret).has_value());   // a box made for something else (another label) is not a challenge
}

// The vector the phone app checks its side against byte for byte: fixed secrets and nonces in, this box out (sealBox's layout, label
// "grimoire-dm-challenge"), and the desktop's own opener answers it. Inputs: the device secret is the bytes 1..32, the sender's 33..64, the
// ephemeral 65..96, the box nonce 97..120; the challenge nonce is base64 of 129..160 and the room base64 of 161..192.
TEST_CASE("the DM challenge box for fixed keys and nonces is this one", "[session][sealed][decision2][dmproof][vector]") {
    auto counting = [](uint8_t from) {
        sealed::Key32 k{};
        for (size_t i = 0; i < k.size(); ++i) k[i] = static_cast<uint8_t>(from + i);
        return k;
    };
    const sealed::KeyPair device = sealed::keyPairFromSecret(counting(1));
    const sealed::KeyPair sender = sealed::keyPairFromSecret(counting(33));
    std::array<uint8_t, 24> boxNonce{};
    for (size_t i = 0; i < boxNonce.size(); ++i) boxNonce[i] = static_cast<uint8_t>(97 + i);
    const sealed::Key32 nonceBytes = counting(129), roomBytes = counting(161);
    const std::string nonce = sealed::base64Encode(nonceBytes.data(), nonceBytes.size());
    const std::string room = sealed::base64Encode(roomBytes.data(), roomBytes.size());
    const std::string text = OrderedJson{{"nonce", nonce}, {"room", room}}.dump();
    const std::string box = sealed::sealBoxWith("grimoire-dm-challenge", text, device.publicKey, sender, counting(65), boxNonce);
    INFO("text " << text);
    INFO("device public " << sealed::base64Encode(device.publicKey.data(), device.publicKey.size()));
    CHECK(box == "WGmv9FBUlzLLqu1eXfmzCm2jHLDldCutWtShp2jxpntksQGx0L5ahwS9B4+YlQAfwD6On5Ui8YjdEo2YRtSEZmFiY2RlZmdoaWprbG1ub3BxcnN0dXZ3eEN/"
                 "P737oj7ptNVOhl5G5zXGmSG6e9GZ322PyUBHZCFXchVMv1M1czKHauXUBrkmgL1YDymRp0yNb9wsFgwCwM5ssesKCL2Bfu7wQzPZN/+"
                 "eXEe5p6ZSEy4HcjhcrW4y8mmc4vRn59pKxfpdnCFpYKDVKoo1f8ZWwEtLIgmvOg==");
    CHECK(answerToDmChallenge(box, room, device.secret) == std::optional<std::string>(nonce));
}

TEST_CASE("the DM proof is not offered to an app whose hello does not say it reads dm_challenge", "[session][sealed][decision2][dmproof]") {
    DmDevice real;
    SessionHost host = campaignRoom(real.publicText());
    SessionPeerClient dm(real.config("morgan", true));
    Link link{host, dm, "c1"};
    link.beforeWire = [](const std::string& frame) {   // an app from before the proof: its hello lists no dm_challenge
        OrderedJson j = OrderedJson::parse(frame);
        if (j.value("type", std::string()) == "hello" && j.contains("packets")) j["packets"].erase("dm_challenge");
        return j.dump();
    };
    link.start();
    REQUIRE(dm.status() == SessionPeerClient::Status::Connected);
    REQUIRE(dm.sealedChannel());
    CHECK(real.seen.empty());   // no challenge reached it
    CHECK_FALSE(holdsDm(host, "morgan"));
    CHECK(host.state()["participants"]["morgan"]["requestedDm"] == true);   // the host's click, as before
}
