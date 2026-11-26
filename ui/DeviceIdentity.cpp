#include "ui/DeviceIdentity.h"

#include <QSettings>
#include <QUuid>

namespace deviceidentity {

namespace {
QSettings& settings() {
    static QSettings s(QStringLiteral("Grimoire"), QStringLiteral("Grimoire"));
    return s;
}
}   // namespace

QString deviceId() {
    QString id = settings().value(QStringLiteral("session/peerId")).toString();
    if (id.isEmpty()) {
        id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        settings().setValue(QStringLiteral("session/peerId"), id);
    }
    return id;
}

grimoire::sealed::KeyPair keyPair() {
    const auto kept = grimoire::sealed::key32FromBase64(settings().value(QStringLiteral("session/deviceSecret")).toString().toStdString());
    if (kept) return grimoire::sealed::keyPairFromSecret(*kept);
    grimoire::sealed::KeyPair fresh = grimoire::sealed::freshKeyPair();
    settings().setValue(QStringLiteral("session/deviceSecret"),
                        QString::fromStdString(grimoire::sealed::base64Encode(fresh.secret.data(), fresh.secret.size())));
    return fresh;
}

QString publicKeyText() {
    const grimoire::sealed::KeyPair pair = keyPair();
    return QString::fromStdString(grimoire::sealed::base64Encode(pair.publicKey.data(), pair.publicKey.size()));
}

}   // namespace deviceidentity
