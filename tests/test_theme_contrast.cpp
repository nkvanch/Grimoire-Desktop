// Readable text (PLAT-CONTRAST-001): every colour the app writes text in stands out from every background it writes it on, by the WCAG AA ratio for
// ordinary-size text (4.5:1). The colours are read from ui/qml/Theme.qml itself, so a change there is checked here.
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <regex>
#include <sstream>
#include <string>
#include <vector>

namespace {

std::map<std::string, std::string> themeColours() {
    std::ifstream in(GRIMOIRE_SOURCE_DIR "/ui/qml/Theme.qml");
    std::stringstream all;
    all << in.rdbuf();
    const std::string text = all.str();
    std::map<std::string, std::string> out;
    // Grimoire's own colour: written out, or the one a palette trial falls back to (`from("base", "#121316")`, `trialOn ? ... : "#0d0e11"`).
    // A trial's colours are the website's palettes and are not held to these pairs.
    const std::regex token(R"re(readonly property color (\w+): [^"\n]*(?:"[\w-]+", )?"(#[0-9a-fA-F]{6})")re");
    for (auto it = std::sregex_iterator(text.begin(), text.end(), token); it != std::sregex_iterator(); ++it) out[(*it)[1]] = (*it)[2];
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
    const auto colours = themeColours();
    const std::vector<std::string> backgrounds = {"bg", "chrome", "rail", "surface", "surfaceHigh"};
    // every token text is drawn in: body, labels (dim is small text too, so it is held to the same ratio), status, and the category colours
    const std::vector<std::string> texts = {"text",   "muted", "dim",      "gold",  "green", "red",  "blue",
                                            "spells", "items", "monsters", "feats", "rules", "lore", "homebrew"};
    for (const auto& b : backgrounds) REQUIRE(colours.count(b) == 1);
    for (const auto& t : texts) {
        REQUIRE(colours.count(t) == 1);
        for (const auto& b : backgrounds) {
            INFO(t << " on " << b << ": " << contrast(colours.at(t), colours.at(b)));
            CHECK(contrast(colours.at(t), colours.at(b)) >= 4.5);
        }
    }
    // the keyboard focus ring is not text: WCAG's 3:1 for a visual indicator
    for (const auto& b : backgrounds) CHECK(contrast(colours.at("focus"), colours.at(b)) >= 3.0);
}

// The category colours (a class, a species, a school of magic, a rarity ...) are returned by Theme's functions, not named as tokens, and labels are
// written in them too. Every colour written anywhere in Theme.qml is held to the ratio, but for the tokens that are never text.
TEST_CASE("every colour Theme hands out for a label is readable on the app's backgrounds", "[theme][contrast]") {
    const auto colours = themeColours();
    std::ifstream in(GRIMOIRE_SOURCE_DIR "/ui/qml/Theme.qml");
    std::stringstream all;
    all << in.rdbuf();
    const std::string text = all.str();
    std::vector<std::string> notText;
    for (const char* token : {"bg", "chrome", "rail", "surface", "surfaceHigh", "border", "borderStrong", "goldDim", "goldInk", "focus",
                              // backgrounds, and the dark inks the next case checks on the accent each is drawn on
                              "field", "borderRaised", "goldWash", "goldWashDim", "closeHover", "inkOnAccent", "greenInk", "redInk", "closeHoverInk"})
        notText.push_back(colours.at(token));
    const std::regex hex(R"re("(#[0-9a-fA-F]{6})")re");
    int checked = 0;
    for (auto it = std::sregex_iterator(text.begin(), text.end(), hex); it != std::sregex_iterator(); ++it) {
        const std::string colour = (*it)[1];
        if (std::find(notText.begin(), notText.end(), colour) != notText.end()) continue;
        ++checked;
        for (const char* b : {"bg", "chrome", "rail", "surface", "surfaceHigh"}) {
            INFO(colour << " on " << b << ": " << contrast(colour, colours.at(b)));
            CHECK(contrast(colour, colours.at(b)) >= 4.5);
        }
    }
    CHECK(checked > 50);    // the functions were found: a Theme.qml written another way must not pass by matching nothing
}

// backlog 3/05: the colours the pages wrote out by hand are theme tokens now, so they are checked here too
TEST_CASE("text on a field, and dark text on an accent, is readable", "[theme][contrast]") {
    const auto colours = themeColours();
    for (const char* t : {"text", "muted", "dim", "gold"}) {
        INFO(t << " on field");
        CHECK(contrast(colours.at(t), colours.at("field")) >= 4.5);
    }
    // the dark ink drawn on a filled button or badge, and what it is drawn on
    const std::vector<std::pair<std::string, std::string>> pairs = {
        {"inkOnAccent", "gold"}, {"inkOnAccent", "items"}, {"greenInk", "green"}, {"redInk", "red"}, {"closeHoverInk", "closeHover"}};
    for (const auto& [ink, under] : pairs) {
        REQUIRE(colours.count(ink) == 1);
        REQUIRE(colours.count(under) == 1);
        INFO(ink << " on " << under << ": " << contrast(colours.at(ink), colours.at(under)));
        CHECK(contrast(colours.at(ink), colours.at(under)) >= 4.5);
    }
}
