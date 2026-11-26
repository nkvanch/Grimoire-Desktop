#include "ui/FormulaCheck.h"

#include "core/ruleset/dnd5e/rules/FormulaScope.h"
#include "core/ruleset/dnd5e/rules/RecordOverlay.h"

QVariantList FormulaCheck::recordProperties(const QString& recordType) const {
    QVariantList out;
    for (const auto& r : grimoire::recordChangeVocabulary(recordType.toStdString())) {
        QStringList ops;
        for (const auto& o : r["ops"]) ops << QString::fromStdString(o.get<std::string>());
        out.push_back(QVariantMap{{"id", QString::fromStdString(r["property"].get<std::string>())},
                                  {"label", QString::fromStdString(r["property"].get<std::string>())},
                                  {"ops", ops}});
    }
    return out;
}

QString FormulaCheck::recordChangeProblem(const QVariantMap& change, const QString& recordType) const {
    grimoire::OrderedJson c = grimoire::OrderedJson::object();
    c["property"] = change.value("property").toString().toStdString();
    c["op"] = change.value("op").toString().toStdString();
    c["value"] = change.value("value").toString().toStdString();
    const auto problems = grimoire::recordChangeProblems(c, recordType.toStdString());
    return problems.empty() ? QString() : QString::fromStdString(problems.front());
}

QString FormulaCheck::budgetProblem(const QString& text) const { return QString::fromStdString(grimoire::checkFormulaText(text.toStdString(), false, true)); }

QString FormulaCheck::problem(const QString& text, bool allowDice) const {
    return QString::fromStdString(grimoire::checkFormulaText(text.toStdString(), allowDice));
}
