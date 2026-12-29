#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/homebrew/Homebrew.h"
#include "core/mechanics/ChoiceLedger.h"
#include "core/ruleset/dnd5e/Restrictions.h"
#include "core/ruleset/dnd5e/SpellProgression.h"
#include "core/ruleset/dnd5e/rules/Background.h"
#include "core/ruleset/dnd5e/rules/ChoiceChains.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/MulticlassRules.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/Dnd5eFacts.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <map>
#include <random>
#include <set>

namespace grimoire {

namespace {

// ── small JSON readers ───────────────────────────────────────────────────────────────────────────────────────────────────

bool isObject(const OrderedJson& j, const char* key) {
    auto it = j.find(key);
    return it != j.end() && it->is_object();
}

bool isArray(const OrderedJson& j, const char* key) {
    auto it = j.find(key);
    return it != j.end() && it->is_array();
}

bool hasNumber(const OrderedJson& obj, const char* key) {
    auto it = obj.find(key);
    return it != obj.end() && it->is_number();
}

OrderedJson stringList(const OrderedJson& obj, const char* key) { return isArray(obj, key) ? obj[key] : OrderedJson::array(); }

const char* const kTiers[9] = {"1", "2", "3", "4", "5", "6", "7", "8", "9"};

// ── spell slot tables (src/content/classes/spellSlotTables.ts) ─────────────────────────────────────────────────────────────────

using Row = std::array<int, 9>;
using Table = std::array<Row, 20>;

const Table kFull = {{
    {2, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 0, 0, 0, 0, 0, 0, 0}, {4, 2, 0, 0, 0, 0, 0, 0, 0}, {4, 3, 0, 0, 0, 0, 0, 0, 0}, {4, 3, 2, 0, 0, 0, 0, 0, 0},
    {4, 3, 3, 0, 0, 0, 0, 0, 0}, {4, 3, 3, 1, 0, 0, 0, 0, 0}, {4, 3, 3, 2, 0, 0, 0, 0, 0}, {4, 3, 3, 3, 1, 0, 0, 0, 0}, {4, 3, 3, 3, 2, 0, 0, 0, 0},
    {4, 3, 3, 3, 2, 1, 0, 0, 0}, {4, 3, 3, 3, 2, 1, 0, 0, 0}, {4, 3, 3, 3, 2, 1, 1, 0, 0}, {4, 3, 3, 3, 2, 1, 1, 0, 0}, {4, 3, 3, 3, 2, 1, 1, 1, 0},
    {4, 3, 3, 3, 2, 1, 1, 1, 0}, {4, 3, 3, 3, 2, 1, 1, 1, 1}, {4, 3, 3, 3, 3, 1, 1, 1, 1}, {4, 3, 3, 3, 3, 2, 1, 1, 1}, {4, 3, 3, 3, 3, 2, 2, 1, 1},
}};

const Table kHalf = {{
    {0, 0, 0, 0, 0, 0, 0, 0, 0}, {2, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 0, 0, 0, 0, 0, 0, 0}, {3, 0, 0, 0, 0, 0, 0, 0, 0}, {4, 2, 0, 0, 0, 0, 0, 0, 0},
    {4, 2, 0, 0, 0, 0, 0, 0, 0}, {4, 3, 0, 0, 0, 0, 0, 0, 0}, {4, 3, 0, 0, 0, 0, 0, 0, 0}, {4, 3, 2, 0, 0, 0, 0, 0, 0}, {4, 3, 2, 0, 0, 0, 0, 0, 0},
    {4, 3, 3, 0, 0, 0, 0, 0, 0}, {4, 3, 3, 0, 0, 0, 0, 0, 0}, {4, 3, 3, 1, 0, 0, 0, 0, 0}, {4, 3, 3, 1, 0, 0, 0, 0, 0}, {4, 3, 3, 2, 0, 0, 0, 0, 0},
    {4, 3, 3, 2, 0, 0, 0, 0, 0}, {4, 3, 3, 3, 1, 0, 0, 0, 0}, {4, 3, 3, 3, 1, 0, 0, 0, 0}, {4, 3, 3, 3, 2, 0, 0, 0, 0}, {4, 3, 3, 3, 2, 0, 0, 0, 0},
}};

// A half caster that casts from level 1, with the slots the half-caster table gives at level 2.
const Table kHalfFromFirst = [] {
    Table t = kHalf;
    t[0] = kHalf[1];
    return t;
}();

const Table kWarlock = {{
    {1, 0, 0, 0, 0, 0, 0, 0, 0}, {2, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0},
    {0, 0, 2, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 2, 0, 0, 0, 0, 0}, {0, 0, 0, 2, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 2, 0, 0, 0, 0}, {0, 0, 0, 0, 2, 0, 0, 0, 0},
    {0, 0, 0, 0, 3, 0, 0, 0, 0}, {0, 0, 0, 0, 3, 0, 0, 0, 0}, {0, 0, 0, 0, 3, 0, 0, 0, 0}, {0, 0, 0, 0, 3, 0, 0, 0, 0}, {0, 0, 0, 0, 3, 0, 0, 0, 0},
    {0, 0, 0, 0, 3, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0},
}};

const Table kProfaneSoul = {{
    {0, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 0, 0, 0, 0}, {1, 0, 0, 0, 0, 0, 0, 0, 0},
    {2, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0},
    {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0},
    {0, 0, 2, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 2, 0, 0, 0, 0, 0}, {0, 0, 0, 2, 0, 0, 0, 0, 0},
}};

const Table kAbyssKnight = {{
    {0, 0, 0, 0, 0, 0, 0, 0, 0}, {2, 0, 0, 0, 0, 0, 0, 0, 0}, {2, 0, 0, 0, 0, 0, 0, 0, 0}, {2, 0, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0},
    {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 2, 0, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0}, {0, 0, 2, 0, 0, 0, 0, 0, 0},
    {0, 0, 3, 0, 0, 0, 0, 0, 0}, {0, 0, 3, 0, 0, 0, 0, 0, 0}, {0, 0, 0, 3, 0, 0, 0, 0, 0}, {0, 0, 0, 3, 0, 0, 0, 0, 0}, {0, 0, 0, 3, 0, 0, 0, 0, 0},
    {0, 0, 0, 3, 0, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0}, {0, 0, 0, 0, 4, 0, 0, 0, 0},
}};

// the table a casting style names, the way a record writes it; none for a style without one ("third", "none", or nothing said)
const Table* tableForStyle(const std::string& style) {
    if (style == "full") return &kFull;
    if (style == "half") return &kHalf;
    if (style == "pact") return &kWarlock;
    return nullptr;
}

// the casting style a class's record states; "" when no catalog or record is at hand, or the record does not say
std::string recordedStyle(const std::string& classId, const ItemCatalog* catalog) {
    if (!catalog) return std::string();
    for (const OrderedJson* def : catalog->classRecords("class", classId)) {
        if (const std::string style = textMember(*def, "spellcastingStyle"); !style.empty()) return style;
    }
    return std::string();
}

// the slot table a declared table name stands for (Dnd5eFacts ClassCasting); none for "" or a name this build has no table for
const Table* tableNamed(const std::string& name) {
    if (name == "full") return &kFull;
    if (name == "half") return &kHalf;
    if (name == "half_from_first") return &kHalfFromFirst;
    if (name == "pact") return &kWarlock;
    if (name == "pact_from_third") return &kProfaneSoul;
    if (name == "pact_slow") return &kAbyssKnight;
    return nullptr;
}

// The slots a progression's own spell_slots grants give at a level, read from the rows they carry (progressionSlots): none before the first;
// nothing when the progression carries no table.
std::optional<Row> grantedRow(const OrderedJson& entries, int level) {
    std::optional<Row> out;
    for (const auto& entry : entries) {
        if (!isArray(entry, "grants")) continue;
        for (const auto& grant : entry["grants"]) {
            if (textMember(grant, "kind") != "spell_slots" || !isObject(grant, "value") || !isArray(grant["value"], "slotsTable")) continue;
            if (intMember(entry, "level") > level) {
                if (!out) out = Row{};
                continue;
            }
            const OrderedJson& rows = grant["value"]["slotsTable"];
            const OrderedJson* row = nullptr;
            for (const int wanted : {level, intMember(grant["value"], "level")}) {
                for (const auto& r : rows) {
                    if (!row && intMember(r, "level") == wanted && isArray(r, "slots")) row = &r;
                }
            }
            if (!row) continue;
            out = Row{};
            for (size_t i = 0; i < out->size() && i < (*row)["slots"].size(); ++i) {
                if ((*row)["slots"][i].is_number()) (*out)[i] = (*row)["slots"][i].get<int>();
            }
        }
    }
    return out;
}

// the same for the record of a class (its progression, or the one its builder's fields make) or of a subclass (its entries)
std::optional<Row> recordedRow(const std::vector<const OrderedJson*>& records, int level) {
    for (const OrderedJson* record : records) {
        const OrderedJson* entries = arrayMember(*record, "entries");
        if (!entries && isObject(*record, "rawProgression")) entries = arrayMember((*record)["rawProgression"], "entries");
        OrderedJson built;
        if (!entries) {
            built = classProgression(*record);
            entries = arrayMember(built, "entries");
        }
        if (!entries) continue;
        if (const auto row = grantedRow(*entries, level)) return row;
    }
    return std::nullopt;
}

bool anySlot(const std::optional<Row>& row) {
    return row && std::any_of(row->begin(), row->end(), [](int n) { return n > 0; });
}

// getSpellSlotsForClassLevel: the table a class's declared casting names (none for a class without one, including every 2024 class)
const Table* slotTableOfClass(const std::string& classId) {
    const auto casting = dnd5e::declaredCasting(classId);
    return casting ? tableNamed(casting->table) : nullptr;
}

std::vector<int> classSpellSlotsAtLevelImpl(const std::string& classId, int level, const ItemCatalog* catalog) {
    if (catalog && level >= 1 && level <= 20) {
        if (const auto row = recordedRow(catalog->classRecords("class", classId), level)) return std::vector<int>(row->begin(), row->end());
    }
    if (const Table* recorded = tableForStyle(recordedStyle(classId, catalog))) {
        if (level < 1 || level > 20) return {};
        const Row& row = (*recorded)[static_cast<size_t>(level - 1)];
        return std::vector<int>(row.begin(), row.end());
    }
    const std::string id = dnd5e::baseRecordId(classId);
    const Table* table = slotTableOfClass(id);
    if (!table || level < 1 || level > 20) return {};
    const Row& row = (*table)[static_cast<size_t>(level - 1)];
    return std::vector<int>(row.begin(), row.end());
}

// pactTableFor
// the pact table a subclass declares, else the table of a class declared a pact caster (every edition's record of it)
const Table* pactTableFor(const std::string& classId, const std::string& subclassId) {
    if (const std::string table = dnd5e::declaredPactTable(classId, subclassId); !table.empty()) return tableNamed(table);
    const auto casting = dnd5e::declaredCasting(dnd5e::baseRecordId(classId));
    return casting && casting->style == "pact" ? tableNamed(casting->table) : nullptr;
}

// the phone's CASTER_TYPE map: the casting style a class is declared with ("" for a class without one)
std::string casterTypeOfClass(const std::string& classId) {
    const auto casting = dnd5e::declaredCasting(classId);
    return casting ? casting->style : std::string();
}

// preserveUsedSlots: the new totals, with what was already spent carried over and clamped to the new total
OrderedJson preserveUsedSlots(const OrderedJson* previous, const std::array<int, 9>& totals) {
    // the previous pool, updated tier by tier, so a member the app does not know of (on a tier, or beside the tiers) is carried along
    OrderedJson out = (previous && previous->is_object()) ? *previous : OrderedJson::object();
    for (int i = 0; i < 9; ++i) {
        int used = 0;
        if (previous && previous->is_object()) {
            auto t = previous->find(kTiers[i]);
            if (t != previous->end() && t->is_object()) used = intMember(*t, "used", 0);
        }
        used = std::max(0, std::min(used, totals[i]));
        if (!out.contains(kTiers[i]) || !out[kTiers[i]].is_object()) out[kTiers[i]] = OrderedJson::object();
        out[kTiers[i]]["total"] = totals[i];
        out[kTiers[i]]["used"] = used;
    }
    return out;
}

// the totals a pool of slots has now, tier by tier
Row totalsOf(const OrderedJson& slots) {
    Row out{};
    for (int i = 0; i < 9; ++i) {
        if (isObject(slots, kTiers[i])) out[i] = intMember(slots[kTiers[i]], "total");
    }
    return out;
}

// preservePactUsedSlots: a pact pool is one pool whose tier can change; its spent count moves with it
OrderedJson preservePactUsedSlots(const OrderedJson* previous, const std::array<int, 9>& totals) {
    int spent = 0;
    if (previous && previous->is_object()) {
        for (const auto& [tier, slot] : previous->items()) {
            (void)tier;
            if (slot.is_object()) spent += std::max(0, intMember(slot, "used", 0));
        }
    }
    OrderedJson out = OrderedJson::object();
    int remaining = spent;
    for (int i = 0; i < 9; ++i) {
        const int used = std::min(remaining, totals[i]);
        out[kTiers[i]] = OrderedJson{{"total", totals[i]}, {"used", used}};
        remaining -= used;
    }
    return out;
}

// ── class levels (src/engine/multiclass.ts) ───────────────────────────────────────────────────────────────────────────────────

struct ClassLevel {
    std::string classId;
    std::string subclassId;   // empty = none
    int level = 0;
};

std::vector<ClassLevel> classLevelsOf(const OrderedJson& entity) {
    std::vector<ClassLevel> out;
    const OrderedJson& identity = entity["identity"];
    if (isArray(identity, "classes") && !identity["classes"].empty()) {
        for (const auto& c : identity["classes"]) out.push_back({textMember(c, "classId"), textMember(c, "subclassId"), intMember(c, "level")});
        return out;
    }
    if (!textMember(identity, "classId").empty()) out.push_back({textMember(identity, "classId"), textMember(identity, "subclassId"), characterLevel(entity)});
    return out;
}

// getClassLevels as JSON, each entry exactly as the character holds it (or synthesized from the single-class fields)
OrderedJson classEntriesOf(const OrderedJson& entity) {
    const OrderedJson& identity = entity["identity"];
    if (isArray(identity, "classes") && !identity["classes"].empty()) return identity["classes"];
    OrderedJson out = OrderedJson::array();
    if (!textMember(identity, "classId").empty()) {
        out.push_back(
            OrderedJson{{"classId", textMember(identity, "classId")},
                        {"subclassId", textMember(identity, "subclassId").empty() ? OrderedJson(nullptr) : OrderedJson(textMember(identity, "subclassId"))},
                        {"level", characterLevel(entity)}});
    }
    return out;
}

// syncLegacyIdentity: classId/subclassId follow the first class, level is the sum
void syncLegacyIdentity(OrderedJson& entity) {
    OrderedJson& identity = entity["identity"];
    if (!isArray(identity, "classes") || identity["classes"].empty()) return;
    const OrderedJson& first = identity["classes"][0];
    int total = 0;
    for (const auto& c : identity["classes"]) total += intMember(c, "level");
    identity["classId"] = first.contains("classId") ? first["classId"] : OrderedJson(nullptr);
    identity["subclassId"] = first.contains("subclassId") ? first["subclassId"] : OrderedJson(nullptr);
    identity["level"] = total;
}

bool sameRecord(const OrderedJson& a, const OrderedJson& b) {
    return textMember(a, "kind") == textMember(b, "kind") && textMember(a, "key") == textMember(b, "key") &&
           textMember(a, "sourceKind") == textMember(b, "sourceKind") && textMember(a, "sourceId") == textMember(b, "sourceId") &&
           textMember(a, "choiceId") == textMember(b, "choiceId");
}

OrderedJson recordOf(const char* kind, const std::string& key, const std::string& sourceKind, const std::string& sourceId,
                     const std::string& choiceId = std::string()) {
    OrderedJson r = OrderedJson::object();
    r["kind"] = kind;
    r["key"] = key;
    r["sourceKind"] = sourceKind;
    if (!sourceId.empty()) r["sourceId"] = sourceId;
    if (!choiceId.empty()) r["choiceId"] = choiceId;
    return r;
}

OrderedJson emptySlots() {
    OrderedJson slots = OrderedJson::object();
    for (const char* t : kTiers) slots[t] = OrderedJson{{"total", 0}, {"used", 0}};
    return slots;
}

OrderedJson emptySpellcasting(const std::string& ability) {
    OrderedJson sc = OrderedJson::object();
    sc["ability"] = ability;
    sc["slots"] = emptySlots();
    sc["cantrips"] = OrderedJson::array();
    sc["known"] = OrderedJson::array();
    sc["prepared"] = OrderedJson::array();
    sc["concentrating"] = nullptr;
    return sc;
}

bool hasSpellcasting(const OrderedJson& entity) { return entity.contains("spellcasting") && entity["spellcasting"].is_object(); }

} // namespace

bool isPactClass(const std::string& classId, const std::string& subclassId, const ItemCatalog* catalog) {
    return recordedStyle(classId, catalog) == "pact" || pactTableFor(classId, subclassId) != nullptr;
}

// ── entitlements ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

void grantEntitlement(OrderedJson& entity, const OrderedJson& record, const ItemCatalog* items) {
    initializeEntitlementInputs(entity, items);
    OrderedJson existing = isArray(entity, "entitlements") ? entity["entitlements"] : OrderedJson::array();
    for (const auto& e : existing) {
        if (sameRecord(e, record)) return;
    }
    // An untracked resource that already exists is independent manual ownership; keep that before a first additional source registers.
    if (textMember(record, "kind") == "resource_grant" && textMember(record, "sourceKind") != "manual") {
        bool physical = false;
        if (isArray(entity["resources"], "custom")) {
            for (const auto& r : entity["resources"]["custom"]) physical = physical || textMember(r, "id") == textMember(record, "key");
        }
        bool tracked = false;
        for (const auto& e : existing) tracked = tracked || (textMember(e, "kind") == "resource_grant" && textMember(e, "key") == textMember(record, "key"));
        if (physical && !tracked) existing.push_back(recordOf("resource_grant", textMember(record, "key"), "manual", ""));
    }
    existing.push_back(record);
    entity["entitlements"] = existing;
    // The phone app also projects the grants into the character's lists right away; the recompute that ends every change rewrites
    // them, so only the one visible difference is kept: a character without spellcasting gets an explicit null.
    if (!hasSpellcasting(entity)) entity["spellcasting"] = nullptr;
}

namespace {

// what the player took off of what a species or subclass gives by itself: opening the character does not give it again (OlderCharacter)
void rememberTakenOff(OrderedJson& entity, const std::string& id) {
    if (!isArray(entity, "takenOff")) entity["takenOff"] = OrderedJson::array();
    entity["takenOff"].push_back(id);
}

}   // namespace

bool forgetSpell(OrderedJson& entity, const std::string& spellId, const ItemCatalog* items) {
    if (!hasSpellcasting(entity)) return false;
    auto in = [&](const OrderedJson& list) {
        if (!list.is_array()) return false;
        for (const auto& s : list)
            if (s.is_string() && s.get<std::string>() == spellId) return true;
        return false;
    };
    const OrderedJson& sc = entity["spellcasting"];
    if (!in(sc.value("cantrips", OrderedJson::array())) && !in(sc.value("known", OrderedJson::array())) && !in(sc.value("prepared", OrderedJson::array())))
        return false;
    initializeEntitlementInputs(entity, items);
    auto without = [&](const OrderedJson& list) {
        OrderedJson out = OrderedJson::array();
        if (list.is_array())
            for (const auto& s : list)
                if (!(s.is_string() && s.get<std::string>() == spellId)) out.push_back(s);
        return out;
    };
    OrderedJson kept = OrderedJson::array();
    bool always = false;   // a class or subclass gives it outright, so it has to be remembered
    for (const auto& e : entity.value("entitlements", OrderedJson::array())) {
        const std::string kind = textMember(e, "kind"), source = textMember(e, "sourceKind");
        if (textMember(e, "key") == spellId && (kind == "spell_access" || kind == "cantrip_access")) {
            always = always || (textMember(e, "choiceId").empty() && (source == "class" || source == "subclass"));
            continue;
        }
        kept.push_back(e);
    }
    entity["entitlements"] = kept;
    if (always) rememberTakenOff(entity, spellId);
    for (const char* list : {"cantrips", "known", "prepared"})
        if (entity["spellcasting"].contains(list)) entity["spellcasting"][list] = without(entity["spellcasting"][list]);
    if (isArray(entity, "choices")) {
        for (auto& c : entity["choices"]) {
            if (!c.contains("definition") || textMember(c["definition"], "kind") != "spell" || !c.contains("selections")) continue;
            if (in(c["selections"])) c["selections"] = without(c["selections"]);
        }
    }
    return true;
}

void queueChoice(OrderedJson& entity, const OrderedJson& choice, int atLevel, const std::string& originId, const GrantSource* source) {
    // the ledger of waiting choices is core/mechanics/ChoiceLedger; what a choice offers is read by the functions of Choices.cpp
    const mechanics::Origin from{source ? source->kind : std::string(), source ? source->id : std::string()};
    // a choice that waits for an answer to an earlier one is kept apart until it opens (core/ruleset/dnd5e/rules/ChoiceChains)
    const bool waits = choice.is_object() && choice.contains("unlockedBy") && choice["unlockedBy"].is_array() && !choice["unlockedBy"].empty();
    mechanics::queueChoice(entity, waits ? "lockedChoices" : "choices", choice, atLevel, originId, source ? &from : nullptr);
    if (waits) syncChoiceChains(entity);
}

void grantFeatureSpells(OrderedJson& entity, const OrderedJson& feature, const ItemCatalog* items) {
    // grant_spell effects open spellcasting for a character that has none, and own the spell they grant
    if (isArray(feature, "effects")) {
        for (const auto& eff : feature["effects"]) {
            if (textMember(eff, "type") != "grant_spell") continue;
            std::string ability;
            const std::string from = textMember(eff, "spellcastingAbilityFrom");
            if (!from.empty()) {
                for (const char* ab : {"int", "wis", "cha"}) {
                    const std::string wanted = from + "_" + ab;
                    for (const auto& f : entity["features"]) {
                        if (textMember(f, "id") == wanted && !(f.contains("isActive") && f["isActive"].is_boolean() && !f["isActive"].get<bool>())) {
                            ability = ab;
                            break;
                        }
                    }
                    if (!ability.empty()) break;
                }
            }
            if (ability.empty()) ability = textMember(eff, "spellcastingAbility");
            if (ability.empty()) ability = "con";
            if (!hasSpellcasting(entity)) entity["spellcasting"] = emptySpellcasting(ability);
            const std::string srcKind = textMember(objectOrEmpty(feature, "source"), "kind"), srcId = textMember(objectOrEmpty(feature, "source"), "refId");
            const int minLevel = truthyMember(eff, "minLevel") ? intMember(eff, "minLevel") : 0;
            auto addAll = [&](const char* listKey, const char* recordKind) {
                if (!isArray(eff, listKey)) return;
                for (const auto& id : eff[listKey]) {
                    if (!id.is_string()) continue;
                    OrderedJson r = recordOf(recordKind, id.get<std::string>(), srcKind, srcId);
                    if (minLevel) r["minLevel"] = minLevel;
                    grantEntitlement(entity, r, items);
                }
            };
            addAll("cantripIds", "cantrip_access");
            addAll("spellIds", "spell_access");
        }
    }
}

// ── applyGrant ───────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// one progression grant being applied: what every kind of grant reads
struct GrantCall {
    OrderedJson& entity;
    const OrderedJson& grant;
    const OrderedJson& value;
    int atLevel;
    const std::string& classId;
    const std::string& identityClass;
    const GrantSource* source;
    const ItemCatalog* items;
    const std::string& kind;
};

// a feature (taking the place of the one it upgrades), with the spells, choices and pools it brings
void grantFeature(const GrantCall& g) {
    OrderedJson& entity = g.entity;
    const OrderedJson& value = g.value;
    const int atLevel = g.atLevel;
    const std::string& classId = g.classId;
    const std::string& identityClass = g.identityClass;
    const ItemCatalog* items = g.items;
    OrderedJson feature = value;
    if (!feature.is_object()) return;
    OrderedJson features = OrderedJson::array();
    const std::string upgradeOf = textMember(feature, "upgradeOf");
    if (isArray(entity, "features")) {
        for (const auto& f : entity["features"]) {
            if (upgradeOf.empty() || textMember(f, "id") != upgradeOf) features.push_back(f);
        }
    }
    if (!isObject(feature, "source")) {
        OrderedJson src = OrderedJson::object();
        src["kind"] = "class";
        const std::string ref = !classId.empty() ? classId : identityClass;
        if (!ref.empty()) src["refId"] = ref;
        feature["source"] = src;
    }
    feature["level"] = atLevel;
    feature["isActive"] = true;
    features.push_back(feature);
    entity["features"] = features;

    grantFeatureSpells(entity, feature, items);

    // choices this feature opens
    if (isArray(feature, "grantsChoices")) {
        for (const auto& choice : feature["grantsChoices"]) {
            const std::string queuedId = textMember(feature, "id") + ":" + textMember(choice, "id") + "_" + std::to_string(atLevel);
            bool queued = false;
            for (const auto& c : entity["choices"]) queued = queued || textMember(c, "id") == queuedId;
            if (isArray(entity, "lockedChoices")) {
                for (const auto& c : entity["lockedChoices"]) queued = queued || textMember(c, "id") == queuedId;
            }
            if (!queued) {
                const GrantSource own{"feature", textMember(feature, "id"), ""};
                queueChoice(entity, choice, atLevel, textMember(feature, "id"), &own);
            }
        }
    }
    // pools this feature owns
    if (isArray(feature, "resources")) {
        for (const auto& r : feature["resources"]) {
            const GrantSource own{"feature", textMember(feature, "id"), ""};
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, atLevel, classId, &own, items);
        }
    }
    return;
}

// a resource, and a later level's change to one
void grantResources(const GrantCall& g) {
    OrderedJson& entity = g.entity;
    const OrderedJson& value = g.value;
    const std::string& classId = g.classId;
    const std::string& identityClass = g.identityClass;
    const GrantSource* source = g.source;
    const ItemCatalog* items = g.items;
    const std::string& kind = g.kind;
    if (kind == "resource") {
        const std::string resourceId = textMember(value, "resourceId");
        const std::string inferred = !classId.empty() ? classId : identityClass;
        std::string srcKind, srcId;
        bool hasSource = false;
        if (source) {
            srcKind = source->kind;
            srcId = source->id;
            hasSource = true;
        } else if (!inferred.empty()) {
            srcKind = "class";
            srcId = inferred;
            hasSource = true;
        }
        if (hasSource) {
            grantEntitlement(entity, recordOf("resource_grant", resourceId, srcKind, srcId, source ? source->choiceId : std::string()), items);
        }
        OrderedJson& custom = entity["resources"]["custom"];
        for (const auto& c : custom) {
            if (textMember(c, "id") == resourceId) return;
        }
        OrderedJson r = OrderedJson::object();
        r["id"] = resourceId;
        r["name"] = value.contains("name") ? value["name"] : OrderedJson(nullptr);
        r["current"] = intMember(value, "maximum", 0);
        r["maximum"] = intMember(value, "maximum", 0);
        if (value.contains("recharge")) r["recharge"] = value["recharge"];
        for (const char* key : kCountFormula)
            if (truthyMember(value, key)) r[key] = value[key];
        if (value.contains("maxFormula") && value["maxFormula"].is_string()) r["maxFormula"] = value["maxFormula"];
        if (value.contains("giftable") && value["giftable"].is_object()) r["giftable"] = value["giftable"];
        if (hasSource) {
            r["sourceKind"] = srcKind;
            if (!srcId.empty()) r["sourceId"] = srcId;
        }
        custom.push_back(r);
        return;
    }

    if (kind == "resource_upgrade") {
        const std::string resourceId = textMember(value, "resourceId");
        OrderedJson* resource = nullptr;
        for (auto& r : entity["resources"]["custom"]) {
            if (textMember(r, "id") == resourceId) {
                resource = &r;
                break;
            }
        }
        if (!resource) return;
        std::string upKind = "manual", upId, upChoice;
        if (source) {
            upKind = source->kind;
            upId = source->id;
            upChoice = source->choiceId;
        } else if (!classId.empty()) {
            upKind = "class";
            upId = classId;
        }
        OrderedJson kept = OrderedJson::array();
        OrderedJson previous;   // the contribution this replaces: it keeps whatever else is written on it (DATA-007)
        double otherAmount = 0;
        if (isArray(entity, "entitlements")) {
            for (const auto& e : entity["entitlements"]) {
                const bool same = textMember(e, "kind") == "resource_upgrade" && textMember(e, "key") == resourceId && textMember(e, "sourceKind") == upKind &&
                                  textMember(e, "sourceId") == upId && textMember(e, "choiceId") == upChoice;
                if (same) {
                    if (previous.is_null()) previous = e;
                    continue;
                }
                kept.push_back(e);
                if (textMember(e, "kind") == "resource_upgrade" && textMember(e, "key") == resourceId && e.contains("amount") && e["amount"].is_number()) {
                    otherAmount += e["amount"].get<double>();
                }
            }
        }
        const double maximum = numberMember(*resource, "maximum");
        const double baseMaximum = hasNumber(*resource, "baseMaximum") ? (*resource)["baseMaximum"].get<double>() : std::max(0.0, maximum - otherAmount);
        const double amount = numberMember(value, "newMaximum", 0.0) - (baseMaximum + otherAmount);
        (*resource)["baseMaximum"] = static_cast<int>(baseMaximum);
        if (value.contains("recharge") && truthyMember(value, "recharge")) (*resource)["recharge"] = value["recharge"];
        entity["entitlements"] = kept;
        OrderedJson rec = recordOf("resource_upgrade", resourceId, upKind, upId, upChoice);
        if (previous.is_object()) {
            for (const auto& [member, v] : previous.items()) {
                if (!rec.contains(member)) rec[member] = v;
            }
        }
        rec["amount"] = static_cast<int>(amount);
        grantEntitlement(entity, rec, items);
        recomputeResourceMaximums(entity);
        return;
    }
}

// proficiencies, the subclass choice, speed, and the start of spellcasting
void grantTraits(const GrantCall& g) {
    OrderedJson& entity = g.entity;
    const OrderedJson& value = g.value;
    const int atLevel = g.atLevel;
    const std::string& classId = g.classId;
    const std::string& identityClass = g.identityClass;
    const GrantSource* source = g.source;
    const ItemCatalog* items = g.items;
    const std::string& kind = g.kind;
    if (kind == "proficiency") {
        std::string srcKind = "manual", srcId;
        if (source) {
            srcKind = source->kind;
            srcId = source->id;
        } else if (!classId.empty()) {
            srcKind = "class";
            srcId = classId;
        }
        const std::string choice = source ? source->choiceId : std::string();
        auto add = [&](const char* listKey, const char* recordKind) {
            if (!isArray(value, listKey)) return;
            for (const auto& k : value[listKey]) {
                if (k.is_string()) grantEntitlement(entity, recordOf(recordKind, k.get<std::string>(), srcKind, srcId, choice), items);
            }
        };
        add("armor", "armor_proficiency");
        add("weapons", "weapon_proficiency");
        add("tools", "tool_proficiency");
        add("languages", "language");
        return;
    }

    if (kind == "subclass_unlock") {
        const std::string owner = !classId.empty() ? classId : identityClass;
        const std::string choiceId = "subclass_unlock_" + owner + "_" + std::to_string(atLevel);
        for (const auto& c : entity["choices"]) {
            if (textMember(c, "id") == choiceId) return;
        }
        OrderedJson def = OrderedJson::object();
        def["id"] = choiceId;
        def["prompt"] = "Choose your " + owner + " subclass";
        def["kind"] = "subclass";
        def["count"] = 1;
        def["pool"] = OrderedJson::array();
        def["grants"] = OrderedJson::array();
        def["required"] = true;
        def["resolved"] = false;
        def["forClassId"] = owner;
        OrderedJson state = OrderedJson::object();
        state["id"] = choiceId;
        state["definition"] = def;
        state["grantedAt"] = atLevel;
        state["resolved"] = false;
        state["selections"] = OrderedJson::array();
        entity["choices"].push_back(state);
        return;
    }

    if (kind == "speed") {
        OrderedJson& resources = entity["resources"];
        resources["speed"] = intMember(resources, "speed") + (value.is_number() ? static_cast<int>(value.get<double>()) : 0);
        return;
    }

    if (kind == "init_spellcasting") {
        const std::string ability = textMember(value, "ability");
        if (hasSpellcasting(entity)) {
            entity["spellcasting"]["ability"] = ability;
        } else {
            entity["spellcasting"] = emptySpellcasting(ability);
        }
        return;
    }
}

// spell slots, spells known, and a starting item
void grantSpellsAndItems(const GrantCall& g) {
    OrderedJson& entity = g.entity;
    const OrderedJson& value = g.value;
    const std::string& classId = g.classId;
    const std::string& identityClass = g.identityClass;
    const GrantSource* source = g.source;
    const ItemCatalog* items = g.items;
    const std::string& kind = g.kind;
    if (kind == "spell_slots") {
        const int slotLevel = intMember(value, "level");
        std::array<int, 9> row{};
        bool have = false;
        if (isArray(value, "slotsTable")) {
            for (const auto& r : value["slotsTable"]) {
                if (intMember(r, "level") != slotLevel) continue;
                if (isArray(r, "slots")) {
                    for (size_t i = 0; i < 9 && i < r["slots"].size(); ++i) row[i] = r["slots"][i].is_number() ? r["slots"][i].get<int>() : 0;
                    have = true;
                }
                break;
            }
        } else {
            const Table* table = slotTableOfClass(!classId.empty() ? classId : identityClass);
            if (table && slotLevel >= 1 && slotLevel <= 20) {
                row = (*table)[slotLevel - 1];
                have = true;
            }
        }
        if (!have || !hasSpellcasting(entity)) return;
        const OrderedJson oldSlots = entity["spellcasting"]["slots"];
        std::array<int, 9> totals = row;
        entity["spellcasting"]["slots"] = preserveUsedSlots(oldSlots.is_object() ? &oldSlots : nullptr, totals);
        return;
    }

    if (kind == "known_spells") {
        if (!hasSpellcasting(entity)) return;
        std::string srcKind = "manual", srcId;
        if (source) {
            srcKind = source->kind;
            srcId = source->id;
        } else if (!classId.empty()) {
            srcKind = "class";
            srcId = classId;
        }
        const std::string choice = source ? source->choiceId : std::string();
        auto add = [&](const char* listKey, const char* recordKind) {
            if (!isArray(value, listKey)) return;
            for (const auto& k : value[listKey]) {
                if (k.is_string()) grantEntitlement(entity, recordOf(recordKind, k.get<std::string>(), srcKind, srcId, choice), items);
            }
        };
        add("cantripIds", "cantrip_access");
        add("spellIds", "spell_access");
        return;
    }
}

} // namespace

void applyStartingItem(OrderedJson& entity, const OrderedJson& grant, IdSource& ids) {
    const OrderedJson& value = grant.contains("value") ? grant["value"] : grant;
    if (!value.is_string()) return;
    OrderedJson instance = OrderedJson::object();
    instance["id"] = itemInstanceId(ids);
    instance["itemId"] = value.get<std::string>();
    instance["quantity"] = 1;
    instance["attuned"] = false;
    instance["features"] = OrderedJson::array();
    entity["inventory"]["carried"].push_back(instance);
}

void applyLevelGrant(OrderedJson& entity, const OrderedJson& grant, int atLevel, const std::string& classId, const GrantSource* source,
                     const ItemCatalog* items, IdSource& ids) {
    if (textMember(grant, "kind") == "starting_item") applyStartingItem(entity, grant, ids);
    else applyGrant(entity, grant, atLevel, classId, source, items);
}

void applyGrant(OrderedJson& entity, const OrderedJson& grant, int atLevel, const std::string& classId, const GrantSource* source, const ItemCatalog* items) {
    const std::string kind = textMember(grant, "kind");
    static const std::set<std::string> known = {"feature", "resource",          "resource_upgrade", "proficiency", "subclass_unlock",
                                                "speed",   "init_spellcasting", "spell_slots",      "known_spells"};
    if (!known.count(kind)) return;
    initializeEntitlementInputs(entity, items);
    const OrderedJson value = grant.contains("value") ? grant["value"] : OrderedJson();
    const std::string identityClass = textMember(entity["identity"], "classId");
    const GrantCall g{entity, grant, value, atLevel, classId, identityClass, source, items, kind};
    if (kind == "feature") grantFeature(g);
    else if (kind == "resource" || kind == "resource_upgrade") grantResources(g);
    else if (kind == "proficiency" || kind == "subclass_unlock" || kind == "speed" || kind == "init_spellcasting") grantTraits(g);
    else grantSpellsAndItems(g);
}

void removeFeature(OrderedJson& entity, const std::string& featureId) {
    if (featureId.empty()) return;

    if (isArray(entity, "features")) {
        OrderedJson kept = OrderedJson::array();
        bool givenByItself = false;
        for (const auto& f : entity["features"]) {
            if (textMember(f, "id") != featureId) {
                kept.push_back(f);
                continue;
            }
            const std::string from = textMember(objectOrEmpty(f, "source"), "kind");
            givenByItself = from == "race" || from == "subclass";
        }
        entity["features"] = kept;
        if (givenByItself) rememberTakenOff(entity, featureId);
    }

    auto sourcedByThisFeature = [&](const OrderedJson& record) {
        return textMember(record, "sourceKind") == "feature" && textMember(record, "sourceId") == featureId;
    };

    if (isArray(entity, "entitlements")) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& e : entity["entitlements"]) {
            if (!sourcedByThisFeature(e)) kept.push_back(e);
        }
        entity["entitlements"] = kept;
    }

    if (isObject(entity, "resources") && isArray(entity["resources"], "custom")) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& r : entity["resources"]["custom"]) {
            if (!sourcedByThisFeature(r)) kept.push_back(r);
        }
        entity["resources"]["custom"] = kept;
    }

    // only an UNRESOLVED choice this feature opened is swept; a resolved one is left as history
    if (isArray(entity, "choices")) {
        const std::string prefix = featureId + ":";
        OrderedJson kept = OrderedJson::array();
        for (const auto& c : entity["choices"]) {
            const bool openedByThisFeature = textMember(c, "id").rfind(prefix, 0) == 0;
            if (!(openedByThisFeature && !truthyMember(c, "resolved"))) kept.push_back(c);
        }
        entity["choices"] = kept;
    }
    // the same for a choice it opened that is still waiting for an earlier answer (core/ruleset/dnd5e/rules/ChoiceChains)
    if (isArray(entity, "lockedChoices")) {
        const std::string prefix = featureId + ":";
        OrderedJson kept = OrderedJson::array();
        for (const auto& c : entity["lockedChoices"]) {
            if (textMember(c, "id").rfind(prefix, 0) != 0) kept.push_back(c);
        }
        if (kept.empty()) entity.erase("lockedChoices");
        else entity["lockedChoices"] = kept;
    }
}

void removeFeaturesFromSource(OrderedJson& entity, const std::string& sourceKind, const std::string& sourceId) {
    if (sourceKind.empty() || sourceId.empty()) return;
    auto taggedThisSource = [&](const OrderedJson& record) {
        return textMember(record, "sourceKind") == sourceKind && textMember(record, "sourceId") == sourceId;
    };

    std::vector<std::string> featureIds;
    if (isArray(entity, "features")) {
        for (const auto& f : entity["features"]) {
            if (isObject(f, "source") && textMember(f["source"], "kind") == sourceKind && textMember(f["source"], "refId") == sourceId) {
                featureIds.push_back(textMember(f, "id"));
            }
        }
    }
    for (const auto& id : featureIds) removeFeature(entity, id);

    // anything tagged this source directly, not through one of the features just removed (mobile's revokeResourceSource)
    if (isArray(entity, "entitlements")) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& e : entity["entitlements"]) {
            if (!taggedThisSource(e)) kept.push_back(e);
        }
        entity["entitlements"] = kept;
    }
    if (isObject(entity, "resources") && isArray(entity["resources"], "custom")) {
        OrderedJson kept = OrderedJson::array();
        for (const auto& r : entity["resources"]["custom"]) {
            if (!taggedThisSource(r)) kept.push_back(r);
        }
        entity["resources"]["custom"] = kept;
    }
}

OrderedJson slotsTableForStyle(const std::string& style) {
    const Table* table = tableForStyle(style);
    if (!table) return nullptr;
    OrderedJson rows = OrderedJson::array();
    for (int level = 1; level <= 20; ++level) {
        OrderedJson slots = OrderedJson::array();
        for (int n : (*table)[level - 1]) slots.push_back(n);
        rows.push_back(OrderedJson{{"level", level}, {"slots", slots}});
    }
    return rows;
}

// ── levelUpClass ─────────────────────────────────────────────────────────────────────────────────────────────────────────────

namespace {

// What an "asi" choice may be taken as under the table's asiMode: "asi", "feat", or empty for either (the default, nothing is written).
// "both" splits one level into two decisions, so the class's own choice becomes the improvement and a feat-only choice is queued beside it.
// A table without feats offers the improvement alone, whatever asiMode says: the more specific rule (no feats at all) wins.
std::string allowFor(const std::string& asiMode, bool featsEnabled) {
    if (!featsEnabled) return "asi";
    if (asiMode == "asi_only" || asiMode == "both") return "asi";
    if (asiMode == "feat_only") return "feat";
    return std::string();
}

// addHitDie: one more die of this size, in its own pool when the character mixes sizes
void addHitDie(OrderedJson& resources, int die) {
    OrderedJson& hitDice = resources["hitDice"];
    OrderedJson pools = OrderedJson::array();
    if (isArray(hitDice, "pools")) {
        pools = hitDice["pools"];
    } else if (intMember(hitDice, "total") > 0) {
        pools.push_back(
            OrderedJson{{"die", intMember(hitDice, "die")}, {"total", intMember(hitDice, "total")}, {"remaining", intMember(hitDice, "remaining")}});
    }
    bool found = false;
    for (auto& p : pools) {
        if (intMember(p, "die") == die) {
            p["total"] = intMember(p, "total") + 1;
            p["remaining"] = intMember(p, "remaining") + 1;
            found = true;
            break;
        }
    }
    if (!found) pools.push_back(OrderedJson{{"die", die}, {"total", 1}, {"remaining", 1}});
    int total = 0, remaining = 0;
    for (const auto& p : pools) {
        total += intMember(p, "total");
        remaining += intMember(p, "remaining");
    }
    // updated in place: a member the app does not know of stays
    if (!hitDice.is_object()) hitDice = OrderedJson::object();
    hitDice["die"] = die;
    hitDice["total"] = total;
    hitDice["remaining"] = remaining;
    if (pools.size() > 1) hitDice["pools"] = pools;
    else hitDice.erase("pools");
}

} // namespace

std::vector<int> classSpellSlotsAtLevel(const std::string& classId, int level, const ItemCatalog* catalog) {
    return classSpellSlotsAtLevelImpl(classId, level, catalog);
}

int rollHitDie(int die, Rng& rng) { return die < 1 ? 0 : roll(DiceExpr{1, die, 0}, rng); }

int hitPointGain(int die, int modifier, bool veryFirstLevel, const LevelRules& rules, int rolled) {
    int base;
    if (veryFirstLevel || rules.hpMode == "max") base = die;
    else if (rules.hpMode == "fixed") base = die / 2 + 1;
    else base = rules.hpMinHalfDie ? std::max(rolled, (die + 1) / 2) : rolled;
    return std::max(1, base + modifier);
}

int estimateHitPoints(int die, int level, int modifier, const std::string& hpMode) {
    if (level <= 0) return 0;
    LevelRules rules;
    rules.hpMode = hpMode == "max" ? "max" : "fixed";
    int total = hitPointGain(die, modifier, true, rules);
    for (int l = 2; l <= level; ++l) total += hitPointGain(die, modifier, false, rules);
    return total;
}

int improvementChoicesAhead(const std::string& classId, int level, const ItemCatalog& catalog, const LevelRules& rules) {
    const OrderedJson* cls = catalog.findClass(classId);
    if (!cls || level <= 0) return 0;
    const OrderedJson progression = classProgression(*cls);
    if (!isArray(progression, "entries")) return 0;
    int ahead = 0;
    for (const auto& entry : progression["entries"]) {
        if (intMember(entry, "level") > level || !isArray(entry, "choices")) continue;
        for (const auto& choice : entry["choices"]) {
            if (textMember(choice, "kind") != "asi") continue;
            ++ahead;
            if (rules.asiMode == "both" && rules.featsEnabled) ++ahead;   // the feat that goes with the improvement
        }
    }
    if (rules.bonusFeatEveryLevel && rules.featsEnabled) ahead += level;   // one at every character level
    return ahead;
}

namespace {

// the class's progression with the subclass the character holds in it merged in (mergeSubclassIntoProgression); a refusal when the
// subclass is not installed
std::optional<std::string> mergeSubclass(std::map<int, OrderedJson>& merged, const ItemCatalog& catalog, const std::string& classId,
                                         const ClassLevel& existing) {
    const OrderedJson* sub = catalog.findSubclass(classId, existing.subclassId);
    if (!sub) return "The subclass \"" + existing.subclassId + "\" is not in the installed content packs.";
    if (isArray(*sub, "entries")) {
        for (const auto& e : (*sub)["entries"]) {
            const int level = intMember(e, "level");
            auto it = merged.find(level);
            if (it == merged.end()) {
                merged[level] = e;
            } else {
                OrderedJson grants = isArray(it->second, "grants") ? it->second["grants"] : OrderedJson::array();
                OrderedJson choices = isArray(it->second, "choices") ? it->second["choices"] : OrderedJson::array();
                if (isArray(e, "grants"))
                    for (const auto& g : e["grants"]) grants.push_back(g);
                if (isArray(e, "choices"))
                    for (const auto& c : e["choices"]) choices.push_back(c);
                it->second["grants"] = grants;
                it->second["choices"] = choices;
            }
        }
    }
    return std::nullopt;
}

// hit points (applyHP / calculateLevelUpHpGain); a refusal for a roll the die cannot give
std::optional<std::string> gainHitPoints(CharacterDocument& work, const ItemCatalog& catalog, const LevelRules& rules, const std::string& hpAbility, int die,
                                         bool isVeryFirstLevel, std::optional<int> manualHpRoll) {
    OrderedJson& entity = work.entity();
    const NativeDerived nd = recomputeDerived(work, &catalog);
    const int score = nd.abilityScores.contains(hpAbility) && nd.abilityScores[hpAbility].is_number() ? nd.abilityScores[hpAbility].get<int>() : 10;
    // Constitution is the character's own, with a beast form set aside, as the maximum itself follows it (followConModifier); another ability is read as it stands
    const int mod = hpAbility == "con" ? ownConModifier(work, &catalog) : abilityModifier(score);
    // a roll that the die cannot give is not a roll (creation refuses the same; here it was left to the window)
    if (manualHpRoll && rules.hpMode == "rolled" && !isVeryFirstLevel && (*manualHpRoll < 1 || (die > 0 && *manualHpRoll > die))) {
        return "The hit point roll must be from 1 to " + std::to_string(die) + ".";
    }
    const int gain = hitPointGain(die, mod, isVeryFirstLevel, rules, manualHpRoll ? *manualHpRoll : 0);
    OrderedJson& hp = entity["resources"]["hp"];
    hp["current"] = intMember(hp, "current") + gain;
    hp["maximum"] = intMember(hp, "maximum") + gain;
    addHitDie(entity["resources"], die);
    return std::nullopt;
}

}   // namespace

void grantSecondClass(OrderedJson& entity, const OrderedJson& classRecord, const ItemCatalog& catalog) {
    if (!isObject(classRecord, "multiclassProficiencies")) return;
    const std::string classId = textMember(classRecord, "id");
    const GrantSource classSource{"class", classId, ""};
    OrderedJson fixed = classRecord["multiclassProficiencies"];
    const OrderedJson choices = isArray(fixed, "choices") ? fixed["choices"] : OrderedJson::array();
    fixed.erase("choices");
    applyGrant(entity, OrderedJson{{"kind", "proficiency"}, {"value", fixed}}, 1, classId, nullptr, &catalog);
    for (const auto& choice : choices) {
        const auto asked = [&](const char* list) {
            if (!isArray(entity, list)) return false;
            return std::any_of(entity[list].begin(), entity[list].end(), [&](const OrderedJson& c) {
                return isObject(c, "definition") && textMember(c["definition"], "id") == textMember(choice, "id");
            });
        };
        if (asked("choices") || asked("lockedChoices")) continue;
        OrderedJson queued = choice;
        queued["forClassId"] = classId;
        queueChoice(entity, queued, 1, classId, &classSource);
    }
}

namespace {

// the level's choices: settled at once when nothing is left to decide, else queued (an improvement as the table's rule has it)
void queueLevelChoices(OrderedJson& entity, const OrderedJson& entry, const ItemCatalog& catalog, const LevelRules& rules, const std::string& classId,
                       int newClassLevel, bool isReducedMulticlassEntry, IdSource& ids) {
    if (!isArray(entry, "choices")) return;
    const GrantSource classSource{"class", classId, ""};
    for (const auto& choice : entry["choices"]) {
        const std::string kind = textMember(choice, "kind");
        if (isReducedMulticlassEntry && (kind == "skill" || kind == "tool" || kind == "equipment")) continue;
        if (canAutoResolve(choice)) {
            if (isArray(choice, "pool") && !choice["pool"].empty() && isArray(choice, "grants")) {
                for (const auto& g : choice["grants"]) applyLevelGrant(entity, g, newClassLevel, classId, nullptr, &catalog, ids);
            }
        } else {
            OrderedJson queued = choice;
            queued["forClassId"] = classId;
            const bool isAsi = kind == "asi";
            if (isAsi) {
                const std::string allow = allowFor(rules.asiMode, rules.featsEnabled);
                if (!allow.empty()) {
                    queued["allow"] = allow;
                    // the prompt says what the window will actually offer
                    queued["prompt"] = allow == "asi" ? "Choose an Ability Score Increase (+2 to one or +1 to two)." : "Choose a Feat.";
                }
            }
            queueChoice(entity, queued, newClassLevel, classId, &classSource);
            if (isAsi && rules.asiMode == "both" && rules.featsEnabled) {
                // the other half of "both": a feat, as its own decision at the same level
                OrderedJson feat = OrderedJson::object();
                feat["id"] = textMember(choice, "id") + "_feat";
                feat["prompt"] = "Choose a Feat (house rule: this level gives an Ability Score Increase and a Feat).";
                feat["kind"] = "asi";
                feat["allow"] = "feat";
                feat["count"] = 1;
                feat["pool"] = "all";
                feat["grants"] = OrderedJson::array();
                feat["required"] = true;
                feat["resolved"] = false;
                feat["forClassId"] = classId;
                queueChoice(entity, feat, newClassLevel, classId, &classSource);
            }
        }
    }
}

// the bonus-feat house rule, keyed by total character level so two classes never collide
void queueBonusFeat(OrderedJson& entity, const LevelRules& rules, int characterLevelAfter) {
    if (!rules.bonusFeatEveryLevel || !rules.featsEnabled) return;
    const std::string id = "bonus_feat_lvl_" + std::to_string(characterLevelAfter);
    bool queued = false;
    for (const auto& c : entity["choices"]) queued = queued || textMember(c, "id") == id;
    if (!queued) {
        OrderedJson def = OrderedJson::object();
        def["id"] = "bonus_feat_lvl";
        def["prompt"] = "Bonus feat at level " + std::to_string(characterLevelAfter) + " (house rule).";
        def["kind"] = "asi";
        // a bonus feat is a feat; under the other modes it follows the table's rule, as the phone app's picker does
        const std::string allow = rules.asiMode == "both" ? std::string("feat") : allowFor(rules.asiMode, rules.featsEnabled);
        if (!allow.empty()) def["allow"] = allow;
        def["count"] = 1;
        def["pool"] = "all";
        def["grants"] = OrderedJson::array();
        def["required"] = true;
        def["resolved"] = false;
        queueChoice(entity, def, characterLevelAfter, std::string(), nullptr);
    }
}

// the class list with the level taken
void advanceClassList(OrderedJson& entity, const OrderedJson& before, const std::string& classId, bool isNewClass, int newClassLevel) {
    OrderedJson nextClasses = OrderedJson::array();
    for (const auto& c : classEntriesOf(before)) {
        if (intMember(c, "level") > 0) nextClasses.push_back(c);
    }
    if (isNewClass) {
        nextClasses.push_back(OrderedJson{{"classId", classId}, {"subclassId", nullptr}, {"level", 1}});
    } else {
        for (auto& c : nextClasses) {
            if (textMember(c, "classId") == classId) c["level"] = newClassLevel;
        }
    }
    entity["identity"]["classes"] = nextClasses;
    syncLegacyIdentity(entity);
}

}   // namespace

std::optional<std::string> settleSpellSlots(OrderedJson& entity, const OrderedJson& before, const ItemCatalog& catalog, const LevelRules& rules) {
    if (!hasSpellcasting(entity)) return std::nullopt;
    std::vector<ClassLevel> finalClasses;
    for (const auto& c : classLevelsOf(entity)) {
        if (c.level > 0) finalClasses.push_back(c);
    }
    if (finalClasses.empty()) return std::nullopt;
    // each class as a caster, by what its record says, or its subclass's when that is what casts (casterOf)
    struct Def {
        ClassLevel cl;
        std::string style;   // the one a record states; "" for a class only the books' lists name
        std::optional<Row> slots;   // its own progression's at its level
        bool halfRoundsUp = false;
        bool subclassMissing = false;
    };
    std::vector<Def> definitions;
    for (const auto& c : finalClasses) {
        const OrderedJson* def = catalog.findClass(c.classId);
        if (!def && finalClasses.size() > 1) return "The class \"" + c.classId + "\" is not in the installed content packs.";
        Def d{c, recordedStyle(c.classId, &catalog), std::nullopt};
        auto records = catalog.classRecords("class", c.classId);
        if (d.style.empty() && !c.subclassId.empty()) {
            const auto ofSubclass = catalog.classRecords("subclass", c.subclassId);
            d.subclassMissing = ofSubclass.empty();
            for (const OrderedJson* sub : ofSubclass) {
                if (d.style.empty()) d.style = textMember(*sub, "spellcastingStyle");
            }
            if (!d.style.empty()) records = ofSubclass;
        }
        d.slots = recordedRow(records, c.level);
        // SRD 5.2.1 counts every half caster's levels rounded up; before it, only a class that casts from its first level does
        const Table* own = slotTableOfClass(c.classId);
        d.halfRoundsUp = def && dnd5e::editionRule(textMember(*def, "rulesetId"), "halfCastersRoundUp")
                             ? rules.halfCastersRoundUp
                             : anySlot(own ? std::optional<Row>((*own)[0]) : recordedRow(records, 1));
        definitions.push_back(std::move(d));
    }
    std::vector<ClassLevel> oldClasses;
    for (const auto& c : classLevelsOf(before)) {
        if (c.level > 0) oldClasses.push_back(c);
    }
    const OrderedJson* oldSc = hasSpellcasting(before) ? &before["spellcasting"] : nullptr;
    const bool hasOldPact = oldSc && isObject(*oldSc, "pactSlots");
    bool oldPactOnly = false;
    if (oldClasses.size() == 1 && !hasOldPact) {
        oldPactOnly = isPactClass(oldClasses[0].classId, oldClasses[0].subclassId, &catalog);
        for (const OrderedJson* sub : catalog.classRecords("subclass", oldClasses[0].subclassId))
            oldPactOnly = oldPactOnly || textMember(*sub, "spellcastingStyle") == "pact";
    }
    const OrderedJson* oldNormal = (oldPactOnly || !oldSc) ? nullptr : (isObject(*oldSc, "slots") ? &(*oldSc)["slots"] : nullptr);
    const OrderedJson* oldPact = nullptr;
    if (hasOldPact) oldPact = &(*oldSc)["pactSlots"];
    else if (oldPactOnly && oldSc && isObject(*oldSc, "slots")) oldPact = &(*oldSc)["slots"];

    const Def* pactClass = nullptr;
    for (const auto& d : definitions) {
        if (d.style == "pact" || pactTableFor(d.cl.classId, d.cl.subclassId)) {
            pactClass = &d;
            break;
        }
    }
    Row pactMax{};
    if (pactClass) {
        const Table* table = pactTableFor(pactClass->cl.classId, pactClass->cl.subclassId);
        const int level = pactClass->cl.level;
        pactMax = pactClass->slots ? *pactClass->slots : (table ? *table : kWarlock)[level >= 1 && level <= 20 ? level - 1 : 0];
    }

    auto casterType = [](const Def& d) {
        if (!d.style.empty()) return d.style;
        return dnd5e::isDeclaredThirdCaster(d.cl.classId, d.cl.subclassId) ? std::string("third") : casterTypeOfClass(d.cl.classId);
    };
    // what one class adds to the combined caster level
    auto casterLevelOf = [&](const Def& d) {
        const std::string type = casterType(d);
        if (type == "full") return d.cl.level;
        if (type == "half") return d.halfRoundsUp ? (d.cl.level + 1) / 2 : d.cl.level / 2;
        if (type == "third") return d.cl.level / 3;
        return 0;
    };
    // the combined table is for two or more classes that cast; with one, that class's own table at its own level (SRD 5.1 and 5.2.1, Multiclassing).
    // A class that adds nothing yet has no Spellcasting feature yet (a 2014 Ranger 1), so it does not count, as in the phone app.
    const Def* soleCaster = nullptr;
    if (finalClasses.size() > 1 && rules.soleCasterOwnTable) {
        int casters = 0;
        for (const auto& d : definitions) {
            if (casterLevelOf(d) == 0) continue;
            ++casters;
            soleCaster = &d;
        }
        if (casters != 1) soleCaster = nullptr;
    }
    std::array<int, 9> normalMax{};
    if (finalClasses.size() > 1 && !soleCaster) {
        int casterLevel = 0;
        for (const auto& d : definitions) casterLevel += casterLevelOf(d);
        if (casterLevel > 0) {
            normalMax = kFull[std::min(casterLevel, 20) - 1];   // past twenty there is no row: the last one stands
        } else if (std::any_of(definitions.begin(), definitions.end(), [](const Def& d) { return d.subclassMissing; })) {
            normalMax = totalsOf(entity["spellcasting"]["slots"]);   // nothing here casts, but the record of a subclass that might is not installed
        }
    } else if (pactClass && !soleCaster) {
        // all zero
    } else {
        const Def& own = soleCaster ? *soleCaster : definitions[0];
        const Table* table = own.style.empty() ? slotTableOfClass(own.cl.classId) : nullptr;
        if (table && own.cl.level <= 20) normalMax = (*table)[own.cl.level - 1];
        else if (own.slots) normalMax = *own.slots;
        else normalMax = totalsOf(entity["spellcasting"]["slots"]);   // neither a table nor a record says: what its level's grants just wrote
    }
    OrderedJson& sc = entity["spellcasting"];
    sc["slots"] = preserveUsedSlots(oldNormal, normalMax);
    if (pactClass) sc["pactSlots"] = preservePactUsedSlots(oldPact, pactMax);
    else sc.erase("pactSlots");
    return std::nullopt;
}

bool repairSpellSlots(OrderedJson& entity, const ItemCatalog& catalog) {
    const auto hasSlots = [](const OrderedJson& e) {
        for (const char* pool : {"slots", "pactSlots"}) {
            if (isObject(e["spellcasting"], pool) && anySlot(totalsOf(e["spellcasting"][pool]))) return true;
        }
        return false;
    };
    if (!hasSpellcasting(entity) || hasSlots(entity)) return false;
    OrderedJson repaired = entity;
    if (settleSpellSlots(repaired, entity, catalog, LevelRules{}) || !hasSlots(repaired)) return false;
    entity = std::move(repaired);
    return true;
}

std::optional<ClassTableEntry> classTableEntry(const OrderedJson& entity, const char* field, const ItemCatalog& catalog) {
    std::optional<ClassTableEntry> most;
    for (const auto& c : classLevelsOf(entity)) {
        for (const OrderedJson* record : catalog.classRecords("class", c.classId)) {
            const OrderedJson* table = arrayMember(*record, field);
            if (!table || c.level < 1 || static_cast<size_t>(c.level) > table->size() || !(*table)[static_cast<size_t>(c.level - 1)].is_number()) continue;
            const int value = (*table)[static_cast<size_t>(c.level - 1)].get<int>();
            if (!most || value > most->value) most = ClassTableEntry{c.level, value};
            break;
        }
    }
    return most;
}

std::optional<int> classTableNumber(const OrderedJson& entity, const char* field, const ItemCatalog& catalog) {
    const auto entry = classTableEntry(entity, field, catalog);
    return entry ? std::optional<int>(entry->value) : std::nullopt;
}

LevelUpResult levelUpClass(CharacterDocument& character, IdSource& ids, const std::string& classId, const ItemCatalog& catalog, const LevelRules& rules,
                           std::optional<int> manualHpRoll, const mechanics::OverruleSet& overrule) {
    LevelUpResult result;
    mechanics::Gate gate(overrule);
    const OrderedJson before = character.entity();
    auto refuse = [&](const std::string& why) {
        result.note = why;
        return result;
    };

    const OrderedJson* cls = catalog.findClass(classId);
    if (!cls) return refuse("The class \"" + classId + "\" is not in the installed content packs.");
    // a class the packs ship has its full progression; a homebrew class's is made from the fields its builder wrote
    const OrderedJson classProgressionJson = classProgression(*cls);
    if (!isArray(classProgressionJson, "entries")) {
        return refuse("The class \"" + classId + "\" has no level progression the native app can read.");
    }

    std::vector<ClassLevel> classes;
    for (const auto& c : classLevelsOf(before)) {
        if (c.level > 0) classes.push_back(c);
    }
    const ClassLevel* existing = nullptr;
    for (const auto& c : classes) {
        if (c.classId == classId) {
            existing = &c;
            break;
        }
    }
    const bool isNewClass = existing == nullptr;
    // twenty levels in all is where the game ends: said here, where the level is taken, and not left to whoever calls
    int levelBefore = 0;
    for (const auto& c : classes) levelBefore += c.level;
    if (levelBefore >= 20) return refuse("This character is already level 20, the highest there is.");
    // the abilities every class involved asks for, unless the table lets a character take any class
    if (isNewClass && !classes.empty() && rules.multiclassPrerequisites) {
        const auto lacks = multiclassLacks(character, classId, catalog);
        if (!lacks.empty()) {
            std::string why = "The abilities for multiclassing are short: ";
            for (size_t i = 0; i < lacks.size(); ++i) why += (i > 0 ? "; " : "") + lacks[i].text;
            if (!gate.pass({restriction::kMulticlassRequirements, why + "."})) {
                result.blockedBy = gate.blocked();
                return refuse(why + ".");
            }
        }
    }
    // a table of single-class characters: the class it has goes on, no other is begun
    if (isNewClass && !classes.empty() && !rules.allowMulticlass)
        return refuse("This table does not allow multiclassing: a level can only be taken in the class the character has.");
    const int characterLevelBefore = intMember(before["identity"], "level");
    const bool wasLevelZero = characterLevelBefore == 0;
    const int newClassLevel = (existing ? existing->level : 0) + 1;
    const bool isVeryFirstLevel = wasLevelZero && newClassLevel == 1;
    const int characterLevelAfter = characterLevelBefore + 1;

    // the class's progression, with the subclass the character holds in it merged in (mergeSubclassIntoProgression)
    std::map<int, OrderedJson> merged;
    for (const auto& e : classProgressionJson["entries"]) merged[intMember(e, "level")] = e;
    if (existing && !existing->subclassId.empty()) {
        if (const auto refused = mergeSubclass(merged, catalog, classId, *existing)) return refuse(*refused);
    }
    auto entryIt = merged.find(newClassLevel);
    if (entryIt == merged.end()) return refuse("The class has no further levels in its progression.");
    OrderedJson entry = entryIt->second;
    // the spell choices the 2014 SRD class table gives at this level and the record does not carry (CRE-05); judged on the class's own entry, so
    // that a subclass's bonus cantrip does not hide a missing class cantrip
    {
        OrderedJson classOwn = OrderedJson::object();
        for (const auto& e : classProgressionJson["entries"]) {
            if (intMember(e, "level") == newClassLevel) classOwn = e;
        }
        const OrderedJson missing = rules.fillSrdSpellGaps ? dnd5eMissingSpellChoices(classId, newClassLevel, classOwn) : OrderedJson::array();
        if (!missing.empty()) {
            if (!isArray(entry, "choices")) entry["choices"] = OrderedJson::array();
            for (const auto& c : missing) entry["choices"].push_back(c);
        }
    }
    const std::string hpAbility = textMember(classProgressionJson, "hpAbility").empty() ? std::string("con") : textMember(classProgressionJson, "hpAbility");
    const int die = intMember(entry, "hpDie") > 0 ? intMember(entry, "hpDie") : intMember(*cls, "hitDie");   // a level only its subclass has names none

    if (rules.hpMode == "rolled" && !isVeryFirstLevel && !manualHpRoll) {
        return refuse("Hit points are rolled in this campaign: enter the number rolled on the hit die.");
    }

    CharacterDocument work = character;
    OrderedJson& entity = work.entity();
    const bool isReducedMulticlassEntry = isNewClass && !wasLevelZero;
    const std::string abilityBefore = hasSpellcasting(entity) ? textMember(entity["spellcasting"], "ability") : std::string();

    if (const auto refused = gainHitPoints(work, catalog, rules, hpAbility, die, isVeryFirstLevel, manualHpRoll)) return refuse(*refused);

    if (isVeryFirstLevel) {
        OrderedJson prof = OrderedJson::object();
        prof["armor"] = stringList(*cls, "armorProfs");
        prof["weapons"] = stringList(*cls, "weaponProfs");
        prof["tools"] = stringList(*cls, "toolProfs");
        applyGrant(entity, OrderedJson{{"kind", "proficiency"}, {"value", prof}}, 1, classId, nullptr, &catalog);
        if (!entity.contains("proficiencies") || !entity["proficiencies"].is_object()) entity["proficiencies"] = OrderedJson::object();
        entity["proficiencies"]["savingThrows"] = stringList(*cls, "savingThrows");
    }
    if (isReducedMulticlassEntry) grantSecondClass(entity, *cls, catalog);

    if (isArray(entry, "grants")) {
        for (const auto& grant : entry["grants"]) {
            const std::string kind = textMember(grant, "kind");
            if (isReducedMulticlassEntry && (kind == "proficiency" || kind == "starting_item")) continue;
            applyLevelGrant(entity, grant, newClassLevel, classId, nullptr, &catalog, ids);
        }
    }
    queueLevelChoices(entity, entry, catalog, rules, classId, newClassLevel, isReducedMulticlassEntry, ids);
    queueBonusFeat(entity, rules, characterLevelAfter);

    // a multiclass caster keeps the first class's casting ability as its headline value
    if (!abilityBefore.empty() && hasSpellcasting(entity) && textMember(entity["spellcasting"], "ability") != abilityBefore) {
        entity["spellcasting"]["ability"] = abilityBefore;
    }

    advanceClassList(entity, before, classId, isNewClass, newClassLevel);
    if (const auto refused = settleSpellSlots(entity, before, catalog, rules)) return refuse(*refused);

    if (isNewClass) offerToolsInstead(entity, catalog);   // the class may give a tool the background gave already
    reconcileEntity(work, &catalog);
    character = std::move(work);
    result.done = true;
    result.classLevel = newClassLevel;
    result.characterLevel = character.level();
    result.overruled = gate.overruled();
    return result;
}

std::string itemInstanceId(IdSource& ids) { return "item:" + ids.next(); }

}   // namespace grimoire
