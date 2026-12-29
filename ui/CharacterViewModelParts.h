#pragma once
// Private to the CharacterViewModel*.cpp files: the one class is written in several source files, one per subject, and this is what they
// share (the headers they all use and the small helpers used by more than one of them). Nothing else includes it.
#include "ui/CharacterViewModel.h"
#include "core/io/JsonMembers.h"

#include "ui/PreparedPicture.h"
#include "ui/SheetPdf.h"
#include "core/ruleset/dnd5e/rules/CharacterText.h"
#include "core/ruleset/dnd5e/rules/FeatureModes.h"
#include "core/ruleset/dnd5e/rules/Favorites.h"
#include "core/ruleset/dnd5e/rules/ItemCustomize.h"
#include "core/ruleset/dnd5e/rules/CharacterDiagnostics.h"
#include "core/ruleset/dnd5e/rules/HeroicInspiration.h"
#include "core/ruleset/dnd5e/rules/Marks.h"
#include "core/ruleset/dnd5e/rules/ResourceGift.h"
#include "core/ruleset/dnd5e/rules/Summons.h"
#include "core/ruleset/dnd5e/rules/Transformation.h"
#include "core/ruleset/dnd5e/rules/Portrait.h"

#include "ui/ContentService.h"
#include "ui/LiveSession.h"
#include "core/app/CampaignContent.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"

#include "core/io/PackVerifier.h"
#include "core/ruleset/dnd5e/rules/AbilityGeneration.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/HitPointPlaceholder.h"
#include "core/ruleset/dnd5e/rules/ContentRefs.h"
#include "core/ruleset/dnd5e/rules/DefinitionRevisions.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/Dnd5eOperations.h"
#include "core/ruleset/dnd5e/SpellProgression.h"   // the operation revisions a step switches behavior by
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/MulticlassRules.h"
#include "core/ruleset/dnd5e/rules/PreparedSpells.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/ruleset/dnd5e/rules/SpellBrowse.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Infusions.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/CharacterInfo.h"
#include "core/ruleset/dnd5e/rules/ItemCustomize.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/CustomFeatures.h"
#include "core/ruleset/dnd5e/rules/RulesetChange.h"
#include "core/ruleset/dnd5e/rules/Exploration.h"
#include "core/ruleset/dnd5e/rules/Projection.h"
#include "core/ruleset/dnd5e/rules/SampleCharacter.h"
#include "core/ruleset/dnd5e/rules/Simulate.h"
#include "core/ruleset/dnd5e/rules/Background.h"
#include "core/ruleset/dnd5e/rules/ToolsAndLanguages.h"
#include "core/ruleset/dnd5e/rules/Companion.h"
#include "core/ruleset/dnd5e/rules/WeaponMastery.h"
#include "ui/RulesetService.h"
#include "core/ruleset/dnd5e/rules/Overrides.h"
#include "core/ruleset/dnd5e/rules/StateRules.h"
#include "core/ruleset/dnd5e/rules/RequestChanges.h"
#include "core/ruleset/dnd5e/rules/RuleProfiles.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"
#include "core/ruleset/dnd5e/rules/SpellSlots.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QVariantMap>

#include <algorithm>
#include <cmath>

namespace grimoire {
namespace {

// the pictures of what a list offers, from the records themselves (photos plan): a spell or subclass option, a feat
inline void addPicture(OrderedJson& row, const ItemCatalog& catalog, const std::string& type) {
    if (!row.is_object() || !row.contains("id") || !row["id"].is_string()) return;
    if (const OrderedJson* record = catalog.findRecord(type, row["id"].get<std::string>())) {
        if (const std::string* uri = pictureStringIn(*record, "imageUri")) row["imageUri"] = *uri;
    }
}
inline void addOptionPictures(OrderedJson& choices, const ItemCatalog& catalog) {
    if (!choices.is_array()) return;
    for (auto& choice : choices) {
        if (!choice.is_object() || !choice.contains("options") || !choice["options"].is_array()) continue;
        const std::string mode = textMember(choice, "mode");
        if (mode != "spell" && mode != "subclass") continue;
        for (auto& option : choice["options"]) addPicture(option, catalog, mode);
    }
}

inline QString prettify(const std::string& id) {
    QString s = QString::fromStdString(id);
    s.replace('_', ' ');
    if (!s.isEmpty()) s[0] = s[0].toUpper();
    return s;
}

// the modes of the features a thing has (core FeatureModes), as the sheet's switches show them: [{key, label, options: [{id, label}], active}]
inline QVariantList modeSwitchesOf(const OrderedJson& features, const OrderedJson& entity, const std::string& instanceId) {
    QVariantList out;
    if (!features.is_array()) return out;
    for (const auto& f : features) {
        if (!f.is_object() || !f.contains("modes") || !f["modes"].is_array() || f["modes"].empty()) continue;
        const std::string key = grimoire::modeKey(textMember(f, "id"), instanceId);
        QVariantList options;
        for (const auto& m : f["modes"])
            if (m.is_object())
                options << QVariantMap{{"id", QString::fromStdString(textMember(m, "id"))}, {"label", QString::fromStdString(textMember(m, "name"))}};
        out << QVariantMap{{"key", QString::fromStdString(key)},
                           {"label", QString::fromStdString(textMember(f, "name"))},
                           {"options", options},
                           {"active", QString::fromStdString(grimoire::activeModeId(f, entity, key))}};
    }
    return out;
}

// The modes as a form left them ([{id, name, changes: [{ability, operation, value, minimum}]}], AbilityModesEditor.qml) as the engine takes them. A
// number is kept to what a sheet can hold (a very large one would overflow the scores it is added to), and a row left half filled in is not a change.
inline std::vector<grimoire::ModeEdits> modesFromForm(const QVariantList& form) {
    std::vector<grimoire::ModeEdits> modes;
    const auto clamp = [](double v) { return std::max(-999.0, std::min(999.0, v)); };
    for (const QVariant& mv : form) {
        const QVariantMap m = mv.toMap();
        grimoire::ModeEdits mode{m.value("id").toString().toStdString(), m.value("name").toString().toStdString(), {}};
        for (const QVariant& cv : m.value("changes").toList()) {
            const QVariantMap c = cv.toMap();
            const std::string ability = c.value("ability").toString().toStdString(), op = c.value("operation").toString().toStdString();
            bool ok = false;
            const double value = c.value("value").toDouble(&ok);
            if (ability.empty() || (op != "set" && op != "add") || !ok) continue;
            grimoire::AbilityChange change{op, clamp(value), std::nullopt};
            bool minOk = false;
            const double minimum = c.value("minimum").toDouble(&minOk);
            if (op == "add" && minOk && !c.value("minimum").toString().trimmed().isEmpty()) change.minimum = clamp(minimum);
            mode.abilities[ability] = change;
        }
        modes.push_back(std::move(mode));
    }
    return modes;
}

inline QVariant toVariant(const OrderedJson& j) { return QJsonDocument::fromJson(QByteArray::fromStdString(j.dump())).toVariant(); }

inline QString signed_(int value) { return (value >= 0 ? "+" : "") + QString::number(value); }

} // namespace

namespace {

// a species and a class by the name the content gives them (or the id, made readable, for one it does not know); "" for none
inline QString speciesNameOf(const grimoire::ItemCatalog& content, const std::string& raceId) {
    if (raceId.empty()) return QString();
    const std::string known = content.nameOf("race", raceId);
    return known.empty() ? prettify(raceId) : QString::fromStdString(known);
}
inline QString classNameOf(const grimoire::ItemCatalog& content, const std::string& classId) {
    if (classId.empty()) return QString();
    const OrderedJson* def = content.findClass(classId);
    return def && def->contains("name") && (*def)["name"].is_string() ? QString::fromStdString((*def)["name"].get<std::string>()) : prettify(classId);
}

// A class's spell choices owed level by level are one row (mergedSpellChoices): the group's id, count and question take the first member's row, the rest go.
inline void foldSpellGroups(OrderedJson& rows, const std::vector<grimoire::SpellChoiceGroup>& groups) {
    if (!rows.is_array()) return;
    for (const auto& g : groups) {
        if (g.resolved) continue;   // the pending rows are the choices still waiting
        OrderedJson kept = OrderedJson::array();
        for (auto& row : rows) {
            const std::string id = textMember(row, "id");
            if (std::find(g.ids.begin(), g.ids.end(), id) == g.ids.end()) {
                kept.push_back(row);
                continue;
            }
            if (id != g.ids.front()) continue;
            row["id"] = grimoire::choiceGroupId(g.ids);
            row["count"] = g.count;
            row["prompt"] = g.prompt;
            kept.push_back(row);
        }
        rows = std::move(kept);
    }
}

} // namespace

namespace {

inline std::vector<std::string> toStdList(const QStringList& list) {
    std::vector<std::string> out;
    for (const auto& s : list) out.push_back(s.toStdString());
    return out;
}

} // namespace

// ── the bag, conditions and death saves ──────────────────────────────────────────────────────────────────────────────────────

namespace {
const QString kHandEditLocked = QStringLiteral("The table's rules do not let players change their sheets by hand.");
inline QString itemLabel(const OrderedJson* def, const QString& itemId) {
    return def && def->contains("name") && (*def)["name"].is_string() ? QString::fromStdString((*def)["name"].get<std::string>()) : itemId;
}
} // namespace

namespace {
inline QVariantList toVariantRows(const std::vector<PreviewRow>& rows) {
    QVariantList out;
    for (const auto& row : rows) {
        QVariantMap m;
        m["label"] = QString::fromStdString(row.label);
        m["before"] = QString::fromStdString(row.before);
        m["after"] = QString::fromStdString(row.after);
        out.push_back(m);
    }
    return out;
}
} // namespace

namespace {

struct TextRule {
    QRegularExpression re;
    const char* color;
    bool bold;
};

// what a player looks for in a feature's words, and the colour each kind has. Index: 0 dice, 1 damage, 2 distances and times, 3 rests, 4 actions, 5 saves, 6 bonuses, 7 conditions.
const std::vector<TextRule>& textRules() {
    const auto ci = QRegularExpression::CaseInsensitiveOption;
    static const std::vector<TextRule> rules = {
        {QRegularExpression(QStringLiteral("\\b\\d+d\\d+(?:\\s?[+-]\\s?\\d+)?\\b")), "#ef954e", true},   // dice
        {QRegularExpression(
             QStringLiteral("\\b(?:acid|bludgeoning|cold|fire|force|lightning|necrotic|piercing|poison|psychic|radiant|slashing|thunder)\\s+damage\\b"), ci),
         "#ef954e", false},
        {QRegularExpression(QStringLiteral("\\b\\d+[\\s-]?(?:feet|foot|miles?|minutes?|hours?|rounds?|days?|turns?)\\b"), ci), "#79aeea",
         true},   // distances and times
        {QRegularExpression(QStringLiteral("\\b(?:short|long)\\s+rests?\\b|\\bonce\\s+per\\s+day\\b|\\bper\\s+day\\b"), ci), "#7fd0a4",
         true},   // what comes back, and when
        {QRegularExpression(QStringLiteral("\\b(?:bonus\\s+actions?|reactions?|actions?)\\b"), ci), "#af9ef7", true},
        {QRegularExpression(QStringLiteral("\\bDC\\s?\\d+\\b|\\bsaving\\s+throws?\\b|\\bsaves?\\b"), ci), "#f0a48f", false},
        {QRegularExpression(
             QStringLiteral("\\bproficiency\\s+bonus\\b|\\b(?:Strength|Dexterity|Constitution|Intelligence|Wisdom|Charisma)\\s+(?:modifier|score|check)s?\\b"),
             ci),
         "#d6a64f", false},
        {QRegularExpression(QStringLiteral("\\b(?:blinded|charmed|deafened|frightened|grappled|incapacitated|invisible|paralyzed|petrified|poisoned|prone|"
                                           "restrained|stunned|unconscious|exhaustion)\\b"),
                            ci),
         "#e5586b", false},
    };
    return rules;
}

// the short chips a feature wears, so that it can be scanned without being opened: how it is used, when it comes back, its dice, its range, its damage, its save. The first of each
// kind, in the words of the feature.
inline QVariantList tagsOfFeature(const QString& text) {
    QVariantList out;
    for (const size_t kind : {size_t(4), size_t(3), size_t(0), size_t(1), size_t(2), size_t(5)}) {
        const auto m = textRules()[kind].re.match(text);
        if (!m.hasMatch()) continue;
        QString label = m.captured(0).trimmed();
        label[0] = label[0].toUpper();
        out << QVariantMap{{"text", label}, {"color", QString::fromLatin1(textRules()[kind].color)}};
        if (out.size() == 4) break;
    }
    return out;
}

}   // namespace
}   // namespace grimoire

// the Builder's spec ({name, rulesetId, classId, raceId, backgroundId, level, subclassId, subraceId, stats, scoreMethod, extraClasses, hpRolls}) as core takes it,
// under a new id (CharacterCreation.cpp)
grimoire::CharacterSpec creationSpecFrom(const QVariantMap& values);

// a number of the derived values that a character may not have (a spell save DC without spellcasting): the number, or no value
inline QVariant optionalNumberIn(const grimoire::OrderedJson& derived, const char* key) {
    const auto it = derived.find(key);
    return (it != derived.end() && it->is_number()) ? QVariant(static_cast<int>(it->get<double>())) : QVariant();
}
