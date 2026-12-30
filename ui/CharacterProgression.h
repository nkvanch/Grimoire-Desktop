#pragma once

#include "core/io/JsonMembers.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <optional>

class CharacterViewModel;
namespace grimoire {
struct EffectiveRules;
}

// How the open character grows and what it has decided: levelling up (and its preview and the planner), the choices waiting and taking them, ability
// score improvements and feats, swapping a pool option or the background, and the choices by group as the Builder shows them. QML reaches it as
// character.progression.
class CharacterProgression : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantList levelTargets READ levelTargets NOTIFY changed)
    Q_PROPERTY(QVariantList addableClasses READ addableClasses NOTIFY changed)
    Q_PROPERTY(QVariantList pendingChoices READ pendingChoices NOTIFY changed)
    // what the character's background gives now and did not when they were made, one line each (core/ruleset/dnd5e/rules/Background.h)
    Q_PROPERTY(QStringList backgroundMisses READ backgroundMisses NOTIFY changed)
    // what the character's species lets them choose and never asked (SpeciesPicks.h), as CharacterCreation::speciesAsks gives it; empty when nothing
    Q_PROPERTY(QVariantMap speciesMisses READ speciesMisses NOTIFY changed)

public:
    explicit CharacterProgression(CharacterViewModel& vm);

    QVariantList levelTargets() const { return levelTargets_; }
    QVariantList addableClasses() const;   // worked out when asked for: a library can hold thousands of classes
    QVariantList pendingChoices() const { return pendingChoices_; }
    QStringList backgroundMisses() const { return backgroundMisses_; }
    QVariantMap speciesMisses() const { return speciesMisses_; }
    // works the properties out again for the open character `entity` under `tableRules` (the view model's refresh())
    void refresh(const grimoire::OrderedJson& entity, const grimoire::EffectiveRules& tableRules);

    // Raises a class by one level (taking it when the character does not have it). roll is the die result when hit points are rolled.
    Q_INVOKABLE void levelUp(const QString& classId, int roll);
    // the same, with the abilities a new class asks for set aside because the person chose to overrule them (CRE-01): one step, labelled as such
    Q_INVOKABLE void levelUpOverruling(const QString& classId, int roll);
    // what taking one level of `classId` would give, changing nothing: {ok, note, rows[{label, before, after}]}. A rolled table with no roll
    // yet previews the average (the note says so); a refused level is {ok:false, note}
    Q_INVOKABLE QVariantMap previewLevelUp(const QString& classId, int roll, bool overrule) const;
    // the planner: one level per entry of classIds, in order, on a copy. {ok, note, steps[{characterLevel, classId, className, classLevel,
    // newFeatures (names), newChoices}], rows[{label, before, after}]}; stops at the first level that cannot be taken
    Q_INVOKABLE QVariantMap projectLevels(const QStringList& classIds) const;
    // what the classes the character holds lack in abilities for each other (CRE-01): [{classId, text}]; the Builder shows it, and the table decides whether it is enforced later
    Q_INVOKABLE QVariantList multiclassLacks() const;

    // Takes a pending choice: mode is the one the choice was described with (pick, pool, subclass, spell, expertise, tool, language).
    // `overruled` names the restrictions the person went ahead past (an option's prerequisites: its row's blockedBy ids).
    Q_INVOKABLE void resolvePending(const QString& choiceId, const QString& mode, const QStringList& selections, const QStringList& overruled = QStringList());
    // abilities: one entry per point-pair, e.g. ["str","str"] for +2 Strength or ["dex","wis"] for +1 and +1
    Q_INVOKABLE void takeAsi(const QString& choiceId, const QStringList& abilities);
    // the improvement just refused at the cap, taken under rules with the cap it needs (decision 1, widened): the character's own profile raised,
    // or a new one it moves to (overrulable().raiseCap says which, and its warning); the profile is kept first, then the improvement is taken
    Q_INVOKABLE void raiseCapAndRetry();
    Q_INVOKABLE void takeFeat(const QString& choiceId, const QString& featId, const QString& ability, const QVariantMap& skills);
    Q_INVOKABLE QVariantList featList() const;
    // grants a feat outright (C24: "take an extra feat," the table's own allowance), with no pending ASI/feat
    // choice behind it. Error string, or "" on success
    Q_INVOKABLE QString addFeat(const QString& featId, const QString& ability, const QVariantMap& skills);
    // undoes exactly one addFeat()'s own grant; refuses any id not of addFeat's own "extra_feat_" form
    Q_INVOKABLE QString removeFeat(const QString& choiceId);
    // how far the choices of the open character are, by group (skills, equipment, spells, features, feats): {group: {total, done}}
    Q_INVOKABLE QVariantMap choiceProgress() const;
    // the choices of one group in order, taken or not: [{id, prompt, kind, resolved, picked}]
    Q_INVOKABLE QVariantList choicesOf(const QString& group) const;

    // swaps a resolved feature_pool choice's option for another from its own pool (G06) -- Fighting Style, Metamagic,
    // Eldritch Invocations and similar; returns why not, or "" when swapped
    Q_INVOKABLE QString replacePoolOption(const QString& choiceId, const QString& oldOptionId, const QString& newOptionId,
                                          const QStringList& overruled = QStringList());
    // every resolved, swappable pool option: [{choiceId, optionId, label, rule, blockedBy}] -- blockedBy is the
    // label of whatever still depends on it, or "" when it can be freely swapped
    Q_INVOKABLE QVariantList replaceablePoolOptions() const;
    // the swap candidates for one such option: [{id, label, unmet: [...]}] -- unmet is empty when the candidate is pickable now
    Q_INVOKABLE QVariantList poolOptionCandidates(const QString& choiceId, const QString& oldOptionId) const;

    // ── background swap (G06) ──
    // backgrounds the character's ruleset offers: [{id, name}]
    Q_INVOKABLE QVariantList changeableBackgrounds() const;
    // the untrain checklist to show, defaulted: [{skill, label, suggested}]
    Q_INVOKABLE QVariantList backgroundSkillRetrainChecklist() const;
    // the diff preview rows for a prospective swap, without touching the live character: [{label, before, after}]
    Q_INVOKABLE QVariantList previewBackgroundSwap(const QString& newBackgroundId, const QStringList& flexAsiPicks,
                                                   const QVariantMap& skillRetrainOverrides) const;
    // commits it; returns why not, or "" when done
    Q_INVOKABLE QString changeBackground(const QString& newBackgroundId, const QStringList& flexAsiPicks, const QVariantMap& skillRetrainOverrides);
    // takes what backgroundMisses lists, or says no to it for good
    Q_INVOKABLE void answerBackgroundMisses(bool take);
    // answers all of speciesMisses, or says no to it for good
    Q_INVOKABLE void takeSpeciesMisses(const QString& ancestryId, const QStringList& abilities);
    Q_INVOKABLE void declineSpeciesMisses();

signals:
    void changed();   // whenever the view model's changes

private:
    void levelUpWith(const QString& classId, int roll, bool overrule);
    void takeAsiWith(const QString& choiceId, const QStringList& abilities, bool overruleCap);

    CharacterViewModel& vm_;   // the open character, its steps, rules and refusals to overrule
    QVariantList levelTargets_, pendingChoices_;
    QStringList backgroundMisses_;
    QVariantMap speciesMisses_;
    mutable std::optional<QVariantList> addableClasses_;   // empty until asked for, and again after every refresh()
};
