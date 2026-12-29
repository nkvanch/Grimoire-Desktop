#pragma once

#include "core/ruleset/dnd5e/rules/RuleProfiles.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <string>

class CharacterViewModel;

// The rules the open character plays by: the table's rule profile (custom rule profiles, G03: by reference, resolved live, see
// core/ruleset/dnd5e/rules/RuleProfiles.h) and the saved profiles to choose from, the device's hit point mode, the ruleset it is built in, and what
// those rules say on the sheet (feats, free editing, flanking, large weapons, rest lengths, the table's reminders). QML reaches it as character.rules.
class CharacterRules : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QString hpMode READ hpMode NOTIFY changed)
    // "" when no profile is selected (the device-wide hpMode default applies)
    Q_PROPERTY(QString activeRuleProfileName READ activeRuleProfileName NOTIFY changed)
    Q_PROPERTY(QString ruleProfileWarning READ ruleProfileWarning NOTIFY changed)   // non-empty: the character's house rules are gone or for another game
    Q_PROPERTY(QStringList tableReminders READ tableReminders NOTIFY changed)   // the table notes the open character's rules have on (told, never enforced)
    Q_PROPERTY(bool featsEnabled READ featsEnabled NOTIFY changed)   // false: the open character's table does not use feats
    Q_PROPERTY(bool freeEditLocked READ freeEditLocked NOTIFY changed)   // the table does not let players free-edit their sheets
    Q_PROPERTY(QString flankingNote READ flankingNote NOTIFY changed)   // the table's flanking rule, to put under the attacks; empty for the book's
    Q_PROPERTY(QString largeDiceNote READ largeDiceNote NOTIFY changed)   // says the weapon dice shown are doubled, when the table's rule applies
    Q_PROPERTY(QString shortRestLength READ shortRestLength NOTIFY changed)   // how long this table's short rest takes in the fiction, as text
    Q_PROPERTY(QString longRestLength READ longRestLength NOTIFY changed)

public:
    explicit CharacterRules(CharacterViewModel& vm);

    QString hpMode() const { return hpMode_; }
    QString activeRuleProfileName() const { return activeRuleProfileName_; }
    QString ruleProfileWarning() const { return ruleProfileWarning_; }
    QStringList tableReminders() const { return tableReminders_; }
    bool featsEnabled() const { return featsEnabled_; }
    bool freeEditLocked() const { return freeEditLocked_; }
    QString flankingNote() const { return flankingNote_; }
    QString largeDiceNote() const { return largeDiceNote_; }
    QString shortRestLength() const { return shortRestLength_; }
    QString longRestLength() const { return longRestLength_; }
    // works the properties out again for the open character `entity` under `tableRules` (the view model's refresh())
    void refresh(const grimoire::OrderedJson& entity, const grimoire::EffectiveRules& tableRules, bool largeDice);

    Q_INVOKABLE void setHpMode(const QString& mode);
    // the two built-in presets plus every saved profile: [{id, name, baseRulesetId, sourceKind, compatible, active, rules}]
    // (`rules` is the whole CampaignRules-shaped object, for the editor); `compatible`/`active` are relative to the open character.
    Q_INVOKABLE QVariantList ruleProfiles() const;
    // creates (blank id) or edits a saved profile; refuses editing a preset: {ok, id, error}
    Q_INVOKABLE QVariantMap saveRuleProfile(const QString& id, const QVariantMap& draft);
    // refuses a preset, or one the open character is currently using
    Q_INVOKABLE QString deleteRuleProfile(const QString& id);   // "" or why not
    // "" clears the open character's selection, falling back to the device-wide hpMode default
    Q_INVOKABLE void selectRuleProfile(const QString& id);
    // the full HOUSE_RULES catalog, for the editor's generic section:
    // [{key, label, section, kind, options: [{id, label}], default, reminderOnly}]
    Q_INVOKABLE QVariantList houseRuleCatalog() const;
    // changing the character's ruleset (phone features, Task 6): the other rulesets of its own game [{id, label}], what switching to one would leave unresolved
    // (the preview), and the switch itself ("" or why not)
    Q_INVOKABLE QVariantList rulesetChoices() const;
    Q_INVOKABLE QVariantMap previewRulesetChange(const QString& targetRulesetId) const;
    Q_INVOKABLE QString changeRuleset(const QString& targetRulesetId);

    // keeps a profile: its first creation time, a record of the edit (ADR-001), now as its last change; an error in words, or empty
    QString storeRuleProfile(grimoire::RuleProfile& profile);
    // the names of the kept characters that follow the profile, without the open one
    QStringList otherProfileUsers(const std::string& profileId) const;

signals:
    void changed();   // whenever the view model's changes

private:
    CharacterViewModel& vm_;   // the open character and its store
    QString hpMode_ = QStringLiteral("fixed");   // the device's default
    QString activeRuleProfileName_, ruleProfileWarning_, flankingNote_, largeDiceNote_;
    QString shortRestLength_ = QStringLiteral("1 hour"), longRestLength_ = QStringLiteral("8 hours");
    QStringList tableReminders_;
    bool featsEnabled_ = true;
    bool freeEditLocked_ = false;
};
