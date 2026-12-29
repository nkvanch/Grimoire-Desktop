#include "ui/RulesetService.h"

#include "core/app/AppRulesets.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "ui/ContentService.h"

#include <QJSEngine>

namespace {

QVariantMap rowOf(const grimoire::RulesetDeclaration& d) {
    return QVariantMap{{"id", QString::fromStdString(d.id)},
                       {"label", QString::fromStdString(d.label)},
                       {"gameId", QString::fromStdString(d.gameId)},
                       {"gameLabel", QString::fromStdString(d.gameLabel)},
                       {"description", QString::fromStdString(d.description)},
                       {"accent", QString::fromStdString(d.accent)},
                       {"playable", d.playable}};
}

} // namespace

RulesetService::RulesetService() : catalog_(grimoire::buildAppRulesetCatalog({})) {}

void RulesetService::setDeclarations(const std::vector<grimoire::OrderedJson>& declarations) {
    std::string key;
    for (const auto& d : declarations) key += d.dump() + "|";
    if (key == declaredKey_) return;
    declaredKey_ = key;
    catalog_ = grimoire::buildAppRulesetCatalog(declarations);
    emit changed();
}

RulesetService& RulesetService::instance() {
    static RulesetService* service = new RulesetService();
    return *service;
}

RulesetService* RulesetService::create(QQmlEngine*, QJSEngine*) {
    RulesetService* service = &instance();
    QJSEngine::setObjectOwnership(service, QJSEngine::CppOwnership);   // the program owns it, not the QML engine
    return service;
}

QVariantList RulesetService::all() const {
    QVariantList out;
    for (const auto& d : catalog_.all()) out.push_back(rowOf(d));
    return out;
}

QString RulesetService::defaultId() const {
    for (const auto& d : catalog_.all()) {
        if (d.playable) return QString::fromStdString(d.id);
    }
    return QString();
}

QVariantList RulesetService::playable() const {
    QVariantList out;
    for (const auto& d : catalog_.all()) {
        if (d.playable) out.push_back(rowOf(d));
    }
    return out;
}

QVariantList RulesetService::games() const {
    QVariantList out;
    for (const auto& [id, label] : catalog_.games()) out.push_back(QVariantMap{{"id", QString::fromStdString(id)}, {"label", QString::fromStdString(label)}});
    return out;
}

QVariantMap RulesetService::get(const QString& rulesetId) const {
    const auto* d = catalog_.find(rulesetId.toStdString());
    return d ? rowOf(*d) : QVariantMap();
}

QString RulesetService::term(const QString& rulesetId, const QString& key, const QString& fallback) const {
    const auto* d = catalog_.find(rulesetId.toStdString());
    if (!d) return fallback;
    return QString::fromStdString(d->term(key.toStdString(), fallback.toStdString()));
}

QVariantList RulesetService::creationStages(const QString& rulesetId) const {
    QVariantList out;
    const auto* d = catalog_.find(rulesetId.toStdString());
    if (!d) return out;
    for (const auto& s : d->creationStages) {
        QVariantMap when;
        for (const auto& [rule, line] : s.introWhen) when.insert(QString::fromStdString(rule), QString::fromStdString(line));
        out.push_back(QVariantMap{{"id", QString::fromStdString(s.id)},
                                  {"label", QString::fromStdString(s.label)},
                                  {"group", QString::fromStdString(s.group)},
                                  {"accent", QString::fromStdString(s.accent)},
                                  {"title", QString::fromStdString(s.title)},
                                  {"intro", QString::fromStdString(s.intro)},
                                  {"when", QString::fromStdString(s.when)},
                                  {"introWhen", when}});
    }
    return out;
}

const grimoire::RulesetDeclaration* RulesetService::declarationOrDefault(const QString& rulesetId) const {
    if (const auto* d = catalog_.find(rulesetId.toStdString())) return d;
    return catalog_.find(defaultId().toStdString());
}

QStringList RulesetService::abilities(const QString& rulesetId) const {
    QStringList out;
    if (const auto* d = declarationOrDefault(rulesetId))
        for (const auto& a : d->abilities) out.push_back(QString::fromStdString(a));
    return out;
}

QVariantList RulesetService::standardArray(const QString& rulesetId) const {
    QVariantList out;
    if (const auto* d = declarationOrDefault(rulesetId))
        for (int v : d->standardArray) out.push_back(v);
    return out;
}

int RulesetService::maxLevel(const QString& rulesetId) const {
    const auto* d = declarationOrDefault(rulesetId);
    return d ? d->maxLevel : 0;
}

QVariantList RulesetService::skills() const {
    QVariantList out;
    for (const auto& s : grimoire::dnd5e::dnd5eVocabulary(ContentService::instance().catalog()).skills) {
        QString label = QString::fromStdString(s.name);
        if (!s.ability.empty()) label += QStringLiteral(" (%1)").arg(QString::fromStdString(s.ability).toUpper());
        out.push_back(QVariantMap{{"id", QString::fromStdString(s.id)}, {"label", label}});
    }
    return out;
}

QString RulesetService::skillLabel(const QString& skillId) const {
    for (const QVariant& row : skills())
        if (row.toMap().value(QStringLiteral("id")).toString() == skillId) return row.toMap().value(QStringLiteral("label")).toString();
    QString words = skillId;   // one nobody described: its id as words
    words.replace('_', ' ');
    return words.left(1).toUpper() + words.mid(1);
}

QString RulesetService::labelOf(const QString& rulesetId) const {
    const auto* d = catalog_.find(rulesetId.toStdString());
    return d ? QString::fromStdString(d->label) : rulesetId;
}
