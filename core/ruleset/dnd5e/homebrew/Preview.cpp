#include "core/state/IdSource.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"
#include "core/io/JsonMembers.h"

#include "core/ruleset/dnd5e/Dnd5eFacts.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Monster.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/homebrew/Homebrew.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <set>

namespace grimoire {

namespace {

const char* const kAbilities[] = {"str", "dex", "con", "int", "wis", "cha"};

std::string upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

std::string lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

std::string capitalised(std::string s) {
    if (!s.empty()) s[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

// a JavaScript-style number: 12, 2.5; "—" when the value is null or absent
std::string numberText(const OrderedJson* v) {
    if (!v || !v->is_number()) return "\xE2\x80\x94";
    const double d = v->get<double>();
    if (d == std::floor(d) && std::fabs(d) < 9e15) return std::to_string(static_cast<long long>(d));
    std::string s = std::to_string(d);
    while (!s.empty() && s.back() == '0') s.pop_back();
    if (!s.empty() && s.back() == '.') s.pop_back();
    return s;
}

double numberOr(const OrderedJson& o, const char* key, double fallback) {
    const OrderedJson* v = anyMember(o, key);
    return v && v->is_number() ? v->get<double>() : fallback;
}

// the facts a character has that no number shows (src/engine/effectDiff.ts): defences, senses, movement, advantage, gear and languages
std::map<std::string, std::string> factsOf(const CharacterDocument& character, const ItemCatalog& catalog) {
    std::map<std::string, std::string> out;
    for (const auto& view : activeEffectsOf(character, &catalog)) {
        const OrderedJson& e = view.effect;
        const std::string type = textMember(e, "type"), target = textMember(e, "target");
        if (type == "grant_resistance") {
            const std::string kind = textMember(e, "operation") == "vulnerability" ? "Vulnerability" : "Resistance";
            out["res:" + kind + ":" + target] = kind + ": " + target;
        } else if (type == "grant_immunity") {
            out["imm:" + target] = "Immunity: " + target;
        } else if (type == "condition_immunity") {
            out["cimm:" + target] = "Immune to being " + target;
        }
    }
    const OrderedJson& entity = character.entity();
    const OrderedJson* derived = anyMember(entity, "derived");
    if (derived) {
        for (const auto& s : arrayOrEmpty(*derived, "senses")) {
            out["sense:" + textMember(s, "type")] = capitalised(textMember(s, "type")) + ": " + numberText(anyMember(s, "range")) + " ft";
        }
        if (const OrderedJson* movement = anyMember(*derived, "movement"); movement && movement->is_object()) {
            for (auto it = movement->begin(); it != movement->end(); ++it) {
                if (it->is_number() && it->get<double>() != 0) out["move:" + it.key()] = capitalised(it.key()) + " speed: " + numberText(&*it) + " ft";
            }
        }
        for (const auto& a : arrayOrEmpty(*derived, "advantageStates")) {
            out["adv:" + textMember(a, "state") + ":" + textMember(a, "target")] = capitalised(textMember(a, "state")) + ": " + textMember(a, "target");
        }
    }
    if (const OrderedJson* p = anyMember(entity, "proficiencies")) {
        const std::pair<const char*, const char*> lists[] = {
            {"tools", "Tool proficiency"}, {"weapons", "Weapon proficiency"}, {"armor", "Armor proficiency"}, {"languages", "Language"}};
        const char* const keys[] = {"tool", "weapon", "armor", "lang"};
        int i = 0;
        for (const auto& [list, label] : lists) {
            for (const auto& v : arrayOrEmpty(*p, list)) {
                if (v.is_string()) out[std::string(keys[i]) + ":" + lower(v.get<std::string>())] = std::string(label) + ": " + v.get<std::string>();
            }
            ++i;
        }
    }
    return out;
}

std::string skillLabel(const std::string& id, const dnd5e::Vocabulary& vocabulary) {
    for (const auto& e : vocabulary.skills) {
        if (e.id == id) return e.name;
    }
    return id;
}

// the diff of two states of the scratch character, as the builders' Test lists it (buildFeatSummaryRows, then buildEquipmentSummaryRows'
// attacks, then what the class and race tests add: new features, new pools, slots)
std::vector<std::string> summaryRows(const CharacterDocument& before, const CharacterDocument& after, const ItemCatalog& catalog) {
    std::vector<std::string> rows;
    const dnd5e::Vocabulary vocabulary = dnd5e::dnd5eVocabulary(catalog);   // a pack's skills by their names
    const NativeDerived b = recomputeDerived(before, &catalog);
    const NativeDerived a = recomputeDerived(after, &catalog);
    const OrderedJson& be = before.entity();
    const OrderedJson& ae = after.entity();

    for (const char* ab : kAbilities) {
        const OrderedJson* bv = anyMember(b.abilityScores, ab);
        const OrderedJson* av = anyMember(a.abilityScores, ab);
        if (!bv || !av) continue;
        if (numberText(bv) != numberText(av)) rows.push_back(upper(ab) + ": " + numberText(bv) + " \xE2\x86\x92 " + numberText(av));
    }

    static const std::pair<const char*, const char*> kDerived[] = {{"proficiencyBonus", "Proficiency Bonus"},
                                                                   {"ac", "AC"},
                                                                   {"initiative", "Initiative"},
                                                                   {"speed", "Speed"},
                                                                   {"passivePerception", "Passive Perception"},
                                                                   {"passiveInvestigation", "Passive Investigation"},
                                                                   {"passiveInsight", "Passive Insight"},
                                                                   {"spellSaveDC", "Spell Save DC"},
                                                                   {"spellAttackBonus", "Spell Attack Bonus"},
                                                                   {"kiSaveDC", "Ki Save DC"}};
    const OrderedJson& bd = be.at("derived");
    const OrderedJson& ad = ae.at("derived");
    for (const auto& [key, label] : kDerived) {
        const OrderedJson* bv = anyMember(bd, key);
        const OrderedJson* av = anyMember(ad, key);
        const std::string bt = numberText(bv), at = numberText(av);
        if (bt != at) rows.push_back(std::string(label) + ": " + bt + " \xE2\x86\x92 " + at);
    }

    const OrderedJson* bs = anyMember(be.at("skills"), "skills");
    const OrderedJson* as = anyMember(ae.at("skills"), "skills");
    if (bs && as && as->is_object()) {
        for (auto it = as->begin(); it != as->end(); ++it) {
            const OrderedJson* was = anyMember(*bs, it.key().c_str());
            const bool bTrained = was && flagMember(*was, "trained", false), bExpert = was && flagMember(*was, "expertise", false);
            if (!bTrained && flagMember(*it, "trained", false)) rows.push_back(skillLabel(it.key(), vocabulary) + ": proficient");
            else if (!bExpert && flagMember(*it, "expertise", false)) rows.push_back(skillLabel(it.key(), vocabulary) + ": expertise");
        }
    }

    const auto bSaves = proficientSaves(be, &catalog), aSaves = proficientSaves(ae, &catalog);
    for (const char* ab : kAbilities) {
        if (!bSaves.count(ab) && aSaves.count(ab)) rows.push_back(upper(ab) + " saving throws: proficient");
    }
    // a bonus to the save itself; what only follows its ability score or a proficiency is said by those
    const auto signedText = [](const OrderedJson* v) { return (v && v->is_number() && v->get<double>() >= 0 ? "+" : "") + numberText(v); };
    for (const char* ab : kAbilities) {
        if (bSaves.count(ab) != aSaves.count(ab) || numberText(anyMember(b.abilityScores, ab)) != numberText(anyMember(a.abilityScores, ab))) continue;
        const std::string from = signedText(anyMember(objectOrEmpty(bd, "savingThrows"), ab)),
                          to = signedText(anyMember(objectOrEmpty(ad, "savingThrows"), ab));
        if (from != to) rows.push_back(upper(ab) + " save: " + from + " \xE2\x86\x92 " + to);
    }

    const double bHp = numberOr(be.at("resources").at("hp"), "maximum", 0), aHp = numberOr(ae.at("resources").at("hp"), "maximum", 0);
    if (bHp != aHp) rows.push_back("Max HP: " + std::to_string(static_cast<long long>(bHp)) + " \xE2\x86\x92 " + std::to_string(static_cast<long long>(aHp)));

    const auto bFacts = factsOf(before, catalog);
    for (const auto& [key, label] : factsOf(after, catalog)) {
        const auto was = bFacts.find(key);
        if (was == bFacts.end() || was->second != label) rows.push_back(label);   // one that only changed its range too (effectDiff.ts)
    }

    std::set<std::string> beforeAttacks;
    for (const auto& atk : arrayOrEmpty(bd, "attackBonuses")) beforeAttacks.insert(textMember(atk, "id"));
    for (const auto& atk : arrayOrEmpty(ad, "attackBonuses")) {
        if (beforeAttacks.count(textMember(atk, "id"))) continue;
        rows.push_back("New attack: " + textMember(atk, "name") + " (+" + numberText(anyMember(atk, "bonus")) + " to hit, " + textMember(atk, "damageDice") +
                       "+" + numberText(anyMember(atk, "damageBonus")) + " " + textMember(atk, "damageType") + ")");
    }

    std::set<std::string> beforeFeatures;
    for (const auto& f : arrayOrEmpty(be, "features")) beforeFeatures.insert(textMember(f, "id"));
    for (const auto& f : arrayOrEmpty(ae, "features")) {
        if (!beforeFeatures.count(textMember(f, "id"))) rows.push_back("New feature: " + textMember(f, "name"));
    }
    std::set<std::string> beforePools;
    for (const auto& r : arrayOrEmpty(be.at("resources"), "custom")) beforePools.insert(textMember(r, "id"));
    for (const auto& r : arrayOrEmpty(ae.at("resources"), "custom")) {
        if (!beforePools.count(textMember(r, "id")))
            rows.push_back("New resource: " + textMember(r, "name") + " (" + numberText(anyMember(r, "maximum")) + ")");
    }

    if (const OrderedJson* sc = anyMember(ae, "spellcasting"); sc && sc->is_object()) {
        if (const OrderedJson* slots = anyMember(*sc, "slots"); slots && slots->is_object()) {
            for (int tier = 1; tier <= 9; ++tier) {
                const OrderedJson* t = anyMember(*slots, std::to_string(tier).c_str());
                if (t && numberOr(*t, "total", 0) > 0) rows.push_back("Level " + std::to_string(tier) + " slots (max): " + numberText(anyMember(*t, "total")));
            }
        }
    }
    return rows;
}

CharacterDocument documentOf(const OrderedJson& envelope) { return *CharacterDocument::parse(envelope.dump()).document; }

void applyAll(CharacterDocument& character, const OrderedJson& entries, const std::string& classId, const ItemCatalog& catalog, int upToLevel) {
    OrderedJson& entity = character.entity();
    CountingIds previewIds;   // the preview's character is thrown away: its ids are never kept
    for (const auto& entry : entries) {
        const int level = static_cast<int>(numberOr(entry, "level", 1));
        if (upToLevel > 0 && level > upToLevel) continue;
        for (const auto& grant : arrayOrEmpty(entry, "grants")) applyLevelGrant(entity, grant, level, classId, nullptr, &catalog, previewIds);
    }
}

} // namespace

namespace {

// every member of `from` that `into` lacks, at every depth of objects both have; nothing `into` has is changed
void addMissing(OrderedJson& into, const OrderedJson& from) {
    for (const auto& [key, value] : from.items()) {
        if (!into.contains(key)) into[key] = value;
        else if (into[key].is_object() && value.is_object()) addMissing(into[key], value);
    }
}

} // namespace

void completeCharacterShape(OrderedJson& entity) {
    if (!entity.is_object()) return;
    OrderedJson shape = scratchCharacter()["entity"];
    shape.erase("id");
    addMissing(entity, shape);
}

OrderedJson scratchCharacter() {
    static const char* kSkills[][2] = {
        {"athletics", "str"},     {"acrobatics", "dex"}, {"sleight_of_hand", "dex"}, {"stealth", "dex"},         {"arcana", "int"},      {"history", "int"},
        {"investigation", "int"}, {"nature", "int"},     {"religion", "int"},        {"animal_handling", "wis"}, {"insight", "wis"},     {"medicine", "wis"},
        {"perception", "wis"},    {"survival", "wis"},   {"deception", "cha"},       {"intimidation", "cha"},    {"performance", "cha"}, {"persuasion", "cha"}};
    OrderedJson skills = OrderedJson::object();
    for (const auto& s : kSkills) {
        skills[s[0]] = OrderedJson{{"ability", s[1]}, {"trained", false}, {"expertise", false}, {"bonus", nullptr}};
    }
    OrderedJson abilities = OrderedJson{{"str", 10}, {"dex", 10}, {"con", 10}, {"int", 10}, {"wis", 10}, {"cha", 10}};

    OrderedJson entity = OrderedJson::object();
    entity["id"] = "homebrew-test";
    entity["kind"] = "character";
    entity["identity"] =
        OrderedJson{{"name", ""},         {"level", 1},           {"raceId", ""}, {"subRaceId", nullptr}, {"classId", ""}, {"subclassId", nullptr},
                    {"backgroundId", ""}, {"alignment", nullptr}, {"xp", 0}};
    entity["stats"] = abilities;
    entity["derived"] = OrderedJson{{"proficiencyBonus", 2},
                                    {"ac", 10},
                                    {"initiative", 0},
                                    {"speed", 30},
                                    {"passivePerception", 10},
                                    {"passiveInvestigation", 10},
                                    {"passiveInsight", 10},
                                    {"senses", OrderedJson::array()},
                                    {"movement", OrderedJson::object()},
                                    {"savingThrows", OrderedJson{{"str", 0}, {"dex", 0}, {"con", 0}, {"int", 0}, {"wis", 0}, {"cha", 0}}},
                                    {"attackBonuses", OrderedJson::array()},
                                    {"advantageStates", OrderedJson::array()},
                                    {"spellSaveDC", nullptr},
                                    {"spellAttackBonus", nullptr},
                                    {"kiSaveDC", nullptr},
                                    {"abilityBasedDC", abilities},
                                    {"attackActionAttacks", 1}};
    entity["skills"] = OrderedJson{{"skills", skills}};
    entity["proficiencies"] = OrderedJson{{"armor", OrderedJson::array()},
                                          {"weapons", OrderedJson::array()},
                                          {"tools", OrderedJson::array()},
                                          {"languages", OrderedJson::array()},
                                          {"savingThrows", OrderedJson::array()}};
    entity["resources"] = OrderedJson{{"hp", OrderedJson{{"current", 0}, {"maximum", 0}, {"temp", 0}}},
                                      {"hitDice", OrderedJson{{"die", 8}, {"total", 0}, {"remaining", 0}}},
                                      {"speed", 30},
                                      {"ac", 0},
                                      {"custom", OrderedJson::array()},
                                      {"deathSaves", OrderedJson{{"successes", 0}, {"failures", 0}, {"stable", false}}}};
    entity["spellcasting"] = nullptr;
    entity["inventory"] = OrderedJson{{"equipped", OrderedJson::array()},
                                      {"carried", OrderedJson::array()},
                                      {"currency", OrderedJson{{"pp", 0}, {"gp", 0}, {"ep", 0}, {"sp", 0}, {"cp", 0}}}};
    entity["conditions"] = OrderedJson::array();
    entity["conditionMonitor"] = OrderedJson{{"active", OrderedJson::array()}, {"exhaustion", 0}, {"flags", OrderedJson::object()}};
    entity["features"] = OrderedJson::array();
    entity["choices"] = OrderedJson::array();
    entity["characterOverrides"] = OrderedJson::array();
    entity["dmOverrides"] = OrderedJson::array();
    entity["wildShapeState"] = nullptr;
    entity["notes"] = "";

    OrderedJson envelope = OrderedJson::object();
    envelope["format"] = "grimoire-character";
    envelope["version"] = 1;
    envelope["exportedAt"] = "1970-01-01T00:00:00.000Z";
    envelope["entity"] = entity;
    return envelope;
}

namespace {

// what the spawned monster came out as, row by row, with the spawned character itself
void previewMonster(PreviewResult& result, const OrderedJson& record, const ItemCatalog& catalogIn) {
    const CharacterDocument spawned = spawnMonster(record, &catalogIn, "homebrew-test");
    const OrderedJson& e = spawned.entity();
    auto numberText2 = [](const OrderedJson& o, const char* key) {
        const auto it = o.find(key);
        return it != o.end() && it->is_number() ? std::to_string(static_cast<long long>(it->get<double>())) : std::string("0");
    };
    result.rows.push_back("AC: " + numberText2(e["derived"], "ac"));
    result.rows.push_back("HP: " + numberText2(e["resources"]["hp"], "maximum"));
    result.rows.push_back("Speed: " + numberText2(e["derived"], "speed") + " ft");
    result.rows.push_back("Passive Perception: " + numberText2(e["derived"], "passivePerception"));
    result.rows.push_back("Passive Investigation: " + numberText2(e["derived"], "passiveInvestigation"));
    result.rows.push_back("Passive Insight: " + numberText2(e["derived"], "passiveInsight"));
    const std::set<std::string> saves = proficientSaves(e, &catalogIn);
    for (const std::string key : kAbilities) {
        if (!saves.count(key)) continue;
        const int bonus = e["derived"]["savingThrows"].contains(key) ? e["derived"]["savingThrows"][key].get<int>() : 0;
        std::string upper = key;
        for (auto& c : upper) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
        result.rows.push_back(upper + " save: " + (bonus >= 0 ? "+" : "") + std::to_string(bonus));
    }
    std::set<std::string> seen;
    for (const ActiveEffectView& view : activeEffectsOfEntity(e, &catalogIn)) {
        const std::string kind = textMember(view.effect, "type");
        if (kind != "grant_resistance" && kind != "grant_immunity") continue;
        const std::string line = std::string(kind == "grant_immunity" ? "Immunity" : "Resistance") + ": " + textMember(view.effect, "target");
        if (seen.insert(line).second) result.rows.push_back(line);
    }
    for (const auto& r : arrayOrEmpty(e["resources"], "custom")) {
        result.rows.push_back("Resource: " + textMember(r, "name") + " (" + numberText(anyMember(r, "maximum")) + ")");
    }
    result.after = e;
    result.ok = true;
}

// a class under test: its levels up to `level` (0: every authored level) applied, its starting equipment and saving throws listed, what is left out said
void applyClassForTest(PreviewResult& result, CharacterDocument& after, const OrderedJson& record, const std::string& id, const ItemCatalog& catalog,
                       int level) {
    const OrderedJson progression = classProgression(record);
    applyAll(after, arrayOrEmpty(progression, "entries"), id, catalog, level);
    const OrderedJson& equipment = arrayOrEmpty(record, "startingEquipment");
    if (!equipment.empty()) {
        std::string names;
        for (const auto& e : equipment) {
            if (!e.is_string()) continue;
            const OrderedJson* def = catalog.find(e.get<std::string>());
            if (!names.empty()) names += ", ";
            names += def ? textMember(*def, "name") : e.get<std::string>();
        }
        result.rows.push_back("Starting equipment: " + names);
    }
    // a class's saving throws are given when it is taken first, not by a level's grants, so the grants above do not show them
    const OrderedJson& saves = arrayOrEmpty(record, "savingThrows");
    if (!saves.empty()) {
        std::string list;
        for (const auto& a : saves) {
            if (!a.is_string()) continue;
            if (!list.empty()) list += ", ";
            list += upper(a.get<std::string>());
        }
        result.rows.push_back("Saving throw proficiencies: " + list);
    }
    if (arrayOrEmpty(record, "spellcastingAbilityOptions").size() >= 2) {
        result.notes.push_back("This class lets the player choose a spellcasting ability when they take it; spell slots are not shown here because that "
                               "choice is not made in this test.");
    }
    if (level == 0)
        result.notes.push_back("Shown combined across all authored levels (1-20) at once; this is not what a level 1 character of this class would have yet.");
    else
        result.notes.push_back("Levels 1 to " + std::to_string(level) + " of this class, on a level " + std::to_string(level) +
                               " character. Choices the player makes along the way are not in this test.");
}

}   // namespace

PreviewResult previewHomebrew(const std::string& type, const OrderedJson& record, const ItemCatalog& catalogIn, int level) {
    PreviewResult result;
    if (!record.is_object()) {
        result.error = "There is nothing to test yet.";
        return result;
    }
    const std::string id = textMember(record, "id");

    // a monster is its own character: spawned, and what it came out as is listed (monsterFactory spawnMonster, buildMonsterSummaryRows)
    if (type == "monster") {
        previewMonster(result, record, catalogIn);
        return result;
    }

    // the record under test is laid over the library for this run only (an unsaved item has no entry there)
    ItemCatalog catalog = catalogIn;
    if (type == "item" && !id.empty()) catalog.setHomebrew("item", record);

    level = level < 0 ? 0 : level > 20 ? 20 : level;
    CharacterDocument before = documentOf(scratchCharacter());
    if (level >= 1) before.entity()["identity"]["level"] = level;
    reconcileEntity(before, &catalog);
    CharacterDocument after = before;
    OrderedJson& entity = after.entity();

    if (type == "feat" || type == "feature") {
        const OrderedJson* feature = anyMember(record, "feature");
        if (feature && feature->is_object()) applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", *feature}}, 0, "", nullptr, &catalog);
        if ((anyMember(record, "abilityChoice") && !anyMember(record, "abilityChoice")->is_null()) ||
            (anyMember(record, "skillChoice") && !anyMember(record, "skillChoice")->is_null())) {
            result.notes.push_back("This feat also lets the player choose an ability or a skill; the effects of that choice are not in this test.");
        }
        if (!arrayOrEmpty(record, "pendingChoices").empty()) {
            result.notes.push_back("This feat also asks the player to choose (expertise, tools, languages); what they pick is not in this test.");
        }
    } else if (type == "item") {
        OrderedJson instance = OrderedJson::object();
        const bool needsAttunement = [&] {
            const OrderedJson* def = catalog.find(id);
            return def && itemRequiresAttunement(*def);
        }();
        instance["id"] = "homebrew-test-item";
        instance["itemId"] = id;
        instance["quantity"] = 1;
        instance["attuned"] = needsAttunement;
        instance["features"] = OrderedJson::array();
        entity["inventory"]["equipped"].push_back(instance);
        for (const auto& r : arrayOrEmpty(record, "resources")) {
            const GrantSource source{"item", id, ""};
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, level > 0 ? level : 1, "", &source, &catalog);
        }
        if (needsAttunement) result.notes.push_back("This item needs attunement; it is tested as worn and attuned.");
    } else if (type == "condition") {
        // the same step the sheet takes when a condition is put on: its features, a bare chip when it has none
        const OrderedJson features = record.contains("features") && record["features"].is_array() ? record["features"] : OrderedJson::array();
        applyConditionTo(entity, id.empty() ? std::string("homebrew_condition") : id, "test", features, nullptr);
    } else if (type == "class") {
        applyClassForTest(result, after, record, id, catalog, level);
    } else if (type == "subclass") {
        applyAll(after, arrayOrEmpty(record, "entries"), textMember(record, "classId"), catalog, level);
        if (level == 0)
            result.notes.push_back(
                "Shown combined across all authored levels (1-20) at once; this is not what a level 1 character of this subclass would have yet.");
        else
            result.notes.push_back("The features of this subclass up to level " + std::to_string(level) + ", on a level " + std::to_string(level) +
                                   " character.");
    } else if (type == "race") {
        for (const auto& f : arrayOrEmpty(record, "features")) {
            applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", f}}, static_cast<int>(numberOr(f, "level", 0)), "", nullptr, &catalog);
        }
        for (const auto& r : arrayOrEmpty(record, "resources")) {
            const GrantSource source{"race", id, ""};
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, 0, "", &source, &catalog);
        }
        const size_t subraces = arrayOrEmpty(record, "subraces").size();
        if (subraces > 0) {
            result.notes.push_back("This species has " + std::to_string(subraces) + " subrace" + (subraces == 1 ? "" : "s") +
                                   "; what each adds is not in this test. A player picks one when they take the species.");
        }
        if (!arrayOrEmpty(record, "pendingChoices").empty()) {
            result.notes.push_back("This species also asks the player to choose; what they pick is not in this test.");
        }
    } else if (type == "subrace") {
        for (const auto& f : arrayOrEmpty(record, "features")) {
            applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", f}}, static_cast<int>(numberOr(f, "level", 0)), "", nullptr, &catalog);
        }
        for (const auto& r : arrayOrEmpty(record, "resources")) {
            const GrantSource source{"subrace", id, ""};
            applyGrant(entity, OrderedJson{{"kind", "resource"}, {"value", r}}, 0, "", &source, &catalog);
        }
        if (!arrayOrEmpty(record, "pendingChoices").empty()) {
            result.notes.push_back("This subrace also asks the player to choose; what they pick is not in this test.");
        }
    } else if (type == "background") {
        for (const auto& f : arrayOrEmpty(record, "features")) applyGrant(entity, OrderedJson{{"kind", "feature"}, {"value", f}}, 0, "", nullptr, &catalog);
        if (!arrayOrEmpty(record, "pendingChoices").empty()) {
            result.notes.push_back("This background also asks the player to choose; what they pick is not in this test.");
        }
    } else {
        result.error = "This kind of content has no test.";
        return result;
    }

    reconcileEntity(after, &catalog);
    std::vector<std::string> rows = summaryRows(before, after, catalog);
    // a row the apply step added by hand (starting equipment) leads, then the diff
    rows.insert(rows.begin(), result.rows.begin(), result.rows.end());
    result.rows = std::move(rows);
    result.after = after.entity();
    result.ok = true;
    return result;
}

} // namespace grimoire
