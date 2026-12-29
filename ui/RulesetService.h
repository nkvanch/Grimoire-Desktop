#pragma once

#include "core/schema/RulesetDeclaration.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

// The rulesets the application knows, as they declare themselves (core/schema/RulesetDeclaration): their names, their words and their creation
// stages. The interface reads these instead of testing a ruleset id (MIG-019, RST-03), so a ruleset added as data shows its own words.
class RulesetService : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Rulesets)
    QML_SINGLETON

public:
    static RulesetService& instance();
    static RulesetService* create(QQmlEngine*, QJSEngine*);

    // [{id, label, gameId, gameLabel, description, accent, playable}], in the order declared
    Q_INVOKABLE QVariantList all() const;
    // the first ruleset a character can be made in: where a new one starts
    Q_INVOKABLE QString defaultId() const;
    // only those a character can be made in
    Q_INVOKABLE QVariantList playable() const;
    // [{id, label}]: the games the rulesets belong to
    Q_INVOKABLE QVariantList games() const;
    Q_INVOKABLE QVariantMap get(const QString& rulesetId) const;
    // the ruleset's word for a concept ("origin", "origins"), or `fallback`
    Q_INVOKABLE QString term(const QString& rulesetId, const QString& key, const QString& fallback = QString()) const;
    // [{id, label, group, accent, title, intro, introWhen: {rule: line}}] in the order a character is created
    Q_INVOKABLE QVariantList creationStages(const QString& rulesetId) const;
    // The game's own facts, as the ruleset declares them (backlog 3/06). A ruleset id that is empty or unknown (an editor that has no ruleset
    // in reach) reads the default ruleset's.
    Q_INVOKABLE QStringList abilities(const QString& rulesetId) const;
    Q_INVOKABLE QVariantList standardArray(const QString& rulesetId) const;
    Q_INVOKABLE int maxLevel(const QString& rulesetId) const;
    // [{id, label}]: every skill the library knows, a pack's included, as it is shown where one is picked: with the ability it is based on, "Stealth (DEX)"
    Q_INVOKABLE QVariantList skills() const;
    Q_INVOKABLE QString skillLabel(const QString& skillId) const;
    // the name to show for a ruleset id, which is the id itself when nothing declares it
    Q_INVOKABLE QString labelOf(const QString& rulesetId) const;

    const grimoire::RulesetCatalog& catalog() const { return catalog_; }

    // The rulesets declared as data (records of type "ruleset" in the library) laid over the ones this build ships; called whenever the library is read.
    // Announces `changed` when the declared ones differ from what was last set.
    void setDeclarations(const std::vector<grimoire::OrderedJson>& declarations);

signals:
    void changed();

private:
    RulesetService();
    const grimoire::RulesetDeclaration* declarationOrDefault(const QString& rulesetId) const;
    grimoire::RulesetCatalog catalog_;
    std::string declaredKey_;   // what the catalog was last built from
};
