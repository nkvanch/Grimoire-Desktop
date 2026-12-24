#pragma once

#include <QObject>
#include <QString>

// What the live play page and the campaigns page share: where the fight in progress is kept, and a signal for when a campaign puts a
// different fight there so the live play page reads it again.
class LiveSession : public QObject {
    Q_OBJECT
public:
    static LiveSession& instance();

    // the file the fight in progress is kept in; empty when this run keeps nothing (GRIMOIRE_ENCOUNTER_FILE=:memory:)
    static QString encounterPath();
    static QString campaignsPath();

    // the fight in progress as JSON, kept up to date by the live play page; what a campaign puts aside
    void publish(const QString& json) {
        current_ = json;
        emit published();
    }
    QString current() const { return current_; }

signals:
    void published();   // the fight in progress changed
    // a campaign made another fight the one in progress; `json` is that fight
    void encounterReplaced(const QString& json);

private:
    LiveSession() = default;
    QString current_;
};
