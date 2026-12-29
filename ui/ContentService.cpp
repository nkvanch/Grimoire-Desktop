#include "ui/ContentService.h"
#include "core/io/JsonMembers.h"

#include "ui/RulesetService.h"
#include "core/app/PackManagement.h"
#include "core/io/PackVerifier.h"
#include "core/app/AppRulesets.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/io/JsonParse.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

#include <algorithm>

using namespace grimoire;

ContentService& ContentService::instance() {
    static ContentService service;
    return service;
}

ContentService::ContentService() {
    loadPacks();
    try {
        // GRIMOIRE_HOMEBREW_DB points the library somewhere else (":memory:" for a throwaway one), for tests and screenshots
        const QString override = qEnvironmentVariable("GRIMOIRE_HOMEBREW_DB");
        if (!override.isEmpty()) {
            library_ = std::make_unique<HomebrewStore>(override.toStdString());
        } else {
            const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
            QDir().mkpath(dir);
            library_ = std::make_unique<HomebrewStore>((dir + "/homebrew.db").toStdString());
        }
        reloadHomebrew();
    } catch (const std::exception& e) {
        problem_ = QStringLiteral("Homebrew cannot be saved on this computer: %1").arg(e.what());
    }
}

// The packs that ship beside the program. Only a pack whose content hash and signature check out is used.
void ContentService::loadPacks() {
    // the packs that ship, then the ones the person keeps in their own data folder (content they own that is not part of the program:
    // GRIMOIRE_PACKS_DIR replaces that folder, for tests); each must be intact and signed by a trusted key
    QList<QDir> folders{QDir(QCoreApplication::applicationDirPath() + "/packs")};
#ifdef Q_OS_MACOS
    folders << QDir(QCoreApplication::applicationDirPath() + "/../Resources/packs");   // in the Mac app: Grimoire.app/Contents/Resources
#endif
    const QString own = qEnvironmentVariable("GRIMOIRE_PACKS_DIR");
    folders << QDir(own.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/packs" : own);
    for (const QDir& dir : folders) {
        for (const QFileInfo& info : dir.entryInfoList({"*.json", "*.grimoire-pack"}, QDir::Files, QDir::Name)) {
            QFile f(info.absoluteFilePath());
            if (!f.open(QIODevice::ReadOnly)) continue;
            const std::string text = f.readAll().toStdString();
            try {
                const OrderedJson pack = grimoire::parseJson(text);
                if (verifyPack(nlohmann::json(pack)).trusted()) catalog_.addPack(pack);
            } catch (const std::exception&) {
                // an unreadable pack is skipped
            }
        }
    }
}

void ContentService::reloadHomebrew() {
    ++generation_;
    catalog_.clearHomebrew();
    if (!library_) return;
    for (const auto& record : offered()) catalog_.setHomebrew(record.type, record.json);
    // the rulesets the person's packages declare (MIG-019): named and taggable, never playable
    std::vector<OrderedJson> declared;
    for (const auto& record : offered(kRulesetRecordType)) declared.push_back(record.json);
    std::sort(declared.begin(), declared.end(), [](const OrderedJson& a, const OrderedJson& b) { return textMember(a, "id") < textMember(b, "id"); });
    RulesetService::instance().setDeclarations(declared);
}

ContentService::Resolution ContentService::sharedResolution() {
    Resolution out;
    out.catalog = std::shared_ptr<const ItemCatalog>(&catalog_, [](const ItemCatalog*) {});   // not owned: the service outlives every character
    return out;
}

ContentService::Resolution ContentService::resolveFor(const OrderedJson& entity, const RevisionStore& revisions) {
    const std::optional<DependencyLock> lock = pinnedLockOf(entity);
    if (!lock) return sharedResolution();   // not pinned: resolved against what is installed, and nothing to say
    // the same lock and the same references against the same installed content resolve the same way
    std::string key = textMember(entity, "id") + "|" + lock->toJson().dump() + "|" + std::to_string(generation_) + "|" +
                      std::to_string(reinterpret_cast<uintptr_t>(&revisions));   // and the store it was read from
    for (const auto& ref : definitionsOf(entity, catalog_)) key += "|" + ref.key();
    const auto cached = resolutions_.find(key);
    if (cached != resolutions_.end()) return cached->second;

    const PinnedResolution found = resolvePinnedContent(entity, catalog_, revisions);
    Resolution out = sharedResolution();
    out.pinned = true;
    out.issues = found.issues;
    out.exact = found.issues.empty();
    if (!found.records.empty()) {
        auto copy = std::make_shared<ItemCatalog>(catalog_);
        applyPinnedContent(*copy, lock->rulesetId, found);
        out.catalog = copy;
    }
    // only a resolution that found everything is kept: one that did not depends on what the store holds, which can change without the key changing
    if (out.exact) {
        if (resolutions_.size() > 16) resolutions_.clear();
        resolutions_[key] = out;
    }
    return out;
}

OperationCheck ContentService::checkOperationsFor(const OrderedJson& entity, const std::vector<std::string>& operations, const RevisionStore& revisions) {
    static const OperationRegistry registry = dnd5eOperations();
    return grimoire::checkOperationsFor(entity, registry, operations, catalog_, revisions);
}

std::vector<HomebrewRecord> ContentService::offered(const std::string& type) const {
    if (!library_) return {};
    std::vector<HomebrewRecord> records = library_->list(type);
    const std::set<RecordRef> hidden = hiddenRecords(library_->listInstalledPackages());
    if (!hidden.empty()) {
        records.erase(std::remove_if(records.begin(), records.end(), [&](const HomebrewRecord& r) { return hidden.count({r.type, r.id}) > 0; }), records.end());
    }
    return records;
}

std::vector<OrderedJson> ContentService::installedSchemas() const {
    std::vector<OrderedJson> out;
    if (!library_) return out;
    for (const auto& record : offered("schema")) out.push_back(record.json);
    // the library lists newest first; the bundle is built in a stable order whatever was saved last
    std::sort(out.begin(), out.end(), [](const OrderedJson& a, const OrderedJson& b) { return textMember(a, "id") < textMember(b, "id"); });
    return out;
}

std::shared_ptr<const SchemaBundle> ContentService::schemas() {
    const std::vector<OrderedJson> stored = installedSchemas();
    std::string key;
    for (const auto& s : stored) key += s.dump() + "\n";
    if (!schemas_ || key != schemasBuiltFrom_) {
        schemas_ = buildAppSchemaBundle(stored);
        schemasBuiltFrom_ = key;
    }
    return schemas_;
}

namespace {
QString challengeLabel(double cr) {
    if (cr == 0.125) return QStringLiteral("1/8");
    if (cr == 0.25) return QStringLiteral("1/4");
    if (cr == 0.5) return QStringLiteral("1/2");
    return QString::number(static_cast<long long>(cr));
}
QString qsText(const std::string& s) { return QString::fromStdString(s); }
} // namespace

QVariantMap ContentService::originOf(const OrderedJson& record) {
    if (!record.is_object() || !record.contains("origin")) return {};
    const QString name = qsText(textMember(record["origin"], "name")).trimmed(), link = qsText(textMember(record["origin"], "link")).trimmed();
    if (name.isEmpty()) return {};
    const bool web = link.startsWith(QStringLiteral("https://"), Qt::CaseInsensitive) || link.startsWith(QStringLiteral("http://"), Qt::CaseInsensitive);
    return {{"name", name}, {"link", web ? link : QString()}};
}

QVariantList ContentService::monsterSearch(const QString& query, const QString& rulesetId) {
    QVariantList out;
    const QString needle = query.trimmed().toLower();
    std::vector<const OrderedJson*> hits;
    for (const OrderedJson* m : ContentService::instance().catalog().monstersFor(rulesetId.toStdString())) {
        if (needle.isEmpty() || qsText(textMember(*m, "name")).toLower().contains(needle)) hits.push_back(m);
    }
    std::stable_sort(hits.begin(), hits.end(), [](const OrderedJson* a, const OrderedJson* b) {
        const double ca = a->contains("cr") && (*a)["cr"].is_number() ? (*a)["cr"].get<double>() : 0;
        const double cb = b->contains("cr") && (*b)["cr"].is_number() ? (*b)["cr"].get<double>() : 0;
        return ca != cb ? ca < cb : textMember(*a, "name") < textMember(*b, "name");
    });
    for (const OrderedJson* m : hits) {
        QVariantMap row;
        row["id"] = qsText(textMember(*m, "id"));
        row["name"] = qsText(textMember(*m, "name"));
        const double cr = m->contains("cr") && (*m)["cr"].is_number() ? (*m)["cr"].get<double>() : 0;
        row["cr"] = QStringLiteral("CR ") + challengeLabel(cr);
        row["info"] = qsText(textMember(*m, "size")) + QLatin1Char(' ') + qsText(textMember(*m, "type"));
        const int hp = m->contains("hp") && (*m)["hp"].is_object() ? intMember((*m)["hp"], "average") : 0;
        const int ac = m->contains("ac") && (*m)["ac"].is_object() ? intMember((*m)["ac"], "value") : 0;
        row["stats"] = QStringLiteral("AC %1, %2 HP").arg(ac).arg(hp);
        out << row;
    }
    return out;
}
