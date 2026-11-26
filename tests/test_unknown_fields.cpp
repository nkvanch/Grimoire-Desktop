// Requirement DATA-007: a character opened in the native app, changed by a supported operation and saved keeps every field the native app
// does not know, at every nesting level and inside array entries, and the unknown fields never change what the operation does.
//
// How: every character file the phone app exported is opened twice. One copy gets an unknown member in every record of its entity (and
// whole unknown subtrees at the top of the file, of the entity and inside a known object). An operation is run on both. Then
//   (a) with the unknown members removed, the injected copy must equal the clean copy (they never change behaviour),
//   (b) every unknown member sitting on a record that still exists after the operation must still be there with its value,
//   (c) the unknown subtrees must be exactly as written.
// "Still exists" is judged from the clean copy's result, with array entries matched by their id, so an item that moved in its list is
// followed and an item the operation removed is not expected back.
//
// Excluded by design: the derived block and the action cards are recomputed projections of the character, not stored state; the phone
// app rebuilds them whole as well, so an unknown member inside them has no meaning to keep.
#include "tests/TestSupport.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/storage/HomebrewLibrary.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/live/Encounter.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/SpellSlots.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>

using namespace grimoire;

namespace {

constexpr const char* kMarker = "x-unknown";

const ItemCatalog& catalog() {
    static const ItemCatalog c = [] {
        ItemCatalog items;
        for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"}) {
            items.addPack(OrderedJson::parse(testsupport::readFixture(file)));
        }
        return items;
    }();
    return c;
}

CharacterDocument load(const std::string& file) {
    // "created-<class>-<level>.json" is not a file: it is a character the native app makes (the way the New character window does), so the
    // classes whose levels bring a feature pool, expertise or a tool choice are in the set although no phone export of them is
    if (file.rfind("created-", 0) == 0) {
        const auto dash = file.rfind('-');
        CharacterSpec spec;
        spec.id = file;
        spec.name = "Created " + file;
        spec.rulesetId = "dnd5e-2014";
        spec.classId = file.substr(8, dash - 8);
        spec.raceId = "human";
        spec.backgroundId = "acolyte";
        spec.level = std::stoi(file.substr(dash + 1));
        spec.stats = {{"str", 14}, {"dex", 14}, {"con", 14}, {"int", 12}, {"wis", 12}, {"cha", 10}};
        CreationResult made = createCharacter(spec, testsupport::ids(), catalog(), LevelRules{}, "2026-01-01T00:00:00.000Z");
        INFO("creating " << file << ": " << made.error);
        REQUIRE(made.character.has_value());
        return *made.character;
    }
    auto result = CharacterDocument::parse(testsupport::readFixture("characters/" + file));
    REQUIRE(result.ok());
    return *result.document;
}

std::vector<std::string> characterFiles() {
    std::vector<std::string> files;
    for (const auto& entry : std::filesystem::directory_iterator(testsupport::fixturePath("characters"))) {
        if (entry.path().extension() == ".json") files.push_back(entry.path().filename().string());
    }
    for (const char* made : {"created-fighter-4.json", "created-rogue-4.json", "created-bard-4.json", "created-ranger-4.json", "created-warlock-4.json",
                             "created-monk-4.json", "created-cleric-4.json", "created-sorcerer-4.json"}) {
        files.push_back(made);
    }
    std::sort(files.begin(), files.end());
    return files;
}

// ── injecting ──────────────────────────────────────────────────────────────────────────────────────────────────────────────

// an object whose members are all records, all booleans or all numbers is a dictionary (spell slots by tier, flags by name, ability scores),
// not a record: an unknown member there would be one more entry of a different kind, which the phone app's own checks refuse
bool isDictionary(const OrderedJson& o) {
    if (o.empty()) return true;   // empty, so no way to tell a record from a dictionary: nothing is added
    bool objects = true, bools = true, numbers = true;
    for (const auto& [key, value] : o.items()) {
        (void)key;
        objects = objects && value.is_object();
        bools = bools && value.is_boolean();
        numbers = numbers && value.is_number();
    }
    return objects || bools || numbers;
}

void injectInto(OrderedJson& node, int& counter) {
    if (node.is_object()) {
        for (auto it = node.begin(); it != node.end(); ++it) injectInto(it.value(), counter);
        if (!isDictionary(node)) node[kMarker] = "u" + std::to_string(++counter);
    } else if (node.is_array()) {
        for (auto& element : node) injectInto(element, counter);
    }
}

const OrderedJson kFutureTree = OrderedJson::parse(R"({"a":[1,"two",{"three":3,"deep":[{"k":true},null,[4,5]]}],"b":{"c":{"d":[]}}})");

void inject(CharacterDocument& doc) {
    int counter = 0;
    OrderedJson& entity = doc.entity();
    for (auto it = entity.begin(); it != entity.end(); ++it) {
        if (it.key() == "derived" || it.key() == "actionCards") continue;
        injectInto(it.value(), counter);
    }
    if (!isDictionary(entity)) entity[kMarker] = "u" + std::to_string(++counter);
    entity["x-futureSystem"] = kFutureTree;
    if (entity.contains("resources") && entity["resources"].is_object()) entity["resources"]["x-futureList"] = kFutureTree["a"];
    doc.envelope()["x-futureEnvelope"] = kFutureTree;
    doc.envelope()[kMarker] = "u0";
}

// ── reading ────────────────────────────────────────────────────────────────────────────────────────────────────────────────

std::string elementKey(const OrderedJson& element, size_t index) {
    if (element.is_object()) {
        for (const char* member : {"id", "instanceId", "key", "resourceId", "itemId"}) {
            auto it = element.find(member);
            if (it != element.end() && it->is_string()) return "[" + it->get<std::string>() + "]";
        }
    }
    return "[" + std::to_string(index) + "]";
}

// every object by a path in which array entries are named by their id
void collect(const OrderedJson& node, const std::string& path, std::map<std::string, const OrderedJson*>& out) {
    if (node.is_object()) {
        std::string key = path;
        for (int n = 2; out.count(key); ++n) key = path + "#" + std::to_string(n);
        out[key] = &node;
        for (auto it = node.begin(); it != node.end(); ++it) collect(it.value(), key + "/" + it.key(), out);
    } else if (node.is_array()) {
        size_t i = 0;
        for (const auto& element : node) {
            collect(element, path + elementKey(element, i), out);
            ++i;
        }
    }
}

bool excluded(const std::string& path) { return path.rfind("/entity/derived", 0) == 0 || path.rfind("/entity/actionCards", 0) == 0; }

void strip(OrderedJson& node) {
    if (node.is_object()) {
        std::vector<std::string> drop;
        for (auto it = node.begin(); it != node.end(); ++it) {
            if (it.key().rfind(kMarker, 0) == 0 || it.key().rfind("x-future", 0) == 0) drop.push_back(it.key());
            else strip(it.value());
        }
        for (const auto& key : drop) node.erase(key);
    } else if (node.is_array()) {
        for (auto& element : node) strip(element);
    }
}

// an item's copy id carries the time and a random part
void normalizeInstanceIds(nlohmann::json& j) {
    if (j.is_string()) {
        if (j.get<std::string>().rfind("item:", 0) == 0) j = "item:#";
    } else if (j.is_array()) {
        for (auto& x : j) normalizeInstanceIds(x);
    } else if (j.is_object()) {
        for (auto& [key, value] : j.items()) {
            (void)key;
            normalizeInstanceIds(value);
        }
    }
}

nlohmann::json plain(const std::string& text) { return nlohmann::json::parse(text); }

// ── the operations ─────────────────────────────────────────────────────────────────────────────────────────────────────────

using Operation = std::function<void(CharacterDocument&)>;

std::string firstInstance(const OrderedJson& entity, const char* side, std::string* itemId) {
    const auto& inv = entity["inventory"];
    if (inv.is_object() && inv.contains(side) && inv[side].is_array() && !inv[side].empty()) {
        const auto& first = inv[side][0];
        if (itemId) *itemId = first.value("itemId", std::string());
        return first.value("id", std::string());
    }
    return {};
}

// how many choices the choice operations took, over the whole run: a guard against an operation that quietly does nothing
int choicesTaken = 0;
std::map<std::string, int> choiceKindsTaken;   // by mode: pick, pool, subclass, spell, expertise, tool, language, asi, feat

// Takes every pending choice the character has, whatever its kind, with the first options it offers. `featInsteadOfAsi` takes the first
// feat the character may take at an ability score improvement. Returns how many choices were taken.
int takePendingChoices(CharacterDocument& d, const ItemCatalog* cat, bool featInsteadOfAsi) {
    int taken = 0;
    for (int round = 0; round < 24; ++round) {
        const OrderedJson pending = describePendingChoices(d, *cat);
        bool progressed = false;
        for (const auto& choice : pending) {
            const std::string id = choice.value("id", std::string());
            const std::string mode = choice.value("mode", std::string());
            const int count = std::max(1, choice.value("count", 1));
            std::vector<std::string> picks;
            if (choice.contains("options") && choice["options"].is_array()) {
                for (const auto& option : choice["options"]) {
                    if (static_cast<int>(picks.size()) >= count) break;
                    if (option.contains("unmet") && option["unmet"].is_array() && !option["unmet"].empty()) continue;
                    picks.push_back(option.value("id", std::string()));
                }
            }
            ChoiceResult result;
            bool tookFeat = false;
            if (mode == "pick") result = resolveChoice(d, testsupport::ids(), id, picks, *cat);
            else if (mode == "pool") result = applyPoolChoice(d, id, picks, *cat);
            else if (mode == "subclass" && !picks.empty()) result = applySubclass(d, testsupport::ids(), id, picks.front(), "", *cat);
            else if (mode == "expertise") result = applyExpertise(d, id, picks, *cat);
            else if (mode == "tool" || mode == "language") result = applyProficiencyChoice(d, id, mode, picks, *cat);
            else if (mode == "spell") {
                std::vector<std::string> spells;
                for (const auto& option : spellChoiceOptions(d, id, "", *cat)) {
                    if (static_cast<int>(spells.size()) >= count) break;
                    spells.push_back(option.value("id", std::string()));
                }
                result = applySpellChoice(d, id, spells, *cat);
            } else if (mode == "asi") {
                if (featInsteadOfAsi) {
                    for (const auto& feat : describeFeats(d, *cat)) {
                        FeatPick pick;
                        pick.featId = feat.value("id", std::string());
                        if (feat.contains("abilityOptions") && feat["abilityOptions"].is_array() && !feat["abilityOptions"].empty()) {
                            pick.ability = feat["abilityOptions"][0].get<std::string>();
                        }
                        result = applyFeat(d, id, pick, 20, *cat);
                        if (result.done) {
                            tookFeat = true;
                            break;
                        }
                    }
                }
                if (!result.done) result = applyAsi(d, id, {{"str", 1}, {"dex", 1}}, 20, *cat);
            }
            if (result.done) {
                ++taken;
                ++choicesTaken;
                ++choiceKindsTaken[tookFeat ? "feat" : mode];
                progressed = true;
                break;   // the list is stale once a choice is taken: describe it again
            }
        }
        if (!progressed) break;
    }
    return taken;
}

std::vector<std::pair<std::string, Operation>> operations() {
    const ItemCatalog* cat = &catalog();
    std::vector<std::pair<std::string, Operation>> ops;
    ops.emplace_back("damage", [cat](CharacterDocument& d) { applyDamage(d, 7, "fire", cat); });
    ops.emplace_back("healing", [cat](CharacterDocument& d) {
        applyDamage(d, 9, "", cat);
        applyHealing(d, 5);
    });
    ops.emplace_back("temporary hit points", [](CharacterDocument& d) { applyTempHp(d, 4); });
    ops.emplace_back("drop to zero", [cat](CharacterDocument& d) { applyDamage(d, 999, "", cat); });
    ops.emplace_back("spend a slot", [](CharacterDocument& d) { spendSpellSlot(d, SlotOption{SlotOption::Kind::Normal, "1"}); });
    ops.emplace_back("short rest", [cat](CharacterDocument& d) {
        applyDamage(d, 6, "", cat);
        takeRest(d, RestKind::Short, cat, std::nullopt);
    });
    ops.emplace_back("long rest", [cat](CharacterDocument& d) {
        applyDamage(d, 6, "", cat);
        spendSpellSlot(d, SlotOption{SlotOption::Kind::Normal, "1"});
        takeRest(d, RestKind::Long, cat, std::nullopt);
    });
    ops.emplace_back("dawn", [cat](CharacterDocument& d) {
        Rng rng(1);
        takeDawn(d, rng, cat);
    });
    ops.emplace_back("recompute", [cat](CharacterDocument& d) { reconcileEntity(d, cat); });
    ops.emplace_back("add an item", [cat](CharacterDocument& d) { addItem(d, testsupport::ids(), "dagger", cat); });
    ops.emplace_back("equip", [cat](CharacterDocument& d) {
        std::string itemId;
        const std::string instance = firstInstance(d.entity(), "carried", &itemId);
        if (!instance.empty()) equipItem(d, testsupport::ids(), itemId, instance, cat);
    });
    ops.emplace_back("unequip", [cat](CharacterDocument& d) {
        std::string itemId;
        const std::string instance = firstInstance(d.entity(), "equipped", &itemId);
        if (!instance.empty()) unequipItem(d, itemId, instance, cat);
    });
    ops.emplace_back("remove an item", [cat](CharacterDocument& d) {
        std::string itemId;
        std::string instance = firstInstance(d.entity(), "carried", &itemId);
        if (instance.empty()) instance = firstInstance(d.entity(), "equipped", &itemId);
        if (!instance.empty()) removeItem(d, itemId, instance, cat);
    });
    ops.emplace_back("coins", [cat](CharacterDocument& d) { setCurrency(d, Coins{1, 25, 0, 7, 3}, cat); });
    ops.emplace_back("a condition", [cat](CharacterDocument& d) { applyCondition(d, "poisoned", std::nullopt, cat); });
    ops.emplace_back("a timed condition ticked", [cat](CharacterDocument& d) {
        applyCondition(d, "frightened", ConditionDuration{"rounds", 2}, cat);
        tickDurations(d, cat);
    });
    ops.emplace_back("death saves", [cat](CharacterDocument& d) { setDeathSaves(d, 1, 2, cat); });
    ops.emplace_back("a note", [cat](CharacterDocument& d) { setNote(d, "sessionNotes", "met a stranger", 1700000000000, cat); });
    ops.emplace_back("prepare a spell", [cat](CharacterDocument& d) {
        const auto& sc = d.entity()["spellcasting"];
        if (sc.is_object() && sc.contains("known") && sc["known"].is_array() && !sc["known"].empty()) {
            togglePrepared(d, sc["known"][0].get<std::string>(), cat);
        }
    });
    ops.emplace_back("level up", [cat](CharacterDocument& d) {
        const std::string classId = d.entity()["identity"].value("classId", std::string());
        if (!classId.empty()) (void)levelUpClass(d, testsupport::ids(), classId, *cat, LevelRules{});
    });
    ops.emplace_back("levels up to an ability improvement and takes it", [cat](CharacterDocument& d) {
        const std::string classId = d.entity()["identity"].value("classId", std::string());
        if (classId.empty()) return;
        for (int step = 0; step < 8; ++step) {
            std::string pending;
            if (d.entity().contains("choices") && d.entity()["choices"].is_array()) {
                for (const auto& c : d.entity()["choices"]) {
                    if (!c.value("resolved", false) && c["definition"].value("kind", std::string()) == "asi") pending = c.value("id", std::string());
                }
            }
            if (!pending.empty()) {
                (void)applyAsi(d, pending, {{"str", 1}, {"dex", 1}}, 20, *cat);
                return;
            }
            if (!levelUpClass(d, testsupport::ids(), classId, *cat, LevelRules{}).done) return;
        }
    });
    // the choice kinds a level can bring (a pick, a pool, a subclass, spells, expertise, tools and languages, an improvement or a feat),
    // each taken through the engine's own functions while leveling a few times
    ops.emplace_back("levels up and takes every choice it brings", [cat](CharacterDocument& d) {
        const std::string classId = d.entity()["identity"].value("classId", std::string());
        if (classId.empty()) return;
        takePendingChoices(d, cat, false);
        for (int step = 0; step < 4; ++step) {
            if (!levelUpClass(d, testsupport::ids(), classId, *cat, LevelRules{}).done) return;
            takePendingChoices(d, cat, false);
        }
    });
    ops.emplace_back("levels up and takes a feat in place of an improvement", [cat](CharacterDocument& d) {
        const std::string classId = d.entity()["identity"].value("classId", std::string());
        if (classId.empty()) return;
        takePendingChoices(d, cat, true);
        for (int step = 0; step < 4; ++step) {
            if (!levelUpClass(d, testsupport::ids(), classId, *cat, LevelRules{}).done) return;
            takePendingChoices(d, cat, true);
        }
    });
    ops.emplace_back("use a card", [cat](CharacterDocument& d) {
        const CardSet cards = generateActionCards(d, cat);
        for (const auto& card : cards.cards) {
            if (card.value("available", false) && !card.contains("unsupported")) {
                CardUse use;
                use.featureId = card.value("featureId", std::string());
                if (!use.featureId.empty() && useActionCard(d, use, cat).used) return;
            }
        }
    });
    ops.emplace_back("wild shape", [cat](CharacterDocument& d) {
        const auto forms = eligibleWildShapeForms(d.entity(), cat);
        if (!forms.empty() && startWildShape(d, forms.front()->value("id", std::string()), cat)) endWildShape(d, cat);
    });
    return ops;
}

} // namespace

TEST_CASE("unknown fields survive every supported operation and never change its result", "[req-DATA-007][character][roundtrip][unknown-fields]") {
    const auto ops = operations();
    int pairs = 0, changed = 0, markersChecked = 0, dictionaryValuesChecked = 0;
    for (const auto& file : characterFiles()) {
        for (const auto& [name, op] : ops) {
            INFO(file << " / " << name);
            CharacterDocument clean = load(file);
            const nlohmann::json before = plain(clean.serialize());
            CharacterDocument unknown = load(file);
            inject(unknown);
            // what is expected to stay, and where
            const nlohmann::json injectedIn = plain(unknown.serialize());
            std::map<std::string, const OrderedJson*> sitesIn;
            const OrderedJson injectedInOrdered = OrderedJson::parse(unknown.serialize());
            collect(injectedInOrdered, "", sitesIn);

            op(clean);
            op(unknown);
            const std::string cleanText = clean.serialize();
            const std::string unknownText = unknown.serialize();
            ++pairs;
            if (plain(cleanText) != before) ++changed;

            // (a) unknown members never change what the operation did
            OrderedJson stripped = OrderedJson::parse(unknownText);
            strip(stripped);
            nlohmann::json left = plain(stripped.dump());
            nlohmann::json right = plain(cleanText);
            normalizeInstanceIds(left);
            normalizeInstanceIds(right);
            // the action cards are a projection the TS app regenerates; the native engine writes none either way
            const nlohmann::json diff = nlohmann::json::diff(right, left);
            INFO("unknown members changed the result (clean -> with unknown members): " << diff.dump(1).substr(0, 1500));
            CHECK(diff.empty());

            // (b) every unknown member on a record that still exists is still there
            const OrderedJson cleanOrdered = OrderedJson::parse(cleanText);
            const OrderedJson unknownOrdered = OrderedJson::parse(unknownText);
            std::map<std::string, const OrderedJson*> cleanObjects, unknownObjects;
            collect(cleanOrdered, "", cleanObjects);
            collect(unknownOrdered, "", unknownObjects);
            for (const auto& [path, object] : sitesIn) {
                if (!object->contains(kMarker) || excluded(path)) continue;
                if (!cleanObjects.count(path)) continue;   // the operation removed or replaced that record
                ++markersChecked;
                // a record that is the value of a dictionary (a spell slot tier, a skill): the extension member sits inside the value,
                // where the phone app's checks accept it, not as an extra key of the dictionary
                const auto slash = path.find_last_of('/');
                if (slash != std::string::npos) {
                    auto parent = sitesIn.find(path.substr(0, slash));
                    if (parent != sitesIn.end() && isDictionary(*parent->second)) ++dictionaryValuesChecked;
                }
                auto found = unknownObjects.find(path);
                INFO("unknown member lost from " << path);
                REQUIRE(found != unknownObjects.end());
                CHECK(found->second->contains(kMarker));
                if (found->second->contains(kMarker)) CHECK((*found->second)[kMarker] == (*object)[kMarker]);
            }

            // (c) whole unknown subtrees are exactly as written
            const nlohmann::json out = plain(unknownText);
            CHECK(out["x-futureEnvelope"] == plain(kFutureTree.dump()));
            CHECK(out["entity"]["x-futureSystem"] == plain(kFutureTree.dump()));
            if (out["entity"].contains("resources")) CHECK(out["entity"]["resources"]["x-futureList"] == plain(kFutureTree["a"].dump()));
            (void)injectedIn;
        }
    }
    CHECK(pairs >= 100);
    CHECK(changed >= 60);        // most of the operations really changed something
    CHECK(markersChecked >= 2000);
    // the choice operations really took choices, of every kind a level brings
    for (const char* kind : {"pick", "pool", "subclass", "spell", "expertise", "tool", "language", "asi", "feat"}) {
        INFO("no choice of kind " << kind << " was taken");
        CHECK(choiceKindsTaken[kind] > 0);
    }
    CHECK(dictionaryValuesChecked >= 100);   // extension members inside the values of dictionaries are exercised
}

// The same characters, with unknown members, changed and saved by the native app, written for the TypeScript app to import
// (src/io/__tests__/nativeRoundTrip.test.ts): unknown-fields/<file> with the members, unknown-fields-clean/<file> without.
#ifndef GRIMOIRE_ROUNDTRIP_OUT
#error "GRIMOIRE_ROUNDTRIP_OUT must be defined"
#endif

TEST_CASE("characters with unknown members are saved for the TypeScript app to import", "[req-DATA-007][roundtrip][export][unknown-fields]") {
    namespace fs = std::filesystem;
    const fs::path out = GRIMOIRE_ROUNDTRIP_OUT;
    fs::create_directories(out / "unknown-fields");
    fs::create_directories(out / "unknown-fields-clean");
    const ItemCatalog* cat = &catalog();
    int written = 0;
    for (const auto& file : characterFiles()) {
        auto change = [&](CharacterDocument& d) {
            applyDamage(d, 7, "fire", cat);
            spendSpellSlot(d, SlotOption{SlotOption::Kind::Normal, "1"});
            applyTempHp(d, 3);
        };
        CharacterDocument clean = load(file);
        change(clean);
        std::ofstream(out / "unknown-fields-clean" / file, std::ios::binary) << clean.serialize();
        CharacterDocument unknown = load(file);
        inject(unknown);
        change(unknown);
        std::ofstream(out / "unknown-fields" / file, std::ios::binary) << unknown.serialize();
        ++written;
    }
    CHECK(written >= 6);
}

TEST_CASE("a campaign book and a fight keep the members this version does not know", "[req-DATA-007][roundtrip][unknown-fields][campaign]") {
    const nlohmann::json fight = nlohmann::json::parse(R"({
      "name":"Ambush","round":2,"activeId":"c1","nextNumber":3,"x-fight":{"deep":[1,{"two":2}]},
      "combatants":[
        {"id":"c1","name":"Orc","kind":"monster","refId":"orc","info":"","initiative":12,"initBonus":1,"hp":15,"maxHp":15,"tempHp":0,"ac":13,
         "hideHp":false,"conditions":["poisoned",{"name":"x-custom","rounds":3}],"passives":[],"note":"","x-combatant":"first"},
        {"id":"c2","name":"Ayla","kind":"player","refId":"ayla","info":"","initiative":9,"initBonus":2,"hp":20,"maxHp":20,"tempHp":0,"ac":16,
         "hideHp":false,"conditions":[],"passives":[12,11,"n/a"],"note":"","x-combatant":["second"]}],
      "log":[{"round":1,"text":"The fight begins","hidden":false,"x-line":7}]})");
    const nlohmann::json book = nlohmann::json::parse(R"({
      "next":3,"x-book":{"written-by":"a newer version"},
      "campaigns":[{"id":"cmp1","name":"Saltmarsh","description":"","notes":"","party":["ayla",{"id":"npc-1","x-future":true}],"rules":{},"updatedAt":5,"x-campaign":[1,2,3],
        "encounters":[{"id":"e1","name":"Ambush","combatants":2,"round":2,"savedAt":6,"data":)" +
                                                      fight.dump() + R"(,"x-saved":"keep"}],"quests":[],"sessionLog":[]}]})");

    SECTION("read and written back unchanged") {
        CHECK(plain(CampaignBook::fromJson(OrderedJson::parse(book.dump())).toJson().dump()) == book);
        CHECK(plain(Encounter::fromJson(OrderedJson::parse(fight.dump())).toJson().dump()) == fight);
    }
    SECTION("kept through changes to the campaign") {
        CampaignBook loaded = CampaignBook::fromJson(OrderedJson::parse(book.dump()));
        loaded.rename("cmp1", "Saltmarsh II", 10);
        loaded.setNotes("cmp1", "met the smugglers", 11);
        loaded.addMember("cmp1", "borin", 12);
        loaded.saveEncounter("cmp1", "Second fight", OrderedJson::parse(fight.dump()), 13);
        const nlohmann::json out = plain(loaded.toJson().dump());
        CHECK(out["x-book"] == book["x-book"]);
        CHECK(out["campaigns"][0]["x-campaign"] == book["campaigns"][0]["x-campaign"]);
        CHECK(out["campaigns"][0]["encounters"][0]["x-saved"] == "keep");
        CHECK(out["campaigns"][0]["encounters"][0]["data"]["x-fight"] == fight["x-fight"]);
        CHECK(out["campaigns"][0]["name"] == "Saltmarsh II");
        CHECK(out["campaigns"][0]["party"].back() == book["campaigns"][0]["party"][1]);
    }
    SECTION("kept through a fight being run") {
        Encounter e = Encounter::fromJson(OrderedJson::parse(fight.dump()));
        e.damage("c1", 4, "fire");
        e.heal("c2", 1);
        e.toggleCondition("c1", "prone");
        e.nextTurn();
        e.note("the orc stumbles", true);
        const nlohmann::json out = plain(e.toJson().dump());
        CHECK(out["x-fight"] == fight["x-fight"]);
        CHECK(out["combatants"][0]["x-combatant"] == "first");
        CHECK(out["combatants"][1]["x-combatant"] == fight["combatants"][1]["x-combatant"]);
        CHECK(out["log"][0]["x-line"] == 7);
        CHECK(out["combatants"][0]["hp"] == 11);
        // entries of another type in a typed list stay where they were written, after the ones this version understands
        CHECK(out["combatants"][1]["passives"] == nlohmann::json::parse(R"([12,11,"n/a"])"));
        CHECK(out["combatants"][0]["conditions"].back() == fight["combatants"][0]["conditions"][1]);
    }
}

TEST_CASE("a homebrew record keeps the members this version does not know, in the library and in the package made from it",
          "[req-DATA-007][roundtrip][unknown-fields][library]") {
    const nlohmann::json record = nlohmann::json::parse(R"({
      "id":"hb_trinket","name":"Odd trinket","rulesetId":"dnd5e-2014","rarity":"common",
      "x-newer":{"flag":true,"list":[1,"two",{"three":3}]},
      "properties":[{"name":"glows","x-inner":"kept"}]})");
    HomebrewStore store(":memory:");
    store.save("item", OrderedJson::parse(record.dump()));

    const auto loaded = store.load("item", "hb_trinket");
    REQUIRE(loaded.has_value());
    CHECK(plain(loaded->json.dump()) == record);

    // saved again after a change to a member it does know, the rest stays
    nlohmann::json changed = plain(loaded->json.dump());
    changed["name"] = "Odd trinket, renamed";
    store.save("item", OrderedJson::parse(changed.dump()));
    const auto again = store.load("item", "hb_trinket");
    REQUIRE(again.has_value());
    CHECK(plain(again->json.dump())["x-newer"] == record["x-newer"]);
    CHECK(plain(again->json.dump())["properties"] == record["properties"]);

    // the package made from the library carries them to the other app
    const std::string package = exportPackage(store.list(), PackageMeta{});
    CHECK(package.find("x-newer") != std::string::npos);
    CHECK(package.find("x-inner") != std::string::npos);
}
