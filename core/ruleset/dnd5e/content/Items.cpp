#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/content/Ids.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <cctype>
#include <regex>
#include <set>

namespace grimoire {

namespace {

struct WeaponClass {
    bool martial;
    bool ranged;
};

// The declared weapon types (Dnd5eFacts bookVocabulary), each by its lower-cased name. Insertion order matters for equal-length keys
// (JavaScript's stable sort keeps it), so these are vectors, not maps.
const std::vector<std::pair<std::string, WeaponClass>>& baseWeapons() {
    static const std::vector<std::pair<std::string, WeaponClass>> v = [] {
        std::vector<std::pair<std::string, WeaponClass>> out;
        for (const auto& w : dnd5e::bookVocabulary().weaponTypes) {
            std::string key = w.name;
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            out.push_back({key, {w.martial, w.ranged}});
        }
        return out;
    }();
    return v;
}

// the words a weapon's name may hold when it names no weapon type ("sword", "bow"), as the editions declare them
const std::vector<std::pair<std::string, WeaponClass>>& wordFallbacks() {
    static const std::vector<std::pair<std::string, WeaponClass>> v = [] {
        std::vector<std::pair<std::string, WeaponClass>> out;
        for (const auto& w : dnd5e::declaredWeaponWords()) out.push_back({w.id, {w.martial, w.ranged}});
        return out;
    }();
    return v;
}

// The armor table (the phone app's BASE_ARMOR_AC), as the editions declare it (Dnd5eFacts bookVocabulary, armorTypes) and a pack adds to it: a
// base armor's weight, its armor class, and how much Dexterity it adds (none: all of it; 0: none of it), each by its lower-cased name. The class
// and the Dexterity are read only for a worn armor whose data carries no AC effect of its own (statedArmorAc).
struct BaseArmor {
    ArmorWeight weight;
    int ac;
    std::optional<int> dexCap;
    bool needsArmorWord = false;   // a name that also names other things (leather, hide): armor only beside the word "armor"
};

std::vector<std::pair<std::string, BaseArmor>> armorListOf(const std::vector<dnd5e::VocabularyEntry>& types) {
    std::vector<std::pair<std::string, BaseArmor>> out;
    for (const auto& a : types) {
        const ArmorWeight weight = a.weight == "light"    ? ArmorWeight::Light
                                   : a.weight == "medium" ? ArmorWeight::Medium
                                   : a.weight == "heavy"  ? ArmorWeight::Heavy
                                                          : ArmorWeight::None;
        if (weight == ArmorWeight::None) continue;
        std::string key = a.name;
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        out.push_back({key, BaseArmor{weight, a.ac, a.dexCap, a.needsArmorWord}});
    }
    return out;
}

const std::vector<std::pair<std::string, BaseArmor>>& baseArmors() {
    static const std::vector<std::pair<std::string, BaseArmor>> v = armorListOf(dnd5e::bookVocabulary().armorTypes);
    return v;
}

// A shield's armor class bonus when its data states none (the phone app's SHIELD_AC_BONUS).
constexpr int kShieldAcBonus = 2;

template <typename T> std::vector<std::pair<std::string, T>> byLengthDescending(std::vector<std::pair<std::string, T>> v) {
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    return v;
}

const auto& weaponsByLength() {
    static const auto v = byLengthDescending(baseWeapons());
    return v;
}
const auto& fallbacksByLength() {
    static const auto v = byLengthDescending(wordFallbacks());
    return v;
}
const auto& armorsByLength() {
    static const auto v = byLengthDescending(baseArmors());
    return v;
}
// the books' table, or the one with a pack's armor types: in the declared order (what a picker offers), or longest name first (what a name is matched by)
std::vector<std::pair<std::string, BaseArmor>> armorInOrder(const dnd5e::Vocabulary* vocabulary) {
    return vocabulary ? armorListOf(vocabulary->armorTypes) : baseArmors();
}
std::vector<std::pair<std::string, BaseArmor>> armorTable(const dnd5e::Vocabulary* vocabulary) {
    return vocabulary ? byLengthDescending(armorListOf(vocabulary->armorTypes)) : armorsByLength();
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool isWordChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }

// Where `word` first stands in `text` as whole words (a regular expression's \bword\b), or npos. Both are lower case already.
size_t wordAt(const std::string& text, const std::string& word) {
    for (size_t at = text.find(word); at != std::string::npos; at = text.find(word, at + 1)) {
        const bool startsWord = at == 0 || !isWordChar(text[at - 1]);
        const bool endsWord = at + word.size() >= text.size() || !isWordChar(text[at + word.size()]);
        if (startsWord && endsWord) return at;
    }
    return std::string::npos;
}

// Whether `name` has `word` as words of its own, a plural counted ("longsword +1", "daggers"), never inside another word: a coronet is no net. With
// `tail` also at the end of a longer word ("thornblade", "thornlance"). Both are lower case already. The phone app's `says`.
bool says(const std::string& name, const std::string& word, bool tail = false) {
    const auto ends = [&](size_t at) { return at >= name.size() || !isWordChar(name[at]); };
    for (size_t at = name.find(word); at != std::string::npos; at = name.find(word, at + 1)) {
        if (!tail && at > 0 && isWordChar(name[at - 1])) continue;
        const size_t end = at + word.size();
        if (ends(end) || (name[end] == 's' && ends(end + 1)) || (name.compare(end, 2, "es") == 0 && ends(end + 2))) return true;
    }
    return false;
}

bool saysArmorWord(const std::string& text) { return wordAt(text, "armor") != std::string::npos || wordAt(text, "armour") != std::string::npos; }

// The base armor named first in `text` (lower case); of two that start at the same place, the longer ("chain mail" before "chain").
std::optional<BaseArmor> firstBaseArmorIn(const std::string& text, const std::vector<std::pair<std::string, BaseArmor>>& table) {
    std::optional<BaseArmor> best;
    size_t bestAt = std::string::npos;
    for (const auto& [name, armor] : table) {   // longest first, so a tie keeps the longer
        const size_t at = wordAt(text, name);
        if (at < bestAt) {
            bestAt = at;
            best = armor;
        }
    }
    return best;
}

const dnd5e::NamedMagicArmor* namedMagicArmorIn(const std::string& lowerName) {
    for (const auto& n : dnd5e::declaredNamedMagicArmor())
        if (wordAt(lowerName, n.words) != std::string::npos) return &n;
    return nullptr;
}

bool contains(const std::string& haystack, const std::string& needle) { return haystack.find(needle) != std::string::npos; }

bool hasProperty(const ItemEntry& e, const std::string& keyword) {
    for (const auto& p : e.properties) {
        if (contains(lower(p), keyword)) return true;
    }
    return false;
}

// What a record says it is wins over what its name sounds like: a Feather Token (Whip) is no whip, a Signet Ring no weapon (the phone's OTHER_KINDS).
bool isOtherKind(const ItemEntry& e) {
    static const std::set<std::string> kinds = {"adventuring gear", "gear",   "wondrous item",  "ring",     "potion",     "wand",  "rod",
                                                "scroll",           "poison", "equipment pack", "clothing", "gaming set", "mount", "tack and vehicles",
                                                "vehicle",          "ship"};
    return std::any_of(e.properties.begin(), e.properties.end(), [](const std::string& p) { return kinds.count(lower(p)) > 0; });
}

std::optional<WeaponClass> classifyWeaponByName(const ItemEntry& e, const dnd5e::Vocabulary* vocabulary) {
    const std::string name = lower(e.name);
    static const std::regex ammoContainer(R"(\b(case|quiver|bolts?|bullets?|needles?)\b)");
    if (std::regex_search(name, ammoContainer) && !e.hasDamageEffect) return std::nullopt;
    const bool isOne = e.hasDamageEffect || hasProperty(e, "weapon");   // else only its name can say so
    if (!isOne && (hasProperty(e, "shield") || isOtherKind(e))) return std::nullopt;
    for (const auto& [base, cls] : weaponsByLength()) {
        if (says(name, base)) return cls;
    }
    // a weapon type a pack adds: an item named for it is that kind of weapon
    if (vocabulary) {
        const dnd5e::VocabularyEntry* named = nullptr;
        for (const auto& w : vocabulary->weaponTypes) {
            const std::string typeName = lower(w.name);
            if (!typeName.empty() && says(name, typeName) && (!named || typeName.size() > named->name.size())) named = &w;
        }
        if (named) return WeaponClass{named->martial, named->ranged};
    }
    for (const auto& [word, cls] : fallbacksByLength()) {
        if (says(name, word, true)) return cls;
    }
    for (const auto& [base, cls] : weaponsByLength()) {
        if (isOne && !dnd5e::isWeaponOnlyAsWord(base) && says(name, base, true)) return cls;
    }
    return std::nullopt;
}

} // namespace

namespace {

const OrderedJson* homebrewRecord(const std::map<std::string, std::map<std::string, OrderedJson>>& all, const std::string& type, const std::string& id) {
    auto t = all.find(type);
    if (t == all.end()) return nullptr;
    auto it = t->second.find(id);
    return it == t->second.end() ? nullptr : &it->second;
}

} // namespace

void ItemCatalog::RuleRecords::add(const OrderedJson& pack, const char* table) {
    for (const auto& r : arrayOrEmpty(objectOrEmpty(objectOrEmpty(pack, "rules"), table), "records")) {
        const std::string id = textMember(r, "id");
        if (id.empty()) continue;
        if (!byId.count(id)) order.push_back(id);
        byId[id] = r;
    }
}

const OrderedJson* ItemCatalog::RuleRecords::find(const std::string& id) const {
    const auto it = byId.find(id);
    return it == byId.end() ? nullptr : &it->second;
}

std::vector<const OrderedJson*> ItemCatalog::RuleRecords::all() const {
    std::vector<const OrderedJson*> out;
    for (const auto& id : order) out.push_back(&byId.at(id));
    return out;
}

void ItemCatalog::addPack(const OrderedJson& pack) {
    {
        PackInfo info;
        const OrderedJson manifest = pack.contains("manifest") && pack["manifest"].is_object() ? pack["manifest"] : OrderedJson::object();
        info.id = textMember(manifest, "id", textMember(pack, "packageId"));
        info.version = textMember(manifest, "version", textMember(pack, "packageVersion"));
        info.name = textMember(manifest, "name", textMember(pack, "name"));
        info.ruleset = textMember(manifest, "ruleset");
        if (!info.id.empty()) packs_.push_back(std::move(info));
    }
    beastForms_.add(pack, "beastForms");
    infusions_.add(pack, "infusions");
    auto hb = pack.find("homebrew");
    if (hb == pack.end() || !hb->is_object()) return;
    if (!packs_.empty() &&
        packs_.back().id == (pack.contains("manifest") && pack["manifest"].is_object() ? textMember(pack["manifest"], "id", textMember(pack, "packageId"))
                                                                                       : textMember(pack, "packageId"))) {
        const size_t index = packs_.size() - 1;
        for (const auto& [type, key] : std::vector<std::pair<std::string, std::string>>{{"class", "classes"},
                                                                                        {"subclass", "subclasses"},
                                                                                        {"race", "races"},
                                                                                        {"subrace", "subraces"},
                                                                                        {"background", "backgrounds"},
                                                                                        {"feat", "feats"},
                                                                                        {"spell", "spells"},
                                                                                        {"item", "items"},
                                                                                        {"monster", "monsters"},
                                                                                        {"condition", "conditions"}}) {
            const auto list = hb->find(key);
            if (list == hb->end() || !list->is_array()) continue;
            for (const auto& r : *list) {
                if (!r.is_object() || !r.contains("id") || !r["id"].is_string()) continue;
                auto& owners = packOwners_[type][r["id"].get<std::string>()];
                if (std::find(owners.begin(), owners.end(), index) == owners.end()) owners.push_back(index);
            }
        }
    }
    if (auto items = hb->find("items"); items != hb->end() && items->is_array()) {
        for (const auto& item : *items) {
            if (item.is_object() && item.contains("id") && item["id"].is_string()) items_[item["id"].get<std::string>()] = item;
        }
    }
    if (auto classes = hb->find("classes"); classes != hb->end() && classes->is_array()) {
        for (const auto& c : *classes) {
            if (c.is_object() && c.contains("id") && c["id"].is_string()) {
                const std::string id = c["id"].get<std::string>();
                if (!classes_.count(id)) classOrder_.push_back(id);
                classes_[id] = c;
            }
        }
    }
    std::string packRuleset;
    if (pack.contains("manifest") && pack["manifest"].is_object()) packRuleset = textMember(pack["manifest"], "ruleset");
    for (const auto& [type, key] :
         std::vector<std::pair<std::string, std::string>>{{"race", "races"}, {"background", "backgrounds"}, {"subrace", "subraces"}}) {
        auto list = hb->find(key);
        if (list == hb->end() || !list->is_array()) continue;
        for (const auto& r : *list) {
            if (r.is_object() && r.contains("id") && r["id"].is_string()) {
                const std::string id = r["id"].get<std::string>();
                packIds_[type].insert(id);
                auto& order = packRecordOrder_[type][packRuleset];
                if (std::find(order.begin(), order.end(), id) == order.end()) order.push_back(id);
                packRecords_[type][id] = r;
            }
        }
    }
    if (auto subclasses = hb->find("subclasses"); subclasses != hb->end() && subclasses->is_array()) {
        for (const auto& sub : *subclasses) {
            if (sub.is_object() && sub.contains("id") && sub["id"].is_string()) {
                const std::string id = sub["id"].get<std::string>();
                if (!subclasses_.count(id)) subclassOrder_.push_back(id);
                subclasses_[id] = sub;
            }
        }
    }
    if (auto conditions = hb->find("conditions"); conditions != hb->end() && conditions->is_array()) {
        for (const auto& c : *conditions) {
            if (c.is_object() && c.contains("id") && c["id"].is_string()) conditions_[c["id"].get<std::string>()].push_back(c);
        }
    }
    std::string ruleset;
    if (pack.contains("manifest") && pack["manifest"].is_object()) ruleset = textMember(pack["manifest"], "ruleset");
    if (auto spells = hb->find("spells"); spells != hb->end() && spells->is_array()) {
        for (const auto& spell : *spells) {
            if (spell.is_object() && spell.contains("id") && spell["id"].is_string()) {
                const std::string id = spell["id"].get<std::string>();
                if (!spellsByRuleset_[ruleset].count(id)) spellOrder_[ruleset].push_back(id);
                spellsByRuleset_[ruleset][id] = spell;
            }
        }
    }
    for (const auto& [kind, key] : std::vector<std::pair<std::string, std::string>>{{"item", "items"}, {"monster", "monsters"}}) {
        auto list = hb->find(key);
        if (list == hb->end() || !list->is_array()) continue;
        auto& target = kind == "item" ? itemsByRuleset_[ruleset] : monstersByRuleset_[ruleset];
        for (const auto& record : *list) {
            if (!record.is_object() || !record.contains("id") || !record["id"].is_string()) continue;
            const std::string id = record["id"].get<std::string>();
            bool replaced = false;
            for (auto& existing : target) {
                if (textMember(existing, "id") == id) {
                    existing = record;
                    replaced = true;
                    break;
                }
            }
            if (!replaced) target.push_back(record);
        }
    }
    if (pack.contains("rules") && pack["rules"].is_object()) {
        const auto& rules = pack["rules"];
        if (rules.contains("weaponMastery") && rules["weaponMastery"].is_object() && rules["weaponMastery"].contains("properties") &&
            rules["weaponMastery"]["properties"].is_object()) {
            auto& target = masteryByRuleset_[ruleset];
            target.clear();
            for (auto it = rules["weaponMastery"]["properties"].begin(); it != rules["weaponMastery"]["properties"].end(); ++it) {
                if (!it->is_string()) continue;
                std::string name = it.key();
                if (!name.empty()) name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
                target.push_back(OrderedJson{{"id", it.key()}, {"name", name}, {"kind", "weapon mastery"}, {"description", it->get<std::string>()}});
            }
        }
    }
    if (auto feats = hb->find("feats"); feats != hb->end() && feats->is_array()) {
        for (const auto& feat : *feats) {
            if (!feat.is_object() || !feat.contains("id") || !feat["id"].is_string()) continue;
            auto& list = featsByRuleset_[ruleset];
            const std::string id = feat["id"].get<std::string>();
            bool replaced = false;
            for (auto& existing : list) {
                if (textMember(existing, "id") == id) {
                    existing = feat;
                    replaced = true;
                    break;
                }
            }
            if (!replaced) list.push_back(feat);
        }
    }
}

const OrderedJson* ItemCatalog::findCondition(const std::string& id, const std::string& rulesetId) const {
    // the person's own condition, when it is for this ruleset (or for any)
    if (const OrderedJson* own = homebrewRecord(homebrew_, "condition", id)) {
        const std::string r = own->contains("rulesetId") && (*own)["rulesetId"].is_string() ? (*own)["rulesetId"].get<std::string>() : std::string();
        if (r.empty() || rulesetId.empty() || r == rulesetId) return own;
    }
    auto it = conditions_.find(id);
    if (it == conditions_.end() || it->second.empty()) return nullptr;
    // the record of the character's own edition (a record that names none is the default edition's)
    const std::string want = dnd5e::rulesetOrDefault(rulesetId);
    for (const auto& c : it->second) {
        const std::string own = c.contains("rulesetId") && c["rulesetId"].is_string() ? c["rulesetId"].get<std::string>() : std::string();
        if (dnd5e::rulesetOrDefault(own) == want) return &c;
    }
    return &it->second.front();
}

const OrderedJson* ItemCatalog::findClass(const std::string& id) const {
    if (const OrderedJson* own = homebrewRecord(homebrew_, "class", id)) return own;
    auto it = classes_.find(id);
    return it == classes_.end() ? nullptr : &it->second;
}

const OrderedJson* ItemCatalog::findSubclass(const std::string& classId, const std::string& subclassId) const {
    const OrderedJson* found = homebrewRecord(homebrew_, "subclass", subclassId);
    if (!found) {
        auto it = subclasses_.find(subclassId);
        if (it != subclasses_.end()) found = &it->second;
    }
    if (!found) return nullptr;
    if (!classId.empty() && found->contains("classId") && (*found)["classId"].is_string() && (*found)["classId"].get<std::string>() != classId) {
        return nullptr;
    }
    return found;
}

std::vector<const ItemCatalog::PackInfo*> ItemCatalog::packsCarrying(const std::string& type, const std::string& id) const {
    std::vector<const PackInfo*> out;
    const auto byType = packOwners_.find(type);
    if (byType == packOwners_.end()) return out;
    const auto owners = byType->second.find(id);
    if (owners == byType->second.end()) return out;
    for (const size_t index : owners->second) out.push_back(&packs_[index]);
    return out;
}

const ItemCatalog::PackInfo* ItemCatalog::packOf(const std::string& type, const std::string& id, const std::string& rulesetId) const {
    const auto carrying = packsCarrying(type, id);
    const auto it = std::find_if(carrying.rbegin(), carrying.rend(), [&](const PackInfo* p) { return p->ruleset.empty() || p->ruleset == rulesetId; });
    return it == carrying.rend() ? nullptr : *it;
}

bool ItemCatalog::packHasRecord(const std::string& type, const std::string& id) const {
    auto it = packIds_.find(type);
    return it != packIds_.end() && it->second.count(id) > 0;
}

std::vector<const OrderedJson*> ItemCatalog::classesFor(const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    auto fits = [&](const OrderedJson& cls) {
        const std::string own = cls.contains("rulesetId") && cls["rulesetId"].is_string() ? cls["rulesetId"].get<std::string>() : std::string();
        return own.empty() || rulesetId.empty() || own == rulesetId;
    };
    for (const auto& id : classOrder_) {
        if (homebrewRecord(homebrew_, "class", id)) continue;   // replaced by the person's own
        const OrderedJson& cls = classes_.at(id);
        if (fits(cls)) out.push_back(&cls);
    }
    auto own = homebrew_.find("class");
    if (own != homebrew_.end()) {
        for (const auto& [id, cls] : own->second) {
            (void)id;
            if (fits(cls)) out.push_back(&cls);
        }
    }
    return out;
}

std::vector<const OrderedJson*> ItemCatalog::subclassesOf(const std::string& classId) const {
    std::vector<const OrderedJson*> out;
    auto matches = [&](const OrderedJson& sub) {
        return sub.contains("classId") && sub["classId"].is_string() && sub["classId"].get<std::string>() == classId;
    };
    for (const auto& id : subclassOrder_) {
        if (homebrewRecord(homebrew_, "subclass", id)) continue;
        const OrderedJson& sub = subclasses_.at(id);
        if (matches(sub)) out.push_back(&sub);
    }
    auto own = homebrew_.find("subclass");
    if (own != homebrew_.end()) {
        for (const auto& [id, sub] : own->second) {
            (void)id;
            if (matches(sub)) out.push_back(&sub);
        }
    }
    return out;
}

std::vector<const OrderedJson*> ItemCatalog::featsFor(const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    auto it = featsByRuleset_.find(rulesetId);
    if (it != featsByRuleset_.end()) {
        for (const auto& f : it->second) {
            if (!homebrewRecord(homebrew_, "feat", textMember(f, "id"))) out.push_back(&f);
        }
    }
    auto own = homebrew_.find("feat");
    if (own != homebrew_.end()) {
        for (const auto& [id, feat] : own->second) {
            (void)id;
            const std::string r = feat.contains("rulesetId") && feat["rulesetId"].is_string() ? feat["rulesetId"].get<std::string>() : std::string();
            if (r.empty() || rulesetId.empty() || r == rulesetId) out.push_back(&feat);
        }
    }
    return out;
}

const OrderedJson* ItemCatalog::findFeat(const std::string& id, const std::string& rulesetId) const {
    if (const OrderedJson* own = homebrewRecord(homebrew_, "feat", id)) return own;
    auto search = [&](const std::string& ruleset) -> const OrderedJson* {
        auto it = featsByRuleset_.find(ruleset);
        if (it == featsByRuleset_.end()) return nullptr;
        for (const auto& f : it->second) {
            if (textMember(f, "id") == id) return &f;
        }
        return nullptr;
    };
    if (const OrderedJson* own = search(rulesetId)) return own;
    for (const auto& [ruleset, feats] : featsByRuleset_) {
        (void)feats;
        if (const OrderedJson* any = search(ruleset)) return any;
    }
    return nullptr;
}

std::vector<OrderedJson> ItemCatalog::standaloneFeaturesAsFeats(const std::string& rulesetId) const {
    std::vector<OrderedJson> out;
    auto own = homebrew_.find("feature");
    if (own != homebrew_.end()) {
        for (const auto& [id, feature] : own->second) {
            (void)id;
            const std::string r = feature.contains("rulesetId") && feature["rulesetId"].is_string() ? feature["rulesetId"].get<std::string>() : std::string();
            if (r.empty() || rulesetId.empty() || r == rulesetId) out.push_back(feature);
        }
    }
    return out;
}

std::optional<OrderedJson> ItemCatalog::findFeatOrStandaloneFeature(const std::string& id, const std::string& rulesetId) const {
    if (const OrderedJson* feat = findFeat(id, rulesetId)) return *feat;
    if (const OrderedJson* feature = homebrewRecord(homebrew_, "feature", id)) return *feature;
    return std::nullopt;
}

std::vector<const OrderedJson*> ItemCatalog::spellsFor(const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    auto order = spellOrder_.find(rulesetId);
    auto spells = spellsByRuleset_.find(rulesetId);
    if (order != spellOrder_.end() && spells != spellsByRuleset_.end()) {
        for (const auto& id : order->second) {
            if (!homebrewRecord(homebrew_, "spell", id)) out.push_back(&spells->second.at(id));
        }
    }
    auto own = homebrew_.find("spell");
    if (own != homebrew_.end()) {
        for (const auto& [id, spell] : own->second) {
            (void)id;
            const std::string r = spell.contains("rulesetId") && spell["rulesetId"].is_string() ? spell["rulesetId"].get<std::string>() : std::string();
            if (r.empty() || rulesetId.empty() || r == rulesetId) out.push_back(&spell);
        }
    }
    return out;
}

const OrderedJson* ItemCatalog::findSpell(const std::string& id, const std::string& rulesetId) const {
    if (const OrderedJson* own = homebrewRecord(homebrew_, "spell", id)) return own;
    auto preferred = spellsByRuleset_.find(rulesetId);
    if (preferred != spellsByRuleset_.end()) {
        auto it = preferred->second.find(id);
        if (it != preferred->second.end()) return &it->second;
    }
    for (const auto& [ruleset, spells] : spellsByRuleset_) {
        (void)ruleset;
        auto it = spells.find(id);
        if (it != spells.end()) return &it->second;
    }
    return nullptr;
}

const OrderedJson* ItemCatalog::find(const std::string& id) const {
    if (const OrderedJson* own = homebrewRecord(homebrew_, "item", id)) return own;
    auto it = items_.find(id);
    return it == items_.end() ? nullptr : &it->second;
}

void ItemCatalog::setHomebrew(const std::string& type, const OrderedJson& record) {
    if (!record.is_object() || !record.contains("id") || !record["id"].is_string()) return;
    homebrew_[type][record["id"].get<std::string>()] = record;
}

bool ItemCatalog::pinRecord(const std::string& type, const std::string& rulesetId, const std::string& id, const OrderedJson& record) {
    static const std::set<std::string> kinds = {"item", "spell", "feat", "class", "subclass", "race", "subrace", "background"};
    if (!kinds.count(type) || id.empty() || !record.is_object()) return false;
    if (type == "class" || type == "subclass") {
        if (const OrderedJson* installed = type == "class" ? findClass(id) : findSubclass(std::string(), id))
            behindPinned_.emplace(type + ":" + id, *installed);
    }
    bool placed = false;
    auto replaceIn = [&](std::vector<OrderedJson>& list) {
        for (auto& existing : list) {
            if (existing.is_object() && textMember(existing, "id") == id) {
                existing = record;
                placed = true;
            }
        }
    };
    if (auto own = homebrew_.find(type); own != homebrew_.end()) {
        if (auto at = own->second.find(id); at != own->second.end()) {
            at->second = record;
            placed = true;
        }
    }
    if (type == "item") {
        if (auto at = items_.find(id); at != items_.end()) {
            at->second = record;
            placed = true;
        }
        for (const std::string& ruleset : {rulesetId, std::string()}) {
            if (auto list = itemsByRuleset_.find(ruleset); list != itemsByRuleset_.end()) replaceIn(list->second);
        }
    } else if (type == "spell") {
        if (auto list = spellsByRuleset_.find(rulesetId); list != spellsByRuleset_.end()) {
            if (auto at = list->second.find(id); at != list->second.end()) {
                at->second = record;
                placed = true;
            }
        }
    } else if (type == "feat") {
        if (auto list = featsByRuleset_.find(rulesetId); list != featsByRuleset_.end()) replaceIn(list->second);
    } else if (type == "class") {
        if (auto at = classes_.find(id); at != classes_.end()) {
            at->second = record;
            placed = true;
        }
    } else if (type == "subclass") {
        if (auto at = subclasses_.find(id); at != subclasses_.end()) {
            at->second = record;
            placed = true;
        }
    } else if (auto kind = packRecords_.find(type); kind != packRecords_.end()) {   // race, subrace, background
        if (auto at = kind->second.find(id); at != kind->second.end()) {
            at->second = record;
            placed = true;
        }
    }
    if (!placed) homebrew_[type][id] = record;   // not in the catalog now: it comes back as the person's own
    pinned_.insert(type + ":" + id);
    return true;
}

std::vector<const OrderedJson*> ItemCatalog::classRecords(const std::string& type, const std::string& id) const {
    std::vector<const OrderedJson*> out;
    if (const OrderedJson* found = type == "class" ? findClass(id) : findSubclass(std::string(), id)) out.push_back(found);
    if (const auto it = behindPinned_.find(type + ":" + id); it != behindPinned_.end()) out.push_back(&it->second);
    return out;
}

bool ItemCatalog::removeHomebrew(const std::string& type, const std::string& id) {
    auto t = homebrew_.find(type);
    return t != homebrew_.end() && t->second.erase(id) > 0;
}

void ItemCatalog::clearHomebrew() { homebrew_.clear(); }

namespace {

bool rulesetMatches(const OrderedJson& record, const std::string& rulesetId) {
    const std::string r = record.contains("rulesetId") && record["rulesetId"].is_string() ? record["rulesetId"].get<std::string>() : std::string();
    return r.empty() || rulesetId.empty() || r == rulesetId;
}

} // namespace

std::vector<const OrderedJson*> ItemCatalog::itemsFor(const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    auto packed = itemsByRuleset_.find(rulesetId);
    if (packed != itemsByRuleset_.end()) {
        for (const auto& item : packed->second) {
            if (!homebrewRecord(homebrew_, "item", textMember(item, "id"))) out.push_back(&item);
        }
    }
    auto own = homebrew_.find("item");
    if (own != homebrew_.end()) {
        for (const auto& [id, item] : own->second) {
            (void)id;
            if (rulesetMatches(item, rulesetId)) out.push_back(&item);
        }
    }
    return out;
}

std::vector<const OrderedJson*> ItemCatalog::itemsMatching(const std::string& rulesetId, const ItemConstraint& constraint) const {
    std::vector<const OrderedJson*> out;
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(*this);
    for (const OrderedJson* item : itemsFor(rulesetId)) {
        if (itemMatchesConstraint(itemEntryOf(*item), constraint, &vocabulary)) out.push_back(item);
    }
    return out;
}

std::vector<const OrderedJson*> ItemCatalog::monstersFor(const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    auto packed = monstersByRuleset_.find(rulesetId);
    if (packed != monstersByRuleset_.end()) {
        for (const auto& m : packed->second) {
            if (!homebrewRecord(homebrew_, "monster", textMember(m, "id"))) out.push_back(&m);
        }
    }
    auto own = homebrew_.find("monster");
    if (own != homebrew_.end()) {
        for (const auto& [id, m] : own->second) {
            (void)id;
            if (rulesetMatches(m, rulesetId)) out.push_back(&m);
        }
    }
    return out;
}

std::vector<const OrderedJson*> ItemCatalog::conditionsFor(const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    for (const auto& [id, records] : conditions_) {
        (void)records;
        if (homebrewRecord(homebrew_, "condition", id)) continue;
        if (const OrderedJson* c = findCondition(id, rulesetId)) out.push_back(c);
    }
    auto own = homebrew_.find("condition");
    if (own != homebrew_.end()) {
        for (const auto& [id, c] : own->second) {
            (void)id;
            if (rulesetMatches(c, rulesetId)) out.push_back(&c);
        }
    }
    return out;
}

std::vector<const OrderedJson*> ItemCatalog::masteryFor(const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    auto it = masteryByRuleset_.find(rulesetId);
    if (it != masteryByRuleset_.end()) {
        for (const auto& m : it->second) out.push_back(&m);
    }
    return out;
}

const OrderedJson* ItemCatalog::findBeastForm(const std::string& id) const { return beastForms_.find(id); }
std::vector<const OrderedJson*> ItemCatalog::beastForms() const { return beastForms_.all(); }
const OrderedJson* ItemCatalog::findInfusion(const std::string& id) const {
    const OrderedJson* own = homebrewRecord(homebrew_, kInfusionRecord, id);
    return own ? own : infusions_.find(id);
}
std::vector<const OrderedJson*> ItemCatalog::infusions() const {
    std::vector<const OrderedJson*> out;
    for (const OrderedJson* record : infusions_.all())
        if (!homebrewRecord(homebrew_, kInfusionRecord, textMember(*record, "id"))) out.push_back(record);
    if (const auto own = homebrew_.find(kInfusionRecord); own != homebrew_.end())
        for (const auto& [id, record] : own->second)
            if (!textMember(record, "name").empty()) out.push_back(&record);
    return out;
}

const OrderedJson* ItemCatalog::findRecord(const std::string& type, const std::string& id) const {
    const auto own = homebrew_.find(type);
    if (own != homebrew_.end()) {
        const auto record = own->second.find(id);
        if (record != own->second.end()) return &record->second;
    }
    const auto pack = packRecords_.find(type);
    if (pack != packRecords_.end()) {
        const auto record = pack->second.find(id);
        if (record != pack->second.end()) return &record->second;
    }
    if (type == "monster") {
        for (const auto& [ruleset, monsters] : monstersByRuleset_)   // the editions share no id
            for (const auto& m : monsters)
                if (textMember(m, "id") == id) return &m;
    }
    return nullptr;
}

std::string ItemCatalog::nameOf(const std::string& type, const std::string& id) const {
    const OrderedJson* record = findRecord(type, id);
    if (record && record->contains("name") && (*record)["name"].is_string()) return (*record)["name"].get<std::string>();
    return {};
}

std::vector<const OrderedJson*> ItemCatalog::subracesOf(const std::string& raceId) const {
    std::vector<const OrderedJson*> out;
    std::set<std::string> seen;
    if (const OrderedJson* race = findRecord("race", raceId)) {
        if (race->contains("subraces") && (*race)["subraces"].is_array()) {
            for (const auto& sr : (*race)["subraces"]) {
                const std::string id = textMember(sr, "id");
                if (seen.insert(id).second) out.push_back(&sr);
            }
        }
    }
    auto addFrom = [&](const std::map<std::string, OrderedJson>& records) {
        for (const auto& [id, record] : records) {
            if (textMember(record, "parentId") != raceId) continue;
            if (seen.insert(id).second) out.push_back(&record);
        }
    };
    const auto pack = packRecords_.find("subrace");
    if (pack != packRecords_.end()) addFrom(pack->second);
    const auto own = homebrew_.find("subrace");
    if (own != homebrew_.end()) addFrom(own->second);
    return out;
}

std::vector<const OrderedJson*> ItemCatalog::recordsFor(const std::string& type, const std::string& rulesetId) const {
    std::vector<const OrderedJson*> out;
    std::set<std::string> seen;
    const auto kinds = packRecordOrder_.find(type);
    const auto records = packRecords_.find(type);
    if (kinds != packRecordOrder_.end() && records != packRecords_.end()) {
        for (const auto& [ruleset, ids] : kinds->second) {
            if (!rulesetId.empty() && !ruleset.empty() && ruleset != rulesetId) continue;
            for (const auto& id : ids) {
                const auto it = records->second.find(id);
                if (it == records->second.end() || !seen.insert(id).second) continue;
                const OrderedJson* own = findRecord(type, id);
                out.push_back(own ? own : &it->second);
            }
        }
    }
    const auto own = homebrew_.find(type);
    if (own != homebrew_.end()) {
        for (const auto& [id, record] : own->second) {
            if (!seen.insert(id).second) continue;
            const std::string forRuleset =
                record.is_object() && record.contains("rulesetId") && record["rulesetId"].is_string() ? record["rulesetId"].get<std::string>() : std::string();
            if (!forRuleset.empty() && !rulesetId.empty() && forRuleset != rulesetId) continue;
            out.push_back(&record);
        }
    }
    return out;
}

bool ItemCatalog::isHomebrew(const std::string& type, const std::string& id) const { return homebrewRecord(homebrew_, type, id) != nullptr; }

const OrderedJson* ItemCatalog::findBrowsable(const std::string& type, const std::string& rulesetId, const std::string& id) const {
    if (type == "spell") return findSpell(id, rulesetId);
    if (type == "condition") return findCondition(id, rulesetId);
    if (type == "feat") return findFeat(id, rulesetId);
    if (type == "class") return findClass(id);
    // findSubclass's own empty-classId means "any class" (see its declaration)
    if (type == "subclass") return findSubclass(std::string(), id);
    if (type == "race" || type == "background" || type == "monster") return findRecord(type, id);
    if (type == "subrace") {   // most are part of their species' own record
        for (const OrderedJson* race : recordsFor("race", rulesetId))
            for (const OrderedJson* subrace : subracesOf(textMember(*race, "id")))
                if (textMember(*subrace, "id") == id) return subrace;
        return nullptr;
    }
    // an item has no by-id accessor at all -- only a ruleset-scoped list -- so this is the one place
    // that scans one, same as findFeat/findSpell already do internally for their own ruleset-keyed storage
    if (type == "item") {
        for (const OrderedJson* item : itemsFor(rulesetId)) {
            if (textMember(*item, "id") == id) return item;
        }
        return nullptr;
    }
    return nullptr;
}

ItemEntry itemEntryOf(const OrderedJson& item) {
    ItemEntry e;
    e.name = textMember(item, "name");
    if (item.contains("properties") && item["properties"].is_array()) {
        for (const auto& p : item["properties"]) {
            if (p.is_string()) e.properties.push_back(p.get<std::string>());
        }
    }
    if (item.contains("features") && item["features"].is_array()) {
        for (const auto& f : item["features"]) {
            if (!f.contains("abilityEffects") || !f["abilityEffects"].is_array()) continue;
            bool damage = false;
            for (const auto& a : f["abilityEffects"]) damage = damage || textMember(a, "type") == "damage";
            if (!damage) continue;
            e.hasDamageEffect = true;
            if (f.contains("activation") && f["activation"].is_object()) e.weaponRange = textMember(f["activation"], "range");
            break;   // the first feature with a damage effect
        }
    }
    return e;
}

ArmorWeight armorWeightOf(const ItemEntry& e, const dnd5e::Vocabulary* vocabulary) {
    if (hasProperty(e, "heavy armor")) return ArmorWeight::Heavy;
    if (hasProperty(e, "medium armor")) return ArmorWeight::Medium;
    if (hasProperty(e, "light armor")) return ArmorWeight::Light;
    // by name only for armor the name really names: whole words, never a tool or kit, and the words that also name other things (leather, hide,
    // padded) only with "armor" in the name or the properties (a Dragonhide Belt and Leatherworker's Tools are not armor)
    if (isToolOrKit(e) || isOtherKind(e)) return ArmorWeight::None;
    const std::string name = lower(e.name);
    for (const auto& [base, armor] : armorTable(vocabulary)) {
        if (wordAt(name, base) == std::string::npos) continue;
        if (armor.needsArmorWord && !saysArmorWord(name) &&
            std::none_of(e.properties.begin(), e.properties.end(), [](const std::string& p) { return saysArmorWord(lower(p)); }))
            continue;
        return armor.weight;
    }
    return ArmorWeight::None;
}

bool isToolOrKit(const ItemEntry& e) {
    for (const char* keyword : {"tool", "kit", "instrument", "artisan"}) {
        if (hasProperty(e, keyword)) return true;
    }
    const std::string name = lower(e.name);
    for (const char* word : {"tools", "kit", "instrument", "utensils", "supplies"}) {
        if (wordAt(name, word) != std::string::npos) return true;
    }
    return false;
}

std::optional<OrderedJson> statedArmorAc(const OrderedJson& item, const std::string& chosenBase, std::optional<int> chosenBonus,
                                         const dnd5e::Vocabulary* vocabulary, bool plain) {
    std::string description;
    if (item.contains("features") && item["features"].is_array()) {
        for (const auto& f : item["features"]) {
            if (f.contains("effects") && f["effects"].is_array()) {
                for (const auto& effect : f["effects"]) {
                    if (!plain && textMember(effect, "target") == "ac") return std::nullopt;   // it says its own: never counted twice
                }
            }
            if (!description.empty()) description += ' ';
            description += textMember(f, "description");
        }
    }
    const ItemEntry entry = itemEntryOf(item);
    const std::string name = lower(entry.name);
    const bool shield = isShield(entry);
    if (!shield) {
        if (isToolOrKit(entry)) return std::nullopt;
        // armor only when something says so
        bool saysArmor = armorWeightOf(entry, vocabulary) != ArmorWeight::None;
        for (const auto& word : dnd5e::declaredArmorNameWords()) saysArmor = saysArmor || (!isOtherKind(entry) && says(name, word, true));
        for (const auto& p : entry.properties) saysArmor = saysArmor || contains(lower(p), "armor");
        if (!saysArmor) return std::nullopt;
    }

    const dnd5e::NamedMagicArmor* named = namedMagicArmorIn(name);
    // a magic bonus: "+1" in the name, else "+2 bonus to AC" in the text (one that counts only sometimes, "against ranged attacks", is not
    // added), else the rules' own for a named magic armor
    int bonus = named ? named->bonus : 0;
    static const std::regex plusInName(R"(\+(\d))");
    static const std::regex plusInText(R"(\+(\d) bonus to (?:AC|Armor Class)(?! against))", std::regex::icase);
    std::smatch found;
    if (std::regex_search(entry.name, found, plusInName) || std::regex_search(description, found, plusInText)) bonus = found[1].str()[0] - '0';
    if (chosenBonus) bonus = *chosenBonus;
    if (plain) bonus = 0;
    if (shield) {
        return OrderedJson{{"type", "stat_modifier"}, {"target", "ac"}, {"operation", "add"}, {"value", kShieldAcBonus + bonus}, {"condition", nullptr}};
    }

    // the class it states: a property "ac 14 + dex (max 2)"
    std::optional<int> statedAc;
    std::string statedRest;
    static const std::regex statedLine(R"(^ac (\d+)(.*)$)");
    for (const auto& p : entry.properties) {
        const std::string line = lower(p);
        if (std::regex_search(line, found, statedLine)) {
            statedAc = std::stoi(found[1].str());
            statedRest = found[2].str();
            break;
        }
    }
    // the base armor: in the name, else the text's "Armor (Plate Armor)" heading (what follows "except" is not a base), else the rules' own for a
    // named magic armor; a heading that says "Any..." leaves the base to the player, so none is guessed
    static const std::regex headingLine(R"(^\s*Armor \(([^)]*)\))", std::regex::icase);
    std::string heading;
    if (std::regex_search(description, found, headingLine)) {
        heading = lower(found[1].str());
        if (const size_t at = wordAt(heading, "except"); at != std::string::npos) heading.erase(at);
    }
    const bool anyBase = wordAt(heading, "any") == 0;
    const auto table = armorTable(vocabulary);
    std::optional<BaseArmor> base = firstBaseArmorIn(name, table);
    if (!base && !heading.empty() && !anyBase) base = firstBaseArmorIn(heading, table);
    if (!base && !chosenBase.empty()) {
        for (const auto& [key, armor] : table)
            if (key == chosenBase) base = armor;
    }
    if (!base && !anyBase && named && !named->base.empty()) base = firstBaseArmorIn(named->base, table);

    if (!statedAc && !base) return std::nullopt;
    const int ac = (statedAc ? *statedAc : base->ac) + bonus;   // a magic bonus adds to a stated class as to a base found any other way
    std::optional<int> dexCap = 0;
    if (statedAc) {
        if (wordAt(statedRest, "dex") != std::string::npos || wordAt(statedRest, "dexterity") != std::string::npos) {
            static const std::regex maxOf(R"(max (\d+))");
            dexCap = std::regex_search(statedRest, found, maxOf) ? std::optional<int>(std::stoi(found[1].str())) : std::nullopt;
        }
    } else {
        dexCap = base->dexCap;
    }
    OrderedJson effect{{"type", "base_ac_formula"}, {"target", "ac"}, {"operation", "set"}, {"value", ac}, {"condition", nullptr}};
    if (!dexCap || *dexCap != 0) {
        effect["formulaAbilities"] = OrderedJson::array({"dex"});
        if (dexCap) effect["formulaAbilityCap"] = OrderedJson{{"dex", *dexCap}};
    }
    return effect;
}

std::vector<int> bonusChoices(const OrderedJson& item) {
    static const std::regex several(R"(\+(\d),\s*\+(\d),?\s*or\s*\+(\d))", std::regex::icase);
    std::smatch m;
    const std::string name = textMember(item, "name");
    if (!std::regex_search(name, m, several)) return {};
    return {std::stoi(m[1].str()), std::stoi(m[2].str()), std::stoi(m[3].str())};
}

ArmorWeight baseArmorWeight(const std::string& base, const dnd5e::Vocabulary* vocabulary) {
    for (const auto& [key, armor] : armorTable(vocabulary))
        if (key == base) return armor.weight;
    return ArmorWeight::None;
}

std::vector<std::string> baseArmorChoices(const OrderedJson& item, const dnd5e::Vocabulary* vocabulary) {
    std::string description;
    if (item.contains("features") && item["features"].is_array()) {
        for (const auto& f : item["features"]) {
            if (f.contains("effects") && f["effects"].is_array())
                for (const auto& effect : f["effects"])
                    if (textMember(effect, "target") == "ac") return {};   // it says its own
            if (!description.empty()) description += ' ';
            description += textMember(f, "description");
        }
    }
    const ItemEntry entry = itemEntryOf(item);
    if (isShield(entry) || isToolOrKit(entry) || statedArmorAc(item, {}, std::nullopt, vocabulary)) return {};   // a shield, a kit, or one whose base is fixed
    const std::string name = lower(entry.name);
    bool saysArmor = saysArmorWord(name);
    for (const auto& p : entry.properties) saysArmor = saysArmor || contains(lower(p), "armor");
    if (!saysArmor) return {};
    static const std::regex headingLine(R"(^\s*Armor \(([^)]*)\))", std::regex::icase);
    std::smatch found;
    std::string heading;
    if (std::regex_search(description, found, headingLine)) heading = lower(found[1].str());
    const dnd5e::NamedMagicArmor* named = namedMagicArmorIn(name);
    std::string weights = "light medium heavy";
    std::string except;
    const size_t exceptAt = wordAt(heading, "except");
    if (wordAt(heading, "any") == 0) {
        const std::string allowed = exceptAt == std::string::npos ? heading : heading.substr(0, exceptAt);
        weights.clear();
        for (const char* w : {"light", "medium", "heavy"})
            if (wordAt(allowed, w) != std::string::npos) weights += std::string(weights.empty() ? "" : " ") + w;
    } else if (named && !named->anyOf.empty()) {
        weights = named->anyOf;
    }
    if (exceptAt != std::string::npos) except = heading.substr(exceptAt);
    else if (named) except = named->except;
    std::vector<std::string> out;
    for (const auto& [key, armor] : armorInOrder(vocabulary)) {
        const char* weight = armor.weight == ArmorWeight::Light ? "light" : armor.weight == ArmorWeight::Medium ? "medium" : "heavy";
        if (wordAt(weights, weight) != std::string::npos && wordAt(except, key) == std::string::npos) out.push_back(key);
    }
    return out;
}

namespace {

// the "Weapon (Any ...)" heading of a magic item's rules text, lower case, or empty
std::string weaponHeading(const OrderedJson& item) {
    std::string description;
    if (item.contains("features") && item["features"].is_array())
        for (const auto& f : item["features"]) description += (description.empty() ? "" : " ") + textMember(f, "description");
    static const std::regex heading(R"(^\s*Weapon \(Any ([^)]*)\))", std::regex::icase);
    std::smatch m;
    return std::regex_search(description, m, heading) ? lower(m[1].str()) : std::string();
}

// the phone app's AMMUNITION_LAUNCHERS, in its order, as the ruleset declares them
const std::vector<std::pair<std::string, std::vector<std::string>>>& launchers() { return dnd5e::declaredAmmunitionLaunchers(); }

}   // namespace

std::vector<PackWeapon> packWeapons(const ItemCatalog& catalog, const std::string& rulesetId) {
    const auto& books = dnd5e::bookVocabulary().weaponTypes;
    std::vector<PackWeapon> out;
    for (const auto& type : dnd5e::dnd5eVocabulary(catalog).weaponTypes) {
        if (std::any_of(books.begin(), books.end(), [&](const dnd5e::VocabularyEntry& b) { return b.id == type.id; })) continue;
        const OrderedJson* item = catalog.find(type.id);
        if (!item) {
            for (const OrderedJson* candidate : catalog.itemsFor(rulesetId)) {
                if (lower(textMember(*candidate, "name")) == lower(type.name)) {
                    item = candidate;
                    break;
                }
            }
        }
        if (item) out.push_back({type, item});
    }
    return out;
}

std::optional<PackWeapon> packWeaponInName(const std::string& name, const ItemCatalog& catalog, const std::string& rulesetId) {
    const std::string n = lower(name);
    size_t book = 0;
    for (const auto& [base, cls] : weaponsByLength()) {
        (void)cls;
        if (says(n, base)) {
            book = base.size();
            break;
        }
    }
    std::optional<PackWeapon> best;
    for (auto& pack : packWeapons(catalog, rulesetId)) {
        const std::string packName = lower(pack.type.name);
        if (!packName.empty() && says(n, packName) && packName.size() > book && (!best || packName.size() > best->type.name.size())) best = pack;
    }
    return best;
}

std::vector<std::string> baseWeaponChoices(const OrderedJson& item, const ItemCatalog* catalog, const std::string& rulesetId) {
    const std::string heading = weaponHeading(item);
    if (heading.empty() || contains(heading, "ammunition")) return {};
    if (item.contains("features") && item["features"].is_array())
        for (const auto& f : item["features"])
            if (f.contains("abilityEffects") && f["abilityEffects"].is_array())
                for (const auto& e : f["abilityEffects"])
                    if (textMember(e, "type") == "damage") return {};   // it attacks on its own
    const std::string name = textMember(item, "name");
    const std::string nameBase = baseWeaponIdFromName(name);
    for (const auto& [key, cls] : baseWeapons())
        if (!dnd5e::isWeaponWithoutBase(key) && toId(key) == nameBase) return {};   // it names its base
    if (catalog && packWeaponInName(name, *catalog, rulesetId)) return {};   // a pack's ("Katana +1")
    static const std::regex simpleOnly(R"(^simple\b(?! or))");
    auto fits = [&](const std::string& key, const WeaponClass& cls) {
        if (contains(heading, "melee") && cls.ranged) return false;
        if (contains(heading, "ranged") && !cls.ranged) return false;
        if (std::regex_search(heading, simpleOnly) && cls.martial) return false;
        if (heading.rfind("martial", 0) == 0 && !cls.martial) return false;
        const auto& swords = dnd5e::declaredSwordHeadingBases();
        return !contains(heading, "sword") || std::any_of(swords.begin(), swords.end(), [&](const std::string& w) { return contains(key, w); });
    };
    std::vector<std::string> out;
    for (const auto& [key, cls] : baseWeapons()) {
        if (dnd5e::isWeaponWithoutBase(key)) continue;
        if (fits(key, cls)) out.push_back(toId(key));
    }
    // then the weapons packs add, as their items: the item is what the chosen base attacks with
    if (catalog)
        for (const auto& pack : packWeapons(*catalog, rulesetId))
            if (fits(lower(pack.type.name), {pack.type.martial, pack.type.ranged})) out.push_back(textMember(*pack.item, "id"));
    return out;
}

std::vector<std::string> baseWeaponChoices(const OrderedJson& item) { return baseWeaponChoices(item, nullptr, std::string()); }

std::vector<std::string> ammunitionKindChoices(const OrderedJson& item) {
    if (!contains(weaponHeading(item), "ammunition")) return {};
    std::vector<std::string> out;
    for (const auto& [kind, words] : launchers()) out.push_back(kind);
    return out;
}

std::vector<std::string> ammunitionLaunchers(const std::string& kind) {
    for (const auto& [k, words] : launchers())
        if (k == kind) return words;
    return {};
}

bool isShield(const ItemEntry& e) {
    static const std::regex shieldWord(R"(\bshield\b)");
    return hasProperty(e, "shield") || std::regex_search(lower(e.name), shieldWord);
}

bool isWeapon(const ItemEntry& e, const dnd5e::Vocabulary* vocabulary) {
    if (e.hasDamageEffect) return true;
    if (hasProperty(e, "magic weapon")) return true;
    static const std::regex ammunitionName(R"(\b(ammunition|arrows?|bolts?|bullets?|sling stones?|needles?)\b)");
    const bool typed = std::any_of(e.properties.begin(), e.properties.end(), [](const std::string& p) { return lower(p) == "weapon"; });
    if (typed && !hasProperty(e, "ammunition") && !std::regex_search(lower(e.name), ammunitionName)) return true;   // SRD 5.2.1 types its ammunition so too
    return classifyWeaponByName(e, vocabulary).has_value();
}

bool isMartialWeapon(const ItemEntry& e, const dnd5e::Vocabulary* vocabulary) {
    if (const auto cls = classifyWeaponByName(e, vocabulary)) return cls->martial;
    if (hasProperty(e, "martial")) return true;
    if (hasProperty(e, "simple")) return false;
    for (const char* kw : {"heavy", "reach", "two-handed", "special"}) {
        if (hasProperty(e, kw)) return true;
    }
    return false;
}

bool isRangedWeapon(const ItemEntry& e, const dnd5e::Vocabulary* vocabulary) {
    if (const auto cls = classifyWeaponByName(e, vocabulary)) return cls->ranged;
    if (hasProperty(e, "ranged")) return true;
    if (hasProperty(e, "melee")) return false;
    if (hasProperty(e, "ammunition") || hasProperty(e, "thrown")) return true;
    return e.hasDamageEffect && !e.weaponRange.empty() && e.weaponRange != "5 feet" && e.weaponRange != "touch" && e.weaponRange != "10 feet";
}

bool isOpenWeapon(const ItemEntry& e, const dnd5e::Vocabulary* vocabulary) {
    if (!isWeapon(e, vocabulary) || e.hasDamageEffect || classifyWeaponByName(e, vocabulary)) return false;
    for (const char* said : {"martial", "simple", "heavy", "reach", "two-handed", "special", "ranged", "melee", "ammunition", "thrown"}) {
        if (hasProperty(e, said)) return false;
    }
    return true;
}

bool itemMatchesConstraint(const ItemEntry& e, const ItemConstraint& constraint, const dnd5e::Vocabulary* vocabulary) {
    if (constraint.category == "weapon" && !isWeapon(e, vocabulary)) return false;
    if ((!constraint.weaponClass.empty() || !constraint.weaponRange.empty()) && isOpenWeapon(e, vocabulary)) return false;
    if (!constraint.weaponClass.empty() && isMartialWeapon(e, vocabulary) != (constraint.weaponClass == "martial")) return false;
    if (!constraint.weaponRange.empty() && isRangedWeapon(e, vocabulary) != (constraint.weaponRange == "ranged")) return false;
    return true;
}

std::string baseWeaponIdFromName(const std::string& name) {
    const std::string n = lower(name);
    for (const auto& [base, cls] : weaponsByLength())
        if (says(n, base)) return toId(base);
    for (const auto& [word, cls] : fallbacksByLength())
        if (says(n, word, true)) return toId(word);
    for (const auto& [base, cls] : weaponsByLength())
        if (!dnd5e::isWeaponOnlyAsWord(base) && says(n, base, true)) return toId(base);
    return {};
}

bool itemRequiresAttunement(const OrderedJson& item) {
    static const std::set<std::string> known = {"ring_of_protection", "cloak_of_protection", "bracers_of_defense", "amulet_of_health", "headband_of_intellect"};
    if (known.count(textMember(item, "id"))) return true;
    if (item.contains("properties") && item["properties"].is_array()) {
        for (const auto& p : item["properties"]) {
            if (p.is_string() && contains(lower(p.get<std::string>()), "requires attunement")) return true;
        }
    }
    return false;
}

}   // namespace grimoire
