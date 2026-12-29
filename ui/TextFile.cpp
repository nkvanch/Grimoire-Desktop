#include "ui/TextFile.h"

#include <QFile>
#include <QFileInfo>
#include <QStringDecoder>

TextFile readTextFile(const QUrl& url, int maxMegabytes) {
    const QFileInfo info(url.toLocalFile());
    const auto refused = [&](const QString& why) { return TextFile{{}, {}, {}, why}; };
    QFile in(info.filePath());
    if (!in.open(QIODevice::ReadOnly)) return refused(QStringLiteral("%1 could not be opened: %2").arg(info.fileName(), in.errorString()));
    if (in.size() > qint64{maxMegabytes} * 1024 * 1024)
        return refused(QStringLiteral("%1 is over %2 MB. Split it into smaller files first.").arg(info.fileName()).arg(maxMegabytes));
    const QByteArray bytes = in.readAll();
    QStringDecoder utf8(QStringDecoder::Utf8);
    const QString text = utf8(bytes);
    if (utf8.hasError() || bytes.contains('\0'))
        return refused(QStringLiteral("%1 is not a text file Grimoire can read (it has to be UTF-8).").arg(info.fileName()));
    return {info.completeBaseName(), info.absolutePath(), text, {}};
}
