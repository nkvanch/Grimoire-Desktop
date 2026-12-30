#include "ui/LibraryViewModel.h"
#include "core/io/JsonMembers.h"

#include "ui/ContentService.h"
#include "ui/PreparedPicture.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/rules/AbilityBonuses.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"

#include <QSet>
#include <QSettings>
#include <QStringList>

#include <algorithm>
#include <cmath>

using namespace grimoire;

namespace {

QString str(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return {};
    auto it = o.find(key);
    return it != o.end() && it->is_string() ? QString::fromStdString(it->get<std::string>()) : QString();
}

double num(const OrderedJson& o, const char* key, double fallback = 0) {
    if (!o.is_object()) return fallback;
    auto it = o.find(key);
    return it != o.end() && it->is_number() ? it->get<double>() : fallback;
}

QString capitalised(QString s) {
    if (!s.isEmpty()) s[0] = s[0].toUpper();
    return s;
}

QString crText(double cr) {
    if (cr == 0.125) return QStringLiteral("1/8");
    if (cr == 0.25) return QStringLiteral("1/4");
    if (cr == 0.5) return QStringLiteral("1/2");
    return QString::number(static_cast<long long>(cr));
}

QString signedText(int n) { return (n >= 0 ? QStringLiteral("+") : QString()) + QString::number(n); }
QString modifierText(int score) { return signedText(abilityModifier(score)); }   // core owns the formula

QString rulesetSource(const QString& ruleset) { return ruleset == QStringLiteral("dnd5e-2024") ? QStringLiteral("SRD 5.2.1") : QStringLiteral("SRD 5.1"); }

// the catalog kind the homebrew overlay files a category under
QString homebrewType(const QString& category) {
    if (category == QStringLiteral("spells")) return QStringLiteral("spell");
    if (category == QStringLiteral("items")) return QStringLiteral("item");
    if (category == QStringLiteral("monsters")) return QStringLiteral("monster");
    if (category == QStringLiteral("feats")) return QStringLiteral("feat");
    if (category == QStringLiteral("races")) return QStringLiteral("race");
    if (category == QStringLiteral("subraces")) return QStringLiteral("subrace");
    if (category == QStringLiteral("classes")) return QStringLiteral("class");
    if (category == QStringLiteral("subclasses")) return QStringLiteral("subclass");
    if (category == QStringLiteral("backgrounds")) return QStringLiteral("background");
    return QStringLiteral("condition");
}

// where an entry comes from: the person's own, the SRD, or the pack that brought it, by its name
QString sourceOf(const ItemCatalog& catalog, const QString& category, const std::string& id, const QString& ruleset) {
    const std::string type = homebrewType(category).toStdString();
    if (catalog.isHomebrew(type, id)) return QStringLiteral("Homebrew");
    const auto* pack = catalog.packOf(type, id, ruleset.toStdString());
    const bool srd = !pack || pack->name.empty() || pack->id == "grimoire.srd.5.1" || pack->id == "grimoire.srd.5.2.1";
    return srd ? rulesetSource(ruleset) : QString::fromStdString(pack->name);
}

QString categoryLabel(const QString& category) {
    if (category == QStringLiteral("spells")) return QStringLiteral("Spells");
    if (category == QStringLiteral("items")) return QStringLiteral("Items");
    if (category == QStringLiteral("monsters")) return QStringLiteral("Monsters");
    if (category == QStringLiteral("feats")) return QStringLiteral("Feats");
    if (category == QStringLiteral("races")) return QStringLiteral("Species");
    if (category == QStringLiteral("subraces")) return QStringLiteral("Subspecies");
    if (category == QStringLiteral("classes")) return QStringLiteral("Classes");
    if (category == QStringLiteral("subclasses")) return QStringLiteral("Subclasses");
    if (category == QStringLiteral("backgrounds")) return QStringLiteral("Backgrounds");
    if (category == QStringLiteral("conditions")) return QStringLiteral("Conditions");
    return QStringLiteral("Rules");
}

// G15: every subclass of every class, and every subrace of every race -- the catalog only offers these per-parent
// (subclassesOf(classId), subracesOf(raceId)), same aggregation BuilderPage's own pickers already do per-parent
std::vector<const OrderedJson*> allSubclasses(const ItemCatalog& catalog, const std::string& ruleset) {
    std::vector<const OrderedJson*> out;
    for (const OrderedJson* cls : catalog.classesFor(ruleset)) {
        for (const OrderedJson* sc : catalog.subclassesOf(textMember(*cls, "id"))) out.push_back(sc);
    }
    return out;
}

std::vector<const OrderedJson*> allSubraces(const ItemCatalog& catalog, const std::string& ruleset) {
    std::vector<const OrderedJson*> out;
    for (const OrderedJson* race : catalog.recordsFor("race", ruleset)) {
        for (const OrderedJson* sr : catalog.subracesOf(textMember(*race, "id"))) out.push_back(sr);
    }
    return out;
}

std::vector<const OrderedJson*> listFor(const ItemCatalog& catalog, const QString& category, const QString& ruleset) {
    const std::string r = ruleset.toStdString();
    std::vector<const OrderedJson*> out;
    if (category == QStringLiteral("spells")) {
        out = catalog.spellsFor(r);
    } else if (category == QStringLiteral("items")) {
        out = catalog.itemsFor(r);
    } else if (category == QStringLiteral("monsters")) {
        out = catalog.monstersFor(r);
    } else if (category == QStringLiteral("feats")) {
        out = catalog.featsFor(r);
    } else if (category == QStringLiteral("races")) {
        out = catalog.recordsFor("race", r);
    } else if (category == QStringLiteral("subraces")) {
        out = allSubraces(catalog, r);
    } else if (category == QStringLiteral("classes")) {
        out = catalog.classesFor(r);
    } else if (category == QStringLiteral("subclasses")) {
        out = allSubclasses(catalog, r);
    } else if (category == QStringLiteral("backgrounds")) {
        out = catalog.recordsFor("background", r);
    } else if (category == QStringLiteral("conditions")) {
        out = catalog.conditionsFor(r);
    } else {
        // rules: what is left once conditions have a category of their own (the weapon masteries)
        out = catalog.masteryFor(r);
    }
    return out;
}

// favorites (G16 slice): a device-wide "category:id" set, the same QSettings mechanism CharacterViewModel's own
// hpMode device default already uses -- this is a UI preference, not game data, so it does not need undo/redo,
// per-character storage, or a new SQLite table
QStringList loadFavorites() { return QSettings().value(QStringLiteral("favorites")).toStringList(); }

void saveFavorites(const QStringList& favorites) { QSettings().setValue(QStringLiteral("favorites"), favorites); }

QSet<QString> favoritesSet() {
    const QStringList list = loadFavorites();
    return QSet<QString>(list.begin(), list.end());
}

bool isMastery(const OrderedJson& record) { return record.is_object() && textMember(record, "kind") == "weapon mastery"; }

QString itemKind(const OrderedJson& item, const ItemCatalog& catalog) {
    const ItemEntry entry = itemEntryOf(item);
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(catalog);   // a pack's armor and weapon types too
    if (isShield(entry)) return QStringLiteral("Shield");
    switch (armorWeightOf(entry, &vocabulary)) {
    case ArmorWeight::Light: return QStringLiteral("Light armor");
    case ArmorWeight::Medium: return QStringLiteral("Medium armor");
    case ArmorWeight::Heavy: return QStringLiteral("Heavy armor");
    default: break;
    }
    if (isOpenWeapon(entry, &vocabulary)) return QStringLiteral("Weapon");
    if (isWeapon(entry, &vocabulary)) return isMartialWeapon(entry, &vocabulary) ? QStringLiteral("Martial weapon") : QStringLiteral("Simple weapon");
    return QStringLiteral("Gear");
}

QVariantMap fact(const QString& label, const QString& value) {
    QVariantMap m;
    m["label"] = label;
    m["value"] = value;
    return m;
}

QVariantMap section(const QString& heading, const QString& text) {
    QVariantMap m;
    m["heading"] = heading;
    m["text"] = text;
    return m;
}

QStringList stringsOf(const OrderedJson& list) {
    QStringList out;
    if (!list.is_array()) return out;
    for (const auto& v : list) {
        if (v.is_string()) out << QString::fromStdString(v.get<std::string>());
    }
    return out;
}

QString nameLower(const OrderedJson* r) { return str(*r, "name").toLower(); }

// spells by level, monsters by challenge, the rest by name
void sortForBrowsing(std::vector<const OrderedJson*>& list, const QString& category) {
    if (category == QStringLiteral("spells")) {
        std::stable_sort(list.begin(), list.end(), [](const OrderedJson* a, const OrderedJson* b) {
            const double la = num(*a, "level"), lb = num(*b, "level");
            return la != lb ? la < lb : nameLower(a) < nameLower(b);
        });
    } else if (category == QStringLiteral("monsters")) {
        std::stable_sort(list.begin(), list.end(), [](const OrderedJson* a, const OrderedJson* b) {
            const double ca = num(*a, "cr"), cb = num(*b, "cr");
            return ca != cb ? ca < cb : nameLower(a) < nameLower(b);
        });
    } else {
        std::stable_sort(list.begin(), list.end(), [](const OrderedJson* a, const OrderedJson* b) { return nameLower(a) < nameLower(b); });
    }
}

// one line of a list
QVariantMap rowOf(const ItemCatalog& catalog, const QString& category, const QString& ruleset, const OrderedJson& r, const QSet<QString>& favorites) {
    QVariantMap row;
    const std::string id = textMember(r, "id");
    row["id"] = QString::fromStdString(id);
    row["name"] = str(r, "name");
    row["category"] = category;
    row["imageUri"] = pictureIn(r, "imageUri");
    QString a, b, c;
    if (category == QStringLiteral("spells")) {
        const int level = static_cast<int>(num(r, "level"));
        a = level == 0 ? QStringLiteral("C") : QString::number(level);
        b = str(r, "school");
        c = str(r, "castingTime");
    } else if (category == QStringLiteral("items")) {
        a = itemKind(r, catalog);
        b = str(r, "cost");
        const double w = num(r, "weight");
        c = w > 0 ? QString::number(w) + QStringLiteral(" lb") : QString();
    } else if (category == QStringLiteral("monsters")) {
        a = QStringLiteral("CR ") + crText(num(r, "cr"));
        b = capitalised(str(r, "size")) + QLatin1Char(' ') + str(r, "type");
        const OrderedJson* ac = r.contains("ac") ? &r["ac"] : nullptr;
        const OrderedJson* hp = r.contains("hp") ? &r["hp"] : nullptr;
        c = QStringLiteral("AC %1, %2 HP")
                .arg(ac && ac->is_object() ? static_cast<int>(num(*ac, "value")) : 0)
                .arg(hp && hp->is_object() ? static_cast<int>(num(*hp, "average")) : 0);
    } else if (category == QStringLiteral("feats")) {
        a = r.contains("category") && r["category"].is_string() ? capitalised(str(r, "category")) : QStringLiteral("Feat");
        b = str(r, "prerequisite");
    } else if (category == QStringLiteral("classes")) {
        a = QStringLiteral("d") + QString::number(static_cast<int>(num(r, "hitDie")));
    } else if (category == QStringLiteral("subclasses")) {
        const OrderedJson* parent = catalog.findClass(textMember(r, "classId"));
        a = parent ? str(*parent, "name") : QString();
    } else if (category == QStringLiteral("subraces")) {
        const std::string parentId = textMember(r, "parentId");
        const OrderedJson* parent = parentId.empty() ? nullptr : catalog.findRecord("race", parentId);
        a = parent ? str(*parent, "name") : QString();
    } else if (category == QStringLiteral("backgrounds")) {
        a = str(r, "originFeat").isEmpty() ? QString() : QStringLiteral("Origin feat");
    } else if (category == QStringLiteral("races")) {
        // nothing distinctive to show in a/b/c -- the name is the whole row
    } else {
        a = isMastery(r) ? QStringLiteral("Mastery") : QStringLiteral("Condition");
    }
    row["a"] = a;
    row["b"] = b;
    row["c"] = c;
    const bool own = catalog.isHomebrew(homebrewType(category).toStdString(), id);
    row["homebrew"] = own;
    row["source"] = sourceOf(catalog, category, id, ruleset);
    row["favorite"] = favorites.contains(category + QLatin1Char(':') + QString::fromStdString(id));
    return row;
}

// a monster's detail: its challenge and kind, armour, hit points and speed, the six abilities, then saving throws, senses, languages, skills and features
void monsterDetail(const OrderedJson& r, QString& chip, QString& subtitle, QVariantList& facts, QVariantList& abilities, QVariantList& sections) {
    chip = QStringLiteral("CR ") + crText(num(r, "cr"));
    subtitle = capitalised(str(r, "size")) + QLatin1Char(' ') + str(r, "type") + QStringLiteral(" · ") + str(r, "alignment");
    if (r.contains("ac") && r["ac"].is_object()) {
        const QString source = str(r["ac"], "source");
        facts << fact(QStringLiteral("Armor class"),
                      QString::number(static_cast<int>(num(r["ac"], "value"))) + (source.isEmpty() ? QString() : QStringLiteral(" (%1)").arg(source)));
    }
    if (r.contains("hp") && r["hp"].is_object()) {
        facts << fact(QStringLiteral("Hit points"), QStringLiteral("%1 (%2)").arg(static_cast<int>(num(r["hp"], "average"))).arg(str(r["hp"], "dice")));
    }
    facts << fact(QStringLiteral("Speed"), QString::number(static_cast<int>(num(r, "speed"))) + QStringLiteral(" ft"));
    if (r.contains("stats") && r["stats"].is_object()) {
        for (const char* ab : {"str", "dex", "con", "int", "wis", "cha"}) {
            const int score = static_cast<int>(num(r["stats"], ab, 10));
            QVariantMap a = fact(QString::fromLatin1(ab).toUpper(), QString::number(score));
            a["note"] = modifierText(score);
            abilities << a;
        }
    }
    QStringList saves;   // the abilities it is trained in; the bonus is worked out, as in the phone app
    const int trained = proficiencyBonusForLevel(static_cast<int>(std::max(1.0, num(r, "cr"))));
    for (const QString& ab : stringsOf(r.contains("savingThrows") ? r["savingThrows"] : OrderedJson::array())) {
        const int score = r.contains("stats") ? static_cast<int>(num(r["stats"], ab.toUtf8().constData(), 10)) : 10;
        saves << ab.toUpper() + QLatin1Char(' ') + signedText(abilityModifier(score) + trained);
    }
    if (!saves.isEmpty()) sections << section(QStringLiteral("Saving throws"), saves.join(QStringLiteral(", ")));
    const QStringList senses = stringsOf(r.contains("senses") ? r["senses"] : OrderedJson::array());
    if (!senses.isEmpty()) sections << section(QStringLiteral("Senses"), senses.join(QStringLiteral(", ")));
    const QStringList languages = stringsOf(r.contains("languages") ? r["languages"] : OrderedJson::array());
    sections << section(QStringLiteral("Languages"), languages.isEmpty() ? QStringLiteral("None") : languages.join(QStringLiteral(", ")));
    if (r.contains("skills") && r["skills"].is_object() && !r["skills"].empty()) {
        QStringList skills;
        for (auto it = r["skills"].begin(); it != r["skills"].end(); ++it) {
            if (!it->is_number()) continue;
            skills << capitalised(QString::fromStdString(it.key()).replace('_', ' ')) + QLatin1Char(' ') + signedText(static_cast<int>(it->get<double>()));
        }
        sections << section(QStringLiteral("Skills"), skills.join(QStringLiteral(", ")));
    }
    if (r.contains("features") && r["features"].is_array()) {
        for (const auto& f : r["features"]) {
            if (!str(f, "description").isEmpty()) sections << section(str(f, "name"), str(f, "description"));
        }
    }
}

// one record, laid out for the detail panel
QVariantMap detailOf(const ItemCatalog& catalog, const QString& category, const QString& ruleset, const OrderedJson& r) {
    QVariantMap out;
    const QString id = str(r, "id");
    // the detail page shows the large picture, else the icon
    out["imageDetailUri"] = pictureIn(r, "imageUri").isEmpty()         ? QString()
                            : pictureIn(r, "imageDetailUri").isEmpty() ? pictureIn(r, "imageUri")
                                                                       : pictureIn(r, "imageDetailUri");   // no icon, no picture
    QVariantList facts, sections, abilities;
    QStringList tags;
    QString chip, subtitle;
    const bool own = catalog.isHomebrew(homebrewType(category).toStdString(), id.toStdString());
    if (!str(r, "description").isEmpty()) sections << section(QString(), str(r, "description"));
    const auto abilityScores = [&] {
        const std::string raised = abilityBonusText(r);
        if (!raised.empty()) facts << fact(QStringLiteral("Ability scores"), QString::fromStdString(raised));
    };

    if (category == QStringLiteral("spells")) {
        const int level = static_cast<int>(num(r, "level"));
        chip = level == 0 ? QStringLiteral("Cantrip") : QStringLiteral("Level %1").arg(level);
        QStringList sub{str(r, "school")};
        if (flagMember(r, "ritual", false)) sub << QStringLiteral("Ritual");
        if (flagMember(r, "concentration", false)) sub << QStringLiteral("Concentration");
        subtitle = sub.join(QStringLiteral(" · "));
        facts << fact(QStringLiteral("Casting time"), str(r, "castingTime")) << fact(QStringLiteral("Range"), str(r, "range"))
              << fact(QStringLiteral("Duration"), str(r, "duration"));
        const QStringList components = stringsOf(r.contains("components") ? r["components"] : OrderedJson::array());
        if (!components.isEmpty()) facts << fact(QStringLiteral("Components"), components.join(QStringLiteral(", ")));
        if (!str(r, "upcast").isEmpty()) sections << section(QStringLiteral("At higher levels"), str(r, "upcast"));
        for (const QString& cls : stringsOf(r.contains("classes") ? r["classes"] : OrderedJson::array())) {
            const OrderedJson* c = catalog.findClass(cls.toStdString());
            tags << (c ? str(*c, "name") : capitalised(cls));
        }
    } else if (category == QStringLiteral("items")) {
        chip = itemKind(r, catalog);
        const QString cost = str(r, "cost");
        if (!cost.isEmpty() && cost != QStringLiteral("-")) facts << fact(QStringLiteral("Cost"), cost);
        const double w = num(r, "weight");
        if (w > 0) facts << fact(QStringLiteral("Weight"), QString::number(w) + QStringLiteral(" lb"));
        if (r.contains("features") && r["features"].is_array()) {
            for (const auto& f : r["features"]) {
                const QString text = str(f, "description");
                if (!text.isEmpty()) sections << section(str(f, "name") == str(r, "name") ? QString() : str(f, "name"), text);
            }
        }
        tags = stringsOf(r.contains("properties") ? r["properties"] : OrderedJson::array());
    } else if (category == QStringLiteral("monsters")) {
        monsterDetail(r, chip, subtitle, facts, abilities, sections);
    } else if (category == QStringLiteral("feats")) {
        if (r.contains("category") && r["category"].is_string()) chip = capitalised(str(r, "category"));
        const QString pre = str(r, "prerequisite");
        subtitle = pre.isEmpty() ? QStringLiteral("No prerequisite") : QStringLiteral("Requires ") + pre;
        const QString source = str(r, "source");
        if (!source.isEmpty() && source != QStringLiteral("Homebrew")) tags << source;
    } else if (category == QStringLiteral("races") || category == QStringLiteral("subraces")) {
        chip = category == QStringLiteral("subraces") ? QStringLiteral("Subspecies") : QStringLiteral("Species");
        if (category == QStringLiteral("subraces")) {
            const std::string parentId = textMember(r, "parentId");
            const OrderedJson* parent = parentId.empty() ? nullptr : catalog.findRecord("race", parentId);
            if (parent) subtitle = QStringLiteral("A variant of ") + str(*parent, "name");
        }
        abilityScores();
        if (r.contains("features") && r["features"].is_array()) {
            for (const auto& f : r["features"]) {
                if (!str(f, "description").isEmpty()) sections << section(str(f, "name"), str(f, "description"));
            }
        }
    } else if (category == QStringLiteral("classes")) {
        chip = QStringLiteral("d") + QString::number(static_cast<int>(num(r, "hitDie"))) + QStringLiteral(" hit die");
        const auto listed = [&](const QString& label, const char* key, bool capitals) {
            if (!r.contains(key)) return;   // a class that does not say
            const QString all = stringsOf(r[key]).join(QStringLiteral(", "));
            facts << fact(label, all.isEmpty() ? QStringLiteral("None") : (capitals ? all.toUpper() : all));
        };
        listed(QStringLiteral("Saving throws"), "savingThrows", true);
        listed(QStringLiteral("Armor"), "armorProfs", false);
        listed(QStringLiteral("Weapons"), "weaponProfs", false);
        sections << section(QString(), QStringLiteral("The level-by-level class progression is shown during character creation and level-up, not here."));
    } else if (category == QStringLiteral("subclasses")) {
        const OrderedJson* parent = catalog.findClass(textMember(r, "classId"));
        chip = QStringLiteral("Subclass");
        if (parent) subtitle = QStringLiteral("A subclass of ") + str(*parent, "name");
        if (r.contains("entries") && r["entries"].is_array()) {
            for (const auto& entry : r["entries"]) {
                if (!entry.contains("grants") || !entry["grants"].is_array()) continue;
                const int level = static_cast<int>(num(entry, "level"));
                for (const auto& grant : entry["grants"]) {
                    if (textMember(grant, "kind") != "feature") continue;
                    const OrderedJson& feature = grant.contains("value") ? grant["value"] : OrderedJson::object();
                    if (!str(feature, "description").isEmpty()) {
                        sections << section(QStringLiteral("Level %1: %2").arg(level).arg(str(feature, "name")), str(feature, "description"));
                    }
                }
            }
        }
    } else if (category == QStringLiteral("backgrounds")) {
        chip = QStringLiteral("Background");
        abilityScores();
        const QStringList tools = stringsOf(r.contains("toolProficiencies") ? r["toolProficiencies"] : OrderedJson::array());
        if (!tools.isEmpty()) facts << fact(QStringLiteral("Tool proficiencies"), tools.join(QStringLiteral(", ")));
        if (!str(r, "originFeat").isEmpty()) facts << fact(QStringLiteral("Origin feat"), capitalised(str(r, "originFeat").replace('_', ' ')));
        if (r.contains("features") && r["features"].is_array()) {
            for (const auto& f : r["features"]) {
                if (!str(f, "description").isEmpty()) sections << section(str(f, "name"), str(f, "description"));
            }
        }
    } else {
        chip = isMastery(r) ? QStringLiteral("Weapon mastery") : QStringLiteral("Condition");
    }

    out["id"] = id;
    out["category"] = category;
    out["ruleset"] = ruleset;
    out["title"] = str(r, "name");
    out["chip"] = chip;
    out["subtitle"] = subtitle;
    out["facts"] = facts;
    out["abilities"] = abilities;
    out["sections"] = sections;
    out["tags"] = tags;
    out["source"] = sourceOf(catalog, category, id.toStdString(), ruleset);
    out["homebrew"] = own;
    out["origin"] = ContentService::originOf(r);
    return out;
}

} // namespace

namespace {
// conditions were once listed under "rules", so a star given then was kept as "rules:<id>": it moves to the conditions' own key, once
void moveConditionFavorites(const ItemCatalog& catalog) {
    QStringList favorites = loadFavorites();
    bool moved = false;
    for (QString& key : favorites) {
        if (!key.startsWith(QStringLiteral("rules:"))) continue;
        const QString id = key.mid(6);
        if (!catalog.findCondition(id.toStdString(), std::string())) continue;
        key = QStringLiteral("conditions:") + id;
        moved = true;
    }
    if (!moved) return;
    favorites.removeDuplicates();
    saveFavorites(favorites);
}
} // namespace

LibraryViewModel::LibraryViewModel(QObject* parent) : QObject(parent) {
    connect(&ContentService::instance(), &ContentService::contentChanged, this, [this] { rebuild(); });
    moveConditionFavorites(ContentService::instance().catalog());
    rebuild();
}

void LibraryViewModel::setCategory(const QString& category) {
    if (category_ == category) return;
    category_ = category;
    rebuild();
}

void LibraryViewModel::setRuleset(const QString& ruleset) {
    if (ruleset_ == ruleset) return;
    ruleset_ = ruleset;
    rebuild();
}

void LibraryViewModel::setQuery(const QString& query) {
    if (query_ == query) return;
    query_ = query;
    rebuild();
}

void LibraryViewModel::rebuild() {
    const ItemCatalog& catalog = ContentService::instance().catalog();
    emptyCategories_.clear();
    for (const char* c : {"spells", "items", "monsters", "feats", "conditions", "rules", "races", "subraces", "classes", "subclasses", "backgrounds"}) {
        if (listFor(catalog, QString::fromLatin1(c), ruleset_).empty()) emptyCategories_ << QString::fromLatin1(c);
    }
    std::vector<const OrderedJson*> list = listFor(catalog, category_, ruleset_);
    total_ = static_cast<int>(list.size());
    sortForBrowsing(list, category_);

    const QString needle = query_.trimmed().toLower();
    const QSet<QString> favorites = favoritesSet();   // needed for every row's star display, not just when filtering
    rows_.clear();
    for (const OrderedJson* r : list) {
        if (!needle.isEmpty() && !str(*r, "name").toLower().contains(needle)) continue;
        if (favoritesOnly_ && !favorites.contains(category_ + QLatin1Char(':') + str(*r, "id"))) continue;
        if (rows_.size() >= kLimit) break;
        rows_ << rowOf(catalog, category_, ruleset_, *r, favorites);
    }
    emit changed();
}

void LibraryViewModel::setFavoritesOnly(bool value) {
    if (favoritesOnly_ == value) return;
    favoritesOnly_ = value;
    rebuild();
}

bool LibraryViewModel::isFavorite(const QString& category, const QString& id) const { return loadFavorites().contains(category + QLatin1Char(':') + id); }

void LibraryViewModel::toggleFavorite(const QString& category, const QString& id) {
    const QString key = category + QLatin1Char(':') + id;
    QStringList favorites = loadFavorites();
    if (favorites.contains(key)) favorites.removeAll(key);
    else favorites << key;
    saveFavorites(favorites);
    rebuild();   // rows_ carries a `favorite` flag per row, and favoritesOnly may need to drop/add this one
}

QVariantMap LibraryViewModel::detail(const QString& id) const { return detailFor(category_, ruleset_, id); }

QVariantMap LibraryViewModel::detailFor(const QString& category, const QString& ruleset, const QString& id) const {
    const ItemCatalog& catalog = ContentService::instance().catalog();
    for (const OrderedJson* r : listFor(catalog, category, ruleset)) {
        if (str(*r, "id") == id) return detailOf(catalog, category, ruleset, *r);
    }
    return {};
}

QVariantList LibraryViewModel::search(const QString& query, const QString& scope, const QString& ruleset, int perGroup) const {
    const ItemCatalog& catalog = ContentService::instance().catalog();
    const QString needle = query.trimmed().toLower();
    QVariantList groups;
    if (needle.isEmpty()) return groups;
    const QSet<QString> favorites = favoritesSet();
    for (const QString& category : {QStringLiteral("spells"), QStringLiteral("items"), QStringLiteral("monsters"), QStringLiteral("feats"),
                                    QStringLiteral("conditions"), QStringLiteral("rules"), QStringLiteral("races"), QStringLiteral("subraces"),
                                    QStringLiteral("classes"), QStringLiteral("subclasses"), QStringLiteral("backgrounds")}) {
        if (!scope.isEmpty() && scope != category) continue;
        std::vector<const OrderedJson*> hits;
        for (const OrderedJson* r : listFor(catalog, category, ruleset)) {
            if (str(*r, "name").toLower().contains(needle)) hits.push_back(r);
        }
        if (hits.empty()) continue;
        sortForBrowsing(hits, category);
        // a name that starts with what was typed comes before one that only contains it
        std::stable_sort(hits.begin(), hits.end(),
                         [&](const OrderedJson* a, const OrderedJson* b) { return nameLower(a).startsWith(needle) && !nameLower(b).startsWith(needle); });
        QVariantList rows;
        for (const OrderedJson* r : hits) {
            if (rows.size() >= perGroup) break;
            rows << rowOf(catalog, category, ruleset, *r, favorites);
        }
        QVariantMap group;
        group["category"] = category;
        group["label"] = categoryLabel(category);
        group["rows"] = rows;
        group["total"] = static_cast<int>(hits.size());
        groups << group;
    }
    return groups;
}
