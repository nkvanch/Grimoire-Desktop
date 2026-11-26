#pragma once
#include <QObject>

// The app's own settings that are not about a character or a table (the context property `appSettings`): for now, whether the welcome (D5) has
// been seen. Kept in QSettings beside the others (onboarding/done).
class AppSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool welcomeDone READ welcomeDone WRITE setWelcomeDone NOTIFY changed)

public:
    explicit AppSettings(QObject* parent = nullptr) : QObject(parent) {}
    bool welcomeDone() const;
    void setWelcomeDone(bool done);

signals:
    void changed();
};
