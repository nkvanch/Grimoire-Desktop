#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include "core/state/IdSource.h"
#include "core/homebrew/GenericPackage.h"
#include "core/homebrew/ImportReview.h"
#include "core/storage/HomebrewStoreRegistry.h"
#include "core/homebrew/PackageImport.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"
#include "core/homebrew/PackCatalog.h"

#include <map>
#include <memory>
#include <optional>

// The homebrew library as the window shows it: the list, the builders' drafts, saving (compile + validate + keep), import and export.
// The compiling and checking is the core's (core/homebrew); this only moves drafts between the forms and it.
class HomebrewViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList records READ records NOTIFY changed)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY changed)
    // how many records of each type there are whatever the filter, as {type: n}; and how many in all
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY changed)
    Q_PROPERTY(int total READ total NOTIFY changed)
    Q_PROPERTY(QString message READ message NOTIFY changed)
    Q_PROPERTY(QStringList problems READ problems NOTIFY changed)
    // the package being reviewed before anything is saved; empty when none ({open: false}). See reviewPackage.
    Q_PROPERTY(QVariantMap importReview READ importReview NOTIFY importReviewChanged)
    // the kinds of content the person has defined as data (not the built-in twelve): [{id, label, rulesetId, count, fieldCount}].
    // A shape that exists only to be used inside another category is not listed.
    Q_PROPERTY(QVariantList categories READ categories NOTIFY changed)

public:
    explicit HomebrewViewModel(QObject* parent = nullptr);
    ~HomebrewViewModel() override;

    QVariantList records() const {
        load();
        return records_;
    }
    QString filter() const { return filter_; }
    QVariantMap counts() const {
        load();
        return counts_;
    }
    int total() const {
        load();
        return total_;
    }
    void setFilter(const QString& type);
    QString message() const { return message_; }
    QStringList problems() const { return problems_; }
    QVariantMap importReview() const { return importReview_; }

    // ── a pack from a link or a catalog (phone features, Task 7) ──
    // downloadState is "idle" or "working"; downloadMessage says what is happening or why it failed. catalogUrl is the address last used (remembered).
    // catalogEntries: [{id, name, version, ruleset, description, size, url, sha256, status: "new"|"update"|"installed", installedVersion}]
    Q_PROPERTY(QString downloadState READ downloadState NOTIFY downloadChanged)
    Q_PROPERTY(QString downloadMessage READ downloadMessage NOTIFY downloadChanged)
    Q_PROPERTY(QString catalogUrl READ catalogUrl NOTIFY downloadChanged)
    Q_PROPERTY(QVariantList catalogEntries READ catalogEntries NOTIFY downloadChanged)
    QString downloadState() const { return downloading_ ? QStringLiteral("working") : QStringLiteral("idle"); }
    QString downloadMessage() const { return downloadMessage_; }
    QString catalogUrl() const;
    QVariantList catalogEntries() const { return catalogEntries_; }
    // Fetches a pack file and opens it for review exactly as a picked file is; nothing is installed until it is confirmed there.
    // a monster's average hit points from its hit dice as typed ("10d10 + 20" -> 75), as the phone app fills it in; -1 when the text is not dice
    Q_INVOKABLE int diceAverage(const QString& text) const;
    Q_INVOKABLE void downloadPack(const QString& url);
    Q_INVOKABLE void loadCatalog(const QString& url);
    Q_INVOKABLE void downloadCatalogPack(const QString& id);   // the entry of that id in the loaded catalog, checked against the checksum it lists
    Q_INVOKABLE void cancelDownload();
    // the review of pack text that is not a file on this computer
    Q_INVOKABLE void reviewPackageText(const QString& text, const QString& label);
    // A pack already installed (the same package id) arrives as an update or as a second copy: "update" replaces the records that pack owns (the person's own
    // and other packs' stay), "copy" keeps both. Sets the choices; nothing is written until Import.
    Q_INVOKABLE void chooseUpdate(const QString& mode);
    QVariantList categories() const;

    // Defines (or redefines) a category from its schema JSON, checked exactly as an imported one is: {ok, id, errors[]}.
    // Nothing is kept unless the whole definition can be used and no category already defined stops working because of it.
    Q_INVOKABLE QVariantMap defineCategory(const QString& schemaJson);
    // the stored definition of a category as JSON text (to edit and define again); empty for an id that is not defined
    Q_INVOKABLE QString categoryJson(const QString& id) const;

    // a new, empty draft for "feat", "spell" or "item"; and a new draft trait (the effect editor's unit)
    Q_INVOKABLE QVariantMap blankDraft(const QString& type) const;
    Q_INVOKABLE QVariantMap blankTrait(const QString& name) const;
    // the draft a saved record is edited from ("" id gives a blank one)
    Q_INVOKABLE QVariantMap draftFor(const QString& type, const QString& id) const;
    // "Start a homebrew copy of this": the same reconstruction draftFor uses for an already-homebrew record with no
    // saved draft (the compiled JSON is all there is to go on either way), but sourced from the official catalog
    // instead of the user's own homebrew store (ItemCatalog::findBrowsable, by ruleset since several record types
    // are stored ruleset-scoped). Never touches or shadows the official record -- the caller still saves the
    // result with an empty existingId, so it lands as a brand new homebrew record.
    Q_INVOKABLE QVariantMap draftFromOfficial(const QString& type, const QString& ruleset, const QString& id) const;
    // compiles without saving: {errors, warnings, effects} (what the built thing would do, in words)
    Q_INVOKABLE QVariantMap preview(const QString& type, const QVariantMap& draft, const QString& existingId) const;
    // compiles, checks and keeps: {ok, id, errors, warnings}; warnings never block
    Q_INVOKABLE QVariantMap save(const QString& type, const QVariantMap& draft, const QString& existingId);
    // deletes one record: {ok, affected} where affected lists the characters and campaigns that can no longer find it (CONTENT-REMOVE-001); none is changed
    Q_INVOKABLE QVariantMap remove(const QString& type, const QString& id);
    // who would stop finding this record if it were deleted: {affected: [{kind, name, items}]}; changes nothing
    Q_INVOKABLE QVariantMap removalPreview(const QString& type, const QString& id) const;
    // applies the draft to a throwaway level 1 character and lists what changes: {ok, errors, warnings, rows, notes}; nothing is saved
    // `level` is the level of that character (1 to 20)
    Q_INVOKABLE QVariantMap test(const QString& type, const QVariantMap& draft, const QString& existingId, int level) const;
    // the classes a subclass can be made for: [{id, name}] from the packs and the library
    Q_INVOKABLE QVariantList parentClasses() const;
    // the lists an option can be made for, each once: [{label: "<class or subclass>: <list>", ids: [the choices that offer it]}]
    Q_INVOKABLE QVariantList optionLists() const;
    // named resources ("Ki", "Rage", ...) the given class's own progression grants, for a subclass feature's
    // spend-from/raise pickers (H06): [{id, label}], empty for an unknown classId
    Q_INVOKABLE QVariantList classResourceChoices(const QString& classId) const;
    // every spell of a ruleset that matches a search (name), for a spell list: [{id, name, level, school}], at most 80
    Q_INVOKABLE QVariantList findAnySpells(const QString& query, const QString& rulesetId) const;
    // the spells a list names, in its order: [{id, name, level, known}] (known: false for an id no installed content has)
    Q_INVOKABLE QVariantList spellInfo(const QStringList& ids, const QString& rulesetId) const;
    // the spell lists the person made for a ruleset: [{id, label}]
    Q_INVOKABLE QVariantList spellLists(const QString& rulesetId) const;
    // the species a subrace can be attached to: [{id, label}], the ruleset's own (empty: all)
    Q_INVOKABLE QVariantList speciesFor(const QString& rulesetId) const;
    // choices a thing asks of the player: a new draft of a kind, what is wrong with one, and the options a kind can offer
    Q_INVOKABLE QVariantMap blankChoice(const QString& kind) const;
    Q_INVOKABLE QStringList choiceErrors(const QVariantMap& draft) const;
    Q_INVOKABLE QVariantList choiceOptions(const QString& kind) const;   // [{id, label, category}]
    Q_INVOKABLE QVariantList choiceCategories(const QString& kind) const;   // [{id, label}]
    // spells whose name contains `query`, for a spell grant: wanted is "cantrip" or "leveled"; at most 8, [{id, name, level, castingTime}]
    Q_INVOKABLE QVariantList findSpells(const QString& query, const QString& rulesetId, const QString& wanted) const;
    // a picture file as the data: URI an item keeps (the phone app's format): cropped to a square, at most 512 px, re-encoded small.
    // {ok, uri, error}; nothing is kept anywhere but in the draft that stores it
    Q_INVOKABLE QVariantMap pictureFrom(const QUrl& file) const;   // {ok, error, iconUri, detailUri} (see PreparedPicture.h)
    // Reads a pack file and opens the review: nothing is saved until confirmImport. importReview then holds
    //   {open, fileName, blocking[], name, version, author, description, rulesets[], issues[], content[{label, names[]}],
    //    dependencies[...], identical[{typeLabel, id, name}], conflicts[{key, typeLabel, id, localName, incomingName, choice}],
    //    total, toSave, charactersInFile}
    // where choice is "keep_local" | "replace" | "copy".
    Q_INVOKABLE void reviewPackage(const QUrl& file);
    Q_INVOKABLE void setImportChoice(const QString& key, const QString& choice);
    Q_INVOKABLE void setImportChoiceForAll(const QString& choice);
    Q_INVOKABLE void cancelImport();
    // the person accepts that the replacements chosen overwrite records characters or campaigns use (their own copies stay as they are)
    Q_INVOKABLE void acknowledgeImportInUse(bool yes);
    // Saves the reviewed package under the chosen resolutions, all or nothing: {ok, message}
    Q_INVOKABLE QVariantMap confirmImport();
    // G20: the dependency closure for a prospective export, for the review step before anything is written --
    // selectedRefs: [{type, id}]. Returns {selected:[{type,id,name}], dependencies:[{type,id,name}],
    // missingSelected:[{type,id}], externalized:[{type,id}], warnings:[string]}
    Q_INVOKABLE QVariantMap packagePlan(const QVariantList& selectedRefs) const;
    // Writes the package for exactly this selection (plus its dependency closure, tagged accordingly in the
    // manifest); returns {ok, error}
    Q_INVOKABLE QVariantMap exportSelectedPackage(const QUrl& file, const QVariantList& selectedRefs, const QString& name, const QString& author,
                                                  const QString& description);

    // ── installed-package inventory (G17) ──
    // [{id, name, version, author, importedAt, itemCount, composition, disabled}], newest import first
    Q_INVOKABLE QVariantList installedPackages() const;
    // removes the records only this package carries, then the registry row, as one step; {ok, removed, kept, affected, error}. `kept` counts the records another
    // installed package carries too. `affected` is what stopped resolving: [{kind, name, items}], read after the change (PACK-MGMT-001, CONTENT-REMOVE-001)
    Q_INVOKABLE QVariantMap removePackage(const QString& packageId);
    // what a change would do, without doing it: `change` is "remove", "disable" or "enable"; {ok, deleted, hidden, restored, kept, affected}
    Q_INVOKABLE QVariantMap packageChangePreview(const QString& packageId, const QString& change) const;
    // switches a package off or on; its records stay stored. {ok, hidden, restored, affected, error}
    Q_INVOKABLE QVariantMap setPackageDisabled(const QString& packageId, bool disabled);
    // checks the package as it stands: [{type, id, name, severity, message}], empty when it is sound
    Q_INVOKABLE QVariantList checkPackage(const QString& packageId) const;

    // ── version history (G18) ──
    // past versions only, not the current content (records already shows that): [{version, savedAt}], newest first
    Q_INVOKABLE QVariantList historyFor(const QString& type, const QString& id) const;
    // re-saves that old version's content as the new current version (archiving what's current now, same as any
    // other save -- not a distinct "revert"); {ok, error}
    Q_INVOKABLE QVariantMap restoreHistoryVersion(const QString& type, const QString& id, int version);

    // a package's review and the registry it reads and writes through (the registry must outlive the review)
    struct Review {
        std::unique_ptr<grimoire::HomebrewStoreRegistry> registry;
        grimoire::AppGenericChecks checks;   // the schemas this package is checked against (kept alive with the review)
        std::unique_ptr<grimoire::ImportReview> review;
    };
    // The review of a package against this device's library, as the Homebrew import makes it (the backup restore uses it too); null, with
    // `why` set, when the library cannot be opened.
    // `ids` names the copies the review makes; it must outlive the review (each view model holds its own)
    // `ownBackup`: the homebrew of a backup being restored, held to no size limit (previewPackage)
    static std::unique_ptr<Review> makeReview(const std::string& packText, grimoire::IdSource& ids, QString* why, bool ownBackup = false);

signals:
    void changed();
    void importReviewChanged();
    void downloadChanged();

private:
    // the library changed: records_, counts_ and total_ are read again when something asks for them. Most view models never do (a page that only looks
    // something up), and reading thousands of records takes a while.
    void reload();
    void load() const;
    // the shared body of draftFor/draftFromOfficial: turns ANY compiled record's JSON into an editable draft,
    // regardless of which store it came from -- the per-type reconstruction never looks at where `j` was found
    QVariantMap draftFromCompiled(const QString& type, const grimoire::OrderedJson& j, const QString& id) const;

    mutable bool stale_ = true;
    mutable QVariantList records_;
    mutable QVariantMap counts_;
    mutable int total_ = 0;
    QString filter_;
    QString message_;
    QStringList problems_;

    void rebuildImportReview();
    QVariantList reviewGroups(const grimoire::PackagePreview& preview, bool dependencies) const;   // the content, or the requirements, by type
    grimoire::RandomIds ids_;   // names the copies an import makes: declared first, so it outlives the review that refers to it
    std::unique_ptr<Review> review_;
    QString reviewFile_;
    QString reviewNote_;   // what the last confirmation said when it did not commit
    QString reviewPictures_;   // the reviewed file's "past 25 MB of pictures" warning, or empty
    QVariantMap importReview_;

    std::unique_ptr<class PackDownloader> downloader_;
    bool downloading_ = false;
    QString downloadMessage_;
    QVariantList catalogEntries_;
    QVariantMap catalogNote_;   // the entry a catalog pack download was for, to check what came against what was listed
    QString downloadPurpose_;   // "pack" | "catalog"
    QString downloadLabel_;
    QString downloadUrl_;
    void downloaded(bool ok, const QString& text, const QString& error, const QString& finalUrl);
    void startDownload(const QString& url, const QString& sha256, const QString& purpose, const QString& label);
};
