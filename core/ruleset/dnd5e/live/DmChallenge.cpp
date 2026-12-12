#include "core/ruleset/dnd5e/live/DmChallenge.h"

#include "core/io/JsonMembers.h"
#include "core/io/JsonParse.h"

namespace grimoire {

namespace {

constexpr const char* kLabel = "grimoire-dm-challenge";

}   // namespace

std::string sealDmChallenge(const std::string& nonce, const std::string& roomKey, const sealed::Key32& dmDeviceKey) {
    const sealed::KeyPair once = sealed::freshKeyPair();   // the sender proves nothing here: only the recipient matters
    return sealed::sealBox(kLabel, OrderedJson{{"nonce", nonce}, {"room", roomKey}}.dump(), dmDeviceKey, once);
}

std::optional<std::string> answerToDmChallenge(const std::string& box, const std::string& roomKeyOfThisConnection, const sealed::Key32& deviceSecret) {
    const auto opened = sealed::openBox(kLabel, box, deviceSecret);
    if (!opened) return std::nullopt;
    OrderedJson text;
    try {
        text = parseJson(opened->text);
    } catch (const std::exception&) {
        return std::nullopt;
    }
    const std::string nonce = textMember(text, "nonce");
    if (nonce.empty() || roomKeyOfThisConnection.empty() || textMember(text, "room") != roomKeyOfThisConnection) return std::nullopt;   // a public key
    return nonce;
}

}   // namespace grimoire
