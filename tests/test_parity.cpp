// Parity with the TypeScript engine. The cases in tests/fixtures/parity/cases.json are produced by the TypeScript app
// (src/engine/__tests__/parityExport.test.ts) from the same character files; every case lists what TypeScript produced.
#include "tests/TestSupport.h"
#include "core/io/CharacterDocument.h"
#include "core/ruleset/dnd5e/content/Items.h"
#include "core/ruleset/dnd5e/live/CharacterVitals.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/SpellSlots.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>

using namespace grimoire;

namespace {

using testsupport::loadCharacter;

using testsupport::srdItems;

} // namespace

TEST_CASE("the whole derived block matches what TypeScript computes", "[parity][derived][req-PARITY-001]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int compared = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "derived") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const NativeDerived mine = recomputeDerived(doc, &srdItems());

        // these characters carry nothing the native pipeline does not handle, so the result must be exact
        for (const auto& reason : mine.unsupported) FAIL_CHECK("unsupported: " << reason);
        REQUIRE(mine.exact());

        const nlohmann::json expected = c["expected"]["derived"];
        const nlohmann::json actual = nlohmann::json::parse(mine.derived.dump());
        // member by member first, so a failure names the statistic
        for (const auto& [key, value] : expected.items()) {
            INFO("derived." << key << " expected " << value.dump() << " got " << (actual.contains(key) ? actual[key].dump() : "(missing)"));
            CHECK(actual.contains(key));
            CHECK(actual.value(key, nlohmann::json()) == value);
        }
        for (const auto& [key, value] : actual.items()) {
            (void)value;
            INFO("native-only member " << key);
            CHECK(expected.contains(key));
        }
        CHECK(actual == expected);

        // the skills list: each skill's bonus, advantage state and the dice it rolls
        const nlohmann::json expectedChecks = c["expected"]["skillChecks"];
        const nlohmann::json actualChecks = nlohmann::json::parse(mine.skillChecks.dump());
        for (const auto& [skill, value] : expectedChecks.items()) {
            INFO("skill " << skill << " expected " << value.dump() << " got " << (actualChecks.contains(skill) ? actualChecks[skill].dump() : "(missing)"));
            CHECK(actualChecks.value(skill, nlohmann::json()) == value);
        }
        CHECK(actualChecks.size() == expectedChecks.size());

        // what this character's device tells the DM of a room
        const nlohmann::json vitals = nlohmann::json::parse(characterVitals(doc.entity(), mine.derived, &srdItems()).dump());
        INFO("vitals: " << nlohmann::json::diff(c["expected"]["vitals"], vitals).dump(1));
        CHECK(vitals == c["expected"]["vitals"]);
        ++compared;
    }
    CHECK(compared >= 6);
}

TEST_CASE("a character with an input the port does not handle says so", "[parity][derived][req-PARITY-002]") {
    CharacterDocument doc = loadCharacter("characters/TEST-Wizard-5.json");
    doc.entity()["inventory"]["equipped"].push_back(
        nlohmann::ordered_json{{"id", "i1"}, {"itemId", "chain_mail"}, {"quantity", 1}, {"attuned", false}, {"features", nlohmann::ordered_json::array()}});
    const NativeDerived result = recomputeDerived(doc);
    CHECK_FALSE(result.exact());
    REQUIRE_FALSE(result.unsupported.empty());
    CHECK(result.unsupported[0].find("equipped items") != std::string::npos);
}

TEST_CASE("slot operations produce the state TypeScript produces", "[parity][operations][req-PARITY-003]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int operations = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "operation") continue;
        INFO(c["id"].get<std::string>());
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const auto& op = c["operation"];
        const SlotOption option{op["args"]["kind"] == "pact" ? SlotOption::Kind::Pact : SlotOption::Kind::Normal, op["args"]["tier"].get<std::string>()};

        if (c.contains("preState")) {
            // start from the state the case describes
            for (const auto& [tier, slot] : c["preState"]["spellSlots"].items()) {
                doc.entity()["spellcasting"]["slots"][tier]["used"] = slot["used"];
            }
        }
        const std::string name = op["name"].get<std::string>();
        bool changed = false;
        if (name == "spendSpellSlot") changed = spendSpellSlot(doc, option);
        else if (name == "restoreSpellSlot") changed = restoreSpellSlot(doc, option);
        else FAIL("unknown operation " << name);

        const nlohmann::json after = nlohmann::json::parse(doc.serialize());
        for (const auto& [tier, slot] : c["expected"]["spellSlots"].items()) {
            INFO("tier " << tier);
            CHECK(after["entity"]["spellcasting"]["slots"][tier]["used"] == slot["used"]);
            CHECK(after["entity"]["spellcasting"]["slots"][tier]["total"] == slot["total"]);
        }
        if (c["expected"].contains("changed")) CHECK(changed == c["expected"]["changed"].get<bool>());
        ++operations;
    }
    CHECK(operations >= 20);
}

#include "core/ruleset/dnd5e/rules/Hitpoints.h"

TEST_CASE("hit point operations produce the state TypeScript produces", "[parity][hitpoints][req-PARITY-003]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "hp-operation") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const auto& op = c["operation"];
        const std::string name = op["name"].get<std::string>();
        const int amount = op["args"]["amount"].get<int>();
        const std::string type = op["args"].value("damageType", std::string());

        HpChange change;
        if (name == "applyDamage") change = applyDamage(doc, amount, type);
        else if (name == "applyHealing") change = applyHealing(doc, amount);
        else if (name == "applyTempHP") change = applyTempHp(doc, amount);
        else FAIL("unknown operation " << name);

        const nlohmann::json after = nlohmann::json::parse(doc.serialize());
        const auto& expected = c["expected"];
        const auto& resources = after["entity"]["resources"];
        CHECK(resources["hp"]["current"] == expected["hp"]["current"]);
        CHECK(resources["hp"]["temp"] == expected["hp"]["temp"]);
        CHECK(resources["hp"]["maximum"] == expected["hp"]["maximum"]);
        CHECK(resources["deathSaves"] == expected["deathSaves"]);

        const nlohmann::json log = after["entity"].contains("damageLog") ? after["entity"]["damageLog"] : nlohmann::json(nullptr);
        CHECK(log == expected["damageLog"]);
        const nlohmann::json suspensions = after["entity"].contains("suspensions") ? after["entity"]["suspensions"] : nlohmann::json(nullptr);
        CHECK(suspensions == expected["suspensions"]);
        // "unchanged" in TypeScript is the same object back; natively it is `changed == false`
        CHECK(change.changed == expected["changed"].get<bool>());
        ++checked;
    }
    CHECK(checked >= 25);
}

#include "core/ruleset/dnd5e/rules/Rest.h"

// Rests, hit dice, dawn and a plain recompute: the whole character after the operation is compared, except the action cards the
// phone app regenerates (and the native app does not).
TEST_CASE("rests, hit dice and the recompute leave the character as TypeScript does", "[parity][rest][req-PARITY-003]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "entity-operation") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const auto& op = c["operation"];
        const std::string name = op["name"].get<std::string>();
        const auto& args = op["args"];

        std::optional<int> dieSize;
        if (args.contains("dieSize")) dieSize = args["dieSize"].get<int>();
        if (name == "takeRest") {
            std::optional<std::vector<HitDiceRecovery>> allocation;
            if (args.contains("allocation")) {
                allocation = std::vector<HitDiceRecovery>{};
                for (const auto& a : args["allocation"]) allocation->push_back({a["dieSize"].get<int>(), a["recover"].get<int>()});
            }
            takeRest(doc, args["kind"] == "long" ? RestKind::Long : RestKind::Short, &srdItems(), allocation);
        } else if (name == "spendHitDieManual") {
            spendHitDie(doc, args["roll"].get<int>(), dieSize, &srdItems());
        } else if (name == "discardHitDie") {
            discardHitDie(doc, dieSize, &srdItems());
        } else if (name == "takeDawn") {
            Rng rng(1);
            takeDawn(doc, rng, &srdItems());
        } else if (name == "recompute") {
            reconcileEntity(doc, &srdItems());
        } else {
            FAIL("unknown operation " << name);
        }

        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        const nlohmann::json& expected = c["expected"]["entity"];
        const nlohmann::json diff = nlohmann::json::diff(expected, after);
        INFO("differences (expected -> native): " << diff.dump(1));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked >= 30);
}

#include "core/ruleset/dnd5e/rules/Cards.h"

namespace {

nlohmann::json projectNativeCard(const OrderedJson& card) {
    auto get = [&](const char* key) { return card.contains(key) ? nlohmann::json::parse(card[key].dump()) : nlohmann::json(nullptr); };
    nlohmann::json out = nlohmann::json::object();
    out["featureId"] = get("featureId");
    out["name"] = get("name");
    out["cardType"] = get("cardType");
    out["available"] = get("available");
    out["unavailableReason"] = get("unavailableReason");
    out["preparationOverridable"] = get("preparationOverridable");
    out["incapacitatedOverridable"] = get("incapacitatedOverridable");
    out["ritualEligible"] = get("ritualEligible");
    out["isWeaponAttack"] = get("isWeaponAttack");
    out["sourceKind"] = get("sourceKind");
    out["sourceId"] = get("sourceId");
    out["resourceCost"] = get("resourceCost");
    out["actionType"] = card.contains("activation") ? nlohmann::json::parse(card["activation"]["actionType"].dump()) : nlohmann::json(nullptr);
    out["spellCastingContext"] = get("spellCastingContext");
    out["spellCastingContexts"] = get("spellCastingContexts");
    return out;
}

} // namespace

TEST_CASE("the action cards a character gets are the cards TypeScript generates", "[parity][cards][req-PARITY-004]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int lists = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "card-list") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const CardSet set = generateActionCards(doc, &srdItems());
        const auto& expected = c["expected"]["cards"];
        REQUIRE(set.cards.size() == expected.size());
        for (size_t i = 0; i < expected.size(); ++i) {
            const nlohmann::json mine = projectNativeCard(set.cards[i]);
            INFO("card " << expected[i]["featureId"].get<std::string>() << " differences: " << nlohmann::json::diff(expected[i], mine).dump(1));
            CHECK(mine == expected[i]);
        }
        ++lists;
    }
    CHECK(lists >= 15);
}

TEST_CASE("using a card leaves the character as TypeScript does", "[parity][cards][use][req-PARITY-004]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int uses = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "card-use") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const auto& u = c["use"];
        CardUse use;
        use.featureId = u["featureId"].get<std::string>();
        if (u.contains("sourceId")) use.sourceId = u["sourceId"].get<std::string>();
        if (u.contains("optionId")) use.optionId = u["optionId"].get<std::string>();
        if (u.contains("payment")) {
            use.payment =
                SlotOption{u["payment"]["kind"] == "pact" ? SlotOption::Kind::Pact : SlotOption::Kind::Normal, u["payment"]["tier"].get<std::string>()};
        }
        if (u.contains("contextKey")) use.contextKey = u["contextKey"].get<std::string>();
        use.bypassSpellPreparation = u.value("bypassPrep", false);
        use.bypassIncapacitated = u.value("bypassIncap", false);
        use.ritual = u.value("ritual", false);
        if (u.contains("sequenceId")) use.attackSequenceId = u["sequenceId"].get<std::string>();

        const CardUseResult result = useActionCard(doc, use, &srdItems());
        const bool expectedUnchanged = c["expected"]["unchanged"].get<bool>();
        CHECK(result.used == !expectedUnchanged);
        if (expectedUnchanged) continue;   // a refused use changes nothing; the native app does not recompute then

        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        const nlohmann::json diff = nlohmann::json::diff(c["expected"]["entity"], after);
        INFO("note: " << result.note << "; differences (expected -> native): " << diff.dump(1));
        CHECK(diff.empty());
        ++uses;
    }
    CHECK(uses >= 30);
}

#include "core/ruleset/dnd5e/rules/Leveling.h"

// Sequences of level-ups on characters the phone app's own creation path built from the SRD packs: each step's hit points, hit dice
// and spell slots, then the whole character at the end.
TEST_CASE("leveling leaves the character as TypeScript does", "[parity][leveling][req-PARITY-005]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "level-steps") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const auto& op = c["operation"];
        LevelRules rules;
        rules.fillSrdSpellGaps = false;   // the phone app has the gap; this compares with what it did
        rules.multiclassPrerequisites = false;   // and no requirement for a second class
        rules.hpMode = op["rules"]["hpMode"].get<std::string>();
        const auto& custom = op["rules"]["customRules"];
        rules.hpMinHalfDie = custom.value("hpMinHalfDie", false);
        rules.bonusFeatEveryLevel = custom.value("bonusFeatEveryLevel", false);

        // a homebrew class the case brings is in the catalog while it runs
        ItemCatalog withHomebrew;
        const ItemCatalog* catalog = &srdItems();
        if (op.contains("homebrew")) {
            withHomebrew = srdItems();
            for (const auto& cls : op["homebrew"]["classes"]) withHomebrew.setHomebrew("class", OrderedJson::parse(cls.dump()));
            catalog = &withHomebrew;
        }

        const auto& expectedLog = c["expected"]["log"];
        size_t index = 0;
        for (const auto& step : op["steps"]) {
            std::optional<int> roll;
            if (step.contains("roll")) roll = step["roll"].get<int>();
            const LevelUpResult result = levelUpClass(doc, testsupport::ids(), step["classId"].get<std::string>(), *catalog, rules, roll);
            INFO("step " << index << " " << step["classId"].get<std::string>() << ": " << result.note);
            REQUIRE(result.done);

            const nlohmann::json now = nlohmann::json::parse(doc.serialize())["entity"];
            const auto& want = expectedLog[index];
            CHECK(now["identity"]["level"] == want["level"]);
            CHECK(now["resources"]["hp"] == want["hp"]);
            CHECK(now["resources"]["hitDice"] == want["hitDice"]);
            const nlohmann::json slots = now.contains("spellcasting") && now["spellcasting"].is_object() && now["spellcasting"].contains("slots")
                                             ? now["spellcasting"]["slots"]
                                             : nlohmann::json(nullptr);
            CHECK(slots == want["slots"]);
            const nlohmann::json pact = now.contains("spellcasting") && now["spellcasting"].is_object() && now["spellcasting"].contains("pactSlots")
                                            ? now["spellcasting"]["pactSlots"]
                                            : nlohmann::json(nullptr);
            CHECK(pact == want["pactSlots"]);
            ++index;
        }

        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        const nlohmann::json diff = nlohmann::json::diff(c["expected"]["entity"], after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 6000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked >= 58);
}

#include "core/ruleset/dnd5e/rules/Choices.h"

namespace {

// ids the apps generate for new inventory rows are not reproducible; every one stands for "some generated id"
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

std::vector<std::string> stringList(const nlohmann::json& j) {
    std::vector<std::string> out;
    for (const auto& s : j) out.push_back(s.get<std::string>());
    return out;
}

} // namespace

// The resolutions a player makes for pending choices, replayed one operation at a time on characters the phone app's creation path
// built from the SRD packs; the whole character at the end is compared.
TEST_CASE("resolving pending choices leaves the character as TypeScript does", "[parity][choices][req-PARITY-005]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0, operations = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "choice-ops") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        const int maxScore = c["operation"]["rules"]["maxAbilityScore"].get<int>();

        size_t index = 0;
        for (const auto& op : c["operation"]["ops"]) {
            const std::string name = op["op"].get<std::string>();
            const std::string choiceId = op["choiceId"].get<std::string>();
            ChoiceResult result;
            if (name == "resolve") result = resolveChoice(doc, testsupport::ids(), choiceId, stringList(op["selections"]), srdItems());
            else if (name == "pool") result = applyPoolChoice(doc, choiceId, stringList(op["selections"]), srdItems());
            else if (name == "asi") {
                std::vector<std::pair<std::string, int>> increases;
                for (const auto& [ability, amount] : op["increases"].items()) increases.emplace_back(ability, amount.get<int>());
                result = applyAsi(doc, choiceId, increases, maxScore, srdItems());
            } else if (name == "feat") {
                FeatPick pick;
                pick.featId = op["featId"].get<std::string>();
                pick.ability = op.value("ability", std::string());
                if (op.contains("skills")) {
                    for (const auto& [pickId, skill] : op["skills"].items()) pick.skills[pickId] = skill.get<std::string>();
                }
                result = applyFeat(doc, choiceId, pick, maxScore, srdItems());
            } else if (name == "subclass") {
                result = applySubclass(doc, testsupport::ids(), choiceId, op["subclassId"].get<std::string>(), op.value("classId", std::string()), srdItems());
            } else if (name == "spell") {
                result = applySpellChoice(doc, choiceId, stringList(op["selections"]), srdItems());
            } else if (name == "expertise") {
                result = applyExpertise(doc, choiceId, stringList(op["selections"]), srdItems());
            } else if (name == "tool" || name == "language") {
                result = applyProficiencyChoice(doc, choiceId, name, stringList(op["selections"]), srdItems());
            } else {
                FAIL("unknown operation " << name);
            }
            INFO("operation " << index << " " << name << " on " << choiceId << ": " << result.note);
            REQUIRE(result.done);
            ++index;
            ++operations;
        }

        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        nlohmann::json expected = c["expected"]["entity"];
        normalizeInstanceIds(after);
        normalizeInstanceIds(expected);
        const nlohmann::json diff = nlohmann::json::diff(expected, after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 6000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked >= 45);
    CHECK(operations >= 500);
}

// An equipment option's own itemFilter (e.g. Fighter's "Two martial weapons": value:[], itemFilter:{constraint, quantity}) is not
// resolveChoice's job (it only reads a fixed `value` list) — resolveEquipmentChoice (mirroring mobile's own separate function,
// src/engine/leveling.ts's STARTING-EQUIPMENT-1) is what actually grants the chosen items.
TEST_CASE("resolveEquipmentChoice grants items chosen to satisfy an itemFilter", "[choices][itemFilter]") {
    auto carried = [](const CharacterDocument& doc) {
        std::vector<std::string> ids;
        for (const auto& item : doc.entity()["inventory"]["carried"]) ids.push_back(item.value("itemId", std::string()));
        return ids;
    };

    SECTION("two martial weapons: both are granted, as two distinct instances") {
        CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
        const ChoiceResult result =
            resolveEquipmentChoice(doc, testsupport::ids(), "fighter:fighter_equip_b_1", "two_martial", {"longsword", "warhammer"}, srdItems());
        REQUIRE(result.done);
        const auto ids = carried(doc);
        CHECK(std::count(ids.begin(), ids.end(), std::string("longsword")) == 1);
        CHECK(std::count(ids.begin(), ids.end(), std::string("warhammer")) == 1);

        const OrderedJson* resolved = nullptr;
        for (const auto& c : doc.entity()["choices"]) {
            if (c.value("id", std::string()) == "fighter:fighter_equip_b_1") {
                resolved = &c;
                break;
            }
        }
        REQUIRE(resolved != nullptr);
        CHECK((*resolved)["resolved"] == true);
        CHECK((*resolved)["selections"] == OrderedJson::array({"two_martial", "longsword", "warhammer"}));
    }
    SECTION("a martial weapon and a shield: the fixed shield and the chosen weapon are both granted") {
        CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
        const ChoiceResult result = resolveEquipmentChoice(doc, testsupport::ids(), "fighter:fighter_equip_b_1", "weapon_shield", {"longsword"}, srdItems());
        REQUIRE(result.done);
        const auto ids = carried(doc);
        CHECK(std::count(ids.begin(), ids.end(), std::string("shield")) == 1);
        CHECK(std::count(ids.begin(), ids.end(), std::string("longsword")) == 1);
    }
    SECTION("the wrong quantity is refused and nothing is granted") {
        CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
        const ChoiceResult result = resolveEquipmentChoice(doc, testsupport::ids(), "fighter:fighter_equip_b_1", "two_martial", {"longsword"}, srdItems());
        CHECK_FALSE(result.done);
        CHECK(carried(doc).empty());
    }
    SECTION("an item that doesn't satisfy the constraint is refused, not silently accepted") {
        CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
        // dagger is a simple weapon, not martial
        const ChoiceResult result =
            resolveEquipmentChoice(doc, testsupport::ids(), "fighter:fighter_equip_b_1", "two_martial", {"longsword", "dagger"}, srdItems());
        CHECK_FALSE(result.done);
        CHECK(carried(doc).empty());
    }
}

// explainStat/resolveTargetBreakdown (G05): every breakdown's parts must sum to exactly what recomputeDerived itself
// already computed for that stat — the whole point is that a breakdown can never silently disagree with the real number.
namespace {
int sumParts(const std::vector<ValuePart>& parts) {
    int total = 0;
    for (const auto& p : parts) total += p.value;
    return total;
}
} // namespace

TEST_CASE("explainStat's parts sum to what recomputeDerived already computed", "[explain][req-PARITY-001]") {
    const CharacterDocument fighter = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const NativeDerived fighterDerived = recomputeDerived(fighter, &srdItems());

    SECTION("an ability score") {
        const auto parts = explainStat(fighter, "dex", &srdItems());
        REQUIRE(parts);
        CHECK_FALSE(parts->empty());
        CHECK(sumParts(*parts) == fighterDerived.abilityScores.value("dex", -1));
    }
    SECTION("a saving throw, proficient and not") {
        const auto strSave = explainStat(fighter, "save_str", &srdItems());   // str is a fighter save proficiency
        REQUIRE(strSave);
        CHECK(sumParts(*strSave) == fighterDerived.derived["savingThrows"].value("str", -999));
        bool sawProficiencyLine = false;
        for (const auto& p : *strSave) sawProficiencyLine = sawProficiencyLine || p.label == "Proficiency bonus";
        CHECK(sawProficiencyLine);

        const auto chaSave = explainStat(fighter, "save_cha", &srdItems());   // not a fighter save proficiency
        REQUIRE(chaSave);
        CHECK(sumParts(*chaSave) == fighterDerived.derived["savingThrows"].value("cha", -999));
        for (const auto& p : *chaSave) CHECK(p.label != "Proficiency bonus");
    }
    SECTION("a trained skill and an untrained one") {
        const auto religion = explainStat(fighter, "religion", &srdItems());   // trained, via the Acolyte background
        REQUIRE(religion);
        CHECK(sumParts(*religion) == static_cast<int>(fighterDerived.skillChecks["religion"].value("bonus", -999)));

        const auto athletics = explainStat(fighter, "athletics", &srdItems());   // not trained
        REQUIRE(athletics);
        CHECK(sumParts(*athletics) == static_cast<int>(fighterDerived.skillChecks["athletics"].value("bonus", -999)));
        for (const auto& p : *athletics) CHECK(p.label.rfind("Proficiency", 0) != 0);
    }
    SECTION("a passive score") {
        const auto parts = explainStat(fighter, "passivePerception", &srdItems());
        REQUIRE(parts);
        CHECK(sumParts(*parts) == fighterDerived.derived.value("passivePerception", -999));
    }
    SECTION("the armor class and the speed (explained since 2026-11-19, tests/test_explain_ac_speed.cpp)") {
        const auto ac = explainStat(fighter, "ac", &srdItems());
        REQUIRE(ac);
        CHECK(sumParts(*ac) == fighterDerived.derived.value("ac", -999));
        const auto speed = explainStat(fighter, "speed", &srdItems());
        REQUIRE(speed);
        CHECK(sumParts(*speed) == fighterDerived.derived.value("speed", -999));
    }
    SECTION("a stat this doesn't explain, and one that doesn't apply to this character") {
        CHECK_FALSE(explainStat(fighter, "hp", &srdItems()));          // not one it explains
        CHECK_FALSE(explainStat(fighter, "spellSaveDC", &srdItems())); // the fighter has no spellcasting
        CHECK_FALSE(explainStat(fighter, "kiSaveDC", &srdItems()));    // no Martial Arts feature
    }

    SECTION("a spellcaster's spell save DC and attack bonus") {
        const CharacterDocument wizard = loadCharacter("characters/TEST-Wizard-5.json");
        const NativeDerived wizardDerived = recomputeDerived(wizard, &srdItems());

        const auto dc = explainStat(wizard, "spellSaveDC", &srdItems());
        REQUIRE(dc);
        CHECK(sumParts(*dc) == wizardDerived.derived.value("spellSaveDC", -999));

        const auto attack = explainStat(wizard, "spellAttackBonus", &srdItems());
        REQUIRE(attack);
        CHECK(sumParts(*attack) == wizardDerived.derived.value("spellAttackBonus", -999));
    }
}

#include "core/ruleset/dnd5e/homebrew/Homebrew.h"

namespace {

nlohmann::json plain(const OrderedJson& j) { return nlohmann::json::parse(j.dump()); }

nlohmann::json validationJson(const ValidationResult& v) { return nlohmann::json{{"valid", v.valid}, {"errors", v.errors}, {"warnings", v.warnings}}; }

} // namespace

TEST_CASE("draft traits compile to the features the phone app compiles", "[parity][homebrew][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-trait") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const auto& opts = c["input"]["opts"];
        TraitBuildOptions options;
        options.idPrefix = opts["idPrefix"].get<std::string>();
        options.sourceKind = opts["sourceKind"].get<std::string>();
        options.sourceRefId = opts["sourceRefId"].get<std::string>();
        if (!opts["level"].is_null()) options.level = opts["level"].get<int>();

        TraitBuildContext ctx;
        const auto& expected = c["expected"]["built"];
        size_t i = 0;
        for (const auto& t : c["input"]["traits"]) {
            const BuiltTrait built = buildTraitFeature(OrderedJson::parse(t.dump()), options, ctx);
            const auto& want = expected[i];
            INFO("trait " << i << " feature differences: " << nlohmann::json::diff(want["feature"], plain(built.feature)).dump(1));
            CHECK(plain(built.feature) == want["feature"]);
            CHECK(plain(built.resource) == want["resource"]);
            CHECK(plain(built.extraFeatures) == want["extraFeatures"]);
            CHECK(plain(built.extraResources) == want["extraResources"]);
            CHECK(plain(built.resourceUpgrades) == want["resourceUpgrades"]);
            ++i;
        }
        ++checked;
    }
    CHECK(checked >= 80);
}

TEST_CASE("feat, spell and item drafts compile and validate as the phone app does", "[parity][homebrew][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        const std::string kind = c["kind"].get<std::string>();
        if (kind != "homebrew-feat" && kind != "homebrew-spell" && kind != "homebrew-item") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const std::string contentId = c["input"]["id"].get<std::string>();
        OrderedJson fields;
        ValidationResult verdict;
        if (kind == "homebrew-feat") {
            fields = compileFeatFields(draft, contentId);
            verdict = validateFeat(fields);
        } else if (kind == "homebrew-spell") {
            fields = compileSpellFields(draft, contentId);
            verdict = validateSpell(fields);
        } else {
            fields = compileItemFields(draft, contentId);
            verdict = validateItem(fields);
        }
        INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1));
        CHECK(plain(fields) == c["expected"]["fields"]);
        CHECK(validationJson(verdict) == c["expected"]["validation"]);
        ++checked;
    }
    CHECK(checked >= 25);
}

TEST_CASE("class and subclass drafts compile, validate and make progressions as the phone app does", "[parity][homebrew][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int classes = 0, subclasses = 0;
    for (const auto& c : cases["cases"]) {
        const std::string kind = c["kind"].get<std::string>();
        const std::string id = c["id"].get<std::string>();
        if (kind == "homebrew-class") {
            INFO(id);
            const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
            OrderedJson fields = compileClassFields(draft, c["input"]["id"].get<std::string>());
            fields["features"] = OrderedJson::array();
            INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1));
            CHECK(plain(fields) == c["expected"]["fields"]);
            CHECK(validationJson(validateClass(fields)) == c["expected"]["validation"]);
            const OrderedJson progression = buildProgressionFromClass(fields);
            INFO("progression differences: " << nlohmann::json::diff(c["expected"]["progression"], plain(progression)).dump(1).substr(0, 4000));
            CHECK(plain(progression) == c["expected"]["progression"]);
            ++classes;
        } else if (kind == "homebrew-subclass") {
            INFO(id);
            const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
            const OrderedJson fields = compileSubclassFields(draft, c["input"]["id"].get<std::string>(), c["input"]["hitDie"].get<int>());
            INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1).substr(0, 4000));
            CHECK(plain(fields) == c["expected"]["fields"]);
            CHECK(validationJson(validateSubclass(fields)) == c["expected"]["validation"]);
            ++subclasses;
        }
    }
    CHECK(classes >= 9);
    CHECK(subclasses >= 4);
}

TEST_CASE("race and background drafts compile and validate as the phone app does", "[parity][homebrew][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int races = 0, backgrounds = 0;
    for (const auto& c : cases["cases"]) {
        const std::string kind = c["kind"].get<std::string>();
        if (kind != "homebrew-race" && kind != "homebrew-background") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const std::string contentId = c["input"]["id"].get<std::string>();
        const OrderedJson fields = kind == "homebrew-race" ? compileRaceFields(draft, contentId) : compileBackgroundFields(draft, contentId);
        INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1).substr(0, 5000));
        CHECK(plain(fields) == c["expected"]["fields"]);
        CHECK(validationJson(validateRace(fields)) == c["expected"]["validation"]);
        (kind == "homebrew-race" ? races : backgrounds)++;
    }
    CHECK(races >= 4);
    CHECK(backgrounds >= 3);
}

TEST_CASE("condition drafts compile and validate as the phone app does", "[parity][homebrew][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-condition") continue;
        INFO(c["id"].get<std::string>());
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const OrderedJson fields = compileConditionFields(draft, c["input"]["id"].get<std::string>());
        INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1).substr(0, 5000));
        CHECK(plain(fields) == c["expected"]["fields"]);
        CHECK(validationJson(validateRace(fields)) == c["expected"]["validation"]);
        ++checked;
    }
    CHECK(checked >= 5);
}

#include "core/ruleset/dnd5e/Dnd5eFacts.h"

TEST_CASE("the tool, language and skill registries are the phone app's", "[parity][homebrew][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    bool seen = false;
    for (const auto& c : cases["cases"]) {
        if (c["id"].get<std::string>() != "homebrew/registries") continue;
        seen = true;
        const auto& r = c["expected"];
        auto same = [](const std::vector<dnd5e::VocabularyEntry>& mine, const nlohmann::json& theirs, const char* nameKey, bool category) {
            REQUIRE(mine.size() == theirs.size());
            for (size_t i = 0; i < mine.size(); ++i) {
                CHECK(mine[i].id == theirs[i]["id"].get<std::string>());
                CHECK(mine[i].name == theirs[i][nameKey].get<std::string>());
                if (category) CHECK(mine[i].group == theirs[i]["category"].get<std::string>());
            }
        };
        const dnd5e::Vocabulary& books = dnd5e::bookVocabulary();   // the books' vocabulary, declared by the ruleset
        same(books.tools, r["tools"], "name", true);
        same(books.languages, r["languages"], "name", true);
        same(books.skills, r["skills"], "label", false);
        CHECK(nlohmann::json(books.toolGroups) == r["toolCategories"]);
        CHECK(nlohmann::json(books.languageGroups) == r["languageCategories"]);
        CHECK(nlohmann::json(books.selectableLanguageGroups) == r["selectableLanguageCategories"]);
    }
    CHECK(seen);
}

TEST_CASE("choice drafts compile, check and reopen as the phone app does", "[parity][homebrew][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-choice") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const std::string prefix = c["input"]["prefix"].get<std::string>();
        const OrderedJson definition = draftChoiceToDefinition(draft, prefix);
        CHECK(plain(definition) == c["expected"]["definition"]);
        CHECK(nlohmann::json(validateDraftChoice(draft)) == c["expected"]["errors"]);
        const auto back = definitionToDraftChoice(definition, prefix);
        if (c["expected"]["back"].is_null()) {
            CHECK_FALSE(back.has_value());
        } else {
            REQUIRE(back.has_value());
            CHECK(plain(*back) == c["expected"]["back"]);
        }
        ++checked;
    }
    CHECK(checked >= 15);
}

TEST_CASE("feature pools compile, check and reopen as the phone app's compiler does", "[parity][homebrew][featurepool][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-featurepool") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const std::string prefix = c["input"]["prefix"].get<std::string>();
        ChoiceOwner owner;
        owner.sourceKind = c["input"]["owner"]["sourceKind"].get<std::string>();
        owner.sourceRefId = c["input"]["owner"]["sourceRefId"].get<std::string>();
        owner.classId = c["input"]["owner"].value("classId", std::string());
        const OrderedJson definition = draftChoiceToDefinition(draft, prefix, owner);
        INFO("definition differences: " << nlohmann::json::diff(c["expected"]["definition"], plain(definition)).dump(1).substr(0, 4000));
        CHECK(plain(definition) == c["expected"]["definition"]);
        CHECK(nlohmann::json(validateDraftChoice(draft)) == c["expected"]["errors"]);
        const auto back = definitionToDraftChoice(definition, prefix);
        REQUIRE(back.has_value());
        CHECK(plain(*back) == c["expected"]["back"]);
        ++checked;
    }
    CHECK(checked >= 10);
}

TEST_CASE("a pool the editor wrote resolves on a character as the pool path does", "[parity][homebrew][featurepool][choices][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "featurepool-resolve") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        std::vector<std::string> picks;
        for (const auto& sel : c["operation"]["selections"]) picks.push_back(sel.get<std::string>());
        const ChoiceResult result = applyPoolChoice(doc, c["operation"]["choiceId"].get<std::string>(), picks, srdItems());
        const bool refused = !c["expected"]["refused"].get<std::string>().empty();
        INFO("note: " << result.note);
        CHECK(result.done == !refused);
        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        nlohmann::json expected = c["expected"]["entity"];
        normalizeInstanceIds(after);
        normalizeInstanceIds(expected);
        const nlohmann::json diff = nlohmann::json::diff(expected, after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 4000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked >= 3);
}

#include "core/homebrew/PackageImport.h"
#include "core/ruleset/dnd5e/homebrew/BuiltInCategories.h"

TEST_CASE("a package is checked, compared with what is installed and planned as the phone app does", "[parity][homebrew][package][req-IMPORT-001]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0, planned = 0, copies = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "package-import") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const auto& in = c["input"];
        std::map<std::string, OrderedJson> local;
        for (const auto& e : in["local"]) {
            local[e["type"].get<std::string>() + ":" + e["item"]["id"].get<std::string>()] = OrderedJson::parse(e["item"].dump());
        }
        std::set<std::string> official;
        for (const auto& o : in["official"]) official.insert(o["type"].get<std::string>() + ":" + o["id"].get<std::string>());
        std::set<std::string> known;
        for (const auto& r : in["knownRulesets"]) known.insert(r.get<std::string>());

        const PackagePreview preview = previewPackage(
            OrderedJson::parse(in["pack"].dump()), known,
            [&](const std::string& type, const std::string& rid) -> std::optional<OrderedJson> {
                auto it = local.find(type + ":" + rid);
                if (it == local.end()) return std::nullopt;
                return it->second;
            },
            [&](const std::string& type, const std::string& rid) { return official.count(type + ":" + rid) > 0; });

        const auto& want = c["expected"];
        CHECK(nlohmann::json(preview.blocking) == want["blocking"]);
        if (!want["blocking"].empty()) {
            ++checked;
            continue;
        }
        nlohmann::json issues = nlohmann::json::array();
        for (const auto& i : preview.issues) {
            issues.push_back({{"code", i.code},
                              {"severity", i.severity},
                              {"message", i.message},
                              {"affectedId", i.affectedId.empty() ? nlohmann::json(nullptr) : nlohmann::json(i.affectedId)}});
        }
        CHECK(issues == want["issues"]);
        auto rows = [](const std::vector<PackageConflictRow>& list) {
            nlohmann::json out = nlohmann::json::array();
            for (const auto& r : list) out.push_back({{"type", r.type}, {"id", r.id}, {"localName", r.localName}, {"incomingName", r.incomingName}});
            return out;
        };
        CHECK(rows(preview.conflicts) == want["conflicts"]);
        CHECK(rows(preview.identical) == want["identical"]);

        std::map<std::string, ImportChoice> choices;
        for (const auto& [key, value] : in["resolutions"].items()) {
            const std::string v = value.get<std::string>();
            choices[key] = v == "copy" ? ImportChoice::Copy : v == "replace" ? ImportChoice::Replace : ImportChoice::KeepLocal;
        }
        std::map<std::string, std::string> newIds;
        for (const auto& e : want["plan"]["toSave"]) {
            if (e["resolution"] == "copy") newIds[e["type"].get<std::string>() + ":" + e["originalId"].get<std::string>()] = e["finalId"].get<std::string>();
        }
        const ImportPlan plan = planImport(preview, choices, [&](const std::string& type, const std::string& rid) { return newIds[type + ":" + rid]; });
        nlohmann::json saved = nlohmann::json::array();
        for (const auto& e : plan.toSave) {
            saved.push_back({{"type", e.type}, {"originalId", e.originalId}, {"finalId", e.finalId}, {"resolution", e.resolution}, {"item", plain(e.item)}});
            if (e.resolution == "copy") ++copies;
        }
        nlohmann::json skipped = nlohmann::json::array();
        for (const auto& e : plan.skipped)
            skipped.push_back({{"type", e.type}, {"originalId", e.originalId}, {"finalId", e.finalId}, {"resolution", e.resolution}});
        INFO("to save differences: " << nlohmann::json::diff(want["plan"]["toSave"], saved).dump(1).substr(0, 5000));
        CHECK(saved == want["plan"]["toSave"]);
        CHECK(skipped == want["plan"]["skipped"]);
        ++checked;
        ++planned;
    }
    CHECK(checked >= 20);
    CHECK(planned >= 10);
    CHECK(copies >= 10);
}

#include "core/ruleset/dnd5e/homebrew/Preview.h"

TEST_CASE("a draft tested on a scratch character ends where the phone app's Test ends", "[parity][homebrew][preview][req-PARITY-009]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    const ItemCatalog catalog;
    int tested = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"].get<std::string>() != "homebrew-test") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const std::string type = c["input"]["type"].get<std::string>();
        const std::string contentId = c["input"]["id"].get<std::string>();
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        OrderedJson record;
        if (type == "feat") record = compileFeatFields(draft, contentId);
        else if (type == "class") {
            record = compileClassFields(draft, contentId);
            record["features"] = OrderedJson::array();
        } else if (type == "subclass") record = compileSubclassFields(draft, contentId, c["input"]["hitDie"].get<int>());
        else if (type == "race") record = compileRaceFields(draft, contentId);
        else if (type == "condition") record = compileConditionFields(draft, contentId);
        else if (type == "subrace") record = compileSubraceFields(draft, c["input"]["parentId"].get<std::string>());
        else record = compileBackgroundFields(draft, contentId);

        const PreviewResult result = previewHomebrew(type, record, catalog);
        REQUIRE(result.ok);
        nlohmann::json after = plain(result.after);
        nlohmann::json expected = c["expected"]["entity"];
        normalizeInstanceIds(after);
        normalizeInstanceIds(expected);
        INFO("differences: " << nlohmann::json::diff(expected, after).dump(1).substr(0, 5000));
        CHECK(after == expected);
        ++tested;
    }
    CHECK(tested >= 30);
}

#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/WildShape.h"

// Equipping and attuning, the bag, coin, conditions and death saves: the phone app's sheet handlers (and the recompute that follows each
// change) run on prepared characters, the whole character after is compared.
TEST_CASE("the sheet's own changes leave the character as TypeScript does", "[parity][sheet][req-PARITY-006]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "sheet-operation") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        ItemCatalog catalog = srdItems();
        for (const auto& item : c["items"]) catalog.setHomebrew("item", OrderedJson::parse(item.dump()));

        const auto& op = c["operation"];
        const std::string name = op["name"].get<std::string>();
        const auto& args = op["args"];
        const std::string itemId = args.value("itemId", std::string());
        const std::string instanceId = args.value("instanceId", std::string());

        if (name == "equip") equipItem(doc, testsupport::ids(), itemId, instanceId, &catalog);
        else if (name == "unequip") unequipItem(doc, itemId, instanceId, &catalog);
        else if (name == "toggleAttunement") toggleAttunement(doc, itemId, instanceId, &catalog);
        else if (name == "addItem") addItem(doc, testsupport::ids(), itemId, &catalog);
        else if (name == "removeItem") removeItem(doc, itemId, instanceId, &catalog);
        else if (name == "adjustQuantity") adjustQuantity(doc, itemId, args["delta"].get<int>(), instanceId, &catalog);
        else if (name == "setQuantity") setQuantity(doc, itemId, args["quantity"].get<int>(), instanceId, &catalog);
        else if (name == "setCurrency") {
            const auto& cur = args["currency"];
            setCurrency(doc, Coins{cur["pp"].get<int>(), cur["gp"].get<int>(), cur["ep"].get<int>(), cur["sp"].get<int>(), cur["cp"].get<int>()}, &catalog);
        } else if (name == "applyCondition") {
            std::optional<ConditionDuration> duration;
            if (args.contains("duration") && args["duration"].is_object()) {
                duration = ConditionDuration{args["duration"]["unit"].get<std::string>(), args["duration"]["remaining"].get<int>()};
            }
            applyCondition(doc, args["conditionId"].get<std::string>(), duration, &catalog);
        } else if (name == "removeCondition") removeCondition(doc, args["conditionId"].get<std::string>(), &catalog);
        else if (name == "reduceExhaustion") reduceExhaustion(doc, &catalog);
        else if (name == "tickDurations") tickDurations(doc, &catalog);
        else if (name == "setFlag") setFlag(doc, args["flag"].get<std::string>(), args["value"].get<bool>(), &catalog);
        else if (name == "recordDeathSave") recordDeathSave(doc, args["outcome"] == "success", &catalog);
        else if (name == "startWildShape") {
            startWildShape(doc, args["formId"].get<std::string>(), &catalog);
            reconcileEntity(doc, &catalog);
        } else if (name == "endWildShape") {
            endWildShape(doc, &catalog);
            reconcileEntity(doc, &catalog);
        } else if (name == "wildShapeDamage") {
            applyWildShapeDamage(doc, args["amount"].get<int>(), args.value("damageType", std::string()), args.value("nonmagical", false), &catalog);
            reconcileEntity(doc, &catalog);
        } else if (name == "togglePrepared") togglePrepared(doc, args["spellId"].get<std::string>(), &catalog);
        else if (name == "setDeathSaves") setDeathSaves(doc, args["successes"].get<int>(), args["failures"].get<int>(), &catalog);
        else FAIL("unknown operation " << name);

        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        nlohmann::json expected = c["expected"]["entity"];
        normalizeInstanceIds(after);
        normalizeInstanceIds(expected);
        const nlohmann::json diff = nlohmann::json::diff(expected, after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 6000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked >= 60);
}

#include "core/ruleset/dnd5e/rules/Background.h"

// Backgrounds: the tools and languages they give, the picks they ask for, another tool for one had twice, and what an earlier version left out.
TEST_CASE("a background gives and asks for what it does on the phone", "[parity][background][req-PARITY-005]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "background") continue;
        INFO(c["id"].get<std::string>());
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        ItemCatalog catalog = srdItems();
        for (const auto& b : c["input"]["backgrounds"]) catalog.setHomebrew("background", OrderedJson::parse(b.dump()));
        const std::string op = c["operation"]["name"].get<std::string>(), id = c["operation"]["id"].get<std::string>();
        if (op == "swap") REQUIRE(swapBackground(doc, id, {}, {}, std::nullopt, catalog).done);
        else if (op == "give") REQUIRE(giveBackgroundMisses(doc, catalog));
        else if (op == "decline") REQUIRE(declineBackgroundMisses(doc, catalog));
        else {
            LevelRules rules;
            rules.multiclassPrerequisites = false;
            rules.halfCastersRoundUp = false;
            rules.soleCasterOwnTable = false;
            REQUIRE(levelUpClass(doc, testsupport::ids(), id, catalog, rules).done);
        }
        CHECK(nlohmann::json(backgroundMisses(doc.entity(), catalog)) == c["expected"]["misses"]);

        nlohmann::json after = nlohmann::json::parse(doc.serialize())["entity"];
        after.erase("actionCards");
        nlohmann::json expected = c["expected"]["entity"];
        normalizeInstanceIds(after);
        normalizeInstanceIds(expected);
        const nlohmann::json diff = nlohmann::json::diff(expected, after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 6000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked == 10);
}

#include "core/ruleset/dnd5e/rules/Creation.h"

// A new character: species, background (with its Origin feat), class and levels, the subclass once offered. The phone app's own
// createCharacter ran on the SRD packs; the whole character made here must be the same.
TEST_CASE("a new character is made as the phone app makes it", "[parity][creation][req-PARITY-007]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "creation") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const auto& s = c["spec"];
        CharacterSpec spec;
        spec.id = s["id"].get<std::string>();
        spec.name = s["name"].get<std::string>();
        spec.rulesetId = s["rulesetId"].get<std::string>();
        spec.classId = s["classId"].get<std::string>();
        spec.raceId = s["raceId"].get<std::string>();
        spec.backgroundId = s["backgroundId"].get<std::string>();
        spec.level = s["level"].get<int>();
        spec.subclassId = s.value("subclassId", std::string());
        spec.subraceId = s.value("subraceId", std::string());
        spec.ancestryId = s.value("ancestryId", std::string());
        spec.speciesAbilities = s.value("speciesAbilities", std::vector<std::string>());
        spec.backgroundAbilities = s.value("backgroundAbilities", std::vector<std::string>());
        for (const auto& [ability, score] : s["stats"].items()) spec.stats[ability] = score.get<int>();

        // a subrace attached from outside is in the person's library; one of the species' own is read from it
        ItemCatalog catalog = srdItems();
        if (c.contains("subrace")) catalog.setHomebrew("subrace", OrderedJson::parse(c["subrace"].dump()));
        LevelRules phoneRules;
        // The phone app's pack now carries every cantrip and spell the class tables give, and it begins a character from no hit points,
        // so the desktop's table of missing spells fills nothing here and its starting hit points are the same as the phone's.
        phoneRules.multiclassPrerequisites = false;
        phoneRules.halfCastersRoundUp = false;
        phoneRules.soleCasterOwnTable = false;
        const CreationResult made = createCharacter(spec, testsupport::ids(), catalog, phoneRules);
        INFO("error: " << made.error);
        REQUIRE(made.character.has_value());

        nlohmann::json after = nlohmann::json::parse(made.character->serialize())["entity"];
        after.erase("actionCards");
        nlohmann::json expected = c["expected"]["entity"];
        normalizeInstanceIds(after);
        normalizeInstanceIds(expected);
        const nlohmann::json diff = nlohmann::json::diff(expected, after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 6000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked >= 40);
}

// Spell lists: the draft compiles and is checked as the phone app does, and a spell choice offers the spells the phone app's picker offers
// with a list in play.
TEST_CASE("spell list drafts compile and validate as the phone app does", "[parity][homebrew][spelllist][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-spelllist") continue;
        INFO(c["id"].get<std::string>());
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const OrderedJson fields = compileSpellListFields(draft, c["input"]["id"].get<std::string>());
        INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1).substr(0, 3000));
        CHECK(plain(fields) == c["expected"]["fields"]);
        CHECK(validationJson(validateSpellList(fields)) == c["expected"]["validation"]);
        ++checked;
    }
    CHECK(checked >= 3);
}

TEST_CASE("a spell choice offers what the phone app's picker offers with a spell list in play", "[parity][spelllist][req-PARITY-010]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "spell-pool") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        CharacterDocument doc = loadCharacter(c["character"].get<std::string>());
        ItemCatalog catalog = srdItems();
        for (const auto& list : c["input"]["spellLists"]) catalog.setHomebrew("spellList", OrderedJson::parse(list.dump()));
        if (c["input"]["classSource"].is_object()) {
            // the class carries the source, as a class record would
            const std::string classId = c["input"]["classId"].get<std::string>();
            const OrderedJson* original = catalog.findClass(classId);
            REQUIRE(original != nullptr);
            OrderedJson copy = *original;
            copy["spellListSource"] = OrderedJson::parse(c["input"]["classSource"].dump());
            catalog.setHomebrew("class", copy);
        }
        const std::string active = c["input"]["activeSpellListId"].is_string() ? c["input"]["activeSpellListId"].get<std::string>() : std::string();
        for (const auto& [choiceId, want] : c["expected"].items()) {
            const OrderedJson options = spellChoiceOptions(doc, choiceId, active, catalog);
            std::vector<std::string> got;
            for (const auto& o : options) got.push_back(o["id"].get<std::string>());
            std::sort(got.begin(), got.end());
            INFO("choice " << choiceId);
            CHECK(nlohmann::json(got) == want);
            ++checked;
        }
    }
    CHECK(checked >= 15);
}

#include "core/ruleset/dnd5e/rules/Monster.h"

// Monsters: a draft compiles and is checked as the phone app's builder does, and a template spawns into the same live character.
TEST_CASE("monster drafts compile and validate as the phone app does", "[parity][homebrew][monster][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-monster") continue;
        INFO(c["id"].get<std::string>());
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const OrderedJson fields = compileMonsterFields(draft, c["input"]["id"].get<std::string>());
        INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1).substr(0, 4000));
        CHECK(plain(fields) == c["expected"]["fields"]);
        CHECK(validationJson(validateMonster(fields)) == c["expected"]["validation"]);
        ++checked;
    }
    CHECK(checked >= 6);
}

TEST_CASE("a monster template spawns into the character the phone app spawns", "[parity][monster][req-PARITY-010]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "monster-spawn") continue;
        const std::string id = c["id"].get<std::string>();
        INFO(id);
        const OrderedJson monster = OrderedJson::parse(c["input"]["template"].dump());
        const CharacterDocument spawned = spawnMonster(monster, &srdItems(), "m");
        nlohmann::json after = nlohmann::json::parse(spawned.serialize())["entity"];
        after.erase("actionCards");
        after.erase("id");
        const nlohmann::json diff = nlohmann::json::diff(c["expected"]["entity"], after);
        INFO("differences (expected -> native): " << diff.dump(1).substr(0, 5000));
        CHECK(diff.empty());
        ++checked;
    }
    CHECK(checked >= 25);
}

TEST_CASE("standalone subrace drafts compile and validate as the phone app does", "[parity][homebrew][subrace][req-PARITY-008]") {
    const auto cases = testsupport::readJsonFixture("parity/cases.json");
    int checked = 0;
    for (const auto& c : cases["cases"]) {
        if (c["kind"] != "homebrew-subrace") continue;
        INFO(c["id"].get<std::string>());
        const OrderedJson draft = OrderedJson::parse(c["input"]["draft"].dump());
        const OrderedJson fields = compileSubraceFields(draft, c["input"]["parentId"].get<std::string>());
        INFO("field differences: " << nlohmann::json::diff(c["expected"]["fields"], plain(fields)).dump(1).substr(0, 4000));
        CHECK(plain(fields) == c["expected"]["fields"]);
        CHECK(validationJson(validateRace(fields)) == c["expected"]["validation"]);
        ++checked;
    }
    CHECK(checked >= 3);
}

#include "core/ruleset/dnd5e/rules/Choices.h"
#include "core/ruleset/dnd5e/rules/Rest.h"
#include "core/ruleset/dnd5e/rules/Sheet.h"
#include "core/ruleset/dnd5e/rules/Simulate.h"
#include "core/ruleset/dnd5e/rules/Overrides.h"

// Free Edit / DM Override (G02): native already read characterOverrides/dmOverrides for ability scores; this extends it to
// AC, saves, speed, initiative and passive Perception — exactly mobile's own FreeEditModal's stat list, no more.
TEST_CASE("character and DM overrides apply to every stat Free Edit offers, DM beating character on conflict", "[overrides][req-G02]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    const NativeDerived before = recomputeDerived(doc, &srdItems());

    SECTION("a 'set' override on AC replaces the computed value") {
        applyCharacterOverride(doc, testsupport::ids(), {"ac", "set", 25, "Shield of Faith (forgot to remove)"}, &srdItems());
        const NativeDerived after = recomputeDerived(doc, &srdItems());
        CHECK(after.derived.value("ac", -1) == 25);
    }
    SECTION("an 'add' override on a save stacks onto the computed value") {
        const int baseSave = before.derived["savingThrows"].value("wis", -999);
        applyCharacterOverride(doc, testsupport::ids(), {"savingThrows.wis", "add", 3, "Guidance, forgot to end it"}, &srdItems());
        const NativeDerived after = recomputeDerived(doc, &srdItems());
        CHECK(after.derived["savingThrows"].value("wis", -999) == baseSave + 3);
    }
    SECTION("speed, initiative and passive Perception are all overridable") {
        applyCharacterOverride(doc, testsupport::ids(), {"speed", "set", 0, "Restrained"}, &srdItems());
        applyCharacterOverride(doc, testsupport::ids(), {"initiative", "add", -5, "Surprised"}, &srdItems());
        applyCharacterOverride(doc, testsupport::ids(), {"passivePerception", "set", 99, "Truesight everything"}, &srdItems());
        const NativeDerived after = recomputeDerived(doc, &srdItems());
        CHECK(after.derived.value("speed", -1) == 0);
        CHECK(after.derived.value("initiative", -999) == before.derived.value("initiative", -999) - 5);
        CHECK(after.derived.value("passivePerception", -1) == 99);
    }
    SECTION("a DM override on the same stat beats an active character override") {
        applyCharacterOverride(doc, testsupport::ids(), {"ac", "set", 10, "Player's own edit"}, &srdItems());
        applyDmOverride(doc, testsupport::ids(), {"ac", "set", 30, "DM ruling"}, &srdItems());
        const NativeDerived after = recomputeDerived(doc, &srdItems());
        CHECK(after.derived.value("ac", -1) == 30);
    }
    SECTION("cancelling an override reverts to the computed value") {
        applyCharacterOverride(doc, testsupport::ids(), {"ac", "set", 1, "Oops"}, &srdItems());
        REQUIRE(recomputeDerived(doc, &srdItems()).derived.value("ac", -1) == 1);
        const auto active = activeCharacterOverrides(doc.entity());
        REQUIRE(active.size() == 1);
        REQUIRE(cancelCharacterOverride(doc, active[0].value("id", std::string()), &srdItems()));
        const NativeDerived after = recomputeDerived(doc, &srdItems());
        CHECK(after.derived.value("ac", -1) == before.derived.value("ac", -1));
        CHECK(activeCharacterOverrides(doc.entity()).empty());
    }
    SECTION("a new override on the same stat deactivates the old one instead of stacking") {
        applyCharacterOverride(doc, testsupport::ids(), {"ac", "set", 11, "First"}, &srdItems());
        applyCharacterOverride(doc, testsupport::ids(), {"ac", "set", 22, "Second"}, &srdItems());
        CHECK(recomputeDerived(doc, &srdItems()).derived.value("ac", -1) == 22);
        REQUIRE(activeCharacterOverrides(doc.entity()).size() == 1);
    }
    SECTION("an override of a stat Free Edit doesn't offer is reported, not silently applied") {
        applyCharacterOverride(doc, testsupport::ids(), {"athletics", "set", 99, "A skill override, which mobile's Free Edit doesn't offer either"},
                               &srdItems());
        const NativeDerived after = recomputeDerived(doc, &srdItems());
        bool reported = false;
        for (const auto& u : after.unsupported) reported = reported || u.find("athletics") != std::string::npos;
        CHECK(reported);
    }
}

// simulate() (G04): a before/after on a copy must match calling recomputeDerived directly on the same mutation applied to a
// real, separate copy — the whole point is that a preview can never silently disagree with what actually happens.
TEST_CASE("simulate's before/after matches recomputeDerived run directly on the mutated copy", "[simulate][req-G04]") {
    const CharacterDocument fighter = loadCharacter("synthetic/choices-5e-fighter-L1.json");

    const SimulationResult result = simulate(fighter, &srdItems(), [&](CharacterDocument& doc) { applyDamage(doc, 7, "", &srdItems()); });

    CharacterDocument mutatedDirectly = fighter;
    applyDamage(mutatedDirectly, 7, "", &srdItems());
    const NativeDerived directDerived = recomputeDerived(mutatedDirectly, &srdItems());

    CHECK(result.before.derived == recomputeDerived(fighter, &srdItems()).derived);   // untouched original, recomputed fresh
    CHECK(result.after.derived == directDerived.derived);
    CHECK(result.afterDocument.entity()["resources"]["hp"]["current"] == mutatedDirectly.entity()["resources"]["hp"]["current"]);
    // the live document passed in is never mutated by a preview
    CHECK(fighter.entity()["resources"]["hp"]["current"] == 12);

    const auto rows = buildRestPreviewRows(result);
    bool sawHp = false;
    for (const auto& row : rows) sawHp = sawHp || row.label == "Hit points";
    CHECK(sawHp);
}

// resolveEquipmentChoice (equip preview specifically): AC changes show up as a before/after row.
TEST_CASE("buildEquipmentPreviewRows reports an AC change from equipping armor", "[simulate][req-G04]") {
    CharacterDocument doc = loadCharacter("synthetic/choices-5e-fighter-L1.json");
    // give the fighter a carried shield to equip, mirroring the equipment fixture's own instance shape
    doc.entity()["inventory"]["carried"].push_back(
        OrderedJson{{"id", "test-shield-1"}, {"itemId", "shield"}, {"quantity", 1}, {"attuned", false}, {"features", OrderedJson::array()}});

    const SimulationResult result =
        simulate(doc, &srdItems(), [&](CharacterDocument& d) { equipItem(d, testsupport::ids(), "shield", "test-shield-1", &srdItems()); });
    const auto rows = buildEquipmentPreviewRows(result, &srdItems());
    bool sawAc = false;
    for (const auto& row : rows) sawAc = sawAc || row.label == "Armor Class";
    CHECK(sawAc);
    CHECK(doc.entity()["inventory"]["equipped"].empty());   // the preview never touched the real document
}

// replaceSpellChoiceSelection (G06)
TEST_CASE("replaceSpellChoiceSelection swaps the entitlement and the choice's own selections entry", "[choices][spells][req-G06]") {
    CharacterDocument wizard = loadCharacter("characters/TEST-Wizard-5.json");
    OrderedJson& entity = wizard.entity();

    // set up a resolved spell choice the way applySpellChoice would have left it
    OrderedJson choice = OrderedJson::object();
    choice["id"] = "test_spell_choice";
    choice["definition"] = OrderedJson{{"kind", "spell"}};
    choice["resolved"] = true;
    choice["selections"] = OrderedJson::array({"magic_missile"});
    choice["sourceKind"] = "class";
    choice["sourceId"] = "wizard";
    if (!entity.contains("choices") || !entity["choices"].is_array()) entity["choices"] = OrderedJson::array();
    entity["choices"].push_back(choice);
    entity["entitlements"].push_back(
        OrderedJson{{"kind", "spell_access"}, {"key", "magic_missile"}, {"sourceKind", "class"}, {"sourceId", "wizard"}, {"choiceId", "test_spell_choice"}});

    const ChoiceResult result = replaceSpellChoiceSelection(wizard, "test_spell_choice", "magic_missile", "burning_hands", srdItems());
    REQUIRE(result.done);

    const OrderedJson* found = nullptr;
    for (const auto& c : wizard.entity()["choices"]) {
        if (c.value("id", std::string()) == "test_spell_choice") {
            found = &c;
            break;
        }
    }
    REQUIRE(found != nullptr);
    CHECK((*found)["selections"] == OrderedJson::array({"burning_hands"}));

    bool hasOldEntitlement = false, hasNewEntitlement = false;
    for (const auto& e : wizard.entity()["entitlements"]) {
        if (e.value("key", std::string()) == "magic_missile" && e.value("choiceId", std::string()) == "test_spell_choice") hasOldEntitlement = true;
        if (e.value("key", std::string()) == "burning_hands" && e.value("choiceId", std::string()) == "test_spell_choice") hasNewEntitlement = true;
    }
    CHECK_FALSE(hasOldEntitlement);
    CHECK(hasNewEntitlement);

    // refuses a replacement spell the character already knows some other way
    CharacterDocument doc2 = loadCharacter("characters/TEST-Wizard-5.json");
    OrderedJson& e2 = doc2.entity();
    if (!e2.contains("choices") || !e2["choices"].is_array()) e2["choices"] = OrderedJson::array();
    e2["choices"].push_back(OrderedJson{{"id", "test_spell_choice_2"},
                                        {"definition", OrderedJson{{"kind", "spell"}}},
                                        {"resolved", true},
                                        {"selections", OrderedJson::array({"magic_missile"})}});
    e2["spellcasting"]["known"].push_back("fireball");
    const ChoiceResult refused = replaceSpellChoiceSelection(doc2, "test_spell_choice_2", "magic_missile", "fireball", srdItems());
    CHECK_FALSE(refused.done);
}
