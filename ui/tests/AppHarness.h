// What every application test shares: the real window (Main.qml and everything under it) started in an offscreen platform, and the ways a
// person acts on it, which are to look for what is drawn, click it and type into it.
#pragma once
#include "ui/AppContext.h"
#include "ui/CharacterViewModel.h"
#include "ui/tests/UiSupport.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QQmlApplicationEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QThread>
#include <QtTest/QtTest>

#include <algorithm>
#include <functional>

namespace apptest {

inline void pump(int ms) {
    QElapsedTimer t;
    t.start();
    do {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        QThread::msleep(2);
    } while (t.elapsed() < ms);
}

inline bool waitFor(const std::function<bool()>& ready, int ms = 4000) {
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
        if (ready()) return true;
        QThread::msleep(5);
    }
    return ready();
}

// the window, and the ways a person acts on it
struct App {
    QQmlApplicationEngine engine;
    QQuickWindow* window = nullptr;
    bool failed = false;

    // `startup`: a character file the window opens as the program does when one is handed to it
    // `page`: the page the window opens on ("builder", "homebrew", ...), as the program's own debug switch names it
    explicit App(const QUrl& startup = QUrl(), const QString& page = QString()) {
        installAppContext(engine, startup, page);
        QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, [this] { failed = true; });
        engine.loadFromModule("Grimoire", "Main");
        REQUIRE_FALSE(failed);
        REQUIRE_FALSE(engine.rootObjects().isEmpty());
        window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
        REQUIRE(window != nullptr);
        window->resize(1500, 1400);
        window->show();
        window->requestActivate();
        REQUIRE(QTest::qWaitForWindowExposed(window));
        pump(300);
    }

    // the first item with this objectName that is actually showing
    QQuickItem* find(const QString& name, QQuickItem* from = nullptr) const {
        QQuickItem* root = from ? from : window->contentItem();
        std::function<QQuickItem*(QQuickItem*)> walk = [&](QQuickItem* item) -> QQuickItem* {
            if (item->objectName() == name && item->isVisible()) return item;
            for (QQuickItem* child : item->childItems()) {
                if (QQuickItem* hit = walk(child)) return hit;
            }
            return nullptr;
        };
        return walk(root);
    }
    // the first item with this objectName, showing or not (for reaching an object the page keeps, such as its view model)
    QQuickItem* findAny(const QString& name) const {
        std::function<QQuickItem*(QQuickItem*)> walk = [&](QQuickItem* item) -> QQuickItem* {
            if (item->objectName() == name) return item;
            for (QQuickItem* child : item->childItems()) {
                if (QQuickItem* hit = walk(child)) return hit;
            }
            return nullptr;
        };
        return walk(window->contentItem());
    }
    // the first showing item whose own text is exactly this (a button label, a chip, a heading)
    QQuickItem* findText(const QString& text, QQuickItem* within = nullptr) const {
        std::function<QQuickItem*(QQuickItem*)> walk = [&](QQuickItem* item) -> QQuickItem* {
            if (item->isVisible() && item->width() > 0 && item->property("text").isValid() && item->property("text").toString() == text) return item;
            for (QQuickItem* child : item->childItems()) {
                if (QQuickItem* hit = walk(child)) return hit;
            }
            return nullptr;
        };
        return walk(within ? within : window->contentItem());
    }
    [[maybe_unused]] QQuickItem* wait(const QString& name, int ms = 4000) {
        QQuickItem* item = nullptr;
        waitFor([&] { return (item = find(name)) != nullptr; }, ms);
        INFO("looking for " << name.toStdString());
        REQUIRE(item != nullptr);
        return item;
    }
    bool shown(const QString& name) const { return find(name) != nullptr; }
    // the spell filters are folded away until asked for (D10): opens them when they are not open, so a test can reach the chips
    void openSpellFilters() {
        if (!shown(QStringLiteral("spellFilterBody"))) click(wait(QStringLiteral("spellFiltersToggle")));
        pump(150);
    }
    QString text(const QString& name) const {
        QQuickItem* item = find(name);
        return item ? item->property("text").toString() : QString();
    }

    // scroll whatever scrolls it into view
    void reveal(QQuickItem* item) {
        for (QQuickItem* p = item->parentItem(); p; p = p->parentItem()) {
            if (!p->inherits("QQuickFlickable")) continue;
            auto* content = p->property("contentItem").value<QQuickItem*>();
            if (!content) continue;
            const double y = item->mapToItem(content, QPointF(0, 0)).y();
            const double top = p->property("contentY").toDouble(), viewport = p->height();
            if (y < top + 20 || y + item->height() > top + viewport - 20) {
                // no further than a person can: two pages that could not scroll at all passed every test while this used the content's own extent
                const double first = p->property("originY").toDouble();   // above 0 in a list with a header
                const double last = std::max(first, first + p->property("contentHeight").toDouble() - viewport);
                p->setProperty("contentY", std::clamp(y - 80, first, last));
                pump(80);
            }
        }
    }
    void click(QQuickItem* item) {
        REQUIRE(item != nullptr);
        reveal(item);
        const QPointF at = item->mapToScene(QPointF(item->width() / 2, item->height() / 2));
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, at.toPoint());
        pump(120);
    }
    void click(const QString& name) { click(wait(name)); }
    void clickText(const QString& label) {
        QQuickItem* item = nullptr;
        waitFor([&] { return (item = findText(label)) != nullptr; });
        INFO("looking for the label " << label.toStdString());
        REQUIRE(item != nullptr);
        click(item);
    }
    // click the option of a row of chips (or any named control) that carries this label
    void clickIn(const QString& name, const QString& label) {
        QQuickItem* group = wait(name);
        QQuickItem* item = nullptr;
        waitFor([&] { return (item = findText(label, group)) != nullptr; });
        INFO("looking for " << label.toStdString() << " in " << name.toStdString());
        REQUIRE(item != nullptr);
        click(item);
    }
    // click a field, replace what it holds with this, as typed
    void type(const QString& name, const QString& text) {
        QQuickItem* field = wait(name);
        click(field);
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        if (text.isEmpty()) QTest::keyClick(window, Qt::Key_Delete);
        else {
            const QByteArray typed = text.toLatin1();   // everything a test types is plain ASCII
            for (char c : typed) QTest::keyClick(window, c);
        }
        pump(120);
    }
};

// the view model behind the character sheet now on screen
inline CharacterViewModel* viewModelOf(App& app) {
    QQuickItem* sheet = app.findAny(QStringLiteral("characterSheet"));
    REQUIRE(sheet != nullptr);
    auto* vm = qobject_cast<CharacterViewModel*>(sheet->property("viewModel").value<QObject*>());
    REQUIRE(vm != nullptr);
    return vm;
}

// what the character builder knows and does (its BuilderFlow): the state and the steps the builder page shows
inline QObject* builderFlow(QQuickItem* builderPage) {
    REQUIRE(builderPage != nullptr);
    QObject* flow = builderPage->property("flow").value<QObject*>();
    REQUIRE(flow != nullptr);
    return flow;
}
inline QObject* builderFlow(App& app) { return builderFlow(app.wait(QStringLiteral("builderPage"))); }

// the level-5 wizard of the phone app's own fixtures
inline QUrl wizard() { return QUrl::fromLocalFile(QStringLiteral(GRIMOIRE_FIXTURES_DIR "/characters/TEST-Wizard-5.json")); }

inline QByteArray readAll(const QString& path) {
    QFile f(path);
    REQUIRE(f.open(QIODevice::ReadOnly));
    return f.readAll();
}

}   // namespace apptest
