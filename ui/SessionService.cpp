#include "ui/SessionService.h"
#include "ui/KeptFile.h"
#include "core/ruleset/dnd5e/live/ProtocolWords.h"
#include "core/io/JsonMembers.h"
#include "ui/SessionClientService.h"
#include "ui/AppContext.h"

#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/live/EncounterBridge.h"
#include "ui/RulesetService.h"
#include "ui/DeviceIdentity.h"
#include "core/ruleset/dnd5e/live/SessionPrep.h"
#include "core/io/JsonParse.h"

#include <algorithm>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QStandardPaths>
#include <QJSEngine>
#include <QNetworkInterface>
#include <QRandomGenerator>
#include <QSettings>
#include <QTimer>
#include <QTcpServer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpSocket>

using namespace grimoire;

namespace {

constexpr int kSessionPort = 7743;   // the phone app's session layer (the older campaign sync uses 7742)
constexpr qint64 kMaxProbeAnswerBytes = 1 << 20;   // a peek answer larger than this is no room's: without it a probe would read without end
constexpr int kAloneSecondsBeforeAsking = 15;   // the old host: its guests gone this long, it asks where its co-host said it would be
constexpr int kComebackSeconds = 25;   // and with the co-host alone there, this long more for it to come back by itself (a phone co-host does within 10)

} // namespace

SessionService& SessionService::instance() {
    static SessionService* service = new SessionService();
    return *service;
}

SessionService* SessionService::create(QQmlEngine*, QJSEngine*) {
    SessionService* service = &instance();
    QJSEngine::setObjectOwnership(service, QJSEngine::CppOwnership);   // the program owns it, not the QML engine
    // GRIMOIRE_DEBUG_ROOM=1 opens the room at startup (for trying it from another process)
    if (!debugEnv("GRIMOIRE_DEBUG_ROOM").isEmpty())
        QTimer::singleShot(0, service, [service] { service->start(QStringLiteral("Test room"), 0, false, QStringLiteral("host+dm")); });
    return service;
}

namespace {
const QString kRequireProtectionKey = QStringLiteral("session/requireProtection");
}

SessionService::SessionService(QObject* parent) : QObject(parent) { requireProtection_ = QSettings().value(kRequireProtectionKey, false).toBool(); }

void SessionService::setRequireProtection(bool require) {
    if (host_ || requireProtection_ == require) return;
    requireProtection_ = require;
    QSettings().setValue(kRequireProtectionKey, require);   // kept for the next time (found 2026-11-16)
    emit changed();
}

SessionService::~SessionService() { stop(); }

// the people at the table: this computer is in the room too, shown connected (registerLocalHost's `present`), and not one of them
int SessionService::connected() const { return host_ ? host_->connectedCount() - 1 : 0; }

// The networks this computer is on, as the rules rank them. A test's stand-in list (setAddressesForTests) takes the place of the system's.
std::vector<HostAddress> SessionService::candidateAddresses() const {
    std::vector<InterfaceAddress> found;
    const QString override = addressesForTests_;
    if (!override.isEmpty()) {
        for (const QString& pair : override.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const int eq = pair.indexOf(QLatin1Char('='));
            if (eq > 0) found.push_back({pair.left(eq).trimmed().toStdString(), pair.mid(eq + 1).trimmed().toStdString()});
        }
        return hostAddressesRanked(found);
    }
    for (const QNetworkInterface& iface : QNetworkInterface::allInterfaces()) {
        if (!(iface.flags() & QNetworkInterface::IsUp) || !(iface.flags() & QNetworkInterface::IsRunning) || (iface.flags() & QNetworkInterface::IsLoopBack))
            continue;
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
                found.push_back({iface.humanReadableName().toStdString(), entry.ip().toString().toStdString()});
        }
    }
    return hostAddressesRanked(found);
}

QVariantList SessionService::addresses() const {
    QVariantList out;
    for (const auto& a : candidateAddresses()) {
        QVariantMap row;
        row["address"] = QString::fromStdString(a.address);
        row["label"] = QString::fromStdString(a.label);
        row["hotspot"] = a.hotspot;
        out.push_back(row);
    }
    return out;
}

// the one chosen, when this computer is still on it; otherwise the best
QString SessionService::chosenAddress() const {
    const auto candidates = candidateAddresses();
    for (const auto& a : candidates) {
        if (QString::fromStdString(a.address) == chosen_) return chosen_;
    }
    return candidates.empty() ? QString() : QString::fromStdString(candidates.front().address);
}

QString SessionService::roomFile() const {
    if (!roomFileForTests_.isEmpty()) return roomFileForTests_;
    const QString override = qEnvironmentVariable("GRIMOIRE_ROOM_FILE");
    if (override == QStringLiteral(":memory:")) return {};
    if (!override.isEmpty()) return override;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/room.json");
}

bool SessionService::hasSavedRoom() const {
    const QString path = roomFile();
    return !path.isEmpty() && QFile::exists(path);
}

bool SessionService::ended() const { return host_ && host_->state()["ended"].get<bool>(); }

// the room is kept after every change, so a closed program or a crash does not cost the players their place
void SessionService::keepRoom() {
    const QString path = roomFile();
    if (!host_ || path.isEmpty()) return;
    static const QString kNotKept = QStringLiteral("The room could not be saved, so if this program closes the players lose their places: ");
    if (const QString why = keptfile::write(path, host_->toPersisted().dump()); !why.isEmpty()) error_ = kNotKept + why;
    else if (error_.startsWith(kNotKept)) error_.clear();   // it is kept again
}

QString SessionService::endSession() { return dmOp(QString::fromLatin1(protocol::op::kHostEndSession), QVariantMap()); }

void SessionService::start(const QString& roomName, int maxParticipants, bool fresh, const QString& hostRole) {
    if (host_) return;
    error_.clear();
    const QString ip = chosenAddress();
    if (ip.isEmpty()) {
        error_ = QStringLiteral("This computer is not on a network, so players cannot reach it. Connect it to the players' network, a router's Wi-Fi or a "
                                "phone's hotspot (no internet is needed), or make a hotspot from this computer, and try again.");
        emit changed();
        return;
    }
    const int wanted = portForTests_ >= 0 ? portForTests_ : kSessionPort;   // a test takes any free port
    // On the chosen network's address and on this computer's own, not on every network: a port scan on a network that was not chosen (a cafe's Wi-Fi
    // beside the players' hotspot) does not find the room (found 2026-11-16; it listened on all of them and refused there). The second takes the port the
    // first got. A test's stand-in list of networks names addresses this computer does not have: then only this computer's own is listened on.
    const bool standIn = !addressesForTests_.isEmpty();
    QList<QHostAddress> on;
    if (!standIn && !QHostAddress(ip).isLoopback()) on << QHostAddress(ip);
    on << QHostAddress(QHostAddress::LocalHost);
    quint16 port = static_cast<quint16>(wanted);
    for (const QHostAddress& address : on) {
        auto* server = new QTcpServer(this);
        if (!server->listen(address, port)) {
            error_ =
                QStringLiteral("The room could not open on port %1: %2. Another copy of Grimoire, or the phone app on this computer, may already be hosting.")
                    .arg(port)
                    .arg(server->errorString());
            server->deleteLater();
            for (QTcpServer* opened : servers_) {
                opened->close();
                opened->deleteLater();
            }
            servers_.clear();
            emit changed();
            return;
        }
        port = server->serverPort();
        connect(server, &QTcpServer::newConnection, this, &SessionService::accept);
        servers_ << server;
    }

    SessionHost::Options options;
    options.sessionId = QStringLiteral("grimoire-%1").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0')).toStdString();
    if (!roomName.trimmed().isEmpty()) options.roomName = roomName.trimmed().toStdString();
    if (maxParticipants > 0) options.maxParticipants = maxParticipants + 1;   // "Max players": this computer's own place is not one of them
    options.dmPolicy = SessionHost::DmPolicy::Manual;
    options.sealed = requireProtection_
                         ? SessionHost::Sealing::Required
                         : SessionHost::Sealing::Optional;   // protected where the other side can, plain where it cannot, unless the host says only protected
    // the room as it was left, unless a new one is asked for
    const QString saved = roomFile();
    if (fresh && !saved.isEmpty()) QFile::remove(saved);
    if (!fresh && !saved.isEmpty() && QFile::exists(saved)) {
        QFile in(saved);
        if (in.open(QIODevice::ReadOnly)) {
            try {
                options.restoreFrom = grimoire::parseJson(in.readAll().toStdString());
            } catch (const std::exception&) {
                options.restoreFrom.reset();
                in.close();
                error_ = QStringLiteral("The saved room could not be read, so it was put aside as %1 and this is a new room.").arg(keptfile::putAside(saved));
            }
        }
    }
    // a hotspot this computer makes: when it goes the network goes with it, so no one is made co-host (decision 2)
    for (const auto& a : candidateAddresses())
        if (QString::fromStdString(a.address) == ip) options.hostIsNetwork = a.ownHotspot;
    host_ = std::make_unique<SessionHost>(std::move(options));
    startTicking();
    localIsDm_ = hostRole != QString::fromLatin1(protocol::role::kHost);
    localId_ = "grimoire-host";
    tookOver_ = false;
    takenOverBy_.clear();
    hadGuests_ = false;
    comebackAwaited_ = false;
    lastCohost_.reset();
    const std::vector<std::string> extra = localIsDm_ ? std::vector<std::string>{protocol::role::kDm} : std::vector<std::string>{};
    localToken_ = host_->registerLocalHost(localId_, localIsDm_ ? "DM" : "Host", extra, true);

    address_ = ip;
    port_ = port;
    try {
        roomCode_ = QString::fromStdString(encodeRoomCode(ip.toStdString()));
    } catch (const std::exception&) {
        roomCode_.clear();
    }
    refresh();
    applyBridge();
}

void SessionService::stop() {
    if (!host_ && servers_.isEmpty()) return;
    for (QTcpSocket* socket : sockets_) {
        socket->disconnect(this);
        socket->disconnectFromHost();
        socket->deleteLater();
    }
    sockets_.clear();
    ids_.clear();
    if (cohostTimer_) cohostTimer_->stop();
    buffers_.clear();
    for (QTcpServer* server : servers_) {
        server->close();
        server->deleteLater();
    }
    servers_.clear();
    host_.reset();
    roomCode_.clear();
    address_.clear();
    participants_.clear();
    reportedRevision_.clear();   // the next room counts its reports from the start
    needsAttention_ = 0;
    emit changed();
}

// Drops the oldest connection (the lowest "c<n>", counted up as they come) for which `wanted` holds. False: there is none.
bool SessionService::dropOldest(const std::function<bool(const QString&, QTcpSocket*)>& wanted) {
    QString oldest;
    int oldestNumber = 0;
    for (auto it = sockets_.begin(); it != sockets_.end(); ++it) {
        if (!wanted(it.key(), it.value())) continue;
        const int number = it.key().mid(1).toInt();
        if (oldest.isEmpty() || number < oldestNumber) {
            oldest = it.key();
            oldestNumber = number;
        }
    }
    if (oldest.isEmpty()) return false;
    sockets_.value(oldest)->abort();   // its close handler takes it out of the books
    return true;
}

void SessionService::accept() {
    auto* server = qobject_cast<QTcpServer*>(sender());
    while (server && servers_.contains(server) && server->hasPendingConnections()) {
        QTcpSocket* socket = server->nextPendingConnection();
        // The room is open on the network that was chosen, not on every network this computer happens to be on (the players' hotspot, and not the café's
        // Wi-Fi beside it). A connection from this computer itself is always taken.
        const QHostAddress via = socket->localAddress();
        if (!via.isLoopback() && !address_.isEmpty() && !via.isEqual(QHostAddress(address_), QHostAddress::ConvertV4MappedToIPv4)) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        // a connection that has not joined is one a newcomer may take the place of, so idle strangers cannot hold every slot; a joined one is never dropped
        // for someone else connecting (nor for the same address doing so): a table of people who have joined, or an address whose share is all joined, is full
        const auto idle = [&](const QString& id, QTcpSocket*) { return !(host_ && host_->joined(id.toStdString())); };
        // one address cannot take more than a few slots, however it fills them (a bare hello makes a "joined" participant of anyone)
        const QHostAddress from = socket->peerAddress();
        const auto idleFromHere = [&](const QString& id, QTcpSocket* s) { return s->peerAddress() == from && idle(id, s); };
        const int perAddress = perAddressForTests_ >= 0 ? perAddressForTests_ : kMaxConnectionsPerAddress;   // a test opens many from one
        const bool addressFull =
            std::count_if(sockets_.begin(), sockets_.end(), [&](QTcpSocket* s) { return s->peerAddress() == from; }) >= perAddress && !dropOldest(idleFromHere);
        if (addressFull || (sockets_.size() >= kMaxConnections && !dropOldest(idle))) {
            socket->abort();
            socket->deleteLater();
            continue;
        }
        const QString id = QStringLiteral("c%1").arg(nextConn_++);
        sockets_.insert(id, socket);
        ids_.insert(socket, id);
        buffers_.insert(socket, QByteArray());
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
            if (!host_ || !ids_.contains(socket)) return;
            buffers_[socket] += socket->readAll();
            while (true) {
                // the host may close this very socket while answering, and closing can end the connection at once and forget its buffer: look it up again each time, never hold it
                const auto pending = buffers_.find(socket);
                if (pending == buffers_.end()) return;
                const int newline = pending->indexOf('\n');
                if (newline < 0) break;
                const QByteArray line = pending->left(newline).trimmed();
                pending->remove(0, newline + 1);
                if (line.isEmpty()) continue;
                if (!host_ || !ids_.contains(socket)) return;
                dispatch(host_->receive(ids_.value(socket).toStdString(), line.toStdString()));
            }
            const auto rest = buffers_.find(socket);
            if (rest == buffers_.end()) return;
            if (static_cast<size_t>(rest->size()) > kMaxFrameBytes) {
                socket->abort();
                return;
            }   // no newline in all that: it never ends
            refresh();
            applyBridge();
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
            const QString id = ids_.value(socket);
            ids_.remove(socket);
            buffers_.remove(socket);
            sockets_.remove(id);
            socket->deleteLater();
            if (host_ && !id.isEmpty()) dispatch(host_->closed(id.toStdString()));
            refresh();
            applyBridge();
        });
    }
}

void SessionService::dispatch(const std::vector<Outbound>& out) {
    for (const auto& o : out) {
        const QString conn = QString::fromStdString(o.conn);
        if (conn.startsWith(QLatin1String("local:"))) continue;
        QTcpSocket* socket = sockets_.value(conn, nullptr);
        if (!socket) continue;
        if (o.close) {
            socket->flush();
            socket->disconnectFromHost();
            continue;
        }
        socket->write(QByteArray::fromStdString(o.frame) + '\n');
        // a device that stops reading (and asks for snapshots in a loop) is closed before what waits for it uses up the memory (finding 18)
        if (socket->bytesToWrite() > maxUnsentBytes_) socket->abort();
    }
}

void SessionService::refresh() {
    participants_.clear();
    needsAttention_ = 0;
    if (!host_) {
        emit changed();
        return;
    }
    keepRoom();
    // What this page shows is what the local participant may see (LIVE-AUTH-004): the DM's own computer sees the room whole; a computer that only hosts
    // sees who is in the room, the campaign and the session's state, and none of what the DM keeps (fights, effects, asks, rewards, recap, characters).
    const OrderedJson viewed = localIsDm_ ? OrderedJson() : host_->projectState(localId_);
    const OrderedJson& state = localIsDm_ ? host_->state() : viewed;
    for (auto it = state["participants"].begin(); it != state["participants"].end(); ++it) {
        const OrderedJson& p = *it;
        bool isHost = false, isDm = false, isCohost = false;
        for (const auto& c : p["capabilities"]) {
            if (c == protocol::role::kHost) isHost = true;
            if (c == protocol::role::kDm) isDm = true;
            if (c == protocol::role::kCohost) isCohost = true;
        }
        if (isHost) continue;   // this computer itself
        QVariantMap row;
        row["id"] = QString::fromStdString(it.key());
        row["nickname"] = QString::fromStdString(textMember(p, "nickname"));
        row["connected"] = flagMember(p, "connected", false);
        row["dm"] = isDm;
        row["requestedDm"] = flagMember(p, "requestedDm", false);
        row["cohost"] = isCohost;
        row["canCohost"] = host_->canCohost(it.key());
        QString character, rulesetNotice, notAllowed;
        if (state["characters"].contains(it.key())) {
            // what the character holds that the linked campaign does not allow, as the player's app reported it (decision 8): the DM's only
            QStringList names;
            const OrderedJson held = arrayOrEmpty(state["characters"][it.key()], "notAllowed");
            for (const auto& entry : held)
                if (entry.is_object()) names << QString::fromStdString(textMember(entry, "name"));
            if (!names.isEmpty()) notAllowed = QStringLiteral("Not allowed in this campaign: ") + names.join(QStringLiteral(", "));
            // the DM's only (the room's projection leaves it out for others): a character on another rules version than the linked campaign
            rulesetNotice = QString::fromStdString(campaignRulesetNotice(
                textMember(state["campaign"], "rulesetId"), textMember(state["characters"][it.key()], "rulesetId"), RulesetService::instance().catalog()));
            if (!rulesetNotice.isEmpty() || !notAllowed.isEmpty()) ++needsAttention_;
            const OrderedJson& summary = state["characters"][it.key()]["summary"];
            character = QStringLiteral("%1, %2 / %3 HP, AC %4")
                            .arg(QString::fromStdString(textMember(summary, "name")))
                            .arg(intMember(summary, "hp"))
                            .arg(intMember(summary, "maxHp"))
                            .arg(intMember(summary, "ac"));
        }
        row["character"] = character;
        row["rulesetNotice"] = rulesetNotice;
        row["notAllowed"] = notAllowed;
        participants_ << row;
    }

    // what the table has going: effects, asks, suggestions, rewards, the recap
    const auto nick = [&](const std::string& id) {
        return state["participants"].contains(id) ? QString::fromStdString(textMember(state["participants"][id], "nickname", id)) : QString::fromStdString(id);
    };
    effects_.clear();
    for (const auto& e : state["effects"]) {
        QStringList targets;
        int remaining = -1;
        bool anyActive = false;
        for (const auto& a : e["applications"]) {
            if (textMember(a, "state") == "ENDED") continue;
            anyActive = true;
            targets << nick(textMember(a, "targetId"));
            if (a.contains("remaining") && a["remaining"].is_number()) remaining = std::max(remaining, a["remaining"].get<int>());
        }
        if (!anyActive) continue;
        QVariantMap row;
        const auto& def = e["definition"];
        row["id"] = QString::fromStdString(textMember(def, "id"));
        row["name"] =
            def.contains("name") && def["name"].is_string() ? QString::fromStdString(def["name"].get<std::string>()) : QStringLiteral("A secret effect");
        row["visibility"] = QString::fromStdString(textMember(def, "visibility"));
        row["targets"] = targets.join(QStringLiteral(", "));
        row["remaining"] = remaining;
        effects_ << row;
    }
    requests_.clear();
    for (const auto& r : state["requests"]) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(r, "id"));
        row["label"] = QString::fromStdString(textMember(r, "label"));
        row["target"] = nick(textMember(r, "targetId"));
        row["status"] = QString::fromStdString(textMember(r, "status"));
        row["stale"] = r.contains("staleAgainst") && !r["staleAgainst"].is_null();
        QVariantList changes;
        if (r.contains("original") && r["original"].is_array()) {
            const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(r["original"].dump()));
            changes = doc.array().toVariantList();
        }
        row["changes"] = changes;
        requests_ << row;
    }
    suggestions_.clear();
    for (const auto& r : state["ruleSuggestions"]) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(r, "id"));
        row["player"] = nick(textMember(r, "playerId"));
        row["rule"] = QString::fromStdString(textMember(r, "rule"));
        row["proposedValue"] = QString::fromStdString(textMember(r, "proposedValue"));
        row["note"] = QString::fromStdString(textMember(r, "note"));
        row["status"] = QString::fromStdString(textMember(r, "status"));
        row["response"] = r.contains("dmResponse") && r["dmResponse"].is_string() ? QString::fromStdString(r["dmResponse"].get<std::string>()) : QString();
        suggestions_ << row;
    }
    rewards_.clear();
    for (const auto& r : state["rewards"]) {
        QVariantMap row;
        row["id"] = QString::fromStdString(textMember(r, "id"));
        row["label"] = QString::fromStdString(textMember(r, "label"));
        row["target"] = nick(textMember(r, "targetId"));
        row["status"] = QString::fromStdString(textMember(r, "status"));
        row["note"] = r.contains("playerNote") && r["playerNote"].is_string() ? QString::fromStdString(r["playerNote"].get<std::string>()) : QString();
        rewards_ << row;
    }
    campaign_.clear();
    if (state["campaign"].is_object()) {
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(state["campaign"].dump()));
        campaign_ = doc.object().toVariantMap();
    }
    sessionLog_.clear();
    for (auto it = state["sessionLog"].rbegin(); it != state["sessionLog"].rend(); ++it) {
        QVariantMap row;
        row["kind"] = QString::fromStdString(textMember(*it, "kind"));
        row["text"] = QString::fromStdString(textMember(*it, "text"));
        sessionLog_ << row;
    }

    // a phone reported its character: the tracker follows
    struct Report {
        QString characterId;
        int hp, maxHp, ac;
    };
    std::vector<Report> reports;
    for (auto it = state["characters"].begin(); it != state["characters"].end(); ++it) {
        const QString who = QString::fromStdString(it.key());
        const int revision = intMember((*it), "revision");
        if (reportedRevision_.value(who, -1) == revision) continue;
        reportedRevision_.insert(who, revision);
        const auto& summary = (*it)["summary"];
        reports.push_back(
            {QString::fromStdString(textMember((*it), "characterId")), intMember(summary, "hp"), intMember(summary, "maxHp"), intMember(summary, "ac")});
    }
    ++tick_;
    emit changed();
    for (const auto& r : reports) emit characterReported(r.characterId, r.hp, r.maxHp, r.ac);
}

void SessionService::setCampaignDmDevice(const QString& deviceId, const QString& deviceKey) {
    if (host_) host_->setCampaignDmDevice(deviceId.toStdString(), deviceKey.toStdString());
}

QString SessionService::deviceKeyOf(const QString& participantId) const {
    if (!host_) return QString();
    const auto key = host_->deviceKeyOf(participantId.toStdString());
    return key ? QString::fromStdString(*key) : QString();
}

QString SessionService::deviceIdOf(const QString& participantId) const {
    if (!host_) return QString();
    const auto id = host_->deviceIdOf(participantId.toStdString());
    return id ? QString::fromStdString(*id) : QString();
}

QString SessionService::sendPrep(const QString& participantId, const QString& envelope) {
    if (!host_) return QStringLiteral("The room is not open.");
    if (!localIsDm_) return QStringLiteral("Only the DM sends a session prep.");
    if (envelope.isEmpty()) return QStringLiteral("This campaign's game has no DM side, so its session prep cannot be made.");
    const OrderedJson view = host_->projectState(localId_);
    const auto key = view.contains("devices") ? sealed::key32FromBase64(textMember(view["devices"], participantId.toUtf8().constData())) : std::nullopt;
    if (!key) return QStringLiteral("That device cannot receive a session prep.");
    const std::string box = sealPrepToDevice(envelope.toStdString(), *key, deviceidentity::keyPair());
    const QString why = dmOp(QLatin1String(protocol::op::kDmSendPrep), QVariantMap{{"to", participantId}, {"sealed", QString::fromStdString(box)}});
    if (why == QLatin1String(protocol::reason::kNotConnected)) return QStringLiteral("That device is not connected.");
    if (why == QLatin1String(protocol::reason::kPrepNotRead)) return QStringLiteral("That device's app cannot receive a session prep yet.");
    return why;
}

QString SessionService::dmOp(const QString& kind, const QVariantMap& fields) {
    if (!host_) return QStringLiteral("The room is not open.");
    QVariantMap body = fields;
    body.insert(QStringLiteral("kind"), kind);
    const QByteArray json = QJsonDocument::fromVariant(body).toJson(QJsonDocument::Compact);
    OrderedJson op;
    try {
        op = grimoire::parseJson(json.toStdString());
    } catch (const std::exception&) {
        return QStringLiteral("That could not be understood.");
    }
    const auto out = host_->localOp(localId_, op);
    QString why = QStringLiteral("No answer.");
    for (const auto& o : out) {
        if (o.frame.empty()) continue;
        try {
            const OrderedJson j = grimoire::parseJson(o.frame);
            if (textMember(j, "type") == "result") {
                const OrderedJson& r = j["result"];
                why = textMember(r, "status") == protocol::answer::kApplied ? QString()
                                                                            : QString::fromStdString(textMember(r, "reason", textMember(r, "status")));
            }
        } catch (const std::exception&) {}
    }
    dispatch(out);
    refresh();
    // a campaign linked or unlinked changes what the table may see of the monsters in a fight already open
    if (kind == QLatin1String(protocol::op::kDmSelectCampaign) || kind == QLatin1String(protocol::op::kDmUnlinkCampaign)) applyBridge();
    return why;
}

QString SessionService::participantFor(const QString& characterId) const {
    if (!host_ || characterId.isEmpty()) return {};
    const OrderedJson& participants = host_->state()["participants"];
    for (auto it = participants.begin(); it != participants.end(); ++it) {
        if (!flagMember((*it), "connected", false)) continue;
        if ((*it).contains("characterId") && (*it)["characterId"].is_string() &&
            QString::fromStdString((*it)["characterId"].get<std::string>()) == characterId) {
            return QString::fromStdString(it.key());
        }
    }
    return {};
}

QString SessionService::requestChange(const QString& characterId, const QString& label, const QVariantList& changes) {
    const QString participant = participantFor(characterId);
    if (participant.isEmpty()) return QStringLiteral("That player is not in the room.");
    return askParticipant(participant, label, changes);
}

QString SessionService::askAgain(const QString& requestId) {
    if (!host_) return QStringLiteral("The room is not open.");
    const std::string id = requestId.toStdString();
    const OrderedJson& requests = host_->state()["requests"];
    if (!requests.contains(id)) return QStringLiteral("That request is gone.");
    const OrderedJson r = requests[id];
    if (textMember(r, "status") != "PENDING") return QStringLiteral("That request has been answered already.");
    QVariantList changes;
    const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(r["original"].dump()));
    changes = doc.array().toVariantList();
    const QString target = QString::fromStdString(textMember(r, "targetId"));
    const QString label = QString::fromStdString(textMember(r, "label"));
    QVariantMap cancel;
    cancel.insert(QStringLiteral("requestId"), requestId);
    const QString why = dmOp(QString::fromLatin1(protocol::op::kDmCancelRequest), cancel);
    if (!why.isEmpty()) return why;
    return askParticipant(target, label, changes);
}

QString SessionService::askParticipant(const QString& participantId, const QString& label, const QVariantList& changes) {
    if (!host_) return QStringLiteral("The room is not open.");
    const OrderedJson& characters = host_->state()["characters"];
    int base = 0;
    if (characters.contains(participantId.toStdString())) base = intMember(characters[participantId.toStdString()], "revision");
    QVariantMap fields;
    fields.insert(QStringLiteral("requestId"), QStringLiteral("ask-%1-%2").arg(QString::number(QDateTime::currentMSecsSinceEpoch(), 36)).arg(++opCounter_));
    fields.insert(QStringLiteral("targetId"), participantId);
    fields.insert(QStringLiteral("baseRevision"), base);
    fields.insert(QStringLiteral("label"), label);
    fields.insert(QStringLiteral("changes"), changes);
    return dmOp(QString::fromLatin1(protocol::op::kDmRequestChange), fields);
}

void SessionService::setDm(const QString& participantId, bool dm) {
    if (!host_) return;
    OrderedJson caps = OrderedJson::array();
    caps.push_back(protocol::role::kPlayer);
    if (dm) caps.push_back(protocol::role::kDm);
    dispatch(host_->localOp(
        localId_, OrderedJson{{"kind", protocol::op::kHostAssignCapabilities}, {"participantId", participantId.toStdString()}, {"capabilities", caps}}));
    refresh();
}

void SessionService::startTicking() {
    if (!cohostTimer_) {
        cohostTimer_ = new QTimer(this);
        cohostTimer_->setInterval(1000);   // a lapsed ready, and the co-host's replica: at most once a second
        connect(cohostTimer_, &QTimer::timeout, this, [this] {
            if (!host_) return;
            const auto before = host_->cohostId();
            dispatch(host_->checkCohost());
            if (host_->cohostId() != before) refresh();
            checkTakenOver();
        });
    }
    cohostTimer_->start();
}

bool SessionService::takeOver(const RoomReplica& replica, const sealed::Key32& seed, QTcpServer* listener, const QString& participantId,
                              const QString& nickname, const QStringList& capabilities) {
    if (host_ || !listener || !listener->isListening()) return false;
    error_.clear();
    listener->setParent(this);
    listener->disconnect();
    connect(listener, &QTcpServer::newConnection, this, &SessionService::accept);
    servers_ << listener;
    SessionHost::Options options;
    options.sessionId = textMember(replica.state, "sessionId");
    options.dmPolicy = SessionHost::DmPolicy::Manual;
    options.sealed = requireProtection_ ? SessionHost::Sealing::Required : SessionHost::Sealing::Optional;
    options.takeOverFrom = replica;
    options.roomSeed = seed;
    host_ = std::make_unique<SessionHost>(std::move(options));
    std::vector<std::string> caps;
    for (const QString& c : capabilities) caps.push_back(c.toStdString());
    localId_ = participantId.toStdString();
    localIsDm_ = capabilities.contains(QString::fromLatin1(protocol::role::kDm));
    localToken_ = host_->registerLocalHost(localId_, nickname.toStdString(), caps, true);
    tookOver_ = true;
    takenOverBy_.clear();
    hadGuests_ = false;
    comebackAwaited_ = false;
    lastCohost_.reset();
    address_ = listener->serverAddress().toString();
    port_ = listener->serverPort();
    try {
        roomCode_ = QString::fromStdString(encodeRoomCode(address_.toStdString()));   // phones join the new room by its code
    } catch (const std::exception&) {
        roomCode_.clear();
    }
    startTicking();
    refresh();
    return true;
}

// The old host: a room that had guests and has had none for 15 seconds, while it had told them where its co-host is, asks there. A room that
// answers is the one they went to: this page says so and offers to join it, at once when someone went on there with the co-host, and after
// the co-host had time to come back by itself when it is alone there (CONTRACTS.md "The takeover", point 6).
void SessionService::checkTakenOver() {
    if (!host_ || tookOver_ || !takenOverBy_.isEmpty()) return;
    if (connected() > 0) {
        hadGuests_ = true;
        aloneTicks_ = 0;
        comebackAwaited_ = false;
        lastCohost_ = host_->lastAnnouncement();
        return;
    }
    const auto& announced = lastCohost_;
    if (!hadGuests_ || !announced || ++aloneTicks_ < kAloneSecondsBeforeAsking || probe_) return;
    probe_ = new QTcpSocket(this);
    const QString who = QString::fromStdString(textMember(host_->state()["participants"][textMember(*announced, "participantId")], "nickname"));
    const auto done = [this] {
        probe_->disconnect(this);
        probe_->abort();
        probe_->deleteLater();
        probe_ = nullptr;
    };
    // something answering there is not enough (the phone app's check too): it must be this very room, by its session id, and not ended
    connect(probe_, &QTcpSocket::connected, this, [this] { probe_->write("{\"type\":\"peek\"}\n"); });
    connect(probe_, &QTcpSocket::readyRead, this, [this, who, done] {
        if (!probe_->canReadLine()) {
            if (probe_->bytesAvailable() > kMaxProbeAnswerBytes) {
                done();
                aloneTicks_ = 0;
            }
            return;
        }
        OrderedJson answer;
        try {
            answer = grimoire::parseJson(probe_->readLine().toStdString());
        } catch (const std::exception&) {}
        const bool same = host_ && peekShowsRoom(answer, textMember(host_->state(), "sessionId"));
        done();
        if (!same) {
            aloneTicks_ = 0;   // asked again in 15 seconds
            return;
        }
        // a co-host alone there comes back here by itself (it steps down, point 7): offering both at once would split the table. It is asked once more
        // later, and offered then if it has not come back (one that does not step down: an older app, or one that cannot reach this room)
        if (intMember(answer, "participantCount", 0) < 2 && !comebackAwaited_) {
            comebackAwaited_ = true;
            aloneTicks_ = kAloneSecondsBeforeAsking - kComebackSeconds;
            return;
        }
        takenOverBy_ = who.isEmpty() ? QStringLiteral("another device") : who;
        emit changed();
    });
    connect(probe_, &QTcpSocket::errorOccurred, this, [this, done](QAbstractSocket::SocketError) {
        done();
        aloneTicks_ = 0;   // asked again in 15 seconds
    });
    probe_->connectToHost(QString::fromStdString(textMember(*announced, "address")), static_cast<quint16>(intMember(*announced, "port", 0)));
}

void SessionService::dropNetworkForTests() {
    for (QTcpServer* server : servers_) {
        server->close();
        server->deleteLater();
    }
    servers_.clear();
    const QList<QTcpSocket*> open = sockets_.values();
    for (QTcpSocket* socket : open) socket->abort();   // each goes as a lost connection does, and the room hears it
}

bool SessionService::listenAgainForTests() {
    auto* server = new QTcpServer(this);
    if (!server->listen(QHostAddress(QHostAddress::LocalHost), static_cast<quint16>(port_))) {   // a test's room listens on this computer's own address only
        server->deleteLater();
        return false;
    }
    connect(server, &QTcpServer::newConnection, this, &SessionService::accept);
    servers_ << server;
    return true;
}

void SessionService::joinTakenOverRoom() {
    if (!host_) return;
    const auto announced = lastCohost_;   // as checkTakenOver found it
    if (!announced) return;
    const OrderedJson restore = localIsDm_ ? host_->state() : OrderedJson();   // what the DM hid, brought back by its device
    const QString nickname = QString::fromStdString(textMember(host_->state()["participants"][localId_], "nickname"));
    const std::string id = localId_, token = localToken_;
    const std::string trusted = trustedRestoreHost(host_->state(), textMember(*announced, "participantId"));   // read from this room, before it closes
    closeForGood();
    SessionClientService::instance().rejoinAs(
        QString::fromStdString(textMember(*announced, "address")), intMember(*announced, "port", 0), QString::fromStdString(id), QString::fromStdString(token),
        QString::fromStdString(textMember(*announced, "roomPublicKey")), nickname, restore, QString::fromStdString(trusted));
}

// This computer joined the room taken over, or its co-host gave the room back to the old host (CONTRACTS.md "The takeover", points 6 and 7): the room
// goes on there. Its file goes too, after it is closed, so this page does not offer to open it again as it was left (as the phone app does).
void SessionService::closeForGood() {
    stop();
    if (const QString path = roomFile(); !path.isEmpty()) QFile::remove(path);
    emit changed();   // hasSavedRoom
}

void SessionService::setCohost(const QString& participantId) {
    if (!host_ || !host_->state()["participants"].contains(participantId.toStdString())) return;
    OrderedJson caps = OrderedJson::array();
    for (const auto& c : host_->state()["participants"][participantId.toStdString()]["capabilities"])
        if (c == protocol::role::kDm || c == protocol::role::kPlayer) caps.push_back(c);
    caps.push_back(protocol::role::kCohost);
    dispatch(host_->localOp(
        localId_, OrderedJson{{"kind", protocol::op::kHostAssignCapabilities}, {"participantId", participantId.toStdString()}, {"capabilities", caps}}));
    refresh();
}

QString SessionService::cohostName() const {
    if (!host_) return {};
    const auto id = host_->cohostId();
    return id ? QString::fromStdString(textMember(host_->state()["participants"][*id], "nickname")) : QString();
}

void SessionService::syncEncounter(const QString& json) {
    lastEncounter_ = json;
    applyBridge();
}

void SessionService::applyBridge() {
    if (!host_ || applying_ || lastEncounter_.isEmpty()) return;
    applying_ = true;
    try {
        const Encounter encounter = Encounter::fromJson(grimoire::parseJson(lastEncounter_.toStdString()));
        // how much of a monster the table sees is the linked campaign's policy (ADR-006); with none linked it is what it always was
        const OrderedJson& campaign = host_->state()["campaign"];
        const auto ops = encounterOps(encounter, host_->state(), monsterVisibilityFrom(campaign));
        for (const auto& body : ops) dispatch(host_->localOp(localId_, body));
        if (!ops.empty()) refresh();
    } catch (const std::exception&) {
        // an unreadable fight is not sent
    }
    applying_ = false;
}

QVariantMap SessionService::vitalsFor(const QString& characterId) const {
    QVariantMap out;
    out.insert(QStringLiteral("known"), false);
    if (!host_ || characterId.isEmpty() || !localIsDm_) return out;   // a character's vitals are the DM's to see, not the host's
    const OrderedJson& characters = host_->state()["characters"];
    for (auto it = characters.begin(); it != characters.end(); ++it) {
        if (!(*it).contains("characterId") || !(*it)["characterId"].is_string() ||
            QString::fromStdString((*it)["characterId"].get<std::string>()) != characterId)
            continue;
        if (!(*it).contains("vitals") || !(*it)["vitals"].is_object()) return out;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString((*it)["vitals"].dump()));
        out = doc.object().toVariantMap();
        out.insert(QStringLiteral("known"), true);
        return out;
    }
    return out;
}
