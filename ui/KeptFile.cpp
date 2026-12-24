#include "ui/KeptFile.h"

#include <QFile>
#include <QSaveFile>

QString keptfile::write(const QString& path, const std::string& text) {
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return out.errorString();
    out.write(QByteArray::fromStdString(text));   // a write that fails makes commit() fail
    return out.commit() ? QString() : out.errorString();
}

QString keptfile::putAside(const QString& path) {
    const QString aside = path + QStringLiteral(".damaged");
    QFile::remove(aside);
    QFile::rename(path, aside);
    return aside;
}
