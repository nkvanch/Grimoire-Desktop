#include "ui/HomebrewViewModel.h"
#include "core/dice/Dice.h"

#include <stdexcept>

#include "core/io/JsonMembers.h"
#include "ui/PackDownloader.h"

#include "ui/PreparedPicture.h"
#include "core/homebrew/Pictures.h"

#include "ui/ContentService.h"
#include "ui/MonsterText.h"
#include "ui/RulesetService.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/ruleset/dnd5e/homebrew/ItemEdit.h"
#include "core/ruleset/dnd5e/rules/OptionLists.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/app/PackManagement.h"
#include "core/homebrew/PackagePermissions.h"
#include "core/ruleset/dnd5e/rules/DefinitionRevisions.h"
#include "core/ruleset/dnd5e/rules/DependencyLockRules.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"
#include "core/io/Versions.h"
#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/app/AppRulesets.h"
#include "core/storage/CharacterStore.h"
#include "core/io/JsonParse.h"
#include "ui/LiveSession.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <map>
#include <set>

using namespace grimoire;

namespace {
// the skills, tools and languages a homebrew choice may name: the books' and the installed packs', the same for the builder and the compiler
dnd5e::Vocabulary installedVocabulary() { return dnd5e::dnd5eVocabulary(ContentService::instance().catalog()); }
}   // namespace

namespace {

OrderedJson toJson(const QVariantMap& map) {
    const QByteArray bytes = QJsonDocument::fromVariant(map).toJson(QJsonDocument::Compact);
    return grimoire::parseJson(bytes.toStdString());
}

QVariantMap toMap(const OrderedJson& json) { return QJsonDocument::fromJson(QByteArray::fromStdString(json.dump())).toVariant().toMap(); }

QString str(const OrderedJson& o, const char* key) {
    auto it = o.find(key);
    return (it != o.end() && it->is_string()) ? QString::fromStdString(it->get<std::string>()) : QString();
}

// a record's name, with the edition where the 2014 one has the same name
QString withEdition(const OrderedJson& record) {
    const bool is2024 = str(record, "rulesetId") == QStringLiteral("dnd5e-2024") || str(record, "id").endsWith(QStringLiteral("_2024"));
    return str(record, "name") + (is2024 ? QStringLiteral(" (5.5e)") : QString());
}

// an infusion, or an option for a class's lists (rules/OptionLists.h)
bool isOwnOption(const std::string& type) { return type == kInfusionRecord || type == kOptionRecord; }

const char* typeLabel(const std::string& type) {
    if (type == "feat") return "Feat";
    if (type == "spell") return "Spell";
    if (type == "item") return "Item";
    if (type == "class") return "Class";
    if (type == "subclass") return "Subclass";
    if (type == "race") return "Species";
    if (type == "subrace") return "Subrace";
    if (type == "background") return "Background";
    if (type == "feature") return "Feature";
    if (type == "monster") return "Monster";
    if (type == "condition") return "Condition";
    if (type == "spellList") return "Spell list";
    if (type == kInfusionRecord) return "Infusion";
    if (type == kOptionRecord) return "Class option";
    return "Other";
}

// what the person made, in a line
QString summaryOf(const HomebrewRecord& r) {
    const OrderedJson& j = r.json;
    if (r.type == "spell") {
        const int level = intMember(j, "level");
        return QStringLiteral("%1, %2").arg(level == 0 ? QStringLiteral("Cantrip") : QStringLiteral("Level %1").arg(level), str(j, "school"));
    }
    if (r.type == "item") {
        QStringList parts;
        if (j.contains("homebrewDraft") && j["homebrewDraft"].is_object()) {
            const QString category = str(j["homebrewDraft"], "category");
            if (!category.isEmpty()) parts << category;
            const QString rarity = str(j["homebrewDraft"], "rarity");
            if (!rarity.isEmpty()) parts << rarity;
        }
        const QString cost = str(j, "cost");
        if (!cost.isEmpty() && cost != "-") parts << cost;
        return parts.join(", ");
    }
    if (r.type == "class") {
        return QStringLiteral("d%1%2")
            .arg(intMember(j, "hitDie"))
            .arg(j.contains("spellcastingStyle") ? QStringLiteral(", ") + str(j, "spellcastingStyle") + QStringLiteral(" caster") : QString());
    }
    if (r.type == "subclass") return QStringLiteral("For ") + str(j, "classId");
    if (r.type == "race") {
        QStringList parts;
        if (!str(j, "size").isEmpty()) parts << str(j, "size");
        if (j.contains("subraces") && j["subraces"].is_array() && !j["subraces"].empty()) parts << QStringLiteral("%1 subrace(s)").arg(j["subraces"].size());
        return parts.join(", ");
    }
    if (r.type == "subrace") return QStringLiteral("For ") + str(j, "parentId");
    if (r.type == "monster") {
        const double cr = j.contains("cr") && j["cr"].is_number() ? j["cr"].get<double>() : 0;
        const QString crText = cr == 0.125  ? QStringLiteral("1/8")
                               : cr == 0.25 ? QStringLiteral("1/4")
                               : cr == 0.5  ? QStringLiteral("1/2")
                                            : QString::number(cr);
        return QStringLiteral("CR %1, %2 %3").arg(crText, str(j, "size"), str(j, "type")).trimmed();
    }
    if (r.type == "spellList") {
        return j.contains("spellIds") && j["spellIds"].is_array() ? QStringLiteral("%1 spell(s)").arg(j["spellIds"].size()) : QString();
    }
    if (r.type == "condition") {
        return j.contains("features") && j["features"].is_array() ? QStringLiteral("%1 effect(s)").arg(j["features"].size()) : QString();
    }
    if (r.type == "background") {
        return j.contains("features") && j["features"].is_array() ? QStringLiteral("%1 feature(s)").arg(j["features"].size()) : QString();
    }
    if (r.type == "feat") {
        const QString pre = str(j, "prerequisite");
        return pre.isEmpty() ? QStringLiteral("No prerequisite") : QStringLiteral("Requires ") + pre;
    }
    if (isOwnOption(r.type)) {
        const int level = intMember(j, "minLevel", 1);
        QStringList parts{str(j, "itemType"), level > 1 ? QStringLiteral("from level %1").arg(level) : QString()};
        parts.removeAll(QString());
        return parts.join(", ");
    }
    return QString();
}

// effects, in words, for a preview
QStringList effectLines(const OrderedJson& feature) {
    QStringList out;
    if (!feature.is_object() || !feature.contains("effects") || !feature["effects"].is_array()) return out;
    for (const auto& e : feature["effects"]) {
        QString value;
        if (e.contains("value") && !e["value"].is_null()) value = QString::fromStdString(e["value"].dump());
        out << QStringLiteral("%1: %2 %3 %4").arg(str(e, "type"), str(e, "target"), str(e, "operation"), value).simplified();
    }
    if (feature.contains("riders") && feature["riders"].is_array()) {
        for (const auto& r : feature["riders"]) {
            QString dmg;
            if (r.contains("damage") && r["damage"].is_object()) dmg = QStringLiteral(" +%1 %2").arg(str(r["damage"], "dice"), str(r["damage"], "damageType"));
            out << QStringLiteral("Rider: %1 on %2%3").arg(str(r, "name"), str(r, "on").replace('_', ' '), dmg);
        }
    }
    if (feature.contains("aura") && feature["aura"].is_object()) {
        out << QStringLiteral("Aura: %1 (%2)").arg(str(feature["aura"], "label"), str(feature["aura"], "affects").replace('_', ' '));
    }
    if (feature.contains("suspendOn") && feature["suspendOn"].is_object()) {
        out << QStringLiteral("Switches off on %1 damage").arg(str(feature["suspendOn"], "damageType"));
    }
    if (feature.contains("activation") && feature["activation"].is_object()) {
        out << QStringLiteral("Usable as: %1").arg(str(feature["activation"], "actionType").replace('_', ' '));
    }
    if (feature.contains("abilityEffects") && feature["abilityEffects"].is_array()) {
        for (const auto& a : feature["abilityEffects"]) out << QStringLiteral("On use: %1 %2").arg(str(a, "type"), str(a, "dice")).simplified();
    }
    return out;
}

// "Level 3: Kindle, Smolder" for every entry that grants a feature
QStringList progressionLines(const OrderedJson& entries) {
    QStringList out;
    if (!entries.is_array()) return out;
    for (const auto& e : entries) {
        QStringList names;
        if (e.contains("grants") && e["grants"].is_array()) {
            for (const auto& g : e["grants"]) {
                if (str(g, "kind") == "feature" && g.contains("value") && g["value"].is_object()) names << str(g["value"], "name");
            }
        }
        if (!names.isEmpty()) out << QStringLiteral("Level %1: %2").arg(intMember(e, "level")).arg(names.join(", "));
    }
    return out;
}

// what a thing asks of the player, as drafts: every choice of a kind the editor authors, with the level it is gained at for a class
QVariantList choiceDraftsOf(const OrderedJson& list, const std::string& prefix, int level = 0) {
    QVariantList out;
    if (!list.is_array()) return out;
    for (const auto& def : list) {
        const auto draft = definitionToDraftChoice(def, prefix, installedVocabulary());
        if (!draft) continue;
        QVariantMap row = toMap(*draft);
        if (level > 0) row["level"] = level;
        out << row;
    }
    return out;
}

// the choices the editor does not author (a subclass pick, an ability score improvement, ...) stay as they were
OrderedJson unauthoredChoices(const OrderedJson& list, const std::string& prefix) {
    OrderedJson kept = OrderedJson::array();
    if (!list.is_array()) return kept;
    for (const auto& def : list) {
        if (!definitionToDraftChoice(def, prefix, installedVocabulary())) kept.push_back(def);
    }
    return kept;
}

QStringList toList(const std::vector<std::string>& v) {
    QStringList out;
    for (const auto& s : v) out << QString::fromStdString(s);
    return out;
}

std::string base36(unsigned long long v) {
    const char* digits = "0123456789abcdefghijklmnopqrstuvwxyz";
    std::string s;
    do {
        s.insert(s.begin(), digits[v % 36]);
        v /= 36;
    } while (v);
    return s;
}

// a picture belongs to every kind of record (photos plan): the icon and the detail picture, as data: URIs
constexpr const char* kPictureKeys[] = {"imageUri", "imageDetailUri"};

// the keys a builder's compile controls: absent from the compile means "removed", not "keep the old one"
const std::vector<const char*>& controlledKeys(const std::string& type) {
    static const std::vector<const char*> feat = {"prerequisite", "origin", "abilityChoice", "skillChoice", "pendingChoices", "rulesetId", "homebrewDraft"};
    static const std::vector<const char*> feature = {"prerequisite", "origin", "rulesetId", "homebrewDraft"};
    static const std::vector<const char*> spell = {"origin", "cantripScaling", "spellType", "rulesetId"};
    static const std::vector<const char*> item = {"origin", "imageUri", "rulesetId", "homebrewDraft"};
    static const std::vector<const char*> cls = {"origin",
                                                 "description",
                                                 "savingThrows",
                                                 "armorProfs",
                                                 "weaponProfs",
                                                 "toolProfs",
                                                 "startingEquipment",
                                                 "equipmentNotes",
                                                 "multiclassProficiencies",
                                                 "hpAbility",
                                                 "spellcastingAbility",
                                                 "spellcastingAbilityOptions",
                                                 "spellcastingStyle",
                                                 "spellPreparationPolicy",
                                                 "spellcastingStartLevel",
                                                 "spellListSource",
                                                 "asiLevels",
                                                 "levelFeatures",
                                                 "levelChoices",
                                                 "rulesetId"};
    static const std::vector<const char*> sub = {"origin", "rulesetId", "homebrewDraft"};
    static const std::vector<const char*> race = {"origin", "resources", "subraces", "age", "languages", "pendingChoices", "rulesetId", "size"};
    static const std::vector<const char*> background = {"origin", "languages", "pendingChoices", "rulesetId"};
    static const std::vector<const char*> condition = {"origin", "description", "rulesetId"};
    static const std::vector<const char*> spellList = {"description", "classId", "rulesetId"};
    static const std::vector<const char*> monster = {"origin", "rulesetId", "legendaryActions", "resources"};
    static const std::vector<const char*> subrace = {"origin", "rulesetId", "resources", "pendingChoices"};
    if (type == "subrace") return subrace;
    if (type == "monster") return monster;
    if (type == "condition") return condition;
    if (type == "spellList") return spellList;
    if (type == "race") return race;
    if (type == "background") return background;
    static const std::vector<const char*> none;
    if (type == "class") return cls;
    if (type == "subclass") return sub;
    if (type == "feat") return feat;
    if (type == "feature") return feature;
    if (type == "spell") return spell;
    if (type == "item") return item;
    return none;
}

// ── what a saved record holds beyond its builder's draft ──────────────────────────────────────────────

// the lists a species, a subspecies or a background holds, each with the member that names an entry
constexpr std::pair<const char*, const char*> kOriginLists[] = {{"features", "id"}, {"resources", "resourceId"}, {"subraces", "id"}};

std::set<std::string> idsOf(const OrderedJson& record, const char* list, const char* key) {
    std::set<std::string> ids;
    for (const auto& x : arrayOrEmpty(record, list)) ids.insert(textMember(x, key));
    return ids;
}

// a species, a subspecies or a background as its form makes it
OrderedJson compileOrigin(const std::string& kind, const OrderedJson& draft, const std::string& id, const std::string& parentId) {
    if (kind == "race") return compileRaceFields(draft, id, installedVocabulary());
    if (kind == "background") return compileBackgroundFields(draft, id, installedVocabulary());
    OrderedJson subrace = compileSubraceFields(draft, parentId, installedVocabulary());
    subrace["id"] = id;   // an edit keeps its id
    return subrace;
}

// What its builder did not make came with a pack, and an edit leaves it as it is: everything but what the saved draft makes.
OrderedJson fromElsewhere(const std::string& kind, const OrderedJson& record) {
    const OrderedJson& draft = objectOrEmpty(record, "homebrewDraft");
    OrderedJson made = OrderedJson::object();
    std::set<std::string> owned;   // the draft names what its traits made, whichever app saved it
    if (!draft.empty()) {
        OrderedJson last = draft;
        last["name"] = textMember(record, "name");
        made = compileOrigin(kind, last, textMember(record, "id"), textMember(record, "parentId"));
        for (const auto& owner : arrayOrEmpty(draft, "traitOwners"))
            for (const char* ids : {"featureIds", "resourceIds"})
                for (const auto& id : arrayOrEmpty(owner, ids)) owned.insert(id.is_string() ? id.get<std::string>() : std::string());
    }
    OrderedJson kept = OrderedJson::object();
    for (const auto& [list, key] : kOriginLists) {
        const std::set<std::string> ours = idsOf(made, list, key);
        kept[list] = OrderedJson::array();
        for (const auto& x : arrayOrEmpty(record, list))
            if (!ours.count(textMember(x, key)) && !owned.count(textMember(x, key))) kept[list].push_back(x);
    }
    return kept;
}

// `kept` put back into what the form makes: after the features its fields make (which replace one of the same id), before the traits written in it
void keepInFields(OrderedJson& fields, const OrderedJson& kept) {
    std::set<std::string> written;
    for (const auto& owner : arrayOrEmpty(objectOrEmpty(fields, "homebrewDraft"), "traitOwners"))
        for (const auto& id : arrayOrEmpty(owner, "featureIds")) written.insert(id.get<std::string>());
    for (const auto& [list, key] : kOriginLists) {
        const std::set<std::string> now = idsOf(fields, list, key);
        OrderedJson all = OrderedJson::array(), last = OrderedJson::array();
        for (const auto& x : arrayOrEmpty(fields, list)) (std::string(list) == "features" && !written.count(textMember(x, key)) ? all : last).push_back(x);
        for (const auto& x : arrayOrEmpty(kept, list))
            if (!now.count(textMember(x, key))) all.push_back(x);
        for (const auto& x : last) all.push_back(x);
        if (!all.empty()) fields[list] = all;
    }
}

// every place where a record names itself, or a part of it, by `oldId`: by `newId` instead
void callItself(OrderedJson& x, const std::string& oldId, const std::string& newId) {
    static const std::set<std::string> names = {"id", "refId", "resourceId", "classId", "forClassId", "parentId", "upgradeOf", "spellcastingAbilityFrom"};
    for (auto it = x.begin(); it != x.end(); ++it) {
        if (it->is_structured()) callItself(*it, oldId, newId);
        if (!x.is_object() || !names.count(it.key()) || !it->is_string()) continue;
        const std::string said = it->get<std::string>();
        if (said == oldId || said.rfind(oldId + "_", 0) == 0) *it = newId + said.substr(oldId.size());
    }
}

void dropPackMarks(OrderedJson& x) {
    if (x.is_object())
        for (const char* mark : {"srd", "provenance"}) x.erase(mark);
    for (auto& part : x)
        if (part.is_structured()) dropPackMarks(part);
}

// A homebrew copy starts from the official record its draft names, as an edit starts from the saved one, both under the copy's own id.
std::optional<HomebrewRecord> copiedRecord(const std::string& kind, OrderedJson& draft, const std::string& id) {
    const OrderedJson of = objectOrEmpty(draft, "copyOf");
    const std::string original = textMember(of, "id");
    const OrderedJson* official = original.empty() ? nullptr : ContentService::instance().catalog().findBrowsable(kind, textMember(of, "ruleset"), original);
    if (!official) return std::nullopt;
    HomebrewRecord own;
    own.type = kind;
    own.id = id;
    own.json = *official;
    dropPackMarks(own.json);
    callItself(own.json, original, id);
    callItself(draft, original, id);
    return own;
}

// a trait with an effect of the builder's own, not only a name and a text
bool builderMade(const OrderedJson& t) {
    return textMember(t, "effectKind", "none") != "none" || truthyMember(t, "limitedUse") || truthyMember(t, "atWill") || truthyMember(t, "spendsResourceId");
}

// A monster's draft compiled: a trait that is only a name and a text keeps what it did, or has its attack or save read from the text; the uses of a
// removed trait go with it.
OrderedJson compileMonster(const OrderedJson& draft, const std::string& id, const OrderedJson* existing) {
    const OrderedJson none = OrderedJson::object();
    const OrderedJson &record = existing ? *existing : none, &had = arrayOrEmpty(record, "features"), &traits = arrayOrEmpty(draft, "traits");
    const auto find = [](const OrderedJson& list, const std::string& wanted) -> const OrderedJson* {
        const auto at = std::find_if(list.begin(), list.end(), [&](const OrderedJson& x) { return !wanted.empty() && textMember(x, "id") == wanted; });
        return at == list.end() ? nullptr : &*at;
    };
    const auto featureFor = [&](const OrderedJson& t, const std::set<std::string>& used) -> OrderedJson {
        if (builderMade(t)) return nullptr;
        const OrderedJson* original = find(had, textMember(t, "id"));
        const std::string name = textMember(t, "name"), base = id + "_" + toId(name);
        std::string fresh = base;
        for (int n = 2; used.count(fresh) || find(had, fresh); ++n) fresh = base + "_" + std::to_string(n);
        return monstertext::traitFromText(OrderedJson{{"name", name}, {"description", textMember(t, "description")}}, original ? *original : OrderedJson(),
                                          fresh, id);
    };
    OrderedJson pools = OrderedJson::array();
    for (const auto& pool : arrayOrEmpty(record, "resources"))
        if (const std::string of = textMember(pool, "resourceId"); !find(had, of) || find(traits, of)) pools.push_back(pool);
    return compileMonsterFields(draft, id, featureFor, &pools, record.contains("skills") ? &record["skills"] : nullptr);
}

// What taking the class as a second class gives: the form writes its armor, weapons and tools, the rest (languages, choices) stays as the record had it.
void keepSecondClass(OrderedJson& fields, const OrderedJson& before) {
    OrderedJson all = objectOrEmpty(before, "multiclassProficiencies");
    for (const char* key : {"armor", "weapons", "tools"}) all.erase(key);
    for (const auto& [key, value] : objectOrEmpty(fields, "multiclassProficiencies").items()) all[key] = value;
    if (all.empty()) fields.erase("multiclassProficiencies");
    else fields["multiclassProficiencies"] = all;
}

// What a builder's draft becomes: the compiled fields laid over the record being edited (what the compile controls is replaced, the rest
// stays), checked. Save keeps the result; Test applies it to a scratch character.
struct Assembled {
    bool ok = false;
    OrderedJson record;
    ValidationResult verdict;
};

// `lenient`: a draft that fails the checks is still assembled (ok stays false, the verdict says why), for a test of a half-made thing.
Assembled assemble(const std::string& kind, const OrderedJson& json, const std::optional<HomebrewRecord>& existing, const std::string& id,
                   const ItemCatalog& catalog, bool lenient = false) {
    Assembled result;
    OrderedJson fields;
    ValidationResult verdict;
    const bool keep = flagMember(json, "keepOriginalMechanics", false) && existing.has_value();
    if (kind == "feat" || kind == "feature") {
        // a standalone Feature is a bare custom feat with no prerequisite/ability/skill choice -- compileFeatFields
        // already tolerates a draft with none of those present, producing exactly that shape
        const bool readable = keep && existing->json.contains("feature") && existing->json["feature"].is_object();
        const OrderedJson* override = readable ? &existing->json["feature"] : nullptr;
        fields = compileFeatFields(json, id, override, installedVocabulary());
        verdict = validateFeat(fields);
    } else if (kind == "spell") {
        fields = compileSpellFields(json, id);
        verdict = validateSpell(fields);
    } else if (kind == "item") {
        fields = existing ? editItemFields(existing->json, json, installedVocabulary()) : compileItemFields(json, id);
        verdict = validateItem(fields);
    } else if (kind == "class") {
        fields = compileClassFields(json, id, installedVocabulary());
        if (existing) keepSecondClass(fields, existing->json);
        OrderedJson shown = fields;
        shown["features"] = existing && existing->json.contains("features") ? existing->json["features"] : OrderedJson::array();
        verdict = validateClass(shown);
        if (!existing) fields["features"] = OrderedJson::array();
    } else if (kind == "race" || kind == "subrace" || kind == "background") {
        fields = compileOrigin(kind, json, id, textMember(json, "parentId"));
        if (existing) keepInFields(fields, fromElsewhere(kind, existing->json));
        verdict = validateRace(fields);
        if (kind == "subrace" && textMember(json, "parentId").empty())
            verdict.errors.push_back("Choose the species this subrace belongs to."), verdict.valid = false;
    } else if (kind == "spellList") {
        fields = compileSpellListFields(json, id);
        verdict = validateSpellList(fields);
    } else if (kind == "monster") {
        fields = compileMonster(json, id, existing ? &existing->json : nullptr);
        verdict = validateMonster(fields);
    } else if (kind == "condition") {
        // a record imported from the phone app keeps its own mechanics until the traits are touched
        const OrderedJson* kept = keep && existing->json.contains("features") ? &existing->json["features"] : nullptr;
        fields = compileConditionFields(json, id, kept);
        verdict = validateRace(fields);
    } else if (isOwnOption(kind)) {
        fields = kind == kInfusionRecord ? compileInfusionFields(json, id) : compileOptionFields(json, id);
        verdict = validateOwnOption(kind, json);
    } else if (kind == "subclass") {
        const OrderedJson* parent = catalog.findClass(textMember(json, "classId"));
        const int die = parent && parent->contains("hitDie") && (*parent)["hitDie"].is_number() ? (*parent)["hitDie"].get<int>() : 8;
        fields = compileSubclassFields(json, id, die, installedVocabulary());
        verdict = validateSubclass(fields);
    } else {
        result.verdict.valid = false;
        result.verdict.errors.push_back("This kind of content cannot be made here yet.");
        return result;
    }
    result.verdict = verdict;
    // every builder hands its pictures over the same way, whatever the kind
    // a detail picture belongs with its icon: without one (the phone removed the photo, keeping the desktop's detail picture) both go
    const bool hasIcon = json.contains("imageUri") && json["imageUri"].is_string() && !json["imageUri"].get<std::string>().empty();
    for (const char* key : kPictureKeys) {
        if (hasIcon && json.contains(key) && json[key].is_string() && !json[key].get<std::string>().empty()) fields[key] = json[key];
        else fields.erase(key);
    }
    if (!verdict.valid && !lenient) return result;

    // choices: the ones this editor does not author (a subclass pick, a feature pool, ...) stay, then the authored ones
    if (kind == "feat" || kind == "race" || kind == "subrace" || kind == "background") {
        const std::string prefix = kind == "feat" ? "feat_choice_" : kind == "background" ? "background_choice_" : "race_choice_";
        OrderedJson merged =
            existing && existing->json.contains("pendingChoices") ? unauthoredChoices(existing->json["pendingChoices"], prefix) : OrderedJson::array();
        if (fields.contains("pendingChoices") && fields["pendingChoices"].is_array()) {
            for (const auto& c : fields["pendingChoices"]) merged.push_back(c);
        }
        if (merged.empty()) fields.erase("pendingChoices");
        else fields["pendingChoices"] = merged;
    } else if (kind == "class") {
        std::map<int, OrderedJson> groups;
        if (existing && existing->json.contains("levelChoices") && existing->json["levelChoices"].is_array()) {
            for (const auto& g : existing->json["levelChoices"]) {
                const int level = intMember(g, "level");
                const OrderedJson kept =
                    unauthoredChoices(g.contains("choices") ? g["choices"] : OrderedJson::array(), id + "_l" + std::to_string(level) + "_");
                if (kept.empty()) continue;
                if (!groups.count(level)) groups[level] = OrderedJson::array();
                for (const auto& c : kept) groups[level].push_back(c);
            }
        }
        if (fields.contains("levelChoices") && fields["levelChoices"].is_array()) {
            for (const auto& g : fields["levelChoices"]) {
                const int level = intMember(g, "level");
                if (!groups.count(level)) groups[level] = OrderedJson::array();
                for (const auto& c : g["choices"]) groups[level].push_back(c);
            }
        }
        if (groups.empty()) {
            fields.erase("levelChoices");
        } else {
            OrderedJson list = OrderedJson::array();
            for (const auto& [level, choices] : groups) list.push_back(OrderedJson{{"level", level}, {"choices", choices}});
            fields["levelChoices"] = list;
        }
    }

    // an edit keeps whatever else the record carries; what the compile controls is replaced, absent meaning removed
    OrderedJson record = existing ? existing->json : OrderedJson::object();
    for (const char* key : controlledKeys(kind)) record.erase(key);
    for (const char* key : kPictureKeys) record.erase(key);
    for (auto it = fields.begin(); it != fields.end(); ++it) {
        if (it.key() == "homebrewDraft" && record.contains("homebrewDraft") && record["homebrewDraft"].is_object() && it->is_object()) {
            for (auto d = it->begin(); d != it->end(); ++d) record["homebrewDraft"][d.key()] = d.value();
        } else {
            record[it.key()] = it.value();
        }
    }
    if (kind == "class") {
        // "the subclass is chosen at level N" is a level choice of kind subclass; any other level choice the record carries is kept
        OrderedJson levelChoices = OrderedJson::array();
        if (record.contains("levelChoices") && record["levelChoices"].is_array()) {
            for (const auto& entry : record["levelChoices"]) {
                bool ours = false;
                if (entry.contains("choices") && entry["choices"].is_array()) {
                    for (const auto& c : entry["choices"]) ours = ours || textMember(c, "id") == id + "_subclass";
                }
                if (!ours) levelChoices.push_back(entry);
            }
        }
        const auto level = json.contains("subclassLevel") && json["subclassLevel"].is_string()
                               ? std::optional<int>(std::atoi(json["subclassLevel"].get<std::string>().c_str()))
                               : std::nullopt;
        if (level && *level >= 1 && *level <= 20) {
            OrderedJson choice = OrderedJson::object();
            choice["id"] = id + "_subclass";
            choice["prompt"] = "Choose your " + textMember(record, "name", "class") + " subclass.";
            choice["kind"] = "subclass";
            choice["count"] = 1;
            choice["pool"] = "all";
            choice["grants"] = OrderedJson::array();
            choice["required"] = true;
            choice["resolved"] = false;
            levelChoices.push_back(OrderedJson{{"level", *level}, {"choices", OrderedJson::array({choice})}});
        }
        if (levelChoices.empty()) record.erase("levelChoices");
        else record["levelChoices"] = levelChoices;
    }
    if (kind == "monster") {   // the other traits are read back from what they are (monsterTraitsFrom)
        OrderedJson drafts = OrderedJson::array();
        const OrderedJson& traits = arrayOrEmpty(json, "traits");
        std::copy_if(traits.begin(), traits.end(), std::back_inserter(drafts), builderMade);
        record["homebrewDraft"] = OrderedJson{{"traits", drafts}};
    }
    if (kind == "condition" && !keep) {
        // the phone app's condition builder cannot read its traits back, so keep ours for editing here (it ignores the member)
        record["homebrewDraft"] = OrderedJson{{"traits", json.contains("traits") ? json["traits"] : OrderedJson::array()}};
    }
    if (kind == "subclass") {
        // the compiled entries cannot be turned back into drafts, so keep the drafts for editing here (the phone app
        // ignores the member). levelChoices needs exactly the same treatment as levelFeatures: compileSubclassFields
        // bakes a subclass's player choices (feature pools, tool proficiencies, ...) into each entry's own `choices`
        // (ids, pool, compiled requires), which can't be turned back into the author-facing draft shape (prompts,
        // pool mode, option minLevel/requiresOptionName strings) -- omitting it here silently discarded every
        // subclass's player choices back to empty the moment the subclass was reopened for editing, even though the
        // compiled mechanical data a character actually uses was saved correctly all along.
        record["homebrewDraft"] = OrderedJson{{"levelFeatures", json.contains("levelFeatures") ? json["levelFeatures"] : OrderedJson::array()},
                                              {"levelChoices", json.contains("levelChoices") ? json["levelChoices"] : OrderedJson::array()}};
        if (json.contains("keptLevels")) record["homebrewDraft"]["keptLevels"] = json["keptLevels"];   // the levels an imported one showed no row for
    }
    if ((kind == "feat" || kind == "feature") && !keep) {
        // the phone app's feat builder cannot read the draft back, so keep ours for editing here (it ignores the member)
        OrderedJson kept = json;
        for (const char* key : {"keepOriginalMechanics", "copyOf"}) kept.erase(key);
        for (const char* key : kPictureKeys) kept.erase(key);   // kept once, on the record itself
        record["homebrewDraft"] = kept;
    }
    // a feature pool the player could not resolve (no options, an option without a name) is not saved: it would stay pending for good
    for (const char* key : {"pendingChoices", "levelChoices"}) {
        if (!json.contains(key) || !json[key].is_array()) continue;
        for (const auto& e : validateChoiceChains(json[key])) {
            verdict.errors.push_back("Player choices: " + e);
            verdict.valid = false;
        }
        for (const auto& d : json[key]) {
            if (textMember(d, "kind") != "feature_pool" && textMember(d, "kind") != "point_budget") continue;
            for (const auto& e : validateDraftChoice(d, installedVocabulary())) {
                verdict.errors.push_back("Feature pool: " + e);
                verdict.valid = false;
            }
        }
    }
    result.ok = verdict.valid;
    result.record = record;
    return result;
}

} // namespace

HomebrewViewModel::HomebrewViewModel(QObject* parent) : QObject(parent) {
    if (!ContentService::instance().problem().isEmpty()) message_ = ContentService::instance().problem();
    // another part of the window (the generic form) kept or removed something: this list is current again
    connect(&ContentService::instance(), &ContentService::contentChanged, this, [this] { reload(); });
}

void HomebrewViewModel::setFilter(const QString& type) {
    if (filter_ == type) return;
    filter_ = type;
    reload();
}

void HomebrewViewModel::reload() {
    stale_ = true;
    emit changed();
}

void HomebrewViewModel::load() const {
    if (!stale_) return;
    stale_ = false;
    records_.clear();
    counts_.clear();
    total_ = 0;
    if (auto* library = ContentService::instance().library()) {
        const auto schemas = ContentService::instance().schemas();
        for (const auto& r : library->list()) {
            const QString type = QString::fromStdString(r.type);
            counts_[type] = counts_.value(type, 0).toInt() + 1;
            ++total_;
            if (!filter_.isEmpty() && type != filter_) continue;
            QVariantMap row;
            row["type"] = type;
            row["typeLabel"] = QString::fromUtf8(typeLabel(r.type));
            row["id"] = QString::fromStdString(r.id);
            row["name"] = QString::fromStdString(r.name);
            row["summary"] = summaryOf(r);
            // content of a category the person defined: labelled by it, and edited through its schema
            const bool isCategory = schemas->isUserSchema(r.type);
            const bool isDefinition = r.type == grimoire::kSchemaRecordType;
            if (r.type == grimoire::kRulesetRecordType) {
                row["typeLabel"] = QStringLiteral("Ruleset");
                row["name"] = QString::fromStdString(textMember(r.json, "label", r.id));
                row["summary"] = QStringLiteral("Declared by a package; can be named and tagged, not played");
            } else if (isCategory) {
                const SchemaDefinition* schema = schemas->schemas().find(r.type);
                row["typeLabel"] = QString::fromStdString(schema && !schema->label.empty() ? schema->label : r.type);
                if (r.name.empty()) row["name"] = QString::fromStdString(r.id);
            } else if (isDefinition) {
                row["typeLabel"] = QStringLiteral("Category");
                row["name"] = QString::fromStdString(textMember(r.json, "label", r.id));
                row["summary"] =
                    QStringLiteral("%1 field(s)").arg(r.json.contains("fields") && r.json["fields"].is_array() ? static_cast<int>(r.json["fields"].size()) : 0);
            }
            // H02: a record's ruleset is now a free pick from the whole registry (not just 2014/2024), so an
            // unrecognized tag is shown as itself rather than being folded into one of these two labels
            {
                const QVariantMap declared = RulesetService::instance().get(QString::fromStdString(r.rulesetId));
                // a ruleset this build runs is shown by its name; a tag for one it does not stays as written
                row["ruleset"] = r.rulesetId.empty()                   ? QStringLiteral("Any ruleset")
                                 : declared.value("playable").toBool() ? declared.value("label").toString()
                                                                       : QString::fromStdString(r.rulesetId);
            }
            // a type the native builders do not make can still be kept and exported
            // subclasses have no homebrewDraft concept at all (G18 follow-up): draftFor decompiles the compiled
            // record's own levelFeatures when there is nothing saved, the same way an imported subclass with no
            // draft is still editable on the phone app
            bool editable = r.type == "feat" || r.type == "feature" || r.type == "spell" || r.type == "item" || r.type == "class" || r.type == "condition" ||
                            r.type == "spellList" || r.type == "monster" || r.type == "subrace" || r.type == "subclass";
            // so can one of these; one whose effect no builder made (a pack's own) stays as it is
            if (isOwnOption(r.type)) editable = objectMember(objectOrEmpty(r.json, "homebrewDraft"), "trait") || !objectMember(r.json, "feature");
            // a race or background can be edited here only when it was made here (its draft is kept with it) --
            // the phone app's own "no draft" fallback for these two silently wipes their real mechanics on save
            // (a live bug there, confirmed by reading it directly), so this refusal is intentionally NOT relaxed
            if (r.type == "race" || r.type == "background") editable = r.json.contains("homebrewDraft") && r.json["homebrewDraft"].is_object();
            if (isCategory || isDefinition) editable = true;
            row["editable"] = editable;
            row["generic"] = isCategory;
            row["definition"] = isDefinition;
            records_.push_back(row);
        }
    }
}

QVariantList HomebrewViewModel::categories() const {
    QVariantList out;
    const auto bundle = ContentService::instance().schemas();
    for (const auto& id : bundle->userSchemaIds()) {
        const SchemaDefinition* schema = bundle->schemas().find(id);
        if (!schema || schema->part) continue;
        QVariantMap row;
        row["id"] = QString::fromStdString(id);
        row["label"] = QString::fromStdString(schema->label.empty() ? id : schema->label);
        row["rulesetId"] = QString::fromStdString(schema->rulesetId);
        row["count"] = counts().value(QString::fromStdString(id), 0).toInt();
        row["fieldCount"] = static_cast<int>(schema->fields.size());
        out << row;
    }
    std::sort(out.begin(), out.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap().value("label").toString().localeAwareCompare(b.toMap().value("label").toString()) < 0;
    });
    return out;
}

QVariantMap HomebrewViewModel::defineCategory(const QString& schemaJson) {
    QVariantMap out;
    out["ok"] = false;
    QStringList errors;
    auto refuse = [&]() {
        out["errors"] = errors;
        return out;
    };
    auto& service = ContentService::instance();
    auto* library = service.library();
    if (!library) {
        errors << QStringLiteral("The homebrew library could not be opened on this computer.");
        return refuse();
    }
    OrderedJson document;
    try {
        document = grimoire::parseJson(schemaJson.toStdString());
    } catch (const std::exception& e) {
        errors << QStringLiteral("That is not valid JSON: %1").arg(QString::fromUtf8(e.what()));
        return refuse();
    }
    const std::string id = document.is_object() && document.contains("id") && document["id"].is_string() ? document["id"].get<std::string>() : std::string();
    if (id.empty()) {
        errors << QStringLiteral("A category needs a text id.");
        return refuse();
    }
    // check it as it would be used: with everything already defined, in place of any earlier definition of the same id
    std::vector<OrderedJson> candidate;
    for (const auto& existing : service.installedSchemas()) {
        if (textMember(existing, "id") != id) candidate.push_back(existing);
    }
    candidate.push_back(document);
    const auto before = service.schemas();
    const auto after = grimoire::buildAppSchemaBundle(candidate);
    if (!after->problem().empty()) errors << QString::fromStdString(after->problem());
    if (const grimoire::RejectedSchema* why = after->rejectionOf(id)) {
        errors << QStringLiteral("%1 cannot be used: %2.").arg(QString::fromStdString(id), QString::fromStdString(why->reason));
    }
    // what is already defined must keep working: a change that would break another category is refused
    for (const auto& r : after->rejected()) {
        if (r.id == id || before->rejectionOf(r.id)) continue;
        errors << QStringLiteral("It would stop %1 from working: %2.").arg(QString::fromStdString(r.id), QString::fromStdString(r.reason));
    }
    if (!errors.isEmpty()) return refuse();

    try {
        library->save(grimoire::kSchemaRecordType, document);
    } catch (const std::exception& e) {
        errors << QStringLiteral("It could not be saved: %1").arg(QString::fromUtf8(e.what()));
        return refuse();
    }
    message_ = QStringLiteral("Saved the category %1.").arg(QString::fromStdString(textMember(document, "label", id)));
    problems_.clear();
    service.reloadHomebrew();
    reload();
    service.announce();
    out["ok"] = true;
    out["id"] = QString::fromStdString(id);
    out["errors"] = QStringList();
    return out;
}

QString HomebrewViewModel::categoryJson(const QString& id) const {
    auto* library = ContentService::instance().library();
    if (!library) return QString();
    const auto record = library->load(grimoire::kSchemaRecordType, id.toStdString());
    return record ? QString::fromStdString(record->json.dump(2)) : QString();
}

QVariantMap HomebrewViewModel::blankTrait(const QString& name) const {
    static unsigned counter = 0;
    ++counter;
    const std::string localId = "t_" + base36(static_cast<unsigned long long>(QDateTime::currentMSecsSinceEpoch())) + "_" + std::to_string(counter);
    return toMap(newDraftTrait(name.toStdString(), localId));
}

namespace {

// a new class's fields, as the builder starts them
void blankClassFields(QVariantMap& d) {
    d["name"] = QString();
    d["hitDie"] = 8;
    d["hpAbility"] = QStringLiteral("con");
    d["description"] = QString();
    d["savingThrows"] = QVariantList();
    d["armorProfs"] = QVariantList();
    d["weaponProfs"] = QVariantList();
    d["toolProfs"] = QVariantList();
    d["startingEquipment"] = QVariantList();
    d["equipmentNotes"] = QString();
    d["multiclassArmor"] = QVariantList();
    d["multiclassWeapons"] = QVariantList();
    d["multiclassTools"] = QVariantList();
    d["multiclassNeeds"] = QVariantList();   // abilities a character needs to take this class or leave it (13 unless the author says), all or any one
    d["multiclassNeedsMinimum"] = 13;
    d["multiclassNeedsAny"] = false;
    d["isCaster"] = false;
    d["spellAbilities"] = QVariantList{"int"};
    d["spellStyle"] = QStringLiteral("full");
    d["spellPrepPolicy"] = QStringLiteral("known");
    d["spellStartLevel"] = QStringLiteral("1");
    d["spellSource"] = QStringLiteral("own");
    d["levelFeatures"] = QVariantList();
    d["asiLevels"] = QVariantList{4, 8, 12, 16, 19};
    d["subclassLevel"] = QString();
    d["levelChoices"] = QVariantList();
    d["origin"] = QVariantMap();
}

// a new monster's fields, as the builder starts them
void blankMonsterFields(QVariantMap& d) {
    d["name"] = QString();
    d["cr"] = 1;
    d["size"] = QStringLiteral("medium");
    d["type"] = QStringLiteral("humanoid");
    d["alignment"] = QStringLiteral("unaligned");
    d["stats"] = QVariantMap{{"str", "10"}, {"dex", "10"}, {"con", "10"}, {"int", "10"}, {"wis", "10"}, {"cha", "10"}};
    d["hpDice"] = QStringLiteral("2d8");
    d["hpAverage"] = QStringLiteral("9");
    d["acValue"] = QStringLiteral("12");
    d["acSource"] = QStringLiteral("natural armor");
    d["speed"] = QStringLiteral("30");
    d["savingThrows"] = QVariantList();
    d["senses"] = QString();
    d["languages"] = QString();
    d["legendaryActions"] = QString();
    d["traits"] = QVariantList();
    d["keepOriginalMechanics"] = false;
    d["origin"] = QVariantMap();
}

}   // namespace

QVariantMap HomebrewViewModel::blankDraft(const QString& type) const {
    QVariantMap d;
    d["rulesetId"] = QString();
    if (type == "feat") {
        d["name"] = QString();
        d["prerequisite"] = QString();
        d["source"] = QStringLiteral("Homebrew");
        d["sourceLink"] = QString();
        d["description"] = QString();
        d["trait"] = blankTrait("Effect");
        d["abilityChoice"] = QVariant();
        d["skillPicks"] = QVariantList();
        d["pendingChoices"] = QVariantList();
        d["keepOriginalMechanics"] = false;
    } else if (type == "feature") {
        // a standalone Feature: the same bare-feat shape minus prerequisite/ability-choice/skill-choice/pending
        // choices -- it's chosen through the ASI/feat pick flow exactly like a real feat, just with none of those
        d["name"] = QString();
        d["source"] = QStringLiteral("Homebrew");
        d["sourceLink"] = QString();
        d["description"] = QString();
        d["trait"] = blankTrait("Effect");
    } else if (type == "spell") {
        d["name"] = QString();
        d["level"] = 0;
        d["school"] = QStringLiteral("Evocation");
        d["castingTime"] = QStringLiteral("1 action");
        d["range"] = QStringLiteral("60 feet");
        d["components"] = QVariantList{"V", "S"};
        d["duration"] = QStringLiteral("Instantaneous");
        d["description"] = QString();
        d["upcast"] = QString();
        d["tiers"] = QVariantList();
        d["ritual"] = false;
        d["concentration"] = false;
        d["spellTypes"] = QVariantList();
        d["origin"] = QVariantMap();
    } else if (type == "class") {
        blankClassFields(d);
    } else if (type == "subclass") {
        d["name"] = QString();
        d["classId"] = QString();
        d["levelFeatures"] = QVariantList();
        d["levelChoices"] = QVariantList();
        d["origin"] = QVariantMap();
    } else if (type == "race") {
        d["name"] = QString();
        d["age"] = QString();
        d["size"] = QStringLiteral("Medium");
        d["speed"] = QStringLiteral("30");
        d["languages"] = QStringLiteral("Common");
        d["description"] = QString();
        d["abiBonuses"] = QVariantMap{{"str", ""}, {"dex", ""}, {"con", ""}, {"int", ""}, {"wis", ""}, {"cha", ""}};
        d["senses"] = QVariantList();
        d["movement"] = QVariantMap();
        d["traits"] = QVariantList();
        d["subraces"] = QVariantList();
        d["pendingChoices"] = QVariantList();
        d["origin"] = QVariantMap();
    } else if (type == "subrace") {
        d["name"] = QString();
        d["parentId"] = QString();
        d["abiBonuses"] = QVariantMap{{"str", ""}, {"dex", ""}, {"con", ""}, {"int", ""}, {"wis", ""}, {"cha", ""}};
        d["traits"] = QVariantList();
        d["pendingChoices"] = QVariantList();
        d["origin"] = QVariantMap();
    } else if (type == "monster") {
        blankMonsterFields(d);
    } else if (type == "spellList") {
        d["name"] = QString();
        d["description"] = QString();
        d["classId"] = QVariant();
        d["spellIds"] = QVariantList();
        d["origin"] = QVariantMap();
    } else if (type == "condition") {
        d["name"] = QString();
        d["description"] = QString();
        d["traits"] = QVariantList();
        d["keepOriginalMechanics"] = false;
        d["origin"] = QVariantMap();
    } else if (isOwnOption(type.toStdString())) {
        d["name"] = QString();
        d["description"] = QString();
        d["minLevel"] = QString();
        d["itemType"] = type.toStdString() == kInfusionRecord ? QStringLiteral("weapon") : QString();
        d["lists"] = QStringList();
        d["trait"] = blankTrait(QStringLiteral("Effect"));
    } else if (type == "background") {
        d["name"] = QString();
        d["skills"] = QVariantList();
        d["toolProfs"] = QVariantList();
        d["languages"] = QString();
        d["equipmentNote"] = QString();
        d["features"] = QVariantList();
        d["pendingChoices"] = QVariantList();
        d["origin"] = QVariantMap();
    } else {
        d["name"] = QString();
        d["cost"] = QString();
        d["weight"] = QString();
        d["description"] = QString();
        d["category"] = QStringLiteral("gear");
        d["rarity"] = QVariant();
        d["armorCategory"] = QStringLiteral("light armor");
        d["weaponProps"] = QVariantList();
        d["extraProps"] = QString();
        d["weaponClass"] = QVariant();
        d["weaponRangeSel"] = QVariant();
        d["weaponDamage"] = QVariantList{QVariantMap{{"dice", "1d8"}, {"damageType", "slashing"}}};
        d["acValue"] = QString();
        d["acAddsDex"] = false;
        d["trait"] = blankTrait("Effect");
        d["origin"] = QVariantMap();
    }
    return d;
}

QVariantMap HomebrewViewModel::draftFor(const QString& type, const QString& id) const {
    auto* library = ContentService::instance().library();
    if (!library || id.isEmpty()) return blankDraft(type);
    const auto record = library->load(type.toStdString(), id.toStdString());
    if (!record) return blankDraft(type);
    return draftFromCompiled(type, record->json, id);
}

QVariantMap HomebrewViewModel::draftFromOfficial(const QString& type, const QString& ruleset, const QString& id) const {
    if (id.isEmpty()) return blankDraft(type);
    const OrderedJson* record = ContentService::instance().catalog().findBrowsable(type.toStdString(), ruleset.toStdString(), id.toStdString());
    if (!record) return blankDraft(type);
    QVariantMap d = draftFromCompiled(type, *record, id);
    d["copyOf"] = QVariantMap{{"ruleset", ruleset}, {"id", id}};
    // a spell names the classes it belongs to, and the copy is a new one: it takes the original's spells
    if (type == "class" && d.value("spellSource").toString() == QStringLiteral("own")) d["spellSource"] = QStringLiteral("class:") + id;
    return d;
}

namespace {

// a feat's draft: the builder's own copy when the record keeps one, else what can be read back from the compiled feat
void featDraftFrom(const OrderedJson& j, QVariantMap& d) {
    if (j.contains("homebrewDraft") && j["homebrewDraft"].is_object()) {
        const QVariantMap saved = toMap(j["homebrewDraft"]);
        for (auto it = saved.begin(); it != saved.end(); ++it) {
            if (it.key() == "imageUri" || it.key() == "imageDetailUri") continue;   // the record's own pictures win over an old draft's copy
            d[it.key()] = it.value();
        }
        d["keepOriginalMechanics"] = false;
    } else {
        d["prerequisite"] = str(j, "prerequisite");
        d["source"] = str(j, "source");
        if (j.contains("origin") && j["origin"].is_object()) d["sourceLink"] = str(j["origin"], "link");
        d["description"] = str(j, "description");
        if (j.contains("abilityChoice") && j["abilityChoice"].is_object()) {
            QVariantMap a = toMap(j["abilityChoice"]);
            a["amount"] = QString::number(intMember(j["abilityChoice"], "amount", 1));
            d["abilityChoice"] = a;
        }
        if (j.contains("skillChoice") && j["skillChoice"].is_object() && j["skillChoice"].contains("picks")) {
            d["skillPicks"] = toMap(j["skillChoice"]).value("picks");
        }
        // the compiled mechanics cannot be turned back into an effect kind; they are kept unless the effect is changed
        d["keepOriginalMechanics"] = true;
    }
    d["pendingChoices"] = choiceDraftsOf(j.contains("pendingChoices") ? j["pendingChoices"] : OrderedJson::array(), "feat_choice_");
}

// a spell's draft, read back from the compiled spell
void spellDraftFrom(const OrderedJson& j, QVariantMap& d) {
    d["level"] = intMember(j, "level");
    d["school"] = str(j, "school");
    d["castingTime"] = str(j, "castingTime");
    d["range"] = str(j, "range");
    d["components"] = toMap(OrderedJson{{"v", j.contains("components") ? j["components"] : OrderedJson::array()}}).value("v");
    d["duration"] = str(j, "duration");
    d["description"] = str(j, "description");
    d["upcast"] = str(j, "upcast");
    d["ritual"] = flagMember(j, "ritual", false);
    d["concentration"] = flagMember(j, "concentration", false);
    if (j.contains("spellType")) d["spellTypes"] = toMap(OrderedJson{{"v", j["spellType"]}}).value("v");
    QVariantList tiers;
    if (j.contains("cantripScaling") && j["cantripScaling"].is_array()) {
        for (const auto& t : j["cantripScaling"]) {
            QVariantMap row;
            row["level"] = QString::number(intMember(t, "level"));
            row["dice"] = str(t, "dice");
            row["count"] = t.contains("count") ? QString::number(intMember(t, "count")) : QString();
            tiers << row;
        }
    }
    d["tiers"] = tiers;
    if (j.contains("origin") && j["origin"].is_object()) d["origin"] = toMap(j["origin"]);
}

// a class's draft, read back from the compiled class: proficiencies, multiclass needs, spellcasting, and the choices at each level
void classDraftFrom(const OrderedJson& j, const QString& id, QVariantMap& d) {
    d["hitDie"] = intMember(j, "hitDie", 8);
    if (j.contains("hpAbility")) d["hpAbility"] = str(j, "hpAbility");
    d["description"] = str(j, "description");
    for (const char* key : {"savingThrows", "armorProfs", "weaponProfs", "toolProfs", "startingEquipment", "levelFeatures"}) {
        if (j.contains(key) && j[key].is_array()) d[key] = toMap(OrderedJson{{"v", j[key]}}).value("v");
    }
    d["equipmentNotes"] = str(j, "equipmentNotes");
    if (j.contains("multiclassProficiencies") && j["multiclassProficiencies"].is_object()) {
        const OrderedJson& mc = j["multiclassProficiencies"];
        for (const auto& [key, field] :
             std::vector<std::pair<const char*, const char*>>{{"armor", "multiclassArmor"}, {"weapons", "multiclassWeapons"}, {"tools", "multiclassTools"}}) {
            if (mc.contains(key) && mc[key].is_array()) d[field] = toMap(OrderedJson{{"v", mc[key]}}).value("v");
        }
    }
    // the abilities the class needs, back to the draft's form: one alternative of several abilities is "all", several of one ability each is "any one"
    if (j.contains("multiclassPrerequisites") && j["multiclassPrerequisites"].is_array() && !j["multiclassPrerequisites"].empty()) {
        QVariantList needs;
        int minimum = 13;
        const OrderedJson& alternatives = j["multiclassPrerequisites"];
        for (const auto& option : alternatives) {
            if (!option.is_array()) continue;
            for (const auto& n : option) {
                needs.push_back(str(n, "ability"));
                if (n.contains("minimum") && n["minimum"].is_number()) minimum = n["minimum"].get<int>();
            }
        }
        d["multiclassNeeds"] = needs;
        d["multiclassNeedsMinimum"] = minimum;
        d["multiclassNeedsAny"] = alternatives.size() > 1;
    }
    const bool caster = j.contains("spellcastingAbility") || j.contains("spellcastingAbilityOptions") || j.contains("spellcastingStyle");
    d["isCaster"] = caster;
    if (j.contains("spellcastingAbilityOptions") && j["spellcastingAbilityOptions"].is_array()) {
        d["spellAbilities"] = toMap(OrderedJson{{"v", j["spellcastingAbilityOptions"]}}).value("v");
    } else if (j.contains("spellcastingAbility")) {
        d["spellAbilities"] = QVariantList{str(j, "spellcastingAbility")};
    }
    if (j.contains("spellcastingStyle")) d["spellStyle"] = str(j, "spellcastingStyle");
    if (j.contains("spellPreparationPolicy")) d["spellPrepPolicy"] = str(j, "spellPreparationPolicy");
    if (j.contains("spellcastingStartLevel")) d["spellStartLevel"] = QString::number(intMember(j, "spellcastingStartLevel", 1));
    if (j.contains("spellListSource") && j["spellListSource"].is_object()) {
        const auto& src = j["spellListSource"];
        d["spellSource"] = str(src, "kind") == "list" ? QStringLiteral("list:") + str(src, "listId") : QStringLiteral("class:") + str(src, "classId");
    }
    if (j.contains("asiLevels") && j["asiLevels"].is_array()) d["asiLevels"] = toMap(OrderedJson{{"v", j["asiLevels"]}}).value("v");
    if (j.contains("origin") && j["origin"].is_object()) d["origin"] = toMap(j["origin"]);
    {
        QVariantList drafts;
        if (j.contains("levelChoices") && j["levelChoices"].is_array()) {
            for (const auto& group : j["levelChoices"]) {
                const int level = intMember(group, "level");
                drafts << choiceDraftsOf(group.contains("choices") ? group["choices"] : OrderedJson::array(),
                                         id.toStdString() + "_l" + std::to_string(level) + "_", level);
            }
        }
        d["levelChoices"] = drafts;
    }
    // the level at which the player picks a subclass: a level choice of that kind
    if (j.contains("levelChoices") && j["levelChoices"].is_array()) {
        for (const auto& entry : j["levelChoices"]) {
            if (!entry.contains("choices") || !entry["choices"].is_array()) continue;
            for (const auto& c : entry["choices"]) {
                if (str(c, "kind") == "subclass") d["subclassLevel"] = QString::number(intMember(entry, "level"));
            }
        }
    }
}

// The traits of a monster for its builder. One that the builder's own effects made opens with them; every other opens with its name and text, and
// keeps what it does until they are changed (compileMonster).
QVariantList monsterTraitsFrom(const OrderedJson& j) {
    std::vector<std::pair<const OrderedJson*, OrderedJson>> drafts;   // a draft, and the features it makes: its own, then its parts
    for (const auto& t : arrayOrEmpty(objectOrEmpty(j, "homebrewDraft"), "traits"))
        if (builderMade(t)) drafts.emplace_back(&t, compileMonsterFields(OrderedJson{{"traits", OrderedJson::array({t})}}, textMember(j, "id"))["features"]);
    QVariantList traits;
    for (const auto& f : arrayOrEmpty(j, "features")) {
        const auto same = [&](const OrderedJson& made) {
            return textMember(made, "name") == textMember(f, "name") && textMember(made, "description") == textMember(f, "description");
        };
        const auto from = std::find_if(drafts.begin(), drafts.end(), [&](const auto& d) { return std::any_of(d.second.begin(), d.second.end(), same); });
        if (from == drafts.end()) {
            OrderedJson t = newDraftTrait(textMember(f, "name"), "t_" + textMember(f, "id"));
            t["id"] = textMember(f, "id");
            t["description"] = textMember(f, "description");
            t["mechanicsSummary"] = mechanicsKept(f);
            traits << toMap(t);
        } else if (same(from->second[0])) {
            traits << toMap(*from->first);
        }
    }
    return traits;
}

// a monster's draft, read back from the compiled monster
void monsterDraftFrom(const OrderedJson& j, QVariantMap& d) {
    if (j.contains("origin") && j["origin"].is_object()) d["origin"] = toMap(j["origin"]);
    d["cr"] = j.contains("cr") && j["cr"].is_number() ? j["cr"].get<double>() : 1.0;
    d["size"] = str(j, "size");
    d["type"] = str(j, "type");
    d["alignment"] = str(j, "alignment");
    QVariantMap stats;
    for (const char* a : {"str", "dex", "con", "int", "wis", "cha"}) {
        stats[a] =
            j.contains("stats") && j["stats"].contains(a) && j["stats"][a].is_number() ? QString::number(j["stats"][a].get<int>()) : QStringLiteral("10");
    }
    d["stats"] = stats;
    d["hpDice"] = j.contains("hp") ? str(j["hp"], "dice") : QString();
    d["hpAverage"] = j.contains("hp") && j["hp"].contains("average") && j["hp"]["average"].is_number() ? QString::number(j["hp"]["average"].get<int>())
                                                                                                       : QStringLiteral("1");
    d["acValue"] =
        j.contains("ac") && j["ac"].contains("value") && j["ac"]["value"].is_number() ? QString::number(j["ac"]["value"].get<int>()) : QStringLiteral("10");
    d["acSource"] = j.contains("ac") ? str(j["ac"], "source") : QString();
    d["speed"] = j.contains("speed") && j["speed"].is_number() ? QString::number(j["speed"].get<int>()) : QStringLiteral("0");
    d["savingThrows"] = toMap(OrderedJson{{"v", j.contains("savingThrows") ? j["savingThrows"] : OrderedJson::array()}}).value("v");
    auto joined = [&](const char* key) {
        QStringList parts;
        if (j.contains(key) && j[key].is_array())
            for (const auto& x : j[key])
                if (x.is_string()) parts << QString::fromStdString(x.get<std::string>());
        return parts.join(QStringLiteral(", "));
    };
    d["senses"] = joined("senses");
    d["languages"] = joined("languages");
    d["legendaryActions"] = j.contains("legendaryActions") && j["legendaryActions"].is_number() ? QString::number(j["legendaryActions"].get<int>()) : QString();
    d["traits"] = monsterTraitsFrom(j);
}

}   // namespace

QVariantMap HomebrewViewModel::draftFromCompiled(const QString& type, const OrderedJson& j, const QString& id) const {
    QVariantMap d = blankDraft(type);
    d["name"] = str(j, "name");
    d["rulesetId"] = str(j, "rulesetId");
    for (const char* key : kPictureKeys)
        if (j.contains(key) && j[key].is_string()) d[key] = str(j, key);

    if (type == "feat" || type == "feature") {
        featDraftFrom(j, d);
    } else if (type == "spell") {
        spellDraftFrom(j, d);
    } else if (type == "class") {
        classDraftFrom(j, id, d);
    } else if (type == "subrace") {
        d["parentId"] = str(j, "parentId");
        if (j.contains("origin") && j["origin"].is_object()) d["origin"] = toMap(j["origin"]);
        if (j.contains("homebrewDraft") && j["homebrewDraft"].is_object()) {
            const QVariantMap saved = toMap(j["homebrewDraft"]);
            if (saved.contains("abiBonuses")) d["abiBonuses"] = saved.value("abiBonuses");
            if (saved.contains("traits")) d["traits"] = saved.value("traits");
        }
        d["pendingChoices"] = choiceDraftsOf(arrayOrEmpty(j, "pendingChoices"), "race_choice_");
    } else if (type == "monster") {
        monsterDraftFrom(j, d);
    } else if (type == "spellList") {
        d["description"] = str(j, "description");
        if (j.contains("classId") && j["classId"].is_string()) d["classId"] = str(j, "classId");
        d["spellIds"] = toMap(OrderedJson{{"v", j.contains("spellIds") ? j["spellIds"] : OrderedJson::array()}}).value("v");
    } else if (isOwnOption(type.toStdString())) {
        d["description"] = str(j, "description");
        d["itemType"] = str(j, "itemType");
        if (const int level = intMember(j, "minLevel", 1); level > 1) d["minLevel"] = QString::number(level);
        d["lists"] = toMap(OrderedJson{{"v", arrayOrEmpty(j, "lists")}}).value("v");
        if (const OrderedJson* trait = objectMember(objectOrEmpty(j, "homebrewDraft"), "trait")) d["trait"] = toMap(*trait);
    } else if (type == "condition") {
        d["description"] = str(j, "description");
        if (j.contains("origin") && j["origin"].is_object()) d["origin"] = toMap(j["origin"]);
        if (j.contains("homebrewDraft") && j["homebrewDraft"].is_object() && j["homebrewDraft"].contains("traits")) {
            d["traits"] = toMap(OrderedJson{{"v", j["homebrewDraft"]["traits"]}}).value("v");
            d["keepOriginalMechanics"] = false;
        } else {
            // the compiled mechanics cannot be turned back into traits; they are kept unless the traits are changed
            d["traits"] = QVariantList();
            d["keepOriginalMechanics"] = true;
        }
    } else if (type == "race" || type == "background") {
        if (j.contains("origin") && j["origin"].is_object()) d["origin"] = toMap(j["origin"]);
        if (type == "race") {
            d["age"] = str(j, "age");
            d["size"] = str(j, "size");   // a record that says no size, speed or language is not given one
            d["speed"] = QString();
            QStringList languages;
            for (const auto& x : arrayOrEmpty(j, "languages"))
                if (x.is_string()) languages << QString::fromStdString(x.get<std::string>());
            d["languages"] = languages.join(", ");
        }
        d["pendingChoices"] =
            choiceDraftsOf(j.contains("pendingChoices") ? j["pendingChoices"] : OrderedJson::array(), type == "race" ? "race_choice_" : "background_choice_");
        if (j.contains("homebrewDraft") && j["homebrewDraft"].is_object()) {
            const QVariantMap saved = toMap(j["homebrewDraft"]);
            for (auto it = saved.begin(); it != saved.end(); ++it) {
                if (it.key() == "pendingChoices" || it.key() == "traitOwners") continue;
                d[it.key()] = it.value();
            }
        }
    } else if (type == "subclass") {
        d["classId"] = str(j, "classId");
        if (j.contains("homebrewDraft") && j["homebrewDraft"].is_object()) {
            const QVariantMap saved = toMap(j["homebrewDraft"]);
            if (saved.contains("levelFeatures")) d["levelFeatures"] = saved.value("levelFeatures");
            // levelChoices needs the same draft preservation as levelFeatures (see the matching comment where
            // this field is written, next to the other homebrewDraft assignments above) -- without this, a
            // subclass's player choices (feature pools, tool proficiencies, ...) reopened fine as compiled
            // mechanics but came back as an empty "Player choices" step in the builder every time.
            if (saved.contains("levelChoices")) d["levelChoices"] = saved.value("levelChoices");
            if (saved.contains("keptLevels")) d["keptLevels"] = saved.value("keptLevels");
        } else {
            // an imported subclass with no draft (G18 follow-up): a passthrough row per level feature, preserved
            // verbatim on an untouched save by compileSubclassFields's own passthrough check
            d["levelFeatures"] = toMap(OrderedJson{{"v", decompileSubclassLevelFeatures(j)}}).value("v");
            d["keptLevels"] = toMap(OrderedJson{{"v", decompileSubclassKeptLevels(j)}}).value("v");   // the levels with no row
        }
        if (j.contains("origin") && j["origin"].is_object()) d["origin"] = toMap(j["origin"]);
    } else if (type == "item") {
        const QVariantMap said = toMap(itemDraftOf(j, installedVocabulary()));
        for (auto it = said.begin(); it != said.end(); ++it) d[it.key()] = it.value();
    }
    if (type == "race" || type == "subrace" || type == "background") {   // what the form does not show but keeps
        const OrderedJson kept = fromElsewhere(type.toStdString(), j);
        for (const auto& [list, member] : {std::pair{"features", "keptNames"}, std::pair{"subraces", "keptSubraces"}}) {
            QStringList names;
            for (const auto& x : arrayOrEmpty(kept, list)) names << str(x, "name");
            d[member] = names;
        }
    }
    return d;
}

QVariantMap HomebrewViewModel::preview(const QString& type, const QVariantMap& draft, const QString& existingId) const {
    QVariantMap out;
    const std::string kind = type.toStdString();
    OrderedJson json = toJson(draft);
    const std::string id = existingId.isEmpty() ? std::string("preview") : existingId.toStdString();
    OrderedJson fields;
    ValidationResult verdict;
    if (kind == "feat") {
        fields = compileFeatFields(json, id, nullptr, installedVocabulary());
        verdict = validateFeat(fields);
    } else if (kind == "feature") {
        fields = compileFeatFields(json, id, nullptr, installedVocabulary());
        verdict = validateFeat(fields);
    } else if (kind == "spell") {
        fields = compileSpellFields(json, id);
        verdict = validateSpell(fields);
    } else if (kind == "item") {
        auto* library = ContentService::instance().library();
        const auto start = library && !existingId.isEmpty() ? library->load(kind, id) : copiedRecord(kind, json, id);
        fields = start ? editItemFields(start->json, json, installedVocabulary()) : compileItemFields(json, id);
        verdict = validateItem(fields);
    } else if (kind == "class") {
        fields = compileClassFields(json, id, installedVocabulary());
        fields["features"] = OrderedJson::array();
        verdict = validateClass(fields);
    } else if (kind == "race") {
        fields = compileRaceFields(json, id, installedVocabulary());
        verdict = validateRace(fields);
    } else if (kind == "background") {
        fields = compileBackgroundFields(json, id, installedVocabulary());
        verdict = validateRace(fields);
    } else if (kind == "condition") {
        fields = compileConditionFields(json, id);
        verdict = validateRace(fields);
    } else if (kind == "spellList") {
        fields = compileSpellListFields(json, id);
        verdict = validateSpellList(fields);
    } else if (kind == "monster") {
        fields = compileMonster(json, id, nullptr);
        verdict = validateMonster(fields);
    } else if (kind == "subrace") {
        fields = compileSubraceFields(json, textMember(json, "parentId"), installedVocabulary());
        verdict = validateRace(fields);
    } else if (isOwnOption(kind)) {
        fields = kind == kInfusionRecord ? compileInfusionFields(json, id) : compileOptionFields(json, id);
        verdict = validateOwnOption(kind, json);
    } else {
        const OrderedJson* parent = ContentService::instance().catalog().findClass(textMember(json, "classId"));
        const int die = parent && parent->contains("hitDie") && (*parent)["hitDie"].is_number() ? (*parent)["hitDie"].get<int>() : 8;
        fields = compileSubclassFields(json, id, die, installedVocabulary());
        verdict = validateSubclass(fields);
    }
    QStringList effects;
    if (kind == "feat" || kind == "feature" || isOwnOption(kind)) effects = effectLines(fields["feature"]);
    else if (kind == "item") {
        for (const auto& f : arrayOrEmpty(fields, "features")) effects << effectLines(f);
    } else if (kind == "class") {
        const OrderedJson progression = buildProgressionFromClass(fields);
        const QString casting = fields.contains("spellcastingStyle") ? QStringLiteral("Casts as a %1 caster from level %2.")
                                                                           .arg(str(fields, "spellcastingStyle"))
                                                                           .arg(intMember(fields, "spellcastingStartLevel", 1))
                                                                     : QString();
        if (!casting.isEmpty()) effects << casting;
        effects << progressionLines(progression["entries"]);
    } else if (kind == "subclass") {
        effects << progressionLines(fields["entries"]);
    } else if (kind == "subrace") {
        if (fields.contains("features") && fields["features"].is_array()) {
            for (const auto& f : fields["features"]) effects << str(f, "name") + ": " + str(f, "description");
        }
    } else if (kind == "monster") {
        if (fields.contains("features") && fields["features"].is_array()) {
            for (const auto& f : fields["features"]) {
                effects << str(f, "name");
                for (const QString& line : effectLines(f)) effects << QStringLiteral("    ") + line;
            }
        }
    } else if (kind == "spellList") {
        // the spells by level, as the library names them
        const std::string ruleset = textMember(fields, "rulesetId").empty() ? std::string("dnd5e-2014") : textMember(fields, "rulesetId");
        std::map<int, QStringList> byLevel;
        if (fields.contains("spellIds") && fields["spellIds"].is_array()) {
            for (const auto& sid : fields["spellIds"]) {
                if (!sid.is_string()) continue;
                const OrderedJson* spell = ContentService::instance().catalog().findSpell(sid.get<std::string>(), ruleset);
                byLevel[spell ? intMember(*spell, "level") : 99]
                    << (spell ? str(*spell, "name") : QString::fromStdString(sid.get<std::string>()) + QStringLiteral(" (not in the installed content)"));
            }
        }
        for (const auto& [level, names] : byLevel) {
            effects << (level == 0    ? QStringLiteral("Cantrips")
                        : level == 99 ? QStringLiteral("Unknown")
                                      : QStringLiteral("Level %1").arg(level)) +
                           QStringLiteral(": ") + names.join(", ");
        }
    } else if (kind == "condition") {
        if (fields.contains("features") && fields["features"].is_array()) {
            for (const auto& f : fields["features"]) {
                effects << str(f, "name");
                for (const QString& line : effectLines(f)) effects << QStringLiteral("    ") + line;
            }
        }
    } else if (kind == "race" || kind == "background") {
        if (fields.contains("features") && fields["features"].is_array()) {
            for (const auto& f : fields["features"]) effects << str(f, "name") + ": " + str(f, "description");
        }
        if (fields.contains("subraces") && fields["subraces"].is_array()) {
            for (const auto& sr : fields["subraces"]) effects << QStringLiteral("Subrace %1 (%2 features)").arg(str(sr, "name")).arg(sr["features"].size());
        }
    }
    out["errors"] = toList(verdict.errors);
    out["warnings"] = toList(verdict.warnings);
    out["effects"] = effects;
    return out;
}

QVariantMap HomebrewViewModel::save(const QString& type, const QVariantMap& draft, const QString& existingId) {
    QVariantMap out;
    auto& service = ContentService::instance();
    auto* library = service.library();
    if (!library) {
        out["ok"] = false;
        out["errors"] = QStringList{QStringLiteral("The homebrew library could not be opened on this computer.")};
        return out;
    }
    const std::string kind = type.toStdString();
    OrderedJson json = toJson(draft);
    std::optional<HomebrewRecord> existing;
    if (!existingId.isEmpty()) existing = library->load(kind, existingId.toStdString());

    // the id: kept for an edit; for a new one made from the name, never one the packs or the library already use
    std::string id;
    if (existing) {
        id = existing->id;
    } else {
        const std::string name = textMember(json, "name");
        if (kind == "subrace") {
            const OrderedJson compiled = compileSubraceFields(json, textMember(json, "parentId"), installedVocabulary());
            id = textMember(compiled, "id");
            if (library->load(kind, id)) {
                out["ok"] = false;
                out["errors"] = QStringList{QStringLiteral("A subrace with that name already exists for this species.")};
                return out;
            }
        } else if (kind == "item") {
            id = "hb_" + (toId(name).empty() ? std::string("item") : toId(name)) + "_" +
                 base36(static_cast<unsigned long long>(QDateTime::currentMSecsSinceEpoch()));
        } else {
            std::string base = toId(name);
            if (base.empty()) base = "homebrew_" + kind;
            auto taken = [&](const std::string& candidate) {
                if (library->load(kind, candidate)) return true;
                if (kind == "feat" || kind == "feature") return service.catalog().findFeatOrStandaloneFeature(candidate, std::string()).has_value();
                if (kind == "class") return service.catalog().findClass(candidate) != nullptr;
                if (kind == "subclass") return service.catalog().findSubclass(std::string(), candidate) != nullptr;
                if (kind == "race" || kind == "background") return service.catalog().packHasRecord(kind, candidate);
                if (kind == "condition") return service.catalog().findCondition(candidate, std::string()) != nullptr;
                if (kind == "spellList" || kind == kOptionRecord) return false;   // only ever the person's own
                if (kind == kInfusionRecord) return service.catalog().findInfusion(candidate) != nullptr;
                if (kind == "monster") return service.catalog().findRecord(kind, candidate) != nullptr;
                return service.catalog().findSpell(candidate, std::string()) != nullptr;
            };
            id = base;
            for (int n = 2; taken(id); ++n) id = base + "_" + std::to_string(n);
        }
    }

    if (!existing) existing = copiedRecord(kind, json, id);
    const Assembled assembled = assemble(kind, json, existing, id, service.catalog());
    out["errors"] = toList(assembled.verdict.errors);
    out["warnings"] = toList(assembled.verdict.warnings);
    if (!assembled.ok) {
        out["ok"] = false;
        return out;
    }
    OrderedJson record = assembled.record;
    try {
        library->save(kind, record);
    } catch (const std::exception& e) {
        out["ok"] = false;
        out["errors"] = QStringList{QStringLiteral("Could not save: %1").arg(e.what())};
        return out;
    }
    service.reloadHomebrew();
    message_ = QStringLiteral("Saved %1.").arg(str(record, "name"));
    reload();
    service.announce();
    out["ok"] = true;
    out["id"] = QString::fromStdString(id);
    return out;
}

QVariantMap HomebrewViewModel::test(const QString& type, const QVariantMap& draft, const QString& existingId, int level) const {
    QVariantMap out;
    auto& service = ContentService::instance();
    const std::string kind = type.toStdString();
    OrderedJson json = toJson(draft);
    std::optional<HomebrewRecord> existing;
    if (!existingId.isEmpty() && service.library()) existing = service.library()->load(kind, existingId.toStdString());
    const std::string base = toId(textMember(json, "name"));
    const std::string id = existing ? existing->id : "homebrew_test_" + (base.empty() ? kind : base);

    if (!existing) existing = copiedRecord(kind, json, id);
    const Assembled assembled = assemble(kind, json, existing, id, service.catalog(), true);
    out["errors"] = toList(assembled.verdict.errors);
    out["warnings"] = toList(assembled.verdict.warnings);
    out["rows"] = QStringList();
    out["notes"] = QStringList();
    if (!assembled.record.is_object()) {
        out["ok"] = false;
        return out;
    }
    // an option is the one feature it gives
    const PreviewResult preview = previewHomebrew(kind == kOptionRecord ? "feature" : kind, assembled.record, service.catalog(), std::clamp(level, 1, 20));
    if (!preview.ok) {
        out["ok"] = false;
        out["errors"] = QStringList{QString::fromStdString(preview.error)};
        return out;
    }
    out["ok"] = true;
    out["valid"] = assembled.ok;
    out["rows"] = toList(preview.rows);
    out["notes"] = toList(preview.notes);
    return out;
}

QVariantList HomebrewViewModel::findSpells(const QString& query, const QString& rulesetId, const QString& wanted) const {
    QVariantList out;
    const QString needle = query.trimmed().toLower();
    const std::string ruleset = rulesetId.isEmpty() ? std::string("dnd5e-2014") : rulesetId.toStdString();
    std::vector<const OrderedJson*> hits;
    for (const OrderedJson* spell : ContentService::instance().catalog().spellsFor(ruleset)) {
        const int level = intMember(*spell, "level");
        if ((wanted == QStringLiteral("cantrip")) != (level == 0)) continue;
        if (str(*spell, "name").toLower().contains(needle)) hits.push_back(spell);
    }
    std::sort(hits.begin(), hits.end(), [](const OrderedJson* a, const OrderedJson* b) { return str(*a, "name") < str(*b, "name"); });
    for (size_t i = 0; i < hits.size() && i < 600; ++i) {
        QVariantMap row;
        row["id"] = str(*hits[i], "id");
        row["name"] = str(*hits[i], "name");
        row["level"] = intMember(*hits[i], "level");
        row["castingTime"] = str(*hits[i], "castingTime");
        out << row;
    }
    return out;
}

QVariantMap HomebrewViewModel::blankChoice(const QString& kind) const {
    static unsigned counter = 0;
    ++counter;
    QVariantMap d;
    d["localId"] = QStringLiteral("choice_%1_%2").arg(QString::number(QDateTime::currentMSecsSinceEpoch(), 36)).arg(counter);
    d["kind"] = kind;
    d["count"] = QStringLiteral("1");
    d["prompt"] = QString();
    if (kind == QStringLiteral("spell")) {   // no lists: the class's own; no levels: what the slots reach
        d["spellLists"] = QVariantList();
        d["spellLevels"] = QVariantList();
        return d;
    }
    if (kind == QStringLiteral("feature_pool")) {
        d["options"] = QVariantList();
        d["replaceTiming"] = QString();
        d["replaceRule"] = QString();
        return d;
    }
    if (kind == QStringLiteral("point_budget")) {
        d["budget"] = QStringLiteral("5");
        d["costPerStep"] = QStringLiteral("1");
        d["spendAll"] = false;
        d["options"] = QVariantList();
        d["replaceTiming"] = QString();
        d["replaceRule"] = QString();
        return d;
    }
    d["poolMode"] = QStringLiteral("all");
    d["categories"] = QVariantList();
    d["restrictedIds"] = QVariantList();
    return d;
}

QStringList HomebrewViewModel::choiceErrors(const QVariantMap& draft) const { return toList(validateDraftChoice(toJson(draft), installedVocabulary())); }

QVariantList HomebrewViewModel::choiceOptions(const QString& kind) const {
    if (kind == QStringLiteral("spell")) return parentClasses();   // a spell pick's lists are the classes' (a spell names the classes whose list it is on)
    if (kind != QStringLiteral("tool") && kind != QStringLiteral("language")) return RulesetService::instance().skills();
    QVariantList out;
    const dnd5e::Vocabulary vocabulary = installedVocabulary();   // the one the compiler checks a choice's pool against
    const auto& registry = kind == QStringLiteral("tool") ? vocabulary.tools : vocabulary.languages;
    for (const auto& e : registry) {
        QVariantMap row;
        row["id"] = QString::fromStdString(e.id);
        row["label"] = QString::fromStdString(e.name);
        row["category"] = QString::fromStdString(e.group);
        out << row;
    }
    return out;
}

QVariantList HomebrewViewModel::choiceCategories(const QString& kind) const {
    QVariantList out;
    static const std::map<std::string, std::string> labels = {
        {"artisan", "Artisan's tools"}, {"gaming_set", "Gaming sets"}, {"musical_instrument", "Musical instruments"}, {"other", "Other"}, {"common", "Common"},
        {"exotic", "Exotic"},           {"secret", "Secret"}};
    const dnd5e::Vocabulary vocabulary = installedVocabulary();   // the one the compiler checks a choice's pool against
    const auto& order = kind == QStringLiteral("tool")       ? vocabulary.toolGroups
                        : kind == QStringLiteral("language") ? vocabulary.languageGroups
                                                             : std::vector<std::string>();
    for (const auto& c : order) {
        QVariantMap row;
        row["id"] = QString::fromStdString(c);
        auto it = labels.find(c);
        // a pack's own group by its words ("star_charts": "Star charts")
        QString words = QString::fromStdString(c).replace(QLatin1Char('_'), QLatin1Char(' '));
        if (!words.isEmpty()) words[0] = words[0].toUpper();
        row["label"] = it != labels.end() ? QString::fromStdString(it->second) : words;
        out << row;
    }
    return out;
}

QVariantList HomebrewViewModel::findAnySpells(const QString& query, const QString& rulesetId) const {
    QVariantList out;
    const QString needle = query.trimmed().toLower();
    const std::string ruleset = rulesetId.isEmpty() ? std::string("dnd5e-2014") : rulesetId.toStdString();
    std::vector<const OrderedJson*> hits;
    for (const OrderedJson* spell : ContentService::instance().catalog().spellsFor(ruleset)) {
        if (needle.isEmpty() || str(*spell, "name").toLower().contains(needle)) hits.push_back(spell);
    }
    std::sort(hits.begin(), hits.end(), [](const OrderedJson* a, const OrderedJson* b) {
        const int la = intMember(*a, "level"), lb = intMember(*b, "level");
        return la != lb ? la < lb : str(*a, "name") < str(*b, "name");
    });
    for (size_t i = 0; i < hits.size() && i < 80; ++i) {
        QVariantMap row;
        row["id"] = str(*hits[i], "id");
        row["name"] = str(*hits[i], "name");
        row["level"] = intMember(*hits[i], "level");
        row["school"] = str(*hits[i], "school");
        out << row;
    }
    return out;
}

QVariantList HomebrewViewModel::spellInfo(const QStringList& ids, const QString& rulesetId) const {
    QVariantList out;
    const std::string ruleset = rulesetId.isEmpty() ? std::string("dnd5e-2014") : rulesetId.toStdString();
    for (const QString& id : ids) {
        const OrderedJson* spell = ContentService::instance().catalog().findSpell(id.toStdString(), ruleset);
        QVariantMap row;
        row["id"] = id;
        row["known"] = spell != nullptr;
        row["name"] = spell ? str(*spell, "name") : id;
        row["level"] = spell ? intMember(*spell, "level") : 0;
        out << row;
    }
    return out;
}

QVariantList HomebrewViewModel::speciesFor(const QString& rulesetId) const {
    QVariantList out;
    for (const OrderedJson* race : ContentService::instance().catalog().recordsFor("race", rulesetId.toStdString())) {
        const bool is2024 = str(*race, "rulesetId") == QStringLiteral("dnd5e-2024") || str(*race, "id").endsWith(QStringLiteral("_2024"));
        out.push_back(QVariantMap{{"id", str(*race, "id")}, {"label", str(*race, "name") + (is2024 ? QStringLiteral(" (5.5e)") : QString())}});
    }
    return out;
}

QVariantList HomebrewViewModel::spellLists(const QString& rulesetId) const {
    QVariantList out;
    for (const OrderedJson* list : ContentService::instance().catalog().recordsFor("spellList", rulesetId.toStdString())) {
        QVariantMap row;
        row["id"] = str(*list, "id");
        row["label"] = str(*list, "name");
        out << row;
    }
    return out;
}

QVariantList HomebrewViewModel::classResourceChoices(const QString& classId) const {
    QVariantList out;
    const OrderedJson* cls = ContentService::instance().catalog().findClass(classId.toStdString());
    if (!cls) return out;
    for (const auto& choice : grimoire::classResourceChoices(*cls)) {
        out << QVariantMap{{"id", QString::fromStdString(choice.id)}, {"label", QString::fromStdString(choice.label)}};
    }
    return out;
}

QVariantList HomebrewViewModel::parentClasses() const {
    QVariantList out;
    for (const OrderedJson* cls : ContentService::instance().catalog().classesFor(std::string())) {
        QVariantMap row;
        row["id"] = str(*cls, "id");
        row["label"] = withEdition(*cls);
        out << row;
    }
    return out;
}

QVariantList HomebrewViewModel::optionLists() const {
    const ItemCatalog& catalog = ContentService::instance().catalog();
    std::vector<OptionListOwner> owners;
    for (const OrderedJson* cls : catalog.classesFor(std::string())) {
        owners.push_back({withEdition(*cls).toStdString(), classProgression(*cls)});
        for (const OrderedJson* sub : catalog.subclassesOf(textMember(*cls, "id")))
            owners.push_back({withEdition(*sub).toStdString(), arrayOrEmpty(*sub, "entries")});
    }
    QVariantList out;
    for (const OptionList& list : optionListsOf(owners)) out << QVariantMap{{"label", QString::fromStdString(list.label)}, {"ids", toList(list.ids)}};
    return out;
}

QVariantMap HomebrewViewModel::pictureFrom(const QUrl& file) const {
    const PreparedPicture picture = preparePicture(file.isLocalFile() ? file.toLocalFile() : file.toString());
    return QVariantMap{{"ok", picture.ok}, {"error", picture.error}, {"iconUri", picture.iconUri}, {"detailUri", picture.detailUri}};
}

namespace {

const char* const kChoiceNames[] = {"keep_local", "replace", "copy"};

QString choiceName(grimoire::ImportChoice c) { return QString::fromLatin1(kChoiceNames[static_cast<int>(c)]); }

std::optional<grimoire::ImportChoice> choiceFrom(const QString& s) {
    if (s == QLatin1String("keep_local")) return grimoire::ImportChoice::KeepLocal;
    if (s == QLatin1String("replace")) return grimoire::ImportChoice::Replace;
    if (s == QLatin1String("copy")) return grimoire::ImportChoice::Copy;
    return std::nullopt;
}

// the plural label the review groups a type under
QString pluralLabel(const std::string& type) {
    if (type == "race") return QStringLiteral("Species");
    if (type == "subrace") return QStringLiteral("Subraces");
    if (type == "class") return QStringLiteral("Classes");
    if (type == "subclass") return QStringLiteral("Subclasses");
    if (type == "background") return QStringLiteral("Backgrounds");
    if (type == "feat") return QStringLiteral("Feats");
    if (type == "feature") return QStringLiteral("Features");
    if (type == "spell") return QStringLiteral("Spells");
    if (type == "item") return QStringLiteral("Items");
    if (type == "monster") return QStringLiteral("Monsters");
    if (type == "condition") return QStringLiteral("Conditions");
    if (type == "spellList") return QStringLiteral("Spell lists");
    if (type == kInfusionRecord) return QStringLiteral("Infusions");
    if (type == kOptionRecord) return QStringLiteral("Class options");
    return QStringLiteral("Other");
}

}   // namespace

HomebrewViewModel::~HomebrewViewModel() = default;

namespace {

std::string characterStorePath() {
    const QString override = qEnvironmentVariable("GRIMOIRE_CHARACTER_DB");
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    return (override.isEmpty() ? dir + "/characters.db" : override).toStdString();
}

// every saved character as (name, document text); one that cannot be read is skipped
std::vector<std::pair<std::string, std::string>> savedCharacters() {
    std::vector<std::pair<std::string, std::string>> out;
    try {
        grimoire::CharacterStore characters(characterStorePath());
        for (const auto& s : characters.list()) {
            if (const auto text = characters.load(s.id)) out.emplace_back(s.name, *text);
        }
    } catch (const std::exception&) {}
    return out;
}

grimoire::CampaignBook savedCampaigns() {
    try {
        const QString path = LiveSession::campaignsPath();
        QFile in(path);
        if (!path.isEmpty() && in.open(QIODevice::ReadOnly)) return grimoire::CampaignBook::fromJson(grimoire::parseJson(in.readAll().toStdString()));
    } catch (const std::exception&) {}
    return {};
}

// the characters and campaigns that mention a record, by name: how a replacement is found to matter to someone
std::vector<std::string> usersOf(const std::string& id) {
    std::vector<std::string> names;
    for (const auto& [name, text] : savedCharacters()) {
        try {
            if (grimoire::documentMentions(grimoire::parseJson(text), id)) names.push_back(name);
        } catch (const std::exception&) {}
    }
    for (const auto& c : savedCampaigns().campaigns) {
        for (const auto& e : c.encounters) {
            if (!e.data.is_null() && grimoire::documentMentions(e.data, id)) names.push_back(c.name + ": " + e.name);
        }
    }
    return names;
}

// everything that holds references to content, for the report of what stopped resolving (CONTENT-REMOVE-001); read only
std::vector<grimoire::Holder> contentHolders() {
    std::vector<grimoire::Holder> out;
    for (const auto& [name, text] : savedCharacters()) {
        auto parsed = grimoire::CharacterDocument::parse(text);
        if (parsed.ok()) out.push_back({"character", name, parsed.document->entity(), {}});
    }
    for (const auto& c : savedCampaigns().campaigns) {
        OrderedJson fights = OrderedJson::array();
        for (const auto& e : c.encounters) {
            if (!e.data.is_null()) fights.push_back(e.data);
        }
        const grimoire::PackagePolicy policy = grimoire::packagePolicyFromCampaignRules(c.rules);
        std::vector<std::string> required;
        for (const auto& r : policy.required) required.push_back(r.packageId);
        for (const auto& r : policy.core) required.push_back(r.packageId);
        out.push_back({"campaign", c.name, fights, required});
    }
    return out;
}

// how a character really resolves against the content that is left: a pinned one from the revisions it keeps, as its sheet does, so that a record
// taken out of the library does not read as missing to a character that carries its own kept copy (MIG-018)
grimoire::ResolveFn pinnedResolver() {
    auto store = std::make_shared<std::unique_ptr<grimoire::CharacterStore>>();   // opened when the first pinned character asks
    return [store](const grimoire::Holder& holder, const grimoire::ItemCatalog& after) {
        grimoire::ItemCatalog resolved = after;
        try {
            const auto lock = grimoire::pinnedLockOf(holder.document);
            if (!lock) return resolved;
            if (!*store) *store = std::make_unique<grimoire::CharacterStore>(characterStorePath());
            grimoire::applyPinnedContent(resolved, lock->rulesetId, grimoire::resolvePinnedContent(holder.document, after, **store));
        } catch (const std::exception&) {}
        return resolved;
    };
}

QVariantList affectedList(const std::vector<grimoire::Affected>& affected) {
    QVariantList out;
    for (const auto& a : affected) {
        QVariantMap row;
        row["kind"] = QString::fromStdString(a.kind);
        row["name"] = QString::fromStdString(a.name);
        QStringList items;
        for (const auto& i : a.items) items << QString::fromStdString(i);
        row["items"] = items;
        out.push_back(row);
    }
    return out;
}

// one line for the status bar: each character or campaign and what it can no longer find
QString affectedLine(const std::vector<grimoire::Affected>& affected) {
    QStringList parts;
    for (const auto& a : affected) {
        QStringList items;
        for (const auto& i : a.items) items << QString::fromStdString(i);
        parts << QStringLiteral("%1 (%2)").arg(QString::fromStdString(a.name), items.join(QStringLiteral(", ")));
    }
    return parts.join(QStringLiteral("; "));
}

// a record is available when an official pack has it, or it is stored and not switched off with its package
std::function<bool(const std::string&, const std::string&)> availableRecords(grimoire::HomebrewStore& library, const grimoire::ItemCatalog& catalog) {
    auto hidden = std::make_shared<std::set<grimoire::RecordRef>>(grimoire::hiddenRecords(library.listInstalledPackages()));
    return [&library, &catalog, hidden](const std::string& type, const std::string& id) {
        return catalog.packHasRecord(type, id) || (library.load(type, id).has_value() && hidden->count({type, id}) == 0);
    };
}

// the installed pack a reviewed file updates: the one it is kept under (the same id and author, packageRowId), else the one whose id it claims
std::optional<grimoire::InstalledPackage> packageUpdatedBy(const grimoire::PackagePreview& preview) {
    auto* library = ContentService::instance().library();
    const std::string packageId = textMember(preview.pack, "packageId");
    if (!library || packageId.empty()) return std::nullopt;
    const auto installed = library->listInstalledPackages();
    for (const std::string& want : {grimoire::packageRowId(installed, packageId, preview.author), packageId})
        for (const auto& pkg : installed)
            if (pkg.id == want) return pkg;
    return std::nullopt;
}

// a pack of this id is installed already: the review offers Update (the default is the safer "keep both" copy, as before) or a second copy
QVariantMap updateOffer(const grimoire::PackagePreview& preview) {
    QVariantMap update;
    update["available"] = false;
    if (const auto found = packageUpdatedBy(preview)) {
        const grimoire::InstalledPackage& pkg = *found;
        update["available"] = true;
        update["installedAuthor"] = QString::fromStdString(pkg.author);
        update["incomingAuthor"] = QString::fromStdString(preview.author);
        update["sameAuthor"] = pkg.author == preview.author;   // a pack that only claims the id of one installed is told apart by this
        update["installedVersion"] = QString::fromStdString(pkg.packageVersion);
        update["incomingVersion"] = QString::fromStdString(preview.version);
        update["newer"] = grimoire::compareVersions(preview.version, pkg.packageVersion) > 0;
        std::set<std::string> incoming;
        for (const auto& e : preview.entries) incoming.insert(e.type + ":" + e.id());
        for (const auto& e : preview.identical) incoming.insert(e.type + ":" + e.id);
        QStringList dropped;
        for (const auto& ref : pkg.itemRefs) {
            if (!ref.is_object() || !ref.contains("type") || !ref["type"].is_string() || !ref.contains("id") || !ref["id"].is_string()) continue;
            const std::string key = ref["type"].get<std::string>() + ":" + ref["id"].get<std::string>();
            if (!incoming.count(key)) dropped << QString::fromStdString(key);
        }
        update["dropped"] = dropped;   // records the installed version had and this one does not: kept where they are, not removed
    }
    return update;
}

// what counts as official content on this computer: a pack's record, else a built-in one the person's homebrew has not replaced. The import
// review (a record of an official id is a conflict) and the package builder (an official dependency travels as a reference) ask the same.
grimoire::OfficialLookup officialLookupFor(const grimoire::ItemCatalog& catalog) {
    return [&catalog](const std::string& type, const std::string& id) {
        if (catalog.packHasRecord(type, id)) return true;
        if (catalog.isHomebrew(type, id)) return false;
        if (type == "class") return catalog.findClass(id) != nullptr;
        if (type == "subclass") return catalog.findSubclass(std::string(), id) != nullptr;
        if (type == "feat") return catalog.findFeat(id, std::string()) != nullptr;
        if (type == "condition") return catalog.findCondition(id, std::string()) != nullptr;
        if (type == "spell") return catalog.findSpell(id, std::string()) != nullptr;
        if (type == "item") return catalog.find(id) != nullptr;
        if (type == "monster") return catalog.findRecord(type, id) != nullptr;
        return false;
    };
}

}   // namespace

// what the package holds, by type, with the entries it brought in only as requirements kept apart
QVariantList HomebrewViewModel::reviewGroups(const grimoire::PackagePreview& preview, bool dependencies) const {
    std::map<std::string, std::vector<QString>> byType;
    for (const auto& e : preview.entries) {
        auto it = preview.included.find(e.type + ":" + e.id());
        const bool isDependency = it != preview.included.end() && it->second == "dependency";
        if (isDependency != dependencies) continue;
        byType[e.type].push_back(QString::fromStdString(e.name()));
    }
    QVariantList out;
    static const char* order[] = {"race",  "subrace", "class",   "subclass",  "background", "feat",          "feature",
                                  "spell", "item",    "monster", "condition", "spellList",  kInfusionRecord, kOptionRecord};
    for (const char* type : order) {
        auto it = byType.find(type);
        if (it == byType.end()) continue;
        std::sort(it->second.begin(), it->second.end(), [](const QString& a, const QString& b) { return a.localeAwareCompare(b) < 0; });
        QVariantMap g;
        g["label"] = pluralLabel(type);
        g["names"] = QStringList(it->second.begin(), it->second.end());
        out << g;
    }
    // a type with no table here (content a package carried in genericDefinitions) is listed too, under its own name,
    // instead of being counted in the total and then left out of the groups
    for (auto& [type, names] : byType) {
        if (std::find_if(std::begin(order), std::end(order), [&](const char* known) { return type == known; }) != std::end(order)) continue;
        std::sort(names.begin(), names.end(), [](const QString& a, const QString& b) { return a.localeAwareCompare(b) < 0; });
        QString label = QString::fromStdString(type);
        if (!label.isEmpty()) label[0] = label[0].toUpper();
        // a category the schemas describe is called what its definition calls it; anything else stays "(custom type)"
        QString suffix = QStringLiteral(" (custom type)");
        if (type == grimoire::kSchemaRecordType) {
            label = QStringLiteral("Category definitions");
            suffix.clear();
        } else if (type == grimoire::kRulesetRecordType) {
            label = QStringLiteral("Ruleset declarations");
            suffix.clear();
        } else if (review_->checks.bundle) {
            if (const SchemaDefinition* schema = review_->checks.bundle->schemas().find(type)) {
                label = QString::fromStdString(schema->label.empty() ? type : schema->label);
                suffix.clear();
            }
        }
        QVariantMap g;
        g["label"] = label + suffix;
        g["names"] = QStringList(names.begin(), names.end());
        out << g;
    }
    return out;
}

void HomebrewViewModel::rebuildImportReview() {
    QVariantMap m;
    if (!review_) {
        m["open"] = false;
        importReview_ = m;
        emit importReviewChanged();
        return;
    }
    const grimoire::ImportReview& review = *review_->review;
    const grimoire::PackagePreview& preview = review.preview();
    m["open"] = review.state() == grimoire::ImportReview::State::Reviewing;
    m["fileName"] = reviewFile_;
    m["note"] = reviewNote_;
    m["pictureWarning"] = reviewPictures_;
    QStringList blocking;
    for (const auto& b : preview.blocking) blocking << QString::fromStdString(b);
    m["blocking"] = blocking;
    m["name"] = QString::fromStdString(preview.name.empty() ? preview.suggestedName : preview.name);
    m["version"] = QString::fromStdString(preview.version);
    m["author"] = QString::fromStdString(preview.author);
    m["description"] = QString::fromStdString(preview.description);
    m["charactersInFile"] = preview.charactersInFile;
    QStringList rulesets;
    for (const auto& r : preview.rulesets) rulesets << QString::fromStdString(r);
    m["rulesets"] = rulesets;
    QStringList issues;
    for (const auto& i : preview.issues) issues << QString::fromStdString(i.message);
    m["issues"] = issues;

    m["update"] = updateOffer(preview);

    m["content"] = reviewGroups(preview, false);
    m["dependencies"] = reviewGroups(preview, true);
    m["total"] = static_cast<int>(preview.entries.size());
    // a conflict row names its type the way the person sees it: a built-in type by its usual name, a defined category by its label
    auto rowLabel = [&](const std::string& type) {
        if (std::string(typeLabel(type)) != "Other") return QString::fromUtf8(typeLabel(type));
        if (type == grimoire::kSchemaRecordType) return QStringLiteral("Category");
        if (type == grimoire::kRulesetRecordType) return QStringLiteral("Ruleset");
        if (review_->checks.bundle) {
            if (const SchemaDefinition* schema = review_->checks.bundle->schemas().find(type)) {
                return QString::fromStdString(schema->label.empty() ? type : schema->label);
            }
        }
        return QString::fromUtf8(typeLabel(type));
    };

    // a record of a category imported as a copy goes with the copy (planImport): not skipped, and nothing to ask about it
    QVariantList identical;
    for (const auto& c : preview.identical) {
        if (review.categoryCopied(c.type)) continue;
        QVariantMap row;
        row["typeLabel"] = rowLabel(c.type);
        row["id"] = QString::fromStdString(c.id);
        row["name"] = QString::fromStdString(c.incomingName);
        identical << row;
    }
    m["identical"] = identical;

    const auto inUse = review.replacementsInUse();
    QVariantList conflicts;
    for (const auto& c : preview.conflicts) {
        const std::string key = c.type + ":" + c.id;
        QVariantMap row;
        row["key"] = QString::fromStdString(key);
        row["typeLabel"] = rowLabel(c.type);
        row["id"] = QString::fromStdString(c.id);
        row["localName"] = QString::fromStdString(c.localName);
        row["incomingName"] = QString::fromStdString(c.incomingName);
        row["official"] = c.official;   // the id is official content's, none of the person's
        row["choice"] = choiceName(review.choiceFor(key));
        row["withCopy"] = review.categoryCopied(c.type);
        QStringList users;
        for (const auto& u : inUse) {
            if (u.type == c.type && u.id == c.id) {
                for (const auto& name : u.usedBy) users << QString::fromStdString(name);
            }
        }
        row["usedBy"] = users;
        conflicts << row;
    }
    m["conflicts"] = conflicts;
    m["needsAcknowledgement"] = review.needsAcknowledgement();
    m["acknowledged"] = review.acknowledged();
    // how many records saving now would write
    m["toSave"] = static_cast<int>(review.plan().toSave.size());
    importReview_ = m;
    emit importReviewChanged();
}

void HomebrewViewModel::reviewPackage(const QUrl& file) {
    problems_.clear();
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        message_ = QStringLiteral("Could not open %1").arg(path);
        emit changed();
        return;
    }
    reviewPackageText(QString::fromStdString(in.readAll().toStdString()), QFileInfo(path).fileName());
}

void HomebrewViewModel::reviewPackageText(const QString& packText, const QString& label) {
    problems_.clear();
    QString why;
    const std::string text = packText.toStdString();
    auto holder = makeReview(text, ids_, &why);
    if (!holder) {
        message_ = why;
        emit changed();
        return;
    }
    review_ = std::move(holder);   // a new file replaces any review still open; nothing of either was written
    reviewFile_ = label;
    reviewNote_.clear();
    reviewPictures_ = QString::fromStdString(grimoire::pictureWarning(grimoire::pictureBytesInText(text)));
    message_.clear();
    emit changed();
    rebuildImportReview();
}

// ── a pack from a link or a catalog (phone features, Task 7) ──────────────────────────────────────────────────────────────────

QString HomebrewViewModel::catalogUrl() const { return QSettings().value(QStringLiteral("packCatalogUrl")).toString(); }

void HomebrewViewModel::startDownload(const QString& url, const QString& sha256, const QString& purpose, const QString& label) {
    if (downloading_) return;
    if (!downloader_) {
        downloader_ = std::make_unique<PackDownloader>();
        connect(downloader_.get(), &PackDownloader::finished, this,
                [this](bool ok, const QString& text, const QString& error, const QString& finalUrl) { downloaded(ok, text, error, finalUrl); });
    }
    downloadPurpose_ = purpose;
    downloadLabel_ = label;
    downloadUrl_ = url.trimmed();
    downloading_ = true;
    downloadMessage_ = QStringLiteral("Downloading…");
    emit downloadChanged();
    downloader_->fetch(url, sha256);
}

void HomebrewViewModel::downloadPack(const QString& url) {
    QString label = QUrl(url.trimmed()).fileName();
    if (label.isEmpty()) label = QUrl(url.trimmed()).host();
    catalogNote_.clear();
    startDownload(url, QString(), QStringLiteral("pack"), label);
}

void HomebrewViewModel::loadCatalog(const QString& url) {
    // remembered only when it is an address that can be used
    if (!downloading_ && !grimoire::checkPackUrl(url.toStdString())) QSettings().setValue(QStringLiteral("packCatalogUrl"), url.trimmed());
    startDownload(url, QString(), QStringLiteral("catalog"), QString());
}

void HomebrewViewModel::downloadCatalogPack(const QString& id) {
    for (const QVariant& v : catalogEntries_) {
        const QVariantMap e = v.toMap();
        if (e.value("id").toString() != id) continue;
        catalogNote_ = e;
        startDownload(e.value("url").toString(), e.value("sha256").toString(), QStringLiteral("pack"), e.value("name").toString());
        return;
    }
}

void HomebrewViewModel::cancelDownload() {
    if (downloader_) downloader_->cancel();
}

void HomebrewViewModel::downloaded(bool ok, const QString& text, const QString& error, const QString& finalUrl) {
    downloading_ = false;
    if (!ok) {
        downloadMessage_ = error;
        emit downloadChanged();
        return;
    }
    if (downloadPurpose_ == QStringLiteral("catalog")) {
        const grimoire::ParsedCatalog parsed = grimoire::parseCatalog(
            text.toStdString(), (finalUrl.isEmpty() ? downloadUrl_ : finalUrl).toStdString());   // from where it really came, after redirects
        if (!parsed.ok) {
            catalogEntries_.clear();
            downloadMessage_ = QString::fromStdString(parsed.error);
            emit downloadChanged();
            return;
        }
        std::vector<std::pair<std::string, std::string>> installed;
        if (auto* library = ContentService::instance().library()) {
            for (const auto& pkg : library->listInstalledPackages()) installed.push_back({pkg.id, pkg.packageVersion});
        }
        catalogEntries_.clear();
        for (const auto& s : grimoire::catalogStatus(parsed.catalog, installed)) {
            catalogEntries_ << QVariantMap{{"id", QString::fromStdString(s.entry.id)},
                                           {"name", QString::fromStdString(s.entry.name)},
                                           {"version", QString::fromStdString(s.entry.version)},
                                           {"ruleset", QString::fromStdString(s.entry.ruleset)},
                                           {"description", QString::fromStdString(s.entry.description)},
                                           {"size", static_cast<qlonglong>(s.entry.size)},
                                           {"url", QString::fromStdString(s.entry.url)},
                                           {"sha256", QString::fromStdString(s.entry.sha256)},
                                           {"status", QString::fromStdString(s.status)},
                                           {"installedVersion", QString::fromStdString(s.installedVersion)}};
        }
        downloadMessage_ = catalogEntries_.isEmpty() ? QStringLiteral("That catalog lists no packs this app can download.") : QString();
        emit downloadChanged();
        return;
    }
    // a pack: the same review as a file picked from the computer
    downloadMessage_.clear();
    emit downloadChanged();
    reviewPackageText(text, downloadLabel_);
    if (!catalogNote_.isEmpty() && review_) {
        // what came is checked against what the catalog listed: the checksum already matched, so this is a catalog that names one pack and ships another
        const grimoire::PackagePreview& preview = review_->review->preview();
        const QString listed = catalogNote_.value("version").toString();
        const std::string fileId =
            preview.pack.contains("packageId") && preview.pack["packageId"].is_string() ? preview.pack["packageId"].get<std::string>() : std::string();
        const bool otherVersion = !preview.version.empty() && grimoire::compareVersions(preview.version, listed.toStdString()) != 0;
        const bool otherPack = !fileId.empty() && fileId != catalogNote_.value("id").toString().toStdString();
        if (otherVersion || otherPack) {
            reviewNote_ = otherPack ? QStringLiteral("The catalog listed %1, and this file is a different pack (%2).")
                                          .arg(catalogNote_.value("name").toString(), QString::fromStdString(fileId))
                                    : QStringLiteral("The catalog listed version %1 of %2, and this file is version %3.")
                                          .arg(listed, catalogNote_.value("name").toString(), QString::fromStdString(preview.version));
            rebuildImportReview();
        }
    }
    catalogNote_.clear();
}

void HomebrewViewModel::chooseUpdate(const QString& mode) {
    if (!review_) return;
    if (mode == QStringLiteral("copy")) {
        review_->review->chooseAll(grimoire::ImportChoice::Copy);
        rebuildImportReview();
        return;
    }
    // update: the records the installed package owns are replaced; what is the person's own, or another package's, is kept as it is
    std::set<grimoire::RecordRef> owned;
    const grimoire::PackagePreview& preview = review_->review->preview();
    if (const auto pkg = packageUpdatedBy(preview))
        owned = grimoire::replacedByUpdate(*pkg, preview.author, ContentService::instance().library()->listInstalledPackages());
    for (const auto& c : preview.conflicts)
        review_->review->choose(c.type + ":" + c.id, owned.count({c.type, c.id}) ? grimoire::ImportChoice::Replace : grimoire::ImportChoice::KeepLocal);
    rebuildImportReview();
}

std::unique_ptr<HomebrewViewModel::Review> HomebrewViewModel::makeReview(const std::string& packText, grimoire::IdSource& ids, QString* why, bool ownBackup) {
    auto& service = ContentService::instance();
    auto* library = service.library();
    if (!library) {
        if (why) *why = QStringLiteral("The homebrew library could not be opened on this computer.");
        return nullptr;
    }
    const ItemCatalog& catalog = service.catalog();
    static const std::set<std::string> known = {"dnd5e-2014", "dnd5e-2024", "dnd4e", "dnd3.5e", "adnd1e", "adnd2e", "pf1e", "pf2e", "ose"};
    auto holder = std::make_unique<Review>();
    holder->registry = std::make_unique<grimoire::HomebrewStoreRegistry>(*library, officialLookupFor(catalog),
                                                                         [](const std::string&, const std::string& id) { return usersOf(id); });
    // generic content is checked against the categories this device has defined plus any the package itself brings
    holder->checks = grimoire::appGenericChecks(packText, service.installedSchemas());
    holder->review = std::make_unique<grimoire::ImportReview>(
        packText, known, *holder->registry, [&ids](const std::string&, const std::string& id) { return grimoire::copyIdFrom(id, ids); }, holder->checks.check,
        holder->checks.described, ownBackup);
    return holder;
}

void HomebrewViewModel::setImportChoice(const QString& key, const QString& choice) {
    const auto c = choiceFrom(choice);
    if (!review_ || !c) return;
    review_->review->choose(key.toStdString(), *c);
    rebuildImportReview();
}

void HomebrewViewModel::setImportChoiceForAll(const QString& choice) {
    const auto c = choiceFrom(choice);
    if (!review_ || !c) return;
    review_->review->chooseAll(*c);
    rebuildImportReview();
}

void HomebrewViewModel::acknowledgeImportInUse(bool yes) {
    if (!review_) return;
    review_->review->acknowledgeInUse(yes);
    rebuildImportReview();
}

void HomebrewViewModel::cancelImport() {
    if (review_) review_->review->cancel();
    review_.reset();
    reviewNote_.clear();
    rebuildImportReview();
}

QVariantMap HomebrewViewModel::confirmImport() {
    QVariantMap out;
    out["ok"] = false;
    if (!review_) return out;
    const auto result = review_->review->confirm();
    out["message"] = QString::fromStdString(result.message);
    using Outcome = grimoire::ImportReview::Outcome;
    switch (result.outcome) {
    case Outcome::Committed: {
        message_ = QString::fromStdString(result.message);
        problems_.clear();
        review_.reset();
        reviewNote_.clear();
        auto& service = ContentService::instance();
        service.reloadHomebrew();
        reload();
        service.announce();
        emit changed();
        rebuildImportReview();
        out["ok"] = true;
        return out;
    }
    case Outcome::AlreadyCommitted:
        // a repeat of a confirmation that went through: report it, write nothing
        out["ok"] = true;
        return out;
    default:
        // the review stays open, with what happened told beside it (a refreshed review after a change underneath, a failed save, ...)
        reviewNote_ = QString::fromStdString(result.message);
        rebuildImportReview();
        return out;
    }
}

namespace {

std::vector<std::pair<std::string, std::string>> refsOf(const QVariantList& list) {
    std::vector<std::pair<std::string, std::string>> out;
    for (const auto& v : list) {
        const QVariantMap m = v.toMap();
        out.push_back({m.value("type").toString().toStdString(), m.value("id").toString().toStdString()});
    }
    return out;
}

QVariantList refRows(const std::vector<std::pair<std::string, std::string>>& refs) {
    QVariantList out;
    for (const auto& [type, id] : refs) out.push_back(QVariantMap{{"type", QString::fromStdString(type)}, {"id", QString::fromStdString(id)}});
    return out;
}

// the record a ref names, by type+id, from the homebrew library only -- used to show a name beside selected/dependency rows
QVariantList refRowsWithNames(const std::vector<std::pair<std::string, std::string>>& refs, grimoire::HomebrewStore& library) {
    QVariantList out;
    for (const auto& [type, id] : refs) {
        const auto record = library.load(type, id);
        QVariantMap row{{"type", QString::fromStdString(type)}, {"id", QString::fromStdString(id)}};
        row["name"] = record ? QString::fromStdString(record->name) : QString::fromStdString(id);
        out.push_back(row);
    }
    return out;
}

}   // namespace

QVariantMap HomebrewViewModel::packagePlan(const QVariantList& selectedRefs) const {
    QVariantMap out;
    auto* library = ContentService::instance().library();
    if (!library) return out;
    const grimoire::LocalLookup local = [library](const std::string& type, const std::string& id) -> std::optional<OrderedJson> {
        const auto record = library->load(type, id);
        return record ? std::optional<OrderedJson>(record->json) : std::nullopt;
    };
    const grimoire::ExportPlan plan = grimoire::planExport(refsOf(selectedRefs), local, officialLookupFor(ContentService::instance().catalog()));
    out["selected"] = refRowsWithNames(plan.selected, *library);
    out["dependencies"] = refRowsWithNames(plan.dependencies, *library);
    out["missingSelected"] = refRows(plan.missingSelected);
    out["externalized"] = refRows(plan.externalized);
    QStringList warnings;
    for (const auto& issue : plan.warnings) warnings << QString::fromStdString(issue.message);
    std::vector<std::pair<std::string, std::string>> carried = plan.selected;
    carried.insert(carried.end(), plan.dependencies.begin(), plan.dependencies.end());
    if (const std::string note = grimoire::interchangeWarning(grimoire::builtInCategories(), carried); !note.empty()) warnings << QString::fromStdString(note);
    out["warnings"] = warnings;
    return out;
}

QVariantMap HomebrewViewModel::exportSelectedPackage(const QUrl& file, const QVariantList& selectedRefs, const QString& name, const QString& author,
                                                     const QString& description) {
    QVariantMap out;
    out["ok"] = false;
    auto* library = ContentService::instance().library();
    if (!library) {
        out["error"] = QStringLiteral("The homebrew library could not be opened on this computer.");
        return out;
    }
    const grimoire::LocalLookup local = [library](const std::string& type, const std::string& id) -> std::optional<OrderedJson> {
        const auto record = library->load(type, id);
        return record ? std::optional<OrderedJson>(record->json) : std::nullopt;
    };
    const grimoire::ExportPlan plan = grimoire::planExport(refsOf(selectedRefs), local, officialLookupFor(ContentService::instance().catalog()));
    if (plan.selected.empty()) {
        out["error"] = QStringLiteral("Nothing is selected to export.");
        return out;
    }

    std::vector<grimoire::HomebrewRecord> records;
    std::set<std::string> dependencyKeys;
    for (const auto& [type, id] : plan.selected) {
        if (auto record = library->load(type, id)) records.push_back(*record);
    }
    for (const auto& [type, id] : plan.dependencies) {
        if (auto record = library->load(type, id)) {
            records.push_back(*record);
            dependencyKeys.insert(type + ":" + id);
        }
    }

    grimoire::PackageMeta meta;
    meta.name = name.isEmpty() ? "Homebrew" : name.toStdString();
    meta.author = author.toStdString();
    meta.description = description.toStdString();
    const QString path = file.isLocalFile() ? file.toLocalFile() : file.toString();
    QSaveFile outFile(path);   // put in place only when whole, and "Saved" is said only after commit()
    if (!outFile.open(QIODevice::WriteOnly) || outFile.write(QByteArray::fromStdString(grimoire::exportPackage(records, meta, dependencyKeys))) < 0 ||
        !outFile.commit()) {
        out["error"] = QStringLiteral("Could not write %1").arg(path);
        return out;
    }
    out["ok"] = true;
    std::size_t pictures = 0;
    for (const auto& r : records) pictures += grimoire::pictureBytes(r.json);
    const QString warning = QString::fromStdString(grimoire::pictureWarning(pictures));
    out["pictureWarning"] = warning;
    message_ = QStringLiteral("Saved %1 record%2. Import it in the Grimoire phone app from Homebrew.").arg(records.size()).arg(records.size() == 1 ? "" : "s") +
               (warning.isEmpty() ? QString() : QStringLiteral(" ") + warning);
    emit changed();
    return out;
}

namespace {

// "2 Spells, 1 Species" -- mobile's compositionLabel, a per-type count summary; the naive "s" plural is a known,
// accepted rough edge for a couple of labels (e.g. a lone "Rules" if that type existed here), not worth a full
// irregular-plural table for an informational summary line
QString compositionOf(const OrderedJson& itemRefs) {
    std::map<std::string, int> counts;
    for (const auto& ref : itemRefs) counts[textMember(ref, "type")]++;
    QStringList parts;
    for (const auto& [type, count] : counts) {
        QString label = QString::fromUtf8(typeLabel(type));
        if (count != 1 && !label.endsWith('s')) label += QStringLiteral("s");
        parts << QString::number(count) + QStringLiteral(" ") + label;
    }
    return parts.join(QStringLiteral(", "));
}

}   // namespace

QVariantList HomebrewViewModel::installedPackages() const {
    QVariantList out;
    auto* library = ContentService::instance().library();
    if (!library) return out;
    for (const auto& pkg : library->listInstalledPackages()) {
        QVariantMap row;
        row["id"] = QString::fromStdString(pkg.id);
        row["name"] = QString::fromStdString(pkg.name);
        row["version"] = QString::fromStdString(pkg.packageVersion);
        row["author"] = QString::fromStdString(pkg.author);
        row["importedAt"] = static_cast<qlonglong>(pkg.importedAt);
        row["itemCount"] = static_cast<int>(pkg.itemRefs.size());
        row["composition"] = compositionOf(pkg.itemRefs);
        row["disabled"] = pkg.disabled;
        out.push_back(row);
    }
    return out;
}

QVariantMap HomebrewViewModel::removalPreview(const QString& type, const QString& id) const {
    QVariantMap out;
    out["affected"] = QVariantList();
    auto& service = ContentService::instance();
    if (!service.library()) return out;
    const std::vector<grimoire::RecordRef> leaving = {{type.toStdString(), id.toStdString()}};
    grimoire::ItemCatalog after = service.catalog();
    after.removeHomebrew(leaving[0].type, leaving[0].id);
    out["affected"] = affectedList(grimoire::affectedBy(leaving, std::string(), service.catalog(), after, contentHolders(), pinnedResolver()));
    return out;
}

QVariantMap HomebrewViewModel::remove(const QString& type, const QString& id) {
    QVariantMap out;
    out["ok"] = false;
    out["affected"] = QVariantList();
    auto& service = ContentService::instance();
    auto* library = service.library();
    if (!library) return out;
    const grimoire::ItemCatalog before = service.catalog();
    const auto holders = contentHolders();
    if (!library->remove(type.toStdString(), id.toStdString())) return out;
    service.reloadHomebrew();
    // read after the change, against the catalog as it now is; the characters and campaigns were only read
    const auto affected = grimoire::affectedBy({{type.toStdString(), id.toStdString()}}, std::string(), before, service.catalog(), holders, pinnedResolver());
    message_ = affected.empty() ? QStringLiteral("Deleted.") : QStringLiteral("Deleted. No longer found: %1.").arg(affectedLine(affected));
    reload();
    service.announce();
    out["ok"] = true;
    out["affected"] = affectedList(affected);
    return out;
}

namespace {

std::optional<grimoire::PackChange::Kind> changeKindFrom(const QString& change) {
    if (change == QLatin1String("remove")) return grimoire::PackChange::Kind::Remove;
    if (change == QLatin1String("disable")) return grimoire::PackChange::Kind::Disable;
    if (change == QLatin1String("enable")) return grimoire::PackChange::Kind::Enable;
    return std::nullopt;
}

bool isInstalled(const std::vector<grimoire::InstalledPackage>& packages, const std::string& id) {
    return std::any_of(packages.begin(), packages.end(), [&](const grimoire::InstalledPackage& p) { return p.id == id; });
}

// how many of these records are stored right now (a record deleted by hand since the package came in is not counted)
int storedCount(const grimoire::HomebrewStore& library, const std::vector<grimoire::RecordRef>& records) {
    return static_cast<int>(
        std::count_if(records.begin(), records.end(), [&](const grimoire::RecordRef& r) { return library.load(r.type, r.id).has_value(); }));
}

}   // namespace

QVariantMap HomebrewViewModel::packageChangePreview(const QString& packageId, const QString& change) const {
    QVariantMap out;
    out["ok"] = false;
    auto& service = ContentService::instance();
    auto* library = service.library();
    const auto kind = changeKindFrom(change);
    if (!library || !kind) return out;
    const auto installed = library->listInstalledPackages();
    const std::string id = packageId.toStdString();
    if (!isInstalled(installed, id)) return out;
    const grimoire::PackEffect effect = grimoire::effectOf(installed, {*kind, id});
    grimoire::ItemCatalog after = service.catalog();
    for (const auto& r : effect.unoffered) after.removeHomebrew(r.type, r.id);
    out["ok"] = true;
    out["deleted"] = storedCount(*library, effect.deleted);
    out["hidden"] = static_cast<int>(effect.hidden.size());
    out["restored"] = static_cast<int>(effect.restored.size());
    out["affected"] = affectedList(grimoire::affectedBy(effect.unoffered, id, service.catalog(), after, contentHolders(), pinnedResolver()));
    return out;
}

QVariantMap HomebrewViewModel::removePackage(const QString& packageId) {
    QVariantMap out;
    out["ok"] = false;
    auto& service = ContentService::instance();
    auto* library = service.library();
    if (!library) {
        out["error"] = QStringLiteral("The homebrew library could not be opened on this computer.");
        return out;
    }
    const std::string id = packageId.toStdString();
    const auto installed = library->listInstalledPackages();
    if (!isInstalled(installed, id)) {
        out["error"] = QStringLiteral("That package is no longer installed.");
        return out;
    }
    const grimoire::PackEffect planned = grimoire::effectOf(installed, {grimoire::PackChange::Kind::Remove, id});
    const int removed = storedCount(*library, planned.deleted);
    int carried = 0;
    for (const auto& pkg : installed) {
        if (pkg.id == id) carried = static_cast<int>(pkg.itemRefs.size());
    }
    const grimoire::ItemCatalog before = service.catalog();
    const auto holders = contentHolders();
    const grimoire::PackEffect effect = grimoire::applyChange(*library, {grimoire::PackChange::Kind::Remove, id});
    service.reloadHomebrew();
    // read after the change, against the catalog as it now is; the characters and campaigns were only read
    const auto affected = grimoire::affectedBy(effect.unoffered, id, before, service.catalog(), holders, pinnedResolver());
    reload();
    out["ok"] = true;
    out["removed"] = removed;
    out["kept"] = carried - static_cast<int>(effect.deleted.size());
    out["affected"] = affectedList(affected);
    message_ = QStringLiteral("Removed %1 record%2.").arg(removed).arg(removed == 1 ? "" : "s");
    if (!affected.empty()) message_ += QStringLiteral(" No longer found: %1.").arg(affectedLine(affected));
    emit changed();
    service.announce();
    return out;
}

QVariantMap HomebrewViewModel::setPackageDisabled(const QString& packageId, bool disabled) {
    QVariantMap out;
    out["ok"] = false;
    auto& service = ContentService::instance();
    auto* library = service.library();
    if (!library) {
        out["error"] = QStringLiteral("The homebrew library could not be opened on this computer.");
        return out;
    }
    const std::string id = packageId.toStdString();
    if (!isInstalled(library->listInstalledPackages(), id)) {
        out["error"] = QStringLiteral("That package is no longer installed.");
        return out;
    }
    const grimoire::ItemCatalog before = service.catalog();
    const auto holders = contentHolders();
    const grimoire::PackEffect effect =
        grimoire::applyChange(*library, {disabled ? grimoire::PackChange::Kind::Disable : grimoire::PackChange::Kind::Enable, id});
    service.reloadHomebrew();
    const auto affected = grimoire::affectedBy(effect.unoffered, id, before, service.catalog(), holders, pinnedResolver());
    reload();
    out["ok"] = true;
    out["hidden"] = static_cast<int>(effect.hidden.size());
    out["restored"] = static_cast<int>(effect.restored.size());
    out["affected"] = affectedList(affected);
    message_ =
        disabled ? QStringLiteral("Switched off. Its content is kept and is not offered.") : QStringLiteral("Switched on. Its content is offered again.");
    if (!affected.empty()) message_ += QStringLiteral(" No longer found: %1.").arg(affectedLine(affected));
    emit changed();
    service.announce();
    return out;
}

QVariantList HomebrewViewModel::checkPackage(const QString& packageId) const {
    QVariantList out;
    auto& service = ContentService::instance();
    auto* library = service.library();
    if (!library) return out;
    for (const auto& pkg : library->listInstalledPackages()) {
        if (pkg.id != packageId.toStdString()) continue;
        for (const auto& issue : grimoire::checkPack(*library, pkg, availableRecords(*library, service.catalog()))) {
            QVariantMap row;
            row["type"] = QString::fromStdString(issue.record.type);
            row["id"] = QString::fromStdString(issue.record.id);
            row["name"] = QString::fromStdString(issue.name);
            row["severity"] = QString::fromStdString(issue.severity);
            row["message"] = QString::fromStdString(issue.message);
            out.push_back(row);
        }
    }
    return out;
}

QVariantList HomebrewViewModel::historyFor(const QString& type, const QString& id) const {
    QVariantList out;
    auto* library = ContentService::instance().library();
    if (!library) return out;
    for (const auto& v : library->historyFor(type.toStdString(), id.toStdString())) {
        QVariantMap row;
        row["version"] = v.version;
        row["savedAt"] = static_cast<qlonglong>(v.savedAt);
        out.push_back(row);
    }
    return out;
}

QVariantMap HomebrewViewModel::restoreHistoryVersion(const QString& type, const QString& id, int version) {
    QVariantMap out;
    out["ok"] = false;
    auto* library = ContentService::instance().library();
    if (!library) {
        out["error"] = QStringLiteral("The homebrew library could not be opened on this computer.");
        return out;
    }
    for (const auto& v : library->historyFor(type.toStdString(), id.toStdString())) {
        if (v.version != version) continue;
        library->save(type.toStdString(), v.record);
        auto& service = ContentService::instance();
        service.reloadHomebrew();
        reload();
        service.announce();
        out["ok"] = true;
        message_ = QStringLiteral("Restored version %1.").arg(version);
        emit changed();
        return out;
    }
    out["error"] = QStringLiteral("That version is no longer available.");
    return out;
}

int HomebrewViewModel::diceAverage(const QString& text) const {
    try {
        const grimoire::DiceExpr dice = grimoire::parseDice(text.toStdString());
        return dice.count * (dice.sides + 1) / 2 + dice.flatBonus;
    } catch (const std::invalid_argument&) {
        return -1;
    }
}
