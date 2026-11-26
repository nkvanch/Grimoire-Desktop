// Session prep (D7 Task 6 and 7; decision 3 of 2026-11-25): the DM's campaign as the DM holds it, built from the parts the campaign's ruleset
// declares, in an envelope that names its game, and sealed to one device so that the room relaying it cannot read it.
#include "core/ruleset/dnd5e/live/SessionPrep.h"
#include "core/ruleset/dnd5e/live/SealedTransport.h"
#include "core/schema/RulesetDeclaration.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

namespace {
OrderedJson campaign() {
    return OrderedJson::parse(R"({"id": "c1", "name": "Ash Road", "notes": "The bridge is out.", "party": ["p1"],
        "encounters": [{"id": "e1", "name": "Bridge trolls", "prepared": true, "data": {"combatants": [{"name": "Troll", "hp": 84}]}}],
        "quests": [{"id": "q1", "title": "Find the bell", "status": "active"}],
        "sessionLog": [{"id": "l1", "kind": "note", "text": "They took the left road."}]})");
}
PrepEnvelope envelopeFor(const OrderedJson& payload) {
    PrepEnvelope e;
    e.campaignId = "c1";
    e.campaignName = "Ash Road";
    e.rulesetId = "mygame";
    e.rulesetRevision = "1";
    e.revision = 1;
    e.view = "full";
    e.fromDeviceId = "dev-dm";
    e.fromNickname = "Morgan";
    e.madeAt = 1000;
    e.payload = payload;
    return e;
}
RulesetCatalog catalogWith(bool withDmSide) {
    RulesetCatalog catalog;
    RulesetDeclaration mine;
    mine.id = "mygame";
    mine.label = "My game";
    mine.gameId = "mygame";
    if (withDmSide) mine.dmSide = DmSide::d20Template();
    REQUIRE(catalog.add(mine));
    return catalog;
}
} // namespace

TEST_CASE("session prep holds the parts the ruleset declares and nothing else", "[session-prep]") {
    DmSide side;
    side.prepParts = {"quests", "notes", "category:secret"};
    const OrderedJson payload = buildSessionPrep(side, campaign(), nullptr, {{"category:secret", OrderedJson::array({{{"id", "s1"}}})}});
    CHECK(payload == OrderedJson{{"quests", campaign()["quests"]}, {"notes", "The bridge is out."}, {"category:secret", OrderedJson::array({{{"id", "s1"}}})}});

    const OrderedJson all = buildSessionPrep(DmSide::d20Template(), campaign(), OrderedJson{{"round", 2}}, {});
    CHECK(all["preparedFights"] == campaign()["encounters"]);
    CHECK(all["sessionLog"] == campaign()["sessionLog"]);
    CHECK(all["liveFight"] == OrderedJson{{"round", 2}});
    CHECK_FALSE(all.contains("party"));   // only what is declared
}

TEST_CASE("the envelope names its game and reads back as written", "[session-prep]") {
    const PrepEnvelope e = envelopeFor(OrderedJson{{"notes", "x"}});
    const OrderedJson j = e.toJson();
    CHECK(j["format"] == "grimoire-session-prep");
    CHECK(j["version"] == 1);
    CHECK(j["rulesetId"] == "mygame");
    CHECK(j["payloadFormat"] == 1);
    const auto back = PrepEnvelope::fromJson(j);
    REQUIRE(back);
    CHECK(back->toJson() == j);
    CHECK_FALSE(PrepEnvelope::fromJson(OrderedJson{{"format", "something else"}}));
    OrderedJson badView = j;
    badView["view"] = "partial";
    CHECK_FALSE(PrepEnvelope::fromJson(badView));
}

TEST_CASE("a prep for another game, a newer payload, or a game with no DM side is refused, naming why", "[session-prep]") {
    CHECK(whyNotOpen(envelopeFor({}), catalogWith(true)).empty());
    PrepEnvelope other = envelopeFor({});
    other.rulesetId = "pf2e";
    CHECK(whyNotOpen(other, catalogWith(true)) == "This session prep is for pf2e, which this app does not have.");
    PrepEnvelope newer = envelopeFor({});
    newer.payloadFormat = 2;
    CHECK(whyNotOpen(newer, catalogWith(true)) == "This session prep is in a newer format (2) than this app reads (1). Update the app to open it.");
    CHECK(whyNotOpen(envelopeFor({}), catalogWith(false)) == "My game has no DM side in this app, so its session prep cannot be opened.");
    // a part its game does not declare: not a prep this app can read (the phone's words for every malformed prep)
    PrepEnvelope extra = envelopeFor(OrderedJson{{"maps", OrderedJson::array()}});
    CHECK(whyNotOpen(extra, catalogWith(true)) == "This is not a session prep this app can read.");
    CHECK(kUnreadablePrep == std::string("This is not a session prep this app can read."));
}

TEST_CASE("a prep sealed to a device opens only with that device's key, and says which device sealed it", "[session-prep]") {
    const sealed::KeyPair device = sealed::freshKeyPair();
    const sealed::KeyPair other = sealed::freshKeyPair();
    const sealed::KeyPair dm = sealed::freshKeyPair();   // the sending device's own long-lived key
    const std::string text = envelopeFor(OrderedJson{{"notes", "secret"}}).toJson().dump();
    const std::string box = sealPrepToDevice(text, device.publicKey, dm);
    CHECK(box.find("secret") == std::string::npos);
    const auto opened = openPrepFromDevice(box, device.secret);
    REQUIRE(opened);
    CHECK(opened->text == text);
    CHECK(opened->senderPublicKey == dm.publicKey);   // proven: only the holder of the DM's secret could seal it so
    CHECK_FALSE(openPrepFromDevice(box, other.secret));
    std::string tampered = box;
    tampered[tampered.size() / 2] = tampered[tampered.size() / 2] == 'A' ? 'B' : 'A';
    CHECK_FALSE(openPrepFromDevice(tampered, device.secret));
    // the sender's public key swapped for another's: the box no longer opens (the key it was sealed with is mixed in)
    auto bytes = *sealed::base64Decode(box);
    std::copy(other.publicKey.begin(), other.publicKey.end(), bytes.begin());
    CHECK_FALSE(openPrepFromDevice(sealed::base64Encode(bytes), device.secret));
    CHECK_FALSE(openPrepFromDevice("not base64 at all", device.secret));
    CHECK(sealPrepToDevice(text, device.publicKey, dm) != box);   // a fresh key each time: the same prep sealed twice looks different
}

// The box's test vector, written into CONTRACTS.md so the phone can prove the same bytes: secrets 0x01.., 0x02.., 0x03.. (32 bytes each, the
// byte repeated), nonce 0x04.. (24 bytes), label "grimoire-prep-v1", plain text {"format":"grimoire-session-prep"}.
TEST_CASE("the session prep box has a fixed test vector", "[session-prep]") {
    sealed::Key32 senderSecret, receiverSecret, ephemeralSecret;
    senderSecret.fill(0x01);
    receiverSecret.fill(0x02);
    ephemeralSecret.fill(0x03);
    std::array<uint8_t, 24> nonce;
    nonce.fill(0x04);
    const sealed::KeyPair sender = sealed::keyPairFromSecret(senderSecret);
    const sealed::KeyPair receiver = sealed::keyPairFromSecret(receiverSecret);
    const std::string plain = R"({"format":"grimoire-session-prep"})";
    const std::string box = sealed::sealBoxWith("grimoire-prep-v1", plain, receiver.publicKey, sender, ephemeralSecret, nonce);
    INFO(box);
    CHECK(box == "pOCSkrZRwni5dyxWn1+puxPZBrRqtoyd+dwrRAn4ogld/t07a9R/"
                 "b6KO4V2WnVuw6lN3TUiL2vnfHG4BJLPvIgQEBAQEBAQEBAQEBAQEBAQEBAQEBAQEBAogcbGUB9gBZdCXzUwEAGdpb17EXEygspY+SD/v1QPgf/rGAoDq2QY36mx9k6dZyd6R");
    const auto opened = openPrepFromDevice(box, receiverSecret);
    REQUIRE(opened);
    CHECK(opened->text == plain);
}

// A device keeps one prep per campaign and sending device (CONTRACTS.md, "Session prep", point 4): a higher revision from the same device
// replaces it, a lower or equal one is ignored, one from another device is kept beside it, never in its place; a file has no sending device.
TEST_CASE("a received prep replaces only an older one from the same device", "[session-prep]") {
    std::vector<KeptPrep> kept;
    PrepEnvelope first = envelopeFor(OrderedJson{{"notes", "one"}});
    CHECK(keepPrep(kept, first, "KEY-A") == KeepOutcome::Added);
    PrepEnvelope newer = first;
    newer.revision = 2;
    newer.payload = OrderedJson{{"notes", "two"}};
    CHECK(keepPrep(kept, newer, "KEY-A") == KeepOutcome::Replaced);
    REQUIRE(kept.size() == 1);
    CHECK(kept[0].envelope.payload["notes"] == "two");
    CHECK(keepPrep(kept, first, "KEY-A") == KeepOutcome::IgnoredOlder);   // revision 1 after 2
    CHECK(kept[0].envelope.revision == 2);
    PrepEnvelope forged = newer;
    forged.revision = 99;
    CHECK(keepPrep(kept, forged, "KEY-B") == KeepOutcome::KeptBeside);   // another device: never in the DM's place
    REQUIRE(kept.size() == 2);
    CHECK(kept[0].envelope.revision == 2);
    CHECK(kept[1].senderKey == "KEY-B");
    PrepEnvelope other = first;
    other.campaignId = "c2";
    CHECK(keepPrep(kept, other, "") == KeepOutcome::Added);   // a file: no sending device, its own entry
    CHECK(kept.size() == 3);
    // what is kept reads back as it was written
    const auto back = keptPrepsFromJson(keptPrepsToJson(kept));
    REQUIRE(back.size() == 3);
    CHECK(back[1].senderKey == "KEY-B");
    CHECK(back[2].envelope.campaignId == "c2");
}
