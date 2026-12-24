#pragma once

#include "core/ruleset/dnd5e/live/SessionPeerClient.h"
#include "core/ruleset/dnd5e/live/SessionPrep.h"

#include <QByteArray>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

class QTcpSocket;
class QTimer;
class QTcpServer;
class QQmlEngine;
class QJSEngine;

// Joining someone else's room (G21): the same wire protocol core/ruleset/dnd5e/live/SessionPeerClient speaks, given a real TCP
// connection, the way ui/SessionService gives core/ruleset/dnd5e/live/SessionHost one. Part 1 was a read-only observer seat; part
// 2a adds attaching a local character and responding to the DM's change requests -- accept or reject, and watch
// the attached character's own document update once the host confirms it. Part 2b adds the rest: a "modify"
// counter-proposal (including resending after a staleness refusal), a Public Persona, rule suggestions, and
// responding to DM-granted Rewards.
class SessionClientService : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(RoomClientService)
    QML_SINGLETON
    Q_PROPERTY(QString status READ status NOTIFY changed)   // "Disconnected" | "Connecting…" | "Connected" | an error
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    Q_PROPERTY(QString roomName READ roomName NOTIFY changed)
    // whether this connection is protected (the sealed transport), and whether the room's key is not the one remembered from the last join (the join stopped there)
    Q_PROPERTY(bool protectedConnection READ protectedConnection NOTIFY changed)
    Q_PROPERTY(bool roomKeyChanged READ roomKeyChanged NOTIFY changed)
    // join only rooms that protect their connections: a room that does not (the phone app's host today) is refused, and nothing of this app is sent to it. Kept between runs.
    Q_PROPERTY(bool onlyProtected READ onlyProtected WRITE setOnlyProtected NOTIFY changed)
    // what became of the person's actions (LIVE-FAULT-001): how many have not reached the room yet (they are sent when the connection is back), and, in words, the room's
    // latest refusal of one, if it refused any
    Q_PROPERTY(int pendingActions READ pendingActions NOTIFY changed)
    Q_PROPERTY(QString lastRefusal READ lastRefusal NOTIFY changed)
    Q_PROPERTY(QVariantList participants READ participants NOTIFY changed)   // [{id, nickname, connected, dm, self}]
    Q_PROPERTY(QVariantMap activeEncounter READ activeEncounter NOTIFY changed)   // {} when nothing is active
    Q_PROPERTY(QVariantMap campaignPolicy READ campaignPolicy NOTIFY changed)   // the rules of the campaign linked to the room; {} when none
    // the session preps this device keeps (decision 3): [{campaignId, campaignName, from, view, revision, locked, why, otherDevice, payload?}];
    // `payload` only when it may be read (full, or this device is now that campaign's DM, and nothing stops it opening)
    Q_PROPERTY(QVariantList receivedPreps READ receivedPreps NOTIFY changed)
    Q_PROPERTY(QVariantList sessionLog READ sessionLog NOTIFY changed)   // newest first
    // unresolved change requests targeting me: [{id, label, originalChanges, stale}]
    Q_PROPERTY(QVariantList pendingRequests READ pendingRequests NOTIFY changed)
    // resolved change requests targeting me, for feedback on what actually happened (incl. after a Modify):
    // [{id, label, status, originalChanges, finalApplied}]
    Q_PROPERTY(QVariantList resolvedRequests READ resolvedRequests NOTIFY changed)
    // my own Public Persona (what OTHER players see instead of my real summary): {enabled,name,hp,maxHp,ac}, or
    // {enabled:false} before one is ever set
    Q_PROPERTY(QVariantMap persona READ persona NOTIFY changed)
    Q_PROPERTY(QVariantList pendingRewards READ pendingRewards NOTIFY changed)   // targeting me, status PENDING
    Q_PROPERTY(QVariantList resolvedRewards READ resolvedRewards NOTIFY changed)   // targeting me, status != PENDING
    Q_PROPERTY(QVariantList mySuggestions READ mySuggestions NOTIFY changed)   // my own rule suggestions, any status
    Q_PROPERTY(QString error READ error NOTIFY changed)
    Q_PROPERTY(QString prepProblem READ prepProblem NOTIFY changed)   // why the received session preps are not all here, or not kept
    // decision 2, the takeover: the nickname of the device the room moved to when the host went, once this app followed it; empty otherwise
    Q_PROPERTY(QString nowHosting READ nowHosting NOTIFY changed)
    // the DM's hidden state held back because the room is now hosted by a device that is not a DM's: whose it is; empty when nothing is held
    Q_PROPERTY(QString restoreHeldFor READ restoreHeldFor NOTIFY changed)

public:
    static SessionClientService& instance();
    static SessionClientService* create(QQmlEngine*, QJSEngine*);
    ~SessionClientService() override;

    QString status() const;
    bool connected() const;
    bool sessionEnded() const;   // the room said its host ended the session: nothing to rejoin, nothing to take over
    QString roomName() const;
    // whether the room reads this packet in this format (the phone app's host reads format 1 of every baseline packet)
    bool protectedConnection() const { return peer_ && peer_->sealedChannel(); }
    bool roomKeyChanged() const { return peer_ && peer_->keyChanged(); }
    bool onlyProtected() const;
    int pendingActions() const { return peer_ ? static_cast<int>(peer_->pendingOps()) : 0; }
    QString lastRefusal() const;
    void setOnlyProtected(bool only);
    // the person has decided to trust this room's new key (after being told it changed): the old one is forgotten and the join is tried again
    Q_INVOKABLE void trustNewRoomKey();
    Q_INVOKABLE bool roomReads(const QString& packetType, int format) const { return peer_ && peer_->roomPackets().reads(packetType.toStdString(), format); }
    QVariantList participants() const;
    QVariantMap activeEncounter() const;
    QVariantMap campaignPolicy() const;
    QVariantList receivedPreps() const;
    // a .grimoire-prep file opened and kept (it proves no sender); "" or why it cannot be opened
    Q_INVOKABLE QString openPrepFile(const QUrl& file);
    // this app holding dm in someone else's room sends a session prep to a device there, sealed to that device's key; "" when sent, or why not
    Q_INVOKABLE QString sendPrep(const QString& participantId, const QString& envelope);
    // Accepts the key the room now names for a device that was sealed to before under another one (it was set up again): sendPrep refuses a
    // changed key until then, as the room could have put its own there.
    Q_INVOKABLE void trustNewDeviceKey(const QString& participantId);
    QVariantList sessionLog() const;
    QVariantList pendingRequests() const;
    QVariantList resolvedRequests() const;
    QVariantMap persona() const;
    QVariantList pendingRewards() const;
    QVariantList resolvedRewards() const;
    QVariantList mySuggestions() const;
    QString error() const { return error_; }
    QString prepProblem() const;

    // characterId: "" for a read-only seat, same as part 1's behaviour unchanged
    Q_INVOKABLE void connectToRoom(const QString& host, int port, const QString& nickname, const QString& characterId = QString());
    // the person asked to leave: no further automatic reconnect
    Q_INVOKABLE void disconnectFromRoom();

    // decision: "accept" | "reject" | "modify" (acknowledgeStale resends a decision the host already refused once
    // for staleness -- see `pendingRequests`'s own "stale" flag). For "modify" with real edited amounts, use
    // respondModify instead; this still accepts "modify" with no `modified` body for completeness.
    Q_INVOKABLE void respond(const QString& requestId, const QString& decision, bool acknowledgeStale = false);
    // sends a counter-proposed set of changes in place of the DM's own, accepting the request with them
    Q_INVOKABLE void respondModify(const QString& requestId, const QVariantList& modifiedChanges, bool acknowledgeStale = false);
    // tells the DM what the attached character currently looks like -- call it once after attaching and again
    // whenever it changes, so a later request's staleness check means something
    // {name, hp, maxHp, ac} and, when known, rulesetId and notAllowed ([{type, id, name}]), sent beside the summary, for the DM
    Q_INVOKABLE void reportCharacter(const QVariantMap& report);
    // drains whatever the host has approved for me since the last call, for the caller to apply:
    // [{requestId, changes}] -- each handed out at most once
    Q_INVOKABLE QVariantList takeAcceptedRequests();

    // sets or updates this device's own Public Persona; enabled=false shows the real sheet to other players again
    Q_INVOKABLE void setPersona(bool enabled, const QString& name, int hp, int maxHp, int ac);
    // proposes a house-rule change for the DM to review
    Q_INVOKABLE void suggestRule(const QString& rule, const QString& proposedValue, const QString& note);
    // decision: "accept" | "reject" | "modify" (note required, non-empty, for "modify")
    Q_INVOKABLE void respondReward(const QString& rewardId, const QString& decision, const QString& note = QString());
    // whether this app can take the room over if its host goes (decision 2): while true it tells the room so every 10 seconds; false tells it at once
    Q_INVOKABLE void setReadyToTakeOver(bool ready);
    QString nowHosting() const { return nowHosting_; }
    QString restoreHeldFor() const { return restoreHeldFor_; }
    // the DM chooses to send what it hid to the room's host all the same (that device will hold it)
    Q_INVOKABLE void restoreAnyway();
    // the old host joining the room its co-host took over: as the participant it was, with its token, trusting the announced key; when it was the DM,
    // what it kept is sent as dm.restore once it is welcomed
    void rejoinAs(const QString& host, int port, const QString& participantId, const QString& token, const QString& roomKey, const QString& nickname,
                  const grimoire::OrderedJson& restore, const QString& trustedHost = QString());

signals:
    void changed();

private:
    explicit SessionClientService(QObject* parent = nullptr);
    void open();   // (re)opens the socket with the identity already set up
    void sendFrame(const std::string& frame);
    void breakConnection();
    static QString resumeSecret();
    void onReadyRead();
    void onDisconnected();
    void tooMuch();
    void scheduleRetry();
    void tryFailed(const QString& why);
    bool tryHeard_ = false;   // the room has said something on this try: an open connection alone is not a room (macOS opens one to a closed port)
    bool reached_ = false;   // this join has been in the room: a try that fails is followed by another
    std::string peerId() const;   // a stable per-install id, made once and kept in QSettings
    std::vector<grimoire::KeptPrep> kept_;   // the session preps this device keeps, read from their file when first needed
    QString keptPath_;
    bool keptRead_ = false;
    void readKept();
    void writeKept();
    void openReceivedPreps();   // what the room relayed, opened with this device's secret and kept

    std::unique_ptr<grimoire::SessionPeerClient> peer_;
    QTcpSocket* socket_ = nullptr;
    QByteArray buffer_;
    QTimer* retryTimer_ = nullptr;
    QTimer* readyTimer_ = nullptr;
    // the takeover (decision 2): where this app can be reached if it takes the room over, and the key its room would have
    QTcpServer* standby_ = nullptr;
    grimoire::sealed::Key32 standbySeed_{};
    void openStandby();
    void closeStandby();
    QTimer* lostTimer_ = nullptr;   // the host gone this long and not back: take over, or follow the co-host
    void onHostLost();
    void afterFrames();
    std::optional<grimoire::OrderedJson> restoreOnWelcome_;
    std::string restoreTrustedHost_;   // the announced co-host, when it was a DM in this device's view before the takeover
    QString nowHosting_;
    QString restoreHeldFor_;
    std::string participantIdOverride_;   // the old host rejoining as the participant it was
    // the room this app took over from (CONTRACTS.md "The takeover", point 7): while no one has followed it into the room it hosts now, it looks there
    // every 10 seconds, and goes back as the participant it was once that host answers again
    struct OldRoom {
        QString host;
        int port = 0;
        std::string sessionId;
        std::string participantId;
        QString nickname;
        QString characterId;
    };
    std::optional<OldRoom> oldRoom_;
    QTimer* lookBackTimer_ = nullptr;
    QTcpSocket* look_ = nullptr;
    std::unique_ptr<grimoire::SessionPeerClient> lookPeer_;
    void lookBack();
    void endLook();
    void stopLookingBack();
    void join(const QString& host, int port, const QString& nickname, const QString& characterId);
    bool readyToTakeOver_ = false;
    void sayReady();
    int retryCount_ = 0;
    bool leaving_ = false;   // disconnectFromRoom() was called: no automatic reconnect
    bool refused_ = false;   // the room turned this connection away and said why (full, say): an answer, so no automatic try; Join asks again
    bool blocked_ =
        false;   // the connection was ended for a reason retrying would not change (a changed key, a packet that did not verify): no automatic reconnect
    QString host_;
    int port_ = 0;
    QString nickname_;
    QString characterId_;
    QString error_;
    QString prepProblem_;
};
