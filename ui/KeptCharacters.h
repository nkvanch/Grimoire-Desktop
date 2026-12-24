#pragma once

#include "core/io/CharacterDocument.h"

#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <cstdint>
#include <string>
#include <vector>

class CharacterViewModel;

// The characters kept on this computer: the list and its search, deleting one (a copy first) and putting it back, writing one to a file, what one holds that a
// room's campaign does not allow, and what a backup reads and restores. It works on the character view model's store; opening a kept character is the view
// model's (openStored). QML reaches it as character.kept.
class KeptCharacters : public QObject {
    Q_OBJECT
    QML_ANONYMOUS
    // the name of the character that was deleted last and can still be put back ("" when none)
    Q_PROPERTY(QString lastDeleted READ lastDeleted NOTIFY storedChanged)

public:
    explicit KeptCharacters(CharacterViewModel& vm);

    QString lastDeleted() const { return lastDeletedName_; }
    // every kept character, most recently played first:
    // [{id, name, level, updatedAt, current, subtitle, classId, className, speciesName, hp, maxHp, updatedText}]; a kept file that cannot be read is
    // listed by its stored name with the rest empty
    Q_INVOKABLE QVariantList storedCharacters() const;
    // the kept characters that match a search, by name or by a spell they know: [{id, name, level, summary, note, current}]
    Q_INVOKABLE QVariantList findCharacters(const QString& query) const;
    // Deletes a kept character. A copy of its file is written to deletedFolder() first; when that cannot be done nothing is deleted.
    // Returns why not, or "" when it is gone. undoDelete() puts the last one back from that copy.
    Q_INVOKABLE QString deleteStored(const QString& id);
    Q_INVOKABLE bool undoDelete();
    Q_INVOKABLE QString deletedFolder() const;
    // writes a kept character (not necessarily the open one) to a file the phone app can import; "" or why not
    Q_INVOKABLE QString exportStored(const QString& id, const QUrl& file);
    // what a kept character holds that a room's campaign rules (its dm.select_campaign policy) do not allow: [{type, id, name, why}]; told, never refused
    Q_INVOKABLE QVariantList roomPolicyIssues(const QString& characterId, const QVariantMap& roomPolicy) const;

    // for the backup (D3, BackupViewModel): the kept documents and rule profile records as text, when a kept character was last saved (seconds,
    // 0 when it is not kept), and keeping what a restore brings (a restored character that is open is opened again)
    std::vector<std::string> keptDocuments() const;
    std::vector<std::string> ruleProfileTexts() const;
    int64_t keptUpdatedAt(const std::string& id) const;
    [[nodiscard]] bool keepRestored(const grimoire::CharacterDocument& character);   // false: not saved, and the message says why
    // keeps a restored character as a second copy beside the one already here (decision 7): its own id, "(copy)" after its name; the new id,
    // or empty when it could not be kept
    QString keepRestoredCopy(const grimoire::CharacterDocument& character);
    [[nodiscard]] bool keepRestoredRuleProfile(const grimoire::OrderedJson& record);

signals:
    void storedChanged();   // a character was made, opened, deleted or put back: the list of kept characters is different

private:
    CharacterViewModel& vm_;   // its store, and the open character a delete or a restore touches
    std::string lastDeletedId_, lastDeletedText_;
    QString lastDeletedName_;
    int lastDeletedLevel_ = 0;
};
