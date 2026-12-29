#pragma once

#include "core/state/IdSource.h"
#include "ui/CharacterBag.h"
#include "ui/CharacterCreation.h"
#include "ui/CharacterEdits.h"
#include "ui/CharacterPlay.h"
#include "ui/CharacterProgression.h"
#include "ui/CharacterRules.h"
#include "ui/CharacterSpells.h"
#include "ui/CharacterVersions.h"
#include "ui/KeptCharacters.h"
#include "ui/ContentService.h"
#include "core/app/CampaignContent.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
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
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

// whether a core function's result says it did what was asked (the structs name that differently)
inline bool vmdone(const grimoire::SheetResult& r) { return r.changed; }
inline bool vmdone(const grimoire::ChoiceResult& r) { return r.done; }
inline bool vmdone(const grimoire::BackgroundSwapResult& r) { return r.done; }
inline bool vmdone(const grimoire::LevelUpResult& r) { return r.done; }
inline bool vmdone(const grimoire::HitPointFix& r) { return r.done; }

class CampaignViewModel;

// The window's view of one character. The character is a document (the exact file the phone app exports); everything shown is read from it through
// the native rules (recomputeDerived), and a change is made in the document and saved to the local database. The QML side only draws.
// This object holds the open character and what the sheet shows of it. What a page does with it is in its parts, each a child object reached as
// character.<part> and a friend of this one, working on its open character: creation (making a character, and the Builder's draft), kept (the characters
// kept on this computer), rules (the rules it plays by), bag, spells, progression (levelling up and the choices it brings), play (what happens at the
// table), edits (what is changed by hand) and versions (its content against what is installed).
class CharacterViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(CharacterCreation* creation READ creation CONSTANT)
    Q_PROPERTY(KeptCharacters* kept READ kept CONSTANT)
    Q_PROPERTY(CharacterRules* rules READ rules CONSTANT)
    Q_PROPERTY(CharacterBag* bag READ bag CONSTANT)
    Q_PROPERTY(CharacterSpells* spells READ spells CONSTANT)
    Q_PROPERTY(CharacterProgression* progression READ progression CONSTANT)
    Q_PROPERTY(CharacterPlay* play READ play CONSTANT)
    Q_PROPERTY(CharacterEdits* edits READ edits CONSTANT)
    Q_PROPERTY(CharacterVersions* versions READ versions CONSTANT)
    // the window's campaign book: where content a campaign does not allow is told (its session log). Unset: the person is told, nobody else.
    Q_PROPERTY(QObject* campaigns READ campaigns WRITE setCampaigns NOTIFY changed)
    Q_PROPERTY(bool loaded READ loaded NOTIFY changed)
    Q_PROPERTY(QString name READ name NOTIFY changed)
    Q_PROPERTY(QString portraitUri READ portraitUri NOTIFY changed)   // the character's optional portrait (photos plan)
    Q_PROPERTY(QString subtitle READ subtitle NOTIFY changed)
    Q_PROPERTY(int hp READ hp NOTIFY changed)
    Q_PROPERTY(int maxHp READ maxHp NOTIFY changed)
    Q_PROPERTY(int tempHp READ tempHp NOTIFY changed)
    Q_PROPERTY(int shownHp READ shownHp NOTIFY changed)
    Q_PROPERTY(int shownMaxHp READ shownMaxHp NOTIFY changed)
    Q_PROPERTY(QString dying READ dying NOTIFY changed)
    Q_PROPERTY(int armorClass READ armorClass NOTIFY changed)
    Q_PROPERTY(int proficiency READ proficiency NOTIFY changed)
    Q_PROPERTY(QString initiative READ initiative NOTIFY changed)
    Q_PROPERTY(int speed READ speed NOTIFY changed)
    Q_PROPERTY(QVariantList abilities READ abilities NOTIFY changed)
    Q_PROPERTY(QVariantList acBreakdown READ acBreakdown NOTIFY changed)
    // Passive Perception/Investigation/Insight — {perception, investigation, insight}.
    Q_PROPERTY(QVariantMap passives READ passives NOTIFY changed)
    // every skill: {id, name, ability, bonus, trained, expertise, state ("straight"|"advantage"|"disadvantage")}
    Q_PROPERTY(QVariantList skills READ skills NOTIFY changed)
    // null without the Martial Arts feature.
    Q_PROPERTY(QVariant kiSaveDC READ kiSaveDC NOTIFY changed)
    Q_PROPERTY(QVariantList attacks READ attacks NOTIFY changed)
    // the Exploration view (D2): {speeds[{type, range}], senses[{type, range, note}], manualSenses, manualMovement, languages, tools,
    // features[{id, name, description, starred}], notes{scratch, objectives, npcs, clues, locations}}
    Q_PROPERTY(QVariantMap exploration READ exploration NOTIFY changed)
    // {backstory, sessionNotes, personalNotes}
    Q_PROPERTY(QVariantMap notes READ notes NOTIFY changed)
    Q_PROPERTY(QString rulesetId READ rulesetId NOTIFY changed)
    Q_PROPERTY(QStringList caveats READ caveats NOTIFY changed)   // what the native rules do not work out yet, so a number may differ from the phone's
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // true while the open character is one being built in the Builder: nothing of it is kept until commitDraft
    Q_PROPERTY(bool drafting READ drafting NOTIFY changed)
    // undo/redo (G01): an in-memory stack of document snapshots, capped at 50, cleared whenever a different document opens.
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY changed)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY changed)
    // what the last refused action met that the person may go ahead past: {reasons: [...]}, empty when nothing; and going ahead with it (one step, said to be overruled)
    Q_PROPERTY(QVariantMap overrulable READ overrulable NOTIFY changed)

public:
    explicit CharacterViewModel(QObject* parent = nullptr);
    ~CharacterViewModel() override;

    CharacterCreation* creation() const { return creation_; }
    KeptCharacters* kept() const { return kept_; }
    CharacterRules* rules() const { return rules_; }
    CharacterBag* bag() const { return bag_; }
    CharacterSpells* spells() const { return spells_; }
    CharacterProgression* progression() const { return progression_; }
    CharacterPlay* play() const { return play_; }
    CharacterEdits* edits() const { return edits_; }
    CharacterVersions* versions() const { return versions_; }
    QObject* campaigns() const;
    void setCampaigns(QObject* campaigns);

    bool loaded() const { return document_.has_value(); }
    QString name() const { return name_; }
    QString portraitUri() const { return portraitUri_; }   // read once per refresh: it can be hundreds of kilobytes, and the sheet reads it on every change
    QString subtitle() const { return subtitle_; }
    int hp() const { return hp_; }
    int maxHp() const { return maxHp_; }
    int tempHp() const { return tempHp_; }
    // what the sheet shows: a beast form's hit points while it has its own, the character's otherwise
    int shownHp() const { return shownHp_; }
    int shownMaxHp() const { return shownMaxHp_; }
    QString dying() const { return dying_; }
    int armorClass() const { return armorClass_; }
    int proficiency() const { return proficiency_; }
    QString initiative() const { return initiative_; }
    int speed() const { return speed_; }
    QVariantList abilities() const { return abilities_; }
    QVariantList acBreakdown() const { return acBreakdown_; }
    QVariantMap passives() const { return passives_; }
    QVariantList skills() const { return skills_; }
    QVariant kiSaveDC() const { return kiSaveDC_; }
    QVariantList attacks() const { return attacks_; }
    QVariantMap exploration() const { return exploration_; }
    QVariantMap notes() const { return notes_; }
    QString rulesetId() const;
    QStringList caveats() const { return caveats_; }
    QString message() const { return message_; }
    bool drafting() const { return drafting_; }
    // the history is the kept character's: a Builder draft open in its place has none (an Undo would put the kept one's older state there)
    bool canUndo() const { return !drafting_ && state_.canUndo(); }
    bool canRedo() const { return !drafting_ && state_.canRedo(); }
    QVariantMap overrulable() const { return overrulable_; }

    // ── the open character: which one, its file, its history ──
    // the id of the open character, or ""
    Q_INVOKABLE QString currentId() const { return document_ ? QString::fromStdString(document_->id()) : QString(); }
    // makes a kept character the open one
    Q_INVOKABLE void openStored(const QString& id);
    // makes the most recent kept character the open one: the sheet's, when the app starts (the other pages' view models open none of their own)
    Q_INVOKABLE void openLast();
    Q_INVOKABLE void openFile(const QUrl& file);
    Q_INVOKABLE void exportFile(const QUrl& file);
    // the character as a document to read or print (phone features, Task 3): format is "pdf", "markdown" or "text"; the PDF takes one of sheetThemes() and remembers it
    Q_INVOKABLE void exportAs(const QString& format, const QUrl& file, const QString& theme);
    Q_INVOKABLE QVariantList sheetThemes() const;
    Q_INVOKABLE QString sheetTheme() const;   // the look chosen last time
    // a new name for a kept character (a step Undo takes back); returns why nothing was done, "" when it was
    Q_INVOKABLE QString renameCharacter(const QString& name);
    // undoes/redoes the single most recent edit (not inventory/spellbook/leveling changes yet — see the plan's scope note).
    // A change of those kinds ends the history (step()): undo puts the whole document back, so it would take that change with it.
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    // the mechanical history for the open character: [{label, category, timestamp}], newest first. Read-only — no restore
    // action, matching mobile's own deliberate choice (undo/redo is the correction tool; this is just a record).
    Q_INVOKABLE QVariantList timeline() const;
    // goes ahead with the action that was refused last (overrulable), as one step said to be overruled
    Q_INVOKABLE void overruleLast();

    // ── the sheet's own ──
    Q_INVOKABLE void setManualSenses(const QVariantList& senses);   // [{type, range, note}]; undoable
    Q_INVOKABLE void setManualMovement(const QVariantList& moves);   // [{type, range}]; undoable
    Q_INVOKABLE void toggleExplorationStar(const QString& featureId);   // undoable
    Q_INVOKABLE void setExplorationNotes(const QVariantMap& notes);   // {scratch, objectives, npcs, clues, locations}; not a history step, as notes
    Q_INVOKABLE void setPortrait(const QString& uri);   // undoable; empty removes it
    Q_INVOKABLE QString setPortraitFrom(const QUrl& file);   // a picked file as the portrait; the reason when it cannot be
    // saves one of the notes ("backstory", "sessionNotes", "personalNotes")
    Q_INVOKABLE void setNote(const QString& field, const QString& text);
    // why a derived number is what it is: [{label, value}], or empty for a stat this doesn't explain (yet) or that
    // doesn't apply to this character. `stat` is an ability letter, "save_<ability>", a skill id, "initiative", a
    // passive score id, "spellSaveDC"/"spellAttackBonus", or "kiSaveDC".
    Q_INVOKABLE QVariantList explainStat(const QString& stat) const;
    // the info page: what the character has chosen, as [{title, rows: [{label, value, kind, id}]}]; a row whose `kind` is "species", "class" or "background" can be
    // read in full with creation.creationDetail(kind, id)
    Q_INVOKABLE QVariantList characterInfo() const;
    // a feature's text as styled text for a label, with what a player looks for picked out in colour: dice, distances and times, rests, actions, damage, saves and conditions
    Q_INVOKABLE QString highlightRules(const QString& text) const { return highlightedRules(text); }
    static QString highlightedRules(const QString& text);

signals:
    void changed();

private:
    friend class CharacterCreation;
    friend class KeptCharacters;
    friend class CharacterRules;
    friend class CharacterBag;
    friend class CharacterSpells;
    friend class CharacterProgression;
    friend class CharacterPlay;
    friend class CharacterEdits;
    friend class CharacterVersions;
    // the parts, children of this object
    CharacterCreation* creation_ = nullptr;
    KeptCharacters* kept_ = nullptr;
    CharacterRules* rules_ = nullptr;
    CharacterBag* bag_ = nullptr;
    CharacterSpells* spells_ = nullptr;
    CharacterProgression* progression_ = nullptr;
    CharacterPlay* play_ = nullptr;
    CharacterEdits* edits_ = nullptr;
    CharacterVersions* versions_ = nullptr;

    // remembers a refusal a person may overrule, so the sheet can offer it (overrulable) and overruleLast() can go ahead with exactly what was refused
    void offerOverrule(const std::vector<grimoire::mechanics::Restriction>& blocked, std::function<void()> goAhead);
    std::optional<grimoire::CapRaise> capRaise_;   // offered with the last refusal at the cap, and the improvement it was for
    QString capRaiseChoice_;
    QStringList capRaiseAbilities_;
    QVariantMap overrulable_;   // see overrulable()
    std::function<void()> overruleLast_;   // goes ahead with the action that was refused
    void dropDraft();   // gives the saved character back, without refreshing
    QString subtitleOf(const grimoire::OrderedJson& entity) const;
    QVariantMap explorationOf(const grimoire::OrderedJson& entity, const grimoire::OrderedJson& derived) const;
    void refresh();
    // the parts of refresh(), each filling what one area of the sheet reads
    void refreshDerivedNumbers(const grimoire::NativeDerived& native, const grimoire::OrderedJson& d);
    void refreshAttacks(const grimoire::OrderedJson& d, bool largeDice);
    void refreshSkillsAndNotes(const grimoire::NativeDerived& native, const grimoire::OrderedJson& entity);
    void persist();
    bool announcingOwnSave_ = false;   // persist() is telling the other view models: the handler here ignores it
    bool persistFailed_ = false;   // the last persist() could not write the open character
    // Makes `next` the open character, or refuses it: a document this version cannot show (a member of a kind no reader expects) is not opened,
    // what was open stays open, and the message says so. A document from outside is shown before it is kept. `fromFile`: it gets the members
    // every character has and the current operations first.
    bool show(grimoire::CharacterDocument next, bool fromFile = false);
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
    std::optional<grimoire::CharacterDocument> savedDocument_;   // the character open before the draft began
    std::mt19937 rng_{std::random_device{}()};
    QString pendingRefusal_;   // why the last step was refused as invalid, told by the next refresh()

    // what refresh() worked out for this object's properties
    QString name_, subtitle_, initiative_, message_, dying_, portraitUri_;
    bool drafting_ = false;
    int hp_ = 0, maxHp_ = 0, tempHp_ = 0, shownHp_ = 0, shownMaxHp_ = 0, armorClass_ = 0, proficiency_ = 2, speed_ = 0;
    QVariantList abilities_, acBreakdown_, attacks_, skills_;
    QVariantMap passives_, exploration_, notes_;
    QVariant kiSaveDC_;
    QStringList caveats_;
};
