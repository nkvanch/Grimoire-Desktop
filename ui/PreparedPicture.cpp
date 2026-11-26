#include "ui/PreparedPicture.h"

#include <QBuffer>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QPainter>

#include <algorithm>
#include <optional>

namespace {

QString encode(const QImage& image, const char* format, int quality) {
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    if (!image.save(&buffer, format, quality)) return {};
    return QStringLiteral("data:image/%1;base64,%2").arg(QString::fromLatin1(format).toLower(), QString::fromLatin1(bytes.toBase64()));
}

// PNG when it has transparency, else JPEG 70; over the cap, JPEG again (flattened onto the app's surface colour) at falling quality
std::optional<QString> fitted(const QImage& image, qsizetype cap) {
    const bool transparent = image.hasAlphaChannel();
    QString uri = transparent ? encode(image, "PNG", -1) : encode(image, "JPEG", 70);
    if (!uri.isEmpty() && uri.size() <= cap) return uri;
    QImage flat(image.size(), QImage::Format_RGB32);
    flat.fill(QColor(0x1a, 0x1c, 0x21));   // Theme.surface
    QPainter(&flat).drawImage(0, 0, image);
    for (int quality : {70, 50, 35}) {
        uri = encode(flat, "JPEG", quality);
        if (!uri.isEmpty() && uri.size() <= cap) return uri;
    }
    return std::nullopt;
}

} // namespace

const std::string* pictureStringIn(const grimoire::OrderedJson& record, const char* key) {
    if (!record.is_object() || !record.contains(key) || !record[key].is_string()) return nullptr;
    const std::string& uri = record[key].get_ref<const std::string&>();
    return uri.rfind("data:image/", 0) == 0 ? &uri : nullptr;
}

QString pictureIn(const grimoire::OrderedJson& record, const char* key) {
    const std::string* uri = pictureStringIn(record, key);
    return uri ? QString::fromStdString(*uri) : QString();
}

PreparedPicture preparePicture(const QString& path) {
    PreparedPicture out;
    const QFileInfo info(path);
    if (!info.exists() || !info.isFile()) {
        out.error = QStringLiteral("That file could not be found.");
        return out;
    }
    // a photo from a phone is a few megabytes; anything far past that is not a picture meant for a record
    if (info.size() > 40LL * 1024 * 1024) {
        out.error = QStringLiteral("That picture is too large (over 40 MB).");
        return out;
    }
    QImageReader reader(path);
    reader.setAutoTransform(true);   // honour the camera's rotation
    // a phone photo of 50 megapixels and more is read at 2048 px: past Qt's allocation limit it would not be read at all, and nothing larger is kept
    if (const QSize full = reader.size(); full.isValid() && std::max(full.width(), full.height()) > 2048)
        reader.setScaledSize(full.scaled(2048, 2048, Qt::KeepAspectRatio));
    QImage image = reader.read();
    if (image.isNull()) {
        out.error = QStringLiteral("That file is not a picture Grimoire can read (PNG, JPEG, GIF, BMP, WebP).");
        return out;
    }
    // an ordinary RGB(A) picture whatever was read (a CMYK print JPEG would otherwise be written back as CMYK, which phones do not show)
    image = image.convertToFormat(image.hasAlphaChannel() ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    // the icon: a square from the middle, as the phone app crops it
    const int side = std::min(image.width(), image.height());
    QImage icon = image.copy((image.width() - side) / 2, (image.height() - side) / 2, side, side);
    if (side > 512) icon = icon.scaled(512, 512, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    // the detail picture: the whole of it, long side at most 1024
    QImage detail = image;
    if (std::max(image.width(), image.height()) > 1024) detail = image.scaled(1024, 1024, Qt::KeepAspectRatio, Qt::SmoothTransformation);

    const auto iconUri = fitted(icon, kIconCapBytes);
    const auto detailUri = fitted(detail, kDetailCapBytes);
    if (!iconUri || !detailUri) {
        out.error = QStringLiteral("That picture is too detailed to keep small enough. Try a simpler or smaller one.");
        return out;
    }
    out.iconUri = *iconUri;
    out.detailUri = *detailUri;
    out.ok = true;
    return out;
}
