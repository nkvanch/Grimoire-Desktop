#pragma once
#include <QColor>
#include <QObject>
#include <QString>

// The app's own settings that are not about a character or a table (the context property `appSettings`): whether the welcome (D5) has
// been seen, the theme ("light", "dark", or "system" for the computer's own), and the palette trial (a test tool of the private builds): switched on,
// and the website palette picked ("" for Grimoire's own colours). Kept in QSettings beside the others (onboarding/done, theme, paletteTrial/on,
// paletteTrial/pick).
class AppSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool welcomeDone READ welcomeDone WRITE setWelcomeDone NOTIFY changed)
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)
    Q_PROPERTY(bool paletteTrial READ paletteTrial WRITE setPaletteTrial NOTIFY changed)
    Q_PROPERTY(QString palettePick READ palettePick WRITE setPalettePick NOTIFY changed)

public:
    explicit AppSettings(QObject* parent = nullptr) : QObject(parent) {}
    bool welcomeDone() const;
    void setWelcomeDone(bool done);
    QString theme() const;
    void setTheme(const QString& theme);
    bool paletteTrial() const;
    void setPaletteTrial(bool on);
    QString palettePick() const;
    void setPalettePick(const QString& id);
    // a link inside Markdown is drawn in the application palette's link colour, whatever the Text's own linkColor says
    Q_INVOKABLE static void setLinkColour(const QColor& colour);

signals:
    void changed();
};
