#include "core/storage/CharacterStore.h"

#include <sqlite3.h>

#include <chrono>
#include <stdexcept>

namespace grimoire {

struct CharacterStore::Impl {
    sqlite3* db = nullptr;
};

namespace {

[[noreturn]] void fail(sqlite3* db, const char* what) { throw std::runtime_error(std::string(what) + ": " + (db ? sqlite3_errmsg(db) : "no database")); }

struct Statement {
    sqlite3* db;
    sqlite3_stmt* stmt = nullptr;
    Statement(sqlite3* d, const char* sql) : db(d) {
        if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) != SQLITE_OK) fail(db, "prepare");
    }
    ~Statement() { sqlite3_finalize(stmt); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;
};

void bindText(Statement& s, int index, const std::string& value) {
    if (sqlite3_bind_text(s.stmt, index, value.data(), static_cast<int>(value.size()), SQLITE_TRANSIENT) != SQLITE_OK) fail(s.db, "bind");
}

std::string columnText(sqlite3_stmt* stmt, int column) {
    const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(stmt, column));
    const int bytes = sqlite3_column_bytes(stmt, column);
    return text ? std::string(text, static_cast<size_t>(bytes)) : std::string();
}

constexpr int kLockWaitMs = 5000;   // a virus scanner or a backup program holds the file for a moment; without a wait every write in it fails at once

} // namespace

CharacterStore::CharacterStore(const std::string& path) : impl_(std::make_unique<Impl>()) {
    if (sqlite3_open(path.c_str(), &impl_->db) != SQLITE_OK) {
        const std::string message = impl_->db ? sqlite3_errmsg(impl_->db) : "out of memory";
        sqlite3_close(impl_->db);
        throw std::runtime_error("Could not open the character database: " + message);
    }
    sqlite3_busy_timeout(impl_->db, kLockWaitMs);
    char* error = nullptr;
    const char* schema = "PRAGMA journal_mode=WAL;"
                         "CREATE TABLE IF NOT EXISTS characters ("
                         "  id TEXT PRIMARY KEY NOT NULL,"
                         "  name TEXT NOT NULL,"
                         "  level INTEGER NOT NULL,"
                         "  updatedAt INTEGER NOT NULL,"
                         "  document TEXT NOT NULL"
                         ");"
                         "CREATE TABLE IF NOT EXISTS character_timeline ("
                         "  id INTEGER PRIMARY KEY AUTOINCREMENT,"
                         "  entityId TEXT NOT NULL,"
                         "  label TEXT NOT NULL,"
                         "  timestamp INTEGER NOT NULL,"
                         "  category TEXT,"
                         "  summary TEXT NOT NULL DEFAULT ''"
                         ");"
                         "CREATE INDEX IF NOT EXISTS idx_timeline_entityId ON character_timeline (entityId);"
                         "CREATE TABLE IF NOT EXISTS rule_profiles ("
                         "  id TEXT PRIMARY KEY NOT NULL,"
                         "  name TEXT NOT NULL,"
                         "  baseRulesetId TEXT NOT NULL,"
                         "  record TEXT NOT NULL,"
                         "  updatedAt INTEGER NOT NULL"
                         ");"
                         "CREATE TABLE IF NOT EXISTS definition_revisions ("
                         "  key TEXT PRIMARY KEY NOT NULL,"
                         "  text TEXT NOT NULL,"
                         "  keptAt INTEGER NOT NULL"
                         ");"
                         "CREATE TRIGGER IF NOT EXISTS revisions_no_update BEFORE UPDATE ON definition_revisions "
                         "BEGIN SELECT RAISE(ABORT, 'a kept revision is never changed'); END;"
                         "CREATE TRIGGER IF NOT EXISTS revisions_no_delete BEFORE DELETE ON definition_revisions "
                         "BEGIN SELECT RAISE(ABORT, 'a kept revision is never deleted'); END;";
    if (sqlite3_exec(impl_->db, schema, nullptr, nullptr, &error) != SQLITE_OK) {
        const std::string message = error ? error : "unknown error";
        sqlite3_free(error);
        throw std::runtime_error("Could not prepare the character database: " + message);
    }
    // a database from before timeline summaries (MIG-017): the history it holds stays, with no summary
    if (sqlite3_exec(impl_->db, "SELECT summary FROM character_timeline LIMIT 0;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        if (sqlite3_exec(impl_->db, "ALTER TABLE character_timeline ADD COLUMN summary TEXT NOT NULL DEFAULT '';", nullptr, nullptr, &error) != SQLITE_OK) {
            const std::string message = error ? error : "unknown error";
            sqlite3_free(error);
            throw std::runtime_error("Could not update the character database: " + message);
        }
    }
}

CharacterStore::~CharacterStore() {
    if (impl_ && impl_->db) sqlite3_close(impl_->db);
}

void CharacterStore::save(const std::string& id, const std::string& name, int level, const std::string& documentText) {
    Statement s(impl_->db, "INSERT INTO characters (id, name, level, updatedAt, document) VALUES (?1, ?2, ?3, ?4, ?5) "
                           "ON CONFLICT(id) DO UPDATE SET name=excluded.name, level=excluded.level, updatedAt=excluded.updatedAt, document=excluded.document;");
    bindText(s, 1, id);
    bindText(s, 2, name);
    sqlite3_bind_int(s.stmt, 3, level);
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    sqlite3_bind_int64(s.stmt, 4, static_cast<sqlite3_int64>(now));
    bindText(s, 5, documentText);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "save");
}

void CharacterStore::rewriteDocument(const std::string& id, const std::string& documentText) {
    Statement s(impl_->db, "UPDATE characters SET document = ?2 WHERE id = ?1;");
    bindText(s, 1, id);
    bindText(s, 2, documentText);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "rewriteDocument");
}

std::optional<std::string> CharacterStore::load(const std::string& id) const {
    Statement s(impl_->db, "SELECT document FROM characters WHERE id = ?1;");
    bindText(s, 1, id);
    const int rc = sqlite3_step(s.stmt);
    if (rc == SQLITE_ROW) return columnText(s.stmt, 0);
    if (rc == SQLITE_DONE) return std::nullopt;
    fail(impl_->db, "load");
}

std::vector<StoredCharacterSummary> CharacterStore::list() const {
    Statement s(impl_->db, "SELECT id, name, level, updatedAt FROM characters ORDER BY updatedAt DESC, name ASC;");
    std::vector<StoredCharacterSummary> out;
    while (true) {
        const int rc = sqlite3_step(s.stmt);
        if (rc == SQLITE_DONE) break;
        if (rc != SQLITE_ROW) fail(impl_->db, "list");
        out.push_back({columnText(s.stmt, 0), columnText(s.stmt, 1), sqlite3_column_int(s.stmt, 2), sqlite3_column_int64(s.stmt, 3)});
    }
    return out;
}

// the character and its history go together, in one transaction: if the history cannot be deleted the character is not either
bool CharacterStore::remove(const std::string& id) {
    auto run = [&](const char* sql) {
        char* error = nullptr;
        if (sqlite3_exec(impl_->db, sql, nullptr, nullptr, &error) != SQLITE_OK) {
            const std::string message = error ? error : "unknown error";
            sqlite3_free(error);
            throw std::runtime_error("remove: " + message);
        }
    };
    run("BEGIN IMMEDIATE;");
    try {
        bool removed = false;
        {
            Statement s(impl_->db, "DELETE FROM characters WHERE id = ?1;");
            bindText(s, 1, id);
            if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "remove");
            removed = sqlite3_changes(impl_->db) > 0;
        }
        {
            Statement s(impl_->db, "DELETE FROM character_timeline WHERE entityId = ?1;");
            bindText(s, 1, id);
            if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "remove");
        }
        run("COMMIT;");
        return removed;
    } catch (...) {
        sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
        throw;
    }
}

void CharacterStore::recordTimelineEntry(const std::string& entityId, const std::string& label, int64_t timestampMs, const std::string& category,
                                         const std::string& summary) {
    Statement s(impl_->db, "INSERT INTO character_timeline (entityId, label, timestamp, category, summary) VALUES (?1, ?2, ?3, ?4, ?5);");
    bindText(s, 1, entityId);
    bindText(s, 2, label);
    sqlite3_bind_int64(s.stmt, 3, static_cast<sqlite3_int64>(timestampMs));
    bindText(s, 4, category);
    bindText(s, 5, summary);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "recordTimelineEntry");
}

std::vector<CharacterStore::TimelineRow> CharacterStore::timelineFor(const std::string& entityId) const {
    Statement s(impl_->db, "SELECT id, label, timestamp, category, summary FROM character_timeline WHERE entityId = ?1 ORDER BY id DESC;");
    bindText(s, 1, entityId);
    std::vector<TimelineRow> out;
    while (true) {
        const int rc = sqlite3_step(s.stmt);
        if (rc == SQLITE_DONE) break;
        if (rc != SQLITE_ROW) fail(impl_->db, "timelineFor");
        out.push_back({sqlite3_column_int64(s.stmt, 0), columnText(s.stmt, 1), sqlite3_column_int64(s.stmt, 2), columnText(s.stmt, 3), columnText(s.stmt, 4)});
    }
    return out;
}

int CharacterStore::removeOrphanedHistory() {
    Statement s(impl_->db, "DELETE FROM character_timeline WHERE entityId NOT IN (SELECT id FROM characters);");
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "removeOrphanedHistory");
    return sqlite3_changes(impl_->db);
}

void CharacterStore::saveRuleProfile(const std::string& id, const std::string& name, const std::string& baseRulesetId, const std::string& recordJsonText) {
    Statement s(impl_->db, "INSERT INTO rule_profiles (id, name, baseRulesetId, record, updatedAt) VALUES (?1, ?2, ?3, ?4, ?5) "
                           "ON CONFLICT(id) DO UPDATE SET name=excluded.name, baseRulesetId=excluded.baseRulesetId, record=excluded.record, "
                           "updatedAt=excluded.updatedAt;");
    bindText(s, 1, id);
    bindText(s, 2, name);
    bindText(s, 3, baseRulesetId);
    bindText(s, 4, recordJsonText);
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    sqlite3_bind_int64(s.stmt, 5, static_cast<sqlite3_int64>(now));
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "saveRuleProfile");
}

std::vector<std::string> CharacterStore::ruleProfileRecords() const {
    Statement s(impl_->db, "SELECT record FROM rule_profiles ORDER BY updatedAt DESC;");
    std::vector<std::string> out;
    while (true) {
        const int rc = sqlite3_step(s.stmt);
        if (rc == SQLITE_DONE) break;
        if (rc != SQLITE_ROW) fail(impl_->db, "ruleProfileRecords");
        out.push_back(columnText(s.stmt, 0));
    }
    return out;
}

std::string CharacterStore::put(const std::string& text) {
    const std::string key = revisionKeyOf(text);
    Statement s(impl_->db, "INSERT OR IGNORE INTO definition_revisions (key, text, keptAt) VALUES (?1, ?2, ?3);");
    bindText(s, 1, key);
    bindText(s, 2, text);
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    sqlite3_bind_int64(s.stmt, 3, static_cast<sqlite3_int64>(now));
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "put");
    return key;
}

std::optional<std::string> CharacterStore::readStored(const std::string& key) const {
    Statement s(impl_->db, "SELECT text FROM definition_revisions WHERE key = ?1;");
    bindText(s, 1, key);
    const int rc = sqlite3_step(s.stmt);
    if (rc == SQLITE_ROW) return columnText(s.stmt, 0);
    if (rc != SQLITE_DONE) fail(impl_->db, "readStored");
    return std::nullopt;
}

bool CharacterStore::deleteRuleProfile(const std::string& id) {
    Statement s(impl_->db, "DELETE FROM rule_profiles WHERE id = ?1;");
    bindText(s, 1, id);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "deleteRuleProfile");
    return sqlite3_changes(impl_->db) > 0;
}

} // namespace grimoire
