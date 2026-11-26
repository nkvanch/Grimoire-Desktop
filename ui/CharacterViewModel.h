#pragma once

#include "core/state/IdSource.h"
#include "ui/ContentService.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Companion.h"
#include "core/ruleset/dnd5e/rules/WeaponMastery.h"
#include "core/ruleset/dnd5e/rules/Background.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/HitPointPlaceholder.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/state/DependencyLock.h"
#include "core/state/RevisionStore.h"
#include "core/state/StateService.h"
#include "core/storage/CharacterStore.h"

#include <QObject>
#include <QPointer>
#include "core/app/CampaignContent.h"
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>
#include <string>
#include <vector>
#include <random>

// The window's view of one character. The character is a document (the exact file the phone app exports); everything shown is read
// from it through the native rules (recomputeDerived), and a change is made in the document and saved to the local database. The
// QML side only draws.
// whether a core function's result says it did what was asked (the structs name that differently)
inline bool vmdone(const grimoire::SheetResult& r) { return r.changed; }
inline bool vmdone(const grimoire::ChoiceResult& r) { return r.done; }
inline bool vmdone(const grimoire::BackgroundSwapResult& r) { return r.done; }
inline bool vmdone(const grimoire::LevelUpResult& r) { return r.done; }
inline bool vmdone(const grimoire::HitPointFix& r) { return r.done; }

class CampaignViewModel;

class CharacterViewModel : public QObject {
    Q_OBJECT
    // the window's campaign book: where content a campaign does not allow is told (its session log). Unset: the person is told, nobody else.
    Q_PROPERTY(QObject* campaigns READ campaigns WRITE setCampaigns NOTIFY changed)
    QML_ELEMENT
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString portraitUri READ portraitUri NOTIFY changed)   // the character's optional portrait (photos plan)
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY changed)
    Q_PROPERTY(int hp READ hp NOTIFY changed)
    Q_PROPERTY(int maxHp READ maxHp NOTIFY changed)
    Q_PROPERTY(int tempHp READ tempHp NOTIFY changed)
    Q_PROPERTY(QString dying READ dying NOTIFY changed)
    Q_PROPERTY(int armorClass READ armorClass NOTIFY changed)
    Q_PROPERTY(int proficiency READ proficiency NOTIFY changed)
    Q_PROPERTY(QString initiative READ initiative NOTIFY changed)
    Q_PROPERTY(int speed READ speed NOTIFY changed)
    Q_PROPERTY(QVariantList abilities READ abilities NOTIFY changed)
    Q_PROPERTY(QVariantList acBreakdown READ acBreakdown NOTIFY changed)
    // Passive Perception/Investigation/Insight — {perception, investigation, insight}.
    Q_PROPERTY(QVariantMap passives READ passives NOTIFY changed)
    // the Exploration view (D2): {speeds[{type, range}], senses[{type, range, note}], manualSenses, manualMovement, languages, tools,
    // features[{id, name, description, starred}], notes{scratch, objectives, npcs, clues, locations}}
    Q_PROPERTY(QVariantMap exploration READ exploration NOTIFY changed)
    // null when the character has no spellcasting (QML: a number, or undefined/null to hide the row).
    Q_PROPERTY(QVariant spellSaveDC READ spellSaveDC NOTIFY changed)
    Q_PROPERTY(QVariant spellAttackBonus READ spellAttackBonus NOTIFY changed)
    // null without the Martial Arts feature.
    Q_PROPERTY(QVariant kiSaveDC READ kiSaveDC NOTIFY changed)
    Q_PROPERTY(QVariantList spellSlots READ spellSlots NOTIFY changed)
    Q_PROPERTY(QVariantList attacks READ attacks NOTIFY changed)
    Q_PROPERTY(QVariantList loadouts READ loadouts NOTIFY
                   changed)   // the saved loadouts, so the bag's list follows saving and deleting (it was a method, which a list cannot bind to)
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
    Q_PROPERTY(QVariantList characterOverrides READ characterOverrides NOTIFY changed)
    Q_PROPERTY(QVariantList levelTargets READ levelTargets NOTIFY changed)
    Q_PROPERTY(QVariantList addableClasses READ addableClasses NOTIFY changed)
    Q_PROPERTY(QVariantList pendingChoices READ pendingChoices NOTIFY changed)
    Q_PROPERTY(QString hpMode READ hpMode NOTIFY changed)
    // custom rule profiles (G03): "" when no profile is selected (the device-wide hpMode default applies)
    Q_PROPERTY(QString activeRuleProfileName READ activeRuleProfileName NOTIFY changed)
    Q_PROPERTY(QStringList tableReminders READ tableReminders NOTIFY changed)   // the table notes the open character's rules have on (told, never enforced)
    // 10 when this character was made from the placeholder of ten hit points that new characters used to begin from, so that its maximum is ten too high
    // and the sheet offers to take them off (CRE-01); 0 otherwise
    Q_PROPERTY(int hitPointExcess READ hitPointExcess NOTIFY changed)
    Q_PROPERTY(
        QString versionNotice READ versionNotice NOTIFY changed)   // non-empty: what this character was resolved with differs from what is installed (ADR-005)
    Q_PROPERTY(bool versionsPinned READ versionsPinned NOTIFY changed)
    // content this character was pinned to that cannot be had exactly ({key, revision, reason, installedShown}): the automatic steps that read it are off
    // (MIG-018), and the installed version, where there is one, is shown for inspection only
    Q_PROPERTY(QVariantList unavailableContent READ unavailableContent NOTIFY changed)
    Q_PROPERTY(QString unavailableContentText READ unavailableContentText NOTIFY changed)
    Q_PROPERTY(QString ruleProfileWarning READ ruleProfileWarning NOTIFY changed)   // non-empty: the character's house rules are gone or for another game
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // the name of the character that was deleted last and can still be put back ("" when none)
    Q_PROPERTY(QString lastDeleted READ lastDeleted NOTIFY changed)
    // true while the open character is one being built in the Builder: nothing of it is kept until commitDraft
    Q_PROPERTY(bool drafting READ drafting NOTIFY changed)
    Q_PROPERTY(
        QString largeDiceNote READ largeDiceNote NOTIFY changed)   // says the weapon dice shown are doubled, when the table's rule applies to this character
    Q_PROPERTY(QString flankingNote READ flankingNote NOTIFY changed)   // the table's flanking rule, to put under the attacks; empty for the book's
    Q_PROPERTY(QString shortRestLength READ shortRestLength NOTIFY changed)   // how long this table's short rest takes in the fiction, as text
    Q_PROPERTY(QString longRestLength READ longRestLength NOTIFY changed)
    Q_PROPERTY(QVariantList customFeatures READ customFeatures NOTIFY changed)   // [{id, name, description, addedAt}]: the features added by hand
    Q_PROPERTY(bool freeEditLocked READ freeEditLocked NOTIFY changed)   // the table does not let players free-edit their sheets
    Q_PROPERTY(bool featsEnabled READ featsEnabled NOTIFY changed)   // false: the open character's table does not use feats
    // undo/redo (G01): an in-memory stack of document snapshots, capped at 50, cleared whenever a different document opens.
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    Q_PROPERTY(QString rulesetId READ rulesetId NOTIFY changed)
    Q_PROPERTY(bool canCast READ canCast NOTIFY changed)
    Q_PROPERTY(QStringList caveats READ caveats NOTIFY changed)
    // content the character refers to that is not installed: ["class \u201Cghost\u201D", ...]; the character keeps the references
    Q_PROPERTY(QStringList missingContent READ missingContent NOTIFY changed)
    // the bag: every owned copy, worn first. {instanceId, itemId, name, kind, quantity, worn, attuned, needsAttunement, stackable}
    Q_PROPERTY(QVariantList inventory READ inventory NOTIFY changed)
    Q_PROPERTY(QVariantMap coins READ coins NOTIFY changed)
    Q_PROPERTY(int attunedCount READ attunedCount NOTIFY changed)
    Q_PROPERTY(int attunementLimit READ attunementLimit NOTIFY changed)
    // conditions on the character: {id, name, rounds (0 = until removed), suppressed}; and the level of exhaustion
    Q_PROPERTY(QVariantList conditions READ conditions NOTIFY changed)
    Q_PROPERTY(int exhaustion READ exhaustion NOTIFY changed)
    // what can be put on: [{id, name}]
    Q_PROPERTY(QVariantList conditionChoices READ conditionChoices NOTIFY changed)
    // {atZero, successes, failures, stable, dead}
    Q_PROPERTY(QVariantMap deathSaves READ deathSaves NOTIFY changed)
    // every skill: {id, name, ability, bonus, trained, expertise, state ("straight"|"advantage"|"disadvantage")}
    Q_PROPERTY(QVariantList skills READ skills NOTIFY changed)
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
    // content packs the character needs that are not installed or too old (core/ruleset/dnd5e/rules/CharacterDiagnostics): [{id, text, problem}]
    Q_PROPERTY(QVariantList packShortfalls READ packShortfalls NOTIFY changed)
    // what is wrong with the character against the content installed now: [{severity, code, message, suggestedFix}]
    Q_PROPERTY(QVariantList issues READ issues NOTIFY changed)
    // homebrew summons (core/ruleset/dnd5e/rules/Summons): what can be summoned [{featureId, name, ac, hpMax, capacity: {name, used, max}, canSummon, reason}],
    // and the active ones [{id, name, ac, hp, hpMax, attacks}]
    Q_PROPERTY(QVariantList summonables READ summonables NOTIFY changed)
    Q_PROPERTY(QVariantList summons READ summons NOTIFY changed)
    // homebrew transformations (core/ruleset/dnd5e/rules/Transformation): [{featureId, name, forms: [{id, name, cr, ac, hp}]}]
    Q_PROPERTY(QVariantList transformations READ transformations NOTIFY changed)
    // 2024 Weapon Mastery (C27): {capacity, mastered: [{id, name, mastery, masteryText}], eligible: [{id, name, mastery}]}.
    // capacity is 0 for a character with no Weapon Mastery feature at all.
    Q_PROPERTY(QVariantMap weaponMastery READ weaponMastery NOTIFY changed)
    // {backstory, sessionNotes, personalNotes}
    Q_PROPERTY(QVariantMap notes READ notes NOTIFY changed)

public:
    explicit CharacterViewModel(QObject* parent = nullptr);
    ~CharacterViewModel() override;

    QObject* campaigns() const;
    void setCampaigns(QObject* campaigns);
    bool loaded() const { return document_.has_value(); }
    QString name() const { return name_; }
    QString subtitle() const { return subtitle_; }
    int hp() const { return hp_; }
    int maxHp() const { return maxHp_; }
    int tempHp() const { return tempHp_; }
    QString dying() const { return dying_; }
    int armorClass() const { return armorClass_; }
    int proficiency() const { return proficiency_; }
    QString initiative() const { return initiative_; }
    int speed() const { return speed_; }
    QVariantList abilities() const { return abilities_; }
    QVariantList acBreakdown() const { return acBreakdown_; }
    QVariantMap passives() const { return passives_; }
    QVariantMap exploration() const { return exploration_; }
    Q_INVOKABLE void setManualSenses(const QVariantList& senses);   // [{type, range, note}]; undoable
    Q_INVOKABLE void setManualMovement(const QVariantList& moves);   // [{type, range}]; undoable
    Q_INVOKABLE void toggleExplorationStar(const QString& featureId);   // undoable
    Q_INVOKABLE void setPortrait(const QString& uri);   // undoable; empty removes it
    Q_INVOKABLE QString setPortraitFrom(const QUrl& file);   // a picked file as the portrait; the reason when it cannot be
    QString portraitUri() const { return portraitUri_; }   // read once per refresh: it can be hundreds of kilobytes, and the sheet reads it on every change
    Q_INVOKABLE void setExplorationNotes(const QVariantMap& notes);   // {scratch, objectives, npcs, clues, locations}; not a history step, as notes
    QVariant spellSaveDC() const { return spellSaveDC_; }
    QVariant spellAttackBonus() const { return spellAttackBonus_; }
    QVariant kiSaveDC() const { return kiSaveDC_; }
    QVariantList spellSlots() const { return slots_; }
    QVariantList attacks() const { return attacks_; }
    QVariantList actionCards() const { return actionCards_; }
    QVariantList spellCards() const { return spellCards_; }
    QVariantList favoriteGroups() const { return favoriteGroups_; }
    QVariantMap overrulable() const { return overrulable_; }
    QString concentrating() const { return concentrating_; }
    QVariantList hitDicePools() const { return hitDicePools_; }
    int hitDiceBudget() const { return hitDiceBudget_; }
    bool needsHitDiceChoice() const { return needsHitDiceChoice_; }
    QVariantList resourcePools() const { return resourcePools_; }
    QVariantList levelTargets() const { return levelTargets_; }
    QVariantList addableClasses() const { return addableClasses_; }
    QVariantList pendingChoices() const { return pendingChoices_; }
    QString hpMode() const { return hpMode_; }
    QString activeRuleProfileName() const { return activeRuleProfileName_; }
    QString ruleProfileWarning() const { return ruleProfileWarning_; }
    QString versionNotice() const { return versionNotice_; }
    int hitPointExcess() const { return hitPointExcess_; }
    bool versionsPinned() const { return versionsPinned_; }
    QVariantList unavailableContent() const { return unavailableContent_; }
    QString unavailableContentText() const { return unavailableContentText_; }
    QStringList tableReminders() const { return tableReminders_; }
    QString message() const { return message_; }
    QString lastDeleted() const { return lastDeletedName_; }
    bool drafting() const { return drafting_; }
    bool featsEnabled() const { return featsEnabled_; }
    bool freeEditLocked() const { return freeEditLocked_; }
    QString shortRestLength() const { return shortRestLength_; }
    QString flankingNote() const { return flankingNote_; }
    QString largeDiceNote() const { return largeDiceNote_; }
    QString longRestLength() const { return longRestLength_; }
    bool canUndo() const { return state_.canUndo(); }
    bool canRedo() const { return state_.canRedo(); }
    // undoes/redoes the single most recent edit (not inventory/spellbook/leveling changes yet — see the plan's scope note).
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    // the mechanical history for the open character: [{label, category, timestamp}], newest first. Read-only — no restore
    // action, matching mobile's own deliberate choice (undo/redo is the correction tool; this is just a record).
    Q_INVOKABLE QVariantList timeline() const;
    // the id of the open character, or ""
    Q_INVOKABLE QString currentId() const { return document_ ? QString::fromStdString(document_->id()) : QString(); }
    QString rulesetId() const;
    bool canCast() const;
    QStringList caveats() const { return caveats_; }
    QStringList missingContent() const { return missingContent_; }
    QVariantList inventory() const { return inventory_; }
    QVariantMap coins() const { return coins_; }
    int attunedCount() const { return attunedCount_; }
    int attunementLimit() const { return attunementLimit_; }
    QVariantList conditions() const { return conditions_; }
    int exhaustion() const { return exhaustion_; }
    QVariantList conditionChoices() const { return conditionChoices_; }
    QVariantMap deathSaves() const { return deathSaves_; }
    QVariantList skills() const { return skills_; }
    QVariantMap wildShape() const { return wildShape_; }
    QVariantMap companion() const { return companion_; }
    QVariantList marks() const { return marks_; }
    QVariantList receivedGifts() const { return receivedGifts_; }
    QVariantMap heroicInspiration() const { return heroicInspiration_; }
    QVariantList packShortfalls() const { return packShortfalls_; }
    QVariantList issues() const { return issues_; }
    QVariantList summonables() const { return summonables_; }
    QVariantList summons() const { return summons_; }
    QVariantList transformations() const { return transformations_; }
    QVariantMap weaponMastery() const { return weaponMastery_; }
    QVariantMap notes() const { return notes_; }

    Q_INVOKABLE void openFile(const QUrl& file);
    Q_INVOKABLE void exportFile(const QUrl& file);
    // the character as a document to read or print (phone features, Task 3): format is "pdf", "markdown" or "text"; the PDF takes one of sheetThemes() and remembers it
    Q_INVOKABLE void exportAs(const QString& format, const QUrl& file, const QString& theme);
    Q_INVOKABLE QVariantList sheetThemes() const;
    Q_INVOKABLE QString sheetTheme() const;   // the look chosen last time
    Q_INVOKABLE void damage(int amount, const QString& damageType);
    // damage while in a beast form that resists nonmagical weapons: say whether the hit was nonmagical
    Q_INVOKABLE void damageForm(int amount, const QString& damageType, bool nonmagical);
    // leaves the beast form (the character's own hit points are as they were)
    Q_INVOKABLE void endWildShape();

    // ── a companion (G08): a summoned creature, an embedded overlay (no
    // to-hit/save-DC on its attacks -- mobile has none either, see core/ruleset/dnd5e/rules/Companion.h) ──
    Q_INVOKABLE void summonCompanion();
    Q_INVOKABLE void dismissCompanion();
    Q_INVOKABLE void damageCompanion(int amount, const QString& damageType);
    Q_INVOKABLE void healCompanion(int amount);

    // ── lasting marks on targets (core/ruleset/dnd5e/rules/Marks): ending one, naming its target, adding up the damage the target took ──
    Q_INVOKABLE void endMark(const QString& id);
    Q_INVOKABLE void setMarkTarget(const QString& id, const QString& targetName);
    Q_INVOKABLE void addMarkDamage(const QString& id, int amount);

    // ── giving a resource to another kept character (core/ruleset/dnd5e/rules/ResourceGift). A gift changes two characters, so it is not undone with Undo:
    // the receiver gives it back instead. Each returns "" or why not. ──
    Q_INVOKABLE QVariantList giftReceivers() const;   // every other kept character: [{id, name}]
    Q_INVOKABLE QString giveResource(const QString& receiverId, const QString& resourceId, int amount);
    Q_INVOKABLE void useGift(const QString& giftId);
    // Heroic Inspiration: gaining returns the note to show ("" when it was gained); `why` is "reroll" or "give"
    Q_INVOKABLE QString gainHeroicInspiration();
    Q_INVOKABLE QString spendHeroicInspiration(const QString& why);
    Q_INVOKABLE void summon(const QString& featureId);
    Q_INVOKABLE void transform(const QString& featureId, const QString& formId);
    Q_INVOKABLE void dismissSummon(const QString& summonId);
    Q_INVOKABLE void damageSummon(const QString& summonId, int amount);
    Q_INVOKABLE void healSummon(const QString& summonId, int amount);
    Q_INVOKABLE QString returnGift(const QString& giftId);

    // 2024 Weapon Mastery (C27): stores the player's picks (dropped/cut to fit if ineligible or over capacity);
    // shared by the creation step and the sheet's own panel, same as mobile's one WeaponMasteryPanel component
    Q_INVOKABLE void setWeaponMasteryPicks(const QStringList& ids);
    Q_INVOKABLE void heal(int amount);
    Q_INVOKABLE void addTempHp(int amount);
    // manually sets a custom resource (resourcePools' `id`) to a value clamped to [0, maximum] — the general correction
    // control the sheet has for HP/hit dice but not, until now, custom resources.
    Q_INVOKABLE void setCustomResource(const QString& resourceId, int value);

    // ── Free Edit (G02): a labeled, cancelable manual correction to one derived stat ──
    // which stats can be overridden: str/dex/con/int/wis/cha, "ac", "speed", "initiative", "passivePerception",
    // "savingThrows.str".."savingThrows.cha" — exactly what mobile's own FreeEditModal offers, no more.
    Q_INVOKABLE void applyCharacterOverride(const QString& stat, const QString& operation, double value, const QString& label);
    Q_INVOKABLE void cancelCharacterOverride(const QString& overrideId);
    // the currently-active overrides: [{id, stat, operation, value, label}], newest first — a real property (not just
    // Q_INVOKABLE) so a QML list bound to it refreshes automatically after apply/cancel, the same as `abilities`/`resourcePools`.
    QVariantList characterOverrides() const;
    Q_INVOKABLE void shortRest();
    // allocation: [{dieSize, recover}], required only when needsHitDiceChoice is true
    Q_INVOKABLE void longRest(const QVariantList& allocation);
    // rolls the die in the app (dieSize 0 = the only pool), or spends it with the number rolled at the table (roll > 0). With none of the die left it is
    // refused and offered to overrule (overrulable / overruleLast): spent anyway it heals and the count stays at none.
    Q_INVOKABLE void spendHitDie(int dieSize, int roll);
    Q_INVOKABLE void newDay();
    // Uses an ability or casts a spell. optionId/payKind/payTier/contextKey may be empty; the flags are the "anyway" overrides.
    // `overruled`: the ids of the restrictions the person chose to go ahead past (core/mechanics/Overrule.h); a card says what stands in `blocks`
    Q_INVOKABLE void useCard(const QString& featureId, const QString& sourceId, const QString& optionId, const QString& payKind, const QString& payTier,
                             const QString& contextKey, const QStringList& overruled, bool ritual);
    Q_INVOKABLE void stopConcentrating();
    // applies a DM-approved live-session change request to this OPEN character (G21 part 2a); changes is the
    // wire's CharacterChange[] (already validated host-side); {ok, error}
    Q_INVOKABLE QVariantMap applyRequestedChanges(const QVariantList& changes);
    // Raises a class by one level (taking it when the character does not have it). roll is the die result when hit points are rolled.
    Q_INVOKABLE void levelUp(const QString& classId, int roll);
    // the same, with the abilities a new class asks for set aside because the person chose to overrule them (CRE-01): one step, labelled as such
    Q_INVOKABLE void levelUpOverruling(const QString& classId, int roll);
    Q_INVOKABLE void setHpMode(const QString& mode);

    // ── custom rule profiles (G03): by-reference, resolved live — see core/ruleset/dnd5e/rules/RuleProfiles.h ──
    // the two built-in presets plus every saved profile: [{id, name, baseRulesetId, sourceKind, compatible, active, rules}]
    // (`rules` is the whole CampaignRules-shaped object, for the editor); `compatible`/`active` are relative to the open character.
    Q_INVOKABLE QVariantList ruleProfiles() const;
    // creates (blank id) or edits a saved profile; refuses editing a preset: {ok, id, error}
    Q_INVOKABLE QVariantMap saveRuleProfile(const QString& id, const QVariantMap& draft);
    // refuses a preset, or one the open character is currently using
    Q_INVOKABLE void deleteRuleProfile(const QString& id);
    // "" clears the open character's selection, falling back to the device-wide hpMode default
    Q_INVOKABLE void selectRuleProfile(const QString& id);
    // the full HOUSE_RULES catalog, for the editor's generic (not-yet-enforced) section:
    // [{key, label, section, kind, options: [{value, label}], default, reminderOnly}]
    Q_INVOKABLE QVariantList houseRuleCatalog() const;
    // Takes a pending choice: mode is the one the choice was described with (pick, pool, subclass, spell, expertise, tool, language).
    // `overruled` names the restrictions the person went ahead past (an option's prerequisites: its row's blockedBy ids).
    Q_INVOKABLE void resolvePending(const QString& choiceId, const QString& mode, const QStringList& selections, const QStringList& overruled = QStringList());
    // An equipment option that itself carries an itemFilter (e.g. "two martial weapons") is not taken through
    // resolvePending — it needs a second item-id selection the "pick" mode's contract doesn't carry. Mirrors mobile's own
    // separate resolveEquipmentChoice (src/engine/leveling.ts).
    Q_INVOKABLE void resolveEquipmentChoice(const QString& choiceId, const QString& optionId, const QStringList& itemSelections);
    // abilities: one entry per point-pair, e.g. ["str","str"] for +2 Strength or ["dex","wis"] for +1 and +1
    Q_INVOKABLE void takeAsi(const QString& choiceId, const QStringList& abilities);
    Q_INVOKABLE void takeFeat(const QString& choiceId, const QString& featId, const QString& ability, const QVariantMap& skills);
    Q_INVOKABLE QVariantList featList() const;
    // grants a feat outright (C24: "take an extra feat," the table's own allowance), with no pending ASI/feat
    // choice behind it. Error string, or "" on success
    Q_INVOKABLE QString addFeat(const QString& featId, const QString& ability, const QVariantMap& skills);
    // undoes exactly one addFeat()'s own grant; refuses any id not of addFeat's own "extra_feat_" form
    Q_INVOKABLE QString removeFeat(const QString& choiceId);
    // the spell lists the person made that this character's ruleset can use: [{id, label}]
    Q_INVOKABLE QVariantList spellListChoices() const;
    // the options of a pending spell choice with a spell list picked for it (empty id: the class's own)
    Q_INVOKABLE QVariantList spellOptions(const QString& choiceId, const QString& listId) const;
    // the spells a class that prepares may have prepared (CRE-05): {applies, prepared, limit, over, line}; "line" reads "Prepared 2 of 5". Not enforced: the
    // sheet says so when it is over, and the person decides
    Q_INVOKABLE QVariantMap preparedSummary() const;
    // what the classes the character holds lack in abilities for each other (CRE-01): [{classId, text}]; the Builder shows it, and the table decides whether it is enforced later
    Q_INVOKABLE QVariantList multiclassLacks() const;
    // the same for a character that has not been made yet, from what the Builder holds (empty while it cannot be made)
    Q_INVOKABLE QVariantList multiclassLacksFor(const QVariantMap& values) const;
    // browsing a spell list (CRE-05): a spell in full ({found, name, levelText, castingTime, range, components, duration, tags, description, upcast, classes}), what a list of
    // spells can be narrowed by ({levels: [{value, label}], schools: [...]}), and the narrowing (filter: {text, levels: [int], schools: [...], castingTimes: [...], classId, concentration, ritual}: 1 yes, 0 no)
    Q_INVOKABLE QVariantMap spellDetail(const QString& spellId) const;
    Q_INVOKABLE QVariantMap spellFacets(const QStringList& spellIds) const;
    Q_INVOKABLE QStringList filterSpells(const QStringList& spellIds, const QVariantMap& filter) const;
    // the classes the character prepares for: [{classId, label, policy, classLevel, limit, prepared, fromList}]
    Q_INVOKABLE QVariantList preparedClasses() const;
    // what a class may prepare, with what it has prepared marked: [{id, label, detail, chosen}]
    Q_INVOKABLE QVariantList preparableSpells(const QString& classId) const;
    // prepares exactly these spells from the class's list, one undoable step; returns why not, or "" when done
    Q_INVOKABLE QString prepareClassSpells(const QString& classId, const QStringList& spellIds, bool anyway = false);   // anyway: past the allowance too
    Q_INVOKABLE void spendSlot(const QString& tier);
    // adds a spell of the library to the character by hand (a cantrip, or a spell known and prepared); returns why not, or "" when added
    Q_INVOKABLE QString addSpell(const QString& spellId);
    // removes a spell from the character's own lists, its grants taken back (core forgetSpell), as one step Undo takes back; "" when done, else why not
    Q_INVOKABLE QString removeSpell(const QString& spellId);
    // switches a feature's mode (core FeatureModes): `key` as each `modes` row of the bag and the added features gives it; one undo-able step
    Q_INVOKABLE QString setMode(const QString& key, const QString& modeId);
    // swaps one spell an already-resolved spell choice granted for another (G06); returns why not, or "" when swapped
    Q_INVOKABLE QString replaceSpellChoice(const QString& choiceId, const QString& oldSpellId, const QString& newSpellId);
    // every spell a resolved spell choice granted, each individually replaceable: [{choiceId, spellId, label}]
    Q_INVOKABLE QVariantList replaceableSpellChoices() const;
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
    // {flexibleAsi: null | {prompt, count}} -- null when the background offers none (or an unrecognized mode)
    Q_INVOKABLE QVariantMap backgroundFlexAsiFor(const QString& backgroundId) const;
    // the untrain checklist to show, defaulted: [{skill, label, suggested}]
    Q_INVOKABLE QVariantList backgroundSkillRetrainChecklist() const;
    // the diff preview rows for a prospective swap, without touching the live character: [{label, before, after}]
    Q_INVOKABLE QVariantList previewBackgroundSwap(const QString& newBackgroundId, const QStringList& flexAsiPicks,
                                                   const QVariantMap& skillRetrainOverrides) const;
    // commits it; returns why not, or "" when done
    Q_INVOKABLE QString changeBackground(const QString& newBackgroundId, const QStringList& flexAsiPicks, const QVariantMap& skillRetrainOverrides);
    // spells of the library for the ruleset matching a search by name: [{id, name, level}], at most 60
    Q_INVOKABLE QVariantList findSpells(const QString& query) const;
    // the characters kept on this computer that match a search, by name or by a spell they know:
    // [{id, name, level, summary, note, current}]
    Q_INVOKABLE QVariantList findCharacters(const QString& query) const;

    // every kept character, most recently played first: [{id, name, subtitle, level, updatedAt, updatedText, current}]
    // [{id, name, level, updatedAt, current, subtitle, classId, className, speciesName, hp, maxHp, updatedText}]; a kept file that cannot be read is
    // listed by its stored name with the rest empty
    Q_INVOKABLE QVariantList storedCharacters() const;
    // Deletes a kept character. A copy of its file is written to deletedFolder() first; when that cannot be done nothing is deleted.
    // Returns why not, or "" when it is gone. undoDelete() puts the last one back from that copy.
    Q_INVOKABLE QString deleteStored(const QString& id);
    Q_INVOKABLE bool undoDelete();
    Q_INVOKABLE QString deletedFolder() const;
    // writes a kept character (not necessarily the open one) to a file the phone app can import; "" or why not
    Q_INVOKABLE QString exportStored(const QString& id, const QUrl& file);
    // makes a kept character the open one
    Q_INVOKABLE void openStored(const QString& id);
    Q_INVOKABLE void restoreSlot(const QString& tier);

    // ── the bag ──
    Q_INVOKABLE void equip(const QString& itemId, const QString& instanceId);
    Q_INVOKABLE void unequip(const QString& itemId, const QString& instanceId);
    Q_INVOKABLE void toggleAttunement(const QString& itemId, const QString& instanceId);
    // what the last refused action met that the person may go ahead past: {reasons: [...]}, empty when nothing; and going ahead with it (one step, said to be overruled)
    Q_PROPERTY(QVariantMap overrulable READ overrulable NOTIFY changed)
    Q_INVOKABLE void overruleLast();
    // the improvement just refused at the cap, taken under rules with the cap it needs (decision 1, widened): the character's own profile raised,
    // or a new one it moves to (overrulable().raiseCap says which, and its warning); the profile is kept first, then the improvement is taken
    Q_INVOKABLE void raiseCapAndRetry();
    Q_INVOKABLE void addItem(const QString& itemId);
    // the ten hit points too many (hitPointExcess): take them off, or keep them and be asked no more; each is a step that Undo takes back
    Q_INVOKABLE void removeHitPointExcess();
    Q_INVOKABLE void keepHitPoints();
    // asked for (CRE-01): what the levels give against the maximum: {known, fromLevels, current, difference, canRecalculate, text}; and setting the maximum to it, a step Undo takes back
    Q_INVOKABLE QVariantMap hitPointCheck() const;
    Q_INVOKABLE QString recalculateHitPoints();
    // the equipment step (CRE-10): give a choice up, take it back, give up every one still waiting; extra gear on top of what the class gives, listed as
    // [{instanceId, itemId, name}] and taken back by its copy; and a simple custom item, made once in the person's library (returns its id, "" for no name)
    Q_INVOKABLE void skipEquipment(const QString& choiceId);
    Q_INVOKABLE void reopenEquipment(const QString& choiceId);
    Q_INVOKABLE void skipRemainingEquipmentChoices();
    Q_INVOKABLE void addAdditionalEquipment(const QString& itemId);
    Q_INVOKABLE void removeAdditionalEquipment(const QString& instanceId);
    Q_INVOKABLE QVariantList additionalEquipment() const;
    Q_INVOKABLE QString createSimpleItem(const QString& name, const QString& properties, const QString& description);
    // an owned item made the person's own: what the pop-up starts with ({found, name, description, effects: [{key, label, operation, value}], usesMaximum, usesRecharge}),
    // and saving it: `values` holds {name, description, effects: {key: number}, usesMaximum, usesRecharge}. The item is copied into the person's library under a new
    // id and the copy takes the place of the one held (a step Undo takes back); returns why nothing was done, "" when it was. The item it was copied from is not changed.
    Q_INVOKABLE QVariantMap itemForCustomizing(const QString& itemId) const;
    Q_INVOKABLE QString customizeItem(const QString& instanceId, const QVariantMap& values);
    // What the rules of an item leave to its owner, on this copy: its base armor, its base weapon, its ammunition's kind, its +1/+2/+3 ({bases,
    // weapons, ammoKinds, bonuses: [{id, label}], and baseArmor, baseWeapon, ammoKind, magicBonus as picked}; empty lists when nothing is open). The
    // pick, a step of its own, takes all four ({baseArmor, baseWeapon, ammoKind, magicBonus}; empty or 0: none).
    Q_INVOKABLE QVariantMap itemChoiceOptions(const QString& instanceId) const;
    Q_INVOKABLE QString setItemChoices(const QString& instanceId, const QVariantMap& choices);
    // a new name for a kept character (a step Undo takes back); returns why nothing was done, "" when it was
    Q_INVOKABLE QString renameCharacter(const QString& name);
    Q_INVOKABLE void removeItem(const QString& itemId, const QString& instanceId);
    Q_INVOKABLE void changeQuantity(const QString& itemId, int delta, const QString& instanceId);
    // sets one kind of coin ("pp", "gp", "ep", "sp", "cp")
    Q_INVOKABLE void setCoin(const QString& kind, int amount);

    // ── loadouts (G07): a named snapshot of what's worn and prepared ──
    Q_INVOKABLE void saveLoadout(const QString& name);
    // [{id, name, itemCount, spellCount, createdAt}]
    QVariantList loadouts() const;
    Q_INVOKABLE void applyLoadout(const QString& loadoutId);
    Q_INVOKABLE void deleteLoadout(const QString& loadoutId);

    // ── previews (G04): "what would happen if" without touching the live character. Confirming just calls the real method. ──
    Q_INVOKABLE QVariantList previewShortRest() const;
    Q_INVOKABLE QVariantList previewLongRest(const QVariantList& allocation) const;
    Q_INVOKABLE QVariantList previewEquip(const QString& itemId, const QString& instanceId) const;
    // changing the character's ruleset (phone features, Task 6): the other rulesets of its own game [{id, label}], what switching to one would leave unresolved
    // (the preview), and the switch itself ("" or why not)
    Q_INVOKABLE QVariantList rulesetChoices() const;
    Q_INVOKABLE QVariantMap previewRulesetChange(const QString& targetRulesetId) const;
    Q_INVOKABLE QString changeRuleset(const QString& targetRulesetId);
    // what taking one level of `classId` would give, changing nothing: {ok, note, rows[{label, before, after}]}. A rolled table with no roll
    // yet previews the average (the note says so); a refused level is {ok:false, note}
    Q_INVOKABLE QVariantMap previewLevelUp(const QString& classId, int roll, bool overrule) const;
    // the planner: one level per entry of classIds, in order, on a copy. {ok, note, steps[{characterLevel, classId, className, classLevel,
    // newFeatures (names), newChoices}], rows[{label, before, after}]}; stops at the first level that cannot be taken
    Q_INVOKABLE QVariantMap projectLevels(const QStringList& classIds) const;
    // a feature added by hand (D9): authored with the trait editor, shown as added by hand, removable, undoable; each returns "" or why not, and
    // both are refused while the table locks free editing
    QVariantList customFeatures() const;
    Q_INVOKABLE QVariantMap newCustomTrait() const;
    Q_INVOKABLE QString addCustomFeature(const QVariantMap& draftTrait);
    // another language, added by hand like another skill or tool (core addExtraLanguage): what can be added, [{id, name}], and adding one ("" or why not)
    Q_INVOKABLE QVariantList languagesToAdd() const;
    Q_INVOKABLE QString addExtraLanguage(const QString& languageId);
    Q_INVOKABLE QString removeCustomFeature(const QString& id);
    // a DM's ruling on this character (phone features, Task 4): unit "permanent", "until_rest" or "rounds" (with `rounds`); not refused by a table's lock on free edits,
    // since it is the DM's. `targetIds` is for the dialog's other user (the encounter) and is not read here. Returns "" or what is wrong.
    Q_INVOKABLE QString addRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds = QStringList());
    // what the ruling would change, as the rest and equipment previews list it: [{label, before, after}]
    Q_INVOKABLE QVariantList previewRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds = QStringList()) const;
    Q_INVOKABLE QVariantList previewUnequip(const QString& itemId, const QString& instanceId) const;
    // items of the library for the ruleset that match a search by name: [{id, name, kind, cost}], at most 60
    Q_INVOKABLE QVariantList findItems(const QString& query) const;
    // why a derived number is what it is: [{label, value}], or empty for a stat this doesn't explain (yet) or that
    // doesn't apply to this character. `stat` is an ability letter, "save_<ability>", a skill id, "initiative", a
    // passive score id, "spellSaveDC"/"spellAttackBonus", or "kiSaveDC".
    Q_INVOKABLE QVariantList explainStat(const QString& stat) const;
    // findItems, narrowed to items satisfying a starting-equipment itemFilter constraint (category/weaponClass/weaponRange;
    // pass empty strings for whichever the constraint didn't set), then filtered by `query` the same way
    Q_INVOKABLE QVariantList findItemsMatching(const QString& category, const QString& weaponClass, const QString& weaponRange, const QString& query) const;

    // ── conditions and death saves ──
    // rounds 0 = until it is removed
    Q_INVOKABLE void addCondition(const QString& conditionId, int rounds);
    Q_INVOKABLE void removeCondition(const QString& conditionId);
    Q_INVOKABLE void lowerExhaustion();
    // one round passes: timed conditions count down and the ones that run out come off
    Q_INVOKABLE void endTurn();
    Q_INVOKABLE void deathSave(bool success);
    Q_INVOKABLE void setDeathSaves(int successes, int failures);

    // prepares a spell, or stops preparing it (a character who prepares spells from a list)
    Q_INVOKABLE void togglePrepared(const QString& spellId);
    // stars a card, or takes its star away (core/ruleset/dnd5e/rules/Favorites), as one step Undo takes back
    Q_INVOKABLE void toggleFavorite(const QString& featureId, const QString& sourceId);
    // the spells the character has (cantrips, known, prepared, and those given by a feature), leaving out the ones the named choice itself took, so a
    // spell pick offers what is not taken yet but still shows its own picks (asked 2026-11-19: a spell taken is not offered again)
    Q_INVOKABLE QStringList spellsTaken(const QString& exceptChoiceId = QString()) const;
    // the spells the character has, as the Builder's spells step lists them: [{id, name, level}], cantrips first, then by level and name
    Q_INVOKABLE QVariantList spellsChosen() const;

    // ── a new character ──
    // the rule sets the installed content can make characters for: [{id, label}]
    Q_INVOKABLE QVariantList creationRulesets() const;
    // Records the revisions the open character is resolved with now (its ruleset, the installed packs and its own homebrew, the operations) as its
    // lock. It is the person's explicit decision, never done on opening: it replaces any lock the character had.
    // What pinning to the installed versions would do, looked at and not done (ADR-005, MIG-018 step 5): {needed, canApprove, differences: [text],
    // effects: [{label, before, after}] (what changes on the sheet), refusal (why it cannot be approved)}. Approval is pinToInstalled(); the way back is undo.
    Q_INVOKABLE QVariantMap upgradePreview() const;
    Q_INVOKABLE void pinToInstalled();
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
    // the Builder's rolled scores (CRE-09): six scores, each four dice with the lowest dropped, from this window's own generator; and whether the six
    // abilities' scores are exactly the rolled ones in some order
    Q_INVOKABLE QVariantList rollAbilityScores();
    // what each level of a character made from `values` (the Builder's spec, with extraClasses and hpRolls) gave, in the order taken:
    // [{level, classId, classLevel, hitPoints, features, choices}]; empty when it cannot be made. And one roll of a hit die, 0 for no such die.
    Q_INVOKABLE QVariantList creationLevels(const QVariantMap& values) const;
    Q_INVOKABLE int rollHitDie(int die);
    Q_INVOKABLE bool rollSetValid(const QVariantMap& scores, const QVariantList& rolled) const;
    // what a character of a rule set can be: {species: [{id, name}], classes: [{id, name, hitDie, subclassLevel}], backgrounds: [{id, name}]}
    Q_INVOKABLE QVariantMap creationOptions(const QString& rulesetId) const;
    // the subraces a species offers: [{id, name}]
    Q_INVOKABLE QVariantList subracesFor(const QString& raceId) const;
    // the subclasses a class offers: [{id, name}]
    Q_INVOKABLE QVariantList subclassesFor(const QString& classId) const;
    // makes the character and opens it; spec: {name, rulesetId, classId, raceId, backgroundId, level, subclassId, stats: {str..cha}}.
    // Returns why not, or "" when it was made.
    Q_INVOKABLE QString createNew(const QVariantMap& spec);

    // The Builder makes the character first and keeps nothing: the same spec as createNew, held as the open character so every choice
    // on the sheet works on it, until commitDraft keeps it or discardDraft gives the previous character back.
    // Returns why not, or "" when the draft is there.
    Q_INVOKABLE QString beginDraft(const QVariantMap& spec);
    // the welcome's sample character (D5), built by the engine, kept and opened; "" or why not
    Q_INVOKABLE QString createSampleCharacter();
    // the campaign a Builder draft is being made for, so its choices keep to that campaign's package rules ("" for none)
    Q_INVOKABLE void setCreationCampaign(const QString& campaignId);
    // what a kept character holds that a room's campaign rules (its dm.select_campaign policy) do not allow: [{type, id, name, why}]; told, never refused
    Q_INVOKABLE QVariantList roomPolicyIssues(const QString& characterId, const QVariantMap& roomPolicy) const;
    // for the backup (D3, BackupViewModel): the kept documents and rule profile records as text, when a kept character was last saved (seconds,
    // 0 when it is not kept), and keeping what a restore brings (a restored character that is open is opened again)
    std::vector<std::string> keptDocuments() const;
    std::vector<std::string> ruleProfileTexts() const;
    int64_t keptUpdatedAt(const std::string& id) const;
    void keepRestored(const grimoire::CharacterDocument& character);
    // keeps a restored character as a second copy beside the one already here (decision 7): its own id, "(copy)" after its name; the new id,
    // or empty when it could not be kept
    QString keepRestoredCopy(const grimoire::CharacterDocument& character);
    void keepRestoredRuleProfile(const grimoire::OrderedJson& record);
    Q_INVOKABLE QString commitDraft();
    Q_INVOKABLE void discardDraft();
    Q_INVOKABLE void setDraftName(const QString& name);
    // the character being built takes new scores and keeps what was chosen for it (core setDraftScoresUnderProfile); `values` is the Builder's
    // spec, `previous` the scores the draft has now. "" when it took them, otherwise why not (the draft is then as it was)
    Q_INVOKABLE QString setDraftScores(const QVariantMap& values, const QVariantMap& previous);
    // The unfinished character is kept in a file so leaving the Builder (or closing the app) does not lose it. The page hands over its own
    // state as JSON; the draft document, with the choices taken on it, is written beside it.
    Q_INVOKABLE void saveBuilderDraft(const QString& stateJson);
    // {exists, name, state, hasDocument}
    Q_INVOKABLE QVariantMap savedBuilderDraft() const;
    // puts the saved draft document back as the draft; false when there is none
    Q_INVOKABLE bool restoreSavedDraftDocument();
    Q_INVOKABLE void clearSavedBuilderDraft();
    // how far the choices of the open character are, by group (skills, equipment, spells, features, feats): {group: {total, done}}
    Q_INVOKABLE QVariantMap choiceProgress() const;
    // the choices of one group in order, taken or not: [{id, prompt, kind, resolved, picked}]
    Q_INVOKABLE QVariantList choicesOf(const QString& group) const;
    // what a species ("race"), a class or a background is, for a page to read:
    // {title, subtitle, facts: [{label, value}], sections: [{title, text}]}
    Q_INVOKABLE QVariantMap creationDetail(const QString& kind, const QString& id) const;
    // the info page: what the character has chosen, as [{title, rows: [{label, value, kind, id}]}]; a row whose `kind` is "species", "class" or "background" can be
    // read in full with creationDetail(kind, id)
    Q_INVOKABLE QVariantList characterInfo() const;
    // a feature's text as styled text for a label, with what a player looks for picked out in colour: dice, distances and times, rests, actions, damage, saves and conditions
    Q_INVOKABLE QString highlightRules(const QString& text) const { return highlightedRules(text); }
    static QString highlightedRules(const QString& text);

    // rolls a check of the skill in the app and says the result
    Q_INVOKABLE void rollSkill(const QString& skillId);
    // saves one of the notes ("backstory", "sessionNotes", "personalNotes")
    Q_INVOKABLE void setNote(const QString& field, const QString& text);

signals:
    void changed();
    void storedChanged();   // a character was made, opened, deleted or put back: the list of kept characters is different

private:
    void levelUpWith(const QString& classId, int roll, bool overrule);
    void toggleAttunementWith(const QString& itemId, const QString& instanceId, bool overrule);
    void spendHitDieWith(int dieSize, int roll, bool overrule);
    // remembers a refusal a person may overrule, so the sheet can offer it (overrulable) and overruleLast() can go ahead with exactly what was refused
    void offerOverrule(const std::vector<grimoire::mechanics::Restriction>& blocked, std::function<void()> goAhead);
    void takeAsiWith(const QString& choiceId, const QStringList& abilities, bool overruleCap);
    std::optional<grimoire::CapRaise> capRaise_;   // offered with the last refusal at the cap, and the improvement it was for
    QString capRaiseChoice_;
    QStringList capRaiseAbilities_;
    // keeps a profile: its first creation time, a record of the edit (ADR-001), now as its last change; an error in words, or empty
    QString storeRuleProfile(grimoire::RuleProfile& profile);
    bool profileUsedByOthers(const std::string& profileId) const;   // a kept character other than the open one names it
    QVariantMap overrulable_;   // see overrulable()
    std::function<void()> overruleLast_;   // goes ahead with the action that was refused
    std::string spellRuleset() const;   // the open character's ruleset, else the 2014 book
    QString makeFrom(const QVariantMap& values, bool asDraft);
    grimoire::CharacterSpec specFrom(const QVariantMap& values) const;
    QString builderDraftPath() const;
    void dropDraft();   // gives the saved character back, without refreshing
    QString subtitleOf(const grimoire::OrderedJson& entity) const;
    QVariantMap explorationOf(const grimoire::OrderedJson& entity, const grimoire::OrderedJson& derived) const;
    void refresh();
    void persist();
    bool announcingOwnSave_ = false;   // persist() is telling the other view models: the handler here ignores it
    bool persistFailed_ = false;   // the last persist() could not write the open character
    void loadMostRecent();
    void clearHistory();   // a different document is now open: its undo/redo stacks don't apply to this one
    std::vector<grimoire::RuleProfile> allRuleProfiles() const;   // the two built-ins + every saved profile, parsed
    grimoire::EffectiveRules effectiveRules() const;   // the open character's rules, resolved live against its profile

    std::optional<grimoire::CharacterDocument> document_;

    grimoire::RandomIds ids_;   // where the item ids this view model makes come from (rule A-19)
    grimoire::state::StateService state_;   // the open document's undo, redo and history (ADR-002); changes made through it are atomic
    // one change to the open document as an atomic step, saved when it was kept. `record` makes it an undoable step with a timeline entry;
    // the changes that never were (typing a note, a coin) and everything done to a draft are atomic only (see CharacterViewModel.cpp)
    // `operations` names the automatic operations the step runs (the ids of the ruleset's operation registry); the state service refuses the step when
    // the character is pinned to a revision of one that this version cannot run. A step done by hand names none and is never refused for it.
    grimoire::state::CommitResult step(const std::string& label, const char* category, const std::vector<std::string>& operations,
                                       const grimoire::state::StateService::Operation& op, bool record = true);
    // the same for a core function that returns a result with a `note` and either `changed` or `done`
    template <typename R, typename Fn>
    R stepResult(const std::string& label, const char* category, const std::vector<std::string>& operations, bool record, Fn fn) {
        R result;
        const grimoire::state::CommitResult run = step(
            label, category, operations,
            [&](grimoire::CharacterDocument& working) {
                result = fn(working);
                return grimoire::state::OperationResult{vmdone(result), result.note};
            },
            record);
        if (run.refused && !run.note.empty() && result.note.empty()) result.note = run.note;   // refused before it ran: say why
        return result;
    }
    static const grimoire::OperationRegistry& operationRegistry();
    grimoire::RevisionStore& revisions();   // where the pinned definitions are kept: the character database
    grimoire::DependencyLock lockForKeeping(const grimoire::OrderedJson& entity);
    // whether the campaigns this character is in allow it to newly take this content (their package policy, ADR-007)
    grimoire::ContentPermission campaignPermission(const std::string& type, const std::string& id) const;
    // after content was taken that `permission` does not allow (decision 8 of 2026-11-25: taken anyway): tells the person (message_) and each such
    // campaign, in its session log. Nothing when it was allowed. A Builder draft is not told to a campaign: the character does not exist yet.
    void noteNotAllowed(const grimoire::ContentPermission& permission, const QString& contentName);
    QString recordName(const std::string& type, const std::string& id) const;
    QPointer<CampaignViewModel> campaigns_;
    // every kept character plays by the corrected rules (decision 1 of 2026-11-25): its pinned operation revisions are moved to the current ones,
    // its content left pinned, the time it was last changed left as it was
    void moveKeptToCurrentOperations();
    // what the campaign rules allow (MIG-025): the campaigns the open character is in, or, for a Builder draft, the campaign it is made for
    grimoire::ContentAsk campaignAsk() const;
    QString creationCampaignId_;
    void installLockServices(grimoire::state::StateService& service);
    std::unique_ptr<grimoire::CharacterStore> store_;
    grimoire::ItemCatalog& installed_;   // the shared catalog (ContentService): the packs, with the person's homebrew over them
    ContentService::Resolution resolution_;   // what the open character is resolved with: the pinned revisions over installed_ (MIG-018 step 3)
    grimoire::MemoryRevisionStore fallbackRevisions_;
    const grimoire::ItemCatalog& content() const { return *resolution_.catalog; }
    QString name_, subtitle_, initiative_, message_;
    QString lastDeletedName_;
    bool drafting_ = false;
    bool featsEnabled_ = true;
    bool freeEditLocked_ = false;
    QString flankingNote_, largeDiceNote_;
    QString shortRestLength_ = QStringLiteral("1 hour"), longRestLength_ = QStringLiteral("8 hours");
    std::optional<grimoire::CharacterDocument> savedDocument_;   // the character open before the draft began
    std::string lastDeletedId_, lastDeletedText_;
    int lastDeletedLevel_ = 0;
    int hp_ = 0, maxHp_ = 0, tempHp_ = 0, armorClass_ = 0, proficiency_ = 2, speed_ = 0;
    QString dying_;
    QVariantList abilities_, acBreakdown_, slots_, attacks_, hitDicePools_, resourcePools_, actionCards_, spellCards_, favoriteGroups_;
    QVariantMap passives_;
    QVariantMap exploration_;
    QVariant spellSaveDC_, spellAttackBonus_, kiSaveDC_;
    QVariantList levelTargets_, addableClasses_, pendingChoices_;
    QString hpMode_ = QStringLiteral("fixed");
    QString activeRuleProfileName_;
    QString ruleProfileWarning_;
    QString versionNotice_;
    QStringList versionDifferences_;   // every line behind versionNotice_ (the preview of an upgrade lists them all)
    int hitPointExcess_ = 0;
    bool versionsPinned_ = false;
    QVariantList unavailableContent_;
    QString unavailableContentText_;
    QString pendingRefusal_;   // why the last step was refused as invalid, told by the next refresh()
    QStringList tableReminders_;
    QString concentrating_;
    int hitDiceBudget_ = 0;
    bool needsHitDiceChoice_ = false;
    std::mt19937 rng_{std::random_device{}()};
    QStringList caveats_;
    QStringList missingContent_;
    QVariantList inventory_, conditions_, conditionChoices_;
    QString portraitUri_;
    QVariantMap coins_, deathSaves_, notes_, wildShape_, companion_, weaponMastery_, heroicInspiration_;
    QVariantList skills_, marks_, receivedGifts_, summonables_, summons_, transformations_, packShortfalls_, issues_;
    int attunedCount_ = 0, attunementLimit_ = 3, exhaustion_ = 0;
};
