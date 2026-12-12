#pragma once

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

// What is changed on the open character by hand rather than by the rules: Free Edit's corrections to a number, the hit point corrections, features and
// languages added by hand, and a DM's rulings. QML reaches it as character.edits.
class CharacterEdits : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // the currently-active overrides: [{id, stat, operation, value, label}], newest first — a property so a list bound to it refreshes after apply/cancel
    Q_PROPERTY(QVariantList characterOverrides READ characterOverrides NOTIFY changed)
    // 10 when this character was made from the placeholder of ten hit points that new characters used to begin from, so that its maximum is ten too high
    // and the sheet offers to take them off (CRE-01); 0 otherwise
    Q_PROPERTY(int hitPointExcess READ hitPointExcess NOTIFY changed)
    Q_PROPERTY(QVariantList customFeatures READ customFeatures NOTIFY changed)   // [{id, name, description, addedAt}]: the features added by hand

public:
    explicit CharacterEdits(CharacterViewModel& vm);

    QVariantList characterOverrides() const;
    int hitPointExcess() const { return hitPointExcess_; }
    // works hitPointExcess out again for the open character under `tableRules` (the view model's refresh())
    void refresh(const grimoire::EffectiveRules& tableRules);
    QVariantList customFeatures() const;

    // ── Free Edit (G02): a labeled, cancelable manual correction to one derived stat ──
    // which stats can be overridden: str/dex/con/int/wis/cha, "ac", "speed", "initiative", "passivePerception",
    // "savingThrows.str".."savingThrows.cha" — exactly what mobile's own FreeEditModal offers, no more.
    Q_INVOKABLE void applyCharacterOverride(const QString& stat, const QString& operation, double value, const QString& label);
    Q_INVOKABLE void cancelCharacterOverride(const QString& overrideId);

    // the ten hit points too many (hitPointExcess): take them off, or keep them and be asked no more; each is a step that Undo takes back
    Q_INVOKABLE void removeHitPointExcess();
    Q_INVOKABLE void keepHitPoints();
    // asked for (CRE-01): what the levels give against the maximum: {known, fromLevels, current, difference, canRecalculate, text}; and setting the maximum to it, a step Undo takes back
    Q_INVOKABLE QVariantMap hitPointCheck() const;
    Q_INVOKABLE QString recalculateHitPoints();

    // a feature added by hand (D9): authored with the trait editor, shown as added by hand, removable, undoable; each returns "" or why not, and
    // both are refused while the table locks free editing
    Q_INVOKABLE QVariantMap newCustomTrait() const;
    Q_INVOKABLE QString addCustomFeature(const QVariantMap& draftTrait);
    Q_INVOKABLE QString removeCustomFeature(const QString& id);
    // another language, added by hand like another skill or tool (core addExtraLanguage): what can be added, [{id, name}], and adding one ("" or why not)
    Q_INVOKABLE QVariantList languagesToAdd() const;
    Q_INVOKABLE QString addExtraLanguage(const QString& languageId);
    // a DM's ruling on this character (phone features, Task 4): unit "permanent", "until_rest" or "rounds" (with `rounds`); not refused by a table's lock on free edits,
    // since it is the DM's. `targetIds` is for the dialog's other user (the encounter) and is not read here. Returns "" or what is wrong.
    Q_INVOKABLE QString addRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds = QStringList());
    // what the ruling would change, as the rest and equipment previews list it: [{label, before, after}]
    Q_INVOKABLE QVariantList previewRuling(const QVariantMap& draftTrait, const QString& unit, int rounds, const QStringList& targetIds = QStringList()) const;

signals:
    void changed();   // whenever the view model's changes

private:
    CharacterViewModel& vm_;   // the open character and its steps
    int hitPointExcess_ = 0;
};
