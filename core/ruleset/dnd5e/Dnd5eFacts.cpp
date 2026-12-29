#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/Dnd5eRulesets.h"
#include "core/ruleset/dnd5e/content/Items.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace grimoire::dnd5e {

namespace {

struct Edition {
    std::string id;
    Dnd5eFacts facts;
};

// the facts of the editions this build ships, read once from their declarations
const std::vector<Edition>& shipped() {
    static const std::vector<Edition> editions = [] {
        std::vector<Edition> out;
        for (const OrderedJson& doc : dnd5eRulesetDocuments()) {
            if (const std::string id = textMember(doc, "id"); !id.empty()) out.push_back({id, parseDnd5eFacts(doc)});
        }
        return out;
    }();
    return editions;
}

// an edition's facts; an empty ruleset id is the declared default edition's (a document without one is a default-edition document)
const Dnd5eFacts* factsOf(const std::string& rulesetId) {
    const std::string id = rulesetOrDefault(rulesetId);
    for (const Edition& e : shipped()) {
        if (e.id == id) return &e.facts;
    }
    return nullptr;
}

// the texts of a list, skipping anything else; none for a list that is missing (null) or not a list
std::vector<std::string> textsOf(const OrderedJson* list) {
    std::vector<std::string> out;
    if (!list || !list->is_array()) return out;
    for (const auto& v : *list) {
        if (v.is_string()) out.push_back(v.get<std::string>());
    }
    return out;
}

// the whole numbers of a list, skipping anything else; none for a list that is missing (null)
std::vector<int> numbersOf(const OrderedJson* list) {
    std::vector<int> out;
    if (!list) return out;
    for (const auto& v : *list) {
        if (v.is_number_integer()) out.push_back(v.get<int>());
    }
    return out;
}

// the class facts of a facts block, each group skipped when it is missing or malformed
void parseClassFacts(const OrderedJson& facts, Dnd5eFacts& out) {
    if (const OrderedJson* casting = objectMember(facts, "casting")) {
        for (auto it = casting->begin(); it != casting->end(); ++it) {
            if (it->is_object()) out.casting[it.key()] = {textMember(*it, "style"), textMember(*it, "table")};
        }
    }
    if (const OrderedJson* pact = objectMember(facts, "pactTables")) {
        for (auto c = pact->begin(); c != pact->end(); ++c) {
            if (!c->is_object()) continue;
            for (auto sub = c->begin(); sub != c->end(); ++sub) {
                if (sub->is_string()) out.pactTables[c.key()][sub.key()] = sub->get<std::string>();
            }
        }
    }
    if (const OrderedJson* third = objectMember(facts, "thirdCasters")) {
        for (auto it = third->begin(); it != third->end(); ++it) {
            for (const std::string& sub : textsOf(&*it)) out.thirdCasters[it.key()].insert(sub);
        }
    }
    for (const std::string& c : textsOf(arrayMember(facts, "halfPreparers"))) out.halfPreparers.insert(c);
    if (const OrderedJson* multi = objectMember(facts, "multiclass")) {
        out.multiclassMinimum = intMember(*multi, "minimum", 0);
        if (const OrderedJson* needs = objectMember(*multi, "needs")) {
            for (auto it = needs->begin(); it != needs->end(); ++it) {
                if (!it->is_array()) continue;
                std::vector<std::vector<std::string>> alternatives;
                for (const auto& alt : *it) {
                    if (const auto abilities = textsOf(&alt); !abilities.empty()) alternatives.push_back(abilities);
                }
                if (!alternatives.empty()) out.multiclassNeeds[it.key()] = alternatives;
            }
        }
    }
    if (const OrderedJson* known = objectMember(facts, "knownSpells")) {
        for (auto it = known->begin(); it != known->end(); ++it) {
            if (!it->is_object()) continue;
            KnownSpells k;
            k.cantrips = numbersOf(arrayMember(*it, "cantrips"));
            k.spells = numbersOf(arrayMember(*it, "spells"));
            k.spellbook = flagMember(*it, "spellbook", false);
            out.knownSpells[it.key()] = k;
        }
    }
}

std::set<std::string> textSetOf(const OrderedJson& facts, const char* key) {
    const std::vector<std::string> list = textsOf(arrayMember(facts, key));
    return {list.begin(), list.end()};
}

VocabularyEntry vocabularyEntryOf(const OrderedJson& record) {
    VocabularyEntry e;
    e.id = textMember(record, "id");
    e.name = textMember(record, "name", e.id);
    e.group = textMember(record, "group");
    e.ability = textMember(record, "ability");
    e.martial = flagMember(record, "martial", false);
    e.ranged = flagMember(record, "ranged", false);
    e.weight = textMember(record, "weight");
    e.ac = intMember(record, "ac");
    if (const OrderedJson* cap = anyMember(record, "dexCap"); cap && cap->is_number()) e.dexCap = intMember(record, "dexCap");
    e.needsArmorWord = flagMember(record, "needsArmorWord", false);
    return e;
}

std::vector<VocabularyEntry> vocabularyListOf(const OrderedJson& vocabulary, const char* key) {
    std::vector<VocabularyEntry> out;
    const OrderedJson* list = arrayMember(vocabulary, key);
    if (!list) return out;
    for (const auto& record : *list) {
        if (record.is_object() && !textMember(record, "id").empty()) out.push_back(vocabularyEntryOf(record));
    }
    return out;
}

void parseVocabulary(const OrderedJson& facts, Dnd5eFacts& out) {
    const OrderedJson* vocabulary = objectMember(facts, "vocabulary");
    if (!vocabulary) return;
    Vocabulary& v = out.vocabulary;
    v.skills = vocabularyListOf(*vocabulary, "skills");
    v.tools = vocabularyListOf(*vocabulary, "tools");
    v.languages = vocabularyListOf(*vocabulary, "languages");
    v.weaponTypes = vocabularyListOf(*vocabulary, "weaponTypes");
    v.armorTypes = vocabularyListOf(*vocabulary, "armorTypes");
    v.toolGroups = textsOf(arrayMember(*vocabulary, "toolGroups"));
    v.languageGroups = textsOf(arrayMember(*vocabulary, "languageGroups"));
    v.selectableLanguageGroups = textsOf(arrayMember(*vocabulary, "selectableLanguageGroups"));
}

// the feature facts and name lists of a facts block, each group skipped when it is missing or malformed
void parseFeatureFacts(const OrderedJson& facts, Dnd5eFacts& out) {
    if (const OrderedJson* martial = objectMember(facts, "martialArts")) {
        for (auto it = martial->begin(); it != martial->end(); ++it) {
            if (!it->is_object()) continue;
            MartialArts m;
            m.classId = textMember(*it, "classId");
            m.kiSaveDC = flagMember(*it, "kiSaveDC", false);
            if (const OrderedJson* dice = arrayMember(*it, "dieByLevel")) {
                for (const auto& step : *dice) {
                    if (step.is_array() && step.size() == 2 && step[0].is_number_integer() && step[1].is_string())
                        m.dieByLevel.emplace_back(step[0].get<int>(), step[1].get<std::string>());
                }
            }
            out.martialArts[it.key()] = m;
        }
    }
    if (const OrderedJson* half = objectMember(facts, "halfProficiency")) {
        for (auto it = half->begin(); it != half->end(); ++it) {
            if (!it->is_object()) continue;
            out.halfProficiency[it.key()] = {flagMember(*it, "roundUp", false), textsOf(arrayMember(*it, "abilities")), flagMember(*it, "initiative", false)};
        }
    }
    out.extraActionFeatures = textSetOf(facts, "extraActionFeatures");
    out.armouredDefenceStyles = textSetOf(facts, "armouredDefenceStyles");
    out.wildShapeClasses = textSetOf(facts, "wildShapeClasses");
    out.incapacitatingConditions = textSetOf(facts, "incapacitatingConditions");
    out.weaponWords = vocabularyListOf(facts, "weaponWords");
    out.weaponsWithoutBase = textSetOf(facts, "weaponsWithoutBase");
    out.weaponsOnlyAsWords = textSetOf(facts, "weaponsOnlyAsWords");
    out.swordHeadingBases = textsOf(arrayMember(facts, "swordHeadingBases"));
    out.armorNameWords = textsOf(arrayMember(facts, "armorNameWords"));
    for (const auto& n : arrayOrEmpty(facts, "namedMagicArmor")) {
        if (textMember(n, "words").empty()) continue;
        out.namedMagicArmor.push_back(
            NamedMagicArmor{textMember(n, "words"), intMember(n, "bonus"), textMember(n, "base"), textMember(n, "anyOf"), textMember(n, "except")});
    }
    out.blankTraitConditionImmunity = textMember(facts, "blankTraitConditionImmunity");
    if (const OrderedJson* kinds = objectMember(facts, "cardKindNames")) {
        for (auto it = kinds->begin(); it != kinds->end(); ++it) out.cardKindNames[it.key()] = textsOf(&*it);
    }
    if (const OrderedJson* ammo = objectMember(facts, "ammunitionLaunchers")) {
        for (auto it = ammo->begin(); it != ammo->end(); ++it) out.ammunitionLaunchers.emplace_back(it.key(), textsOf(&*it));
    }
}

// the first shipped edition's answer to a lookup, in declaration order
template <typename Fn> auto firstDeclared(Fn lookup) -> decltype(lookup(std::declval<const Dnd5eFacts&>())) {
    for (const Edition& e : shipped()) {
        if (auto found = lookup(e.facts)) return found;
    }
    return {};
}

bool endsWith(const std::string& s, const std::string& tail) {
    return !tail.empty() && s.size() > tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

} // namespace

Dnd5eFacts parseDnd5eFacts(const OrderedJson& declaration) {
    Dnd5eFacts out;
    const OrderedJson* found = objectMember(declaration, "facts");
    if (!found) return out;
    const OrderedJson& facts = *found;
    out.isDefault = flagMember(facts, "default", false);
    out.idSuffix = textMember(facts, "idSuffix");
    if (const OrderedJson* r = objectMember(facts, "rules")) {
        for (auto it = r->begin(); it != r->end(); ++it) {
            if (it->is_boolean() || it->is_string()) out.rules[it.key()] = *it;
        }
    }
    parseClassFacts(facts, out);
    parseFeatureFacts(facts, out);
    parseVocabulary(facts, out);
    return out;
}

const std::string& defaultRulesetId() {
    static const std::string id = [] {
        for (const Edition& e : shipped()) {
            if (e.facts.isDefault) return e.id;
        }
        return shipped().empty() ? std::string() : shipped().front().id;
    }();
    return id;
}

std::string rulesetOrDefault(const std::string& rulesetId) { return rulesetId.empty() ? defaultRulesetId() : rulesetId; }

std::string baseRecordId(const std::string& id) {
    for (const Edition& e : shipped()) {
        if (endsWith(id, e.facts.idSuffix)) return id.substr(0, id.size() - e.facts.idSuffix.size());
    }
    return id;
}

std::string editionSuffix(const std::string& rulesetId) {
    const Dnd5eFacts* facts = factsOf(rulesetId);
    return facts ? facts->idSuffix : std::string();
}

std::string editionRecordId(const std::string& id, const std::string& rulesetId) {
    const Dnd5eFacts* facts = factsOf(rulesetId);
    return baseRecordId(id) + (facts ? facts->idSuffix : std::string());
}

bool editionRule(const std::string& rulesetId, const std::string& name) {
    const Dnd5eFacts* facts = factsOf(rulesetId);
    if (!facts) return false;
    const auto it = facts->rules.find(name);
    return it != facts->rules.end() && it->second.is_boolean() && it->second.get<bool>();
}

std::string editionRuleText(const std::string& rulesetId, const std::string& name) {
    const Dnd5eFacts* facts = factsOf(rulesetId);
    if (!facts) return std::string();
    const auto it = facts->rules.find(name);
    return it != facts->rules.end() && it->second.is_string() ? it->second.get<std::string>() : std::string();
}

std::optional<ClassCasting> declaredCasting(const std::string& classId) {
    return firstDeclared([&](const Dnd5eFacts& f) -> std::optional<ClassCasting> {
        const auto it = f.casting.find(classId);
        return it == f.casting.end() ? std::nullopt : std::optional<ClassCasting>(it->second);
    });
}

std::string declaredPactTable(const std::string& classId, const std::string& subclassId) {
    const auto table = firstDeclared([&](const Dnd5eFacts& f) -> std::optional<std::string> {
        const auto c = f.pactTables.find(classId);
        if (c == f.pactTables.end()) return std::nullopt;
        const auto sub = c->second.find(subclassId);
        return sub == c->second.end() ? std::nullopt : std::optional<std::string>(sub->second);
    });
    return table.value_or(std::string());
}

bool isDeclaredThirdCaster(const std::string& classId, const std::string& subclassId) {
    return firstDeclared([&](const Dnd5eFacts& f) {
        const auto c = f.thirdCasters.find(classId);
        return c != f.thirdCasters.end() && c->second.count(subclassId) > 0;
    });
}

const KnownSpells* declaredKnownSpells(const std::string& classId) {
    return firstDeclared([&](const Dnd5eFacts& f) -> const KnownSpells* {
        const auto it = f.knownSpells.find(classId);
        return it == f.knownSpells.end() ? nullptr : &it->second;
    });
}

bool preparesAsHalfCaster(const std::string& classId) {
    const std::string base = baseRecordId(classId);
    return firstDeclared([&](const Dnd5eFacts& f) { return f.halfPreparers.count(base) > 0; });
}

const std::map<std::string, std::vector<std::vector<std::string>>>& declaredMulticlassNeeds() {
    static const std::map<std::string, std::vector<std::vector<std::string>>> needs = [] {
        std::map<std::string, std::vector<std::vector<std::string>>> out;
        for (const Edition& e : shipped()) out.insert(e.facts.multiclassNeeds.begin(), e.facts.multiclassNeeds.end());   // insert keeps the first
        return out;
    }();
    return needs;
}

int declaredMulticlassMinimum() {
    return firstDeclared([](const Dnd5eFacts& f) { return f.multiclassMinimum; });
}

std::optional<MartialArts> declaredMartialArts(const std::string& featureId) {
    return firstDeclared([&](const Dnd5eFacts& f) -> std::optional<MartialArts> {
        const auto it = f.martialArts.find(featureId);
        return it == f.martialArts.end() ? std::nullopt : std::optional<MartialArts>(it->second);
    });
}

std::string martialArtsDie(const MartialArts& martialArts, int classLevel) {
    std::string die;
    int reached = 0;   // the step for the highest level reached, whatever order they are declared in
    for (const auto& [from, d] : martialArts.dieByLevel) {
        if (classLevel >= from && from >= reached) {
            reached = from;
            die = d;
        }
    }
    return die;
}

std::optional<HalfProficiency> declaredHalfProficiency(const std::string& featureId) {
    return firstDeclared([&](const Dnd5eFacts& f) -> std::optional<HalfProficiency> {
        const auto it = f.halfProficiency.find(featureId);
        return it == f.halfProficiency.end() ? std::nullopt : std::optional<HalfProficiency>(it->second);
    });
}

bool givesExtraAction(const std::string& featureId) {
    return firstDeclared([&](const Dnd5eFacts& f) { return f.extraActionFeatures.count(featureId) > 0; });
}

bool isArmouredDefenceStyle(const std::string& featureId) {
    return firstDeclared([&](const Dnd5eFacts& f) { return f.armouredDefenceStyles.count(featureId) > 0; });
}

const std::vector<VocabularyEntry>& declaredWeaponWords() {
    static const std::vector<VocabularyEntry> none;
    const auto* found =
        firstDeclared([](const Dnd5eFacts& f) -> const std::vector<VocabularyEntry>* { return f.weaponWords.empty() ? nullptr : &f.weaponWords; });
    return found ? *found : none;
}

bool isWeaponWithoutBase(const std::string& lowerName) {
    return firstDeclared([&](const Dnd5eFacts& f) { return f.weaponsWithoutBase.count(lowerName) > 0; });
}

bool isWeaponOnlyAsWord(const std::string& lowerName) {
    return firstDeclared([&](const Dnd5eFacts& f) { return f.weaponsOnlyAsWords.count(lowerName) > 0; });
}

const std::vector<std::string>& declaredSwordHeadingBases() {
    static const std::vector<std::string> none;
    const auto* found =
        firstDeclared([](const Dnd5eFacts& f) -> const std::vector<std::string>* { return f.swordHeadingBases.empty() ? nullptr : &f.swordHeadingBases; });
    return found ? *found : none;
}

const std::vector<std::string>& declaredArmorNameWords() {
    static const std::vector<std::string> none;
    const auto* found =
        firstDeclared([](const Dnd5eFacts& f) -> const std::vector<std::string>* { return f.armorNameWords.empty() ? nullptr : &f.armorNameWords; });
    return found ? *found : none;
}

const std::vector<NamedMagicArmor>& declaredNamedMagicArmor() {
    static const std::vector<NamedMagicArmor> none;
    const auto* found =
        firstDeclared([](const Dnd5eFacts& f) -> const std::vector<NamedMagicArmor>* { return f.namedMagicArmor.empty() ? nullptr : &f.namedMagicArmor; });
    return found ? *found : none;
}

bool conditionIncapacitates(const std::string& conditionId) {
    return firstDeclared([&](const Dnd5eFacts& f) { return f.incapacitatingConditions.count(conditionId) > 0; });
}

std::string blankTraitConditionImmunity() {
    const auto* found = firstDeclared(
        [](const Dnd5eFacts& f) -> const std::string* { return f.blankTraitConditionImmunity.empty() ? nullptr : &f.blankTraitConditionImmunity; });
    return found ? *found : std::string();
}

bool isWildShapeClass(const std::string& classId) {
    const std::string base = baseRecordId(classId);
    return firstDeclared([&](const Dnd5eFacts& f) { return f.wildShapeClasses.count(base) > 0; });
}

const std::vector<std::string>& cardKindNames(const std::string& kind) {
    static const std::vector<std::string> none;
    const auto* names = firstDeclared([&](const Dnd5eFacts& f) -> const std::vector<std::string>* {
        const auto it = f.cardKindNames.find(kind);
        return it == f.cardKindNames.end() ? nullptr : &it->second;
    });
    return names ? *names : none;
}

const std::vector<std::pair<std::string, std::vector<std::string>>>& declaredAmmunitionLaunchers() {
    static const std::vector<std::pair<std::string, std::vector<std::string>>> none;
    const auto* list = firstDeclared([](const Dnd5eFacts& f) -> const std::vector<std::pair<std::string, std::vector<std::string>>>* {
        return f.ammunitionLaunchers.empty() ? nullptr : &f.ammunitionLaunchers;
    });
    return list ? *list : none;
}

const Vocabulary& bookVocabulary() {
    static const Vocabulary none;
    const auto* found = firstDeclared([](const Dnd5eFacts& f) -> const Vocabulary* { return f.vocabulary.skills.empty() ? nullptr : &f.vocabulary; });
    return found ? *found : none;
}

Vocabulary dnd5eVocabulary(const ItemCatalog& catalog) {
    Vocabulary out = bookVocabulary();
    auto addRecords = [&](const char* type, std::vector<VocabularyEntry>& list, std::vector<std::string>* groups) {
        for (const OrderedJson* record : catalog.recordsFor(type, std::string())) {
            if (!record || textMember(*record, "id").empty()) continue;
            VocabularyEntry entry = vocabularyEntryOf(*record);
            const auto same = std::find_if(list.begin(), list.end(), [&](const VocabularyEntry& e) { return e.id == entry.id; });
            if (same != list.end()) {   // a books' entry the record renames: what it leaves out stays as the books have it
                if (!record->contains("name")) entry.name = same->name;
                if (!record->contains("ability")) entry.ability = same->ability;
                if (!record->contains("group")) entry.group = same->group;
                if (!record->contains("martial")) entry.martial = same->martial;
                if (!record->contains("ranged")) entry.ranged = same->ranged;
                if (!record->contains("weight")) entry.weight = same->weight;
                if (!record->contains("ac")) entry.ac = same->ac;
                if (!record->contains("dexCap")) entry.dexCap = same->dexCap;
                if (!record->contains("needsArmorWord")) entry.needsArmorWord = same->needsArmorWord;
                *same = entry;
            } else {
                list.push_back(entry);
            }
            if (!groups || entry.group.empty() || std::find(groups->begin(), groups->end(), entry.group) != groups->end()) continue;
            groups->push_back(entry.group);
            if (groups == &out.languageGroups) out.selectableLanguageGroups.push_back(entry.group);
        }
    };
    addRecords("dnd5e.skill", out.skills, nullptr);
    addRecords("dnd5e.tool", out.tools, &out.toolGroups);
    addRecords("dnd5e.language", out.languages, &out.languageGroups);
    addRecords("dnd5e.weapon_type", out.weaponTypes, nullptr);
    addRecords("dnd5e.armor_type", out.armorTypes, nullptr);
    return out;
}

} // namespace grimoire::dnd5e
