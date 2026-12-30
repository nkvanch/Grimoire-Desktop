#include "core/ruleset/dnd5e/live/RoomAddress.h"
#include "core/ruleset/dnd5e/live/ProtocolWords.h"
#include "core/io/JsonMembers.h"
#include "ui/SessionClientService.h"
#include "ui/KeptFile.h"
#include "ui/SessionService.h"
#include "ui/DeviceIdentity.h"
#include "core/ruleset/dnd5e/live/DmChallenge.h"
#include "ui/RulesetService.h"
#include <set>
#include <QJsonObject>
#include <QFile>
#include <QDir>
#include <QStandardPaths>

#include "core/ruleset/dnd5e/live/SessionHost.h"
#include "core/io/JsonParse.h"

#include <QJSEngine>
#include <QJsonDocument>
#include <QQmlEngine>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUuid>

#include <algorithm>

using namespace grimoire;

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

QVariantMap toMap(const OrderedJson& json) { return QJsonDocument::fromJson(QByteArray::fromStdString(json.dump())).toVariant().toMap(); }

QVariantList toList(const OrderedJson& json) { return QJsonDocument::fromJson(QByteArray::fromStdString(json.dump())).toVariant().toList(); }

QSettings& settings() {
    static QSettings s;
    return s;
}

constexpr int kMaxRetries = 40;
constexpr int kMaxRetryDelayMs = 15000;
constexpr int kTakeoverGraceMs = 5000;   // the host gone this long: the co-host takes over and the others follow it (CONTRACTS.md "The takeover")

const QString kEnded = QStringLiteral("The host ended the session.");
constexpr qint64 kMaxLookBytes = 1 << 20;   // an answer to a look larger than this is no room's: without it a look would read without end

// a connection's trouble in words; Qt's own text for the rare rest. A try the room never answered found no room: macOS opens a connection
// to a closed port for a moment and then fails it in words of its own ("Connection refused" as a network error), so any trouble but a
// close says nothing answered.
QString socketTrouble(QAbstractSocket::SocketError error, const QString& qtText, bool heard) {
    if (error == QAbstractSocket::RemoteHostClosedError) return QStringLiteral("The room closed the connection.");
    if (!heard || error == QAbstractSocket::ConnectionRefusedError) return QStringLiteral("Nothing answers at the room's address: it may have closed.");
    return qtText;
}

} // namespace

SessionClientService& SessionClientService::instance() {
    static SessionClientService* service = new SessionClientService();
    return *service;
}

SessionClientService* SessionClientService::create(QQmlEngine*, QJSEngine*) {
    SessionClientService* service = &instance();
    QJSEngine::setObjectOwnership(service, QJSEngine::CppOwnership);
    return service;
}

SessionClientService::SessionClientService(QObject* parent) : QObject(parent) {}

SessionClientService::~SessionClientService() { disconnectFromRoom(); }

std::string SessionClientService::peerId() const {
    return participantIdOverride_.empty() ? deviceidentity::deviceId().toStdString() : participantIdOverride_;   // the device's id is the participant's
}   // the device's id is the participant's

void SessionClientService::connectToRoom(const QString& host, int port, const QString& nickname, const QString& characterId) {
    participantIdOverride_.clear();
    restoreOnWelcome_.reset();
    join(host, port, nickname, characterId);
}

void SessionClientService::rejoinAs(const QString& host, int port, const QString& participantId, const QString& token, const QString& roomKey,
                                    const QString& nickname, const OrderedJson& restore, const QString& trustedHost) {
    settings().setValue(QStringLiteral("session/token/%1:%2").arg(host).arg(port), token);
    settings().setValue(QStringLiteral("session/roomKey/%1:%2").arg(host).arg(port), roomKey);
    participantIdOverride_ = participantId.toStdString();
    restoreOnWelcome_.reset();
    if (restore.is_object()) restoreOnWelcome_ = restore;
    join(host, port, nickname, QString());
    restoreTrustedHost_ = trustedHost.toStdString();   // after join, which forgets the last room's
}

void SessionClientService::join(const QString& host, int port, const QString& nickname, const QString& characterId) {
    stopLookingBack();
    leaving_ = false;
    nowHosting_.clear();
    restoreHeldFor_.clear();
    restoreTrustedHost_.clear();
    blocked_ = false;
    reached_ = false;
    if (retryTimer_) retryTimer_->stop();   // the room before this one is not tried again
    if (lostTimer_) lostTimer_->stop();
    retryCount_ = 0;
    error_.clear();
    // what a player types is the room code (as on the phone app), the host's address, or an address with a port: decoded, never looked up
    std::string problem;
    const auto target = parseJoinTarget(host.toStdString(), port, &problem);
    if (!target) {
        error_ = QString::fromStdString(problem);
        emit changed();
        return;
    }
    host_ = QString::fromStdString(target->host);
    port_ = target->port;
    nickname_ = nickname.trimmed().isEmpty() ? QStringLiteral("Player") : nickname.trimmed();
    characterId_ = characterId;

    const QString tokenKey = QStringLiteral("session/token/%1:%2").arg(host_).arg(port_);
    const QString storedToken = settings().value(tokenKey).toString();
    SessionPeerClient::Config config;
    config.participantId = peerId();
    config.nickname = nickname_.toStdString();
    config.requestedCapabilities = {protocol::role::kPlayer};
    if (!participantIdOverride_.empty()) config.requestedCapabilities = {};   // the old host comes back as what it was
    // what the app keeps between runs so that the room recognizes it and its new actions are not taken for old ones: a secret of its own that proves who it is when the room's
    // welcome was lost, and the number of the last action it sent, by the room's session (the room remembers the ones it answered)
    config.resumeSecret = resumeSecret().toStdString();
    // which device this is and its key, so a DM can seal a session prep to it (decision 3)
    config.deviceId = deviceidentity::deviceId().toStdString();
    config.devicePublicKey = deviceidentity::publicKeyText().toStdString();
    // the campaign's DM device proving its key to a room linked to the campaign: opened with this device's secret, never sent
    config.answerDmChallenge = [](const std::string& box, const std::string& roomKey) {
        return answerToDmChallenge(box, roomKey, deviceidentity::keyPair().secret);
    };
    const QString opsPrefix = QStringLiteral("session/ops/%1:%2/").arg(host_).arg(port_);
    config.keptOpCounter = [opsPrefix](const std::string& session) { return settings().value(opsPrefix + QString::fromStdString(session), 0).toInt(); };
    config.keepOpCounter = [opsPrefix](const std::string& session, int counter) { settings().setValue(opsPrefix + QString::fromStdString(session), counter); };
    // the room's key as it was when this room was last joined (trust on first use): nothing is asked of the person, and a room that is not that room says so
    const QString keyKey = QStringLiteral("session/roomKey/%1:%2").arg(host_).arg(port_);
    const QString knownKey = settings().value(keyKey).toString();
    if (!knownKey.isEmpty()) config.knownRoomKey = knownKey.toStdString();
    config.allowPlain = !onlyProtected();
    if (!storedToken.isEmpty()) config.token = storedToken.toStdString();
    if (!characterId_.isEmpty()) config.characterId = characterId_.toStdString();
    peer_ = std::make_unique<SessionPeerClient>(config);
    open();
}

void SessionClientService::sendFrame(const std::string& frame) {
    if (frame.empty() || !socket_ || !peer_) return;
    // sealed once the connection's channel is settled; nothing at all before that, or once the connection is broken (SessionPeerClient::wire gives nothing then)
    const std::string onTheWire = peer_->wire(frame);
    if (onTheWire.empty()) return;
    socket_->write(QByteArray::fromStdString(onTheWire) + '\n');
}

// a secret this app chose once, kept with its identity. It is never sent: each room is sent a key made from it and that room's own key (SessionPeerClient)
namespace {
// where the received preps are kept: GRIMOIRE_RECEIVED_PREPS_FILE (":memory:" keeps them nowhere), else beside the campaigns
QString receivedPrepsPath() {
    const QString override = qEnvironmentVariable("GRIMOIRE_RECEIVED_PREPS_FILE");
    if (override == QStringLiteral(":memory:")) return {};
    if (!override.isEmpty()) return override;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/received-session-preps.json");
}
}   // namespace

void SessionClientService::readKept() {
    const QString path = receivedPrepsPath();
    if (keptRead_ && path == keptPath_) return;
    keptRead_ = true;
    keptPath_ = path;
    kept_.clear();
    prepProblem_.clear();
    if (path.isEmpty()) return;
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) return;
    try {
        kept_ = keptPrepsFromJson(grimoire::parseJson(in.readAll().toStdString()));
    } catch (const std::exception&) {
        in.close();
        prepProblem_ = QStringLiteral("The session preps kept here could not be read, so their file was put aside as %1.").arg(keptfile::putAside(path));
    }
}

void SessionClientService::writeKept() {
    if (keptPath_.isEmpty()) return;
    static const QString kNotKept = QStringLiteral("The session prep could not be kept, so it is gone when this program closes: ");
    if (const QString why = keptfile::write(keptPath_, keptPrepsToJson(kept_).dump()); !why.isEmpty()) prepProblem_ = kNotKept + why;
    else if (prepProblem_.startsWith(kNotKept)) prepProblem_.clear();   // it is kept now
}

QString SessionClientService::prepProblem() const {
    const_cast<SessionClientService*>(this)->readKept();
    return prepProblem_;
}

void SessionClientService::openReceivedPreps() {
    if (!peer_) return;
    const auto received = peer_->drainReceivedPreps();
    if (received.empty()) return;
    readKept();
    const grimoire::sealed::KeyPair device = deviceidentity::keyPair();
    for (const auto& r : received) {
        const auto opened = openPrepFromDevice(r.sealedBox, device.secret);
        if (!opened) continue;   // not sealed to this device, or changed on the way: dropped
        OrderedJson json;
        try {
            json = grimoire::parseJson(opened->text);
        } catch (const std::exception&) {
            continue;
        }
        auto envelope = PrepEnvelope::fromJson(json);
        if (!envelope) continue;
        keepPrep(kept_, *envelope, grimoire::sealed::base64Encode(opened->senderPublicKey.data(), opened->senderPublicKey.size()));
    }
    writeKept();
    emit changed();
}

QString SessionClientService::openPrepFile(const QUrl& file) {
    QFile in(file.isLocalFile() ? file.toLocalFile() : file.toString());
    if (!in.open(QIODevice::ReadOnly)) return QStringLiteral("Could not open %1").arg(in.fileName());
    OrderedJson json;
    try {
        json = grimoire::parseJson(in.readAll().toStdString());
    } catch (const std::exception&) {
        return QString::fromLatin1(kUnreadablePrep);
    }
    auto envelope = PrepEnvelope::fromJson(json);
    if (!envelope) return QString::fromLatin1(kUnreadablePrep);
    readKept();
    keepPrep(kept_, *envelope, std::string());   // a file proves no sender: its own entry
    writeKept();
    emit changed();
    return qs(whyNotOpen(*envelope, RulesetService::instance().catalog()));
}

QString SessionClientService::sendPrep(const QString& participantId, const QString& envelope) {
    if (!peer_ || !connected()) return QStringLiteral("Not connected to a room.");
    if (envelope.isEmpty()) return QStringLiteral("This campaign's game has no DM side, so its session prep cannot be made.");
    const OrderedJson& view = peer_->view();
    const std::string named = view.contains("devices") ? textMember(view["devices"], participantId.toUtf8().constData()) : std::string();
    const auto key = named.empty() ? std::nullopt : grimoire::sealed::key32FromBase64(named);
    if (!key) return QStringLiteral("That device cannot receive a session prep.");
    // trust on first use: the key this device was first sealed to is kept. A room that later names another one is not believed until the DM
    // says the device was set up again, since a dishonest host could put its own key there, open the prep and pass it on.
    const QString pinName = QStringLiteral("session/deviceKey/%1").arg(participantId);
    const QString pinned = settings().value(pinName).toString();
    if (!pinned.isEmpty() && pinned != qs(named)) {
        return QStringLiteral("This device's key is not the one it had before, so the prep was not sent. If that device was set up again, accept its new "
                              "key and send again; if not, the room may be reading what passes through it.");
    }
    if (pinned.isEmpty()) settings().setValue(pinName, qs(named));
    const std::string box = sealPrepToDevice(envelope.toStdString(), *key, deviceidentity::keyPair());
    sendFrame(peer_->buildOp(OrderedJson{{"kind", protocol::op::kDmSendPrep}, {"to", participantId.toStdString()}, {"sealed", box}}));
    emit changed();
    return QString();
}

void SessionClientService::trustNewDeviceKey(const QString& participantId) {
    if (!peer_) return;
    const OrderedJson& view = peer_->view();
    const std::string named = view.contains("devices") ? textMember(view["devices"], participantId.toUtf8().constData()) : std::string();
    if (named.empty()) return;
    settings().setValue(QStringLiteral("session/deviceKey/%1").arg(participantId), qs(named));
}

QVariantList SessionClientService::receivedPreps() const {
    const_cast<SessionClientService*>(this)->readKept();
    // this device holds dm in a room linked to that campaign: a blocked prep of it is no longer locked (CONTRACTS.md, point 7)
    bool dmHere = false;
    for (const QVariant& p : participants())
        if (p.toMap().value("self").toBool() && p.toMap().value("dm").toBool()) dmHere = connected();
    const QString linked = campaignPolicy().value("campaignId").toString();
    QVariantList out;
    std::set<std::string> seen;
    for (const auto& k : kept_) {
        const auto& e = k.envelope;
        QVariantMap row;
        row["campaignId"] = qs(e.campaignId);
        row["campaignName"] = qs(e.campaignName);
        row["from"] = qs(e.fromNickname);
        row["view"] = qs(e.view);
        row["revision"] = static_cast<qlonglong>(e.revision);
        row["otherDevice"] = !seen.insert(e.campaignId).second;   // a second one for the campaign came from another device
        const QString why = qs(whyNotOpen(e, RulesetService::instance().catalog()));
        row["why"] = why;
        const bool locked = e.view == "blocked" && !(dmHere && linked == qs(e.campaignId));
        row["locked"] = locked;
        if (!locked && why.isEmpty()) row["payload"] = QJsonDocument::fromJson(QByteArray::fromStdString(e.payload.dump())).object().toVariantMap();
        out << row;
    }
    return out;
}

QString SessionClientService::resumeSecret() {
    QString secret = settings().value(QStringLiteral("session/resumeSecret")).toString();
    if (secret.size() < 16) {
        secret = QUuid::createUuid().toString(QUuid::WithoutBraces) + QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings().setValue(QStringLiteral("session/resumeSecret"), secret);
    }
    settings().remove(QStringLiteral("session/resumeKey"));   // an earlier build kept the secret that was sent to every room, under this name: no longer used
    return secret;
}

// the room's latest refusal of an action, in words the person can use
QString SessionClientService::lastRefusal() const {
    if (!peer_) return {};
    const SessionPeerClient::OpOutcome* latest = nullptr;
    for (const auto& [id, outcome] : peer_->outcomes()) {
        if (outcome.status != protocol::answer::kApplied && (!latest || outcome.seq > latest->seq)) latest = &outcome;
    }
    if (!latest) return {};
    const std::string& r = latest->reason;
    if (latest->status == protocol::answer::kForbidden) return QStringLiteral("The room did not take that: your role here does not allow it.");
    if (latest->status == protocol::answer::kStale)
        return QStringLiteral(
            "The room did not take that: what it acts on has changed since this app last saw it. Look again, and repeat it if it still applies.");
    if (r == protocol::reason::kSessionEnded) return QStringLiteral("The room did not take that: the session has ended.");
    if (r == protocol::reason::kCharacterTaken) return QStringLiteral("The room did not take that: another player in the room has that character.");
    if (r == protocol::reason::kSuggestionExists) return QStringLiteral("The room did not take that: that suggestion was already made.");
    if (r == protocol::reason::kTooManySuggestions)
        return QStringLiteral("The room did not take that: %1 of your rule suggestions are waiting for the DM already.").arg(kMaxWaitingSuggestions);
    if (r == protocol::reason::kRuleSuggestionsDisabled) return QStringLiteral("The room did not take that: this campaign does not take rule suggestions.");
    if (r == protocol::reason::kSequenceConsumed)
        return QStringLiteral("The room did not take that: it had already dealt with an action of that number. Leave the room and join again.");
    if (r == "sequence-gap") return QStringLiteral("The room did not take that: it is out of step with this app. Leave the room and join again.");
    return QStringLiteral("The room did not take that action (%1).").arg(QString::fromStdString(r));
}

bool SessionClientService::onlyProtected() const { return settings().value(QStringLiteral("session/onlyProtected"), false).toBool(); }

void SessionClientService::setOnlyProtected(bool only) {
    settings().setValue(QStringLiteral("session/onlyProtected"), only);
    emit changed();
}

void SessionClientService::open() {
    if (socket_) {
        socket_->disconnect(this);
        socket_->deleteLater();
    }
    buffer_.clear();
    tryHeard_ = false;
    refused_ = false;
    socket_ = new QTcpSocket(this);
    connect(socket_, &QTcpSocket::connected, this, [this] {
        if (!peer_) return;
        peer_->connecting();
        // the first packet goes as it is: a secure_hello, or the plain hello when this app does not seal. Everything after it goes through sendFrame.
        const std::string opening = peer_->openingFrame();
        socket_->write(QByteArray::fromStdString(opening) + '\n');
        emit changed();
    });
    connect(socket_, &QTcpSocket::readyRead, this, &SessionClientService::onReadyRead);
    connect(socket_, &QTcpSocket::disconnected, this, &SessionClientService::onDisconnected);
    connect(socket_, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
        // a closed socket never hides why the room turned this app away, or that its host ended the session
        if (socket_ && !blocked_ && !sessionEnded() && !tryHeard_) return tryFailed(socketTrouble(e, socket_->errorString(), false));
        // a room that turned this app away said why just before it closed: that stays, not the closed socket. Otherwise the next try follows.
        if (socket_ && !blocked_ && (sessionEnded() || !refused_))
            error_ = sessionEnded() ? kEnded : socketTrouble(e, socket_->errorString(), true) + QStringLiteral(" Trying again…");
        emit changed();
    });
    socket_->connectToHost(host_, port_);
    emit changed();
}

// A try the room never answered: its socket is dropped unheard (no `disconnected` handling), and the next try is scheduled here once this
// app has been in the room
// (a first join that finds nothing stops there: the code may be another room's).
void SessionClientService::tryFailed(const QString& why) {
    // closed at once: left to the next try, Windows still had it trying, and a room back in the meantime took a connection no one used
    socket_->disconnect(this);
    socket_->abort();
    socket_->deleteLater();
    socket_ = nullptr;
    if (peer_) peer_->closed();   // macOS opens the connection before it fails, so the peer may have been told it was connecting
    const bool again = reached_ && !leaving_;
    error_ = again ? why + QStringLiteral(" Trying again…") : why;
    if (again) scheduleRetry();   // which says "Could not stay connected to the room." once the tries are used up
    emit changed();
}

void SessionClientService::onReadyRead() {
    if (!socket_ || !peer_) return;
    const QByteArray got = socket_->readAll();
    if (!got.isEmpty()) tryHeard_ = reached_ = true;   // the room answered: from now on a lost connection is tried again
    buffer_ += got;
    int newline;
    while ((newline = buffer_.indexOf('\n')) >= 0) {
        const QByteArray line = buffer_.left(newline).trimmed();
        buffer_.remove(0, newline + 1);
        if (line.isEmpty()) continue;
        for (const std::string& reply : peer_->onFrame(line.toStdString())) sendFrame(reply);
        openReceivedPreps();
        if (!connected() && !peer_->lastError().empty()) {   // what the room said when it turned this app away; asking again is the person's call
            error_ = qs(peer_->lastError()) + QStringLiteral(" Press Join to try again.");
            refused_ = true;
        }
        if (peer_->broken()) return breakConnection();
    }
    // let in: a later drop starts its tries afresh (a connection alone does not count, or a room that closes each one would be asked every second)
    if (connected()) retryCount_ = 0;
    afterFrames();
    if (static_cast<size_t>(buffer_.size()) > kMaxFrameBytes) return tooMuch();
    if (peer_->token()) {
        settings().setValue(QStringLiteral("session/token/%1:%2").arg(host_).arg(port_), qs(*peer_->token()));
    }
    if (connected() && peer_->sealedChannel() && !peer_->roomKey().empty()) {
        settings().setValue(QStringLiteral("session/roomKey/%1:%2").arg(host_).arg(port_),
                            qs(peer_->roomKey()));   // kept, to notice a different room next time
    }
    emit changed();
}

// a room that sends more than the protocol allows in one frame is not one to stay in: the connection is dropped (and retried like any other)
void SessionClientService::tooMuch() {
    error_ = QStringLiteral("The room sent more data than a room should, so the connection was dropped.");
    buffer_.clear();
    socket_->abort();
}

// a connection that cannot go on for a reason retrying would not change (the room's key changed, a packet did not verify): dropped, the reason shown, and not retried
void SessionClientService::breakConnection() {
    error_ = peer_ ? qs(peer_->lastError()) : QString();
    blocked_ = true;
    buffer_.clear();
    if (socket_) socket_->abort();
    emit changed();
}

void SessionClientService::trustNewRoomKey() {
    if (!peer_) return;
    settings().remove(QStringLiteral("session/roomKey/%1:%2").arg(host_).arg(port_));
    connectToRoom(host_, port_, nickname_, characterId_);
}

void SessionClientService::onDisconnected() {
    if (peer_) peer_->closed();
    if (sessionEnded()) error_ = kEnded;   // a phone that ends its room closes it too: no retry, and no co-host takes an ended room over
    emit changed();
    // a room that never welcomed this app (it is full, say) was never shown to it: there is no co-host of it to look for
    if (!leaving_ && !blocked_ && !refused_ && !sessionEnded() && peer_ && !peer_->view().empty()) {
        if (!lostTimer_) {
            lostTimer_ = new QTimer(this);
            lostTimer_->setSingleShot(true);
            connect(lostTimer_, &QTimer::timeout, this, [this] {
                if (!leaving_ && peer_ && !connected()) onHostLost();
            });
        }
        // the host says how long to wait for it (5 to 60 seconds); one that said nothing gets the usual wait
        int grace = kTakeoverGraceMs;
        if (peer_ && peer_->cohostAnnouncement()) grace = std::clamp(intMember(*peer_->cohostAnnouncement(), "graceSeconds", 5), 5, 60) * 1000;
        if (!lostTimer_->isActive()) lostTimer_->start(grace);
    }
    if (!leaving_ && !blocked_ && !refused_ && !sessionEnded()) scheduleRetry();
}

void SessionClientService::scheduleRetry() {
    if (retryCount_ >= kMaxRetries) {
        error_ = QStringLiteral("Could not stay connected to the room.");
        emit changed();
        return;
    }
    if (!retryTimer_) {
        retryTimer_ = new QTimer(this);
        retryTimer_->setSingleShot(true);
        connect(retryTimer_, &QTimer::timeout, this, [this] {
            if (!leaving_ && peer_) open();
        });
    }
    const int delay = std::min(1000 * (1 << retryCount_), kMaxRetryDelayMs);
    ++retryCount_;
    retryTimer_->start(delay);
}

void SessionClientService::disconnectFromRoom() {
    stopLookingBack();
    leaving_ = true;
    if (lostTimer_) lostTimer_->stop();
    closeStandby();
    readyToTakeOver_ = false;
    if (readyTimer_) readyTimer_->stop();
    if (retryTimer_) retryTimer_->stop();
    if (socket_) {
        socket_->disconnect(this);
        socket_->disconnectFromHost();
        socket_->deleteLater();
        socket_ = nullptr;
    }
    peer_.reset();
    emit changed();
}

QString SessionClientService::status() const {
    if (!peer_) return QStringLiteral("Disconnected");
    if (sessionEnded()) return kEnded;
    if (!connected() && !error_.isEmpty()) return error_;
    switch (peer_->status()) {
    case SessionPeerClient::Status::Connected: return QStringLiteral("Connected");
    case SessionPeerClient::Status::Connecting: return QStringLiteral("Connecting…");
    default: return QStringLiteral("Disconnected");
    }
}

bool SessionClientService::connected() const { return peer_ && peer_->status() == SessionPeerClient::Status::Connected; }

bool SessionClientService::sessionEnded() const { return peer_ && flagMember(peer_->view(), "ended", false); }

QString SessionClientService::roomName() const { return peer_ ? qs(textMember(peer_->view(), "roomName")) : QString(); }

QVariantList SessionClientService::participants() const {
    QVariantList out;
    if (!peer_) return out;
    const OrderedJson& ps = objectOrEmpty(peer_->view(), "participants");
    if (!ps.is_object()) return out;
    for (auto it = ps.begin(); it != ps.end(); ++it) {
        const OrderedJson& p = it.value();
        bool isDm = false;
        for (const auto& c : arrayOrEmpty(p, "capabilities"))
            if (c.is_string() && c.get<std::string>() == protocol::role::kDm) isDm = true;
        QVariantMap row;
        row["id"] = qs(it.key());
        row["nickname"] = qs(textMember(p, "nickname"));
        row["connected"] = flagMember(p, "connected", false);
        row["dm"] = isDm;
        row["self"] = it.key() == peerId();
        out << row;
    }
    return out;
}

QVariantMap SessionClientService::campaignPolicy() const {
    if (!peer_ || !peer_->view().is_object() || !peer_->view().contains("campaign") || !peer_->view()["campaign"].is_object()) return {};
    return toMap(peer_->view()["campaign"]);
}

QVariantMap SessionClientService::activeEncounter() const {
    if (!peer_) return {};
    const OrderedJson& encs = objectOrEmpty(peer_->view(), "encounters");
    if (!encs.is_object()) return {};
    for (auto it = encs.begin(); it != encs.end(); ++it) {
        if (flagMember(it.value(), "active", false)) return toMap(it.value());
    }
    return {};
}

QVariantList SessionClientService::sessionLog() const {
    if (!peer_) return {};
    const OrderedJson& log = arrayOrEmpty(peer_->view(), "sessionLog");
    QVariantList out = toList(log);
    std::reverse(out.begin(), out.end());
    return out;
}

QVariantList SessionClientService::pendingRequests() const {
    QVariantList out;
    if (!peer_) return out;
    const OrderedJson& requests = objectOrEmpty(peer_->view(), "requests");
    if (!requests.is_object()) return out;
    const std::string me = peerId();
    for (auto it = requests.begin(); it != requests.end(); ++it) {
        const OrderedJson& r = it.value();
        if (textMember(r, "targetId") != me) continue;
        if (textMember(r, "status") != "PENDING") continue;
        QVariantMap row;
        row["id"] = qs(it.key());
        row["label"] = qs(textMember(r, "label"));
        row["originalChanges"] = toList(arrayOrEmpty(r, "original"));
        row["stale"] = !memberOrNull(r, "staleAgainst").is_null();
        out << row;
    }
    return out;
}

QVariantList SessionClientService::resolvedRequests() const {
    QVariantList out;
    if (!peer_) return out;
    const OrderedJson& requests = objectOrEmpty(peer_->view(), "requests");
    if (!requests.is_object()) return out;
    const std::string me = peerId();
    for (auto it = requests.begin(); it != requests.end(); ++it) {
        const OrderedJson& r = it.value();
        if (textMember(r, "targetId") != me) continue;
        const std::string status = textMember(r, "status");
        if (status.empty() || status == "PENDING") continue;
        QVariantMap row;
        row["id"] = qs(it.key());
        row["label"] = qs(textMember(r, "label"));
        row["status"] = qs(status);
        row["originalChanges"] = toList(arrayOrEmpty(r, "original"));
        row["finalApplied"] = toList(arrayOrEmpty(r, "finalApplied"));
        out << row;
    }
    return out;
}

QVariantMap SessionClientService::persona() const {
    if (!peer_) return QVariantMap{{"enabled", false}};
    const OrderedJson& characters = objectOrEmpty(peer_->view(), "characters");
    const OrderedJson& mine = characters.is_object() ? characters.value(peerId(), OrderedJson()) : OrderedJson();
    if (!mine.is_object() || !memberOrNull(mine, "persona").is_object()) return QVariantMap{{"enabled", false}};
    return toMap(mine["persona"]);
}

QVariantList SessionClientService::pendingRewards() const {
    QVariantList out;
    if (!peer_) return out;
    const OrderedJson& rewards = objectOrEmpty(peer_->view(), "rewards");
    if (!rewards.is_object()) return out;
    for (auto it = rewards.begin(); it != rewards.end(); ++it) {
        if (textMember(it.value(), "status") != "PENDING") continue;
        QVariantMap row = toMap(it.value());
        row["id"] = qs(it.key());
        out << row;
    }
    return out;
}

QVariantList SessionClientService::resolvedRewards() const {
    QVariantList out;
    if (!peer_) return out;
    const OrderedJson& rewards = objectOrEmpty(peer_->view(), "rewards");
    if (!rewards.is_object()) return out;
    for (auto it = rewards.begin(); it != rewards.end(); ++it) {
        if (textMember(it.value(), "status") == "PENDING") continue;
        QVariantMap row = toMap(it.value());
        row["id"] = qs(it.key());
        out << row;
    }
    return out;
}

QVariantList SessionClientService::mySuggestions() const {
    QVariantList out;
    if (!peer_) return out;
    const OrderedJson& suggestions = objectOrEmpty(peer_->view(), "ruleSuggestions");
    if (!suggestions.is_object()) return out;
    for (auto it = suggestions.begin(); it != suggestions.end(); ++it) {
        QVariantMap row = toMap(it.value());
        row["id"] = qs(it.key());
        out << row;
    }
    return out;
}

void SessionClientService::respond(const QString& requestId, const QString& decision, bool acknowledgeStale) {
    if (!peer_) return;
    sendFrame(peer_->respondFrame(requestId.toStdString(), decision.toStdString(), nullptr, acknowledgeStale));
    emit changed();
}

void SessionClientService::respondModify(const QString& requestId, const QVariantList& modifiedChanges, bool acknowledgeStale) {
    if (!peer_) return;
    const QByteArray bytes = QJsonDocument::fromVariant(modifiedChanges).toJson(QJsonDocument::Compact);
    OrderedJson changes;
    try {
        changes = grimoire::parseJson(bytes.toStdString());
    } catch (const std::exception&) {
        return;
    }
    sendFrame(peer_->respondFrame(requestId.toStdString(), "modify", changes, acknowledgeStale));
    emit changed();
}

void SessionClientService::sayReady() {
    // a room without co-hosts is not asked; nor is one this app is not connected to (a ready queued now would go out stale at the welcome)
    if (!peer_ || !connected() || !peer_->roomPackets().reads("cohost", 1)) return;
    if (!readyToTakeOver_) return sendFrame(peer_->cohostUnreadyFrame());
    if (!standby_ || !standby_->isListening()) return sendFrame(peer_->cohostReadyFrame());
    const sealed::RoomKey key = sealed::roomKeyFromSeed(standbySeed_);
    sendFrame(peer_->cohostReadyFrame(standby_->serverAddress().toString().toStdString(), standby_->serverPort(),
                                      sealed::base64Encode(key.publicKey.data(), key.publicKey.size())));
}

// after each batch of frames: back from a drop, ready to take over in a room that has co-hosts, and the DM's restore once welcomed
void SessionClientService::afterFrames() {
    if (!peer_ || !connected()) return;
    if (lostTimer_) lostTimer_->stop();
    const OrderedJson& caps = peer_->view()["participants"][peerId()]["capabilities"];
    const bool dm = caps.is_array() && std::find(caps.begin(), caps.end(), OrderedJson(protocol::role::kDm)) != caps.end();
    if (restoreOnWelcome_ && dm) {
        if (restoreGoesToDm(peer_->view(), peerId(), restoreTrustedHost_)) {
            sendFrame(peer_->buildOp(OrderedJson{{"kind", protocol::op::kDmRestore}, {"state", *restoreOnWelcome_}}));
            restoreOnWelcome_.reset();
            restoreHeldFor_.clear();
        } else if (restoreHeldFor_.isEmpty()) {
            // a player's device hosts now: what the DM hid stays here until the DM says otherwise
            for (auto it = peer_->view()["participants"].begin(); it != peer_->view()["participants"].end(); ++it)
                for (const auto& c : arrayOrEmpty(*it, "capabilities"))
                    if (c == protocol::role::kHost) restoreHeldFor_ = QString::fromStdString(textMember(*it, "nickname"));
            if (restoreHeldFor_.isEmpty()) restoreHeldFor_ = QStringLiteral("another device");
        }
    }
    if (!standby_ && peer_->sealedChannel() && peer_->roomPackets().reads("cohost", 1)) {
        openStandby();
        setReadyToTakeOver(true);   // a desktop can take a room over whenever it is in one
    }
}

// a listener on the address this app reaches the room from, taking no one until it takes the room over
void SessionClientService::restoreAnyway() {
    if (!peer_ || !connected() || !restoreOnWelcome_) return;
    sendFrame(peer_->buildOp(OrderedJson{{"kind", protocol::op::kDmRestore}, {"state", *restoreOnWelcome_}}));
    restoreOnWelcome_.reset();
    restoreHeldFor_.clear();
    emit changed();
}

void SessionClientService::openStandby() {
    if (!socket_) return;
    standby_ = new QTcpServer(this);
    // the usual room port when it is free here, so phones can join the room taken over by its code (which names only the address); any other if not
    constexpr quint16 kUsualRoomPort = 7743;
    if (!standby_->listen(socket_->localAddress(), kUsualRoomPort) && !standby_->listen(socket_->localAddress(), 0)) {
        closeStandby();
        return;
    }
    connect(standby_, &QTcpServer::newConnection, this, [this] {
        while (standby_ && standby_->hasPendingConnections()) {
            QTcpSocket* early = standby_->nextPendingConnection();
            early->abort();
            early->deleteLater();
        }
    });
    standbySeed_ = sealed::freshSeed();
}

void SessionClientService::closeStandby() {
    if (!standby_) return;
    standby_->close();
    standby_->deleteLater();
    standby_ = nullptr;
    sealed::wipe(standbySeed_.data(), standbySeed_.size());
}

// the host is gone and has not come back: the co-host starts the room again here; anyone else goes where the room said its co-host is
void SessionClientService::onHostLost() {
    const OrderedJson view = peer_->view();
    const OrderedJson& participants = memberOrNull(view, "participants");
    const OrderedJson& me = memberOrNull(participants, peerId().c_str());
    QStringList keep;
    bool cohost = false;
    for (const auto& c : arrayOrEmpty(me, "capabilities")) {
        if (c == protocol::role::kCohost) cohost = true;
        if (c == protocol::role::kDm || c == protocol::role::kPlayer) keep << QString::fromStdString(c.get<std::string>());
    }
    if (cohost && peer_->replica() && standby_) {
        const RoomReplica replica = *peer_->replica();
        const sealed::Key32 seed = standbySeed_;
        QTcpServer* listener = standby_;
        standby_ = nullptr;   // the room's now
        listener->disconnect(this);
        const QString id = QString::fromStdString(peerId()), nickname = nickname_;
        const OldRoom old{host_, port_, textMember(replica.state, "sessionId"), peerId(), nickname_, characterId_};
        disconnectFromRoom();
        if (!SessionService::instance().takeOver(replica, seed, listener, id, nickname, keep)) {
            listener->deleteLater();
            return;
        }
        oldRoom_ = old;
        if (!lookBackTimer_) {
            lookBackTimer_ = new QTimer(this);
            lookBackTimer_->setInterval(10000);   // followers arrive within seconds; a host that was only away is seen back at the next look
            connect(lookBackTimer_, &QTimer::timeout, this, &SessionClientService::lookBack);
        }
        lookBackTimer_->start();
        return;
    }
    const auto announced = peer_->cohostAnnouncement();
    if (!announced) return;   // no co-host was announced: keep trying the host
    nowHosting_ = QString::fromStdString(textMember(memberOrNull(participants, textMember(*announced, "participantId").c_str()), "nickname"));
    if (keep.contains(QString::fromLatin1(protocol::role::kDm))) {
        restoreOnWelcome_ = view;   // the DM brings back what the new room was never shown
        restoreTrustedHost_ = trustedRestoreHost(view, textMember(*announced, "participantId"));   // by itself only to a DM it knew
    }
    const auto where = peer_->followCohost();
    if (!where) return;
    if (retryTimer_) retryTimer_->stop();
    retryCount_ = 0;
    closeStandby();   // a new room, a new standby once welcomed there
    host_ = QString::fromStdString(where->first);
    port_ = where->second;
    open();
    emit changed();
}

// A co-host left alone in the room it took over looks whether the old host is back where it joined (CONTRACTS.md "The takeover", point 7): over a
// sealed connection that must show the key this app kept for that address, since the session id it compares is no secret. The same session there,
// not ended: that host was only away, and this app closes its room and goes back as the participant it was. What changed in its room alone stays behind.
void SessionClientService::lookBack() {
    SessionService& room = SessionService::instance();
    if (!oldRoom_ || !room.running() || !room.tookOver()) return stopLookingBack();   // that room was closed: nothing to step down from
    endLook();   // a look still unanswered since the last one is given up
    const QString knownKey = settings().value(QStringLiteral("session/roomKey/%1:%2").arg(oldRoom_->host).arg(oldRoom_->port)).toString();
    // someone followed it here: this room goes on. No key kept: nothing to know that room by (a co-host is only ever made in a sealed room)
    if (room.connected() > 0 || knownKey.isEmpty()) return;
    SessionPeerClient::Config config;
    config.peekOnly = true;
    config.knownRoomKey = knownKey.toStdString();
    lookPeer_ = std::make_unique<SessionPeerClient>(config);
    look_ = new QTcpSocket(this);
    connect(look_, &QTcpSocket::connected, this, [this] {
        lookPeer_->connecting();
        look_->write(QByteArray::fromStdString(lookPeer_->openingFrame()) + '\n');
    });
    connect(look_, &QTcpSocket::readyRead, this, [this] {
        while (look_->canReadLine()) {
            for (const auto& reply : lookPeer_->onFrame(look_->readLine().trimmed().toStdString())) {
                const std::string out = lookPeer_->wire(reply);
                if (!out.empty()) look_->write(QByteArray::fromStdString(out) + '\n');
            }
            if (lookPeer_->broken()) return endLook();   // not the room this app knew
            if (const auto& answer = lookPeer_->peekAnswer()) {
                const bool back = textMember(*answer, "sessionId") == oldRoom_->sessionId && !flagMember(*answer, "ended", false);
                endLook();
                if (back && SessionService::instance().connected() == 0) {
                    const OldRoom old = *oldRoom_;
                    SessionService::instance().closeForGood();
                    participantIdOverride_ = old.participantId;   // as the participant it was there, with the token kept for that address
                    restoreOnWelcome_.reset();
                    join(old.host, old.port, old.nickname, old.characterId);
                }
                return;
            }
        }
        if (look_->bytesAvailable() > kMaxLookBytes) endLook();
    });
    connect(look_, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) { endLook(); });
    look_->connectToHost(oldRoom_->host, static_cast<quint16>(oldRoom_->port));
}

void SessionClientService::endLook() {
    if (look_) {
        look_->disconnect(this);
        look_->abort();
        look_->deleteLater();
        look_ = nullptr;
    }
    lookPeer_.reset();
}

void SessionClientService::stopLookingBack() {
    oldRoom_.reset();
    if (lookBackTimer_) lookBackTimer_->stop();
    endLook();
}

void SessionClientService::setReadyToTakeOver(bool ready) {
    if (!readyTimer_) {
        readyTimer_ = new QTimer(this);
        readyTimer_->setInterval(10000);   // the room lets a ready lapse after 30 seconds
        connect(readyTimer_, &QTimer::timeout, this, [this] { sayReady(); });
    }
    if (ready == readyToTakeOver_) return;
    readyToTakeOver_ = ready;
    sayReady();
    if (ready) readyTimer_->start();
    else readyTimer_->stop();
}

void SessionClientService::setPersona(bool enabled, const QString& name, int hp, int maxHp, int ac) {
    if (!peer_) return;
    sendFrame(peer_->setPersonaFrame(enabled, name.toStdString(), hp, maxHp, ac));
    emit changed();
}

void SessionClientService::suggestRule(const QString& rule, const QString& proposedValue, const QString& note) {
    if (!peer_) return;
    sendFrame(peer_->suggestRuleFrame(rule.toStdString(), proposedValue.toStdString(), note.toStdString()));
    emit changed();
}

void SessionClientService::respondReward(const QString& rewardId, const QString& decision, const QString& note) {
    if (!peer_) return;
    sendFrame(peer_->respondRewardFrame(rewardId.toStdString(), decision.toStdString(), note.toStdString()));
    emit changed();
}

void SessionClientService::reportCharacter(const QVariantMap& report) {
    if (!peer_) return;
    QVariantMap summary = report;
    const std::string rulesetId = summary.take(QStringLiteral("rulesetId")).toString().toStdString();   // beside the summary, not in it
    const QVariant vitalsMap = summary.take(QStringLiteral("vitals"));
    const QVariant notAllowedRows = summary.take(QStringLiteral("notAllowed"));
    OrderedJson notAllowed = nullptr;
    if (notAllowedRows.isValid()) {
        notAllowed = OrderedJson::array();
        for (const QVariant& row : notAllowedRows.toList()) {
            const QVariantMap r = row.toMap();
            notAllowed.push_back({{"type", r.value("type").toString().toStdString()},
                                  {"id", r.value("id").toString().toStdString()},
                                  {"name", r.value("name").toString().toStdString()}});
        }
    }
    const auto jsonOf = [](const QVariant& map) { return grimoire::parseJson(QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact).toStdString()); };
    OrderedJson json, vitals = nullptr;
    try {
        json = jsonOf(summary);
        if (vitalsMap.isValid()) vitals = jsonOf(vitalsMap);
    } catch (const std::exception&) {
        return;
    }
    sendFrame(peer_->reportCharacterFrame(json, vitals, rulesetId, notAllowed));
    emit changed();
}

QVariantList SessionClientService::takeAcceptedRequests() {
    QVariantList out;
    if (!peer_) return out;
    for (const auto& [requestId, changes] : peer_->drainAcceptedRequests()) {
        QVariantMap row;
        row["requestId"] = qs(requestId);
        row["changes"] = toList(changes);
        out << row;
    }
    return out;
}
