#include "ui/GenericFormModel.h"
#include "core/io/JsonMembers.h"

#include "ui/ContentService.h"
#include "core/homebrew/GenericPackage.h"
#include "core/io/JsonParse.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QRegularExpression>

#include <algorithm>
#include <set>

using namespace grimoire;

namespace {

QVariant toVariant(const OrderedJson& json) {
    const QByteArray text = "[" + QByteArray::fromStdString(json.dump()) + "]";
    return QJsonDocument::fromJson(text).array().at(0).toVariant();
}

OrderedJson fromVariant(const QVariant& value) {
    const QByteArray text = QJsonDocument(QJsonArray{QJsonValue::fromVariant(value)}).toJson(QJsonDocument::Compact);
    return grimoire::parseJson(text.toStdString()).at(0);
}

QVariantMap fieldMap(const FormField& f) {
    QVariantMap m;
    m["id"] = QString::fromStdString(f.id);
    m["label"] = QString::fromStdString(f.label);
    m["kind"] = QString::fromStdString(f.kind);
    m["optional"] = f.optional;
    m["level"] = QString::fromStdString(f.level);
    m["constraints"] = toVariant(f.constraints);
    return m;
}

const char* severityName(Severity s) { return s == Severity::Error ? "error" : s == Severity::Warning ? "warning" : "info"; }

const char* categoryName(ValidationCategory c) {
    switch (c) {
    case ValidationCategory::Schema: return "schema";
    case ValidationCategory::Structure: return "structure";
    case ValidationCategory::Reference: return "reference";
    case ValidationCategory::Semantic: return "meaning";
    case ValidationCategory::Mechanic: return "mechanic";
    case ValidationCategory::Application: return "application";
    }
    return "";
}

// whether a definition of this schema with this id is in the library (the library files a definition under its schema's id;
// the built-in dnd5e schemas under their record type: dnd5e.class.v2 -> class)
bool definitionInLibrary(const std::string& schemaId, const std::string& id) {
    auto* library = ContentService::instance().library();
    if (!library) return false;
    std::string type = schemaId;
    if (type.rfind("dnd5e.", 0) == 0) {
        type = type.substr(6);
        const size_t dot = type.find('.');
        if (dot != std::string::npos) type = type.substr(0, dot);
    }
    return library->load(type, id).has_value() || ContentService::instance().catalog().packHasRecord(type, id);
}

} // namespace

GenericFormModel::GenericFormModel(QObject* parent) : QObject(parent) {}
GenericFormModel::~GenericFormModel() = default;

QString GenericFormModel::schemaId() const { return doc_ ? QString::fromStdString(doc_->schemaId()) : QString(); }
QString GenericFormModel::categoryLabel() const { return doc_ ? QString::fromStdString(doc_->labelOf(doc_->schemaId())) : QString(); }
QString GenericFormModel::recordId() const { return doc_ && doc_->record().is_object() ? QString::fromStdString(textMember(doc_->record(), "id")) : QString(); }
int GenericFormModel::extraCount() const { return doc_ ? static_cast<int>(doc_->extraMemberCount()) : 0; }
QStringList GenericFormModel::choiceIds() const {
    QStringList out;
    if (doc_)
        for (const auto& id : doc_->choiceIds()) out << QString::fromStdString(id);
    return out;
}

void GenericFormModel::touch(bool dirty) {
    ++revision_;
    if (dirty) dirty_ = true;
    issues_.clear();
    errorCount_ = 0;
    hiddenProblems_ = 0;
    if (doc_) {
        // the top-level fields this view does not draw: a problem in one is still listed, and marked, so a simple view cannot hide that the record is wrong
        std::set<std::string> hidden;
        for (const auto& f : doc_->fieldsOf(doc_->schemaId()))
            if (!shownIn(f, view_.toStdString())) hidden.insert(f.id);
        ValidationReport report = doc_->check(definitionInLibrary);
        std::stable_sort(report.begin(), report.end(), [](const ValidationIssue& a, const ValidationIssue& b) { return a.severity > b.severity; });
        for (const auto& i : report) {
            QVariantMap row;
            row["path"] = QString::fromStdString(i.path);
            row["message"] = QString::fromStdString(i.message);
            row["severity"] = QString::fromUtf8(severityName(i.severity));
            row["category"] = QString::fromUtf8(categoryName(i.category));
            const std::string top = i.path.substr(0, i.path.find_first_of(".["));
            const bool inHidden = hidden.count(top) > 0;
            row["hidden"] = inHidden;
            issues_ << row;
            if (i.severity == Severity::Error) {
                ++errorCount_;
                if (inHidden) ++hiddenProblems_;
            }
        }
    }
    emit changed();
}

QString GenericFormModel::finish(const Result<void>& result) {
    if (result) {
        touch();
        return QString();
    }
    // a refused edit may still have left something worth showing (text typed that was not understood)
    touch(false);
    return QString::fromStdString(result.error().message);
}

QVariantMap GenericFormModel::startNew(const QString& schemaId) {
    QVariantMap out;
    out["ok"] = false;
    const auto bundle = ContentService::instance().schemas();
    const SchemaDefinition* schema = bundle->schemas().find(schemaId.toStdString());
    if (!schema || !bundle->isUserSchema(schemaId.toStdString()) || schema->part) {
        out["error"] = QStringLiteral("'%1' is not a category that has been defined.").arg(schemaId);
        return out;
    }
    auto blank = FormDocument::blankRecord(*bundle, schemaId.toStdString(), std::string());
    if (!blank) {
        out["error"] = QString::fromStdString(blank.error().message);
        return out;
    }
    doc_ = std::make_unique<FormDocument>(bundle, schemaId.toStdString(), std::move(*blank));
    isNew_ = true;
    dirty_ = false;
    touch(false);
    out["ok"] = true;
    return out;
}

QVariantMap GenericFormModel::openRecord(const QString& schemaId, const QString& id) {
    QVariantMap out;
    out["ok"] = false;
    auto* library = ContentService::instance().library();
    const auto bundle = ContentService::instance().schemas();
    if (!library) {
        out["error"] = QStringLiteral("The homebrew library could not be opened on this computer.");
        return out;
    }
    if (!bundle->isUserSchema(schemaId.toStdString())) {
        out["error"] = QStringLiteral("'%1' is not defined here, so this record cannot be opened as a form. Its data is kept as it is.").arg(schemaId);
        return out;
    }
    const auto record = library->load(schemaId.toStdString(), id.toStdString());
    if (!record) {
        out["error"] = QStringLiteral("There is no such record.");
        return out;
    }
    doc_ = std::make_unique<FormDocument>(bundle, schemaId.toStdString(), record->json);
    isNew_ = false;
    dirty_ = false;
    touch(false);
    out["ok"] = true;
    return out;
}

void GenericFormModel::close() {
    doc_.reset();
    isNew_ = false;
    dirty_ = false;
    touch(false);
}

void GenericFormModel::setRecordId(const QString& id) {
    if (!doc_ || !isNew_) return;
    doc_->setRecordId(id.toStdString());
    touch();
}

void GenericFormModel::setView(const QString& view) {
    const QString wanted = view == QLatin1String("advanced") || view == QLatin1String("expert") ? view : QStringLiteral("basic");
    if (wanted == view_) return;
    view_ = wanted;
    touch(false);   // nothing in the record changed, so the form is not dirty; the marks on the checks are worked out again
}

QStringList GenericFormModel::hiddenInUse() const {
    QStringList out;
    if (doc_)
        for (const auto& id : doc_->hiddenInUse(view_.toStdString())) out << QString::fromStdString(id);
    return out;
}

bool GenericFormModel::shown(const QVariantMap& field) const {
    FormField f;
    f.level = field.value("level", QStringLiteral("basic")).toString().toStdString();
    return shownIn(f, view_.toStdString());
}

QVariantList GenericFormModel::fieldsOf(const QString& schemaId) const {
    QVariantList out;
    if (!doc_) return out;
    for (const auto& f : doc_->fieldsOf(schemaId.toStdString())) out << fieldMap(f);
    return out;
}

QVariantMap GenericFormModel::fieldAt(const QString& path) const {
    if (!doc_) return {};
    const auto f = doc_->fieldAt(path.toStdString());
    return f ? fieldMap(*f) : QVariantMap();
}

bool GenericFormModel::hasAt(const QString& path) const { return doc_ && doc_->at(path.toStdString()) != nullptr; }
QString GenericFormModel::textAt(const QString& path) const { return doc_ ? QString::fromStdString(doc_->textAt(path.toStdString())) : QString(); }
bool GenericFormModel::boolAt(const QString& path) const {
    const OrderedJson* v = doc_ ? doc_->at(path.toStdString()) : nullptr;
    return v && v->is_boolean() && v->get<bool>();
}
int GenericFormModel::countAt(const QString& path) const { return doc_ ? static_cast<int>(doc_->sizeAt(path.toStdString())) : 0; }
QString GenericFormModel::rawJsonAt(const QString& path) const {
    const OrderedJson* v = doc_ ? doc_->at(path.toStdString()) : nullptr;
    return v ? QString::fromStdString(v->dump(2)) : QString();
}
QString GenericFormModel::pendingTextAt(const QString& path) const {
    return doc_ ? QString::fromStdString(doc_->pendingTextAt(path.toStdString())) : QString();
}
QVariant GenericFormModel::valueAt(const QString& path) const {
    const OrderedJson* v = doc_ ? doc_->at(path.toStdString()) : nullptr;
    return v ? toVariant(*v) : QVariant();
}

QStringList GenericFormModel::messagesAt(const QString& path) const {
    QStringList out;
    for (const auto& v : issues_) {
        const QVariantMap row = v.toMap();
        if (row.value("path").toString() == path) out << row.value("message").toString();
    }
    return out;
}

int GenericFormModel::problemsUnder(const QString& path) const {
    int n = 0;
    for (const auto& v : issues_) {
        const QVariantMap row = v.toMap();
        if (row.value("severity").toString() != QStringLiteral("error")) continue;
        const QString p = row.value("path").toString();
        if (p == path || p.startsWith(path + QLatin1Char('.')) || p.startsWith(path + QLatin1Char('['))) ++n;
    }
    return n;
}

QString GenericFormModel::setText(const QString& path, const QString& text) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->set(path.toStdString(), text.toStdString()));
}
QString GenericFormModel::setBool(const QString& path, bool value) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->set(path.toStdString(), value));
}
QString GenericFormModel::setNumber(const QString& path, const QString& text) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->setNumberText(path.toStdString(), text.toStdString()));
}
QString GenericFormModel::setVariant(const QString& path, const QVariant& value) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->set(path.toStdString(), fromVariant(value)));
}
QString GenericFormModel::setRaw(const QString& path, const QString& json) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->setRaw(path.toStdString(), json.toStdString()));
}
QString GenericFormModel::addAt(const QString& path) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->add(path.toStdString()));
}
QString GenericFormModel::appendAt(const QString& path) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->append(path.toStdString()));
}
QString GenericFormModel::removeAt(const QString& path) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    return finish(doc_->erase(path.toStdString()));
}
QString GenericFormModel::moveAt(const QString& listPath, int from, int to) {
    if (!doc_ || from < 0 || to < 0) return QStringLiteral("Nothing to move.");
    return finish(doc_->move(listPath.toStdString(), static_cast<size_t>(from), static_cast<size_t>(to)));
}

QString GenericFormModel::useFixed(const QString& path) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    // write it back as a blank of its own kind: the field's kind knows what "blank" means
    const auto field = doc_->fieldAt(path.toStdString());
    if (!field || field->kind != "fixed_or_choice") return QStringLiteral("That is not a fixed-or-choice field.");
    return finish(doc_->reset(path.toStdString()));
}

QString GenericFormModel::useChoice(const QString& path, const QString& choiceId) {
    if (!doc_) return QStringLiteral("Nothing is open.");
    const auto field = doc_->fieldAt(path.toStdString());
    if (!field || field->kind != "fixed_or_choice") return QStringLiteral("That is not a fixed-or-choice field.");
    OrderedJson value = OrderedJson::object();
    value["choiceId"] = choiceId.toStdString();
    return finish(doc_->set(path.toStdString(), std::move(value)));
}

QVariantMap GenericFormModel::save() {
    QVariantMap out;
    out["ok"] = false;
    QStringList errors;
    auto refuse = [&]() {
        out["errors"] = errors;
        return out;
    };
    if (!doc_) {
        errors << QStringLiteral("Nothing is open.");
        return refuse();
    }
    auto* library = ContentService::instance().library();
    if (!library) {
        errors << QStringLiteral("The homebrew library could not be opened on this computer.");
        return refuse();
    }
    const QString id = recordId();
    static const QRegularExpression idShape(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9_.-]{0,63}$"));
    if (!idShape.match(id).hasMatch()) {
        errors << QStringLiteral("The identifier must be 1 to 64 letters, digits, '_', '-' or '.', starting with a letter or digit.");
        return refuse();
    }
    if (isNew_ && library->load(doc_->schemaId(), id.toStdString())) {
        errors << QStringLiteral("There is already a record with the identifier '%1'.").arg(id);
        return refuse();
    }
    touch(false);
    for (const auto& v : issues_) {
        const QVariantMap row = v.toMap();
        if (row.value("severity").toString() != QStringLiteral("error")) continue;
        const QString path = row.value("path").toString();
        errors << (path.isEmpty() ? row.value("message").toString() : path + QStringLiteral(": ") + row.value("message").toString());
    }
    if (!errors.isEmpty()) return refuse();

    try {
        library->save(doc_->schemaId(), doc_->record());
    } catch (const std::exception& e) {
        errors << QStringLiteral("It could not be saved: %1").arg(QString::fromUtf8(e.what()));
        return refuse();
    }
    auto& service = ContentService::instance();
    service.reloadHomebrew();
    isNew_ = false;
    dirty_ = false;
    touch(false);
    service.announce();
    emit saved(QString::fromStdString(doc_->schemaId()), id);
    out["ok"] = true;
    out["id"] = id;
    out["errors"] = QStringList();
    return out;
}
