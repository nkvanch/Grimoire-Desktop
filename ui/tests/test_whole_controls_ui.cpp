// Can a person see and reach every control? The other window tests run in a window of 1500 x 1400, which nobody has: controls were cut off at real sizes and
// two panels could not be scrolled, with every test green. The checks below look at each page at the size the app opens with and at the smallest one it allows.
// The survey (hidden: run it by its tag, [whole-survey]) goes much further: it presses every button and looks at every dialog at four sizes, and writes what
// it finds, with pictures, into the folder GRIMOIRE_WHOLE_DIR names.
#include "ui/tests/WholeControls.h"

#include "ui/SessionService.h"
#include "ui/WheelScroll.h"

#include "ui/CampaignPagesModel.h"
#include "ui/CampaignViewModel.h"
#include "ui/ContentService.h"
#include "ui/EncounterViewModel.h"

#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QImage>
#include <QMap>
#include <QPainter>
#include <QRegularExpression>
#include <QSet>
#include <QTcpSocket>
#include <QWheelEvent>

using namespace apptest;

namespace {

const QList<QSize> kSizes = {QSize(1360, 820), QSize(1920, 1032), QSize(1100, 700), QSize(880, 540)};

struct Survey {
    App& app;
    QString scene;
    Whole whole;
    QMap<QString, QStringList> found;   // the finding -> where and at what sizes
    QMap<QString, QString> example;
    int shots = 0;
    QString dir = qEnvironmentVariable("GRIMOIRE_WHOLE_DIR");

    Survey(App& a, QString name) : app(a), scene(std::move(name)), whole(a) {}
    ~Survey() {
        QFile f(dir + QLatin1Char('/') + scene + QStringLiteral(".txt"));
        if (!f.open(QIODevice::WriteOnly)) return;
        for (auto it = found.begin(); it != found.end(); ++it)
            f.write((example[it.key()] + QStringLiteral("\n      ") + it.value().join(QStringLiteral("; ")) + QLatin1Char('\n')).toUtf8());
    }

    void look(const QString& where, QQuickItem* root = nullptr) {
        const QString at = QStringLiteral("%1 @%2x%3").arg(where).arg(app.window->width()).arg(app.window->height());
        for (const QString& line : whole.look(root)) {
            QString key = line;
            key.replace(QRegularExpression(QStringLiteral("(\\d+x\\d+|has \\d+ of \\d+)")), QStringLiteral("#"));
            if (!found.contains(key)) {
                example[key] = line;
                if (shots < 60) {
                    const QString file = QStringLiteral("%1-%2.png").arg(scene).arg(++shots, 2, 10, QLatin1Char('0'));
                    app.window->grabWindow().save(dir + QLatin1Char('/') + file);
                    example[key] += QStringLiteral("   {") + file + QLatin1Char('}');
                }
            }
            if (found[key].size() < 8 && !found[key].contains(at)) found[key] << at;
        }
    }
    void resize(const QSize& s) {
        app.window->resize(s);
        pump(140);
    }
    void lookAtAll(const QString& where, const std::function<QQuickItem*()>& root = {}) {
        for (const QSize& s : kSizes) {
            resize(s);
            QQuickItem* r = root ? root() : nullptr;
            if (root && !r) continue;
            look(where, r);
            picture(where);
        }
        resize(kSizes.first());
    }
    void picture(QString where) {   // to look at by eye as well
        if (!qEnvironmentVariableIsSet("GRIMOIRE_WHOLE_PICTURES")) return;
        where.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9]+")), QStringLiteral("_"));
        app.window->grabWindow().save(QStringLiteral("%1/%2_%3_%4.png").arg(dir, scene, where.left(150)).arg(app.window->width()));
    }

    QList<QQuickItem*> popups() const {
        QList<QQuickItem*> out;
        std::function<void(QQuickItem*)> walk = [&](QQuickItem* i) {
            if (!i->isVisible()) return;
            if (i->inherits("QQuickPopupItem") && i->width() > 40 && i->height() > 20) out << i;
            for (QQuickItem* c : i->childItems()) walk(c);
        };
        walk(app.window->contentItem());
        return out;
    }
    void closePopups() {
        for (int n = 0; n < 4 && !popups().isEmpty(); ++n) {
            for (QObject* o : app.window->findChildren<QObject*>()) {
                if (!o->inherits("QQuickPopup") || !o->property("visible").toBool()) continue;
                if (o->property("typedAtStart").isValid()) QMetaObject::invokeMethod(o, "workStarts");   // a WorkPopup with typed work would open again
                QMetaObject::invokeMethod(o, "close");
            }
            pump(180);
        }
    }

    static QString keyOf(QQuickItem* i) {
        return Whole::nameOf(i) + QLatin1Char('|') + Whole::labelOf(i->inherits("QQuickMouseArea") && i->parentItem() ? i->parentItem() : i);
    }
    QStringList keysIn(QQuickItem* root) const {
        QList<QQuickItem*> controls, texts;
        whole.collect(root, controls, texts);
        QStringList keys;
        QMap<QString, int> alike;   // the rows of a list: two are enough
        for (QQuickItem* c : controls) {
            if (c->inherits("QQuickTextInput") || c->inherits("QQuickTextEdit") || !c->isEnabled()) continue;
            const QString key = keyOf(c), kind = Whole::nameOf(c);
            if (keys.contains(key) || key.contains(QStringLiteral("#nav")) || key.contains(QStringLiteral("NavRail"))) continue;
            if (key.contains(QRegularExpression(QStringLiteral("\\|(Minimize|Maximize|Restore|Close|Start hosting|Host|Join)$")))) continue;
            if (key.contains(QRegularExpression(QStringLiteral("browser|github|http|palette"), QRegularExpression::CaseInsensitiveOption))) continue;
            const bool ownName = c->inherits("QQuickAbstractButton");
            if (++alike[kind] > (ownName ? 14 : 5)) continue;
            keys << key;
        }
        return keys;
    }
    QQuickItem* byKey(const QString& key, QQuickItem* root) const {
        QList<QQuickItem*> controls, texts;
        whole.collect(root, controls, texts);
        for (QQuickItem* c : controls)
            if (keyOf(c) == key) return c;
        return nullptr;
    }
    bool press(QQuickItem* c) {
        Whole::scrollTo(c);
        const QPoint at = c->mapToScene(QPointF(c->width() / 2, c->height() / 2)).toPoint();
        if (!QRect(0, 0, app.window->width(), app.window->height()).contains(at)) return false;
        QTest::mouseClick(app.window, Qt::LeftButton, Qt::NoModifier, at);
        pump(160);
        return true;
    }
    static bool fileDialog(QQuickItem* popup) {
        const std::function<bool(QQuickItem*)> has = [&](QQuickItem* i) {
            const QString t = QString::fromLatin1(i->metaObject()->className());
            if (t.contains(QStringLiteral("FileDialog")) || t.contains(QStringLiteral("FolderDialog")) || t.contains(QStringLiteral("FolderBreadcrumb")))
                return true;
            for (QQuickItem* c : i->childItems())
                if (has(c)) return true;
            return false;
        };
        return has(popup);
    }

    // everything on the page as it is, then after each of its buttons, dialogs and what is behind their own buttons included
    void explore(const QString& where, const std::function<void()>& reach, const std::function<QQuickItem*()>& root) {
        reach();
        lookAtAll(where, root);
        reach();
        QQuickItem* page = root();
        if (!page) return;
        for (const QString& key : keysIn(page)) {
            closePopups();
            reach();
            page = root();
            QQuickItem* c = page ? byKey(key, page) : nullptr;
            if (!c || !press(c)) continue;
            const QString said = where + QStringLiteral(" > ") + key.section(QLatin1Char('|'), 1);
            QList<QQuickItem*> open = popups();
            if (open.isEmpty()) {   // something on the page changed: look at it, at the usual and the smallest size
                look(said);
                resize(kSizes.last());
                look(said);
                resize(kSizes.first());
                continue;
            }
            if (fileDialog(open.last())) continue;
            const auto top = [&]() -> QQuickItem* {
                const auto p = popups();
                return p.isEmpty() ? nullptr : p.last();
            };
            pump(250);   // a drawer slides in
            lookAtAll(said, top);
            // the dialog's own buttons, one level deep
            QQuickItem* dialog = top();
            if (!dialog) continue;
            const QStringList inner = keysIn(dialog);
            for (const QString& k2 : inner) {
                if (k2.contains(QRegularExpression(QStringLiteral("\\|(Cancel|Close|\u2715|\u00d7)$")))) continue;
                if (!top()) {   // the last press closed it: open it again
                    reach();
                    page = root();
                    c = page ? byKey(key, page) : nullptr;
                    if (!c || !press(c)) break;
                }
                dialog = top();
                QQuickItem* b = dialog ? byKey(k2, dialog) : nullptr;
                if (!b || !press(b)) continue;
                dialog = top();
                if (!dialog || fileDialog(dialog)) {
                    closePopups();
                    continue;
                }
                pump(120);
                const QString deeper = said + QStringLiteral(" > ") + k2.section(QLatin1Char('|'), 1);
                look(deeper, dialog);
                picture(deeper);
                resize(kSizes.last());
                if (QQuickItem* d = top()) look(deeper, d);
                resize(kSizes.first());
            }
            closePopups();
        }
        closePopups();
    }
};

QUrl fighter() { return QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/choices-5e-fighter-L1.json")); }

void go(App& app, const char* nav) {
    app.click(QString::fromLatin1(nav));
    pump(200);
    if (QQuickItem* resume = app.find(QStringLiteral("resumeStartNew")); resume && resume->isVisible()) {
        app.click(resume);
        pump(200);
    }
}
void toSheet(App& app) {
    if (!app.shown(QStringLiteral("characterSheet"))) QMetaObject::invokeMethod(app.window, "showSheet");
    pump(80);
}

CampaignViewModel* campaignsOf(App& app) {
    return qobject_cast<CampaignViewModel*>(app.findAny(QStringLiteral("campaignsPage"))->property("viewModel").value<QObject*>());
}
void fillCampaign(App& app) {
    auto* c = campaignsOf(app);
    REQUIRE(c != nullptr);
    const QString id = c->createCampaign(QStringLiteral("The Long Road Under the Seven Lanterns"));
    c->setSelectedId(id);
    c->addQuest(id, QStringLiteral("Bring Selka back to the port before the last ferry leaves"));
    const QVariantList monsters{QVariantMap{{"monsterId", "goblin"}, {"ruleset", "5e"}, {"name", "Goblin"}, {"count", 2}, {"wave", ""}}};
    c->prepareEncounter(id, QStringLiteral("Ambush at the bridge"), QString(), monsters, {});
    CampaignPagesModel* p = c->pages();
    const QString selka = p->add(QStringLiteral("person"), QStringLiteral("Selka"));
    p->setText(p->add(QStringLiteral("place"), QStringLiteral("The port")), QStringLiteral("Selka watches it. | a | b |"));
    p->setForPlayers(selka, QStringLiteral("Watches the gate."));
    p->refresh();
    pump(200);
}

// something of one's own: the homebrew page has a list and one more thing to do once there is something in it
struct Kept {
    Kept() {
        for (const char* id : {"whole_belt", "whole_hat"})
            library().save("item", grimoire::OrderedJson{{"id", id},
                                                         {"name", "Belt of the Giant Who Walked Beneath the Seven Lanterns"},
                                                         {"weight", 1},
                                                         {"cost", "-"},
                                                         {"properties", {"wondrous item"}}});
        ContentService::instance().reloadHomebrew();
    }
    ~Kept() {
        for (const char* id : {"whole_belt", "whole_hat"}) library().remove("item", id);
        ContentService::instance().reloadHomebrew();
    }
    static auto library() -> decltype(*ContentService::instance().library()) { return *ContentService::instance().library(); }
};

}   // namespace

#define SURVEY(name) TEST_CASE("survey: " name, "[.][whole-survey]")

SURVEY("home") {
    App app;
    Survey s(app, QStringLiteral("home"));
    s.explore(QStringLiteral("Home"), [&] { go(app, "navHome"); }, [&] { return app.window->contentItem(); });
}
SURVEY("home and characters with some kept") {
    App app(fighter());
    Survey s(app, QStringLiteral("characters"));
    s.explore(QStringLiteral("Home+"), [&] { go(app, "navHome"); }, [&] { return app.window->contentItem(); });
    s.explore(QStringLiteral("Characters"), [&] { go(app, "navCharacters"); }, [&] { return app.window->contentItem(); });
}
SURVEY("sheet, combat") {
    App app(wizard());
    Survey s(app, QStringLiteral("sheet-combat"));
    s.explore(
        QStringLiteral("Sheet"),
        [&] {
            toSheet(app);
            if (!app.shown(QStringLiteral("attacksCard"))) app.clickIn(QStringLiteral("sheetMode"), QStringLiteral("Combat"));
        },
        [&] { return app.window->contentItem(); });
}
SURVEY("sheet of a fighter") {
    App app(fighter());
    Survey s(app, QStringLiteral("sheet-fighter"));
    s.explore(QStringLiteral("Sheet F"), [&] { toSheet(app); }, [&] { return app.window->contentItem(); });
}
SURVEY("sheet of a moon druid") {
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/characters/TEST-Moon-Druid-6.json")));
    Survey s(app, QStringLiteral("sheet-druid"));
    s.explore(QStringLiteral("Sheet D"), [&] { toSheet(app); }, [&] { return app.window->contentItem(); });
}
SURVEY("sheet of a class that infuses") {
    QFile pack(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/infusion-test-pack.json"));
    REQUIRE(pack.open(QIODevice::ReadOnly));
    ContentService::instance().catalog().addPack(grimoire::OrderedJson::parse(pack.readAll().toStdString()));
    App app(QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/synthetic/infusion-weapon.json")));
    Survey s(app, QStringLiteral("sheet-infusions"));
    s.explore(
        QStringLiteral("Infusions"),
        [&] {
            toSheet(app);
            Whole::scrollTo(app.wait(QStringLiteral("infusionLearn")));
        },
        [&] { return app.wait(QStringLiteral("infusionList")); });
}
SURVEY("sheet, exploration and notes") {
    App app(wizard());
    Survey s(app, QStringLiteral("sheet-other"));
    for (const char* mode : {"Exploration", "Notes"})
        s.explore(
            QStringLiteral("Sheet ") + QString::fromLatin1(mode),
            [&] {
                toSheet(app);
                app.clickIn(QStringLiteral("sheetMode"), QString::fromLatin1(mode));
            },
            [&] { return app.window->contentItem(); });
}
struct Origin {
    const char *ruleset, *race, *background, *subrace;
};
static void surveyBuilder(const QString& name, const QStringList& steps, const char* cls, int level,
                          const Origin& from = {"dnd5e-2014", "human", "acolyte", ""}) {
    App app;
    Survey s(app, name);
    go(app, "navBuilder");
    QObject* flow = builderFlow(app);
    for (const QString& step : steps)
        s.explore(
            QStringLiteral("Builder ") + step,
            [&] {
                if (!app.shown(QStringLiteral("builderPage"))) go(app, "navBuilder");
                if (flow->property("rulesetId").toString() != QLatin1String(from.ruleset))
                    QMetaObject::invokeMethod(flow, "loadRuleset", Q_ARG(QVariant, QString::fromLatin1(from.ruleset)));
                if (flow->property("classId").toString() != QLatin1String(cls)) flow->setProperty("classId", cls);
                if (flow->property("raceId").toString() != QLatin1String(from.race))
                    QMetaObject::invokeMethod(flow, "pickRace", Q_ARG(QVariant, QString::fromLatin1(from.race)));
                if (flow->property("subraceId").toString().isEmpty() && *from.subrace) flow->setProperty("subraceId", from.subrace);
                if (flow->property("backgroundId").toString() != QLatin1String(from.background)) flow->setProperty("backgroundId", from.background);
                if (flow->property("level").toInt() != level) flow->setProperty("level", level);
                if (flow->property("charName").toString().isEmpty()) flow->setProperty("charName", "Oswin of the Seven Lanterns");
                QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, step));
                pump(150);
            },
            [&] { return app.find(QStringLiteral("builderPage")); });
}
SURVEY("builder, first steps") { surveyBuilder(QStringLiteral("builder-1"), {"basics", "species"}, "wizard", 5); }
SURVEY("builder, class steps") { surveyBuilder(QStringLiteral("builder-2"), {"class", "subclass", "background"}, "wizard", 5); }
SURVEY("builder, scores and choices") { surveyBuilder(QStringLiteral("builder-3"), {"scores", "levels", "skills"}, "wizard", 5); }
// a species and a background with questions of their own
SURVEY("builder, picks of the origin") {
    surveyBuilder(QStringLiteral("builder-5"), {"species", "background"}, "fighter_2024", 1, {"dnd5e-2024", "elf_2024", "soldier_2024", ""});
}
SURVEY("builder, a species with subraces") { surveyBuilder(QStringLiteral("builder-6"), {"species"}, "bard", 1, {"dnd5e-2014", "elf", "acolyte", "high_elf"}); }
SURVEY("builder, last steps") { surveyBuilder(QStringLiteral("builder-4"), {"spells", "equipment", "review", "extras", "choices"}, "wizard", 5); }

SURVEY("campaigns") {
    App app(wizard());
    fillCampaign(app);
    Survey s(app, QStringLiteral("campaigns"));
    s.explore(
        QStringLiteral("Campaign"),
        [&] {
            go(app, "navCampaigns");
            if (app.shown(QStringLiteral("campaignBack"))) app.click(QStringLiteral("campaignBack"));
        },
        [&] { return app.wait(QStringLiteral("campaignsPage")); });
}
SURVEY("campaign pages") {
    App app(wizard());
    fillCampaign(app);
    Survey s(app, QStringLiteral("campaign-pages"));
    const auto pages = [&] {
        go(app, "navCampaigns");
        if (!app.shown(QStringLiteral("campaignPagesView")) && !app.shown(QStringLiteral("openPages"))) app.click(QStringLiteral("campaignBack"));
        if (!app.shown(QStringLiteral("campaignPagesView"))) app.click(QStringLiteral("openPages"));
        pump(100);
    };
    s.explore(QStringLiteral("Pages"), pages, [&] { return app.wait(QStringLiteral("campaignsPage")); });
    s.explore(
        QStringLiteral("Page being written"),
        [&] {
            pages();
            if (app.shown(QStringLiteral("pageEdit"))) app.click(QStringLiteral("pageEdit"));
        },
        [&] { return app.wait(QStringLiteral("campaignsPage")); });
}
SURVEY("campaign board") {
    App app(wizard());
    fillCampaign(app);
    CampaignPagesModel* p = campaignsOf(app)->pages();
    Survey s(app, QStringLiteral("campaign-board"));
    bool filled = false;
    s.explore(
        QStringLiteral("Board"),
        [&] {
            go(app, "navCampaigns");
            if (app.shown(QStringLiteral("openBoard"))) app.click(QStringLiteral("openBoard"));
            if (!filled)
                for (const char* kind : {"note", "party", "fight", "quests", "log"}) p->addWindow(QString::fromLatin1(kind), QString(), 0, 0);
            filled = true;
            pump(150);
        },
        [&] { return app.wait(QStringLiteral("campaignsPage")); });
}
SURVEY("homebrew hub") {
    const Kept kept;
    App app(wizard());
    Survey s(app, QStringLiteral("homebrew-hub"));
    s.explore(QStringLiteral("Homebrew"), [&] { go(app, "navHomebrew"); }, [&] { return app.wait(QStringLiteral("homebrewPage")); });
}
static void surveyHomebrew(const QString& name, const QStringList& types) {
    for (const QString& type : types) {
        App app;
        Survey s(app, name + QLatin1Char('-') + type);
        go(app, "navHomebrew");
        QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
        REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, type)));
        pump(300);
        s.explore(
            QStringLiteral("Homebrew ") + type,
            [&] {
                go(app, "navHomebrew");
                if (!page->property("editing").toBool() || page->property("editType").toString() != type)
                    QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, type));
            },
            [&] { return app.wait(QStringLiteral("homebrewPage")); });
    }
}
SURVEY("homebrew builders 1") { surveyHomebrew(QStringLiteral("hb"), {"race", "subrace", "background"}); }
SURVEY("homebrew builders 2") { surveyHomebrew(QStringLiteral("hb"), {"class", "subclass", "feat"}); }
SURVEY("homebrew builders 3") { surveyHomebrew(QStringLiteral("hb"), {"spell", "spellList", "item"}); }
SURVEY("homebrew builders 5") { surveyHomebrew(QStringLiteral("hb"), {"dnd5e.infusion", "dnd5e.option"}); }
SURVEY("homebrew builders 4") { surveyHomebrew(QStringLiteral("hb"), {"condition", "monster", "feature"}); }

SURVEY("library") {
    App app(wizard());
    Survey s(app, QStringLiteral("library"));
    go(app, "navLibrary");
    QStringList labels;
    for (const QVariant& o : app.wait(QStringLiteral("libraryCategories"))->property("options").toList()) labels << o.toMap().value("label").toString();
    for (const QString& label : labels) {
        app.clickIn(QStringLiteral("libraryCategories"), label);
        pump(200);
        s.lookAtAll(QStringLiteral("Library ") + label);
    }
    app.clickIn(QStringLiteral("libraryCategories"), QStringLiteral("Spells"));
    s.explore(QStringLiteral("Library"), [&] { go(app, "navLibrary"); }, [&] { return app.window->contentItem(); });
}
SURVEY("live play") {
    App app(wizard());
    Survey s(app, QStringLiteral("live"));
    go(app, "navLiveplay");
    s.lookAtAll(QStringLiteral("Live, empty"));
    auto* enc = app.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
    REQUIRE(enc != nullptr);
    enc->addMonster(QStringLiteral("adult_red_dragon"), 1);
    enc->addMonster(QStringLiteral("goblin"), 3);
    pump(300);
    s.explore(QStringLiteral("Live"), [&] { go(app, "navLiveplay"); }, [&] { return app.wait(QStringLiteral("livePlayPage")); });
    enc->clearEncounter();
}
// a table at play: the room open with six at it, the fight on
SURVEY("live play with a full room") {
    App app(wizard());
    Survey s(app, QStringLiteral("room"));
    go(app, "navLiveplay");
    auto* enc = app.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
    REQUIRE(enc != nullptr);
    enc->addMonster(QStringLiteral("goblin"), 12);
    SessionService& room = SessionService::instance();
    room.setPortForTests(0);
    room.setAddressesForTests(QStringLiteral("Test network=192.168.77.1"));
    room.start(QStringLiteral("Test room"), 0, true, QStringLiteral("host+dm"));
    REQUIRE(room.running());
    std::vector<std::unique_ptr<QTcpSocket>> held;
    for (int i = 0; i < 6; ++i) {
        held.push_back(std::make_unique<QTcpSocket>());
        held.back()->connectToHost(QHostAddress::LocalHost, static_cast<quint16>(room.port()));
        REQUIRE(waitFor([&] { return held.back()->state() == QAbstractSocket::ConnectedState; }));
        held.back()->write(QByteArrayLiteral("{\"type\":\"hello\",\"participantId\":\"p") + QByteArray::number(i) +
                           QByteArrayLiteral("\",\"token\":null,\"nickname\":\"Player of the seven lanterns ") + QByteArray::number(i) +
                           QByteArrayLiteral("\",\"requestedCapabilities\":[\"player\",\"dm\"]}\n"));
        REQUIRE(waitFor([&] { return held.back()->bytesAvailable() > 0; }));
    }
    pump(400);
    s.explore(QStringLiteral("Room"), [&] { go(app, "navLiveplay"); }, [&] { return app.wait(QStringLiteral("livePlayPage")); });
    room.stop();
    room.setPortForTests(-1);
    room.setAddressesForTests(QString());
    enc->clearEncounter();
}
SURVEY("about and settings") {
    App app(wizard());
    Survey s(app, QStringLiteral("about-settings"));
    s.explore(QStringLiteral("About"), [&] { go(app, "navAbout"); }, [&] { return app.window->contentItem(); });
    s.explore(QStringLiteral("Settings"), [&] { go(app, "navSettings"); }, [&] { return app.window->contentItem(); });
}

// the pages at the size the app opens with and at the smallest, each put to `visit`
static void atRealSizes(App& app, const char* page, const std::function<void(const QString&)>& visit) {
    for (const QSize& size : {kSizes.first(), kSizes.last()}) {
        app.window->resize(size);
        pump(200);
        visit(QStringLiteral("%1 at %2x%3").arg(QLatin1String(page)).arg(size.width()).arg(size.height()));
    }
}
static void toEachPage(App& app, const std::function<void(const char*)>& visit) {
    fillCampaign(app);
    visit("sheet");
    for (const char* nav : {"navHome", "navCharacters", "navBuilder", "navCampaigns", "navHomebrew", "navLibrary", "navLiveplay", "navAbout", "navSettings"}) {
        go(app, nav);
        auto* enc = QLatin1String(nav) == QLatin1String("navLiveplay") ? app.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>() : nullptr;
        if (enc) enc->addMonster(QStringLiteral("adult_red_dragon"), 1);
        visit(nav);
        if (enc) enc->clearEncounter();   // the fight is kept between tests
    }
}

TEST_CASE("the wheel takes every page to its end, at the window sizes people have", "[ui][whole]") {
    App app(wizard());
    WheelScroll wheel(app.window, 120);
    app.window->installEventFilter(&wheel);
    int scrolled = 0;
    toEachPage(app, [&](const char* page) {
        atRealSizes(app, page, [&](const QString& where) {
            QList<QQuickItem*> areas;
            const std::function<void(QQuickItem*)> walk = [&](QQuickItem* item) {
                if (!item->isVisible()) return;
                if (Whole::isFlickable(item) && !item->inherits("QQuickItemView")) areas << item;
                for (QQuickItem* child : item->childItems()) walk(child);
            };
            walk(app.window->contentItem());
            for (QQuickItem* area : areas) {
                const double inside = area->property("contentItem").value<QQuickItem*>()->childrenRect().height();
                if (inside <= area->height() + 2) continue;
                const QPointF at = area->mapToScene(QPointF(area->width() / 2, area->height() / 2));
                for (int n = 0; n < 60; ++n) {
                    QWheelEvent down(at, app.window->mapToGlobal(at), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                    QCoreApplication::sendEvent(app.window, &down);
                }
                pump(60);
                INFO(where.toStdString() << ": " << Whole::nameOf(area).toStdString() << ", " << inside << " of content in " << area->height());
                CHECK(area->property("contentY").toDouble() + area->height() + 40 >= inside);   // 40: the space under the last line
                area->setProperty("contentY", 0);
                ++scrolled;
            }
        });
    });
    CHECK(scrolled >= 10);   // the pages were really tried
}

TEST_CASE("no control is cut off, at the window sizes people have", "[ui][whole]") {
    const Kept kept;
    App app(wizard());
    const Whole whole(app);
    const auto check = [&](const QString& where, QQuickItem* root = nullptr) {
        for (const QString& line : whole.look(root)) {
            INFO(where.toStdString() << ": " << line.toStdString());
            CHECK_FALSE(line.startsWith(QStringLiteral("CUT")));
        }
    };
    SECTION("the pages") {
        toEachPage(app, [&](const char* page) { atRealSizes(app, page, [&](const QString& where) { check(where); }); });
    }
    SECTION("the builder's steps") {
        go(app, "navBuilder");
        QObject* flow = builderFlow(app);
        for (const auto& [name, value] :
             {std::pair{"raceId", "human"}, {"classId", "wizard"}, {"backgroundId", "acolyte"}, {"charName", "Oswin of the Seven Lanterns"}})
            flow->setProperty(name, value);
        flow->setProperty("level", 5);
        for (const char* step : {"basics", "species", "class", "background", "scores", "skills", "equipment", "spells"}) {
            QMetaObject::invokeMethod(flow, "goTo", Q_ARG(QVariant, QString::fromLatin1(step)));
            atRealSizes(app, step, [&](const QString& where) {
                check(where);
                for (const QString& line : whole.look()) {
                    INFO(where.toStdString() << ": " << line.toStdString());
                    CHECK_FALSE(line.startsWith(QStringLiteral("DOTS")));
                }
            });
        }
    }
    SECTION("the homebrew forms, with the preview beside them") {
        go(app, "navHomebrew");
        QQuickItem* page = app.wait(QStringLiteral("homebrewPage"));
        app.window->resize(kSizes.first());
        for (const char* type : {"race", "class", "feat"}) {
            REQUIRE(QMetaObject::invokeMethod(page, "startNew", Q_ARG(QVariant, QString::fromLatin1(type))));
            pump(200);
            if (!page->property("showPreview").toBool()) app.clickText(QStringLiteral("Show preview"));   // it stays on for the next form
            atRealSizes(app, type, [&](const QString& where) {
                check(where);
                CHECK_FALSE(app.wait(QStringLiteral("kindLine"))->property("truncated").toBool());
            });
        }
    }
    SECTION("whose turn it is, in a fight of many with long names") {
        go(app, "navLiveplay");
        auto* fight = app.wait(QStringLiteral("livePlayPage"))->findChild<EncounterViewModel*>();
        REQUIRE(fight);
        fight->addMonster(QStringLiteral("goblin"), 17);
        fight->rollInitiative(false);
        fight->nextTurn();
        atRealSizes(app, "a fight", [&](const QString& where) {
            check(where);
            QQuickItem* line = app.wait(QStringLiteral("fightLine"));
            INFO(line->property("text").toString().toStdString());
            CHECK_FALSE(line->property("truncated").toBool());
            CHECK(line->mapToItem(line->parentItem()->parentItem(), QPointF(0, line->height())).y() <= line->parentItem()->parentItem()->height());
        });
    }
    SECTION("a fight being prepared, with reinforcements in waves") {   // the monster's buttons were pushed off the side by the names of the waves
        fillCampaign(app);
        go(app, "navCampaigns");
        app.click(app.wait(QStringLiteral("prepareFight")));
        pump(200);
        app.type(QStringLiteral("fightSearch"), QStringLiteral("goblin"));
        pump(200);
        app.click(app.wait(QStringLiteral("fightAddMonster")));
        for (int wave = 0; wave < 3; ++wave) app.click(app.wait(QStringLiteral("fightAddWave")));
        pump(200);
        app.clickIn(QStringLiteral("waveTrigger"), QStringLiteral("At a round"));
        atRealSizes(app, "Prepare a fight", [&](const QString& where) {
            check(where);
            QQuickItem* form = app.wait(QStringLiteral("prepareFightDialog"));
            for (const char* name : {"fightCountPlus", "fightRemove", "waveRemove", "fightAddMonster"}) {
                QQuickItem* button = app.wait(QString::fromLatin1(name));
                INFO(where.toStdString() << ": " << name);
                CHECK(button->mapToItem(form, QPointF(button->width(), 0)).x() <= form->width());
            }
        });
    }
    SECTION("the dialogs that were cut") {   // their buttons ran off the side, or a low window cut the last ones
        go(app, "navLiveplay");
        for (const char* dialog : {"Add combatants", "Secret roll"}) {
            app.window->resize(kSizes.first());
            app.clickText(QString::fromLatin1(dialog));
            pump(300);
            atRealSizes(app, dialog, [&](const QString& where) { check(where); });
            QTest::keyClick(app.window, Qt::Key_Escape);
            pump(300);
        }
    }
}
