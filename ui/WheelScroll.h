#pragma once

#include <QObject>

class QQuickItem;

// Mouse-wheel scrolling for every scrollable area of a window. Qt Quick's own Flickable moves a small, kinetic step per wheel notch,
// which on a desktop mouse feels slow next to other programs. This takes a plain wheel notch (not a touchpad, which already scrolls by
// pixels, and not Ctrl/Shift combinations) and moves the nearest scrollable area under the pointer a fixed distance at once, chaining to the
// next one out when that one is at its end, as a browser does.
class WheelScroll : public QObject {
    Q_OBJECT
public:
    // `pixelsPerNotch`: how far one notch (120 units) moves, in logical pixels; <= 0 reads GRIMOIRE_WHEEL_PX (default 120)
    explicit WheelScroll(QObject* parent = nullptr, double pixelsPerNotch = 0);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    bool scrollUnder(QQuickItem* root, const QPointF& position, int delta);
    double pixelsPerNotch_;
};
