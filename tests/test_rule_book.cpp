// The shipped rules against the numbers of the two rule books. rulebook/srd.json holds numbers read from the books' own tables, not from the app, so a
// wrong number in our data cannot also be the number expected here. The phone app checks itself against the same file (src/__tests__/ruleBook).
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/rules/Cards.h"
#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Hitpoints.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <algorithm>
#include <cctype>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace grimoire;
using testsupport::ids;
using testsupport::srdItems;

namespace {

using Json = nlohmann::json;
using Words = std::set<std::string>;

const Json& book() {
    static const Json json = testsupport::readJsonFixture("rulebook/srd.json");
    return json;
}

struct Edition {
    std::string name, race, background, first, other, fighter, rogue, rulesetId;
    const Json& numbers() const { return book()[name]; }
};

const std::vector<Edition> kEditions = {
    {"5.1", "halfling", "acolyte", "wizard", "sorcerer", "fighter", "rogue", "dnd5e-2014"},
    {"5.2.1", "halfling_2024", "acolyte_2024", "wizard_2024", "sorcerer_2024", "fighter_2024", "rogue_2024", "dnd5e-2024"},
};

void eachEdition(const std::function<void(const Edition&)>& check) {
    for (const Edition& e : kEditions) {
        INFO("SRD " << e.name);
        check(e);
    }
}

CharacterDocument make(CharacterSpec spec, const Edition& e, const std::map<std::string, int>& stats) {
    spec.id = "book";
    spec.name = "Book";
    spec.rulesetId = e.rulesetId;
    if (spec.raceId.empty()) spec.raceId = e.race;
    spec.backgroundId = e.background;
    spec.stats = {{"str", 10}, {"dex", 10}, {"con", 10}, {"int", 10}, {"wis", 10}, {"cha", 10}};
    for (const auto& [ability, score] : stats) spec.stats[ability] = score;
    CreationResult made = createCharacter(spec, ids(), srdItems(), LevelRules{});
    INFO(made.error);
    REQUIRE(made.character.has_value());
    return std::move(*made.character);
}

CharacterDocument built(const Edition& e, const std::string& classId, int level = 1, const std::string& subclassId = {},
                        const std::map<std::string, int>& stats = {}) {
    CharacterSpec spec;
    spec.classId = classId;
    spec.level = level;
    spec.subclassId = subclassId;
    return make(spec, e, stats);
}

CharacterDocument up(CharacterDocument doc, const std::string& classId, int levels = 1) {
    LevelRules anyClass;
    anyClass.multiclassPrerequisites = false;
    for (int i = 0; i < levels; ++i) {
        const LevelUpResult step = levelUpClass(doc, ids(), classId, srdItems(), anyClass);
        INFO(step.note);
        REQUIRE(step.done);
    }
    return doc;
}

int pool(const CharacterDocument& doc, const std::string& id) {
    for (const auto& r : doc.entity()["resources"]["custom"])
        if (textMember(r, "id") == id) return intMember(r, "maximum");
    return 0;
}

bool has(const std::string& text, const char* part) { return text.find(part) != std::string::npos; }

std::vector<OrderedJson> asked(const CharacterDocument& doc, const std::string& kind) {
    std::vector<OrderedJson> out;
    for (const auto& c : arrayOrEmpty(doc.entity(), "choices"))
        if (textMember(c["definition"], "kind") == kind) out.push_back(c["definition"]);
    return out;
}

// how many picks of cantrips (or of spells) the character has been asked for
int picks(const CharacterDocument& doc, bool cantrips) {
    int sum = 0;
    for (const auto& d : asked(doc, "spell"))
        if (const std::string id = textMember(d, "id"); has(id, "cantrip") == cantrips && (cantrips || has(id, "spells"))) sum += intMember(d, "count");
    return sum;
}

Json slotRow(const OrderedJson& slots, bool pact) {
    Json row = Json::array();
    for (const auto& [tier, slot] : slots.items()) {
        const int total = intMember(slot, "total");
        if (total > 0 && pact) return Json::array({total, std::stoi(tier)});
        if (total > 0) row.push_back(total);
    }
    return row;
}

Words words(const Json& list) {
    Words out;
    for (const auto& x : list) out.insert(x.get<std::string>());
    return out;
}

Words listOf(const CharacterDocument& doc, const char* key) {
    Words out;
    for (const auto& x : arrayOrEmpty(doc.entity()["proficiencies"], key))
        out.insert(x.get<std::string>() == "thieves_tools" ? "Thieves' Tools" : x.get<std::string>());
    return out;
}

Words without(Words all, const Words& gone) {
    for (const auto& x : gone) all.erase(x);
    return all;
}

// a spell named as the book names it: "Tasha's Hideous Laughter" is tashas_hideous_laughter
std::string slug(const std::string& id, const Edition& e) {
    const OrderedJson* spell = srdItems().findSpell(id, e.rulesetId);
    std::string out;
    for (const char c : spell ? textMember(*spell, "name") : id) {
        if (c == '\'') continue;
        out += c == ' ' || c == '/' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return out;
}

Words known(const CharacterDocument& doc, const Edition& e) {
    Words out;
    if (!doc.entity()["spellcasting"].is_object()) return out;
    for (const auto& id : arrayOrEmpty(doc.entity()["spellcasting"], "known")) out.insert(slug(id.get<std::string>(), e));
    return out;
}

// a druid of the land, once the land is picked
void pickLand(CharacterDocument& doc, const std::string& land) {
    for (const auto& c : OrderedJson(arrayOrEmpty(doc.entity(), "choices"))) {
        for (const auto& o : arrayOrEmpty(c["definition"], "pool")) {
            std::string label = textMember(o, "label");
            std::transform(label.begin(), label.end(), label.begin(), [](unsigned char x) { return static_cast<char>(std::tolower(x)); });
            if (textMember(c["definition"], "kind") != "feature_pool" || label.rfind(land, 0) != 0) continue;
            const ChoiceResult taken = applyPoolChoice(doc, textMember(c, "id"), {textMember(o, "id")}, srdItems());
            INFO(taken.note);
            REQUIRE(taken.done);
            return;
        }
    }
    FAIL("no choice offers the land " << land);
}

// the trait of this id, wherever it stands in the edition's pack
const OrderedJson* traitIn(const OrderedJson& x, const std::string& id) {
    if (!x.is_structured()) return nullptr;
    if (textMember(x, "id") == id && x.is_object() && x.contains("effects")) return &x;
    for (const auto& part : x)
        if (const OrderedJson* found = traitIn(part, id)) return found;
    return nullptr;
}

Json savesOf(const CharacterDocument& doc) {
    const OrderedJson saves = recomputeDerived(doc, &srdItems()).derived["savingThrows"];
    return Json::parse(saves.dump());
}

} // namespace

TEST_CASE("rule book: hit points, slots, spells and counts of all 20 levels of every class", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [classId, b] : e.numbers()["classes"].items()) {
            INFO(classId);
            std::vector<CharacterDocument> levels = {built(e, classId, 1, {}, {{"con", 14}})};
            while (levels.size() < 20) levels.push_back(up(levels.back(), classId));
            const auto each = [&](const std::function<Json(const CharacterDocument&)>& number) {
                Json row = Json::array();
                for (const auto& doc : levels) row.push_back(number(doc));
                return row;
            };

            const int die = b["hitDie"].get<int>();
            Json hitPoints = Json::array();
            for (int i = 0; i < 20; ++i) {
                const int con = i == 19 && has(classId, "barbarian") ? 4 : 2;   // Primal Champion adds 4 to Constitution at level 20
                hitPoints.push_back(die + con + i * (die / 2 + 1 + con));
            }
            CHECK(each([](const CharacterDocument& d) { return Json(testsupport::maxHp(d)); }) == hitPoints);

            const auto casting = [](const CharacterDocument& d, const char* key) { return objectOrEmpty(objectOrEmpty(d.entity(), "spellcasting"), key); };
            if (b.contains("slots")) CHECK(each([&](const CharacterDocument& d) { return slotRow(casting(d, "slots"), false); }) == b["slots"]);
            if (b.contains("pact")) CHECK(each([&](const CharacterDocument& d) { return slotRow(casting(d, "pactSlots"), true); }) == b["pact"]);
            if (b.contains("cantrips")) CHECK(each([](const CharacterDocument& d) { return Json(picks(d, true)); }) == b["cantrips"]);
            const OrderedJson& prepared = memberOrNull(*srdItems().findClass(classId), "preparedSpellsByLevel");
            if (b.contains("known")) CHECK(each([](const CharacterDocument& d) { return Json(picks(d, false)); }) == b["known"]);
            else if (b.contains("prepared") && !prepared.is_null()) CHECK(Json::parse(prepared.dump()) == b["prepared"]);
            else if (b.contains("prepared")) CHECK(each([](const CharacterDocument& d) { return Json(picks(d, false)); }) == b["prepared"]);

            for (const auto& count : b.value("counts", Json::array())) {
                INFO(count["feature"]);
                Json uses = each([&](const CharacterDocument& d) { return Json(pool(d, count["pool"])); });
                for (size_t i = 0; i < 20; ++i)   // null is without limit: any number no day will use up
                    if (count["uses"][i].is_null() && uses[i].get<int>() > 100) uses[i] = nullptr;
                CHECK(uses == count["uses"]);
            }
        }
    });
}

TEST_CASE("rule book: a count that follows an ability follows it", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [classId, b] : e.numbers()["classes"].items()) {
            for (const auto& f : b.value("follows", Json::array())) {
                for (const auto& [score, uses] : f["at"].items()) {
                    INFO(classId << ", " << f["feature"] << ", " << f["ability"] << " " << score);
                    CHECK(pool(up(built(e, classId, 1, {}, {{f["ability"], std::stoi(score)}}), classId, f["level"].get<int>() - 1), f["pool"]) == uses);
                }
            }
        }
    });
}

TEST_CASE("rule book: a second class does not change the counts of the first", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [classId, b] : e.numbers()["classes"].items()) {
            if (!b.contains("counts")) continue;
            const CharacterDocument mixed = up(up(built(e, classId), classId, 4), classId == e.fighter ? e.rogue : e.fighter, 3);
            for (const auto& count : b["counts"]) {
                INFO(classId << ", " << count["feature"]);
                CHECK(Json(pool(mixed, count["pool"])) == count["uses"][4]);
            }
        }
    });
}

TEST_CASE("rule book: what each class gives as a second class", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [classId, b] : e.numbers()["classes"].items()) {
            INFO(classId);
            const CharacterDocument from = built(e, classId == e.first ? e.other : e.first), after = up(from, classId);
            const Json& second = b["second"];
            for (const char* kind : {"armor", "weapons", "tools"}) {
                INFO(kind);
                CHECK(without(listOf(after, kind), listOf(from, kind)) == words(second[kind]));
            }
            int skills = 0, instruments = 0;
            Words offered;
            for (const auto& d : asked(after, "skill")) {
                if (textMember(d, "forClassId") != classId) continue;
                skills += intMember(d, "count");
                for (const auto& o : arrayOrEmpty(d, "pool")) offered.insert(textMember(o, "label"));
            }
            for (const auto& d : asked(after, "tool"))
                if (textMember(d, "forClassId") == classId) instruments += intMember(d, "count");
            CHECK(skills == second["skills"]["count"]);
            CHECK(instruments == second["instruments"]);
            if (second["skills"].contains("from") && second["skills"]["from"].is_array()) CHECK(offered == words(second["skills"]["from"]));
            else if (skills > 0) CHECK((offered.empty() || offered.size() == 18));   // any skill
            CHECK(after.entity()["proficiencies"]["savingThrows"] == from.entity()["proficiencies"]["savingThrows"]);
        }
    });
}

TEST_CASE("rule book: a species' own spells, each from its level on and once per long rest", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [raceId, lineages] : e.numbers()["species"].items()) {
            for (const auto& l : lineages) {
                for (int level = 1; level <= 5; ++level) {
                    INFO(raceId << " " << l["lineage"] << ", level " << level);
                    CharacterSpec spec;
                    spec.classId = e.fighter;
                    spec.raceId = raceId;
                    spec.level = level;
                    if (l["lineage"].is_string()) spec.ancestryId = l["lineage"];
                    const CharacterDocument doc = make(spec, e, {});
                    std::map<std::string, int> cast, wanted;
                    for (const auto& card : generateActionCards(doc, &srdItems()).cards) {
                        for (const auto& f : doc.entity()["features"]) {
                            if (textMember(f, "id") != textMember(card, "featureId")) continue;
                            for (const auto& does : arrayOrEmpty(f, "abilityEffects"))
                                if (textMember(does, "type") == "cast_spell")
                                    cast[textMember(does, "spellId")] =
                                        pool(doc, textMember(objectOrEmpty(objectOrEmpty(f, "activation"), "resourceCost"), "resourceId"));
                        }
                    }
                    for (const auto& spell : l["spells"])
                        if (spell[1].get<int>() <= level) wanted[spell[0]] = 1;
                    CHECK(cast == wanted);
                    Words cantrips;
                    for (const auto& id : arrayOrEmpty(objectOrEmpty(doc.entity(), "spellcasting"), "cantrips")) cantrips.insert(id.get<std::string>());
                    CHECK(cantrips == words(l["cantrips"]));
                }
            }
        }
    });
}

TEST_CASE("rule book: a subclass's own spells are always ready, from their level on", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [id, s] : e.numbers()["subclasses"].items()) {
            const std::string classId = s["class"];
            std::map<std::string, Json> tables;
            if (s.contains("spells")) tables[""] = s["spells"];
            if (s.contains("lands"))
                for (const auto& [land, table] : s["lands"].items()) tables[land] = table;
            for (const auto& [land, table] : tables) {
                std::set<int> levels;
                for (const auto& [step, spells] : table.items())
                    for (const int level : {std::stoi(step) - 1, std::stoi(step)})
                        if (level > 0) levels.insert(level);
                for (const int level : levels) {
                    INFO(id << " " << land << ", level " << level);
                    CharacterDocument doc = built(e, classId, level, id);
                    if (!land.empty() && level >= 3) pickLand(doc, land);
                    Words ready;
                    for (const auto& [step, spells] : table.items())
                        if (std::stoi(step) <= level)
                            for (const auto& spell : spells) ready.insert(spell.get<std::string>());
                    CHECK(without(known(doc, e), known(built(e, classId, level), e)) == ready);
                    if (land.empty() || level != 3) continue;
                    // levels in another class bring no more of them
                    const Words mixed = known(up(doc, e.first, 6), e);
                    for (const auto& [step, spells] : table.items())
                        for (const auto& spell : spells) CHECK((mixed.count(spell.get<std::string>()) > 0) == (std::stoi(step) <= 3));
                }
            }
        }
    });
}

TEST_CASE("rule book: a subclass's expanded spell list is added to the list of the class", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [id, s] : e.numbers()["subclasses"].items()) {
            if (!s.contains("list")) continue;
            INFO(id);
            Words added;
            const CharacterDocument doc = built(e, s["class"], 1, id);
            for (const auto& f : arrayOrEmpty(doc.entity(), "features"))
                for (const auto& effect : arrayOrEmpty(f, "effects"))
                    if (textMember(effect, "target") == "spell_list:" + s["class"].get<std::string>())
                        for (const auto& spell : arrayOrEmpty(effect, "value")) added.insert(slug(spell.get<std::string>(), e));
            CHECK(added == words(s["list"]));
        }
    });
}

TEST_CASE("rule book: saving throw proficiencies a class gives later, and never twice", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& [classId, s] : e.numbers()["saves"].items()) {
            INFO(classId);
            const auto of = [&](int level) {
                const CharacterDocument doc = built(e, classId, level, {}, {{"dex", e.name == "5.1" ? 8 : 10}});   // the 2014 halfling adds 2
                const Json saves = savesOf(doc);
                Words proficient;
                for (const auto& [ability, bonus] : saves.items())
                    if (bonus == proficiencyBonusForLevel(level)) proficient.insert(ability);
                return proficient;
            };
            const int from = s["from"];
            CHECK(of(from - 1) == words(Json::parse((*srdItems().findClass(classId))["savingThrows"].dump())));
            CHECK(of(from) == words(s["to"]));
            const Json mixed = savesOf(up(up(built(e, e.first), classId, from), e.first));
            for (const auto& [ability, bonus] : mixed.items()) CHECK(bonus.get<int>() <= 2 + proficiencyBonusForLevel(from + 2));
        }
    });
}

TEST_CASE("rule book: dice that grow follow the level in the class that gives them", "[rulebook]") {
    eachEdition([](const Edition& e) {
        const OrderedJson pack = OrderedJson::parse(testsupport::readFixture("packs/grimoire.srd." + e.name + ".json"));
        for (const auto& row : e.numbers()["dice"]) {
            const std::string id = row["trait"], classId = row.value("class", std::string());
            const OrderedJson* found = traitIn(pack, id);
            REQUIRE(found);
            OrderedJson trait = *found;
            trait["isActive"] = true;
            const auto shown = [&](CharacterDocument doc) {
                OrderedJson features = OrderedJson::array({trait});
                for (const auto& f : doc.entity()["features"])
                    if (textMember(f, "id") != id) features.push_back(f);
                doc.entity()["features"] = features;
                for (const auto& card : generateActionCards(doc, &srdItems()).cards)
                    if (textMember(card, "featureId") == id) return textMember(card, "layer2");
                return std::string("no card");
            };
            std::string dice;
            for (int level = 1; level <= 20; ++level) {
                dice = row["at"].value(std::to_string(level), dice);
                if (dice.empty()) continue;
                INFO(id << ", level " << level);
                const CharacterDocument doc = built(e, classId.empty() ? e.fighter : classId, level, row.value("subclass", std::string()));
                const auto says = Catch::Matchers::EndsWith("Damage " + dice);
                CHECK_THAT(shown(doc), says);
                // levels in another class count for a species, not for a class
                if (!classId.empty() && level <= 14) CHECK_THAT(shown(up(doc, e.first, 6)), says);
            }
        }
    });
}

TEST_CASE("rule book: Aura of Protection adds the ability to every saving throw", "[rulebook]") {
    eachEdition([](const Edition& e) {
        const Json& aura = e.numbers()["addsToEverySave"];
        const std::string classId = aura["class"];
        const int level = aura["level"];
        for (const auto& [score, more] : aura["at"].items()) {
            const std::map<std::string, int> stats = {{aura["ability"], std::stoi(score)}};
            // the proficiency bonus is the same at both levels, so all that changes is the feature
            const Json before = savesOf(built(e, classId, level - 1, {}, stats)), after = savesOf(built(e, classId, level, {}, stats));
            for (const auto& [ability, bonus] : after.items()) {
                INFO("Charisma " << score << ", " << ability);
                CHECK(bonus.get<int>() - before[ability].get<int>() == more.get<int>());
            }
        }
    });
}

TEST_CASE("rule book: Magical Secrets offers the spells of every class", "[rulebook]") {
    const Edition& e = kEditions[0];
    const Json& secrets = e.numbers()["anyClassSpells"];
    const auto fromAny = [&](const std::string& subclassId) {
        Json byLevel = Json::object();
        for (const auto& d : asked(built(e, secrets["class"], 20, subclassId), "spell")) {
            const std::string id = textMember(d, "id");
            if (textMember(objectOrEmpty(d, "spellFilter"), "lists") == "any") byLevel[id.substr(id.rfind('_') + 1)] = intMember(d, "count");
        }
        return byLevel;
    };
    CHECK(fromAny("") == secrets["levels"]);
    for (const auto& [id, more] : secrets["subclass"].items()) {
        Json all = secrets["levels"];
        all.update(more);
        CHECK(fromAny(id) == all);
    }
}

TEST_CASE("rule book: the save to keep concentration, and the proficiency bonus of each level", "[rulebook]") {
    eachEdition([](const Edition& e) {
        for (const auto& row : e.numbers()["concentrationDc"]) CHECK(concentrationSaveDc(row[0], e.rulesetId) == row[1]);
    });
    for (int level = 1; level <= 20; ++level) CHECK(proficiencyBonusForLevel(level) == book()["proficiencyBonus"][static_cast<size_t>(level - 1)]);
}

TEST_CASE("the parts of \"why this number\" add up to the number, at every level of every class", "[rulebook][explain]") {
    eachEdition([](const Edition& e) {
        for (const auto& [classId, b] : e.numbers()["classes"].items()) {
            const CharacterDocument doc = built(e, classId, 20, {}, {{"str", 8}, {"dex", 14}, {"con", 12}, {"int", 10}, {"wis", 16}, {"cha", 18}});
            const NativeDerived now = recomputeDerived(doc, &srdItems());
            const auto sum = [&](const std::string& stat) {
                int total = 0;
                const auto parts = explainStat(doc, stat, &srdItems());
                REQUIRE(parts.has_value());
                for (const auto& p : *parts) {
                    total += p.value;
                    CHECK((p.value != 0 || has(p.label, "modifier")));   // a line that adds nothing says nothing
                }
                return total;
            };
            for (const auto& [ability, bonus] : now.derived["savingThrows"].items()) {
                INFO(classId << ", save " << ability);
                CHECK(sum("save_" + ability) == bonus.get<int>());
            }
            INFO(classId);
            CHECK(sum("initiative") == intMember(now.derived, "initiative"));
            CHECK(sum("passivePerception") == intMember(now.derived, "passivePerception"));
        }
    });
}
