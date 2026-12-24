#include "tests/TestSupport.h"
#include "core/io/CharacterDocument.h"
#include "core/state/RevisionStore.h"
#include "core/storage/CharacterStore.h"

#include <catch2/catch_test_macros.hpp>

#include <sqlite3.h>

#include <chrono>
#include <filesystem>
#include <thread>

using namespace grimoire;

TEST_CASE("a character saved to the database comes back exactly, also after a restart", "[storage][req-DATA-004]") {
    const auto path = std::filesystem::temp_directory_path() / "grimoire-store-test.db";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    const std::string text = testsupport::readFixture("characters/TEST-Wizard-5.json");
    auto parsed = CharacterDocument::parse(text);
    REQUIRE(parsed.ok());
    const std::string saved = parsed.document->serialize();

    {
        CharacterStore store(path.string());
        store.save(parsed.document->id(), parsed.document->name(), parsed.document->level(), saved);
        const auto list = store.list();
        REQUIRE(list.size() == 1);
        CHECK(list[0].name == "TEST Wizard 5");
        CHECK(list[0].level == 5);
    }
    {
        CharacterStore reopened(path.string());   // a restart
        const auto loaded = reopened.load("test_test_wizard_5");
        REQUIRE(loaded.has_value());
        CHECK(*loaded == saved);

        // saving the same id again replaces it, it does not duplicate
        reopened.save("test_test_wizard_5", "TEST Wizard 5", 6, saved);
        REQUIRE(reopened.list().size() == 1);
        CHECK(reopened.list()[0].level == 6);

        CHECK(reopened.remove("test_test_wizard_5"));
        CHECK_FALSE(reopened.remove("test_test_wizard_5"));
        CHECK_FALSE(reopened.load("test_test_wizard_5").has_value());
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

TEST_CASE("an unopenable path is an error with a message", "[storage][req-DATA-004]") {
    CHECK_THROWS_AS(CharacterStore("Z:/this/folder/does/not/exist/db.sqlite"), std::runtime_error);
}

// the mechanical history (G01): append-only, newest first, scoped to one character
TEST_CASE("the timeline records entries per character, newest first", "[storage][timeline][req-G01]") {
    CharacterStore store(":memory:");

    store.recordTimelineEntry("char-a", "Damage", 1000, "combat");
    store.recordTimelineEntry("char-a", "Short rest", 2000, "rest");
    store.recordTimelineEntry("char-b", "Healing", 1500, "combat");   // a different character entirely

    const auto a = store.timelineFor("char-a");
    REQUIRE(a.size() == 2);
    CHECK(a[0].label == "Short rest");   // newest first
    CHECK(a[0].category == "rest");
    CHECK(a[0].timestamp == 2000);
    CHECK(a[1].label == "Damage");
    CHECK(a[1].category == "combat");

    const auto b = store.timelineFor("char-b");
    REQUIRE(b.size() == 1);
    CHECK(b[0].label == "Healing");

    CHECK(store.timelineFor("no-such-character").empty());
}

// custom rule profiles (G03): a third table on the same store, same upsert-by-id pattern as `characters`
TEST_CASE("rule profiles are saved, kept distinct, upserted by id, and deleted by id", "[storage][ruleprofiles][req-G03]") {
    CharacterStore store(":memory:");
    CHECK(store.ruleProfileRecords().empty());

    store.saveRuleProfile("p1", "House Rules A", "dnd5e-2014", "{\"id\":\"p1\",\"name\":\"House Rules A\"}");
    store.saveRuleProfile("p2", "House Rules B", "dnd5e-2024", "{\"id\":\"p2\",\"name\":\"House Rules B\"}");

    auto records = store.ruleProfileRecords();
    REQUIRE(records.size() == 2);
    const auto contains = [&](const std::string& needle) {
        for (const auto& r : records)
            if (r.find(needle) != std::string::npos) return true;
        return false;
    };
    CHECK(contains("House Rules A"));
    CHECK(contains("House Rules B"));

    // saving the same id again replaces it, it does not duplicate
    store.saveRuleProfile("p1", "House Rules A2", "dnd5e-2014", "{\"id\":\"p1\",\"name\":\"House Rules A2\"}");
    records = store.ruleProfileRecords();
    REQUIRE(records.size() == 2);
    CHECK(contains("House Rules A2"));
    CHECK_FALSE(contains("House Rules A\""));   // the old name (with its closing quote) is gone, not just superseded

    CHECK(store.deleteRuleProfile("p2"));
    CHECK_FALSE(store.deleteRuleProfile("p2"));
    CHECK(store.ruleProfileRecords().size() == 1);
}

// MIG-017 step 3: a timeline entry says what the step changed
TEST_CASE("a timeline entry keeps the summary of what it changed", "[storage][timeline][mig017]") {
    CharacterStore store(":memory:");
    store.recordTimelineEntry("char-a", "Damage", 1000, "combat", "1 changed: resources.hp.current");
    store.recordTimelineEntry("char-a", "By hand", 2000, "other");   // no summary: the change was made another way
    const auto rows = store.timelineFor("char-a");
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].summary.empty());
    CHECK(rows[1].summary == "1 changed: resources.hp.current");
}

TEST_CASE("a database from before summaries opens, keeps its history, and takes new entries", "[storage][timeline][mig017]") {
    const auto path = std::filesystem::temp_directory_path() / "grimoire-store-old-timeline.db";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    {
        // the timeline table as an earlier version made it: no summary column
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(sqlite3_exec(db,
                             "CREATE TABLE character_timeline (id INTEGER PRIMARY KEY AUTOINCREMENT, entityId TEXT NOT NULL, label TEXT NOT NULL,"
                             " timestamp INTEGER NOT NULL, category TEXT);"
                             "INSERT INTO character_timeline (entityId, label, timestamp, category) VALUES ('char-a', 'Old step', 500, 'rest');",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
        sqlite3_close(db);
    }
    {
        CharacterStore store(path.string());
        store.recordTimelineEntry("char-a", "New step", 900, "combat", "2 changed");
        const auto rows = store.timelineFor("char-a");
        REQUIRE(rows.size() == 2);
        CHECK(rows[0].label == "New step");
        CHECK(rows[0].summary == "2 changed");
        CHECK(rows[1].label == "Old step");
        CHECK(rows[1].summary.empty());
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

// ── MIG-018 step 3: the store keeps definition revisions, and a revision is never changed ───────────────────────────────────────────

TEST_CASE("definition revisions are kept in the database, also after a restart", "[storage][revisions][mig018]") {
    const auto path = std::filesystem::temp_directory_path() / "grimoire-revisions-test.db";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");

    const std::string text = R"({"id":"hb_blade","name":"Blade"})";
    std::string key;
    {
        CharacterStore store(path.string());
        key = store.put(text);
        CHECK(key == revisionKeyOf(text));
        CHECK(store.put(text) == key);   // again: nothing changes
        CHECK(store.get(key).status == RevisionStatus::Found);
    }
    {
        CharacterStore reopened(path.string());
        const RevisionLookup lookup = reopened.get(key);
        CHECK(lookup.status == RevisionStatus::Found);
        CHECK(lookup.text == text);
        CHECK(reopened.get(revisionKeyOf("other")).status == RevisionStatus::Missing);
    }
}

TEST_CASE("the database itself refuses to change or delete a kept revision", "[storage][revisions][mig018]") {
    const auto path = std::filesystem::temp_directory_path() / "grimoire-revisions-immutable.db";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    std::string key;
    {
        CharacterStore store(path.string());
        key = store.put(R"({"id":"a"})");
    }
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    CHECK(sqlite3_exec(db, "UPDATE definition_revisions SET text = '{}';", nullptr, nullptr, nullptr) != SQLITE_OK);
    CHECK(sqlite3_exec(db, "DELETE FROM definition_revisions;", nullptr, nullptr, nullptr) != SQLITE_OK);
    sqlite3_close(db);
    CharacterStore reopened(path.string());
    CHECK(reopened.get(key).status == RevisionStatus::Found);
}

TEST_CASE("a revision damaged outside the application is detected on reading", "[storage][revisions][mig018]") {
    const auto path = std::filesystem::temp_directory_path() / "grimoire-revisions-damaged.db";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    std::string key;
    {
        CharacterStore store(path.string());
        key = store.put(R"({"id":"a"})");
    }
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
    // someone drops the guard and edits the file directly
    REQUIRE(sqlite3_exec(db, "DROP TRIGGER revisions_no_update; UPDATE definition_revisions SET text = '{\"id\":\"b\"}';", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    sqlite3_close(db);
    CharacterStore reopened(path.string());
    const RevisionLookup lookup = reopened.get(key);
    CHECK(lookup.status == RevisionStatus::Invalid);
    CHECK(lookup.text.empty());
}

// ── removing a character removes its history too ───────────────────────────────────────────────────────────────────────────

TEST_CASE("removing a character removes its history and no one else's", "[storage][timeline]") {
    CharacterStore store(":memory:");
    store.save("char-a", "A", 1, "{}");
    store.save("char-b", "B", 1, "{}");
    store.recordTimelineEntry("char-a", "Damage", 1000, "combat");
    store.recordTimelineEntry("char-a", "Short rest", 2000, "rest");
    store.recordTimelineEntry("char-b", "Healing", 1500, "combat");

    REQUIRE(store.remove("char-a"));
    CHECK(store.timelineFor("char-a").empty());
    REQUIRE(store.timelineFor("char-b").size() == 1);   // the other character's history is its own
    CHECK(store.load("char-b").has_value());
}

TEST_CASE("a character is not removed if its history cannot be", "[storage][timeline]") {
    const auto path = std::filesystem::temp_directory_path() / "grimoire-store-remove-atomic.db";
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
    {
        CharacterStore store(path.string());
        store.save("char-a", "A", 1, "{}");
        store.recordTimelineEntry("char-a", "Damage", 1000, "combat");
        // the history refuses to be deleted (a trigger added from outside stands in for any failure at that step)
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(sqlite3_exec(db, "CREATE TRIGGER no_history_delete BEFORE DELETE ON character_timeline BEGIN SELECT RAISE(ABORT, 'kept'); END;", nullptr,
                             nullptr, nullptr) == SQLITE_OK);
        sqlite3_close(db);

        CHECK_THROWS_AS(store.remove("char-a"), std::runtime_error);
        CHECK(store.load("char-a").has_value());          // the character is still there: it went back with the history
        CHECK(store.timelineFor("char-a").size() == 1);
    }
    std::filesystem::remove(path);
    std::filesystem::remove(path.string() + "-wal");
    std::filesystem::remove(path.string() + "-shm");
}

TEST_CASE("the history of characters that are gone is removed, and that of characters that are here is kept", "[storage][timeline]") {
    CharacterStore store(":memory:");
    store.save("char-a", "A", 1, "{}");
    store.recordTimelineEntry("char-a", "Damage", 1000, "combat");
    store.recordTimelineEntry("ghost-1", "Old step", 500, "rest");   // left behind by a character removed long ago
    store.recordTimelineEntry("ghost-1", "Older step", 400, "rest");
    store.recordTimelineEntry("ghost-2", "Another", 300, "rest");

    CHECK(store.removeOrphanedHistory() == 3);
    CHECK(store.timelineFor("ghost-1").empty());
    CHECK(store.timelineFor("ghost-2").empty());
    CHECK(store.timelineFor("char-a").size() == 1);
    CHECK(store.removeOrphanedHistory() == 0);                      // nothing more to remove
}

// Audit of 2026-12-24, 4: a virus scanner or a second copy of the program holding the database for a moment made every write fail at once.
TEST_CASE("a write waits for another program that holds the database for a moment", "[storage]") {
    const auto path = std::filesystem::temp_directory_path() / "grimoire-store-lock-test.db";
    for (const char* end : {"", "-wal", "-shm"}) std::filesystem::remove(path.string() + end);
    {
        CharacterStore store(path.string());
        sqlite3* other = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &other) == SQLITE_OK);
        REQUIRE(sqlite3_exec(other, "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) == SQLITE_OK);
        std::thread letsGo([other] {
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
            sqlite3_exec(other, "COMMIT", nullptr, nullptr, nullptr);
        });
        CHECK_NOTHROW(store.save("a", "Aria", 1, "{}"));
        letsGo.join();
        sqlite3_close(other);
        CHECK(store.load("a").has_value());
    }
    for (const char* end : {"", "-wal", "-shm"}) std::filesystem::remove(path.string() + end);
}
