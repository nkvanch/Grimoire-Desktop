#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class CharacterViewModel;

// Making a character: what the Builder offers and the rules it works by before the character exists (the rule sets, species, classes and backgrounds,
// the table's point buy and hit points, the rolls, what each option is), a new or sample character, and the draft the Builder works on, held as the
// view model's open character until it is kept or discarded. QML reaches it as character.creation.
class CharacterCreation : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

public:
    explicit CharacterCreation(CharacterViewModel& vm);

    // the rule sets the installed content can make characters for: [{id, label}]
    Q_INVOKABLE QVariantList creationRulesets() const;
    // the rule profiles a character built under `rulesetId` may choose: [{id, name, preset}]
    Q_INVOKABLE QVariantList creationProfiles(const QString& rulesetId) const;
    // the point buy a character of `rulesetId` under `profileId` (empty: none) is held to: {budget, minimum, maximum, costs: {"8": 0, ...}}
    Q_INVOKABLE QVariantMap pointBuyFor(const QString& profileId, const QString& rulesetId) const;
    // Two rules the Builder shows but does not work out: the modifier of an ability score, and the hit points of a new character of this level
    // (the level-up rule, under the table's hit point mode).
    Q_INVOKABLE int abilityModifierOf(int score) const;
    // how many ability score improvement or feat decisions a character of this class and level will have waiting under that table's rules
    // (core/ruleset/dnd5e/rules/Leveling), so the Builder can say whether to offer the feats step before the character exists
    Q_INVOKABLE int improvementsAhead(const QString& classId, int level, const QString& profileId, const QString& rulesetId) const;
    Q_INVOKABLE int hitPointEstimate(int hitDie, int level, int abilityScore, const QString& profileId, const QString& rulesetId) const;
    // The point buy rules, asked of core (core/ruleset/dnd5e/rules/PointBuy) so that the Builder works out nothing itself: where a buy starts, what a spread
    // costs and whether the table allows it ({spent, remaining, valid, reason}), and one step on one score (unchanged if the table refuses it).
    Q_INVOKABLE QVariantMap pointBuyStart(const QString& profileId, const QString& rulesetId) const;
    Q_INVOKABLE QVariantMap pointBuyStatus(const QVariantMap& scores, const QString& profileId, const QString& rulesetId) const;
    Q_INVOKABLE QVariantMap pointBuyStep(const QVariantMap& scores, const QString& ability, int delta, const QString& profileId,
                                         const QString& rulesetId) const;
    // what a table's rules say about the feat a character may take while it is made: {featAtCreation, featsEnabled, freeFeat}, where
    // `freeFeat` is the two together (a table that gives a feat but uses none gives none)
    Q_INVOKABLE QVariantMap creationRules(const QString& profileId, const QString& rulesetId) const;
    // the Builder's rolled scores (CRE-09): six scores, each four dice with the lowest dropped, from the window's own generator; and whether the six
    // abilities' scores are exactly the rolled ones in some order
    Q_INVOKABLE QVariantList rollAbilityScores();
    Q_INVOKABLE bool rollSetValid(const QVariantMap& scores, const QVariantList& rolled) const;
    // what each level of a character made from `values` (the Builder's spec, with extraClasses and hpRolls) gave, in the order taken:
    // [{level, classId, classLevel, hitPoints, features, choices}]; empty when it cannot be made. And one roll of a hit die, 0 for no such die.
    Q_INVOKABLE QVariantList creationLevels(const QVariantMap& values) const;
    Q_INVOKABLE int rollHitDie(int die);
    // what the classes of a character made from `values` lack in abilities for each other (CRE-01): [{classId, text}]; empty while it cannot be made
    Q_INVOKABLE QVariantList multiclassLacksFor(const QVariantMap& values) const;
    // what a character of a rule set can be: {species: [{id, name}], classes: [{id, name, hitDie, subclassLevel}], backgrounds: [{id, name}]}
    Q_INVOKABLE QVariantMap creationOptions(const QString& rulesetId) const;
    // the subraces a species offers: [{id, name}]
    Q_INVOKABLE QVariantList subracesFor(const QString& raceId) const;
    // what a species (or the subrace in its place) and a background ask the player to pick while the character is made:
    // {ancestry: {prompt, options: [{id, name, text}]}, raises: {prompt, abilities: ["str"], ways: [[2, 1], [1, 1, 1]]}}, each only when it is asked
    Q_INVOKABLE QVariantMap speciesAsks(const QString& raceId, const QString& subraceId) const;
    Q_INVOKABLE QVariantMap backgroundAsks(const QString& backgroundId) const;
    // the ability scores of a character made from `values`, with what its species, background and feats raise: {str: 16}; empty when it cannot be made
    Q_INVOKABLE QVariantMap scoresWithOrigin(const QVariantMap& values) const;
    // the subclasses a class offers: [{id, name}]
    Q_INVOKABLE QVariantList subclassesFor(const QString& classId) const;
    // what a species ("race"), a class or a background is, for a page to read:
    // {title, subtitle, facts: [{label, value}], sections: [{title, text}]}
    Q_INVOKABLE QVariantMap creationDetail(const QString& kind, const QString& id) const;

    // makes the character and opens it; spec: {name, rulesetId, classId, raceId, backgroundId, level, subclassId, stats: {str..cha}}.
    // Returns why not, or "" when it was made.
    Q_INVOKABLE QString createNew(const QVariantMap& spec);
    // the welcome's sample character (D5), built by the engine, kept and opened; "" or why not
    Q_INVOKABLE QString createSampleCharacter();
    // The Builder makes the character first and keeps nothing: the same spec as createNew, held as the open character so every choice
    // on the sheet works on it, until commitDraft keeps it or discardDraft gives the previous character back.
    // Returns why not, or "" when the draft is there.
    Q_INVOKABLE QString beginDraft(const QVariantMap& spec);
    Q_INVOKABLE QString commitDraft();
    Q_INVOKABLE void discardDraft();
    Q_INVOKABLE void setDraftName(const QString& name);
    // the character being built takes new scores and keeps what was chosen for it (core setDraftScoresUnderProfile); `values` is the Builder's
    // spec, `previous` the scores the draft has now. "" when it took them, otherwise why not (the draft is then as it was)
    Q_INVOKABLE QString setDraftScores(const QVariantMap& values, const QVariantMap& previous);
    // the campaign a Builder draft is being made for, so its choices keep to that campaign's package rules ("" for none)
    Q_INVOKABLE void setCreationCampaign(const QString& campaignId);
    // The unfinished character is kept in a file so leaving the Builder (or closing the app) does not lose it. The page hands over its own
    // state as JSON; the draft document, with the choices taken on it, is written beside it.
    Q_INVOKABLE void saveBuilderDraft(const QString& stateJson);
    // {exists, name, state, hasDocument}
    Q_INVOKABLE QVariantMap savedBuilderDraft() const;
    // puts the saved draft document back as the draft; false when there is none
    Q_INVOKABLE bool restoreSavedDraftDocument();
    Q_INVOKABLE void clearSavedBuilderDraft();

private:
    // the two stages of creationDetail(): the summary (false when there is no such record) and the layers below it
    bool creationSummary(const QString& kind, const QString& id, QVariantMap& out) const;
    void creationLayers(const QString& kind, const QString& id, QVariantMap& out) const;
    QString makeFrom(const QVariantMap& values, bool asDraft);
    QString builderDraftPath() const;

    CharacterViewModel& vm_;   // its content, rule profiles, hit point mode and generator, and the open character the draft takes the place of
};
