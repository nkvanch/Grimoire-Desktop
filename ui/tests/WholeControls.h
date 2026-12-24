// Looks at everything a person can press in the window and says what cannot be seen whole, however they scroll: cut by the window, by a panel or by a
// dialog's edge, partly under another control, or with a label that ends in dots.
#pragma once
#include "ui/tests/AppHarness.h"

#include <QColor>
#include <QMetaObject>
#include <QQuickPaintedItem>
#include <QStringList>

namespace apptest {

struct Whole {
    App& app;
    explicit Whole(App& a) : app(a) {}

    static bool isFlickable(QQuickItem* i) { return i->inherits("QQuickFlickable"); }
    static bool isControl(QQuickItem* i) {
        if (i->objectName() == QStringLiteral("pointerOnly")) return false;   // the window's resize edges lie over everything on purpose
        if (i->inherits("QQuickMouseArea")) return i->isEnabled() && i->property("acceptedButtons").toInt() != 0;
        return i->inherits("QQuickAbstractButton") || i->inherits("QQuickTextInput") || i->inherits("QQuickTextEdit") || i->inherits("QQuickComboBox") ||
               i->inherits("QQuickSlider");
    }
    static QRectF sceneRect(QQuickItem* i) { return i->mapRectToScene(QRectF(0, 0, i->width(), i->height())); }
    static bool within(QQuickItem* i, QQuickItem* outer) {
        for (QQuickItem* p = i; p; p = p->parentItem())
            if (p == outer) return true;
        return false;
    }

    // where the item is on the window, counting a row of a list as scrolled into the list: the list makes its rows as it goes
    static QRectF listed(QQuickItem* item) {
        QRectF r = sceneRect(item);
        for (QQuickItem* p = item->parentItem(); p; p = p->parentItem())
            if (p->inherits("QQuickItemView") && r.height() <= p->height()) {
                const QRectF list = sceneRect(p);
                r.moveTop(std::clamp(r.top(), list.top(), std::max(list.top(), list.bottom() - r.height())));
            }
        return r;
    }

    // as far as a person can scroll: every scrolling area around the item shows as much of it as it can
    static void scrollTo(QQuickItem* item) {
        for (QQuickItem* p = item->parentItem(); p; p = p->parentItem()) {
            if (!isFlickable(p) || p->inherits("QQuickItemView")) continue;
            auto* content = p->property("contentItem").value<QQuickItem*>();
            if (!content || !within(item, content)) continue;
            const QRectF at = content->mapRectFromScene(listed(item));
            const auto place = [&](const char* pos, const char* extentName, const char* originName, double from, double size, double view) {
                const double extent = p->property(extentName).toDouble(), origin = p->property(originName).toDouble();
                const double last = std::max(origin, origin + extent - view);
                double now = p->property(pos).toDouble();
                if (from < now || size > view) now = from;
                else if (from + size > now + view) now = from + size - view;
                p->setProperty(pos, std::clamp(now, origin, last));
            };
            place("contentY", "contentHeight", "originY", at.y(), at.height(), p->height());
            // sideways only where a finger or the mouse can drag it: a ScrollView is not dragged by the mouse, and the wheel goes up and down
            if (p->property("interactive").toBool() && !p->parentItem()->inherits("QQuickScrollView"))
                place("contentX", "contentWidth", "originX", at.x(), at.width(), p->width());
        }
    }

    // what of the item is inside the window, its dialog and every clipping panel
    QRectF seen(QQuickItem* item, QString* by) const {
        QRectF r = listed(item);
        const auto cut = [&](const QRectF& to, const QString& who) {
            const QRectF n = r.intersected(to);
            if ((n.width() < r.width() - 1.0 || n.height() < r.height() - 1.0) && by->isEmpty()) *by = who;
            r = n;
        };
        for (QQuickItem* p = item->parentItem(); p; p = p->parentItem())
            if (p->clip() || p->inherits("QQuickPopupItem")) cut(sceneRect(p), nameOf(p));
        cut(QRectF(0, 0, app.window->width(), app.window->height()), QStringLiteral("window"));
        return r;
    }

    static QString labelOf(QQuickItem* i) {
        for (const char* p : {"text", "name", "placeholderText"})
            if (const QString s = i->property(p).toString(); !s.isEmpty()) return s.left(40);
        std::function<QString(QQuickItem*)> inner = [&](QQuickItem* x) -> QString {
            for (QQuickItem* c : x->childItems()) {
                if (c->inherits("QQuickText") && c->isVisible() && !c->property("text").toString().isEmpty()) return c->property("text").toString().left(40);
                if (const QString s = inner(c); !s.isEmpty()) return s;
            }
            return {};
        };
        return inner(i);
    }
    static QString heard(QQuickItem* i) {   // a bare click area is called what the thing around it is called
        for (QQuickItem* p = i; p; p = p->parentItem())
            if (const QString s = labelOf(p); !s.isEmpty()) return s;
        return {};
    }
    static QString typeOf(QQuickItem* i) {
        QString t = QString::fromLatin1(i->metaObject()->className());
        return t.section(QStringLiteral("_QML"), 0, 0).section(QStringLiteral("_QMLTYPE"), 0, 0);
    }
    static QString nameOf(QQuickItem* i) {
        QString path;
        int n = 0;
        for (QQuickItem* p = i; p && n < 3; p = p->parentItem()) {
            const QString on = p->objectName(), t = typeOf(p);
            if (!on.isEmpty()) {
                path += (n ? QStringLiteral(" < ") : QString()) + QStringLiteral("#") + on;
                ++n;
            } else if (!t.startsWith(QStringLiteral("QQuick"))) {
                path += (n ? QStringLiteral(" < ") : QString()) + t;
                ++n;
            }
        }
        return path.isEmpty() ? typeOf(i) : path;
    }

    // left with no room at all: nothing of it is drawn, so it has no dots either
    static bool squeezedAway(QQuickItem* text) { return !text->property("text").toString().isEmpty() && text->width() < 8 && text->implicitWidth() > 8; }

    void collect(QQuickItem* item, QList<QQuickItem*>& controls, QList<QQuickItem*>& texts) const {
        if (!item->isVisible() || item->opacity() < 0.05) return;
        if (isControl(item) && item->width() > 0 && item->height() > 0) controls << item;
        if (item->inherits("QQuickText") && (item->property("truncated").toBool() || squeezedAway(item))) texts << item;
        for (QQuickItem* c : item->childItems()) collect(c, controls, texts);
    }

    // `root`: the page or dialog to look at; the whole window when null
    QStringList look(QQuickItem* root = nullptr) const {
        QStringList out;
        QList<QQuickItem*> controls, cutTexts;
        collect(root ? root : app.window->contentItem(), controls, cutTexts);
        for (QQuickItem* c : controls) {
            scrollTo(c);
            const QRectF full = sceneRect(c);
            QString by;
            const QRectF part = seen(c, &by);
            // a tall thing in a scrolling panel is seen a piece at a time: only its width has to fit
            const bool tall = [&] {
                for (QQuickItem* p = c->parentItem(); p; p = p->parentItem())
                    if (isFlickable(p) && full.height() > p->height() && p->property("contentHeight").toDouble() > p->height()) return true;
                return false;
            }();
            if (part.width() < full.width() - 1.0 || (!tall && part.height() < full.height() - 1.0))
                out << QStringLiteral("CUT  \"%1\" [%2] %3x%4 shows %5x%6, by %7")
                           .arg(heard(c), nameOf(c))
                           .arg(qRound(full.width()))
                           .arg(qRound(full.height()))
                           .arg(qRound(std::max(0.0, part.width())))
                           .arg(qRound(std::max(0.0, part.height())))
                           .arg(by);
            for (QQuickItem* o : controls) {
                if (o <= c || within(o, c) || within(c, o) || !o->isEnabled() || !c->isEnabled()) continue;   // each pair once
                const QRectF a = sceneRect(o), both = a.intersected(part);
                if (both.width() < 3 || both.height() < 3) continue;
                if (a.adjusted(-1, -1, 1, 1).contains(full) || full.adjusted(-1, -1, 1, 1).contains(a)) continue;   // a button on a card that can be pressed
                QString ignore;
                const QRectF shown = seen(o, &ignore).intersected(part);
                if (shown.width() < 3 || shown.height() < 3) continue;
                if (popupOf(o) != popupOf(c) || (inList(o) && inList(c))) continue;
                out << QStringLiteral("OVER \"%1\" [%2] and \"%3\" [%4] share %5x%6")
                           .arg(heard(c), nameOf(c), heard(o), nameOf(o))
                           .arg(qRound(shown.width()))
                           .arg(qRound(shown.height()));
            }
        }
        for (QQuickItem* t : cutTexts) {
            QQuickItem* owner = nullptr;
            for (QQuickItem* p = t->parentItem(); p && !owner; p = p->parentItem()) {
                if (isControl(p)) owner = p;
                else
                    for (QQuickItem* s : p->childItems())
                        if (isControl(s) && s->width() <= p->width() + 1 && s->height() < 64) {
                            owner = s;
                            break;
                        }
                if (p->height() > 64) break;
            }
            if (owner)
                out << QStringLiteral("DOTS \"%1\" [%2] has %3 of %4")
                           .arg(t->property("text").toString().left(60), nameOf(t))
                           .arg(qRound(t->width()))
                           .arg(qRound(t->implicitWidth()));
        }
        return out;
    }
    static bool inList(QQuickItem* i) {
        for (QQuickItem* p = i; p; p = p->parentItem())
            if (p->inherits("QQuickItemView")) return true;
        return false;
    }
    static QQuickItem* popupOf(QQuickItem* i) {
        for (QQuickItem* p = i; p; p = p->parentItem())
            if (p->inherits("QQuickPopupItem")) return p;
        return nullptr;
    }
};

}   // namespace apptest
