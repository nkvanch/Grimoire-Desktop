#include "ui/WheelScroll.h"

#include <QCoreApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <QWheelEvent>

#include <algorithm>

namespace {

// the child at a point, as QQuickItem::childAt finds it, except that the pop-up overlay is looked through where nothing is open on it: a Drawer keeps
// the overlay shown at all times, to catch a swipe from the edge, and it would otherwise stand in front of every page (found 2026-11-15)
QQuickItem* childAtPoint(QQuickItem* parent, const QPointF& local) {
    const QList<QQuickItem*> children = parent->childItems();
    for (auto it = children.crbegin(); it != children.crend(); ++it) {
        QQuickItem* child = *it;
        const QPointF p = child->mapFromItem(parent, local);
        if (!child->isVisible() || !child->contains(p)) continue;
        if (child->inherits("QQuickOverlay") && !child->childAt(p.x(), p.y())) continue;
        return child;
    }
    return nullptr;
}

// the visible, enabled item at a point of `parent` (in its coordinates), as deep as the tree goes
QQuickItem* deepestAt(QQuickItem* parent, const QPointF& point) {
    QQuickItem* current = parent;
    QPointF local = point;
    for (;;) {
        QQuickItem* child = childAtPoint(current, local);
        if (!child) return current;
        local = child->mapFromItem(current, local);
        current = child;
    }
}

// Flickable is private API in Qt 6, so it is read through its properties (a ListView is one too)
double number(const QObject* o, const char* name) { return o->property(name).toDouble(); }

struct Bounds {
    double minY, maxY;
    bool scrolls;
};

Bounds boundsOf(const QObject* f) {
    const double minY = number(f, "originY") - number(f, "topMargin");
    const double maxY = number(f, "originY") + std::max(0.0, number(f, "contentHeight") - number(f, "height")) + number(f, "bottomMargin");
    const bool scrolls = number(f, "contentHeight") + number(f, "topMargin") + number(f, "bottomMargin") > number(f, "height") + 0.5;
    return {minY, maxY, scrolls};
}

} // namespace

WheelScroll::WheelScroll(QObject* parent, double pixelsPerNotch) : QObject(parent), pixelsPerNotch_(pixelsPerNotch) {
    if (pixelsPerNotch_ <= 0) {
        bool ok = false;
        const double fromEnv = qEnvironmentVariable("GRIMOIRE_WHEEL_PX").toDouble(&ok);
        pixelsPerNotch_ = ok && fromEnv > 0 ? fromEnv : 120.0;
    }
}

bool WheelScroll::eventFilter(QObject* watched, QEvent* event) {
    if (event->type() != QEvent::Wheel) return false;
    auto* wheel = static_cast<QWheelEvent*>(event);
    // a touchpad (pixel deltas, scroll phases) and modified wheels (zoom, horizontal) keep Qt's own handling
    if (!wheel->pixelDelta().isNull() || wheel->phase() != Qt::NoScrollPhase || wheel->modifiers() != Qt::NoModifier) return false;
    const int delta = wheel->angleDelta().y();
    if (delta == 0) return false;
    auto* window = qobject_cast<QQuickWindow*>(watched);
    if (!window) return false;
    if (scrollUnder(window->contentItem(), wheel->position(), delta)) {
        event->accept();
        return true;
    }
    return false;
}

bool WheelScroll::scrollUnder(QQuickItem* root, const QPointF& position, int delta) {
    QQuickItem* item = deepestAt(root, position);
    // up the tree to the nearest area that can still move in this direction
    for (QQuickItem* p = item; p; p = p->parentItem()) {
        if (!p->inherits("QQuickFlickable") || !p->isVisible() || !p->property("interactive").toBool()) continue;
        const Bounds b = boundsOf(p);
        if (!b.scrolls) continue;
        const double y = number(p, "contentY");
        const bool towardsTop = delta > 0;
        if ((towardsTop && y - b.minY <= 0.5) || (!towardsTop && b.maxY - y <= 0.5)) continue;

        // straight to the new place: the page keeps up with the wheel however fast it turns (2026-11-14; an eased glide trailed behind it)
        QMetaObject::invokeMethod(p, "cancelFlick");   // a flick in progress would carry on past it
        p->setProperty("contentY", std::clamp(y - static_cast<double>(delta) / 120.0 * pixelsPerNotch_, b.minY, b.maxY));
        return true;
    }
    return false;
}
