// CharacterViewModel, the kept characters: listing, opening, deleting and restoring them.
#include "ui/CharacterViewModelParts.h"
#include "core/io/JsonMembers.h"

using namespace grimoire;

QVariantList CharacterViewModel::findCharacters(const QString& query) const {
    QVariantList out;
    if (!store_) return out;
    const QString needle = query.trimmed().toLower();
    if (needle.isEmpty()) return out;
    for (const auto& summary : store_->list()) {
        const auto text = store_->load(summary.id);
        if (!text) continue;
        auto parsed = CharacterDocument::parse(*text);
        if (!parsed.ok()) continue;
        const OrderedJson& entity = parsed.document->entity();
        const QString name = QString::fromStdString(parsed.document->name());
        const std::string ruleset = textMember(entity, "rulesetId");

        // a spell the character has that matches what was typed
        QString note;
        if (entity.contains("spellcasting") && entity["spellcasting"].is_object()) {
            const OrderedJson& sc = entity["spellcasting"];
            for (const char* list : {"cantrips", "known", "prepared"}) {
                if (!sc.contains(list) || !sc[list].is_array()) continue;
                for (const auto& v : sc[list]) {
                    if (!v.is_string()) continue;
                    const OrderedJson* spell = content().findSpell(v.get<std::string>(), ruleset);
                    if (!spell) continue;
                    const QString spellName = QString::fromStdString(spell->value("name", std::string()));
                    if (!spellName.toLower().contains(needle)) continue;
                    const int level = spell->value("level", 0);
                    int left = 0;
                    if (level > 0 && sc.contains("slots") && sc["slots"].is_object()) {
                        for (auto it = sc["slots"].begin(); it != sc["slots"].end(); ++it) {
                            if (std::atoi(it.key().c_str()) >= level && it->is_object()) left += it->value("remaining", 0);
                        }
                    }
                    note = level > 0 ? QStringLiteral("Knows %1, %2 slot%3 left").arg(spellName).arg(left).arg(left == 1 ? "" : "s")
                                     : QStringLiteral("Knows %1").arg(spellName);
                    break;
                }
                if (!note.isEmpty()) break;
            }
        }
        if (!name.toLower().contains(needle) && note.isEmpty()) continue;

        QStringList classes;
        if (entity.contains("identity") && entity["identity"].contains("classes") && entity["identity"]["classes"].is_array()) {
            for (const auto& c : entity["identity"]["classes"]) {
                const std::string classId = textMember(c, "classId");
                const OrderedJson* def = content().findClass(classId);
                const QString label =
                    def && def->contains("name") && (*def)["name"].is_string() ? QString::fromStdString((*def)["name"].get<std::string>()) : prettify(classId);
                classes << QStringLiteral("%1 %2").arg(label).arg(c.value("level", 0));
            }
        }
        QVariantMap row;
        row["id"] = QString::fromStdString(summary.id);
        row["name"] = name;
        row["level"] = summary.level;
        row["summary"] = classes.isEmpty() ? QStringLiteral("Level %1").arg(summary.level) : classes.join(QStringLiteral(" / "));
        row["note"] = note;
        row["current"] = document_ && document_->id() == summary.id;
        out << row;
    }
    return out;
}

void CharacterViewModel::openStored(const QString& id) {
    if (!store_) return;
    const bool wasDrafting = drafting_;
    dropDraft();
    if (!wasDrafting && document_ && document_->id() == id.toStdString()) return;
    const auto text = store_->load(id.toStdString());
    if (!text) {
        message_ = QStringLiteral("That character is no longer on this computer.");
        emit changed();
        return;
    }
    auto parsed = CharacterDocument::parse(*text);
    if (!parsed.ok()) {
        message_ = QString::fromStdString(parsed.error);
        emit changed();
        return;
    }
    document_ = std::move(parsed.document);
    clearHistory();
    message_ = QStringLiteral("Opened %1").arg(QString::fromStdString(document_->name()));
    persist();   // it is the most recent now
    refresh();
}

std::vector<std::string> CharacterViewModel::keptDocuments() const {
    std::vector<std::string> out;
    if (!store_) return out;
    for (const auto& summary : store_->list()) {
        if (auto text = store_->load(summary.id)) out.push_back(*text);
    }
    return out;
}

int64_t CharacterViewModel::keptUpdatedAt(const std::string& id) const {
    if (!store_) return 0;
    for (const auto& summary : store_->list())
        if (summary.id == id) return summary.updatedAt;
    return 0;
}

void CharacterViewModel::moveKeptToCurrentOperations() {
    if (!store_) return;
    for (const auto& summary : store_->list()) {
        const auto text = store_->load(summary.id);
        if (!text) continue;
        auto parsed = CharacterDocument::parse(*text);
        if (parsed.ok() && moveToCurrentOperations(parsed.document->entity(), operationRegistry()))
            store_->rewriteDocument(summary.id, parsed.document->serialize());
    }
}

QString CharacterViewModel::keepRestoredCopy(const CharacterDocument& restored) {
    CharacterDocument copy = restored;
    const std::string id = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    copy.entity()["id"] = id;
    // "(copy)" once: a name that already says it keeps it as it is (the phone's rule too)
    const std::string name = restored.name();
    const std::string mark = " (copy)";
    const bool marked = name.size() >= mark.size() && name.compare(name.size() - mark.size(), mark.size(), mark) == 0;
    grimoire::renameCharacter(copy, marked ? name : name + mark, &content());
    keepRestored(copy);
    return keptUpdatedAt(id) != 0 ? QString::fromStdString(id) : QString();
}

void CharacterViewModel::keepRestored(const CharacterDocument& restored) {
    if (!store_) return;
    CharacterDocument character = restored;
    moveToCurrentOperations(character.entity(), operationRegistry());   // a restored character plays by the corrected rules too (decision 1)
    try {
        store_->save(character.id(), character.name(), character.level(), character.serialize());
    } catch (const std::exception& e) {
        message_ = QStringLiteral("%1 could not be saved: %2").arg(QString::fromStdString(character.name()), QString::fromUtf8(e.what()));
        emit changed();
        return;
    }
    // the copy in memory is the restored one too, or the next save would put the old one back over it (and its history is the old one's)
    if (drafting_ && savedDocument_ && savedDocument_->id() == character.id()) {
        savedDocument_ = character;
    } else if (!drafting_ && document_ && document_->id() == character.id()) {
        document_ = character;
        clearHistory();
    }
    refresh();
}

void CharacterViewModel::keepRestoredRuleProfile(const OrderedJson& record) {
    if (!store_) return;
    auto text = [&](const char* key, const std::string& fallback) {
        return record.contains(key) && record[key].is_string() && !record[key].get<std::string>().empty() ? record[key].get<std::string>() : fallback;
    };
    const std::string id = text("id", std::string());
    if (id.empty()) return;
    store_->saveRuleProfile(id, text("name", id), text("baseRulesetId", "dnd5e-2014"), record.dump());
    refresh();
}

// ── the kept characters: the list, deleting one, putting it back ────────────────────────────────────────────────────────────────

QVariantList CharacterViewModel::storedCharacters() const {
    QVariantList out;
    if (!store_) return out;
    const std::string current = document_ ? document_->id() : std::string();
    for (const auto& summary : store_->list()) {
        QVariantMap row;
        row["id"] = QString::fromStdString(summary.id);
        row["name"] = QString::fromStdString(summary.name);
        row["level"] = summary.level;
        row["updatedAt"] = static_cast<qlonglong>(summary.updatedAt);
        row["current"] = summary.id == current;
        QString subtitle, classId, speciesName, portrait;
        int hp = -1, maxHp = -1;
        if (const auto text = store_->load(summary.id)) {
            auto parsed = CharacterDocument::parse(*text);
            if (parsed.ok()) {
                subtitle = subtitleOf(parsed.document->entity());
                const OrderedJson& identity = parsed.document->entity()["identity"];
                if (identity.is_object()) {
                    portrait = pictureIn(identity, "portraitUri");
                    classId = QString::fromStdString(textMember(identity, "classId"));
                    if (classId.isEmpty() && identity.contains("classes") && identity["classes"].is_array() && !identity["classes"].empty()) {
                        classId = QString::fromStdString(textMember(identity["classes"][0], "classId"));
                    }
                    speciesName = speciesNameOf(content(), textMember(identity, "raceId"));
                }
                const OrderedJson& pool = parsed.document->entity()["resources"]["hp"];
                if (pool.is_object()) {
                    hp = pool.value("current", 0);
                    maxHp = pool.value("maximum", 0);
                }
            }
        }
        row["subtitle"] = subtitle;
        row["portraitUri"] = portrait;
        row["classId"] = classId;
        row["className"] = classNameOf(content(), classId.toStdString());   // the first class: what the list filters by
        row["speciesName"] = speciesName;
        row["hp"] = hp;
        row["maxHp"] = maxHp;
        const QDateTime when = QDateTime::fromSecsSinceEpoch(summary.updatedAt);
        const qint64 days = when.date().daysTo(QDate::currentDate());
        row["updatedText"] = days <= 0   ? QStringLiteral("today")
                             : days == 1 ? QStringLiteral("yesterday")
                             : days < 7  ? QStringLiteral("%1 days ago").arg(days)
                                         : when.toString(QStringLiteral("d MMM yyyy"));
        out << row;
    }
    return out;
}

QString CharacterViewModel::deletedFolder() const {
    const QString override = qEnvironmentVariable("GRIMOIRE_DELETED_DIR");
    if (!override.isEmpty()) return QDir::toNativeSeparators(override);
    return QDir::toNativeSeparators(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + QStringLiteral("/deleted"));
}

QString CharacterViewModel::deleteStored(const QString& id) {
    if (!store_) return QStringLiteral("Characters are not kept on this computer right now.");
    const std::string key = id.toStdString();
    const auto text = store_->load(key);
    if (!text) return QStringLiteral("That character is no longer on this computer.");
    std::string name = "character";
    int level = 0;
    {
        auto parsed = CharacterDocument::parse(*text);
        if (parsed.ok()) {
            name = parsed.document->name();
            level = parsed.document->level();
        }
    }

    // the copy comes first: when it cannot be written, nothing is deleted
    const QString folder = deletedFolder();
    if (!QDir().mkpath(folder)) return QStringLiteral("Could not make the folder for the copy: %1").arg(folder);
    QString safe = QString::fromStdString(name);
    safe.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9 _-]")), QStringLiteral("_"));
    safe = safe.trimmed().isEmpty() ? QStringLiteral("character") : safe.trimmed();
    const QString file =
        QStringLiteral("%1/%2 (%3) %4.json").arg(folder, safe, id.left(8), QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    {
        QSaveFile out(file);   // the delete below goes ahead only once commit() says the whole copy is in place
        if (!out.open(QIODevice::WriteOnly) || out.write(QByteArray::fromStdString(*text)) != static_cast<qint64>(text->size()) || !out.commit()) {
            return QStringLiteral("Could not save a copy first, so nothing was deleted: %1").arg(file);
        }
    }

    if (!store_->remove(key)) return QStringLiteral("The character could not be deleted.");
    lastDeletedId_ = key;
    lastDeletedText_ = *text;
    lastDeletedName_ = QString::fromStdString(name);
    lastDeletedLevel_ = level;
    if (document_ && document_->id() == key) {
        document_.reset();
        name_.clear();
        subtitle_.clear();
    }
    message_ = QStringLiteral("Deleted %1. A copy is in %2").arg(lastDeletedName_, folder);
    emit storedChanged();
    emit changed();
    return {};
}

bool CharacterViewModel::undoDelete() {
    if (!store_ || lastDeletedId_.empty()) return false;
    try {
        store_->save(lastDeletedId_, lastDeletedName_.toStdString(), lastDeletedLevel_, lastDeletedText_);
    } catch (const std::exception& e) {
        message_ = QStringLiteral("Could not put it back: %1").arg(e.what());
        emit changed();
        return false;
    }
    message_ = QStringLiteral("%1 is back.").arg(lastDeletedName_);
    lastDeletedId_.clear();
    lastDeletedText_.clear();
    lastDeletedName_.clear();
    emit storedChanged();
    emit changed();
    return true;
}

QString CharacterViewModel::exportStored(const QString& id, const QUrl& file) {
    if (!store_) return QStringLiteral("Characters are not kept on this computer right now.");
    const auto text = store_->load(id.toStdString());
    if (!text) return QStringLiteral("That character is no longer on this computer.");
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QSaveFile out(path);   // put in place only when whole: a failure leaves an existing file as it was
    if (!out.open(QIODevice::WriteOnly) || out.write(QByteArray::fromStdString(*text)) != static_cast<qint64>(text->size()) || !out.commit()) {
        return QStringLiteral("Could not write %1").arg(path);
    }
    return {};
}
