// A record that came with a pack, opened in its builder, and a homebrew copy of an official one: what the person changes changes, the rest stays
// as the pack has it (found 2026-12-27; the phone app's src/__tests__/builderEdits.test.tsx).
#include "ui/ContentService.h"
#include "ui/HomebrewViewModel.h"
#include "ui/tests/UiSupport.h"

#include "core/io/JsonMembers.h"
#include "core/storage/HomebrewLibrary.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QJsonDocument>

#include <algorithm>
#include <fstream>
#include <map>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>

using apptest::library;

using namespace grimoire;

namespace {

void clearLibrary() {
    for (const auto& r : library().list()) library().remove(r.type, r.id);
}

// What a record says: no draft of the builder's nor mark of the pack, nothing for what is empty or off, lists of choices in any order.
nlohmann::json content(const nlohmann::json& x) {
    if (!x.is_structured()) return x;
    nlohmann::json out = x.is_array() ? nlohmann::json::array() : nlohmann::json::object();
    for (const auto& [key, value] : x.items()) {
        const nlohmann::json said = content(value);
        if (x.is_array()) out.push_back(said);
        else if (key != "homebrewDraft" && key != "srd" && key != "provenance" && !said.is_null() && said != false && !(said.is_structured() && said.empty()))
            out[key] = said;
    }
    if (out.contains("pendingChoices"))
        std::sort(out["pendingChoices"].begin(), out["pendingChoices"].end(), [](const auto& a, const auto& b) { return a["id"] < b["id"]; });
    return out;
}

// how a builder writes the same thing differently
nlohmann::json written(const std::string& type, const nlohmann::json& record) {
    nlohmann::json out = content(record);
    const auto byDefault = [&](const char* key, const char* value) {
        if (!out.contains(key)) out[key] = value;
    };
    if (type == "class") {
        byDefault("spellcastingStyle", "full");
        byDefault("spellPreparationPolicy", "known");
    } else if (type == "subclass") {   // a level is one row
        std::map<std::string, std::vector<std::string>> rows;
        for (const auto& entry : out["entries"])
            for (const char* key : {"grants", "choices"})
                if (entry.contains(key))
                    for (const auto& given : entry[key]) rows[entry["level"].dump()].push_back(given.dump());
        for (auto& [level, given] : rows) std::sort(given.begin(), given.end());
        out["entries"] = rows;
    } else if (type == "feat" || type == "feature") {   // the source book is its origin, its text is one
        out.erase("origin");
        out["feature"]["description"] = out["description"];
    } else if (type == "item") {   // named after the item
        for (auto& f : out["features"]) f.erase("name");
    } else if (type == "monster" && out.contains("languages")) {   // a list with commas
        std::string all;
        for (const auto& l : out["languages"]) all += (all.empty() ? "" : ", ") + l.get<std::string>();
        out["languages"] = all;
    }
    return out;
}

struct Official {
    std::string type, ruleset;
    OrderedJson record;
};

// about ten records of each kind of each edition, every species with subspecies, and the subspecies on their own
std::vector<Official> officialRecords() {
    static const std::vector<std::pair<const char*, const char*>> kinds = {
        {"races", "race"},   {"classes", "class"}, {"subclasses", "subclass"}, {"backgrounds", "background"}, {"feats", "feat"},
        {"spells", "spell"}, {"items", "item"},    {"monsters", "monster"},    {"conditions", "condition"}};
    std::vector<Official> out;
    for (const auto& [file, ruleset] : {std::pair{"grimoire.srd.5.1", "dnd5e-2014"}, std::pair{"grimoire.srd.5.2.1", "dnd5e-2024"}}) {
        std::ifstream in((QCoreApplication::applicationDirPath() + QStringLiteral("/packs/%1.json").arg(file)).toStdString(), std::ios::binary);
        REQUIRE(in);
        const OrderedJson pack = OrderedJson::parse(in);
        for (const auto& [key, type] : kinds) {
            const OrderedJson& all = pack["homebrew"][key];
            const size_t step = (all.size() + 9) / 10;
            for (size_t i = 0; i < all.size(); ++i) {
                const OrderedJson& subraces = arrayOrEmpty(all[i], "subraces");
                if (i % step == 0 || !subraces.empty()) out.push_back({type, ruleset, all[i]});
                for (const auto& sr : subraces) out.push_back({"subrace", ruleset, sr});
            }
        }
    }
    return out;
}

const OrderedJson& kReefBlade() {
    static const OrderedJson item = OrderedJson::parse(R"json({"id":"reef_blade","name":"Reef Blade","weight":3,"cost":"900 gp",
        "properties":["magic item","magic weapon","rare","requires attunement","martial","melee","finesse","versatile (1d10)"],
        "origin":{"name":"Tide Book","link":"https://example.org/reef-blade"},
        "features":[
          {"id":"reef_blade_desc","name":"Reef Blade","description":"It hums near water.","source":{"kind":"item","refId":"reef_blade"},"level":null,
           "effects":[{"type":"grant_resistance","target":"cold","operation":"resistance","value":null,"condition":null}],
           "actions":[],"choices":[],"passive":true},
          {"id":"reef_blade_attack","name":"Reef Blade","description":"A sword of coral.","source":{"kind":"item","refId":"reef_blade"},"level":null,
           "effects":[],"actions":[],"choices":[],"passive":false,
           "activation":{"actionType":"action","resourceCost":null,"range":"20/60 feet","target":"single","requiresSave":null},
           "abilityEffects":[{"type":"damage","dice":"1d8","damageType":"slashing"}]}]})json");
    return item;
}

}   // namespace

TEST_CASE("a record renamed twice in its builder keeps everything else", "[ui][homebrew][edits]") {
    HomebrewViewModel vm;
    std::vector<Official> records = officialRecords();
    records.push_back({"feature", "", OrderedJson::parse(R"({"id":"tide_sense","name":"Tide Sense","description":"You feel the tide.","source":"Tide Book",
        "feature":{"id":"feat_tide_sense","name":"Tide Sense","description":"You feel the tide.","source":{"kind":"feat","refId":"tide_sense"},"level":null,
        "effects":[{"type":"grant_resistance","target":"cold","operation":"resistance","value":null,"condition":null}],
        "actions":[],"choices":[],"passive":true}})")});
    for (const auto& [type, ruleset, record] : records) {
        clearLibrary();
        library().save(type, record);
        const std::string id = record["id"].get<std::string>(), name = record["name"].get<std::string>();
        for (const std::string& renamed : {name + " X", name + " XX"}) {
            QVariantMap draft = vm.draftFor(QString::fromStdString(type), QString::fromStdString(id));
            draft["name"] = QString::fromStdString(renamed);
            const QVariantMap saved = vm.save(QString::fromStdString(type), draft, QString::fromStdString(id));
            INFO(type << " " << id << " as " << renamed << ": " << saved.value("errors").toStringList().join(" ").toStdString());
            REQUIRE(saved.value("ok").toBool());
            nlohmann::json expected = record;
            expected["name"] = renamed;
            const auto is = written(type, library().load(type, id)->json), should = written(type, expected);
            INFO(nlohmann::json::diff(should, is).dump(1).substr(0, 1500));
            CHECK((is == should));
        }
    }
    clearLibrary();
}

TEST_CASE("a homebrew copy has everything the official record has, under ids of its own", "[ui][homebrew][edits][req-PLAN-P5]") {
    HomebrewViewModel vm;
    for (const auto& [type, ruleset, record] : officialRecords()) {
        clearLibrary();
        const std::string id = record["id"].get<std::string>();
        QVariantMap draft = vm.draftFromOfficial(QString::fromStdString(type), QString::fromStdString(ruleset), QString::fromStdString(id));
        INFO(type << " " << id);
        CHECK(draft.value("name").toString().toStdString() == record["name"].get<std::string>());
        draft["name"] = QStringLiteral("Tidewalker");
        const QVariantMap saved = vm.save(QString::fromStdString(type), draft, QString());
        INFO(saved.value("errors").toStringList().join(" ").toStdString());
        REQUIRE(saved.value("ok").toBool());
        const std::string copyId = saved.value("id").toString().toStdString();
        CHECK(copyId != id);
        std::string text = nlohmann::json(library().load(type, copyId)->json).dump();
        // nothing of the copy is called after the original's id any more, nor said to be the pack's
        for (const char* key : {"id", "refId", "resourceId", "parentId"}) {
            const std::string own = std::string("\"") + key + "\":\"" + id;
            CHECK(text.find(own + "\"") == std::string::npos);
            CHECK(text.find(own + "_") == std::string::npos);
        }
        for (const char* mark : {"\"srd\"", "\"provenance\""}) CHECK(text.find(mark) == std::string::npos);
        // and with the ids of the original it is the original
        for (size_t at = text.find(copyId); at != std::string::npos; at = text.find(copyId, at + id.size())) text.replace(at, copyId.size(), id);
        nlohmann::json expected = record;
        expected["name"] = "Tidewalker";
        if (type == "class" && record.contains("spellcastingAbility"))
            expected["spellListSource"] = {{"kind", "class"}, {"classId", id}};   // a copied caster still casts the original's spells
        const auto is = written(type, nlohmann::json::parse(text)), should = written(type, expected);
        INFO(nlohmann::json::diff(should, is).dump(1).substr(0, 1500));
        CHECK((is == should));
    }
    clearLibrary();
}

TEST_CASE("a record of the builder's own, edited into any other, is what the builder makes for that other", "[ui][homebrew][edits]") {
    std::ifstream in(std::string(GRIMOIRE_FIXTURES_DIR) + "/parity/cases.json", std::ios::binary);
    const nlohmann::json cases = nlohmann::json::parse(in);
    HomebrewViewModel vm;
    for (const std::string type : {"race", "subrace", "background"}) {
        std::vector<QVariantMap> drafts;
        for (const auto& c : cases["cases"]) {
            if (c["kind"] != "homebrew-" + type || c["id"] == "homebrew/" + type + "/no-name") continue;
            nlohmann::json draft = c["input"]["draft"];
            if (c["input"].contains("parentId")) draft["parentId"] = c["input"]["parentId"];
            drafts.push_back(QJsonDocument::fromJson(QByteArray::fromStdString(draft.dump())).toVariant().toMap());
        }
        REQUIRE(drafts.size() >= 3);
        const QString kind = QString::fromStdString(type);
        for (const auto& from : drafts) {
            for (const auto& to : drafts) {
                clearLibrary();
                INFO(type << " " << from["name"].toString().toStdString() << " into " << to["name"].toString().toStdString());
                const QString id = vm.save(kind, from, QString()).value("id").toString();
                REQUIRE(!id.isEmpty());
                REQUIRE(vm.save(kind, to, id).value("errors").toStringList().join(" ").toStdString() == "");
                const nlohmann::json edited = library().load(type, id.toStdString())->json;
                library().save(type, OrderedJson{{"id", id.toStdString()}, {"name", "x"}});   // a bare record: `to` as if it were new
                REQUIRE(vm.save(kind, to, id).value("ok").toBool());
                const nlohmann::json made = library().load(type, id.toStdString())->json;
                INFO(nlohmann::json::diff(made, edited).dump(1).substr(0, 1500));
                CHECK((edited == made));
            }
        }
    }
    clearLibrary();
}

TEST_CASE("a species from a pack: a new score takes the place of its own, a new trait joins the ones it has", "[ui][homebrew][edits]") {
    clearLibrary();
    HomebrewViewModel vm;
    const auto records = officialRecords();
    const auto elf = std::find_if(records.begin(), records.end(), [](const Official& r) { return r.type == "race" && r.record["id"] == "elf"; });
    REQUIRE(elf != records.end());
    library().save("race", elf->record);
    QVariantMap draft = vm.draftFor(QStringLiteral("race"), QStringLiteral("elf"));
    // the form says what it keeps, and makes nothing up for what the record does not say
    CHECK(draft["keptNames"].toStringList().join(", ") == QStringLiteral("Ability Score Increase, Darkvision, Fey Ancestry, Keen Senses, Trance"));
    CHECK(draft["keptSubraces"].toStringList() == QStringList{QStringLiteral("High Elf")});
    CHECK(draft["size"].toString().isEmpty());
    CHECK(draft["speed"].toString().isEmpty());
    draft["abiBonuses"] = QVariantMap{{"con", "3"}};
    draft["traits"] = QVariantList{vm.blankTrait(QStringLiteral("Sea Legs"))};
    REQUIRE(vm.save(QStringLiteral("race"), draft, QStringLiteral("elf")).value("ok").toBool());

    const OrderedJson saved = library().load("race", "elf")->json;
    std::vector<std::string> names;
    for (const auto& f : saved["features"]) names.push_back(f["name"].get<std::string>());
    CHECK(names == std::vector<std::string>{"Ability Score Increase", "Darkvision", "Fey Ancestry", "Keen Senses", "Trance", "Sea Legs"});
    const OrderedJson& scores = saved["features"][0]["effects"];
    REQUIRE(scores.size() == 1);
    CHECK(scores[0]["target"] == "con");
    CHECK(scores[0]["value"] == 3);
    CHECK(vm.draftFor(QStringLiteral("race"), QStringLiteral("elf"))["keptNames"].toStringList().size() == 4);   // the scores are the form's own now
    clearLibrary();
}

TEST_CASE("an item from a pack: a new text and rarity stay one text, and the attack stays one attack", "[ui][homebrew][edits]") {
    clearLibrary();
    HomebrewViewModel vm;
    library().save("item", kReefBlade());
    QVariantMap draft = vm.draftFor(QStringLiteral("item"), QStringLiteral("reef_blade"));
    CHECK(draft.value("category").toString() == QStringLiteral("weapon"));
    CHECK(draft.value("rarity").toString() == QStringLiteral("rare"));
    CHECK(draft.value("trait").toMap().value("mechanicsSummary").toString() == QStringLiteral("Mechanics kept: Resist cold"));
    const auto effects = vm.preview(QStringLiteral("item"), draft, QStringLiteral("reef_blade")).value("effects").toStringList();
    CHECK(effects.join(" ").contains(QStringLiteral("cold")));   // the preview shows what is kept too
    draft["description"] = QStringLiteral("It sings near water.");
    draft["rarity"] = QStringLiteral("very rare");
    REQUIRE(vm.save(QStringLiteral("item"), draft, QStringLiteral("reef_blade")).value("ok").toBool());

    nlohmann::json expected = kReefBlade();
    expected["features"][0]["description"] = "It sings near water.";
    expected["properties"] = {"magic item", "magic weapon", "requires attunement", "martial", "melee", "finesse", "versatile (1d10)", "very rare"};
    const nlohmann::json saved = library().load("item", "reef_blade")->json;
    INFO(nlohmann::json::diff(expected, saved).dump(1));
    CHECK((saved == expected));
    clearLibrary();
}

TEST_CASE("a record from a pack with a damaged part can still be opened and saved in its builder", "[ui][homebrew][edits]") {
    clearLibrary();
    HomebrewViewModel vm;
    library().save("race", OrderedJson::parse(R"({"id":"merfolk","name":"Merfolk","features":[],"languages":[7,"Common",{}]})"));
    CHECK(vm.draftFor(QStringLiteral("race"), QStringLiteral("merfolk")).value("languages").toString() == QStringLiteral("Common"));
    for (const char* type : {"feat", "feature"}) {
        library().save(type, OrderedJson::parse(R"({"id":"sea_legs","name":"Sea Legs","description":"Steady on deck.","feature":"x"})"));
        const QString kind = QString::fromLatin1(type), id = QStringLiteral("sea_legs");
        CHECK(vm.save(kind, vm.draftFor(kind, id), id).value("ok").toBool());
    }
    clearLibrary();
}
