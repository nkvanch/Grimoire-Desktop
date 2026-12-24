#include "core/storage/HomebrewLibrary.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/io/JsonParse.h"

#include <sqlite3.h>

#include <algorithm>
#include <chrono>
#include <set>
#include <stdexcept>

namespace grimoire {

struct HomebrewStore::Impl {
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

HomebrewRecord rowToRecord(sqlite3_stmt* stmt) {
    HomebrewRecord r;
    r.type = columnText(stmt, 0);
    r.id = columnText(stmt, 1);
    r.name = columnText(stmt, 2);
    r.rulesetId = columnText(stmt, 3);
    r.json = parseJson(columnText(stmt, 4));
    r.updatedAt = sqlite3_column_int64(stmt, 5);
    return r;
}

constexpr int kLockWaitMs = 5000;   // as CharacterStore: another program may hold the file for a moment

} // namespace

HomebrewStore::HomebrewStore(const std::string& path) : impl_(std::make_unique<Impl>()) {
    if (sqlite3_open(path.c_str(), &impl_->db) != SQLITE_OK) {
        const std::string message = impl_->db ? sqlite3_errmsg(impl_->db) : "out of memory";
        sqlite3_close(impl_->db);
        throw std::runtime_error("Could not open the homebrew library: " + message);
    }
    sqlite3_busy_timeout(impl_->db, kLockWaitMs);
    char* error = nullptr;
    const char* schema = "PRAGMA journal_mode=WAL;"
                         "CREATE TABLE IF NOT EXISTS homebrew ("
                         "  type TEXT NOT NULL,"
                         "  id TEXT NOT NULL,"
                         "  name TEXT NOT NULL,"
                         "  rulesetId TEXT NOT NULL,"
                         "  record TEXT NOT NULL,"
                         "  updatedAt INTEGER NOT NULL,"
                         "  PRIMARY KEY (type, id)"
                         ");"
                         "CREATE TABLE IF NOT EXISTS installed_packages ("
                         "  id TEXT PRIMARY KEY NOT NULL,"
                         "  name TEXT NOT NULL,"
                         "  importedAt INTEGER NOT NULL,"
                         "  itemRefs TEXT NOT NULL,"
                         "  packageVersion TEXT,"
                         "  author TEXT"
                         ");"
                         "CREATE TABLE IF NOT EXISTS homebrew_history ("
                         "  historyId INTEGER PRIMARY KEY AUTOINCREMENT,"
                         "  type TEXT NOT NULL,"
                         "  id TEXT NOT NULL,"
                         "  version INTEGER NOT NULL,"
                         "  record TEXT NOT NULL,"
                         "  savedAt INTEGER NOT NULL"
                         ");"
                         "CREATE INDEX IF NOT EXISTS idx_homebrew_history_item ON homebrew_history (type, id);";
    if (sqlite3_exec(impl_->db, schema, nullptr, nullptr, &error) != SQLITE_OK) {
        const std::string message = error ? error : "unknown error";
        sqlite3_free(error);
        throw std::runtime_error("Could not prepare the homebrew library: " + message);
    }
    // a library made before packages could be switched off has no such column: add it, with every package on
    int hasColumn = 0;
    {
        Statement probe(impl_->db, "SELECT COUNT(*) FROM pragma_table_info('installed_packages') WHERE name = 'disabled';");
        if (sqlite3_step(probe.stmt) == SQLITE_ROW) hasColumn = sqlite3_column_int(probe.stmt, 0);
    }
    if (!hasColumn &&
        sqlite3_exec(impl_->db, "ALTER TABLE installed_packages ADD COLUMN disabled INTEGER NOT NULL DEFAULT 0;", nullptr, nullptr, &error) != SQLITE_OK) {
        const std::string message = error ? error : "unknown error";
        sqlite3_free(error);
        throw std::runtime_error("Could not prepare the homebrew library: " + message);
    }
}

HomebrewStore::~HomebrewStore() {
    if (impl_ && impl_->db) sqlite3_close(impl_->db);
}

void HomebrewStore::save(const std::string& type, const OrderedJson& record) {
    const std::string id = textMember(record, "id");
    if (id.empty()) throw std::runtime_error("A homebrew record needs an id.");

    // G18: archive whatever this call is about to overwrite before touching it -- the one chokepoint every save (including a
    // package-import replace) goes through, mirroring mobile's own upsertOne. Saving the same content again replaces nothing, so
    // it archives nothing: a record with pictures is hundreds of kilobytes, and an Edit then Save with no change is common.
    if (const auto existing = load(type, id); existing && existing->json != record) {
        Statement count(impl_->db, "SELECT COUNT(*) FROM homebrew_history WHERE type = ?1 AND id = ?2;");
        bindText(count, 1, type);
        bindText(count, 2, id);
        if (sqlite3_step(count.stmt) != SQLITE_ROW) fail(impl_->db, "save");
        const int oldVersion = sqlite3_column_int(count.stmt, 0) + 1;
        Statement archive(impl_->db, "INSERT INTO homebrew_history (type, id, version, record, savedAt) VALUES (?1, ?2, ?3, ?4, ?5);");
        bindText(archive, 1, type);
        bindText(archive, 2, id);
        sqlite3_bind_int(archive.stmt, 3, oldVersion);
        bindText(archive, 4, existing->json.dump());
        const auto archivedAt = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
        sqlite3_bind_int64(archive.stmt, 5, static_cast<sqlite3_int64>(archivedAt));
        if (sqlite3_step(archive.stmt) != SQLITE_DONE) fail(impl_->db, "save");
    }

    Statement s(impl_->db, "INSERT INTO homebrew (type, id, name, rulesetId, record, updatedAt) VALUES (?1, ?2, ?3, ?4, ?5, ?6) "
                           "ON CONFLICT(type, id) DO UPDATE SET name=excluded.name, rulesetId=excluded.rulesetId, record=excluded.record, "
                           "updatedAt=excluded.updatedAt;");
    bindText(s, 1, type);
    bindText(s, 2, id);
    bindText(s, 3, textMember(record, "name"));
    bindText(s, 4, textMember(record, "rulesetId"));
    bindText(s, 5, record.dump());
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    sqlite3_bind_int64(s.stmt, 6, static_cast<sqlite3_int64>(now));
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "save");
}

void HomebrewStore::saveAll(const std::vector<std::pair<std::string, OrderedJson>>& records) {
    if (sqlite3_exec(impl_->db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) fail(impl_->db, "begin");
    try {
        for (const auto& [type, record] : records) save(type, record);
    } catch (...) {
        sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
        throw;
    }
    if (sqlite3_exec(impl_->db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) {
        sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
        fail(impl_->db, "commit");
    }
}

std::optional<HomebrewRecord> HomebrewStore::load(const std::string& type, const std::string& id) const {
    Statement s(impl_->db, "SELECT type, id, name, rulesetId, record, updatedAt FROM homebrew WHERE type = ?1 AND id = ?2;");
    bindText(s, 1, type);
    bindText(s, 2, id);
    const int rc = sqlite3_step(s.stmt);
    if (rc == SQLITE_ROW) return rowToRecord(s.stmt);
    if (rc == SQLITE_DONE) return std::nullopt;
    fail(impl_->db, "load");
}

std::vector<HomebrewRecord> HomebrewStore::list(const std::string& type) const {
    Statement s(impl_->db, type.empty()
                               ? "SELECT type, id, name, rulesetId, record, updatedAt FROM homebrew ORDER BY updatedAt DESC, name ASC;"
                               : "SELECT type, id, name, rulesetId, record, updatedAt FROM homebrew WHERE type = ?1 ORDER BY updatedAt DESC, name ASC;");
    if (!type.empty()) bindText(s, 1, type);
    std::vector<HomebrewRecord> out;
    while (true) {
        const int rc = sqlite3_step(s.stmt);
        if (rc == SQLITE_DONE) break;
        if (rc != SQLITE_ROW) fail(impl_->db, "list");
        out.push_back(rowToRecord(s.stmt));
    }
    return out;
}

bool HomebrewStore::remove(const std::string& type, const std::string& id) {
    Statement s(impl_->db, "DELETE FROM homebrew WHERE type = ?1 AND id = ?2;");
    bindText(s, 1, type);
    bindText(s, 2, id);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "remove");
    return sqlite3_changes(impl_->db) > 0;
}

// ── version history (G18) ─────────────────────────────────────────────────────────────────────────────────────────────────

std::vector<HomebrewVersion> HomebrewStore::historyFor(const std::string& type, const std::string& id) const {
    Statement s(impl_->db, "SELECT version, record, savedAt FROM homebrew_history WHERE type = ?1 AND id = ?2 ORDER BY version DESC;");
    bindText(s, 1, type);
    bindText(s, 2, id);
    std::vector<HomebrewVersion> out;
    while (true) {
        const int rc = sqlite3_step(s.stmt);
        if (rc == SQLITE_DONE) break;
        if (rc != SQLITE_ROW) fail(impl_->db, "historyFor");
        HomebrewVersion v;
        v.version = sqlite3_column_int(s.stmt, 0);
        v.record = parseJson(columnText(s.stmt, 1));
        v.savedAt = sqlite3_column_int64(s.stmt, 2);
        out.push_back(v);
    }
    return out;
}

// ── installed packages (G17) ──────────────────────────────────────────────────────────────────────────────────────────────

void HomebrewStore::recordInstalledPackage(const std::string& id, const std::string& name, const OrderedJson& itemRefs, const std::string& packageVersion,
                                           const std::string& author) {
    Statement s(impl_->db, "INSERT INTO installed_packages (id, name, importedAt, itemRefs, packageVersion, author) VALUES (?1, ?2, ?3, ?4, ?5, ?6) "
                           "ON CONFLICT(id) DO UPDATE SET name=excluded.name, importedAt=excluded.importedAt, itemRefs=excluded.itemRefs, "
                           "packageVersion=excluded.packageVersion, author=excluded.author;");
    bindText(s, 1, id);
    bindText(s, 2, name);
    const auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    sqlite3_bind_int64(s.stmt, 3, static_cast<sqlite3_int64>(now));
    bindText(s, 4, itemRefs.dump());
    bindText(s, 5, packageVersion);
    bindText(s, 6, author);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "recordInstalledPackage");
}

std::string packageRowId(const std::vector<InstalledPackage>& installed, const std::string& id, const std::string& author) {
    for (const auto& p : installed)
        if (p.id == id) return p.author == author ? id : id + " by " + (author.empty() ? std::string("no author") : author);
    return id;
}

std::vector<InstalledPackage> HomebrewStore::listInstalledPackages() const {
    Statement s(impl_->db, "SELECT id, name, importedAt, itemRefs, packageVersion, author, disabled FROM installed_packages ORDER BY importedAt DESC;");
    std::vector<InstalledPackage> out;
    while (true) {
        const int rc = sqlite3_step(s.stmt);
        if (rc == SQLITE_DONE) break;
        if (rc != SQLITE_ROW) fail(impl_->db, "listInstalledPackages");
        InstalledPackage p;
        p.id = columnText(s.stmt, 0);
        p.name = columnText(s.stmt, 1);
        p.importedAt = sqlite3_column_int64(s.stmt, 2);
        p.itemRefs = parseJson(columnText(s.stmt, 3));
        p.packageVersion = columnText(s.stmt, 4);
        p.author = columnText(s.stmt, 5);
        p.disabled = sqlite3_column_int(s.stmt, 6) != 0;
        out.push_back(p);
    }
    return out;
}

bool HomebrewStore::removeInstalledPackage(const std::string& id) {
    Statement s(impl_->db, "DELETE FROM installed_packages WHERE id = ?1;");
    bindText(s, 1, id);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "removeInstalledPackage");
    return sqlite3_changes(impl_->db) > 0;
}

bool HomebrewStore::setPackageDisabled(const std::string& id, bool disabled) {
    Statement s(impl_->db, "UPDATE installed_packages SET disabled = ?2 WHERE id = ?1;");
    bindText(s, 1, id);
    sqlite3_bind_int(s.stmt, 2, disabled ? 1 : 0);
    if (sqlite3_step(s.stmt) != SQLITE_DONE) fail(impl_->db, "setPackageDisabled");
    return sqlite3_changes(impl_->db) > 0;
}

bool HomebrewStore::removePackageWithRecords(const std::string& id, const std::vector<std::pair<std::string, std::string>>& records) {
    if (sqlite3_exec(impl_->db, "BEGIN IMMEDIATE;", nullptr, nullptr, nullptr) != SQLITE_OK) fail(impl_->db, "begin");
    try {
        for (const auto& [type, recordId] : records) remove(type, recordId);
        const bool had = removeInstalledPackage(id);
        if (sqlite3_exec(impl_->db, "COMMIT;", nullptr, nullptr, nullptr) != SQLITE_OK) fail(impl_->db, "commit");
        return had;
    } catch (...) {
        sqlite3_exec(impl_->db, "ROLLBACK;", nullptr, nullptr, nullptr);
        throw;
    }
}

// ── packages ───────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// the `homebrew` array each type is filed in, in the order the phone app's envelope lists them
const std::vector<std::pair<std::string, std::string>>& arrayKeys() {
    static const std::vector<std::pair<std::string, std::string>> keys = {
        {"race", "races"}, {"subrace", "subraces"}, {"class", "classes"},          {"subclass", "subclasses"},
        {"item", "items"}, {"spell", "spells"},     {"background", "backgrounds"}, {"feature", "features"},
        {"feat", "feats"}, {"monster", "monsters"}, {"condition", "conditions"},   {"spellList", "spellLists"},
    };
    return keys;
}

} // namespace

std::string exportPackage(const std::vector<HomebrewRecord>& records, const PackageMeta& meta, const std::set<std::string>& dependencyKeys) {
    int64_t now = meta.nowMs;
    if (now == 0) now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();

    OrderedJson homebrew = OrderedJson::object();
    OrderedJson contents = OrderedJson::array();
    std::vector<std::string> rulesets;
    for (const auto& [type, key] : arrayKeys()) {
        OrderedJson list = OrderedJson::array();
        for (const auto& r : records) {
            if (r.type != type) continue;
            list.push_back(r.json);
            OrderedJson ref = OrderedJson::object();
            ref["type"] = type;
            ref["id"] = r.id;
            ref["name"] = r.name;
            if (!r.rulesetId.empty()) {
                ref["rulesetId"] = r.rulesetId;
                if (std::find(rulesets.begin(), rulesets.end(), r.rulesetId) == rulesets.end()) rulesets.push_back(r.rulesetId);
            }
            ref["included"] = dependencyKeys.count(type + ":" + r.id) ? "dependency" : "selected";
            contents.push_back(ref);
        }
        if (!list.empty()) homebrew[key] = list;
    }

    // A record whose type has no table above used to vanish from the export without a word. It is carried whole in a top-level
    // section instead: the phone app blocks an unknown member inside `homebrew` (packageValidation.ts) but ignores an unknown
    // top-level one, so these stay out of `homebrew` and `contents` and cannot stop a phone import.
    OrderedJson generic = OrderedJson::array();
    for (const auto& r : records) {
        const auto& keys = arrayKeys();
        if (std::any_of(keys.begin(), keys.end(), [&](const auto& k) { return k.first == r.type; })) continue;
        OrderedJson entry = OrderedJson::object();
        entry["type"] = r.type;
        entry["id"] = r.id;
        entry["name"] = r.name;
        if (!r.rulesetId.empty()) {
            entry["rulesetId"] = r.rulesetId;
            if (std::find(rulesets.begin(), rulesets.end(), r.rulesetId) == rulesets.end()) rulesets.push_back(r.rulesetId);
        }
        entry["record"] = r.json;
        generic.push_back(entry);
    }

    OrderedJson pack = OrderedJson::object();
    pack["formatVersion"] = 1;
    pack["schemaVersion"] = 1;
    pack["packType"] = "content-pack";
    pack["createdAt"] = now;
    pack["modifiedAt"] = now;
    pack["appVersion"] = meta.appVersion;
    pack["deviceId"] = nullptr;
    pack["characters"] = OrderedJson::array();
    pack["homebrew"] = homebrew;
    pack["packageId"] = meta.packageId.empty() ? "pkg_" + std::to_string(now) + "_desktop" : meta.packageId;
    pack["name"] = meta.name;
    if (!meta.author.empty()) pack["author"] = meta.author;
    if (!meta.description.empty()) pack["description"] = meta.description;
    pack["packageVersion"] = meta.packageVersion;
    OrderedJson compat = OrderedJson::array();
    for (const auto& r : rulesets) compat.push_back(r);
    pack["compatibleRulesets"] = compat;
    pack["contents"] = contents;
    pack["media"] = OrderedJson::array();
    if (!generic.empty()) pack["genericDefinitions"] = generic;
    return pack.dump(2);
}

} // namespace grimoire
