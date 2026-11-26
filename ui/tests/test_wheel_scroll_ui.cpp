// Mouse-wheel scrolling in the real window: one notch moves whatever scrolls under the pointer a whole step, everywhere (found 2026-11-14: some areas
// still crawled at Qt's own small kinetic step, because the wheel handler took them for not scrollable).
#include "ui/tests/AppHarness.h"

#include "ui/WheelScroll.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>

using namespace apptest;

namespace {

void collect(QQuickItem* item, QList<QQuickItem*>& out) {
    if (!item->isVisible()) return;
    if (item->inherits("QQuickFlickable") && item->property("interactive").toBool()) out << item;
    for (QQuickItem* child : item->childItems()) collect(child, out);
}

// how far the content really reaches below the top: a ScrollView may leave contentHeight unset and size its content instead
double extentOf(QQuickItem* flick) {
    auto* content = flick->property("contentItem").value<QQuickItem*>();
    double bottom = 0;
    if (content)
        for (QQuickItem* c : content->childItems())
            if (c->isVisible()) bottom = std::max(bottom, c->y() + c->height());
    return std::max(flick->property("contentHeight").toDouble(), bottom);
}

// every area showing that has at least a notch and a half to scroll, and is not inside another such area (a nested one is reached through its own point)
QList<QQuickItem*> scrollAreas(App& app) {
    QList<QQuickItem*> all;
    collect(app.window->contentItem(), all);
    QList<QQuickItem*> out;
    for (QQuickItem* f : all) {
        if (f->width() < 40 || f->height() < 40) continue;
        if (extentOf(f) - f->height() < 180) continue;
        out << f;
    }
    return out;
}

QPointF pointIn(QQuickItem* f) { return f->mapToScene(QPointF(f->width() / 2, std::min(f->height() / 2, 60.0))); }

// whether the area can be reached: with a dialog open, only what is in that dialog
bool uncovered(App& app, QQuickItem* f) {
    QList<QQuickItem*> dialogs;
    std::function<void(QQuickItem*)> find = [&](QQuickItem* i) {
        if (!i->isVisible()) return;
        if (i->inherits("QQuickPopupItem")) dialogs << i;
        for (QQuickItem* c : i->childItems()) find(c);
    };
    find(app.window->contentItem());
    if (dialogs.isEmpty()) return true;
    for (QQuickItem* p = f; p; p = p->parentItem())
        if (dialogs.contains(p)) return true;
    return false;
}

void wheelAt(App& app, QQuickItem* f, int notches) {
    const QPointF at = pointIn(f);
    for (int i = 0; i < notches; ++i) {
        QWheelEvent wheel(at, app.window->mapToGlobal(at), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(app.window, &wheel);
    }
    pump(400);
}

// the areas a notch did not move exactly the handler's step (Qt's own kinetic scroll moves some other distance), by objectName or class;
// `checked` counts the areas looked at, so a test cannot pass by finding none
QStringList slowAreas(App& app, int* checked = nullptr) {
    QStringList slow;
    for (QQuickItem* f : scrollAreas(app)) {
        if (!uncovered(app, f)) continue;
        if (checked) ++*checked;
        f->setProperty("contentY", f->property("originY").toDouble());
        pump(50);
        const double before = f->property("contentY").toDouble();
        wheelAt(app, f, 1);
        // the notch may have gone to an area nested under the pointer: that counts as moving
        QList<QQuickItem*> inner;
        collect(f, inner);
        double moved = 0;
        for (QQuickItem* g : inner)
            moved = std::max(moved, std::abs(g->property("contentY").toDouble() - (g == f ? before : g->property("originY").toDouble())));
        if (std::abs(moved - 120) > 2)
            slow << (f->objectName().isEmpty() ? QString::fromLatin1(f->metaObject()->className()) + "@" + QString::number(f->mapToScene({0, 0}).y())
                                               : f->objectName()) +
                        " moved " + QString::number(moved);
    }
    return slow;
}

} // namespace

TEST_CASE("one wheel notch moves the character sheet a whole step", "[app][wheel]") {
    App app(wizard());
    app.window->resize(1200, 700);
    app.window->installEventFilter(new WheelScroll(app.window, 120));
    pump(300);
    int checked = 0;
    const QStringList slow = slowAreas(app, &checked);
    REQUIRE(checked > 0);
    INFO(slow.join("; ").toStdString());
    CHECK(slow.isEmpty());
}

TEST_CASE("one wheel notch moves each step of the Builder a whole step", "[app][wheel]") {
    App app(QUrl(), QStringLiteral("builder"));
    app.window->resize(1200, 700);   // a laptop-sized window, where the steps do scroll
    app.window->installEventFilter(new WheelScroll(app.window, 120));
    QQuickItem* page = app.wait("builderPage");
    QStringList slow;
    int checked = 0;
    for (const char* step : {"basics", "species", "class", "background", "scores", "equipment"}) {
        page->setProperty("stepId", QString::fromLatin1(step));
        pump(300);
        for (const QString& s : slowAreas(app, &checked)) slow << QString::fromLatin1(step) + ": " + s;
    }
    REQUIRE(checked > 0);
    INFO(slow.join("; ").toStdString());
    CHECK(slow.isEmpty());
}

TEST_CASE("one wheel notch moves every other page a whole step", "[app][wheel]") {
    QStringList slow;
    int checked = 0;
    for (const char* page : {"campaigns", "homebrew", "library", "live", "about", "settings", "characters"}) {
        App app(QUrl(), QString::fromLatin1(page));
        app.window->resize(1200, 700);
        app.window->installEventFilter(new WheelScroll(app.window, 120));
        pump(400);
        int here = 0;
        for (const QString& s : slowAreas(app, &here)) slow << QString::fromLatin1(page) + ": " + s;
        checked += here;
    }
    REQUIRE(checked > 0);
    INFO(slow.join("; ").toStdString());
    CHECK(slow.isEmpty());
}

// the page keeps up with the wheel: a notch has moved it by the time the next one comes, with no glide afterwards
TEST_CASE("a wheel notch moves the sheet at once, not over a glide", "[app][wheel]") {
    App app(wizard());
    app.window->resize(1200, 700);
    app.window->installEventFilter(new WheelScroll(app.window, 120));
    pump(300);
    QQuickItem* page = nullptr;
    for (QQuickItem* f : scrollAreas(app))
        if (!page || f->height() > page->height()) page = f;
    REQUIRE(page != nullptr);
    const double before = page->property("contentY").toDouble();
    const QPointF at = pointIn(page);
    for (int i = 0; i < 3; ++i) {
        QWheelEvent wheel(at, app.window->mapToGlobal(at), QPoint(), QPoint(0, -120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(app.window, &wheel);
        CHECK(page->property("contentY").toDouble() - before == 120.0 * (i + 1));   // read before any frame or timer has run
    }
}
