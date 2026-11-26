#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

// The library page: what the installed content packs (and the person's own homebrew) hold, as lists to browse and search, and one record
// at a time as the detail panel shows it. Read only; the content is the shared catalog of ContentService.
class LibraryViewModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY changed)   // spells | items | monsters | feats | conditions | rules | races | ...
    Q_PROPERTY(QString ruleset READ ruleset WRITE setRuleset NOTIFY changed)      // dnd5e-2014 | dnd5e-2024
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY changed)
    Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)                         // [{id, name, a, b, c, source, homebrew, favorite}]
    Q_PROPERTY(int total READ total NOTIFY changed)                                // how many there are before the search narrows them
    Q_PROPERTY(int limit READ limit CONSTANT)                                      // the most rows listed at once
    // G16 (favorites slice): a device-wide preference, not game data — see CharacterViewModel's hpMode for the same QSettings pattern
    Q_PROPERTY(bool favoritesOnly READ favoritesOnly WRITE setFavoritesOnly NOTIFY changed)
    Q_PROPERTY(QStringList emptyCategories READ emptyCategories NOTIFY changed)   // the categories with nothing in them for the ruleset (the page hides them)

public:
    explicit LibraryViewModel(QObject* parent = nullptr);

    QString category() const { return category_; }
    QString ruleset() const { return ruleset_; }
    QString query() const { return query_; }
    QVariantList rows() const { return rows_; }
    int total() const { return total_; }
    int limit() const { return kLimit; }
    void setCategory(const QString& category);
    void setRuleset(const QString& ruleset);
    void setQuery(const QString& query);

    // One record for the detail panel: {title, chip, subtitle, facts: [{label, value}], sections: [{heading, text}], tags: [], source}.
    // Empty when the id is not in the current list.
    Q_INVOKABLE QVariantMap detail(const QString& id) const;
    // the same for a record of any list, which is how the quick search shows what it found
    Q_INVOKABLE QVariantMap detailFor(const QString& category, const QString& ruleset, const QString& id) const;
    // the quick search: names containing the query, grouped by kind (scope narrows it to one kind, empty for all), at most perGroup of each:
    // [{category, label, total, rows: [{id, name, category, a, b, c, source, homebrew}]}]
    Q_INVOKABLE QVariantList search(const QString& query, const QString& scope, const QString& ruleset, int perGroup) const;

    bool favoritesOnly() const { return favoritesOnly_; }
    QStringList emptyCategories() const { return emptyCategories_; }
    void setFavoritesOnly(bool value);
    Q_INVOKABLE bool isFavorite(const QString& category, const QString& id) const;
    Q_INVOKABLE void toggleFavorite(const QString& category, const QString& id);

signals:
    void changed();

private:
    void rebuild();

    static constexpr int kLimit = 400;
    QString category_ = QStringLiteral("spells");
    QString ruleset_ = QStringLiteral("dnd5e-2014");
    QString query_;
    QVariantList rows_;
    int total_ = 0;
    QStringList emptyCategories_;
    bool favoritesOnly_ = false;
};
