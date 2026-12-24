#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// The fight as the table screen shows it: core/ruleset/dnd5e/live/TableView of the fight in progress, worked out again when the fight or the
// rules change, and only while the screen is open.
class TableScreenModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool open READ open WRITE setOpen NOTIFY openChanged)
    // the campaign's rules, or those of the room it runs in: how much of a monster the players may see
    Q_PROPERTY(QVariantMap rules READ rules WRITE setRules NOTIFY rulesChanged)
    // {round, rows: [{name, hp, ac, conditions, active}]}; {} when there is no fight
    Q_PROPERTY(QVariantMap fight READ fight NOTIFY fightChanged)

public:
    explicit TableScreenModel(QObject* parent = nullptr);
    bool open() const { return open_; }
    void setOpen(bool open);
    QVariantMap rules() const { return rules_; }
    void setRules(const QVariantMap& rules);
    QVariantMap fight() const { return fight_; }

signals:
    void openChanged();
    void rulesChanged();
    void fightChanged();

private:
    void refresh();
    bool open_ = false;
    QVariantMap rules_;
    QVariantMap fight_;
};
