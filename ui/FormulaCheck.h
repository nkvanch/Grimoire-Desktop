#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// What is wrong with a formula as it is written, for the editors to say under the field (the rules are the core's: core/ruleset/dnd5e/rules/FormulaScope).
class FormulaCheck : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit FormulaCheck(QObject* parent = nullptr) : QObject(parent) {}

    // "" when the formula is fine or empty; `allowDice` false for a number such as a count of uses
    Q_INVOKABLE QString problem(const QString& text, bool allowDice) const;
    // the same inside an entry of a point-budget choice, where the bare name `points` means the steps bought on that entry
    Q_INVOKABLE QString budgetProblem(const QString& text) const;
    // changing an existing spell or weapon (core/ruleset/dnd5e/rules/RecordOverlay): what can change, and what is wrong with one change ("" when nothing)
    Q_INVOKABLE QVariantList recordProperties(const QString& recordType) const;
    Q_INVOKABLE QString recordChangeProblem(const QVariantMap& change, const QString& recordType) const;
};
