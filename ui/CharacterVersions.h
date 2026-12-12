#pragma once

#include "core/io/JsonMembers.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class CharacterViewModel;

// The open character's content against what is installed (ADR-005, MIG-018): whether it is pinned and what differs, the pinned content that cannot be
// had exactly, the content it names that is not installed, the packs it needs, what is wrong with it now, and pinning it to the installed versions.
// QML reaches it as character.versions.
class CharacterVersions : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // non-empty: what this character was resolved with differs from what is installed (ADR-005)
    Q_PROPERTY(QString versionNotice READ versionNotice NOTIFY changed)
    Q_PROPERTY(bool versionsPinned READ versionsPinned NOTIFY changed)
    // content this character was pinned to that cannot be had exactly ({key, revision, reason, installedShown}): the automatic steps that read it are off
    // (MIG-018), and the installed version, where there is one, is shown for inspection only
    Q_PROPERTY(QVariantList unavailableContent READ unavailableContent NOTIFY changed)
    Q_PROPERTY(QString unavailableContentText READ unavailableContentText NOTIFY changed)
    // content the character refers to that is not installed: ["class “ghost”", ...]; the character keeps the references
    Q_PROPERTY(QStringList missingContent READ missingContent NOTIFY changed)
    // content packs the character needs that are not installed or too old (core/ruleset/dnd5e/rules/CharacterDiagnostics): [{id, text, problem}]
    Q_PROPERTY(QVariantList packShortfalls READ packShortfalls NOTIFY changed)
    // what is wrong with the character against the content installed now: [{severity, code, message, suggestedFix}]
    Q_PROPERTY(QVariantList issues READ issues NOTIFY changed)

public:
    explicit CharacterVersions(CharacterViewModel& vm);

    QString versionNotice() const { return versionNotice_; }
    bool versionsPinned() const { return versionsPinned_; }
    QVariantList unavailableContent() const { return unavailableContent_; }
    QString unavailableContentText() const { return unavailableContentText_; }
    QStringList missingContent() const { return missingContent_; }
    QVariantList packShortfalls() const { return packShortfalls_; }
    QVariantList issues() const { return issues_; }
    // works the properties out again for the open character `entity` (the view model's refresh())
    void refresh(const grimoire::OrderedJson& entity);

    // What pinning to the installed versions would do, looked at and not done (ADR-005, MIG-018 step 5): {needed, canApprove, differences: [text],
    // effects: [{label, before, after}] (what changes on the sheet), refusal (why it cannot be approved)}. Approval is pinToInstalled(); the way back is undo.
    Q_INVOKABLE QVariantMap upgradePreview() const;
    // Records the revisions the open character is resolved with now (its ruleset, the installed packs and its own homebrew, the operations) as its
    // lock. It is the person's explicit decision, never done on opening: it replaces any lock the character had.
    Q_INVOKABLE void pinToInstalled();

signals:
    void changed();   // whenever the view model's changes

private:
    CharacterViewModel& vm_;   // the open character and the installed content
    QString versionNotice_, unavailableContentText_;
    QStringList versionDifferences_;   // every line behind versionNotice_ (the preview of an upgrade lists them all)
    QStringList missingContent_;
    QVariantList unavailableContent_, packShortfalls_, issues_;
    bool versionsPinned_ = false;
};
