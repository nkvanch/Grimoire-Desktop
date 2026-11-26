#pragma once

#include "core/homebrew/PackageImport.h"
#include "core/state/IdSource.h"
#include "core/app/AppRulesets.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/content/Items.h"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <string>

#ifndef GRIMOIRE_FIXTURES_DIR
#error "GRIMOIRE_FIXTURES_DIR must point at tests/fixtures"
#endif
#ifndef GRIMOIRE_CONTENT_DIR
#error "GRIMOIRE_CONTENT_DIR must point at content"
#endif

namespace testsupport {

// "packs/..." is the shipped content (content/packs), not a copy of it: the tests run on exactly what the program ships
inline std::string fixturePath(const std::string& relative) {
    if (relative.rfind("packs/", 0) == 0) return std::string(GRIMOIRE_CONTENT_DIR) + "/" + relative;
    return std::string(GRIMOIRE_FIXTURES_DIR) + "/" + relative;
}

inline std::string readFile(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path);
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

inline std::string readFixture(const std::string& relative) { return readFile(fixturePath(relative)); }

inline nlohmann::json readJsonFixture(const std::string& relative) { return nlohmann::json::parse(readFixture(relative)); }

// The ids a test makes when it does not care which: one counting source shared by the whole test program, so the ids a test gets depend
// on what ran before it (one case run alone gets others). A test that checks an id makes its own CountingIds.
inline grimoire::IdSource& ids() {
    static grimoire::CountingIds source;
    return source;
}

// Copies made on import named from the test program's counting source (copyIdFrom over ids()).
inline std::function<std::string(const std::string&, const std::string&)> copyIds() {
    return [](const std::string&, const std::string& id) { return grimoire::copyIdFrom(id, ids()); };
}

// The shipped SRD, both editions, read once for the whole test program (it is 3.7 MB of JSON; every test file used to read its own).
inline const grimoire::ItemCatalog& srdItems() {
    static const grimoire::ItemCatalog catalog = [] {
        grimoire::ItemCatalog c;
        for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) c.addPack(grimoire::OrderedJson::parse(readFixture(file)));
        return c;
    }();
    return catalog;
}

// Only the 2014 edition (SRD 5.1), for the cases that are about it and must not see a 2024 record.
inline const grimoire::ItemCatalog& srd51Items() {
    static const grimoire::ItemCatalog catalog = [] {
        grimoire::ItemCatalog c;
        c.addPack(grimoire::OrderedJson::parse(readFixture("packs/grimoire.srd.5.1.json")));
        return c;
    }();
    return catalog;
}

inline grimoire::CharacterDocument loadCharacter(const std::string& relative) {
    auto result = grimoire::CharacterDocument::parse(readFixture(relative));
    REQUIRE(result.ok());
    return *result.document;
}

// a class feature that does nothing: an id to find, granted by the fighter class at level 1
inline grimoire::OrderedJson featureValue(const std::string& id) {
    using grimoire::OrderedJson;
    return OrderedJson{{"id", id},
                       {"name", id},
                       {"source", OrderedJson{{"kind", "class"}, {"refId", "fighter"}}},
                       {"level", 1},
                       {"isActive", true},
                       {"effects", OrderedJson::array()},
                       {"actions", OrderedJson::array()},
                       {"choices", OrderedJson::array()}};
}

inline bool hasFeature(const grimoire::CharacterDocument& doc, const std::string& id) {
    for (const auto& f : doc.entity()["features"])
        if (f.value("id", std::string()) == id) return true;
    return false;
}

inline int maxHp(const grimoire::CharacterDocument& d) { return d.entity()["resources"]["hp"]["maximum"].get<int>(); }

// the rulesets the app ships, without anything a person declared
inline const grimoire::RulesetCatalog& rulesets() {
    static const grimoire::RulesetCatalog catalog = grimoire::buildAppRulesetCatalog({});
    return catalog;
}

} // namespace testsupport
