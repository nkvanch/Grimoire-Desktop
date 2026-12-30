// The filters of the creation lists (species, subrace, class, subclass, background), on the books' records and on homebrew, and what the cards say about the
// ability scores a thing raises (backlog of 2026-12-28).
#include "ui/CharacterViewModel.h"
#include "ui/tests/AppHarness.h"

using namespace apptest;
using namespace grimoire;

namespace {

// a person's own records, in the library for one test
struct Own {
    std::vector<std::pair<std::string, std::string>> kept;
    explicit Own(const std::vector<std::pair<std::string, const char*>>& records) {
        std::vector<std::pair<std::string, OrderedJson>> all;
        for (const auto& [type, text] : records) all.emplace_back(type, OrderedJson::parse(text));
        for (const auto& [type, record] : all) kept.emplace_back(type, record["id"].get<std::string>());
        library().saveAll(all);
        ContentService::instance().reloadHomebrew();
    }
    ~Own() {
        for (const auto& [type, id] : kept) library().remove(type, id);
        ContentService::instance().reloadHomebrew();
    }
};

const char* const kFixed = R"({"id":"own_fixed","name":"Fixed Folk","size":"Large","languages":[],"features":[
  {"id":"a","name":"Ability Score Increase","effects":[{"type":"stat_modifier","target":"cha","operation":"add","value":2}]},
  {"id":"b","name":"Night Eyes","effects":[{"type":"grant_sense","senseType":"darkvision","senseRange":60}]},
  {"id":"c","name":"Wings","effects":[{"type":"grant_movement","movementType":"fly","value":30}]},
  {"id":"d","name":"Ash Skin","effects":[{"type":"grant_resistance","target":"fire"}]}]})";
const char* const kParent = R"({"id":"own_parent","name":"Parent Folk","size":"Medium","languages":[],"features":[]})";
const char* const kChild = R"({"id":"own_parent_child","name":"Child Folk","parentId":"own_parent","features":[
  {"id":"e","name":"Ability Score Increase","effects":[{"type":"stat_modifier","target":"cha","operation":"add","value":1}]},
  {"id":"f","name":"Spark","effects":[{"type":"grant_spell","target":"spell","operation":"add","cantripIds":["light"]}]}]})";
const char* const kPlain = R"({"id":"own_parent_plain","name":"Plain Folk","parentId":"own_parent","features":[
  {"id":"g","name":"Swimmer","effects":[{"type":"grant_movement","movementType":"swim","value":30}]}]})";
const char* const kChooser = R"({"id":"own_chooser","name":"Chooser Folk","size":"Small","languages":[],"features":[],
  "flexibleAsi":{"prompt":"Choose.","mode":{"kind":"two_and_one"}}})";
const char* const kClass = R"({"id":"own_class","name":"Own Class","hitDie":8,"savingThrows":["str","con"],"features":[],
  "armorProfs":["heavy"],"weaponProfs":["martial"]})";
const char* const kSubclass = R"({"id":"own_school","name":"Own School","classId":"wizard","entries":[{"level":2,"choices":[],"grants":[
  {"kind":"feature","value":{"id":"own_armor","name":"Plated","effects":[{"type":"grant_proficiency","operation":"add","target":"armor:heavy"}]}}]}]})";
const char* const kBackground = R"({"id":"own_background","name":"Own Background","features":[],"toolProficiencies":["thieves_tools"],
  "flexibleAsi":{"prompt":"Choose.","mode":{"kind":"two_one_or_three_one","restrictTo":["str","dex","con"]}}})";

// the names left in a list of the builder with these filters on
QStringList shown(QObject* flow, const char* step, const char* list, const QVariantMap& filters) {
    flow->setProperty("stepId", QString::fromLatin1(step));
    QMetaObject::invokeMethod(flow, "clearFilters");
    for (auto it = filters.begin(); it != filters.end(); ++it) flow->setProperty(it.key().toLatin1().constData(), it.value());
    const QVariant all = QByteArray(list) == "subclasses" ? flow->property(list) : flow->property("options").toMap().value(QString::fromLatin1(list));
    QVariant rows;
    QMetaObject::invokeMethod(flow, "view", Q_RETURN_ARG(QVariant, rows), Q_ARG(QVariant, all));
    CHECK(flow->property("activeFilterCount").toInt() == filters.size());
    QStringList names;
    for (const QVariant& r : rows.toList()) names << r.toMap().value("name").toString();
    return names;
}

QVariantMap only(const char* filter, const QVariant& value) { return {{QString::fromLatin1(filter), value}}; }
QVariant list(const char* one) { return QVariantList{QString::fromLatin1(one)}; }

}   // namespace

TEST_CASE("species are found by every ability they can raise, by size, movement and what they give", "[app][builder][filters]") {
    const Own own({{"race", kFixed}, {"race", kParent}, {"subrace", kChild}, {"subrace", kPlain}, {"race", kChooser}});
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    const auto species = [&](const QVariantMap& filters) { return shown(flow, "species", "species", filters); };

    // Charisma: a fixed bonus, one from a subrace, one of the player's choice; the books' tiefling and half-elf too
    const QStringList charisma = species(only("abilityFilter", list("cha")));
    for (const char* name : {"Fixed Folk", "Parent Folk", "Chooser Folk", "Tiefling", "Half-Elf"}) {
        INFO(name);
        CHECK(charisma.contains(QString::fromLatin1(name)));
    }
    CHECK(species(only("abilityFilter", list("str"))).contains(QStringLiteral("Chooser Folk")));
    CHECK_FALSE(species(only("abilityFilter", list("str"))).contains(QStringLiteral("Fixed Folk")));

    CHECK(species(only("sizeFilter", QStringLiteral("Large"))) == QStringList{QStringLiteral("Fixed Folk")});
    CHECK(species(only("movementFilter", list("fly"))) == QStringList{QStringLiteral("Fixed Folk")});
    // found by its effect, whatever the feature is called
    CHECK(species(only("darkvisionOnly", true)).contains(QStringLiteral("Fixed Folk")));
    CHECK(species(only("darkvisionOnly", true)).contains(QStringLiteral("Elf")));
    const QStringList resisting = species(only("givesFilter", list("resistances")));
    CHECK(resisting.contains(QStringLiteral("Fixed Folk")));
    CHECK(resisting.contains(QStringLiteral("Dragonborn")));
    CHECK_FALSE(resisting.contains(QStringLiteral("Chooser Folk")));
    CHECK(species(only("givesFilter", list("spells"))).contains(QStringLiteral("Parent Folk")));
    CHECK(species(only("givesFilter", list("proficiencies"))).contains(QStringLiteral("Dwarf")));
}

TEST_CASE("the subraces of a species are narrowed by where they come from and what they change", "[app][builder][filters]") {
    const Own own({{"race", kParent}, {"subrace", kChild}, {"subrace", kPlain}});
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    flow->setProperty("stepId", QStringLiteral("species"));
    const auto names = [&] {
        QStringList out;
        for (const QVariant& s : flow->property("shownSubraces").toList()) out << s.toMap().value("name").toString();
        out.sort();
        return out;
    };
    REQUIRE(QMetaObject::invokeMethod(flow, "pickRace", Q_ARG(QVariant, QStringLiteral("own_parent"))));
    pump(150);
    CHECK(app.wait(QStringLiteral("subraceTraits"))->isVisible());
    CHECK(names() == QStringList{QStringLiteral("Child Folk"), QStringLiteral("Plain Folk")});
    flow->setProperty("subraceTraits", list("asi"));
    CHECK(names() == QStringList{QStringLiteral("Child Folk")});
    // the picked one stays in sight whatever the filter
    flow->setProperty("subraceId", QStringLiteral("own_parent_plain"));
    CHECK(names().size() == 2);
    // another species starts without the filter
    REQUIRE(QMetaObject::invokeMethod(flow, "pickRace", Q_ARG(QVariant, QStringLiteral("elf"))));
    CHECK(flow->property("subraceTraits").toList().isEmpty());
    CHECK(names().contains(QStringLiteral("High Elf")));
    flow->setProperty("subraceSource", QStringLiteral("Homebrew"));
    CHECK(names().isEmpty());
    flow->setProperty("subraceSource", QStringLiteral("SRD"));
    CHECK(names().contains(QStringLiteral("High Elf")));
}

TEST_CASE("classes, subclasses and backgrounds are narrowed by what they give", "[app][builder][filters]") {
    const Own own({{"class", kClass}, {"subclass", kSubclass}, {"background", kBackground}});
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);

    const QStringList heavy = shown(flow, "class", "classes", only("armorFilter", list("heavy")));
    CHECK(heavy.contains(QStringLiteral("Own Class")));
    CHECK(heavy.contains(QStringLiteral("Fighter")));
    CHECK_FALSE(heavy.contains(QStringLiteral("Wizard")));
    const QStringList martial = shown(flow, "class", "classes", only("weaponFilter", list("martial")));
    CHECK(martial.contains(QStringLiteral("Own Class")));
    CHECK_FALSE(martial.contains(QStringLiteral("Wizard")));

    REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("wizard"))));
    flow->setProperty("level", 3);
    pump(150);
    CHECK(shown(flow, "subclass", "subclasses", only("addsFilter", list("armor_prof"))) == QStringList{QStringLiteral("Own School")});
    CHECK(shown(flow, "subclass", "subclasses", only("sourceFilter", QStringLiteral("Homebrew"))) == QStringList{QStringLiteral("Own School")});
    CHECK_FALSE(shown(flow, "subclass", "subclasses", only("sourceFilter", QStringLiteral("SRD"))).contains(QStringLiteral("Own School")));
    pump(150);
    CHECK_FALSE(app.shown(QStringLiteral("subclassCard_own_school")));

    // the filter offers the tool as the lists name it
    const QStringList tools = flow->property("options").toMap().value("backgrounds").toList().back().toMap().value("tools").toStringList();
    const QStringList thieves = shown(flow, "background", "backgrounds", only("toolFilter", QVariantList(tools.begin(), tools.end())));
    INFO(tools.join(", ").toStdString());
    CHECK(thieves.contains(QStringLiteral("Own Background")));
    CHECK_FALSE(thieves.contains(QStringLiteral("Acolyte")));
    CHECK(shown(flow, "background", "backgrounds", only("raisesFilter", list("dex"))) == QStringList{QStringLiteral("Own Background")});
}

TEST_CASE("a filter that is on shows as a chip that takes it off", "[app][builder][filters]") {
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    shown(flow, "species", "species", {{QStringLiteral("abilityFilter"), list("cha")}, {QStringLiteral("sizeFilter"), QStringLiteral("Medium")}});
    pump(150);
    app.clickText(QStringLiteral("+CHA"));   // a value out of a list
    CHECK(flow->property("abilityFilter").toList().isEmpty());
    CHECK(flow->property("sizeFilter").toString() == QStringLiteral("Medium"));
    app.clickText(QStringLiteral("Medium"));   // the one word a filter holds
    CHECK(flow->property("activeFilterCount").toInt() == 0);
}

TEST_CASE("what is there for the other rules only is said under the list", "[app][builder][filters][audit]") {
    const auto of2024 = [](const char* text) {
        OrderedJson record = OrderedJson::parse(text);
        record["rulesetId"] = "dnd5e-2024";
        return record.dump();
    };
    const std::string fixed = of2024(kFixed), parent = of2024(kParent), background = of2024(kBackground);
    const Own own({{"race", fixed.c_str()}, {"race", parent.c_str()}, {"race", kChooser}, {"background", background.c_str()}});
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    flow->setProperty("stepId", QStringLiteral("species"));
    pump(250);
    CHECK(app.text(QStringLiteral("forOtherRules")) == QStringLiteral("2 more of your own or imported are for D&D 5e (2024) and not shown here."));
    flow->setProperty("stepId", QStringLiteral("background"));
    pump(250);
    CHECK(app.text(QStringLiteral("forOtherRules")) == QStringLiteral("1 more of your own or imported is for D&D 5e (2024) and not shown here."));
    flow->setProperty("stepId", QStringLiteral("class"));
    pump(250);
    CHECK_FALSE(app.shown(QStringLiteral("forOtherRules")));   // the book's own classes of the other rules are no surprise
}

TEST_CASE("a homebrew class stands under the casting style it was given", "[ui][builder][filters][audit]") {
    const Own own({{"class", R"({"id":"own_half","name":"Half Class","hitDie":8,"spellcastingAbility":"int","spellcastingStyle":"half","features":[]})"},
                   {"class", R"({"id":"own_pact","name":"Pact Class","hitDie":8,"spellcastingAbility":"cha","spellcastingStyle":"pact","features":[]})"},
                   {"class", R"({"id":"own_full","name":"Full Class","hitDie":8,"spellcastingAbility":"int","features":[]})"},
                   {"class", kClass}});
    CharacterViewModel vm;
    QMap<QString, QString> type;
    for (const QVariant& c : vm.creation()->creationOptions(QStringLiteral("dnd5e-2014")).value("classes").toList())
        type[c.toMap().value("id").toString()] = c.toMap().value("casterType").toString();
    CHECK(type.value("own_half") == "Half Caster");
    CHECK(type.value("own_pact") == "Pact Magic");
    CHECK(type.value("own_full") == "Full Caster");
    CHECK(type.value("own_class") == "Martial");
    CHECK(type.value("warlock") == "Pact Magic");
}

TEST_CASE("no short line of a species, subrace or background says only that abilities increase", "[ui][builder][filters]") {
    const Own own({{"race", kFixed}, {"race", kParent}, {"subrace", kChild}, {"background", kBackground}});
    CharacterViewModel vm;
    const auto says = [](const QVariantMap& row) {
        INFO(row.value("name").toString().toStdString());
        CHECK_FALSE(row.value("summary").toString().contains(QStringLiteral("Ability Score Increase")));
        return row.value("bonus").toString();
    };
    QMap<QString, QString> bonus;
    for (const char* ruleset : {"dnd5e-2014", "dnd5e-2024"}) {
        const QVariantMap options = vm.creation()->creationOptions(QString::fromLatin1(ruleset));
        for (const char* key : {"species", "backgrounds"})
            for (const QVariant& row : options.value(QString::fromLatin1(key)).toList()) bonus[row.toMap().value("id").toString()] = says(row.toMap());
        for (const QVariant& row : options.value("species").toList()) {
            for (const QVariant& sub : vm.creation()->subracesFor(row.toMap().value("id").toString())) {
                bonus[sub.toMap().value("id").toString()] = says(sub.toMap());
                for (const QVariant& t : sub.toMap().value("traits").toList())
                    CHECK(t.toMap().value("name").toString() != QStringLiteral("Ability Score Increase"));
            }
        }
    }
    CHECK(bonus.value("own_fixed") == QStringLiteral("+2 CHA"));
    CHECK(bonus.value("own_parent_child") == QStringLiteral("+1 CHA"));
    CHECK(bonus.value("half_elf") == QStringLiteral("+2 CHA, +1 to two others of your choice"));
    CHECK(bonus.value("own_background") == QStringLiteral("+2 and +1, or +1 to three, from STR, DEX, CON"));
    CHECK_FALSE(bonus.value("acolyte_2024").isEmpty());
}
