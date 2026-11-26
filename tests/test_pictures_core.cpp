// How much of a package or backup is pictures (photos plan, Task 6): counted so an export past 25 MB of them can say so.
#include "core/homebrew/Pictures.h"

#include <catch2/catch_test_macros.hpp>

using namespace grimoire;

TEST_CASE("pictures are counted at any depth", "[pictures]") {
    const OrderedJson package = OrderedJson::parse(R"({
        "homebrew": {
            "items": [{"id": "a", "imageUri": "0123456789", "description": ")" +
                                                   std::string(1000, 'x') + R"("}],
            "races": [{"id": "b", "imageDetailUri": "01234567890123456789"}]
        },
        "characters": [{"entity": {"identity": {"portraitUri": "012345678901234567890123456789"}}}],
        "imageUri": 42
    })");
    CHECK(pictureBytes(package) == 60);
}

TEST_CASE("a warning is given only past 25 MB of pictures", "[pictures]") {
    CHECK(pictureWarning(kPictureWarnBytes).empty());
    CHECK_FALSE(pictureWarning(kPictureWarnBytes + 1).empty());
    CHECK(pictureWarning(kPictureWarnBytes + 1).find("MB") != std::string::npos);
}

TEST_CASE("pictures are counted in the text of a file, without parsing it", "[pictures]") {
    const OrderedJson package = OrderedJson::parse(R"({
        "homebrew": {"items": [{"id": "a", "imageUri": "0123456789", "description": "says \"imageUri\": \"not a picture\" in words"}],
                     "races": [{"id": "b", "imageDetailUri": "01234567890123456789"}]},
        "characters": [{"entity": {"identity": {"portraitUri": "012345678901234567890123456789"}}}]
    })");
    for (int indent : {-1, 2}) {   // a backup or pack is written compact or indented
        const std::string text = package.dump(indent);
        INFO("indent " << indent);
        CHECK(pictureBytesInText(text) == pictureBytes(package));
        CHECK(pictureBytesInText(text) == 60);
    }
    CHECK(pictureBytesInText("not json at all") == 0);
    CHECK(pictureBytesInText("{\"imageUri\": 42}") == 0);   // not a string
}
