#include "ui/MonsterImport.h"

#include "core/storage/HomebrewLibrary.h"
#include "ui/ContentService.h"
#include "ui/MonsterText.h"
#include "ui/TextFile.h"

#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <exception>

using namespace grimoire;

namespace {

// A line that tells one monster from another: "Large monstrosity, CR 2, armor class 14, 45 hit points, 5 traits and actions".
QString about(const OrderedJson& m) {
    QString size = QString::fromStdString(textMember(m, "size"));
    if (!size.isEmpty()) size[0] = size[0].toUpper();
    const double cr = numberMember(m, "cr");
    const QString rating = cr == 0.125 ? QStringLiteral("1/8") : cr == 0.25 ? QStringLiteral("1/4") : cr == 0.5 ? QStringLiteral("1/2") : QString::number(cr);
    const auto traits = arrayOrEmpty(m, "features").size();
    return QStringLiteral("%1 %2, CR %3, armor class %4, %5 hit points, %6")
        .arg(size, QString::fromStdString(textMember(m, "type")), rating)
        .arg(numberMember(objectOrEmpty(m, "ac"), "value"))
        .arg(numberMember(objectOrEmpty(m, "hp"), "average"))
        .arg(traits == 1 ? QStringLiteral("1 trait") : QStringLiteral("%1 traits and actions").arg(traits));
}

} // namespace

MonsterImport::MonsterImport(QObject* parent) : QObject(parent) {
    next_.setSingleShot(true);
    connect(&next_, &QTimer::timeout, this, &MonsterImport::readOn);
}

MonsterImport::~MonsterImport() = default;

void MonsterImport::read(const QString& text) { look(text, {}); }

void MonsterImport::openFile(const QUrl& file) {
    if (file.fileName().endsWith(QStringLiteral(".pdf"), Qt::CaseInsensitive)) return openPdf(file);
    static const QRegularExpression data(QStringLiteral("\\.(json|grimoire-pack)$"), QRegularExpression::CaseInsensitiveOption);
    const TextFile opened = readTextFile(file, file.fileName().contains(data) ? 25 : 5);
    if (!opened.problem.isEmpty()) return refuse(opened.problem);
    look(opened.text, opened.title);
}

void MonsterImport::openPdf(const QUrl& file) {
    const QFileInfo info(file.toLocalFile());
    QFile in(info.filePath());
    if (!in.open(QIODevice::ReadOnly)) return refuse(QStringLiteral("%1 could not be opened: %2").arg(info.fileName(), in.errorString()));
    try {
        pdf_ = std::make_unique<monstertext::PdfText>(in.readAll());
    } catch (const std::exception& e) {
        return refuse(QString::fromUtf8(e.what()));
    }
    pdfTitle_ = info.completeBaseName();
    readOn();
}

void MonsterImport::readOn() {
    if (!pdf_) return;
    try {
        QElapsedTimer spent;
        spent.start();
        while (pdf_->read() < pdf_->pages() && spent.elapsed() < 50) pdf_->readNext();
        if (pdf_->read() < pdf_->pages()) {
            problem_.clear();
            reading_ = QStringLiteral("Reading page %1 of %2…").arg(pdf_->read() + 1).arg(pdf_->pages());
            emit changed();
            return next_.start();
        }
        const QString text = pdf_->text();
        if (text.trimmed().isEmpty())
            return refuse(QStringLiteral("This PDF holds only pictures of its pages, no text. Copy the text out of the picture first."));
        look(text, pdfTitle_);
    } catch (const std::exception& e) {
        refuse(QString::fromUtf8(e.what()));
    }
}

void MonsterImport::stop() {
    next_.stop();
    pdf_.reset();
    reading_.clear();
    emit changed();
}

void MonsterImport::refuse(const QString& why) {
    problem_ = why;
    stop();
}

void MonsterImport::look(const QString& text, const QString& source) {
    next_.stop();
    pdf_.reset();
    reading_.clear();
    source_ = source;
    const QString start = text.first(std::min<qsizetype>(text.size(), 100)).trimmed();
    isData_ = start.startsWith(QLatin1Char('{')) || start.startsWith(QLatin1Char('['));
    problem_.clear();
    rows_.clear();
    monsters_ = OrderedJson::array();
    std::vector<std::string> taken;
    QSet<QString> own;
    auto& service = ContentService::instance();
    for (const char* ruleset : {"dnd5e-2014", "dnd5e-2024"})
        for (const OrderedJson* m : service.catalog().monstersFor(ruleset)) taken.push_back(textMember(*m, "id"));
    if (auto* library = service.library())
        for (const auto& r : library->list())
            if (r.type == "monster") taken.push_back(r.id), own.insert(QString::fromStdString(r.name).toCaseFolded());
    try {
        for (const auto& f : monstertext::importMonsters(text.toStdString(), taken)) {
            const OrderedJson& m = objectOrEmpty(f, "monster");
            QStringList doubts;
            for (const auto& d : arrayOrEmpty(f, "doubts")) doubts << QString::fromStdString(d.get<std::string>());
            const QString name = QString::fromStdString(textMember(m, "name"));
            rows_ << QVariantMap{{"id", QString::fromStdString(textMember(m, "id"))},
                                 {"name", name},
                                 {"about", about(m)},
                                 {"here", own.contains(name.toCaseFolded())},
                                 {"doubts", doubts}};
            monsters_.push_back(m);
        }
    } catch (const std::exception& e) {
        problem_ = QStringLiteral("This text could not be read: %1").arg(e.what());
    }
    emit changed();
}

QStringList MonsterImport::add(const QStringList& leftOut) {
    QStringList added;
    auto& service = ContentService::instance();
    problem_.clear();
    if (auto* library = service.library()) {
        std::vector<std::pair<std::string, OrderedJson>> records;
        for (OrderedJson m : monsters_) {
            const QString id = QString::fromStdString(textMember(m, "id"));
            if (leftOut.contains(id)) continue;
            if (!source_.isEmpty()) m["origin"] = OrderedJson{{"name", source_.toStdString()}};
            records.emplace_back("monster", std::move(m));
            added << id;
        }
        try {
            library->saveAll(records);
        } catch (const std::exception& e) {
            added.clear();
            problem_ = QStringLiteral("Could not save: %1").arg(e.what());
        }
        service.reloadHomebrew();
        service.announce();
    } else {
        problem_ = QStringLiteral("The homebrew library could not be opened on this computer.");
    }
    emit changed();
    return added;
}
