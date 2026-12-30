#pragma once

#include "core/io/JsonMembers.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class CharacterViewModel;
namespace grimoire {
struct EffectiveRules;
}

// What happens to the open character at the table: damage and healing, rests and hit dice, the cards it uses, concentration, conditions and death saves,
// Wild Shape, a companion, summons and forms, marks, gifts between characters, Heroic Inspiration, Weapon Mastery, resources, feature modes, a skill
// roll, and a change a DM approved. QML reaches it as character.play.
class CharacterPlay : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantList actionCards READ actionCards NOTIFY changed)
    Q_PROPERTY(QVariantList spellCards READ spellCards NOTIFY changed)
    // the cards the person starred, by kind, for the middle column: [{group: "spells"|"attacks"|"weapons"|"abilities", title, cards: [card rows]}],
    // only the groups that have a card
    Q_PROPERTY(QVariantList favoriteGroups READ favoriteGroups NOTIFY changed)
    Q_PROPERTY(QString concentrating READ concentrating NOTIFY changed)
    Q_PROPERTY(QVariantList hitDicePools READ hitDicePools NOTIFY changed)
    Q_PROPERTY(int hitDiceBudget READ hitDiceBudget NOTIFY changed)
    Q_PROPERTY(bool needsHitDiceChoice READ needsHitDiceChoice NOTIFY changed)
    Q_PROPERTY(QVariantList resourcePools READ resourcePools NOTIFY changed)
    // conditions on the character: {id, name, rounds (0 = until removed), suppressed}; and the level of exhaustion
    Q_PROPERTY(QVariantList conditions READ conditions NOTIFY changed)
    Q_PROPERTY(int exhaustion READ exhaustion NOTIFY changed)
    // what can be put on: [{id, name}]
    Q_PROPERTY(QVariantList conditionChoices READ conditionChoices NOTIFY changed)
    // {atZero, successes, failures, stable, dead}
    Q_PROPERTY(QVariantMap deathSaves READ deathSaves NOTIFY changed)
    // Wild Shape: {active, formName, beastHp, beastHpMax, hours, nonmagicalResistance}
    Q_PROPERTY(QVariantMap wildShape READ wildShape NOTIFY changed)
    // a companion (G08): {available, active, name, ac, hp, hpMax, attacks: [{name, damageDice, damageType}]}
    Q_PROPERTY(QVariantMap companion READ companion NOTIFY changed)
    // the lasting marks this character has put on targets (core/ruleset/dnd5e/rules/Marks): [{id, name, targetName, status, endsText, recording, recordedDamage}]
    Q_PROPERTY(QVariantList marks READ marks NOTIFY changed)
    // uses other characters gave this one (core/ruleset/dnd5e/rules/ResourceGift): [{id, label, fromId, fromName, uses, endsText}]
    Q_PROPERTY(QVariantList receivedGifts READ receivedGifts NOTIFY changed)
    // Heroic Inspiration (core/ruleset/dnd5e/rules/HeroicInspiration): {shown, has, resourceful}
    Q_PROPERTY(QVariantMap heroicInspiration READ heroicInspiration NOTIFY changed)
    // homebrew summons (core/ruleset/dnd5e/rules/Summons): what can be summoned [{featureId, name, ac, hpMax, capacity: {name, used, max}, canSummon, reason}],
    // and the active ones [{id, name, ac, hp, hpMax, attacks}]
    Q_PROPERTY(QVariantList summonables READ summonables NOTIFY changed)
    Q_PROPERTY(QVariantList summons READ summons NOTIFY changed)
    // homebrew transformations (core/ruleset/dnd5e/rules/Transformation): [{featureId, name, forms: [{id, name, cr, ac, hp}]}]
    Q_PROPERTY(QVariantList transformations READ transformations NOTIFY changed)
    // 2024 Weapon Mastery (C27): {capacity, mastered: [{id, name, mastery, masteryText}], eligible: [{id, name, mastery}]}.
    // capacity is 0 for a character with no Weapon Mastery feature at all.
    Q_PROPERTY(QVariantMap weaponMastery READ weaponMastery NOTIFY changed)

public:
    explicit CharacterPlay(CharacterViewModel& vm);

    QVariantList actionCards() const { return actionCards_; }
    QVariantList spellCards() const { return spellCards_; }
    QVariantList favoriteGroups() const { return favoriteGroups_; }
    QString concentrating() const { return concentrating_; }
    QVariantList hitDicePools() const { return hitDicePools_; }
    int hitDiceBudget() const { return hitDiceBudget_; }
    bool needsHitDiceChoice() const { return needsHitDiceChoice_; }
    QVariantList resourcePools() const { return resourcePools_; }
    QVariantList conditions() const { return conditions_; }
    int exhaustion() const { return exhaustion_; }
    QVariantList conditionChoices() const { return conditionChoices_; }
    QVariantMap deathSaves() const { return deathSaves_; }
    QVariantMap wildShape() const { return wildShape_; }
    QVariantMap companion() const { return companion_; }
    QVariantList marks() const { return marks_; }
    QVariantList receivedGifts() const { return receivedGifts_; }
    QVariantMap heroicInspiration() const { return heroicInspiration_; }
    QVariantList summonables() const { return summonables_; }
    QVariantList summons() const { return summons_; }
    QVariantList transformations() const { return transformations_; }
    QVariantMap weaponMastery() const { return weaponMastery_; }
    // works the properties out again for the open character `entity` (the view model's refresh()); gives the notes its cards carry, for the caveats
    QStringList refresh(const grimoire::OrderedJson& entity, const grimoire::EffectiveRules& tableRules);

    Q_INVOKABLE void damage(int amount, const QString& damageType);
    // damage while in a beast form that resists nonmagical weapons: say whether the hit was nonmagical
    Q_INVOKABLE void damageForm(int amount, const QString& damageType, bool nonmagical);
    Q_INVOKABLE void heal(int amount);
    Q_INVOKABLE void addTempHp(int amount);
    // leaves the beast form (the character's own hit points are as they were)
    Q_INVOKABLE void endWildShape();
    // manually sets a custom resource (resourcePools' `id`) to a value clamped to [0, maximum] — the general correction
    // control the sheet has for HP/hit dice but not, until now, custom resources.
    Q_INVOKABLE void setCustomResource(const QString& resourceId, int value);

    Q_INVOKABLE void shortRest();
    // allocation: [{dieSize, recover}], required only when needsHitDiceChoice is true
    Q_INVOKABLE void longRest(const QVariantList& allocation);
    // what a rest would do, without touching the live character (G04); confirming calls the rest itself
    Q_INVOKABLE QVariantList previewShortRest() const;
    Q_INVOKABLE QVariantList previewLongRest(const QVariantList& allocation) const;
    // rolls the die in the app (dieSize 0 = the only pool), or spends it with the number rolled at the table (roll > 0). With none of the die left it is
    // refused and offered to overrule (overrulable / overruleLast): spent anyway it heals and the count stays at none.
    Q_INVOKABLE void spendHitDie(int dieSize, int roll);
    Q_INVOKABLE void newDay();

    // Uses an ability or casts a spell. optionId/payKind/payTier/contextKey may be empty; the flags are the "anyway" overrides.
    // `overruled`: the ids of the restrictions the person chose to go ahead past (core/mechanics/Overrule.h); a card says what stands in `blocks`
    Q_INVOKABLE void useCard(const QString& featureId, const QString& sourceId, const QString& optionId, const QString& payKind, const QString& payTier,
                             const QString& contextKey, const QStringList& overruled, bool ritual);
    Q_INVOKABLE void stopConcentrating();
    // stars a card, or takes its star away (core/ruleset/dnd5e/rules/Favorites), as one step Undo takes back
    Q_INVOKABLE void toggleFavorite(const QString& featureId, const QString& sourceId);
    // switches a feature's mode (core FeatureModes): `key` as each `modes` row of the bag and the added features gives it; one undo-able step
    Q_INVOKABLE QString setMode(const QString& key, const QString& modeId);
    // rolls a check of the skill in the app and says the result
    Q_INVOKABLE void rollSkill(const QString& skillId);
    // applies a DM-approved live-session change request to this OPEN character (G21 part 2a); changes is the
    // wire's CharacterChange[] (already validated host-side); {ok, error}
    Q_INVOKABLE QVariantMap applyRequestedChanges(const QVariantList& changes);
    // what the room is told of this character: its name, the hit points a hit reaches (a beast form's own while in one), AC, rules version and `vitals`
    // (core CharacterVitals); SessionClientService::reportCharacter sends it
    Q_INVOKABLE QVariantMap roomReport() const;

    // ── conditions and death saves ──
    // rounds 0 = until it is removed
    Q_INVOKABLE void addCondition(const QString& conditionId, int rounds);
    Q_INVOKABLE void removeCondition(const QString& conditionId);
    Q_INVOKABLE void lowerExhaustion();
    // one round passes: timed conditions count down and the ones that run out come off
    Q_INVOKABLE void endTurn();
    Q_INVOKABLE void deathSave(bool success);
    Q_INVOKABLE void setDeathSaves(int successes, int failures);

    // ── a companion (G08): a summoned creature, an embedded overlay (no
    // to-hit/save-DC on its attacks -- mobile has none either, see core/ruleset/dnd5e/rules/Companion.h) ──
    Q_INVOKABLE void summonCompanion();
    Q_INVOKABLE void dismissCompanion();
    Q_INVOKABLE void damageCompanion(int amount, const QString& damageType);
    Q_INVOKABLE void healCompanion(int amount);
    // homebrew summons and forms
    Q_INVOKABLE void summon(const QString& featureId);
    Q_INVOKABLE void transform(const QString& featureId, const QString& formId);
    Q_INVOKABLE void dismissSummon(const QString& summonId);
    Q_INVOKABLE void damageSummon(const QString& summonId, int amount);
    Q_INVOKABLE void healSummon(const QString& summonId, int amount);

    // ── lasting marks on targets (core/ruleset/dnd5e/rules/Marks): ending one, naming its target, adding up the damage the target took ──
    Q_INVOKABLE void endMark(const QString& id);
    Q_INVOKABLE void setMarkTarget(const QString& id, const QString& targetName);
    Q_INVOKABLE void addMarkDamage(const QString& id, int amount);

    // ── giving a resource to another kept character (core/ruleset/dnd5e/rules/ResourceGift). A gift changes two characters, so it is not undone with Undo:
    // the receiver gives it back instead. Each returns "" or why not. ──
    Q_INVOKABLE QVariantList giftReceivers() const;   // every other kept character: [{id, name}]
    Q_INVOKABLE QString giveResource(const QString& receiverId, const QString& resourceId, int amount);
    Q_INVOKABLE void useGift(const QString& giftId);
    Q_INVOKABLE QString returnGift(const QString& giftId);
    // Heroic Inspiration: gaining returns the note to show ("" when it was gained); `why` is "reroll" or "give"
    Q_INVOKABLE QString gainHeroicInspiration();
    Q_INVOKABLE QString spendHeroicInspiration(const QString& why);
    // 2024 Weapon Mastery (C27): stores the player's picks (dropped/cut to fit if ineligible or over capacity);
    // shared by the creation step and the sheet's own panel, same as mobile's one WeaponMasteryPanel component
    Q_INVOKABLE void setWeaponMasteryPicks(const QStringList& ids);

signals:
    void changed();   // whenever the view model's changes

private:
    void spendHitDieWith(int dieSize, int roll, bool overrule);
    // the parts of refresh()
    QStringList refreshCards(const grimoire::OrderedJson& entity, const grimoire::EffectiveRules& tableRules);
    void refreshFavoriteGroups();
    void refreshHitDice(const grimoire::OrderedJson& entity);
    void refreshWildShape(const grimoire::OrderedJson& entity);
    void refreshSummonsAndForms(const grimoire::OrderedJson& entity);
    void refreshCompanion(const grimoire::OrderedJson& entity);
    void refreshWeaponMastery();
    void refreshConditions(const grimoire::OrderedJson& entity);

    CharacterViewModel& vm_;   // the open character, its steps, store and refusals to overrule
    QVariantList actionCards_, spellCards_, favoriteGroups_, hitDicePools_, resourcePools_, conditions_, conditionChoices_, marks_, receivedGifts_,
        summonables_, summons_, transformations_;
    QVariantMap deathSaves_, wildShape_, companion_, weaponMastery_, heroicInspiration_;
    QString concentrating_;
    int hitDiceBudget_ = 0, exhaustion_ = 0;
    bool needsHitDiceChoice_ = false;
};
