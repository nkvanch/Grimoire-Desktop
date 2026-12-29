#pragma once

#include "core/ruleset/dnd5e/live/Encounter.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

// The live play page for the DM: the fight being run, as the window shows it, and what the DM does to it. The rules of it are
// core/ruleset/dnd5e/live/Encounter; this adds the lists the window needs, the library and the kept characters to draw combatants from, dice, and
// keeping the session between runs.
class EncounterViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY changed)
    Q_PROPERTY(int round READ round NOTIFY changed)
    Q_PROPERTY(QString activeId READ activeId NOTIFY changed)
    Q_PROPERTY(QString activeName READ activeName NOTIFY changed)
    // reinforcement waves still waiting (phone features, Task 5): [{id, name, trigger, when, monsters, count}]
    Q_PROPERTY(QVariantList waves READ waves NOTIFY changed)
    Q_PROPERTY(int rulingTargetCount READ rulingTargetCount NOTIFY changed)
    Q_PROPERTY(QString rulesetId READ rulingRuleset NOTIFY changed)   // what the ruling dialog searches its spells by: the first player in the fight
    Q_PROPERTY(QVariantList combatants READ combatants NOTIFY changed)
    Q_PROPERTY(QVariantList log READ log NOTIFY changed)            // newest first: [{round, text, hidden}]
    Q_PROPERTY(QVariantList party READ party NOTIFY changed)        // the players' passive scores: [{name, line}]
    Q_PROPERTY(QString message READ message NOTIFY changed)

public:
    explicit EncounterViewModel(QObject* parent = nullptr);
    ~EncounterViewModel() override;

    QString name() const;
    void setName(const QString& name);
    int round() const;
    QString activeId() const;
    QString activeName() const;
    QVariantList combatants() const { return combatants_; }
    QVariantList log() const { return log_; }
    QVariantList party() const { return party_; }
    QVariantList waves() const { return waves_; }
    QString message() const { return message_; }

    // who can join: the monsters of a ruleset's library matching a search, and the characters kept on this computer
    Q_INVOKABLE QVariantList findMonsters(const QString& query, const QString& rulesetId) const;
    Q_INVOKABLE QVariantList keptCharacters() const;
    Q_INVOKABLE void addMonster(const QString& monsterId, int count);
    Q_INVOKABLE void addCharacter(const QString& characterId);
    Q_INVOKABLE void removeCombatant(const QString& id);
    Q_INVOKABLE void clearEncounter();

    Q_INVOKABLE void rollInitiative(bool onlyUnrolled);
    Q_INVOKABLE void setInitiative(const QString& id, int value);
    Q_INVOKABLE void nextTurn();

    Q_INVOKABLE void damage(const QString& id, int amount, const QString& damageType);
    Q_INVOKABLE void heal(const QString& id, int amount);
    Q_INVOKABLE void setHp(const QString& id, int hp);
    Q_INVOKABLE void toggleCondition(const QString& id, const QString& condition);
    Q_INVOKABLE void setHideHp(const QString& id, bool hide);
    // the DM shows the players this monster's armor class (what a campaign's "after a hit" waits for); it can be taken back
    Q_INVOKABLE void setAcRevealed(const QString& id, bool revealed);

    // a check the DM rolls without the players being told: d20 + modifier; returns {roll, total}
    Q_INVOKABLE QVariantMap hiddenCheck(const QString& what, int modifier);
    // the attacks of a monster in the fight: [{name, note, hit (+4 or ""), damage ("1d6+2" or "")}]
    Q_INVOKABLE QVariantList attacksOf(const QString& id) const;
    // rolls one of them: to hit and damage, written to the log; returns the line
    Q_INVOKABLE QString rollAttack(const QString& id, int index);
    // an effect over an area, over the chosen combatants: [{id, saved}]; returns [{id, name, takes, hpAfter, down}]
    Q_INVOKABLE QVariantList previewArea(int amount, bool halfOnSave, const QVariantList& targets) const;
    Q_INVOKABLE void applyArea(int amount, bool halfOnSave, const QVariantList& targets, const QString& damageType, const QString& what);

    static QStringList conditionNames();
    Q_INVOKABLE QStringList conditions() const { return conditionNames(); }

    // A DM's ruling (phone features, Task 4) given from the fight to the players in it whose characters are kept on this computer: the same dialog as a sheet's
    // (AddCustomFeatureDialog), one change on each character. A character open on its own sheet at the same time is not refreshed.
    // a wave comes into the fight: its monsters roll initiative and take their places. A rechargeable ability (a dragon's breath) is marked spent when it is used and
    // restored by "Recharged" (the table rolled it) or by "Roll d6" (the app rolls, and says what came up).
    Q_INVOKABLE void deployWave(const QString& waveId);
    Q_INVOKABLE void markSpent(const QString& combatantId, const QString& ability);
    Q_INVOKABLE void markRecharged(const QString& combatantId, const QString& ability);
    Q_INVOKABLE QString rollRecharge(const QString& combatantId, const QString& ability);

    QString rulingRuleset() const { return rulingRuleset_; }
    int rulingTargetCount() const { return rulingTargets_.size(); }
    Q_INVOKABLE QVariantList rulingTargets() const { return rulingTargets_; }   // [{id, name}]: the players in the fight that are kept here
    Q_INVOKABLE QStringList rulingFailedIds() const { return rulingFailed_; }   // who the last ruling did not reach, so a second try goes only to them
    Q_INVOKABLE QVariantMap newCustomTrait() const;
    Q_INVOKABLE QString addRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds);
    Q_INVOKABLE QVariantList previewRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds) const;

signals:
    void changed();

private:
    QVariantList waves_;
    QVariantList rulingTargets_;
    QString rulingRuleset_ = QStringLiteral("dnd5e-2014");
    QStringList rulingFailed_;
    void refreshRulingTargets();
    void refresh();
    void save();
    void load();
    QString storePath() const;

    class Impl;
    std::unique_ptr<Impl> impl_;
    QVariantList combatants_;
    QVariantList log_;
    QVariantList party_;
    QString message_;
};
