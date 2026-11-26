#include "ui/AppSettings.h"

#include <QSettings>

namespace {
QSettings settings() { return QSettings(QStringLiteral("Grimoire"), QStringLiteral("Grimoire")); }
}   // namespace

bool AppSettings::welcomeDone() const { return settings().value(QStringLiteral("onboarding/done")).toBool(); }

void AppSettings::setWelcomeDone(bool done) {
    if (welcomeDone() == done) return;
    settings().setValue(QStringLiteral("onboarding/done"), done);
    emit changed();
}
