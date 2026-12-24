#include "ui/CampaignPictures.h"
#include "ui/LiveSession.h"
#include "ui/PreparedPicture.h"

#include <QBuffer>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QRegularExpression>
#include <QSaveFile>

namespace campaignpictures {

namespace {

constexpr int kMaxSide = 2560;
constexpr qsizetype kMaxBytes = 8 * 1024 * 1024;

QString folder() {
    const QString book = LiveSession::campaignsPath();
    return book.isEmpty() ? QString() : QFileInfo(book).absolutePath() + QStringLiteral("/campaign-pictures");
}

bool isPng(const QByteArray& bytes) { return bytes.startsWith("\x89PNG"); }
bool isJpeg(const QByteArray& bytes) { return bytes.startsWith("\xFF\xD8\xFF"); }

QString nameFor(const QByteArray& bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex().left(32)) +
           (isPng(bytes) ? QStringLiteral(".png") : QStringLiteral(".jpg"));
}

// The phone app names a picture by an id (its store/campaignPages.ts), so the content can only be checked for being a picture of that kind.
bool isPhonePicture(const QString& name, const QByteArray& bytes) {
    static const QRegularExpression phoneName(QStringLiteral("^pic_[a-z0-9_]+\\.(png|jpg)$"));
    return phoneName.match(name).hasMatch() && (name.endsWith(QStringLiteral(".png")) ? isPng(bytes) : isJpeg(bytes));
}

// "" or why not; a picture already kept under the name stays as it is
QString write(const QString& name, const QByteArray& bytes) {
    const QString dir = folder();
    if (dir.isEmpty()) return QStringLiteral("Nothing is kept in this run.");
    const QString path = dir + QLatin1Char('/') + name;
    if (QFile::exists(path)) return {};
    if (!QDir().mkpath(dir)) return QStringLiteral("The folder for pictures could not be made: %1").arg(dir);
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return out.errorString();
    out.write(bytes);
    return out.commit() ? QString() : out.errorString();
}

}   // namespace

QString keep(const QString& path, QString& error) {
    const QImage image = readPicture(path, kMaxSide, error);
    if (image.isNull()) return {};
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!(image.hasAlphaChannel() ? image.save(&buffer, "PNG") : image.save(&buffer, "JPEG", 85)) || bytes.size() > kMaxBytes) {
        error = QStringLiteral("That picture is too detailed to keep small enough. Try a simpler or smaller one.");
        return {};
    }
    const QString name = nameFor(bytes);
    error = write(name, bytes);
    return error.isEmpty() ? name : QString();
}

QString pathOf(const QString& name) {
    const QString dir = folder();
    // the name comes from the campaigns file, which can come from someone else's backup: only a file of this folder
    if (dir.isEmpty() || name.isEmpty() || QFileInfo(name).fileName() != name) return {};
    const QString path = dir + QLatin1Char('/') + name;
    return QFileInfo(path).isFile() ? path : QString();
}

void forget(const QString& name) {
    if (const QString path = pathOf(name); !path.isEmpty()) QFile::remove(path);
}

grimoire::OrderedJson toJson(const QStringList& names) {
    grimoire::OrderedJson out = grimoire::OrderedJson::object();
    for (const QString& name : names) {
        QFile in(pathOf(name));
        if (!in.fileName().isEmpty() && in.open(QIODevice::ReadOnly)) out[name.toStdString()] = in.readAll().toBase64().toStdString();
    }
    return out;
}

void restore(const grimoire::OrderedJson& pictures) {
    if (!pictures.is_object()) return;
    for (const auto& [key, value] : pictures.items()) {
        if (!value.is_string()) continue;
        const QByteArray bytes = QByteArray::fromBase64(QByteArray::fromStdString(value.get<std::string>()));
        const QString name = QString::fromStdString(key);
        if (bytes.size() <= kMaxBytes && (nameFor(bytes) == name || isPhonePicture(name, bytes))) write(name, bytes);
    }
}

}   // namespace campaignpictures
