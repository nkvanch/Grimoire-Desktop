#pragma once

#include "core/ruleset/dnd5e/live/RoomAddress.h"
#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <QHash>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <functional>
#include <memory>
#include <optional>

class QTcpServer;
class QTcpSocket;
class QQmlEngine;
class QJSEngine;

// The room: the live session host (core/ruleset/dnd5e/live/SessionHost) given a TCP listener, so the phone app's players can join this computer's
// fight from the same network with a room code. Frames are one JSON message per line, as the phone app sends them.
class SessionService : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(RoomService)
    QML_SINGLETON
    Q_PROPERTY(bool running READ running NOTIFY changed)
    // whether the LOCAL participant holds the DM capability on this room -- false in "host-only" mode (G22), where
    // this device just relays the network and the DM/players claim their roles from their own devices
    Q_PROPERTY(bool localIsDm READ localIsDm NOTIFY changed)
    Q_PROPERTY(QString roomCode READ roomCode NOTIFY changed)
    Q_PROPERTY(QString address READ address NOTIFY changed)
    // the networks this computer is on that players could be on too, best first: [{address, label, hotspot}]. A router's Wi-Fi, a phone's hotspot
    // and a hotspot this computer makes are all there; the room opens on the one chosen, or the first (RoomAddress.h)
    Q_PROPERTY(QVariantList addresses READ addresses NOTIFY changed)
    Q_PROPERTY(QString chosenAddress READ chosenAddress NOTIFY changed)
    // the sealed transport (LIVE-SEC-003): how many of the people connected are not on a protected connection (an older app that cannot protect it), and whether
    // the room turns such connections away. Set before the room is opened.
    Q_PROPERTY(int unprotected READ unprotected NOTIFY changed)
    Q_PROPERTY(bool requireProtection READ requireProtection WRITE setRequireProtection NOTIFY changed)
    Q_PROPERTY(int port READ port NOTIFY changed)
    Q_PROPERTY(
        QVariantList participants READ participants NOTIFY changed)   // [{id, nickname, connected, dm, requestedDm, character, rulesetNotice, notAllowed}]
    Q_PROPERTY(int needsAttention READ needsAttention NOTIFY
                   changed)   // characters the DM should look at: on another rules version than the campaign, or holding what it does not allow
    Q_PROPERTY(int connected READ connected NOTIFY changed)
    Q_PROPERTY(QString cohostName READ cohostName NOTIFY changed)
    // decision 2, the takeover: this computer took the room over from a host that went; or, as the old host, the room was taken over by someone
    Q_PROPERTY(bool tookOver READ tookOver NOTIFY changed)
    Q_PROPERTY(QString takenOverBy READ takenOverBy NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QVariantList effects READ effects NOTIFY changed)   // running effects: [{id, name, visibility, targets, remaining}]
    Q_PROPERTY(QVariantList requests READ requests NOTIFY changed)   // changes asked of players: [{id, label, target, status, summary}]
    Q_PROPERTY(QVariantList suggestions READ suggestions NOTIFY changed)   // rules players suggest: [{id, player, rule, proposedValue, note, status}]
    Q_PROPERTY(QVariantList rewards READ rewards NOTIFY changed)   // [{id, label, target, status, note}]
    Q_PROPERTY(QVariantList sessionLog READ sessionLog NOTIFY changed)   // newest first: [{kind, text}]
    Q_PROPERTY(bool hasSavedRoom READ hasSavedRoom NOTIFY changed)
    // changes whenever the room's state does, so a view built from vitalsFor() can follow it
    Q_PROPERTY(int vitalsTick READ vitalsTick NOTIFY changed)
    Q_PROPERTY(bool ended READ ended NOTIFY changed)
    Q_PROPERTY(QVariantMap campaign READ campaign NOTIFY changed)   // the campaign policy the room publishes, or {}

public:
    static SessionService& instance();
    static SessionService* create(QQmlEngine*, QJSEngine*);
    ~SessionService() override;

    bool running() const { return host_ != nullptr; }
    bool localIsDm() const { return localIsDm_; }
    QString roomCode() const { return roomCode_; }
    QString address() const { return address_; }
    QVariantList addresses() const;
    int unprotected() const { return host_ ? host_->unprotectedCount() : 0; }
    bool requireProtection() const { return requireProtection_; }
    // Read when the room is opened. A room that is open keeps what it was opened with, so the switch does not move while one is: it would show
    // "only protected devices" over a room that still lets the others in.
    // Kept in the settings, so it is what it was when Grimoire opens again.
    void setRequireProtection(bool require);
    QString chosenAddress() const;
    // What only the tests set, so the program people run cannot be told by its environment to open its port to everyone (backlog 3/09, 2026-11-16):
    // a port of their own (0: any free one; -1: the app's own), how many connections one address may hold (-1: the app's limit), and a stand-in list
    // of this computer's networks ("name=address,name=address"; empty: the system's).
    void setPortForTests(int port) { portForTests_ = port; }
    void setPerAddressForTests(int count) { perAddressForTests_ = count; }
    void setAddressesForTests(const QString& addresses) { addressesForTests_ = addresses; }
    void setRoomFileForTests(const QString& path) { roomFileForTests_ = path; }
    void setMaxUnsentBytesForTests(qint64 bytes) {
        maxUnsentBytes_ = bytes > 0 ? bytes : kMaxUnsentBytes;
    }   // 0: the real limit   // this room's own file, as on a computer of its own (empty: as usual)
    QString addressesForTests() const { return addressesForTests_; }
    // Tests only: a second room service beside the app's own, for the old host of a takeover while the app's own becomes the new room through its
    // co-host (the old and the new host are one object in the app); and that host's computer dropping off the network, its room going on in memory.
    static SessionService* createForTests(QObject* parent) { return new SessionService(parent); }
    void dropNetworkForTests();
    bool listenAgainForTests();   // back on the network after dropNetworkForTests: the room listens again on its port, as it was
    // which network to open the room on; one this computer is not on is ignored. Takes effect when the room is opened. The room takes connections that
    // arrive on that network (and from this computer itself) and no others: see accept().
    Q_INVOKABLE void chooseAddress(const QString& address) {
        chosen_ = address;
        emit changed();
    }
    int port() const { return port_; }
    QVariantList participants() const { return participants_; }
    int needsAttention() const { return needsAttention_; }
    int connected() const;
    QString error() const { return error_; }
    QVariantList effects() const { return effects_; }
    QVariantList requests() const { return requests_; }
    QVariantList suggestions() const { return suggestions_; }
    QVariantList rewards() const { return rewards_; }
    QVariantList sessionLog() const { return sessionLog_; }
    QVariantMap campaign() const { return campaign_; }
    bool hasSavedRoom() const;
    int vitalsTick() const { return tick_; }
    bool ended() const;

    // opens the room: the last one again when one was kept (the same players can come back with their tokens), or a new one
    // what a player's phone reported of a character beyond hit points and armor class: {known, tempHp, speed, exhaustion, conditions,
    // concentration, deathSaves, resources, spellSlots, passives, defenses, effects}. {known: false} when nothing was reported.
    Q_INVOKABLE QVariantMap vitalsFor(const QString& characterId) const;
    // hostRole: "host+dm" (the local device is also the DM) or "host" (this device only relays the network;
    // the DM and players claim their roles from their own devices -- G22)
    Q_INVOKABLE void start(const QString& roomName, int maxParticipants, bool fresh, const QString& hostRole);
    // the session is over: players are told, and the room stops taking changes
    Q_INVOKABLE QString endSession();
    Q_INVOKABLE void stop();
    // a phone that asked to be a second DM waits for this; revoking sends them back to being a player
    Q_INVOKABLE void setDm(const QString& participantId, bool dm);
    // the co-host (decision 2): the host's own choice of who takes the room over, kept while that one can
    Q_INVOKABLE void setCohost(const QString& participantId);
    QString cohostName() const;   // who is co-host, by nickname; empty when no one can take the room over
    bool tookOver() const { return tookOver_; }
    QString takenOverBy() const { return takenOverBy_; }
    // The co-host's app, when the host is gone: the room again, from the replica it kept, on the listener and key it announced, as the participant it
    // was (its own capabilities kept, plus host). False when a room is already open here.
    bool takeOver(const grimoire::RoomReplica& replica, const grimoire::sealed::Key32& seed, QTcpServer* listener, const QString& participantId,
                  const QString& nickname, const QStringList& capabilities);
    // the old host, once its room was taken over: close it here and join the new one as the participant it was, bringing back what it hid
    Q_INVOKABLE void joinTakenOverRoom();
    void closeForGood();   // the room goes on elsewhere: closed, and its file deleted so it is not offered to be opened again

    // any op of the DM's, by kind and fields (the protocol's dm.* ops); returns "" when it was applied, else why not
    Q_INVOKABLE QString dmOp(const QString& kind, const QVariantMap& fields);
    // the DM on this computer sends a session prep (an envelope's JSON, CampaignViewModel::prepEnvelope) to a device in the room, sealed to that
    // device's key and from this device's (decision 3); "" or why not, in words
    Q_INVOKABLE QString sendPrep(const QString& participantId, const QString& envelope);
    // the linked campaign's DM device (decision 2): seated as DM when it joins while no one holds dm. Empty: none.
    Q_INVOKABLE void setCampaignDmDevice(const QString& deviceId, const QString& deviceKey = QString());
    // the device a participant said it is; empty when it said none (for the campaign to remember the DM the host seats)
    Q_INVOKABLE QString deviceIdOf(const QString& participantId) const;
    Q_INVOKABLE QString deviceKeyOf(const QString& participantId) const;   // the key its hello gave, "" when none
    // the connected participant that plays this character, or ""
    QString participantFor(const QString& characterId) const;
    // asks that player to take changes to their character: they accept, modify or refuse on their phone. "" when sent, else why not.
    QString requestChange(const QString& characterId, const QString& label, const QVariantList& changes);
    // the same, for a participant of the room by id
    // a request that went stale (their character changed): withdrawn, and asked again against the character as it is now
    Q_INVOKABLE QString askAgain(const QString& requestId);
    Q_INVOKABLE QString askParticipant(const QString& participantId, const QString& label, const QVariantList& changes);

    // the fight as the DM's tracker has it (Encounter JSON); the room is brought in line when it is open
    void syncEncounter(const QString& json);

signals:
    void changed();
    // a player's phone reported their character (the tracker follows it)
    void characterReported(const QString& characterId, int hp, int maxHp, int ac);

private:
    explicit SessionService(QObject* parent = nullptr);
    void accept();
    bool dropOldest(const std::function<bool(const QString&, QTcpSocket*)>& wanted);
    void dispatch(const std::vector<grimoire::Outbound>& out);
    void refresh();
    int tick_ = 0;
    QTimer* cohostTimer_ = nullptr;   // every second: a co-host's ready that lapsed, and the replica it is sent when the room changed
    void startTicking();
    void checkTakenOver();   // the old host: everyone gone for a while, and the co-host it announced answers there
    std::string localId_ = "grimoire-host";   // this computer's own participant: the co-host's id after a takeover
    std::string localToken_;
    bool tookOver_ = false;
    QString takenOverBy_;
    int aloneTicks_ = 0;   // seconds the room has had guests before and has none now
    bool hadGuests_ = false;
    bool comebackAwaited_ = false;   // the co-host was found alone where it went, and given time to come back by itself
    // where the co-host said it would be, as it was the last second this room had guests: the room forgets its co-host as soon as that one's
    // connection drops, which is exactly when the old host needs to know where it went
    std::optional<grimoire::OrderedJson> lastCohost_;
    QTcpSocket* probe_ = nullptr;
    void keepRoom();
    QString roomFile() const;
    void applyBridge();
    std::vector<grimoire::HostAddress> candidateAddresses() const;

    bool localIsDm_ = true;
    std::unique_ptr<grimoire::SessionHost> host_;
    // the room listens on the chosen network's address and on this computer's own (two listeners, one port), not on every network it is on
    QList<QTcpServer*> servers_;
    QHash<QString, QTcpSocket*> sockets_;
    QHash<QTcpSocket*, QString> ids_;
    QHash<QTcpSocket*, QByteArray> buffers_;
    int nextConn_ = 1;
    QString roomCode_;
    QString address_;
    QString chosen_;
    bool requireProtection_ = false;
    int portForTests_ = -1;
    int perAddressForTests_ = -1;
    QString addressesForTests_;
    QString roomFileForTests_;
    static constexpr qint64 kMaxUnsentBytes = 16 * 1024 * 1024;   // what may wait for one device that does not read (audit finding 18)
    qint64 maxUnsentBytes_ = kMaxUnsentBytes;
    int port_ = 7743;
    QVariantList participants_;
    int needsAttention_ = 0;
    QVariantList effects_, requests_, suggestions_, rewards_, sessionLog_;
    QVariantMap campaign_;
    QHash<QString, int> reportedRevision_;   // participant -> the character revision last passed on
    int opCounter_ = 0;
    QString error_;
    QString lastEncounter_;
    bool applying_ = false;
};
