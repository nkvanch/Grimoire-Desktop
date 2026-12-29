// Lists that can hold thousands of rows (a big package of homebrew): the window makes only the first rows of each, with a search and "Show more".
// With 6,372 records the window took 14 seconds to open, every row of every hidden page and dialog being made with it (2026-12-27).
#include "core/ruleset/dnd5e/rules/Creation.h"
#include "ui/tests/AppHarness.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QSet>
#include <QTemporaryDir>

using namespace apptest;
using namespace grimoire;

namespace {

QString numbered(const char* word, int n) { return QStringLiteral("%1 %2").arg(QString::fromLatin1(word)).arg(n, 3, 10, QLatin1Char('0')); }

// so many species and as many classes of the person's own in the library, and gone again with the test
struct Homebrew {
    std::vector<std::pair<std::string, std::string>> kept;
    explicit Homebrew(int count) {
        std::vector<std::pair<std::string, OrderedJson>> records;
        for (int n = 0; n < count; ++n) {
            OrderedJson race = OrderedJson::parse(R"({"size":"Medium","speed":30,"traits":[],"abilityBonuses":{"str":1}})");
            race["id"] = "long_race_" + std::to_string(n);
            race["name"] = numbered("Kin", n).toStdString();
            OrderedJson cls = OrderedJson::parse(R"({"hitDie":8,"savingThrows":["str","con"],"features":[]})");
            cls["id"] = "long_class_" + std::to_string(n);
            cls["name"] = numbered("Calling", n).toStdString();
            records.emplace_back("race", race);
            records.emplace_back("class", cls);
        }
        for (const auto& [type, record] : records) kept.emplace_back(type, record["id"].get<std::string>());
        library().saveAll(records);
        ContentService::instance().reloadHomebrew();
    }
    ~Homebrew() {
        for (const auto& [type, id] : kept) library().remove(type, id);
        ContentService::instance().reloadHomebrew();
    }
};

QUrl fighterFile(QTemporaryDir& dir) {
    CharacterSpec cs;
    cs.id = "long-lists";
    cs.name = "Long Lists";
    cs.classId = "fighter";
    cs.raceId = "human";
    cs.backgroundId = "acolyte";
    cs.level = 3;
    cs.stats = {{"str", 15}, {"dex", 13}, {"con", 14}, {"int", 13}, {"wis", 13}, {"cha", 13}};
    CreationResult made = createCharacter(cs, apptest::ids(), ContentService::instance().catalog(), LevelRules{});
    REQUIRE(made.character.has_value());
    const QString path = dir.path() + "/long-lists.json";
    QFile out(path);
    REQUIRE(out.open(QIODevice::WriteOnly));
    out.write(QByteArray::fromStdString(made.character->serialize()));
    return QUrl::fromLocalFile(path);
}

// every row, card and chip the window has made, those of its hidden pages and closed dialogs too: what a Repeater made carries its `modelData`
int rowsMade(QObject* root) {
    QSet<QObject*> seen;
    QList<QObject*> open{root};
    int rows = 0;
    while (!open.isEmpty()) {
        QObject* o = open.takeLast();
        if (!o || seen.contains(o)) continue;
        seen.insert(o);
        if (o->property("modelData").isValid()) ++rows;
        open << o->children();
        if (auto* item = qobject_cast<QQuickItem*>(o)) {
            for (QQuickItem* child : item->childItems()) open << child;
        }
        if (o->inherits("QQuickPopup")) open << o->property("contentItem").value<QObject*>();
        if (o->inherits("QQuickWindow")) open << static_cast<QQuickWindow*>(o)->contentItem();
    }
    return rows;
}
int rowsIn(QQuickItem* group) {
    int rows = 0;
    for (QQuickItem* child : group->childItems()) rows += child->isVisible() && child->property("modelData").isValid() ? 1 : 0;
    return rows;
}
int shownNamed(App& app, const QString& name) {
    int count = 0;
    std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
        count += item->objectName() == name && item->isVisible() ? 1 : 0;
        for (QQuickItem* child : item->childItems()) walk(child);
    };
    walk(app.window->contentItem());
    return count;
}

} // namespace

TEST_CASE("the window makes no more rows for a big library than for a small one", "[app][long-lists]") {
    QTemporaryDir dir;
    const QUrl fighter = fighterFile(dir);
    int made[2] = {0, 0};
    for (int round : {0, 1}) {
        Homebrew homebrew(round == 0 ? 100 : 160);
        App app(fighter);   // with a character open: the sheet's own dialogs are there too
        made[round] = rowsMade(app.window);
    }
    CHECK(made[0] > 0);
    CHECK(made[1] == made[0]);
}

TEST_CASE("the builder's cards are made for the step that is open, the first of them, and more when asked", "[app][long-lists][builder]") {
    Homebrew homebrew(100);
    App app(QUrl(), QStringLiteral("builder"));
    CHECK(shownNamed(app, QStringLiteral("speciesCard")) == 0);
    QObject* flow = builderFlow(app);
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("species"))));
    pump(200);
    CHECK(shownNamed(app, QStringLiteral("speciesCard")) == 60);
    const int all = flow->property("options").toMap().value(QStringLiteral("species")).toList().size();
    REQUIRE(all > 100);
    app.clickText(QStringLiteral("Show more (60 of %1)").arg(all));
    CHECK(shownNamed(app, QStringLiteral("speciesCard")) == std::min(all, 120));

    // a search looks through all of them, and starts from the first rows again
    flow->setProperty("search", QStringLiteral("kin 09"));
    pump(200);
    CHECK(shownNamed(app, QStringLiteral("speciesCard")) == 10);
    CHECK(app.findText(QStringLiteral("Kin 097")) != nullptr);
    flow->setProperty("search", QStringLiteral("kin"));
    pump(200);
    CHECK(shownNamed(app, QStringLiteral("speciesCard")) == 60);
}

TEST_CASE("a long row of chips has a search, and draws what is picked however far down it is", "[app][long-lists][builder]") {
    Homebrew homebrew(100);
    App app(QUrl(), QStringLiteral("builder"));
    QObject* flow = builderFlow(app);
    REQUIRE(QMetaObject::invokeMethod(flow, "pickClass", Q_ARG(QVariant, QStringLiteral("fighter"))));
    REQUIRE(QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QStringLiteral("class"))));
    pump(200);
    QQuickItem* chips = app.wait(QStringLiteral("addClassChips"));
    app.reveal(chips);
    CHECK(rowsIn(chips) == 60);
    app.type(QStringLiteral("longListSearch"), QStringLiteral("calling 098"));
    CHECK(rowsIn(chips) == 1);
    app.clickIn(QStringLiteral("addClassChips"), QStringLiteral("Calling 098"));
    pump(200);
    CHECK(flow->property("extraClasses").toList().size() == 1);

    QQmlComponent component(qmlEngine(app.window));
    component.setData("import Grimoire\nChips { value: 'Option 98'; options: Array.from({ length: 100 }, (_, n) => 'Option ' + n) }", QUrl());
    const std::unique_ptr<QObject> made(component.create());
    auto* row = qobject_cast<QQuickItem*>(made.get());
    REQUIRE(row != nullptr);
    row->setParentItem(app.window->contentItem());
    CHECK(rowsIn(row) == 61);   // the first 60 and the picked one
    CHECK(app.findText(QStringLiteral("Option 98"), row) != nullptr);
}

TEST_CASE("the homebrew list shows its first records, finds any of them and shows more", "[app][long-lists][homebrew]") {
    Homebrew homebrew(100);
    App app(QUrl(), QStringLiteral("homebrew"));
    app.wait(QStringLiteral("homebrewHub"));
    CHECK(app.findText(QStringLiteral("Show more (60 of 200)")) != nullptr);
    app.type(QStringLiteral("longListSearch"), QStringLiteral("kin 042"));
    CHECK(app.shown(QStringLiteral("record:race:long_race_42")));
    CHECK_FALSE(app.shown(QStringLiteral("record:race:long_race_41")));
}

TEST_CASE("the level up dialog stays inside the window with a hundred classes to add", "[app][long-lists][levelup]") {
    QTemporaryDir dir;
    const QUrl fighter = fighterFile(dir);
    Homebrew homebrew(100);
    App app(fighter);
    app.window->resize(1360, 820);   // the size the program starts with
    pump(200);
    app.click(QStringLiteral("actLevelUp"));
    pump(300);
    QQuickItem* confirm = app.wait(QStringLiteral("levelConfirm"));
    const double bottom = confirm->mapToScene(QPointF(0, confirm->height())).y();
    CHECK(bottom <= app.window->height());
    app.type(QStringLiteral("longListSearch"), QStringLiteral("calling 099"));
    app.click(app.wait(QStringLiteral("addClass_long_class_99")));
    pump(200);
    CHECK(confirm->property("enabled").toBool());
}
