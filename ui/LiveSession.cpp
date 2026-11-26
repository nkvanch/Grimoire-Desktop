#include "ui/LiveSession.h"

#include <QDir>
#include <QStandardPaths>

LiveSession& LiveSession::instance() {
    static LiveSession session;
    return session;
}

QString LiveSession::encounterPath() {
    const QString override = qEnvironmentVariable("GRIMOIRE_ENCOUNTER_FILE");
    if (override == QStringLiteral(":memory:")) return {};
    if (!override.isEmpty()) return override;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/encounter.json");
}

QString LiveSession::campaignsPath() {
    const QString override = qEnvironmentVariable("GRIMOIRE_CAMPAIGNS_FILE");
    if (override == QStringLiteral(":memory:")) return {};
    if (!override.isEmpty()) return override;
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QStringLiteral("/campaigns.json");
}
