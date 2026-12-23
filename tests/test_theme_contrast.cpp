// Readable text (PLAT-CONTRAST-001): every colour the app writes text in stands out from every background it writes it on, by the WCAG AA ratio for
// ordinary-size text (4.5:1). The colours are read from ui/qml/Theme.qml itself, so a change there is checked here.
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace {

enum class Set { dark, light };

std::map<std::string, std::string> themeColours(Set set) {
    std::ifstream in(GRIMOIRE_SOURCE_DIR "/ui/qml/Theme.qml");
    std::stringstream all;
    all << in.rdbuf();
    const std::string text = all.str();
    std::map<std::string, std::string> out;
    // Grimoire's own colour: one for both sets, or `own("<dark>", "<light>")`. A trial's colours are the website's palettes and are not held to these
    // pairs. `onPage("<dark>")` works its light colour out as the app runs, so those are checked there (ui/tests/test_settings_ui.cpp).
    const std::regex token(R"re(readonly property color (\w+): [^\n]*?(own|onPage)?\(?"(#[0-9a-fA-F]{6})"(?:, "(#[0-9a-fA-F]{6})")?)re");
    for (auto it = std::sregex_iterator(text.begin(), text.end(), token); it != std::sregex_iterator(); ++it) {
        if (set == Set::light && (*it)[2] == "onPage") continue;
        out[(*it)[1]] = set == Set::light && (*it)[4].matched ? (*it)[4] : (*it)[3];
    }
    return out;
}

double luminance(const std::string& hex) {
    double sum = 0;
    const double weights[3] = {0.2126, 0.7152, 0.0722};
    for (int i = 0; i < 3; ++i) {
        const double c = std::stoi(hex.substr(1 + i * 2, 2), nullptr, 16) / 255.0;
        sum += weights[i] * (c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
    }
    return sum;
}

double contrast(const std::string& a, const std::string& b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

} // namespace

TEST_CASE("text on the app's backgrounds is readable", "[theme][contrast]") {
    const Set set = GENERATE(Set::dark, Set::light);
    const auto colours = themeColours(set);
    const std::vector<std::string> backgrounds = {"bg", "chrome", "rail", "surface", "surfaceHigh"};
    // every token text is drawn in: body, labels (dim is small text too, so it is held to the same ratio), status, and the category colours
    const std::vector<std::string> texts = {"text",   "muted", "dim",      "gold",  "green", "red",  "blue",
                                            "spells", "items", "monsters", "feats", "rules", "lore", "homebrew"};
    for (const auto& b : backgrounds) REQUIRE(colours.count(b) == 1);
    for (const auto& t : texts) {
        if (set == Set::light && themeColours(Set::dark).count(t) == 1 && colours.count(t) == 0) continue;   // onPage: checked as the app runs
        REQUIRE(colours.count(t) == 1);
        for (const auto& b : backgrounds) {
            INFO(t << " on " << b << ": " << contrast(colours.at(t), colours.at(b)));
            CHECK(contrast(colours.at(t), colours.at(b)) >= 4.5);
        }
    }
    // the keyboard focus ring is not text: WCAG's 3:1 for a visual indicator
    for (const auto& b : backgrounds) CHECK(contrast(colours.at("focus"), colours.at(b)) >= 3.0);
}

TEST_CASE("what is written on a picked choice and on the hit point die is readable", "[theme][contrast]") {
    const auto colours = themeColours(GENERATE(Set::dark, Set::light));
    CHECK(contrast(colours.at("pickedInk"), colours.at("picked")) >= 4.5);
    CHECK(contrast(colours.at("dieInk"), colours.at("die")) >= 4.5);
    CHECK(contrast(colours.at("dieInk"), colours.at("dieLow")) >= 4.5);
    CHECK(contrast(colours.at("dieInk"), colours.at("dieEmpty")) >= 4.5);
}

// The category colours (a class, a species, a school of magic, a rarity ...) are handed out by Theme's functions through onPage, and labels are written
// in them too: each is held to the ratio on the dark set here, and on both in ui/tests/test_settings_ui.cpp.
TEST_CASE("every colour Theme hands out for a label is readable on the app's backgrounds", "[theme][contrast]") {
    const auto colours = themeColours(Set::dark);
    std::ifstream in(GRIMOIRE_SOURCE_DIR "/ui/qml/Theme.qml");
    std::stringstream all;
    all << in.rdbuf();
    const std::string text = all.str();
    CHECK(text.find("return \"#") == std::string::npos);   // one handed out as it is would be unreadable on paper
    const std::regex hex(R"re(onPage\("(#[0-9a-fA-F]{6})"\))re");
    int checked = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), hex); it != std::sregex_iterator(); ++it) {
        const std::string colour = (*it)[1];
        ++checked;
        for (const char* b : {"bg", "chrome", "rail", "surface", "surfaceHigh"}) {
            INFO(colour << " on " << b << ": " << contrast(colour, colours.at(b)));
            CHECK(contrast(colour, colours.at(b)) >= 4.5);
        }
    }
    CHECK(checked > 50);    // the functions were found: a Theme.qml written another way must not pass by matching nothing
}

// backlog 3/05: the colours the pages wrote out by hand are theme tokens now, so they are checked here too
TEST_CASE("text on a field, and the ink on an accent, is readable", "[theme][contrast]") {
    const auto colours = themeColours(GENERATE(Set::dark, Set::light));
    for (const char* t : {"text", "muted", "dim", "gold"}) {
        INFO(t << " on field");
        CHECK(contrast(colours.at(t), colours.at("field")) >= 4.5);
    }
    // the ink drawn on a filled button or badge, and what it is drawn on
    const std::vector<std::pair<std::string, std::string>> pairs = {
        {"inkOnAccent", "gold"}, {"greenInk", "green"}, {"redInk", "red"}, {"closeHoverInk", "closeHover"}};
    for (const auto& [ink, under] : pairs) {
        REQUIRE(colours.count(ink) == 1);
        REQUIRE(colours.count(under) == 1);
        INFO(ink << " on " << under << ": " << contrast(colours.at(ink), colours.at(under)));
        CHECK(contrast(colours.at(ink), colours.at(under)) >= 4.5);
    }
}
