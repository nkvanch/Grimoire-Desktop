// Pack management in the native app:
//   PACK-MGMT-001      a package can be switched off and on, removed, and checked, and none of it destroys what characters or campaigns hold
//   CONTENT-REMOVE-001 taking content away reports what stopped resolving, and leaves the characters and campaigns as they were
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/app/PackManagement.h"
#include "core/ruleset/dnd5e/rules/ContentRefs.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <system_error>
#include <sqlite3.h>

using namespace grimoire;

namespace {

OrderedJson ref(const char* type, const char* id) { return OrderedJson{{"type", type}, {"id", id}, {"included", "selected"}}; }

OrderedJson refs(std::initializer_list<std::pair<const char*, const char*>> list) {
    OrderedJson out = OrderedJson::array();
    for (const auto& [type, id] : list) out.push_back(ref(type, id));
    return out;
}

OrderedJson spell(const char* id, const char* name) {
    return OrderedJson{{"id", id},
                       {"name", name},
                       {"level", 1},
                       {"school", "evocation"},
                       {"castingTime", "1 action"},
                       {"range", "60 feet"},
                       {"duration", "Instantaneous"},
                       {"description", "A spark."},
                       {"ritual", false},
                       {"concentration", false},
                       {"components", OrderedJson::array({"V"})},
                       {"rulesetId", "dnd5e-2014"}};
}
OrderedJson item(const char* id, const char* name) { return OrderedJson{{"id", id}, {"name", name}, {"category", "weapon"}, {"rulesetId", "dnd5e-2014"}}; }

// two packages that both carry the "shared" item; "spark" is only in A, "blade" only in B
struct Library {
    HomebrewStore store{":memory:"};
    Library() {
        store.save("spell", spell("spark", "Spark"));
        store.save("item", item("shared", "Shared Kit"));
        store.save("item", item("blade", "Blade"));
        store.recordInstalledPackage("pkg_a", "Pack A", refs({{"spell", "spark"}, {"item", "shared"}}), "1.0.0", "A");
        store.recordInstalledPackage("pkg_b", "Pack B", refs({{"item", "shared"}, {"item", "blade"}}), "1.0.0", "B");
    }
    std::vector<InstalledPackage> installed() const { return store.listInstalledPackages(); }
};

bool has(const std::vector<RecordRef>& list, const char* type, const char* id) {
    return std::find(list.begin(), list.end(), RecordRef{type, id}) != list.end();
}

ItemCatalog catalogOf(const HomebrewStore& store, const std::set<RecordRef>& hide = {}) {
    ItemCatalog c;
    const auto hidden = hiddenRecords(store.listInstalledPackages());
    for (const auto& r : store.list()) {
        if (hidden.count({r.type, r.id}) || hide.count({r.type, r.id})) continue;
        c.setHomebrew(r.type, r.json);
    }
    return c;
}

OrderedJson characterWith(const char* name, std::initializer_list<const char*> spells) {
    OrderedJson known = OrderedJson::array();
    for (const char* s : spells) known.push_back(s);
    return OrderedJson{
        {"kind", "character"}, {"id", std::string("c_") + name}, {"name", name}, {"rulesetId", "dnd5e-2014"}, {"spellcasting", OrderedJson{{"known", known}}}};
}

} // namespace

TEST_CASE("switching a package off hides what only it carries, and a record another enabled package carries stays offered",
          "[homebrew][packs][req-PACK-MGMT-001]") {
    Library lib;
    const auto effect = effectOf(lib.installed(), {PackChange::Kind::Disable, "pkg_a"});
    CHECK(has(effect.hidden, "spell", "spark"));         // only A carries it
    CHECK_FALSE(has(effect.hidden, "item", "shared"));   // B still carries it, and B is on
    CHECK(effect.deleted.empty());                       // switching off never deletes
    CHECK(effect.restored.empty());
    CHECK(has(effect.unoffered, "spell", "spark"));
}

TEST_CASE("a record is hidden only while every package that carries it is off, and a record no package carries is never hidden",
          "[homebrew][packs][req-PACK-MGMT-001]") {
    Library lib;
    lib.store.save("item", item("own", "My own"));   // no package carries it
    lib.store.setPackageDisabled("pkg_a", true);
    auto hidden = hiddenRecords(lib.installed());
    CHECK(hidden.count({"spell", "spark"}) == 1);
    CHECK(hidden.count({"item", "shared"}) == 0);
    lib.store.setPackageDisabled("pkg_b", true);
    hidden = hiddenRecords(lib.installed());
    CHECK(hidden.count({"item", "shared"}) == 1);
    CHECK(hidden.count({"item", "blade"}) == 1);
    CHECK(hidden.count({"item", "own"}) == 0);

    const auto back = effectOf(lib.installed(), {PackChange::Kind::Enable, "pkg_b"});
    CHECK(has(back.restored, "item", "shared"));   // B is on again, so what it carries is offered
    CHECK(has(back.restored, "item", "blade"));
    CHECK(back.hidden.empty());
}

TEST_CASE("switching a package off is kept across a restart and across an update of the same package", "[homebrew][packs][req-PACK-MGMT-001]") {
    namespace fs = std::filesystem;
    const fs::path file = fs::temp_directory_path() / "grimoire-packs-test.db";
    for (const char* suffix : {"", "-wal", "-shm"}) fs::remove(file.string() + suffix);
    {
        HomebrewStore store(file.string());
        store.recordInstalledPackage("pkg_a", "Pack A", refs({{"spell", "spark"}}), "1.0.0", "A");
        CHECK(store.setPackageDisabled("pkg_a", true));
        CHECK_FALSE(store.setPackageDisabled("nope", true));
        store.recordInstalledPackage("pkg_a", "Pack A", refs({{"spell", "spark"}}), "2.0.0", "A");   // an update
    }
    {
        HomebrewStore reopened(file.string());
        const auto packages = reopened.listInstalledPackages();
        REQUIRE(packages.size() == 1);
        CHECK(packages[0].disabled);
        CHECK(packages[0].packageVersion == "2.0.0");
        CHECK(reopened.setPackageDisabled("pkg_a", false));
        CHECK_FALSE(reopened.listInstalledPackages()[0].disabled);
    }
    std::error_code ignored;
    for (const char* suffix : {"", "-wal", "-shm"}) fs::remove(file.string() + suffix, ignored);
}

TEST_CASE("a library made before packages could be switched off opens, and its packages are on", "[homebrew][packs][req-PACK-MGMT-001]") {
    namespace fs = std::filesystem;
    const fs::path file = fs::temp_directory_path() / "grimoire-packs-old.db";
    fs::remove(file);
    {
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(file.string().c_str(), &db) == SQLITE_OK);
        const char* old =
            "CREATE TABLE installed_packages (id TEXT PRIMARY KEY NOT NULL, name TEXT NOT NULL, importedAt INTEGER NOT NULL, itemRefs TEXT NOT NULL, "
            "packageVersion TEXT, author TEXT);"
            "INSERT INTO installed_packages VALUES ('old', 'Old Pack', 5, '[]', '1.0.0', 'me');";
        REQUIRE(sqlite3_exec(db, old, nullptr, nullptr, nullptr) == SQLITE_OK);
        sqlite3_close(db);
    }
    {
        HomebrewStore store(file.string());
        const auto packages = store.listInstalledPackages();
        REQUIRE(packages.size() == 1);
        CHECK(packages[0].id == "old");
        CHECK_FALSE(packages[0].disabled);
    }
    std::error_code ignored;
    for (const char* suffix : {"", "-wal", "-shm"}) fs::remove(file.string() + suffix, ignored);
}

TEST_CASE("removing a package deletes only what no other package carries, and says what stays",
          "[homebrew][packs][req-PACK-MGMT-001][req-CONTENT-REMOVE-001]") {
    Library lib;
    const auto effect = applyChange(lib.store, {PackChange::Kind::Remove, "pkg_a"});
    CHECK(has(effect.deleted, "spell", "spark"));
    CHECK_FALSE(has(effect.deleted, "item", "shared"));   // pack B still carries it
    CHECK_FALSE(lib.store.load("spell", "spark").has_value());
    CHECK(lib.store.load("item", "shared").has_value());
    CHECK(lib.store.load("item", "blade").has_value());
    const auto packages = lib.installed();
    REQUIRE(packages.size() == 1);
    CHECK(packages[0].id == "pkg_b");
    // the deleted record's history stays, as it does for any deletion
    CHECK(applyChange(lib.store, {PackChange::Kind::Remove, "pkg_a"}).deleted.empty());   // already gone: nothing happens
}

TEST_CASE("removing a package that is switched off, whose shared records another switched-off package carries, keeps them stored and hidden",
          "[homebrew][packs][req-PACK-MGMT-001]") {
    Library lib;
    lib.store.setPackageDisabled("pkg_b", true);
    const auto effect = applyChange(lib.store, {PackChange::Kind::Remove, "pkg_a"});
    CHECK_FALSE(has(effect.deleted, "item", "shared"));
    CHECK(has(effect.hidden, "item", "shared"));   // it was offered through A, it is now carried only by B, which is off
    CHECK(lib.store.load("item", "shared").has_value());
}

TEST_CASE("what stops resolving is reported per character, and what was already missing is not blamed on the removal",
          "[homebrew][packs][req-CONTENT-REMOVE-001]") {
    Library lib;
    ItemCatalog before = catalogOf(lib.store);
    const auto effect = effectOf(lib.installed(), {PackChange::Kind::Remove, "pkg_a"});
    ItemCatalog after = before;
    for (const auto& r : effect.unoffered) after.removeHomebrew(r.type, r.id);

    const OrderedJson keeper = characterWith("Keeper", {"spark"});
    const OrderedJson bystander = characterWith("Bystander", {});
    const OrderedJson already = characterWith("Already", {"spark", "never_existed"});
    const std::string keeperText = keeper.dump();
    const std::vector<Holder> holders = {{"character", "Keeper", keeper, {}}, {"character", "Bystander", bystander, {}}, {"character", "Already", already, {}}};

    const auto affected = affectedBy(effect.unoffered, "pkg_a", before, after, holders);
    REQUIRE(affected.size() == 2);
    CHECK(affected[0].name == "Keeper");
    REQUIRE(affected[0].items.size() == 1);
    CHECK(affected[0].items[0] == "spell “Spark”");
    CHECK(affected[1].name == "Already");
    REQUIRE(affected[1].items.size() == 1);   // never_existed was missing before, so it is not this removal's doing
    CHECK(affected[1].items[0].find("Spark") != std::string::npos);
    CHECK(keeper.dump() == keeperText);   // the character itself is only read
}

TEST_CASE("a character that still resolves what it carries, as a pinned one does, is not reported", "[homebrew][packs][req-CONTENT-REMOVE-001]") {
    Library lib;
    const ItemCatalog before = catalogOf(lib.store);
    const auto effect = effectOf(lib.installed(), {PackChange::Kind::Remove, "pkg_a"});
    ItemCatalog after = before;
    for (const auto& r : effect.unoffered) after.removeHomebrew(r.type, r.id);

    const std::vector<Holder> holders = {{"character", "Pinned", characterWith("Pinned", {"spark"}), {}},
                                         {"character", "Plain", characterWith("Plain", {"spark"}), {}},
                                         {"character", "Elsewhere", characterWith("Elsewhere", {}), {}}};
    std::vector<std::string> asked;
    const ResolveFn resolve = [&](const Holder& h, const ItemCatalog& installedAfter) {
        asked.push_back(h.name);
        ItemCatalog resolved = installedAfter;
        if (h.name == "Pinned") resolved.setHomebrew("spell", spell("spark", "Spark"));   // its kept copy stands in
        return resolved;
    };
    const auto affected = affectedBy(effect.unoffered, "pkg_a", before, after, holders, resolve);
    REQUIRE(affected.size() == 1);
    CHECK(affected[0].name == "Plain");
    CHECK(asked == std::vector<std::string>{"Pinned", "Plain"});   // not asked for a character that would not be reported anyway
}

TEST_CASE("a campaign is reported when its saved fights mention removed content or it requires the package", "[homebrew][packs][req-CONTENT-REMOVE-001]") {
    Library lib;
    const ItemCatalog before = catalogOf(lib.store);
    const auto effect = effectOf(lib.installed(), {PackChange::Kind::Remove, "pkg_a"});
    ItemCatalog after = before;
    for (const auto& r : effect.unoffered) after.removeHomebrew(r.type, r.id);

    const OrderedJson fights = OrderedJson::array({OrderedJson{{"combatants", OrderedJson::array({OrderedJson{{"spell", "spark"}}})}}});
    const OrderedJson quiet = OrderedJson::array({OrderedJson{{"combatants", OrderedJson::array()}}});
    const std::vector<Holder> holders = {{"campaign", "Fights", fights, {}},
                                         {"campaign", "Quiet", quiet, {}},
                                         {"campaign", "Needs it", quiet, {"pkg_a"}},
                                         {"campaign", "Needs other", quiet, {"pkg_b"}}};
    const auto affected = affectedBy(effect.unoffered, "pkg_a", before, after, holders);
    REQUIRE(affected.size() == 2);
    CHECK(affected[0].name == "Fights");
    CHECK(affected[1].name == "Needs it");
    CHECK(affected[1].items[0].find("requires") != std::string::npos);
}

TEST_CASE("an installed package is checked: a record that is broken, missing or depends on something absent is named", "[homebrew][packs][req-PACK-MGMT-001]") {
    HomebrewStore store(":memory:");
    store.save("spell", spell("fine", "Fine"));
    store.save("spell", OrderedJson{{"id", "broken"}, {"name", ""}});                                  // no name: not a valid spell
    store.save(
        "subclass",
        OrderedJson{{"id", "lone_path"}, {"name", "Lone Path"}, {"classId", "hb_ghost_class"}, {"entries", OrderedJson::array()}});   // its class is nowhere
    store.recordInstalledPackage("pkg", "Pack", refs({{"spell", "fine"}, {"spell", "broken"}, {"spell", "gone"}, {"subclass", "lone_path"}}), "1", "me");
    const auto exists = [&](const std::string& type, const std::string& id) { return store.load(type, id).has_value(); };

    const auto issues = checkPack(store, store.listInstalledPackages()[0], exists);
    const auto about = [&](const char* id) { return std::count_if(issues.begin(), issues.end(), [&](const PackIssue& i) { return i.record.id == id; }); };
    CHECK(about("fine") == 0);
    CHECK(about("broken") >= 1);
    CHECK(about("gone") == 1);   // listed by the package, not in the library
    CHECK(about("lone_path") >= 1);   // depends on a class that is not there
    const auto missingClass =
        std::find_if(issues.begin(), issues.end(), [](const PackIssue& i) { return i.message.find("hb_ghost_class") != std::string::npos; });
    REQUIRE(missingClass != issues.end());
    CHECK(missingClass->record.id == "lone_path");
    CHECK(missingClass->severity == "error");
}
