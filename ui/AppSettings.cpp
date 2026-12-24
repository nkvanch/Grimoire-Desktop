#include "ui/AppSettings.h"

#include <QGuiApplication>
#include <QPalette>
#include <QSettings>

namespace {
QSettings settings() { return QSettings(); }
}   // namespace

bool AppSettings::welcomeDone() const { return settings().value(QStringLiteral("onboarding/done")).toBool(); }

void AppSettings::setWelcomeDone(bool done) {
    if (welcomeDone() == done) return;
    settings().setValue(QStringLiteral("onboarding/done"), done);
    emit changed();
}

QString AppSettings::theme() const {
    const QString kept = settings().value(QStringLiteral("theme")).toString();
    return kept == QStringLiteral("light") || kept == QStringLiteral("dark") ? kept : QStringLiteral("system");
}

void AppSettings::setTheme(const QString& theme) {
    if (this->theme() == theme) return;
    settings().setValue(QStringLiteral("theme"), theme);
    emit changed();
}

bool AppSettings::paletteTrial() const { return settings().value(QStringLiteral("paletteTrial/on")).toBool(); }

void AppSettings::setPaletteTrial(bool on) {
    if (paletteTrial() == on) return;
    settings().setValue(QStringLiteral("paletteTrial/on"), on);
    emit changed();
}

QString AppSettings::palettePick() const { return settings().value(QStringLiteral("paletteTrial/pick")).toString(); }

void AppSettings::setPalettePick(const QString& id) {
    if (palettePick() == id) return;
    settings().setValue(QStringLiteral("paletteTrial/pick"), id);
    emit changed();
}

void AppSettings::setLinkColour(const QColor& colour) {
    QPalette palette = QGuiApplication::palette();
    palette.setColor(QPalette::Link, colour);
    QGuiApplication::setPalette(palette);
}
