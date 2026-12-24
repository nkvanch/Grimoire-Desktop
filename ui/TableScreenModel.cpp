#include "ui/TableScreenModel.h"
#include "ui/LiveSession.h"

#include "core/io/JsonParse.h"
#include "core/ruleset/dnd5e/live/TableView.h"

#include <QJsonDocument>
#include <QJsonObject>

using namespace grimoire;

TableScreenModel::TableScreenModel(QObject* parent) : QObject(parent) {
    connect(&LiveSession::instance(), &LiveSession::published, this, &TableScreenModel::refresh);
}

void TableScreenModel::setOpen(bool open) {
    if (open == open_) return;
    open_ = open;
    emit openChanged();
    refresh();
}

void TableScreenModel::setRules(const QVariantMap& rules) {
    if (rules == rules_) return;
    rules_ = rules;
    emit rulesChanged();
    refresh();
}

void TableScreenModel::refresh() {
    if (!open_) return;
    QVariantMap fight;
    try {
        const Encounter encounter = Encounter::fromJson(parseJson(LiveSession::instance().current().toStdString()));
        const OrderedJson rules = parseJson(QJsonDocument(QJsonObject::fromVariantMap(rules_)).toJson(QJsonDocument::Compact).toStdString());
        const TableView view = tableViewOf(encounter, monsterVisibilityFrom(rules));
        QVariantList rows;
        for (const auto& r : view.rows) {
            rows << QVariantMap{{"name", QString::fromStdString(r.name)},
                                {"hp", QString::fromStdString(r.hp)},
                                {"ac", QString::fromStdString(r.ac)},
                                {"conditions", QString::fromStdString(r.conditions)},
                                {"active", r.active}};
        }
        if (!rows.isEmpty()) fight = {{"round", view.round}, {"rows", rows}};
    } catch (const std::exception&) {   // no fight yet, or one that cannot be read: nothing is shown
    }
    if (fight == fight_) return;
    fight_ = fight;
    emit fightChanged();
}
