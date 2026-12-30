// A character carries its own copy of what its class and species gave it, so correcting the rules does not reach the ones made before. This is what they
// get when they are opened (the phone app's olderCharacter.test.ts), and what counts as a note about the program in a rules text.
#include "tests/TestSupport.h"
#include "core/io/JsonMembers.h"
#include "core/ruleset/dnd5e/homebrew/Preview.h"
#include "core/ruleset/dnd5e/rules/EffectPipeline.h"
#include "core/ruleset/dnd5e/rules/Leveling.h"
#include "core/ruleset/dnd5e/rules/OlderCharacter.h"
#include "core/ruleset/dnd5e/rules/Rest.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace grimoire;

namespace {

using Names = std::vector<std::string>;

OrderedJson json(const char* text) { return OrderedJson::parse(text); }

OrderedJson trait(const std::string& id, int level, const char* kind, const std::string& from) {
    return OrderedJson{{"id", id},
                       {"name", id},
                       {"description", ""},
                       {"source", OrderedJson{{"kind", kind}, {"refId", from}}},
                       {"level", level ? OrderedJson(level) : OrderedJson(nullptr)},
                       {"effects", OrderedJson::array()},
                       {"passive", true}};
}

OrderedJson teaching(OrderedJson feature, const std::string& spell, int minLevel = 0) {
    OrderedJson effect = json(R"({"type":"grant_spell","target":"","operation":"add","value":null,"spellcastingAbility":"wis"})");
    effect["spellIds"] = OrderedJson::array({spell});
    if (minLevel) effect["minLevel"] = minLevel;
    feature["effects"].push_back(effect);
    return feature;
}

// content no book has: a species with a later trait, one with lineages, a class with a second-class choice, a subclass with spells
ItemCatalog content() {
    ItemCatalog c;
    OrderedJson flare = trait("flare", 3, "race", "lantern_folk");
    flare["activation"] = json(R"({"actionType":"action","resourceCost":{"resourceId":"flare_pool","amount":1}})");
    OrderedJson lantern{{"id", "lantern_folk"}, {"name", "Lantern Folk"}, {"features", OrderedJson::array({trait("glow", 0, "race", "lantern_folk"), flare})}};
    lantern["resources"] = json(R"([{"resourceId":"flare_pool","name":"Flare","maximum":1,"recharge":"long_rest"}])");
    c.setHomebrew("race", lantern);

    OrderedJson reed{{"id", "reed_folk"}, {"name", "Reed Folk"}, {"features", OrderedJson::array()}};
    OrderedJson options = OrderedJson::array();
    for (const auto& [id, spell] : std::vector<std::pair<std::string, std::string>>{{"marsh", "fog_cloud"}, {"river", "jump"}}) {
        OrderedJson option{{"id", id}, {"name", id}, {"feature", trait("reed_" + id, 0, "race", "reed_folk")}};
        option["features"] = OrderedJson::array({teaching(trait("reed_" + id + "_" + spell, 3, "race", "reed_folk"), spell, 3)});
        options.push_back(option);
    }
    reed["ancestryChoice"] = OrderedJson{{"prompt", "Which?"}, {"options", options}};
    c.setHomebrew("race", reed);

    c.setHomebrew("class", json(R"({"id":"minstrel","name":"Minstrel","hitDie":8,"features":[],"multiclassProficiencies":{"armor":["light","medium"],
        "choices":[{"id":"minstrel_second","prompt":"Choose a skill.","kind":"skill","count":1,"pool":"all","grants":[],"required":true,"resolved":false}]},
        "rawProgression":{"classId":"minstrel","entries":[{"level":1,"choices":[],"grants":[{"kind":"resource","value":
        {"resourceId":"song_pool","name":"Songs","maximum":1,"recharge":"long_rest","perAbilityModifier":"cha"}}]}]}})"));
    c.setHomebrew("class", json(R"({"id":"guard","name":"Guard","hitDie":8,"features":[]})"));

    OrderedJson coast = teaching(trait("coast", 3, "subclass", "grove"), "misty_step");
    OrderedJson land = json(R"({"id":"grove_land","prompt":"Land","kind":"feature_pool","count":1,"grants":[],"required":true,"resolved":false})");
    land["pool"] = OrderedJson::array({OrderedJson{{"id", "coast"}, {"label", "Coast"}, {"value", coast}}});
    const OrderedJson skill =
        json(R"({"id":"grove_skill","prompt":"Skill","kind":"skill","count":1,"pool":"all","grants":[],"required":true,"resolved":false})");
    const OrderedJson cantrip =
        json(R"({"id":"grove_cantrip","prompt":"Any list.","kind":"spell","count":1,"pool":"all","grants":[],"resolved":false,"spellFilter":{"lists":"any"}})");
    OrderedJson list = trait("grove_list", 1, "subclass", "grove");
    list["effects"].push_back(json(R"({"type":"stat_modifier","target":"spell_list:guard","operation":"add","value":["jump"]})"));
    const auto feature = [](const OrderedJson& f) { return OrderedJson{{"kind", "feature"}, {"value", f}}; };
    OrderedJson entries = OrderedJson::array();
    entries.push_back(
        OrderedJson{{"level", 1},
                    {"choices", OrderedJson::array()},
                    {"grants", OrderedJson::array({json(R"({"kind":"known_spells","value":{"spellIds":["bless","jump"],"cantripIds":["light"]}})"),
                                                   feature(list), feature(trait("grove_walk", 1, "subclass", "grove"))})}});
    entries.push_back(OrderedJson{{"level", 3}, {"choices", OrderedJson::array({land, skill, cantrip})}, {"grants", OrderedJson::array()}});
    entries.push_back(json(R"({"level":5,"choices":[],"grants":[{"kind":"known_spells","value":{"spellIds":["fly"]}}]})"));
    c.setHomebrew("subclass", OrderedJson{{"id", "grove"}, {"name", "Grove"}, {"classId", "guard"}, {"entries", entries}});
    return c;
}

CharacterDocument character(const std::string& raceId, const char* classes, OrderedJson features = OrderedJson::array()) {
    OrderedJson envelope = scratchCharacter();
    OrderedJson& e = envelope["entity"];
    e["id"] = "old";
    e["stats"]["cha"] = 18;
    e["identity"]["raceId"] = raceId.empty() ? OrderedJson(nullptr) : OrderedJson(raceId);
    e["identity"]["classes"] = json(classes);
    e["identity"]["classId"] = "guard";
    e["identity"]["level"] = 4;
    e["features"] = std::move(features);
    auto parsed = CharacterDocument::parse(envelope.dump());
    REQUIRE(parsed.ok());
    return *parsed.document;
}

// a song pool that was a fixed 3, a first class that is not the one asking, and the first trait of its species
CharacterDocument older() {
    CharacterDocument doc = character("lantern_folk", R"([{"classId":"guard","subclassId":null,"level":3},{"classId":"minstrel","subclassId":null,"level":1}])",
                                      OrderedJson::array({trait("glow", 0, "race", "lantern_folk")}));
    doc.entity()["resources"]["custom"] =
        json(R"j([{"id":"song_pool","name":"Songs (scales with Charisma modifier)","current":2,"maximum":3,"recharge":"long_rest"}])j");
    return doc;
}

CharacterDocument caster() {
    CharacterDocument doc = character("", R"([{"classId":"guard","subclassId":"grove","level":3}])");
    doc.entity()["spellcasting"] = json(R"({"ability":"wis","slots":{},"cantrips":[],"known":[],"prepared":[],"concentrating":null})");
    return doc;
}

Names features(const CharacterDocument& doc) {
    Names out;
    for (const auto& f : doc.entity()["features"]) out.push_back(textMember(f, "id"));
    return out;
}

Names spells(const CharacterDocument& doc) {
    Names out;
    for (const auto& e : arrayOrEmpty(doc.entity(), "entitlements"))
        if (textMember(e, "kind") == "spell_access" || textMember(e, "kind") == "cantrip_access")
            out.push_back(textMember(e, "key") + " " + textMember(e, "sourceKind"));
    return out;
}

Names questions(const CharacterDocument& doc) {
    Names out;
    for (const auto& c : arrayOrEmpty(doc.entity(), "choices"))
        out.push_back(textMember(c["definition"], "id") + " " + textMember(c["definition"], "forClassId"));
    return out;
}

CharacterDocument corrected(CharacterDocument doc, const ItemCatalog& catalog) {
    CHECK(correctOlderCharacter(doc.entity(), catalog));
    CHECK_FALSE(correctOlderCharacter(doc.entity(), catalog));   // a second time changes nothing
    return doc;
}

}   // namespace

TEST_CASE("an older character's count gets its formula, and what was spent stays spent", "[older-character]") {
    const ItemCatalog now = content();
    CharacterDocument doc = corrected(older(), now);
    reconcileEntity(doc, &now);
    const OrderedJson& song = doc.entity()["resources"]["custom"][0];
    CHECK(textMember(song, "name") == "Songs");
    CHECK(intMember(song, "maximum") == 4);
    CHECK(intMember(song, "current") == 3);
}

TEST_CASE("an older character's second class asks what it never asked and gives what it left out", "[older-character]") {
    const ItemCatalog now = content();
    const CharacterDocument doc = corrected(older(), now);
    CHECK(questions(doc) == Names{"minstrel_second minstrel"});
    bool medium = false;
    for (const auto& e : doc.entity()["entitlements"]) medium = medium || (textMember(e, "kind") == "armor_proficiency" && textMember(e, "key") == "medium");
    CHECK(medium);
    CharacterDocument first = character("", R"([{"classId":"minstrel","subclassId":null,"level":4}])");
    (void)correctOlderCharacter(first.entity(), now);
    CHECK(questions(first).empty());   // a first class is not asked
}

TEST_CASE("an older character's species gives the trait of a later level, unless the player took it off", "[older-character]") {
    const ItemCatalog now = content();
    CharacterDocument doc = corrected(older(), now);
    CHECK(features(doc) == Names{"glow", "flare"});
    const OrderedJson& pools = doc.entity()["resources"]["custom"];
    REQUIRE(pools.size() == 2);
    CHECK(textMember(pools[1], "id") == "flare_pool");
    CHECK(textMember(pools[1], "sourceKind") == "race");
    removeFeature(doc.entity(), "flare");
    (void)correctOlderCharacter(doc.entity(), now);
    CHECK(features(doc) == Names{"glow"});
}

TEST_CASE("a species with lineages keeps the spells of the chosen one only", "[older-character]") {
    const ItemCatalog now = content();
    const auto before = [&](const std::string& chosen) {   // every lineage's spell was given to everyone
        OrderedJson held = OrderedJson::array(), owned = OrderedJson::array();
        const OrderedJson options = (*now.findRecord("race", "reed_folk"))["ancestryChoice"]["options"];
        for (const auto& o : options)
            if (textMember(o, "id") == chosen) held.push_back(o["feature"]);
        for (const auto& o : options) held.push_back(o["features"][0]);
        for (const char* key : {"fog_cloud", "jump"})
            owned.push_back(OrderedJson{{"kind", "spell_access"}, {"key", key}, {"sourceKind", "race"}, {"sourceId", "reed_folk"}, {"minLevel", 3}});
        CharacterDocument doc = character("reed_folk", "[]", held);
        doc.entity()["identity"]["classId"] = nullptr;
        doc.entity()["entitlements"] = owned;
        return doc;
    };
    const CharacterDocument river = corrected(before("river"), now);
    CHECK(features(river) == Names{"reed_river", "reed_river_jump"});
    CHECK(spells(river) == Names{"jump race"});
    CharacterDocument unknown = before("");
    CHECK_FALSE(correctOlderCharacter(unknown.entity(), now));   // it is not known which one was chosen: nothing is taken
    CharacterDocument none = before("river");
    none.entity()["features"] = OrderedJson::array({none.entity()["features"][0]});
    none.entity()["entitlements"] = OrderedJson::array();
    CHECK(spells(corrected(none, now)) == Names{"jump race"});
}

TEST_CASE("an older character's subclass gives its spells, its list and the choices that bring spells", "[older-character]") {
    const ItemCatalog now = content();
    CharacterDocument doc = corrected(caster(), now);
    CHECK(spells(doc) == Names{"light subclass", "bless subclass", "jump subclass"});   // not the one of level 5
    CHECK(features(doc) == Names{"grove_list"});   // a trait that does more than bring spells is not given
    CHECK(questions(doc) == Names{"grove_land guard", "grove_cantrip guard"});

    reconcileEntity(doc, &now);
    REQUIRE(forgetSpell(doc.entity(), "bless", &now));   // what the player took off stays off
    removeFeature(doc.entity(), "grove_list");
    (void)correctOlderCharacter(doc.entity(), now);
    CHECK(spells(doc) == Names{"light subclass", "jump subclass"});
    CHECK(features(doc).empty());

    CharacterDocument named = caster();   // a level-up gave them in the name of the class
    named.entity()["entitlements"] = json(R"([{"kind":"spell_access","key":"bless","sourceKind":"class","sourceId":"guard"}])");
    CHECK(spells(corrected(named, now)) == Names{"bless class", "light subclass", "jump subclass"});
}

TEST_CASE("a spell still to be picked is asked for as today", "[older-character]") {
    const ItemCatalog now = content();
    CharacterDocument doc = corrected(caster(), now);
    OrderedJson& asked = doc.entity()["choices"][1]["definition"];
    asked["prompt"] = "The guard's list.";
    asked.erase("spellFilter");
    CHECK(correctOlderCharacter(doc.entity(), now));
    CHECK(textMember(doc.entity()["choices"][1]["definition"], "prompt") == "Any list.");
    CHECK(textMember(objectOrEmpty(doc.entity()["choices"][1]["definition"], "spellFilter"), "lists") == "any");
}

TEST_CASE("an item infused before the rule was right does what today's infusion does", "[older-character][infusions]") {
    const auto lenses = [](const char* effect) {
        OrderedJson f = trait("infusion_lenses", 0, "item", "infusion_lenses");
        f["effects"] = OrderedJson::array({json(effect)});
        return f;
    };
    ItemCatalog c;
    OrderedJson pack{{"rules", {{"infusions", {{"records", OrderedJson::array()}}}}}};
    pack["rules"]["infusions"]["records"].push_back(
        OrderedJson{{"id", "lenses"},
                    {"name", "Lenses"},
                    {"minLevel", 2},
                    {"feature", lenses(R"({"type":"grant_sense","senseType":"darkvision","senseRange":60,"senseExtends":60})")}});
    c.addPack(pack);

    CharacterDocument doc = character("", "[]", OrderedJson::array({trait("glow", 0, "race", "lantern_folk")}));
    doc.entity()["features"][0]["effects"] = json(R"([{"type":"grant_sense","senseType":"darkvision","senseRange":60}])");
    doc.entity()["features"][0]["isActive"] = true;
    doc.entity()["knownInfusionIds"] = {"lenses"};
    doc.entity()["inventory"]["equipped"] = json(R"([{"id":"hat","itemId":"hat","quantity":1,"attuned":false,"infusedWith":"lenses"}])");
    doc.entity()["inventory"]["equipped"][0]["features"] = OrderedJson::array({lenses(R"({"type":"grant_sense","senseType":"darkvision","senseRange":60})")});
    const auto sees = [&](const CharacterDocument& d) { return recomputeDerived(d, &c).derived["senses"][0]["range"].get<int>(); };
    CHECK(sees(doc) == 60);
    CHECK(sees(corrected(doc, c)) == 120);
}

TEST_CASE("an old copy of a trait becomes today's when it is behind", "[older-character]") {
    OrderedJson today = trait("nimble", 2, "class", "guard");
    today["name"] = "Nimble";
    today["description"] = "You are quick.";
    today["effects"] = json(R"([{"type":"stat_modifier","target":"initiative","operation":"add","value":2}])");
    const auto with = [](const OrderedJson& feature, const char* pool = nullptr) {
        ItemCatalog c;
        OrderedJson grants = OrderedJson::array({OrderedJson{{"kind", "feature"}, {"value", feature}}});
        if (pool) grants.push_back(OrderedJson{{"kind", "resource"}, {"value", json(pool)}});
        OrderedJson guard = json(R"({"id":"guard","name":"Guard","hitDie":8,"features":[]})");
        guard["rawProgression"]["entries"] = OrderedJson::array({OrderedJson{{"level", 1}, {"choices", OrderedJson::array()}, {"grants", grants}}});
        c.setHomebrew("class", guard);
        return c;
    };
    const auto held = [](const OrderedJson& more, const char* from = "guard") {
        OrderedJson f = trait("nimble", 2, "class", from);
        f.update(more);
        return character("", R"([{"classId":"guard","subclassId":null,"level":4}])", OrderedJson::array({f}));
    };
    const auto first = [](const CharacterDocument& doc) { return doc.entity()["features"][0]; };

    SECTION("a text that spoke about the program is replaced, and the trait does what it says") {
        const OrderedJson f = first(corrected(held({{"description", "You are quick. No engine hook exists for this, apply it manually."}}), with(today)));
        CHECK(textMember(f, "name") == "Nimble");
        CHECK(textMember(f, "description") == "You are quick.");
        CHECK(f["effects"] == today["effects"]);
        CHECK(intMember(f, "level") == 2);
    }
    SECTION("the player's own words stay") {
        const OrderedJson f = first(corrected(held({{"description", "Quick as a fox."}}), with(today)));
        CHECK(textMember(f, "description") == "Quick as a fox.");
        CHECK(f["effects"] == today["effects"]);
    }
    SECTION("the uses it now costs come with it") {
        OrderedJson costs = today;
        costs["effects"] = OrderedJson::array();
        costs["activation"] = json(R"({"actionType":"action","resourceCost":{"resourceId":"nimble_pool","quantity":1}})");
        const CharacterDocument doc = corrected(held({{"activation", json(R"({"actionType":"action","resourceCost":null})")}}),
                                                with(costs, R"({"resourceId":"nimble_pool","name":"Nimble","maximum":2,"recharge":"long_rest"})"));
        CHECK(first(doc)["activation"] == costs["activation"]);
        const OrderedJson& pools = doc.entity()["resources"]["custom"];
        REQUIRE(pools.size() == 1);
        CHECK(intMember(pools[0], "maximum") == 2);
        CHECK(textMember(pools[0], "sourceId") == "guard");
    }
    SECTION("dice that grow with the level") {
        OrderedJson grows = today;
        grows["effects"] = OrderedJson::array();
        grows["abilityEffects"] = json(R"([{"type":"damage","dice":"1d8","diceByLevel":[{"level":14,"dice":"2d8"}]}])");
        CHECK(first(corrected(held({{"abilityEffects", json(R"([{"type":"damage","dice":"1d8"}])")}}), with(grows)))["abilityEffects"] ==
              grows["abilityEffects"]);
    }
    SECTION("the spell it teaches") {
        OrderedJson teaches = today;
        teaches["effects"] = OrderedJson::array();
        CHECK(spells(corrected(held(OrderedJson::object()), with(teaching(teaches, "jump")))) == Names{"jump class"});
    }
    SECTION("one that is right, or of the same name from elsewhere, is left alone") {
        CharacterDocument right = held({{"effects", today["effects"]}}), other = held(OrderedJson::object(), "scout");
        CHECK_FALSE(correctOlderCharacter(right.entity(), with(today)));
        CHECK_FALSE(correctOlderCharacter(other.entity(), with(today)));
    }
}

TEST_CASE("a rules text speaks to the player, not about the program", "[texts]") {
    for (const char* note :
         {"Add your Wisdom modifier. No formula slot exists for this bonus.", "Not modeled, the engine has no such thing.",
          "Usable twice, tracked here as a single-use pool.", "(The ASI is real. Not applied mechanically.)", "The disadvantage isn't auto-applied."}) {
        INFO(note);
        CHECK(speaksOfTheProgram(note));
    }
    for (const char* rule : {"You automatically succeed. Apply this by hand.", "You convert raw materials into products of the same material.",
                             "It is impossible to track which image is real.", "There is no way to tell."}) {
        INFO(rule);
        CHECK_FALSE(speaksOfTheProgram(rule));
    }
    // every sentence of the shipped packs
    const std::function<void(const OrderedJson&, const std::string&)> read = [&](const OrderedJson& x, const std::string& at) {
        if (x.is_string()) {
            const std::string text = x.get<std::string>();
            if (std::count(text.begin(), text.end(), ' ') < 2 || !speaksOfTheProgram(text)) return;
            FAIL_CHECK(at << ": " << text);
        } else if (x.is_structured()) {
            for (const auto& part : x) read(part, textMember(x, "id").empty() ? at : at + "." + textMember(x, "id"));
        }
    };
    for (const char* file : {"packs/grimoire.srd.5.1.json", "packs/grimoire.srd.5.2.1.json"})
        read(OrderedJson::parse(testsupport::readFixture(file))["homebrew"], file);
}
