#include "ui/EncounterViewModel.h"
#include "core/io/JsonMembers.h"

#include "ui/ContentService.h"
#include "ui/LiveSession.h"
#include "ui/PreparedPicture.h"
#include "ui/SessionService.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/live/MonsterRecharge.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/Simulate.h"
#include "core/storage/CharacterStore.h"
#include "core/io/JsonParse.h"

#include <QDateTime>
#include <QJsonDocument>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <random>
#include <regex>

using namespace grimoire;

class EncounterViewModel::Impl {
public:
    Encounter encounter;
    Rng rng{std::random_device{}()};
    std::unique_ptr<CharacterStore> characters;
    bool persistent = true;
};

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

const OrderedJson* libraryMonster(const std::string& id);   // below

QString initialsOf(const QString& name) {
    const QStringList words = name.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    if (words.isEmpty()) return QStringLiteral("?");
    if (words.size() == 1) return words[0].left(2).toUpper();
    return (words[0].left(1) + words[1].left(1)).toUpper();
}

QString crLabel(double cr) {
    if (cr == 0.125) return QStringLiteral("1/8");
    if (cr == 0.25) return QStringLiteral("1/4");
    if (cr == 0.5) return QStringLiteral("1/2");
    return QString::number(static_cast<long long>(cr));
}

std::string withoutSpaces(std::string s) {
    s.erase(std::remove_if(s.begin(), s.end(), [](unsigned char c) { return std::isspace(c); }), s.end());
    return s;
}

} // namespace

EncounterViewModel::EncounterViewModel(QObject* parent) : QObject(parent), impl_(std::make_unique<Impl>()) {
    connect(&ContentService::instance(), &ContentService::contentChanged, this, [this] { refresh(); });
    try {
        const QString override = qEnvironmentVariable("GRIMOIRE_CHARACTER_DB");
        const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
        QDir().mkpath(dir);
        impl_->characters = std::make_unique<CharacterStore>((override.isEmpty() ? dir + "/characters.db" : override).toStdString());
    } catch (const std::exception&) {
        impl_->characters.reset();
    }
    impl_->persistent = !LiveSession::encounterPath().isEmpty();
    load();
    // a campaign can put another fight in play
    connect(&LiveSession::instance(), &LiveSession::encounterReplaced, this, [this](const QString& json) {
        try {
            impl_->encounter = Encounter::fromJson(grimoire::parseJson(json.toStdString()));
        } catch (const std::exception&) {
            return;
        }
        save();
        refresh();
    });
    // a player's phone reports their character: the tracker follows it
    connect(&SessionService::instance(), &SessionService::characterReported, this, [this](const QString& characterId, int hp, int maxHp, int ac) {
        for (auto& c : impl_->encounter.combatants) {
            if (c.kind != "player" || c.refId != characterId.toStdString()) continue;
            if (c.hp == hp && c.maxHp == maxHp && c.ac == ac) return;
            c.hp = hp;
            c.maxHp = maxHp;
            c.ac = ac;
            impl_->encounter.note(c.name + " is at " + std::to_string(hp) + " / " + std::to_string(maxHp) + " (from their phone).");
            save();
            refresh();
            return;
        }
    });
    refresh();
}

EncounterViewModel::~EncounterViewModel() = default;

QString EncounterViewModel::storePath() const { return LiveSession::encounterPath(); }

void EncounterViewModel::load() {
    if (!impl_->persistent) return;
    QFile in(storePath());
    if (!in.open(QIODevice::ReadOnly)) return;
    try {
        impl_->encounter = Encounter::fromJson(grimoire::parseJson(in.readAll().toStdString()));
    } catch (const std::exception&) {
        // unreadable: start empty, but put the file aside first, since the next save would otherwise write over the only copy there is
        impl_->encounter = Encounter();
        in.close();
        QFile::remove(storePath() + QStringLiteral(".damaged"));
        QFile::rename(storePath(), storePath() + QStringLiteral(".damaged"));
        message_ = QStringLiteral("The saved fight could not be read, so it was put aside as %1.").arg(storePath() + QStringLiteral(".damaged"));
    }
}

void EncounterViewModel::save() {
    if (!impl_->persistent) return;
    QSaveFile out(storePath());   // put in place only when whole: a crash or a full disk in the middle leaves the file that was there
    if (!out.open(QIODevice::WriteOnly)) return;
    out.write(QByteArray::fromStdString(impl_->encounter.toJson().dump(2)));
    if (!out.commit()) message_ = QStringLiteral("Could not save the fight: %1").arg(out.errorString());
}

QString EncounterViewModel::name() const { return qs(impl_->encounter.name); }

void EncounterViewModel::setName(const QString& name) {
    if (impl_->encounter.name == name.toStdString()) return;
    impl_->encounter.name = name.toStdString();
    save();
    refresh();
}

int EncounterViewModel::round() const { return impl_->encounter.round; }
QString EncounterViewModel::activeId() const { return qs(impl_->encounter.activeId); }

QString EncounterViewModel::activeName() const {
    const Combatant* c = impl_->encounter.active();
    return c ? qs(c->name) : QString();
}

void EncounterViewModel::refresh() {
    const Encounter& e = impl_->encounter;
    const QString snapshot = QString::fromStdString(e.toJson().dump());
    LiveSession::instance().publish(snapshot);
    SessionService::instance().syncEncounter(snapshot);   // the room, when it is open
    static const char* const playerTints[] = {"#6fa8e8", "#d6a64f", "#a78bfa", "#62bd90"};
    int playerIndex = 0;
    refreshRulingTargets();
    combatants_.clear();
    party_.clear();
    for (const auto& c : e.combatants) {
        QVariantMap row;
        row["id"] = qs(c.id);
        row["refId"] = qs(c.refId);
        row["name"] = qs(c.name);
        row["kind"] = qs(c.kind);
        row["info"] = qs(c.info);
        row["mono"] = initialsOf(qs(c.name));
        // a monster from the library shows its picture in place of the initials
        const OrderedJson* monster = c.kind == "monster" && !c.refId.empty() ? ContentService::instance().catalog().findRecord("monster", c.refId) : nullptr;
        row["imageUri"] = monster ? pictureIn(*monster, "imageUri") : QString();
        // abilities a stat block says recharge (a dragon's breath), with whether each is spent
        QVariantList abilities;
        const OrderedJson* statBlock = c.kind == "monster" ? (monster ? monster : libraryMonster(c.refId)) : nullptr;
        if (statBlock) {
            for (const auto& a : rechargeAbilitiesOf(*statBlock)) {
                const bool spent = std::find(c.spent.begin(), c.spent.end(), a.name) != c.spent.end();
                abilities << QVariantMap{{"name", qs(a.name)}, {"tag", qs(a.tag)}, {"threshold", a.threshold}, {"spent", spent}};
            }
        }
        row["abilities"] = abilities;
        row["initiative"] = c.initiative;
        row["hp"] = c.hp;
        row["maxHp"] = c.maxHp;
        row["tempHp"] = c.tempHp;
        row["ac"] = c.ac;
        row["hideHp"] = c.hideHp;
        row["acRevealed"] = c.acRevealed;
        row["now"] = c.id == e.activeId;
        const bool down = c.maxHp > 0 && c.hp <= 0;
        row["down"] = down;
        const int pct = c.maxHp > 0 ? std::max(0, std::min(100, c.hp * 100 / c.maxHp)) : 0;
        row["hpPct"] = pct;
        row["hpText"] = c.maxHp > 0 ? QStringLiteral("%1 / %2").arg(c.hp).arg(c.maxHp) + (c.tempHp > 0 ? QStringLiteral(" +%1").arg(c.tempHp) : QString())
                                    : QStringLiteral("—");
        row["barColor"] =
            down ? QStringLiteral("#e46c5f") : (pct > 50 ? QStringLiteral("#62bd90") : (pct > 25 ? QStringLiteral("#d6a64f") : QStringLiteral("#e46c5f")));
        row["tint"] = c.kind == "player" ? QString::fromLatin1(playerTints[playerIndex++ % 4]) : QStringLiteral("#c97b6a");
        QStringList conditions;
        for (const auto& s : c.conditions) conditions << qs(s);
        row["conditions"] = conditions;
        QString flag;
        if (down) flag = c.kind == "player" ? QStringLiteral("Down") : QStringLiteral("Defeated");
        else if (!conditions.isEmpty()) flag = conditions.join(QStringLiteral(", "));
        else if (c.kind == "monster") flag = c.hideHp ? QStringLiteral("Enemy, HP hidden") : QStringLiteral("Enemy");
        row["flag"] = flag;
        combatants_ << row;

        if (c.kind == "player" && c.passives.size() >= 2) {
            QVariantMap p;
            p["name"] = qs(c.name);
            p["line"] = QStringLiteral("Perc %1  Ins %2").arg(c.passives[0]).arg(c.passives[1]);
            party_ << p;
        }
    }
    waves_.clear();
    for (const auto& w : e.waves) {
        QStringList parts;
        std::vector<std::pair<std::string, int>> counts;
        for (const auto& c : w.waiting) {
            auto it = std::find_if(counts.begin(), counts.end(), [&](const auto& p) { return p.first == c.name; });
            if (it == counts.end()) counts.push_back({c.name, 1});
            else ++it->second;
        }
        for (const auto& [name, n] : counts) parts << (n > 1 ? QStringLiteral("%1 \u00d7%2").arg(qs(name)).arg(n) : qs(name));
        QString when = QStringLiteral("When you say");
        if (w.trigger == "round") when = w.triggerRound > 0 ? QStringLiteral("Round %1").arg(w.triggerRound) : QStringLiteral("At a round");
        if (!w.triggerNote.empty()) when += QStringLiteral(": ") + qs(w.triggerNote);
        waves_ << QVariantMap{{"id", qs(w.id)},
                              {"name", qs(w.name)},
                              {"trigger", qs(w.trigger)},
                              {"when", when},
                              {"monsters", parts.join(QStringLiteral(", "))},
                              {"count", static_cast<int>(w.waiting.size())},
                              {"due", w.trigger == "round" && w.triggerRound > 0 && e.round >= w.triggerRound}};
    }
    log_.clear();
    for (auto it = e.log.rbegin(); it != e.log.rend(); ++it) {
        QVariantMap l;
        l["round"] = it->round;
        l["text"] = qs(it->text);
        l["hidden"] = it->hidden;
        log_ << l;
    }
    emit changed();
}

// ── who joins ────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// a monster of the library by id (the list the tracker's Add and attacks use; findRecord is for the person's own records)
const OrderedJson* libraryMonster(const std::string& id) {
    if (id.empty()) return nullptr;
    for (const OrderedJson* m : ContentService::instance().catalog().monstersFor("dnd5e-2014")) {
        if (textMember(*m, "id") == id) return m;
    }
    return nullptr;
}

std::optional<CharacterDocument> storedCharacter(const CharacterStore* store, const std::string& id) {
    if (!store) return std::nullopt;
    const auto text = store->load(id);
    if (!text) return std::nullopt;
    auto parsed = CharacterDocument::parse(*text);
    if (!parsed.ok()) return std::nullopt;
    return *parsed.document;
}

QVariant variantOf(const OrderedJson& j) { return QJsonDocument::fromJson(QByteArray::fromStdString(j.dump())).toVariant(); }

} // namespace

// the players in the fight that are kept here, and the ruleset of the first (what the ruling dialog searches spells by); worked out when the fight changes, not on every read
void EncounterViewModel::refreshRulingTargets() {
    rulingTargets_.clear();
    rulingRuleset_ = QStringLiteral("dnd5e-2014");
    if (!impl_->characters) return;
    bool first = true;
    for (const auto& c : impl_->encounter.combatants) {
        if (c.kind != "player" || c.refId.empty()) continue;
        const auto doc = storedCharacter(impl_->characters.get(), c.refId);
        if (!doc) continue;
        rulingTargets_ << QVariantMap{{"id", qs(c.refId)}, {"name", qs(c.name)}};
        if (first && doc->entity().contains("rulesetId") && doc->entity()["rulesetId"].is_string() && !doc->entity()["rulesetId"].get<std::string>().empty()) {
            rulingRuleset_ = qs(doc->entity()["rulesetId"].get<std::string>());
        }
        first = false;
    }
}

QVariantMap EncounterViewModel::newCustomTrait() const { return variantOf(newDraftTrait("", "t1")).toMap(); }

QString EncounterViewModel::addRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds) {
    const QString name = draftTrait.value("name").toString().trimmed();
    if (name.isEmpty()) return QStringLiteral("Give the ruling a name.");
    if (unit == QStringLiteral("rounds") && rounds < 1) return QStringLiteral("Say how many rounds it lasts.");
    if (targetIds.isEmpty()) return QStringLiteral("Choose who the ruling is for.");
    if (!impl_->characters) return QStringLiteral("The characters kept on this computer could not be opened.");
    const OrderedJson draft = grimoire::parseJson(QJsonDocument::fromVariant(draftTrait).toJson(QJsonDocument::Compact).toStdString());
    const RulingDuration span{unit.toStdString(), rounds};
    const int64_t now = QDateTime::currentMSecsSinceEpoch();
    // each character is changed on a copy and written only when the ruling took: one that cannot be changed or saved is named, the others are done
    QStringList done, failed;
    rulingFailed_.clear();
    for (const QString& id : targetIds) {
        std::optional<CharacterDocument> doc = storedCharacter(impl_->characters.get(), id.toStdString());
        if (!doc) {
            failed << id;
            rulingFailed_ << id;
            continue;
        }
        try {
            if (grimoire::addRuling(*doc, draft, span, now, &ContentService::instance().catalog()).empty()) throw std::runtime_error("refused");
            impl_->characters->save(doc->id(), doc->name(), doc->level(), doc->serialize());
            impl_->characters->recordTimelineEntry(doc->id(), "DM ruling: " + name.toStdString(), now, "features");
            done << qs(doc->name());
            // a sheet that has this character open must take the change, or its next save would put the old document back over it
            emit ContentService::instance().characterChangedElsewhere(id);
        } catch (const std::exception&) {   // refused, unsaved, or stored data of the wrong kind: named, and the others still get it
            failed << qs(doc->name());
            rulingFailed_ << id;
        }
    }
    if (!done.isEmpty()) impl_->encounter.note("Ruling “" + name.toStdString() + "” given to " + done.join(", ").toStdString() + ".");
    if (!done.isEmpty()) save();
    message_ = done.isEmpty() ? QStringLiteral("The ruling could not be given.") : QStringLiteral("Ruling given to %1.").arg(done.join(", "));
    refresh();
    return failed.isEmpty() ? QString() : QStringLiteral("Not given to: %1.").arg(failed.join(", "));
}

QVariantList EncounterViewModel::previewRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds) const {
    if (targetIds.isEmpty() || draftTrait.value("name").toString().trimmed().isEmpty()) return {};
    const std::optional<CharacterDocument> doc =
        storedCharacter(impl_->characters.get(), targetIds.first().toStdString());   // the first one; it works the same for the rest
    if (!doc) return {};
    const OrderedJson draft = grimoire::parseJson(QJsonDocument::fromVariant(draftTrait).toJson(QJsonDocument::Compact).toStdString());
    const RulingDuration span{unit.toStdString(), rounds};
    const ItemCatalog& catalog = ContentService::instance().catalog();
    QVariantList out;
    try {
        const SimulationResult result = simulate(*doc, &catalog, [&](CharacterDocument& d) { grimoire::addRuling(d, draft, span, 0, &catalog); });
        for (const auto& row : buildBackgroundSwapPreviewRows(result))
            out << QVariantMap{{"label", qs(row.label)}, {"before", qs(row.before)}, {"after", qs(row.after)}};
    } catch (const std::exception&) {   // stored data of the wrong kind: no preview
    }
    return out;
}

void EncounterViewModel::deployWave(const QString& waveId) {
    const size_t before = impl_->encounter.waves.size();
    const auto ids = impl_->encounter.deployWave(waveId.toStdString(), impl_->rng);
    if (impl_->encounter.waves.size() == before) return;   // not a wave that was waiting
    message_ = ids.empty() ? QStringLiteral("That wave had no monsters.") : QStringLiteral("The reinforcements are in the fight.");
    save();
    refresh();
}

void EncounterViewModel::markSpent(const QString& combatantId, const QString& ability) {
    if (!impl_->encounter.markSpent(combatantId.toStdString(), ability.toStdString())) return;
    save();
    refresh();
}

void EncounterViewModel::markRecharged(const QString& combatantId, const QString& ability) {
    if (!impl_->encounter.markRecharged(combatantId.toStdString(), ability.toStdString())) return;
    save();
    refresh();
}

QString EncounterViewModel::rollRecharge(const QString& combatantId, const QString& ability) {
    const Combatant* c = impl_->encounter.find(combatantId.toStdString());
    if (!c || c->kind != "monster") return {};
    const std::string name = ability.toStdString();
    if (std::find(c->spent.begin(), c->spent.end(), name) == c->spent.end()) return QStringLiteral("%1 is ready.").arg(ability);
    const OrderedJson* monster = libraryMonster(c->refId);
    if (!monster) monster = ContentService::instance().catalog().findRecord("monster", c->refId);
    int threshold = 0;
    if (monster)
        for (const auto& a : rechargeAbilitiesOf(*monster))
            if (a.name == name) threshold = a.threshold;
    if (threshold == 0) return QStringLiteral("%1 does not recharge.").arg(ability);
    const RechargeRoll r = grimoire::rollRecharge(threshold, impl_->rng);
    const QString text = QStringLiteral("%1's %2: rolled %3 (needs %4+), %5.")
                             .arg(qs(c->name), ability)
                             .arg(r.roll)
                             .arg(threshold)
                             .arg(r.recharged ? QStringLiteral("recharged") : QStringLiteral("not recharged"));
    impl_->encounter.note(text.toStdString(), true);
    if (r.recharged) impl_->encounter.markRecharged(combatantId.toStdString(), name);
    save();
    refresh();
    return text;
}

QVariantList EncounterViewModel::findMonsters(const QString& query) const { return ContentService::monsterSearch(query); }

QVariantList EncounterViewModel::keptCharacters() const {
    QVariantList out;
    if (!impl_->characters) return out;
    for (const auto& s : impl_->characters->list()) {
        QVariantMap row;
        row["id"] = qs(s.id);
        row["name"] = qs(s.name);
        row["level"] = s.level;
        bool inFight = false;
        for (const auto& c : impl_->encounter.combatants) inFight = inFight || c.refId == s.id;
        row["inFight"] = inFight;
        out << row;
    }
    return out;
}

void EncounterViewModel::addMonster(const QString& monsterId, int count) {
    const std::string id = monsterId.toStdString();
    for (const OrderedJson* m : ContentService::instance().catalog().monstersFor("dnd5e-2014")) {
        if (textMember(*m, "id") != id) continue;
        for (int i = 0; i < std::max(1, std::min(count, 20)); ++i) impl_->encounter.add(monsterCombatant(*m));
        impl_->encounter.note("Added " + std::to_string(std::max(1, std::min(count, 20))) + " " + textMember(*m, "name", id) + ".");
        save();
        refresh();
        return;
    }
}

void EncounterViewModel::addCharacter(const QString& characterId) {
    if (!impl_->characters) return;
    const auto text = impl_->characters->load(characterId.toStdString());
    if (!text) return;
    auto parsed = CharacterDocument::parse(*text);
    if (!parsed.ok()) return;
    for (const auto& c : impl_->encounter.combatants) {
        if (c.refId == characterId.toStdString()) {
            message_ = qs(parsed.document->name()) + QStringLiteral(" is already in the fight.");
            emit changed();
            return;
        }
    }
    // pinned content (MIG-018): a combatant is worked out automatically, so it is not made from an installed version in place of a pinned one that is gone
    const auto gate = ContentService::instance().checkOperationsFor(parsed.document->entity(), {"dnd5e.derived_stats"}, *impl_->characters);
    if (!gate.allowed) {
        message_ = qs(parsed.document->name()) + QStringLiteral(" could not join: ") + QString::fromStdString(gate.message);
        emit changed();
        return;
    }
    const auto resolved = ContentService::instance().resolveFor(parsed.document->entity(), *impl_->characters);
    impl_->encounter.add(characterCombatant(*parsed.document, resolved.catalog.get()));
    impl_->encounter.note(parsed.document->name() + " joined.");
    message_.clear();
    save();
    refresh();
}

void EncounterViewModel::removeCombatant(const QString& id) {
    const Combatant* c = impl_->encounter.find(id.toStdString());
    const std::string name = c ? c->name : std::string();
    if (impl_->encounter.remove(id.toStdString())) {
        impl_->encounter.note(name + " left the fight.");
        save();
        refresh();
    }
}

void EncounterViewModel::clearEncounter() {
    const std::string name = impl_->encounter.name;
    impl_->encounter = Encounter();
    impl_->encounter.name = name;
    message_.clear();
    save();
    refresh();
}

// ── the turn ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

void EncounterViewModel::rollInitiative(bool onlyUnrolled) {
    impl_->encounter.rollInitiative(impl_->rng, onlyUnrolled);
    impl_->encounter.note(onlyUnrolled ? "Initiative rolled for the new arrivals." : "Initiative rolled.");
    save();
    refresh();
}

void EncounterViewModel::setInitiative(const QString& id, int value) {
    impl_->encounter.setInitiative(id.toStdString(), value);
    save();
    refresh();
}

void EncounterViewModel::nextTurn() {
    impl_->encounter.nextTurn();
    save();
    refresh();
}

// ── hit points and conditions ────────────────────────────────────────────────────────────────────────────────────────────

// A player in the room is not changed from here: they are asked, and answer on their phone. Their report brings the new number back.
static bool askPlayer(Encounter& encounter, const QString& id, int delta, const QString& label, QString& message) {
    const Combatant* c = encounter.find(id.toStdString());
    if (!c || c->kind != "player" || delta == 0) return false;
    auto& room = SessionService::instance();
    if (room.participantFor(QString::fromStdString(c->refId)).isEmpty()) return false;
    QVariantMap change;
    change.insert(QStringLiteral("kind"), QStringLiteral("hp"));
    change.insert(QStringLiteral("delta"), delta);
    const QString why = room.requestChange(QString::fromStdString(c->refId), label, QVariantList{change});
    if (why.isEmpty()) {
        message = QStringLiteral("Asked %1 to %2. They answer on their phone.")
                      .arg(QString::fromStdString(c->name), delta < 0 ? QStringLiteral("take %1 damage").arg(-delta) : QStringLiteral("heal %1").arg(delta));
        encounter.note("Asked " + c->name + (delta < 0 ? " to take " + std::to_string(-delta) + " damage." : " to heal " + std::to_string(delta) + "."));
    } else {
        message = why;
    }
    return true;
}

void EncounterViewModel::damage(const QString& id, int amount, const QString& damageType) {
    if (askPlayer(impl_->encounter, id, -amount, damageType.isEmpty() ? QStringLiteral("Damage") : QStringLiteral("%1 damage").arg(damageType), message_)) {
        save();
        refresh();
        return;
    }
    impl_->encounter.damage(id.toStdString(), amount, damageType.toStdString());
    save();
    refresh();
}

void EncounterViewModel::heal(const QString& id, int amount) {
    if (askPlayer(impl_->encounter, id, amount, QStringLiteral("Healing"), message_)) {
        save();
        refresh();
        return;
    }
    impl_->encounter.heal(id.toStdString(), amount);
    save();
    refresh();
}

void EncounterViewModel::setHp(const QString& id, int hp) {
    impl_->encounter.setHp(id.toStdString(), hp);
    save();
    refresh();
}

void EncounterViewModel::toggleCondition(const QString& id, const QString& condition) {
    impl_->encounter.toggleCondition(id.toStdString(), condition.toStdString());
    save();
    refresh();
}

void EncounterViewModel::setHideHp(const QString& id, bool hide) {
    if (Combatant* c = impl_->encounter.find(id.toStdString())) {
        c->hideHp = hide;
        save();
        refresh();
    }
}

void EncounterViewModel::setAcRevealed(const QString& id, bool revealed) {
    if (Combatant* c = impl_->encounter.find(id.toStdString())) {
        c->acRevealed = revealed;
        save();
        refresh();
    }
}

// ── dice ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────

QVariantMap EncounterViewModel::hiddenCheck(const QString& what, int modifier) {
    std::uniform_int_distribution<int> d20(1, 20);
    const int roll = d20(impl_->rng);
    const int total = roll + modifier;
    const QString label = what.trimmed().isEmpty() ? QStringLiteral("Hidden check") : QStringLiteral("Hidden check, %1").arg(what.trimmed());
    impl_->encounter.note(label.toStdString() + ": " + std::to_string(total) + " (d20 " + std::to_string(roll) + (modifier >= 0 ? " + " : " - ") +
                              std::to_string(std::abs(modifier)) + ").",
                          true);
    save();
    refresh();
    QVariantMap out;
    out["roll"] = roll;
    out["total"] = total;
    return out;
}

QVariantList EncounterViewModel::attacksOf(const QString& id) const {
    QVariantList out;
    const Combatant* c = impl_->encounter.find(id.toStdString());
    if (!c || c->kind != "monster") return out;
    const std::regex hit(R"(([+-]\d+) to hit)");
    const std::regex dice(R"(\((\d+d\d+(?:\s*[+-]\s*\d+)?)\))");
    for (const OrderedJson* m : ContentService::instance().catalog().monstersFor("dnd5e-2014")) {
        if (textMember(*m, "id") != c->refId) continue;
        if (!m->contains("features") || !(*m)["features"].is_array()) break;
        for (const auto& f : (*m)["features"]) {
            const std::string description = textMember(f, "description");
            std::smatch h, d;
            const bool hasHit = std::regex_search(description, h, hit);
            const bool hasDice = std::regex_search(description, d, dice);
            if (!hasHit && !hasDice) continue;
            QVariantMap row;
            row["name"] = qs(textMember(f, "name"));
            row["note"] = qs(description);
            row["hit"] = hasHit ? qs(h[1].str()) : QString();
            row["damage"] = hasDice ? qs(withoutSpaces(d[1].str())) : QString();
            out << row;
        }
        break;
    }
    return out;
}

QString EncounterViewModel::rollAttack(const QString& id, int index) {
    const QVariantList attacks = attacksOf(id);
    const Combatant* c = impl_->encounter.find(id.toStdString());
    if (!c || index < 0 || index >= attacks.size()) return {};
    const QVariantMap a = attacks[index].toMap();
    std::string line = c->name + " uses " + a.value("name").toString().toStdString() + ":";
    std::uniform_int_distribution<int> d20(1, 20);
    const QString hitText = a.value("hit").toString();
    if (!hitText.isEmpty()) {
        const int bonus = hitText.toInt();
        const int roll = d20(impl_->rng);
        line +=
            " " + std::to_string(roll + bonus) + " to hit (d20 " + std::to_string(roll) + (bonus >= 0 ? " + " : " - ") + std::to_string(std::abs(bonus)) + ")";
        if (roll == 20) line += ", a natural 20";
        else if (roll == 1) line += ", a natural 1";
    }
    const QString damageText = a.value("damage").toString();
    if (!damageText.isEmpty()) {
        try {
            const int amount = roll(parseDice(damageText.toStdString()), impl_->rng);
            line += std::string(hitText.isEmpty() ? " " : ", ") + std::to_string(amount) + " damage (" + damageText.toStdString() + ")";
        } catch (const std::exception&) {}
    }
    impl_->encounter.note(line + ".");
    save();
    refresh();
    return qs(line);
}

// ── an effect over an area ───────────────────────────────────────────────────────────────────────────────────────────────

namespace {

std::vector<AreaTarget> targetsOf(const QVariantList& list) {
    std::vector<AreaTarget> out;
    for (const QVariant& v : list) {
        const QVariantMap m = v.toMap();
        out.push_back({m.value("id").toString().toStdString(), m.value("saved").toBool()});
    }
    return out;
}

}   // namespace

QVariantList EncounterViewModel::previewArea(int amount, bool halfOnSave, const QVariantList& targets) const {
    QVariantList out;
    for (const auto& r : impl_->encounter.previewArea(amount, halfOnSave, targetsOf(targets))) {
        QVariantMap row;
        row["id"] = qs(r.id);
        row["name"] = qs(r.name);
        row["takes"] = r.takes;
        row["hpAfter"] = r.hpAfter;
        row["down"] = r.down;
        out << row;
    }
    return out;
}

void EncounterViewModel::applyArea(int amount, bool halfOnSave, const QVariantList& targets, const QString& damageType, const QString& what) {
    impl_->encounter.applyArea(amount, halfOnSave, targetsOf(targets), damageType.toStdString(), what.toStdString());
    save();
    refresh();
}

QStringList EncounterViewModel::conditionNames() {
    return {"blinded",   "charmed",   "deafened", "frightened", "grappled",   "incapacitated", "invisible",
            "paralyzed", "petrified", "poisoned", "prone",      "restrained", "stunned",       "unconscious"};
}
