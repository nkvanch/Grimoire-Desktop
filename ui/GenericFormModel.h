#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include "core/schema/FormDocument.h"

#include <memory>
#include <optional>

// The record a generic form is editing, seen from QML. It holds nothing of its own: the record, the schema and the rules are the
// core's (FormDocument over the application's SchemaBundle); this turns them into properties and calls a form can bind to. Nothing
// here knows what any category is.
//
// A form reads through textAt/boolAt/countAt/... with a path ("health.hitDie", "skills[2].skill"), which are the paths validation
// reports. Bind with `form.revision` in the expression so the binding is re-evaluated after every edit.
class GenericFormModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool open READ isOpen NOTIFY changed)
    Q_PROPERTY(bool isNew READ isNew NOTIFY changed)
    Q_PROPERTY(QString schemaId READ schemaId NOTIFY changed)
    Q_PROPERTY(QString categoryLabel READ categoryLabel NOTIFY changed)
    Q_PROPERTY(QString recordId READ recordId NOTIFY changed)
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
    // what checking the record says: [{path, message, severity, category}]; errors first. Saving is refused while any is an error.
    Q_PROPERTY(QVariantList issues READ issues NOTIFY changed)
    Q_PROPERTY(int errorCount READ errorCount NOTIFY changed)
    // members of the record the schema does not list: kept exactly, never shown or interpreted
    Q_PROPERTY(int extraCount READ extraCount NOTIFY changed)
    Q_PROPERTY(QStringList choiceIds READ choiceIds NOTIFY changed)
    // the view the form is drawn in: "basic" (the default), "advanced" or "expert" (ADR-008). It only decides which fields are drawn; the record, its checks
    // and what a save accepts are the same in every view, and changing it never changes a value.
    Q_PROPERTY(QString view READ view WRITE setView NOTIFY changed)
    // the fields this view does not draw but that hold something other than a blank value, so the form can say hidden settings are in use
    Q_PROPERTY(QStringList hiddenInUse READ hiddenInUse NOTIFY changed)
    // how many of the checks' errors are about fields this view does not draw
    Q_PROPERTY(int hiddenProblemCount READ hiddenProblemCount NOTIFY changed)

public:
    explicit GenericFormModel(QObject* parent = nullptr);
    ~GenericFormModel() override;

    bool isOpen() const { return static_cast<bool>(doc_); }
    bool isNew() const { return isNew_; }
    QString schemaId() const;
    QString categoryLabel() const;
    QString recordId() const;
    int revision() const { return revision_; }
    bool dirty() const { return dirty_; }
    QVariantList issues() const { return issues_; }
    int errorCount() const { return errorCount_; }
    int extraCount() const;
    QString view() const { return view_; }
    void setView(const QString& view);
    QStringList hiddenInUse() const;
    int hiddenProblemCount() const { return hiddenProblems_; }
    // whether a field (as fieldsOf describes it) is drawn in the current view
    Q_INVOKABLE bool shown(const QVariantMap& field) const;
    QStringList choiceIds() const;

    // ---- opening and closing ----
    // A new blank record of a category ({ok, error}); the id is typed in by the person (setRecordId) before saving.
    Q_INVOKABLE QVariantMap startNew(const QString& schemaId);
    // A saved record, as it is stored ({ok, error}). A category that is no longer defined cannot be opened.
    Q_INVOKABLE QVariantMap openRecord(const QString& schemaId, const QString& id);
    Q_INVOKABLE void close();
    Q_INVOKABLE void setRecordId(const QString& id);   // only for a record not yet saved

    // ---- describing (what to draw) ----
    // the fields of a schema: [{id, label, kind, optional, constraints}], constraints exactly as the schema declares them
    Q_INVOKABLE QVariantList fieldsOf(const QString& schemaId) const;
    // the field a path addresses (a list entry and the fixed side of a fixed-or-choice included); {} if it is not part of the form
    Q_INVOKABLE QVariantMap fieldAt(const QString& path) const;

    // ---- reading ----
    Q_INVOKABLE bool hasAt(const QString& path) const;
    Q_INVOKABLE QString textAt(const QString& path) const;   // what a person edits in a text or number field
    Q_INVOKABLE bool boolAt(const QString& path) const;
    Q_INVOKABLE int countAt(const QString& path) const;
    Q_INVOKABLE QString rawJsonAt(const QString& path) const;   // any value as pretty JSON
    Q_INVOKABLE QString pendingTextAt(const QString& path) const;   // typed into a number field and not understood
    Q_INVOKABLE QVariant valueAt(const QString& path) const;   // any value, for choosing among options
    Q_INVOKABLE QStringList messagesAt(const QString& path) const;   // issues that are about exactly this field
    Q_INVOKABLE int problemsUnder(const QString& path) const;   // error issues at this path or anywhere inside it

    // ---- writing; each returns "" when it worked, else why not (the record is then as it was) ----
    Q_INVOKABLE QString setText(const QString& path, const QString& text);
    Q_INVOKABLE QString setBool(const QString& path, bool value);
    Q_INVOKABLE QString setNumber(const QString& path, const QString& text);
    Q_INVOKABLE QString setVariant(const QString& path, const QVariant& value);   // an option picked from a list
    Q_INVOKABLE QString setRaw(const QString& path, const QString& json);
    Q_INVOKABLE QString addAt(const QString& path);   // an absent member
    Q_INVOKABLE QString appendAt(const QString& path);   // a blank entry at the end of a list
    Q_INVOKABLE QString removeAt(const QString& path);   // an optional member, or a list entry
    Q_INVOKABLE QString moveAt(const QString& listPath, int from, int to);
    // fixed-or-choice: write the fixed side with a blank value, or the choice side pointing at `choiceId` (may be empty)
    Q_INVOKABLE QString useFixed(const QString& path);
    Q_INVOKABLE QString useChoice(const QString& path, const QString& choiceId);

    // Checks the record the way an import does and keeps it in the library under its category: {ok, errors[], id}.
    Q_INVOKABLE QVariantMap save();

signals:
    void changed();
    // a record was kept; lists elsewhere in the window should reload
    void saved(const QString& schemaId, const QString& id);

private:
    QString finish(const grimoire::Result<void>& result);
    void touch(bool dirty = true);

    std::unique_ptr<grimoire::FormDocument> doc_;
    bool isNew_ = false;
    bool dirty_ = false;
    int revision_ = 0;
    int errorCount_ = 0;
    QString view_ = QStringLiteral("basic");
    int hiddenProblems_ = 0;
    QVariantList issues_;
};
