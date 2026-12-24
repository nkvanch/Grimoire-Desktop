#include "ui/CampaignViewModel.h"
#include "core/io/JsonMembers.h"
#include "ui/CampaignPagesModel.h"
#include "ui/CampaignPictures.h"

#include "ui/ContentService.h"
#include "ui/RulesetService.h"
#include "core/app/CampaignContent.h"
#include "ui/KeptFile.h"
#include "ui/LiveSession.h"
#include "ui/DeviceIdentity.h"
#include "core/ruleset/dnd5e/live/SessionPrep.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include <QSettings>
#include "core/ruleset/dnd5e/live/Encounter.h"
#include "core/ruleset/dnd5e/live/PreparedFight.h"
#include "core/storage/CharacterStore.h"
#include "core/io/JsonParse.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonDocument>
#include <QLocale>
#include <QStandardPaths>

#include <algorithm>

using namespace grimoire;

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

QString whenText(int64_t seconds) {
    if (seconds <= 0) return {};
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(seconds).date(), QLocale::ShortFormat);
}

OrderedJson toJson(const QVariantMap& map) {
    const QByteArray bytes = QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact);
    return grimoire::parseJson(bytes.toStdString());
}

QVariantMap toMap(const OrderedJson& json) { return QJsonDocument::fromJson(QByteArray::fromStdString(json.dump())).toVariant().toMap(); }

} // namespace

CampaignViewModel::CampaignViewModel(QObject* parent) : QObject(parent), pages_(new CampaignPagesModel(*this)) {
    connect(this, &CampaignViewModel::changed, this, &CampaignViewModel::textsChanged);
    try {
        const QString override = qEnvironmentVariable("GRIMOIRE_CHARACTER_DB");
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dir);
        characters_ = std::make_unique<CharacterStore>((override.isEmpty() ? dir + "/characters.db" : override).toStdString());
    } catch (const std::exception&) {
        characters_.reset();
    }
    load();
    if (!book_.campaigns.empty()) selectedId_ = qs(book_.campaigns.front().id);
    rebuild();
}

CampaignViewModel::~CampaignViewModel() = default;

int64_t CampaignViewModel::now() const { return QDateTime::currentSecsSinceEpoch(); }

void CampaignViewModel::load() {
    const QString path = LiveSession::campaignsPath();
    if (path.isEmpty()) return;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return;
    try {
        book_ = CampaignBook::fromJson(grimoire::parseJson(in.readAll().toStdString()));
    } catch (const std::exception&) {
        // unreadable: start empty, but put the file aside first. The next save writes this path, and would otherwise write over the only copy there is.
        book_ = CampaignBook();
        in.close();
        message_ = QStringLiteral("The campaigns file could not be read, so it was put aside as %1 and the list starts empty.").arg(keptfile::putAside(path));
    }
}

void CampaignViewModel::save() {
    const QString path = LiveSession::campaignsPath();
    if (path.isEmpty()) return;
    if (const QString why = keptfile::write(path, book_.toJson().dump(2)); !why.isEmpty())
        message_ = QStringLiteral("Could not save the campaigns: %1").arg(why);
}

QVariantMap CampaignViewModel::activeCampaign() const {
    QVariantMap out;
    const Campaign* c = book_.activeOrRecent();
    if (!c) return out;
    int activeQuests = 0;
    for (const auto& q : c->quests)
        if (q.status == "active") ++activeQuests;
    out["id"] = qs(c->id);
    out["name"] = qs(c->name);
    out["marked"] = c->id == book_.activeId;
    out["activeQuests"] = activeQuests;
    out["partyCount"] = static_cast<int>(c->party.size());
    out["lastEntry"] = c->sessionLog.empty() ? QString() : qs(c->sessionLog.back().text);   // kept newest-last
    return out;
}

grimoire::OrderedJson CampaignViewModel::bookJson() const { return book_.toJson(); }

grimoire::OrderedJson CampaignViewModel::bookJsonWithPictures() const {
    QStringList names;
    for (const auto& c : book_.campaigns)
        for (const auto& p : c.pages)
            if (!p.picture.empty()) names << qs(p.picture);
    OrderedJson out = bookJson();
    if (OrderedJson pictures = campaignpictures::toJson(names); !pictures.empty()) out["pictures"] = pictures;
    return out;
}

namespace {
std::vector<grimoire::FightMonster> fightMonstersFrom(const QVariantList& rows) {
    std::vector<grimoire::FightMonster> out;
    for (const QVariant& v : rows) {
        const QVariantMap m = v.toMap();
        if (m.value("monsterId").toString().isEmpty()) continue;
        out.push_back({m.value("monsterId").toString().toStdString(), m.value("count", 1).toInt(), m.value("wave").toString().toStdString()});
    }
    return out;
}
std::vector<grimoire::FightWave> fightWavesFrom(const QVariantList& rows) {
    std::vector<grimoire::FightWave> out;
    for (const QVariant& v : rows) {
        const QVariantMap w = v.toMap();
        if (w.value("id").toString().isEmpty()) continue;
        const QString trigger = w.value("trigger", QStringLiteral("manual")).toString();
        out.push_back({w.value("id").toString().toStdString(), w.value("name").toString().trimmed().toStdString(),
                       trigger == QStringLiteral("round") || trigger == QStringLiteral("descriptive") ? trigger.toStdString() : std::string("manual"),
                       std::max(0, w.value("round", 0).toInt()), w.value("note").toString().trimmed().toStdString()});
        if (out.back().name.empty()) out.back().name = "Reinforcements";
    }
    return out;
}
const SavedEncounter* fightIn(const Campaign* c, const QString& encounterId) {
    if (!c) return nullptr;
    for (const auto& e : c->encounters)
        if (e.id == encounterId.toStdString()) return &e;
    return nullptr;
}
}   // namespace

QVariantList CampaignViewModel::findMonsters(const QString& query) const { return ContentService::monsterSearch(query); }

QString CampaignViewModel::prepareEncounter(const QString& campaignId, const QString& name, const QString& notes, const QVariantList& monsters,
                                            const QVariantList& waves) {
    const auto list = fightMonstersFrom(monsters);
    if (list.empty()) {
        message_ = QStringLiteral("Add at least one monster to the fight.");
        emit changed();
        return {};
    }
    const std::string title = name.trimmed().isEmpty() ? std::string("Prepared fight") : name.trimmed().toStdString();
    const Encounter fight = prepareFight(title, list, ContentService::instance().catalog(), fightWavesFrom(waves));
    const std::string id = book_.saveEncounter(campaignId.toStdString(), title, fight.toJson(), now());
    if (id.empty()) return {};
    for (auto& e : book_.find(campaignId.toStdString())->encounters) {
        if (e.id == id) {
            e.prepared = true;
            e.notes = notes.toStdString();
        }
    }
    message_ = QStringLiteral("Prepared the fight.");
    save();
    rebuild();
    return QString::fromStdString(id);
}

QString CampaignViewModel::updatePreparedEncounter(const QString& campaignId, const QString& encounterId, const QString& name, const QString& notes,
                                                   const QVariantList& monsters, const QVariantList& waves) {
    const auto list = fightMonstersFrom(monsters);
    if (list.empty()) return QStringLiteral("Add at least one monster to the fight.");
    const Encounter fight = prepareFight(name.trimmed().toStdString(), list, ContentService::instance().catalog(), fightWavesFrom(waves));
    if (!book_.updateEncounter(campaignId.toStdString(), encounterId.toStdString(), name.toStdString(), notes.toStdString(), fight.toJson(), now())) {
        return QStringLiteral("Only a fight prepared here can be edited; one put aside from the tracker keeps what happened in it.");
    }
    save();
    rebuild();
    return {};
}

QVariantList CampaignViewModel::encounterMonsters(const QString& campaignId, const QString& encounterId) const {
    QVariantList out;
    const SavedEncounter* fight = fightIn(book_.find(campaignId.toStdString()), encounterId);
    if (!fight) return out;
    const auto library = ContentService::instance().catalog().monstersFor("dnd5e-2014");
    for (const auto& m : fightMonsters(fight->data)) {
        const OrderedJson* record = nullptr;
        for (const OrderedJson* r : library)
            if (textMember(*r, "id") == m.monsterId) {
                record = r;
                break;
            }
        out << QVariantMap{{"monsterId", qs(m.monsterId)},
                           {"name", record ? qs(textMember(*record, "name", m.monsterId)) : qs(m.monsterId)},
                           {"count", m.count},
                           {"installed", record != nullptr},
                           {"wave", qs(m.wave)}};
    }
    return out;
}

QVariantList CampaignViewModel::encounterWaves(const QString& campaignId, const QString& encounterId) const {
    QVariantList out;
    const SavedEncounter* fight = fightIn(book_.find(campaignId.toStdString()), encounterId);
    if (!fight) return out;
    for (const auto& w : fightWaves(fight->data)) {
        out << QVariantMap{{"id", qs(w.id)}, {"name", qs(w.name)}, {"trigger", qs(w.trigger)}, {"round", w.triggerRound}, {"note", qs(w.triggerNote)}};
    }
    return out;
}

QString CampaignViewModel::exportEncounter(const QString& campaignId, const QString& encounterId, const QUrl& file) {
    // a refusal is said on the page too: the file dialog that asked has nothing to show it in
    auto refuse = [this](const QString& why) {
        message_ = why;
        emit changed();
        return why;
    };
    const SavedEncounter* fight = fightIn(book_.find(campaignId.toStdString()), encounterId);
    if (!fight) return refuse(QStringLiteral("That fight is no longer in the campaign."));
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return refuse(QStringLiteral("Could not write %1").arg(path));
    out.write(QByteArray::fromStdString(exportPreparedEncounter(*fight, campaignId.toStdString(), QDateTime::currentMSecsSinceEpoch())));
    if (!out.commit()) return refuse(QStringLiteral("Could not write %1: %2").arg(path, out.errorString()));
    message_ = QStringLiteral("Exported %1. The phone app cannot open prepared fights from a file yet.").arg(qs(fight->name));
    emit changed();
    return {};
}

int CampaignViewModel::mergeBook(const grimoire::OrderedJson& book) {
    campaignpictures::restore(memberOrNull(book, "pictures"));
    const int count = book_.merge(CampaignBook::fromJson(book));
    save();
    rebuild();
    emit pages_->boardChanged();   // the same windows, which may stand elsewhere now
    return count;
}

void CampaignViewModel::setActive(const QString& id) {
    if (book_.setActive(id.toStdString())) {
        save();
        rebuild();
    }
}

void CampaignViewModel::setSelectedId(const QString& id) {
    if (selectedId_ == id) return;
    selectedId_ = id;
    rebuild();
}

void CampaignViewModel::rebuild() {
    campaigns_.clear();
    // the most recently touched first
    std::vector<const Campaign*> order;
    for (const auto& c : book_.campaigns) order.push_back(&c);
    std::stable_sort(order.begin(), order.end(), [](const Campaign* a, const Campaign* b) { return a->updatedAt > b->updatedAt; });
    for (const Campaign* c : order) {
        QVariantMap row;
        row["id"] = qs(c->id);
        row["name"] = qs(c->name);
        row["summary"] = QStringLiteral("%1 %2 · %3 %4")
                             .arg(c->party.size())
                             .arg(c->party.size() == 1 ? "character" : "characters")
                             .arg(c->encounters.size())
                             .arg(c->encounters.size() == 1 ? "fight" : "fights");
        campaigns_ << row;
    }

    selected_.clear();
    const Campaign* c = book_.find(selectedId_.toStdString());
    if (!c) {
        if (!book_.campaigns.empty()) {
            selectedId_ = qs(order.front()->id);
            c = order.front();
        } else {
            selectedId_.clear();
        }
    }
    if (c) {
        selected_["id"] = qs(c->id);
        selected_["name"] = qs(c->name);
        QVariantList party;
        const auto kept = characters_ ? characters_->list() : std::vector<StoredCharacterSummary>();
        for (const auto& id : c->party) {
            QVariantMap row;
            row["id"] = qs(id);
            const auto it = std::find_if(kept.begin(), kept.end(), [&](const StoredCharacterSummary& s) { return s.id == id; });
            if (it != kept.end()) {
                row["name"] = qs(it->name);
                row["level"] = it->level;
                row["missing"] = false;
                // the class, for the colour of the member
                // and what the member holds that the campaign's package rules do not allow (decision 8: shown, never taken away)
                QString classId;
                QStringList notAllowed;
                if (characters_) {
                    if (const auto text = characters_->load(id)) {
                        auto parsed = CharacterDocument::parse(*text);
                        if (parsed.ok() && parsed.document->entity()["identity"].is_object()) {
                            classId = qs(textMember(parsed.document->entity()["identity"], "classId"));
                        }
                        if (parsed.ok() && ContentService::instance().library()) {
                            const OrderedJson issues =
                                roomPolicyIssues(parsed.document->entity(), c->rules, ContentService::instance().library()->listInstalledPackages());
                            for (const auto& i : issues)
                                notAllowed << qs(heldRecordName(ContentService::instance().catalog(), textMember(parsed.document->entity(), "rulesetId"),
                                                                textMember(i, "type"), textMember(i, "id")));
                        }
                    }
                }
                row["classId"] = classId;
                row["notAllowed"] = notAllowed.isEmpty() ? QString() : QStringLiteral("Not allowed here: ") + notAllowed.join(QStringLiteral(", "));
                row["notice"] = rulesetNoticeFor(c->id, id);   // on another rules version than the campaign plays
            } else {
                row["name"] = QStringLiteral("A character no longer on this computer");
                row["level"] = 0;
                row["missing"] = true;
            }
            party << row;
        }
        selected_["party"] = party;
        QVariantList encounters;
        for (const auto& e : c->encounters) {
            QVariantMap row;
            row["id"] = qs(e.id);
            row["name"] = qs(e.name);
            row["combatants"] = e.combatants;
            row["round"] = e.round;
            row["savedAt"] = whenText(e.savedAt);
            row["prepared"] = e.prepared;
            row["notes"] = qs(e.notes);
            encounters << row;
        }
        selected_["encounters"] = encounters;
        selected_["rules"] = toMap(c->rules);
        QVariantList quests;
        for (const auto& q : c->quests) {
            QVariantMap row;
            row["id"] = qs(q.id);
            row["title"] = qs(q.title);
            row["status"] = qs(q.status);
            row["notes"] = qs(q.notes);
            quests << row;
        }
        selected_["quests"] = quests;
        QVariantList sessionLog;
        for (auto it = c->sessionLog.rbegin(); it != c->sessionLog.rend(); ++it) {   // newest first
            QVariantMap row;
            row["id"] = qs(it->id);
            row["kind"] = qs(it->kind);
            row["text"] = qs(it->text);
            row["at"] = whenText(it->at);
            sessionLog << row;
        }
        selected_["sessionLog"] = sessionLog;
    }
    emit changed();
}

QString CampaignViewModel::createCampaign(const QString& name) {
    const std::string id = book_.create(name.toStdString(), now());
    // made here: this device is its DM, as on the phone, and its key lets a room seat it on proof
    book_.setDmDevice(id, deviceidentity::deviceId().toStdString(), deviceidentity::publicKeyText().toStdString(), now());
    selectedId_ = qs(id);
    message_.clear();
    save();
    rebuild();
    return qs(id);
}

void CampaignViewModel::deleteCampaign(const QString& id) {
    std::vector<std::string> pictures;
    if (const Campaign* c = book_.find(id.toStdString()))
        for (const auto& p : c->pages) pictures.push_back(p.picture);
    if (book_.remove(id.toStdString())) {
        if (selectedId_ == id) selectedId_.clear();
        save();
        for (const auto& name : pictures) pages_->forgetPicture(name);
        rebuild();
    }
}

void CampaignViewModel::rename(const QString& id, const QString& name) {
    if (book_.rename(id.toStdString(), name.toStdString(), now())) {
        save();
        rebuild();
    }
}

QString CampaignViewModel::selectedDescription() const {
    const Campaign* c = book_.find(selectedId_.toStdString());
    return c ? qs(c->description) : QString();
}

QString CampaignViewModel::selectedNotes() const {
    const Campaign* c = book_.find(selectedId_.toStdString());
    return c ? qs(c->notes) : QString();
}

void CampaignViewModel::setDescription(const QString& id, const QString& text) {
    if (!book_.setDescription(id.toStdString(), text.toStdString(), now())) return;
    save();
    emit textsChanged();   // no rebuild: the field is being typed in
}

namespace {
QSettings& prepSettings() {
    static QSettings s;
    return s;
}
}   // namespace

QString CampaignViewModel::prepEnvelope(const QString& id, const QString& view, const QString& nickname) {
    const Campaign* c = book_.find(id.toStdString());
    if (!c || (view != QLatin1String("full") && view != QLatin1String("blocked"))) return QString();
    const std::string rulesetId = c->lockedRulesetId.empty() ? dnd5e::defaultRulesetId() : c->lockedRulesetId;
    const RulesetDeclaration* ruleset = RulesetService::instance().catalog().find(rulesetId);
    if (!ruleset || !ruleset->dmSide) return QString();   // a game with no DM side sends no prep (the page says so)
    OrderedJson campaignJson;
    const OrderedJson book = book_.toJson();   // kept: a loop over a member of the temporary would read freed memory
    for (const auto& one : book["campaigns"])
        if (textMember(one, "id") == c->id) campaignJson = one;
    // each prep newer than the last of this campaign, so the receiver's Update replaces what it kept
    const QString revisionKey = QStringLiteral("prep/revision/") + id;
    const qint64 revision = prepSettings().value(revisionKey, 0).toLongLong() + 1;
    prepSettings().setValue(revisionKey, revision);
    PrepEnvelope e;
    e.campaignId = c->id;
    e.campaignName = c->name;
    e.rulesetId = rulesetId;
    e.rulesetRevision = ruleset->revision;
    e.revision = revision;
    e.view = view.toStdString();
    e.fromDeviceId = deviceidentity::deviceId().toStdString();
    e.fromNickname = nickname.isEmpty() ? std::string("the DM") : nickname.toStdString();
    e.madeAt = QDateTime::currentMSecsSinceEpoch();
    e.payload = buildSessionPrep(*ruleset->dmSide, campaignJson, nullptr, {});
    return qs(e.toJson().dump());
}

QString CampaignViewModel::exportPrep(const QString& id, const QString& view, const QUrl& file) {
    const QString envelope = prepEnvelope(id, view);
    if (envelope.isEmpty()) return QStringLiteral("This campaign's game has no DM side, so its session prep cannot be made.");
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return QStringLiteral("Could not write %1").arg(path);
    out.write(envelope.toUtf8());
    if (!out.commit()) return QStringLiteral("Could not write %1: %2").arg(path, out.errorString());
    prepSettings().setValue(QStringLiteral("prep/file/") + id, path);
    prepSettings().setValue(QStringLiteral("prep/fileView/") + id, view);
    return QString();
}

QString CampaignViewModel::updateExportedPrep(const QString& id) {
    const QString path = prepSettings().value(QStringLiteral("prep/file/") + id).toString();
    if (path.isEmpty()) return QStringLiteral("This campaign's session prep has not been exported yet.");
    return exportPrep(id, prepSettings().value(QStringLiteral("prep/fileView/") + id, QStringLiteral("full")).toString(), QUrl::fromLocalFile(path));
}

QString CampaignViewModel::dmDeviceOf(const QString& id) const {
    const Campaign* c = book_.find(id.toStdString());
    return c ? qs(c->dmDeviceId) : QString();
}

QString CampaignViewModel::dmDeviceKeyOf(const QString& id) const {
    const Campaign* c = book_.find(id.toStdString());
    return c ? qs(c->dmDeviceKey) : QString();
}

void CampaignViewModel::setDmDevice(const QString& id, const QString& deviceId, const QString& deviceKey) {
    if (deviceId.isEmpty() || (dmDeviceOf(id) == deviceId && dmDeviceKeyOf(id) == deviceKey)) return;
    if (book_.setDmDevice(id.toStdString(), deviceId.toStdString(), deviceKey.toStdString(), now())) save();
}

bool CampaignViewModel::hasExportedPrep(const QString& id) const { return !prepSettings().value(QStringLiteral("prep/file/") + id).toString().isEmpty(); }

void CampaignViewModel::setNotes(const QString& id, const QString& text) {
    if (!book_.setNotes(id.toStdString(), text.toStdString(), now())) return;
    save();
    emit textsChanged();
}

QString CampaignViewModel::rulesetNoticeFor(const std::string& campaignId, const std::string& characterId) const {
    const Campaign* c = book_.find(campaignId);
    if (!c || c->lockedRulesetId.empty() || !characters_) return QString();
    const auto text = characters_->load(characterId);
    if (!text) return QString();
    auto parsed = CharacterDocument::parse(*text);
    if (!parsed.ok()) return QString();
    return qs(campaignRulesetNotice(c->lockedRulesetId, textMember(parsed.document->entity(), "rulesetId"), RulesetService::instance().catalog()));
}

void CampaignViewModel::setRules(const QString& id, const QVariantMap& rules) {
    const std::string key = id.toStdString();
    if (book_.setRules(key, toJson(rules), now())) {
        // the ruleset the rules name is the campaign's lock, recorded with the revision it has now (ADR-005); naming none removes it
        const std::string named = rules.value("rulesetId").toString().toStdString();
        const Campaign* c = book_.find(key);
        if (c && c->lockedRulesetId != named) {
            const RulesetDeclaration* declared = named.empty() ? nullptr : RulesetService::instance().catalog().find(named);
            book_.setRulesetLock(key, named, declared ? declared->revision : std::string(), now());
        }
        save();
        rebuild();
    }
}

void CampaignViewModel::addQuest(const QString& id, const QString& title) {
    if (!book_.addQuest(id.toStdString(), title.toStdString(), now()).empty()) {
        save();
        rebuild();
    }
}

void CampaignViewModel::updateQuest(const QString& id, const QString& questId, const QString& title, const QString& status, const QString& notes) {
    if (book_.updateQuest(id.toStdString(), questId.toStdString(), title.toStdString(), status.toStdString(), notes.toStdString(), now())) {
        save();
        rebuild();
    }
}

void CampaignViewModel::removeQuest(const QString& id, const QString& questId) {
    if (book_.removeQuest(id.toStdString(), questId.toStdString(), now())) {
        save();
        rebuild();
    }
}

void CampaignViewModel::addSessionLogEntry(const QString& id, const QString& kind, const QString& text) {
    if (!book_.addSessionLogEntry(id.toStdString(), kind.toStdString(), text.toStdString(), now()).empty()) {
        save();
        rebuild();
    }
}

void CampaignViewModel::removeSessionLogEntry(const QString& id, const QString& entryId) {
    if (book_.removeSessionLogEntry(id.toStdString(), entryId.toStdString(), now())) {
        save();
        rebuild();
    }
}

QVariantList CampaignViewModel::availableCharacters(const QString& id) const {
    QVariantList out;
    if (!characters_) return out;
    const Campaign* c = book_.find(id.toStdString());
    for (const auto& s : characters_->list()) {
        if (c && std::find(c->party.begin(), c->party.end(), s.id) != c->party.end()) continue;
        QVariantMap row;
        row["id"] = qs(s.id);
        row["notice"] = rulesetNoticeFor(id.toStdString(), s.id);
        row["name"] = qs(s.name);
        row["level"] = s.level;
        out << row;
    }
    return out;
}

void CampaignViewModel::addMember(const QString& id, const QString& characterId) {
    if (book_.addMember(id.toStdString(), characterId.toStdString(), now())) {
        save();
        rebuild();
    }
}

void CampaignViewModel::removeMember(const QString& id, const QString& characterId) {
    if (book_.removeMember(id.toStdString(), characterId.toStdString(), now())) {
        save();
        rebuild();
    }
}

QVariantList CampaignViewModel::membership(const QString& characterId) const {
    QVariantList out;
    if (characterId.isEmpty()) return out;
    const std::string who = characterId.toStdString();
    for (const auto& row : campaigns_) {
        const QString id = row.toMap().value("id").toString();
        const Campaign* c = book_.find(id.toStdString());
        if (!c) continue;
        QVariantMap entry;
        entry["id"] = id;
        entry["name"] = row.toMap().value("name");
        entry["member"] = std::find(c->party.begin(), c->party.end(), who) != c->party.end();
        entry["notice"] = rulesetNoticeFor(id.toStdString(), who);
        out << entry;
    }
    return out;
}

void CampaignViewModel::setMembership(const QString& characterId, const QString& campaignId, bool member) {
    if (member) addMember(campaignId, characterId);
    else removeMember(campaignId, characterId);
}

QString CampaignViewModel::joinOrCreate(const QString& characterId, const QString& campaignId, const QString& newName) {
    if (characterId.isEmpty()) return QString();
    if (!campaignId.isEmpty()) {
        if (!book_.find(campaignId.toStdString())) return QString();
        addMember(campaignId, characterId);
        return campaignId;
    }
    const QString name = newName.trimmed();
    if (name.isEmpty()) return QString();
    for (const auto& row : campaigns_) {
        if (row.toMap().value("name").toString().compare(name, Qt::CaseInsensitive) == 0) {
            const QString id = row.toMap().value("id").toString();
            addMember(id, characterId);
            return id;
        }
    }
    const QString id = createCampaign(name);
    if (id.isEmpty()) return QString();
    addMember(id, characterId);
    return id;
}

namespace {
// the fight on the Live play page, or null when it has no one in it
OrderedJson fightInTracker() {
    OrderedJson fight = grimoire::tryParseJson(LiveSession::instance().current().toStdString());
    return arrayOrEmpty(fight, "combatants").empty() ? OrderedJson() : fight;
}
}   // namespace

bool CampaignViewModel::fightInProgress() const { return !fightInTracker().is_null(); }

void CampaignViewModel::saveCurrentEncounter(const QString& id, const QString& name) {
    const OrderedJson fight = fightInTracker();
    if (fight.is_null()) {
        message_ = QStringLiteral("There is no fight in progress to put aside. Add combatants on the Live play page first.");
        emit changed();
        return;
    }
    const std::string title = name.trimmed().isEmpty() ? textMember(fight, "name", "Encounter") : name.trimmed().toStdString();
    if (book_.saveEncounter(id.toStdString(), title, fight, now()).empty()) return;
    message_ = QStringLiteral("Put the fight aside.");
    save();
    rebuild();
}

void CampaignViewModel::deleteEncounter(const QString& id, const QString& encounterId) {
    if (book_.removeEncounter(id.toStdString(), encounterId.toStdString(), now())) {
        save();
        rebuild();
    }
}

void CampaignViewModel::runEncounter(const QString& id, const QString& encounterId) {
    const Campaign* c = book_.find(id.toStdString());
    if (!c) return;
    Encounter fight;
    if (!encounterId.isEmpty()) {
        for (const auto& e : c->encounters) {
            if (e.id == encounterId.toStdString()) fight = Encounter::fromJson(e.data);
        }
    } else {
        fight.name = c->name;
    }
    // the party is in it, whoever was not already
    int added = 0;
    QString skipped;
    if (characters_) {
        for (const auto& characterId : c->party) {
            const bool there = std::any_of(fight.combatants.begin(), fight.combatants.end(), [&](const Combatant& x) { return x.refId == characterId; });
            if (there) continue;
            const auto text = characters_->load(characterId);
            if (!text) continue;
            auto parsed = CharacterDocument::parse(*text);
            if (!parsed.ok()) continue;
            // a pinned party member joins with the content it was pinned to (MIG-018), never with the installed version of content whose pinned
            // revision is gone: the combatant is worked out automatically, so it waits until the character is pinned again
            const auto gate = ContentService::instance().checkOperationsFor(parsed.document->entity(), {"dnd5e.derived_stats"}, *characters_);
            if (!gate.allowed) {
                fight.note(parsed.document->name() + " could not join: " + gate.message);
                skipped += QStringLiteral(" %1 could not join: %2").arg(QString::fromStdString(parsed.document->name()), QString::fromStdString(gate.message));
                continue;
            }
            const auto resolved = ContentService::instance().resolveFor(parsed.document->entity(), *characters_);
            fight.add(characterCombatant(*parsed.document, resolved.catalog.get()));
            ++added;
        }
    }
    if (added > 0) fight.note(std::to_string(added) + (added == 1 ? " party member joined." : " party members joined."));
    message_ = skipped.trimmed();
    emit LiveSession::instance().encounterReplaced(QString::fromStdString(fight.toJson().dump()));
    emit encounterStarted();
    emit changed();
}

QVariantMap CampaignViewModel::impactOfRemoving(const QString& characterId) const {
    const RemovalImpact impact = book_.impactOfRemoving(characterId.toStdString());
    QStringList parties;
    for (const auto& [id, name] : impact.parties) parties << qs(name);
    QVariantMap out;
    out["parties"] = parties;
    out["savedFights"] = impact.savedFights;
    return out;
}

QStringList CampaignViewModel::forgetCharacter(const QString& characterId) {
    const auto from = book_.removeFromParties(characterId.toStdString(), now());
    QStringList ids;
    for (const auto& id : from) ids << qs(id);
    if (!ids.isEmpty()) {
        save();
        rebuild();
        emit changed();
    }
    return ids;
}

void CampaignViewModel::restoreMembership(const QString& characterId, const QStringList& campaignIds) {
    for (const auto& id : campaignIds) book_.addMember(id.toStdString(), characterId.toStdString(), now());
    if (campaignIds.isEmpty()) return;
    save();
    rebuild();
    emit changed();
}
