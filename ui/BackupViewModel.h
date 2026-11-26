#pragma once
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>
#include <optional>

#include "ui/HomebrewViewModel.h"
#include "core/app/Backup.h"

class CharacterViewModel;
class CampaignViewModel;

// Backup and restore (D3, Settings > Data): one phone-compatible file for the kept characters, the homebrew, the campaigns and the rule profiles
// (core/app/Backup). A restore is reviewed before anything is written: what the file holds, which characters it would replace (and which of
// them were changed after the backup was made), and the homebrew conflicts, settled all at once.
class BackupViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QObject* character READ character WRITE setCharacter NOTIFY changed)
    Q_PROPERTY(QObject* campaigns READ campaigns WRITE setCampaigns NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    // how many characters the last restore added (new ones and copies), which deleteRestoredAdditions takes away again (decision 7)
    Q_PROPERTY(int restoredAdditions READ restoredAdditions NOTIFY changed)

public:
    explicit BackupViewModel(QObject* parent = nullptr);
    ~BackupViewModel() override;

    QObject* character() const;
    void setCharacter(QObject* vm);
    QObject* campaigns() const;
    void setCampaigns(QObject* vm);
    QString message() const { return message_; }

    Q_INVOKABLE QString exportTo(const QUrl& file);   // "" or why not
    // {ok, error, characters[{id, name, status: new | replaces | replaces_newer}], characterProblems[], homebrew{records, conflicts}, campaigns, ruleProfiles}
    Q_INVOKABLE QVariantMap review(const QUrl& file);
    // "" or why not; nothing is written without an open review. `characterChoices`: for a character already here, by its id, "replace" (the
    // default) or "copy" (kept beside it as a second character)
    Q_INVOKABLE QString restore(bool replaceHomebrew, const QVariantMap& characterChoices = QVariantMap());
    // deletes the characters the last restore added, each with the usual copy kept first; never one that was here before. "" or why not
    Q_INVOKABLE QString deleteRestoredAdditions();
    int restoredAdditions() const { return static_cast<int>(added_.size()); }
    Q_INVOKABLE void cancel();

signals:
    void changed();

private:
    CharacterViewModel* character_ = nullptr;
    CampaignViewModel* campaigns_ = nullptr;
    QString message_;
    std::optional<grimoire::BackupContents> contents_;
    QStringList added_;   // the ids the last restore added
    grimoire::RandomIds ids_;   // names the copies the review below makes: declared first, so it outlives the review that refers to it
    std::unique_ptr<HomebrewViewModel::Review> homebrew_;
};
