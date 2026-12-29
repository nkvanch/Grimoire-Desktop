#pragma once

#include "core/ruleset/dnd5e/live/Campaign.h"

#include <QObject>
#include <QUrl>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

namespace grimoire {
class CharacterStore;
}
class CampaignPagesModel;

// The campaigns page: the campaigns kept on this computer, the one picked in detail, and what is done with it (a party of kept
// characters, fights put aside and run again, session notes). The data is core/ruleset/dnd5e/live/Campaign.
class CampaignViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList campaigns READ campaigns NOTIFY changed)     // [{id, name, summary}]
    Q_PROPERTY(QVariantMap selected READ selected NOTIFY changed)        // the picked one in full, or {}
    Q_PROPERTY(QString selectedId READ selectedId WRITE setSelectedId NOTIFY changed)
    // The picked campaign's two texts that are typed in place, with a signal of their own: a key press saves and must not rebuild `selected`
    // (every list on the page would be made again under the typing), yet the box has to show the saved text when it loses the focus.
    Q_PROPERTY(QString selectedDescription READ selectedDescription NOTIFY textsChanged)
    Q_PROPERTY(QString selectedNotes READ selectedNotes NOTIFY textsChanged)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // Home's card (D1): the campaign marked active, else the most recently changed one; {} when there is none.
    // {id, name, marked, activeQuests, partyCount, lastEntry}
    Q_PROPERTY(QVariantMap activeCampaign READ activeCampaign NOTIFY changed)
    Q_PROPERTY(CampaignPagesModel* pages READ pages CONSTANT)   // the picked campaign's pages and board

public:
    explicit CampaignViewModel(QObject* parent = nullptr);
    ~CampaignViewModel() override;

    QVariantList campaigns() const { return campaigns_; }
    QVariantMap selected() const { return selected_; }
    QString selectedId() const { return selectedId_; }
    QString selectedDescription() const;
    QString selectedNotes() const;
    void setSelectedId(const QString& id);
    QString message() const { return message_; }
    QVariantMap activeCampaign() const;
    CampaignPagesModel* pages() const { return pages_; }
    Q_INVOKABLE void setActive(const QString& id);   // "" clears
    // for the backup (D3): the whole book (with "pictures", those of its pages), and a restored one merged in (same ids replaced, the rest added, saved);
    // how many came in
    grimoire::OrderedJson bookJson() const;
    grimoire::OrderedJson bookJsonWithPictures() const;
    // prepared fights (D6): built from the monster library ahead of time; monsters are [{monsterId, count}]
    Q_INVOKABLE QVariantList findMonsters(const QString& query, const QString& rulesetId) const;
    // `monsters`: [{monsterId, count, wave}] (wave: the id of one of `waves`, or empty for the start); `waves`: [{id, name, trigger, round, note}] (phone features, Task 5)
    Q_INVOKABLE QString prepareEncounter(const QString& campaignId, const QString& name, const QString& notes, const QVariantList& monsters,
                                         const QVariantList& waves = QVariantList());   // the id, or ""
    Q_INVOKABLE QString updatePreparedEncounter(const QString& campaignId, const QString& encounterId, const QString& name, const QString& notes,
                                                const QVariantList& monsters, const QVariantList& waves = QVariantList());   // "" or why not
    Q_INVOKABLE QVariantList encounterMonsters(const QString& campaignId, const QString& encounterId) const;   // [{monsterId, name, count, installed, wave}]
    Q_INVOKABLE QVariantList encounterWaves(const QString& campaignId, const QString& encounterId) const;   // [{id, name, trigger, round, note}]
    Q_INVOKABLE QString exportEncounter(const QString& campaignId, const QString& encounterId, const QUrl& file);   // "" or why not
    int mergeBook(const grimoire::OrderedJson& book);

    Q_INVOKABLE QString createCampaign(const QString& name);
    Q_INVOKABLE void deleteCampaign(const QString& id);
    Q_INVOKABLE void rename(const QString& id, const QString& name);
    Q_INVOKABLE void setDescription(const QString& id, const QString& text);
    Q_INVOKABLE void setNotes(const QString& id, const QString& text);
    // Session prep (decision 3, CONTRACTS.md): the campaign's prep as an envelope's JSON, from this device, `view` "full" or "blocked", each one
    // newer than the last (revision); empty when the campaign's ruleset has no DM side. `nickname`: who it says sent it (empty: "the DM").
    Q_INVOKABLE QString prepEnvelope(const QString& id, const QString& view, const QString& nickname = QString());
    // a prep written to a file (not sealed: the page says so), remembered so Update writes the same file again one revision on; "" or why not
    Q_INVOKABLE QString exportPrep(const QString& id, const QString& view, const QUrl& file);
    Q_INVOKABLE QString updateExportedPrep(const QString& id);
    Q_INVOKABLE bool hasExportedPrep(const QString& id) const;
    // the campaign's DM device (decision 2): a campaign made here starts with this device; the room page writes the one the host seats as DM
    Q_INVOKABLE QString dmDeviceOf(const QString& id) const;
    Q_INVOKABLE QString dmDeviceKeyOf(const QString& id) const;
    // the device the host seated as DM, and its key (empty: it gave none), kept with the campaign for the proof next time
    Q_INVOKABLE void setDmDevice(const QString& id, const QString& deviceId, const QString& deviceKey = QString());
    // the room-link policy blob (G23), written through from either CampaignsPage.qml or RoomTools.qml
    Q_INVOKABLE void setRules(const QString& id, const QVariantMap& rules);

    // quests (G23)
    Q_INVOKABLE void addQuest(const QString& id, const QString& title);
    Q_INVOKABLE void updateQuest(const QString& id, const QString& questId, const QString& title, const QString& status, const QString& notes);
    Q_INVOKABLE void removeQuest(const QString& id, const QString& questId);

    // session log (G23); distinct from the free-text notes above -- one discrete, timestamped entry at a time
    Q_INVOKABLE void addSessionLogEntry(const QString& id, const QString& kind, const QString& text);
    Q_INVOKABLE void removeSessionLogEntry(const QString& id, const QString& entryId);

    // the party: kept characters not yet in it, to add
    Q_INVOKABLE QVariantList availableCharacters(const QString& id) const;
    Q_INVOKABLE void addMember(const QString& id, const QString& characterId);
    Q_INVOKABLE void removeMember(const QString& id, const QString& characterId);

    // the character's side of the same party list (the character page): every campaign, and whether the character is in its party
    // [{id, name, member}]; nothing for a missing character id
    Q_INVOKABLE QVariantList membership(const QString& characterId) const;
    Q_INVOKABLE void setMembership(const QString& characterId, const QString& campaignId, bool member);

    // a character made for a campaign (the Builder's first step): joins the existing campaign named by `campaignId`, or else the one called `newName`
    // (made when there is none of that name, in any case; the name is trimmed). Returns the campaign the character is in, or "" when nothing was asked or
    // it could not be done (no character, an unknown campaign, a blank name).
    Q_INVOKABLE QString joinOrCreate(const QString& characterId, const QString& campaignId, const QString& newName);

    // what taking a kept character away touches: {parties: [campaign names], savedFights: n}
    Q_INVOKABLE QVariantMap impactOfRemoving(const QString& characterId) const;
    // takes the character out of every party; returns the campaign ids it was in, so a deletion can be undone
    Q_INVOKABLE QStringList forgetCharacter(const QString& characterId);
    Q_INVOKABLE void restoreMembership(const QString& characterId, const QStringList& campaignIds);

    // puts the fight in progress aside in the campaign
    Q_INVOKABLE void saveCurrentEncounter(const QString& id, const QString& name);
    // the Live play page has a fight with someone in it (running another replaces it: the page asks first)
    Q_INVOKABLE bool fightInProgress() const;
    Q_INVOKABLE void deleteEncounter(const QString& id, const QString& encounterId);
    // makes a fight the one in progress, with the party in it (a new fight when `encounterId` is empty); the live play page reads it
    Q_INVOKABLE void runEncounter(const QString& id, const QString& encounterId);

signals:
    void changed();
    void textsChanged();   // after `changed` too
    void encounterStarted();   // the window should show live play

private:
    friend class CampaignPagesModel;   // a part of this one: the same book, the same file
    // why a kept character may not join the campaign's party (the campaign's ruleset lock); empty when it may, or when the character cannot be read
    // what the party and the lists say of a character on another rules version than the campaign; empty when there is nothing to say
    QString rulesetNoticeFor(const std::string& campaignId, const std::string& characterId) const;
    void rebuild();
    void save();
    void load();
    int64_t now() const;

    grimoire::CampaignBook book_;
    CampaignPagesModel* pages_;
    std::unique_ptr<grimoire::CharacterStore> characters_;
    QVariantList campaigns_;
    QVariantMap selected_;
    QString selectedId_;
    QString message_;
};
