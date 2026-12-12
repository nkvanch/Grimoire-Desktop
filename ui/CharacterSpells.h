#pragma once

#include "core/io/JsonMembers.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <string>

class CharacterViewModel;

// The open character's spells: its spellcasting numbers and slots, adding, removing and replacing spells, preparing them, and the lists the pickers
// show (a spell list browsed, filtered and read in full). QML reaches it as character.spells.
class CharacterSpells : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // null when the character has no spellcasting (QML: a number, or undefined/null to hide the row).
    Q_PROPERTY(QVariant spellSaveDC READ spellSaveDC NOTIFY changed)
    Q_PROPERTY(QVariant spellAttackBonus READ spellAttackBonus NOTIFY changed)
    Q_PROPERTY(QVariantList spellSlots READ spellSlots NOTIFY changed)
    Q_PROPERTY(bool canCast READ canCast NOTIFY changed)

public:
    explicit CharacterSpells(CharacterViewModel& vm);

    QVariant spellSaveDC() const { return spellSaveDC_; }
    QVariant spellAttackBonus() const { return spellAttackBonus_; }
    QVariantList spellSlots() const { return slots_; }
    bool canCast() const;
    // works the properties out again for the open character `entity` and its derived values `derived` (the view model's refresh())
    void refresh(const grimoire::OrderedJson& entity, const grimoire::OrderedJson& derived);

    Q_INVOKABLE void spendSlot(const QString& tier);
    Q_INVOKABLE void restoreSlot(const QString& tier);
    // adds a spell of the library to the character by hand (a cantrip, or a spell known and prepared); returns why not, or "" when added
    Q_INVOKABLE QString addSpell(const QString& spellId);
    // removes a spell from the character's own lists, its grants taken back (core forgetSpell), as one step Undo takes back; "" when done, else why not
    Q_INVOKABLE QString removeSpell(const QString& spellId);
    // swaps one spell an already-resolved spell choice granted for another (G06); returns why not, or "" when swapped
    Q_INVOKABLE QString replaceSpellChoice(const QString& choiceId, const QString& oldSpellId, const QString& newSpellId);
    // every spell a resolved spell choice granted, each individually replaceable: [{choiceId, spellId, label}]
    Q_INVOKABLE QVariantList replaceableSpellChoices() const;
    // prepares a spell, or stops preparing it (a character who prepares spells from a list)
    Q_INVOKABLE void togglePrepared(const QString& spellId);
    // the spells a class that prepares may have prepared (CRE-05): {applies, prepared, limit, over, line}; "line" reads "Prepared 2 of 5". Not enforced: the
    // sheet says so when it is over, and the person decides
    Q_INVOKABLE QVariantMap preparedSummary() const;
    // the classes the character prepares for: [{classId, label, policy, classLevel, limit, prepared, fromList}]
    Q_INVOKABLE QVariantList preparedClasses() const;
    // what a class may prepare, with what it has prepared marked: [{id, label, detail, chosen}]
    Q_INVOKABLE QVariantList preparableSpells(const QString& classId) const;
    // prepares exactly these spells from the class's list, one undoable step; returns why not, or "" when done
    Q_INVOKABLE QString prepareClassSpells(const QString& classId, const QStringList& spellIds, bool anyway = false);   // anyway: past the allowance too
    // the spell lists the person made that this character's ruleset can use: [{id, label}]
    Q_INVOKABLE QVariantList spellListChoices() const;
    // the options of a pending spell choice with a spell list picked for it (empty id: the class's own)
    Q_INVOKABLE QVariantList spellOptions(const QString& choiceId, const QString& listId) const;
    // the spells the character has (cantrips, known, prepared, and those given by a feature), leaving out the ones the named choice itself took, so a
    // spell pick offers what is not taken yet but still shows its own picks (asked 2026-11-19: a spell taken is not offered again)
    Q_INVOKABLE QStringList spellsTaken(const QString& exceptChoiceId = QString()) const;
    // the spells the character has, as the Builder's spells step lists them: [{id, name, level}], cantrips first, then by level and name
    Q_INVOKABLE QVariantList spellsChosen() const;
    // spells of the library for the ruleset matching a search by name: [{id, name, level}], at most 60
    Q_INVOKABLE QVariantList findSpells(const QString& query) const;
    // browsing a spell list (CRE-05): a spell in full ({found, name, levelText, castingTime, range, components, duration, tags, description, upcast, classes}), what a list of
    // spells can be narrowed by ({levels: [{value, label}], schools: [...]}), and the narrowing (filter: {text, levels: [int], schools: [...], castingTimes: [...], classId, concentration, ritual}: 1 yes, 0 no)
    Q_INVOKABLE QVariantMap spellDetail(const QString& spellId) const;
    Q_INVOKABLE QVariantMap spellFacets(const QStringList& spellIds) const;
    Q_INVOKABLE QStringList filterSpells(const QStringList& spellIds, const QVariantMap& filter) const;

signals:
    void changed();   // whenever the view model's changes

private:
    std::string spellRuleset() const;   // the open character's ruleset, else the 2014 book

    CharacterViewModel& vm_;   // the open character and its steps
    QVariantList slots_;
    QVariant spellSaveDC_, spellAttackBonus_;
};
