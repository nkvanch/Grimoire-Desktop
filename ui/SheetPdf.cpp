#include "ui/SheetPdf.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPageSize>
#include <QPen>
#include <QPainter>
#include <QPdfWriter>
#include <QPolygonF>
#include <QSaveFile>
#include <QStringList>

#include <algorithm>
#include <cmath>

namespace grimoire::sheetpdf {

namespace {

constexpr double kW = 612, kH = 792, kM = 40, kContent = kW - 2 * kM;   // US Letter in points, with a 40 pt margin
constexpr double kBottom = kH - kM - 8;                                 // the page's text stops here, above the footer

enum class Mark {
    Circle,
    Diamond,
    Square,
};
enum class Cell {
    Double,
    Round,
    Plain,
};

struct Look {
    QString id;
    QColor ink, dim, accent, gold, tint, hair;
    QStringList body, display;
    Mark mark = Mark::Circle;
    Cell cell = Cell::Plain;
    bool centeredHead = false, frame = false, topBar = false, smallCaps = false;
};

Look lookFor(const QString& id) {
    Look l;
    l.id = id;
    if (id == "astrolabe") {
        l.ink = "#1B1F4B";
        l.dim = "#4B5080";
        l.accent = "#A85705";
        l.gold = "#A85705";
        l.tint = "#F1F2FA";
        l.hair = "#D9DCEF";
        l.body = {"Segoe UI", "Roboto", "Arial", "sans-serif"};
        l.display = {"Segoe UI Semibold", "Segoe UI", "Arial", "sans-serif"};
        l.mark = Mark::Circle;
        l.cell = Cell::Round;
    } else if (id == "ledger") {
        l.ink = "#16181D";
        l.dim = "#5B616E";
        l.accent = "#C8371B";
        l.gold = "#C8371B";
        l.tint = "#F4F5F7";
        l.hair = "#E3E5E9";
        l.body = {"Arial", "Helvetica Neue", "Roboto", "sans-serif"};
        l.display = {"Arial", "Helvetica Neue", "sans-serif"};
        l.mark = Mark::Circle;
        l.cell = Cell::Plain;
        l.topBar = true;
    } else {
        l.id = "illuminated";
        l.ink = "#1E1A16";
        l.dim = "#5F564C";
        l.accent = "#9E2B25";
        l.gold = "#8A6A1F";
        l.tint = "#F7F2E8";
        l.hair = "#BDB4A6";
        l.body = {"Georgia", "Noto Serif", "Times New Roman", "serif"};
        l.display = {"Georgia", "Noto Serif", "Times New Roman", "serif"};
        l.mark = Mark::Diamond;
        l.cell = Cell::Double;
        l.centeredHead = true;
        l.frame = true;
        l.smallCaps = true;
    }
    return l;
}

QString S(const OrderedJson& o, const char* key) {
    if (!o.is_object()) return {};
    const auto it = o.find(key);
    if (it == o.end()) return {};
    if (it->is_string()) return QString::fromStdString(it->get<std::string>());
    if (it->is_number_integer()) return QString::number(it->get<long long>());
    if (it->is_number()) return QString::number(it->get<double>());
    return {};
}

bool B(const OrderedJson& o, const char* key) { return flagMember(o, key, false); }

const OrderedJson& arr(const OrderedJson& o, const char* key) {
    static const OrderedJson none = OrderedJson::array();
    if (!o.is_object()) return none;
    const auto it = o.find(key);
    return it != o.end() && it->is_array() ? *it : none;
}

QString clip(const QString& text, int max) {
    const QString t = text.simplified();
    if (t.size() <= max) return t;
    QString cut = t.left(max);
    const int space = cut.lastIndexOf(' ');
    cut = cut.left(std::max(space, max - 20));
    while (!cut.isEmpty() && QStringLiteral(" ,;:.").contains(cut.back())) cut.chop(1);
    return cut + QStringLiteral("…");
}

// The painting of one sheet: a page at a time, with a flowing cursor for the second page.
class Sheet {
public:
    Sheet(QPdfWriter& writer, QPainter& painter, const Look& look) : writer_(writer), p_(painter), look_(look) { decorate(); }

    QFont font(bool display, double pt, bool bold = false, bool italic = false) const {
        QFont f;
        f.setFamilies(display ? look_.display : look_.body);
        f.setPointSizeF(pt);
        f.setBold(bold);
        f.setItalic(italic);
        return f;
    }
    QFont head(double pt) const {
        QFont f = font(true, pt, true);
        if (look_.smallCaps) f.setCapitalization(QFont::SmallCaps);
        else {
            f.setCapitalization(QFont::AllUppercase);
            f.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
        }
        return f;
    }

    // metrics on the PDF's own device: the screen's resolution would measure the text a third too big
    QFontMetricsF metrics(const QFont& f) const { return QFontMetricsF(f, p_.device()); }

    void text(const QString& s, const QFont& f, const QColor& c, const QRectF& r, int flags = Qt::AlignLeft | Qt::AlignVCenter) {
        p_.setFont(f);
        p_.setPen(c);
        p_.drawText(r, flags | Qt::TextSingleLine, metrics(f).elidedText(s, Qt::ElideRight, r.width()));
    }
    double heightOf(const QString& s, const QFont& f, double w) const { return metrics(f).boundingRect(QRectF(0, 0, w, 100000), Qt::TextWordWrap, s).height(); }

    // a wrapped paragraph at the cursor; returns nothing, moves y
    void paragraph(const QString& text, const QFont& f, double x, double w, const QColor& c) {
        QString s = text;
        const double room = kBottom - y;
        if (room < metrics(f).height()) return;   // nothing fits below
        if (heightOf(s, f, w) > room) {
            // the page's room is the limit: the most that fits, and an ellipsis (page 2 has the rest where it is kept in full)
            int lo = 0, hi = static_cast<int>(s.size());
            while (lo < hi) {
                const int mid = (lo + hi + 1) / 2;
                if (heightOf(s.left(mid).trimmed() + QStringLiteral("…"), f, w) <= room) lo = mid;
                else hi = mid - 1;
            }
            s = s.left(lo).trimmed() + QStringLiteral("…");
        }
        const double h = heightOf(s, f, w);
        p_.setFont(f);
        p_.setPen(c);
        p_.drawText(QRectF(x, y, w, h + 2), Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, s);
        y += h + 3;
    }

    // text that may be longer than what is left of the page: it fills a page and goes on to the next
    void flowing(const QString& s, const QFont& f, double x, double w, const QColor& c) {
        QStringList words =
            QString(s).replace(QLatin1Char(10), QStringLiteral("\n ")).split(' ');   // a line break is its own word, so a list of short lines can be split
        int from = 0;
        while (from < words.size()) {
            const double room = kBottom - y;
            if (room < metrics(f).height() + 2) {
                newPage();
                continue;
            }
            int lo = from, hi = static_cast<int>(std::min<qsizetype>(words.size(), from + 1500));   // a page holds far fewer words than that
            // the most words from `from` that fit in `room`
            while (lo < hi) {
                const int mid = (lo + hi + 1) / 2;
                if (heightOf(words.mid(from, mid - from).join(' '), f, w) <= room) lo = mid;
                else hi = mid - 1;
            }
            const int take = std::max(lo, from + 1) - from;   // always make progress, even for one word that does not fit
            paragraph(words.mid(from, take).join(' '), f, x, w, c);
            from += take;
            if (from < words.size()) newPage();
        }
    }

    void markAt(QPointF centre, double r, bool on, bool twice = false) {
        p_.setPen(QPen(look_.ink, 0.9));
        p_.setBrush(on ? look_.accent : QBrush(Qt::NoBrush));
        auto shape = [&](double rr) {
            if (look_.mark == Mark::Diamond)
                p_.drawPolygon(
                    QPolygonF({{centre.x(), centre.y() - rr}, {centre.x() + rr, centre.y()}, {centre.x(), centre.y() + rr}, {centre.x() - rr, centre.y()}}));
            else if (look_.mark == Mark::Square) p_.drawRect(QRectF(centre.x() - rr, centre.y() - rr, 2 * rr, 2 * rr));
            else p_.drawEllipse(centre, rr, rr);
        };
        shape(r);
        if (twice) {
            p_.setBrush(Qt::NoBrush);
            shape(r + 2.2);
        }
        p_.setBrush(Qt::NoBrush);
    }

    void box(const QRectF& r, bool filled = false) {
        if (look_.cell == Cell::Round) {
            p_.setPen(QPen(look_.hair, 0.8));
            p_.setBrush(look_.tint);
            p_.drawRoundedRect(r, 12, 12);
        } else if (look_.cell == Cell::Double) {
            p_.setPen(QPen(look_.ink, 1.3));
            p_.setBrush(filled ? look_.tint : QBrush(Qt::NoBrush));
            p_.drawRect(r);
            p_.setPen(QPen(look_.ink, 0.5));
            p_.setBrush(Qt::NoBrush);
            p_.drawRect(r.adjusted(2.5, 2.5, -2.5, -2.5));
        } else {
            p_.setPen(QPen(look_.ink, 1.0));
            p_.setBrush(filled ? look_.tint : QBrush(Qt::NoBrush));
            p_.drawRect(r);
        }
        p_.setBrush(Qt::NoBrush);
    }

    void rule(double x1, double x2, double yy, const QColor& c, double w = 0.6) {
        p_.setPen(QPen(c, w));
        p_.drawLine(QPointF(x1, yy), QPointF(x2, yy));
    }

    // a section heading with its rule; moves y below it
    void heading(const QString& title, double x, double w, const QString& note = QString()) {
        if (y + 40 > kBottom) {
            y = kBottom;
            return;
        }   // no room for it and a line of text: page 1 stops here, page 2 has everything in full
        text(title, head(10.5), look_.accent, QRectF(x, y, w, 14));
        if (!note.isEmpty()) text(note, font(false, 8.5, false, true), look_.dim, QRectF(x + w * 0.38, y, w * 0.62, 14), Qt::AlignRight | Qt::AlignVCenter);
        if (look_.cell == Cell::Double) {
            rule(x, x + w, y + 15.5, look_.ink, 0.5);
            rule(x, x + w, y + 17.5, look_.ink, 0.5);
        } else {
            rule(x, x + w, y + 16, look_.cell == Cell::Round ? look_.hair : look_.ink, 0.8);
        }
        y += 22;
    }

    void ensure(double h) {
        if (y + h > kBottom) newPage();
    }

    void newPage() {
        footer();
        writer_.newPage();
        ++pages;
        decorate();
        y = kM;
    }

    void finish() { footer(); }

    double y = kM;
    int pages = 1;
    const Look& look() const { return look_; }
    QPainter& painter() { return p_; }

private:
    void decorate() {
        if (look_.frame) {
            p_.setBrush(Qt::NoBrush);
            p_.setPen(QPen(look_.ink, 1.4));
            p_.drawRect(QRectF(22, 22, kW - 44, kH - 44));
            p_.setPen(QPen(look_.gold, 0.6));
            p_.drawRect(QRectF(26, 26, kW - 52, kH - 52));
        }
        if (look_.topBar) {
            p_.setPen(Qt::NoPen);
            p_.setBrush(look_.accent);
            p_.drawRect(QRectF(kM, 28, kContent, 4));
            p_.setBrush(Qt::NoBrush);
        }
    }

    void footer() {
        rule(kM, kW - kM, kH - kM + 2, look_.hair, 0.6);
        const QFont f = font(false, 7.5, false, true);
        text(QStringLiteral("Made with Grimoire"), f, look_.dim, QRectF(kM, kH - kM + 4, kContent / 2, 12));
        text(QStringLiteral("Page %1").arg(pages), f, look_.dim, QRectF(kM + kContent / 2, kH - kM + 4, kContent / 2, 12), Qt::AlignRight | Qt::AlignVCenter);
    }

    QPdfWriter& writer_;
    QPainter& p_;
    Look look_;
};

// page 1's right column, beside the skills: attacks, spellcasting, features and equipment, each cut short with a pointer to page 2
void drawPage1RightColumn(Sheet& s, const OrderedJson& m, const Look& look, double colTop, double lw) {
    s.y = colTop;
    const double rx = kM + lw + 18, rw = kContent - lw - 18;
    s.heading(QStringLiteral("Attacks"), rx, rw);
    if (arr(m, "attacks").empty()) {
        s.text(QStringLiteral("No weapon in hand."), s.font(false, 9, false, true), look.dim, QRectF(rx, s.y, rw, 14));
        s.y += 16;
    } else {
        const double cx[] = {0, 128, 176, 288}, cwid[] = {126, 40, 106, rw - 288};
        const char* heads[] = {"Name", "To hit", "Damage", "Kind"};
        for (int c = 0; c < 4; ++c)
            s.text(QString::fromLatin1(heads[c]), s.font(false, 7.5, false, true), look.dim, QRectF(rx + cx[c], s.y, cwid[c], 12),
                   c == 1 ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter);
        s.y += 13;
        int shown = 0;
        for (const auto& a : arr(m, "attacks")) {
            if (++shown > 5) break;
            const QString cells[] = {S(a, "name"), S(a, "hit"), S(a, "damage"), S(a, "kind")};
            for (int c = 0; c < 4; ++c)
                s.text(cells[c], s.font(false, 9, c == 0), look.ink, QRectF(rx + cx[c], s.y, cwid[c], 13),
                       c == 1 ? Qt::AlignRight | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter);
            s.rule(rx, rx + rw, s.y + 13.5, look.hair, 0.5);
            s.y += 14;
        }
        if (arr(m, "attacks").size() > 5)
            s.paragraph(QStringLiteral("%1 more on page 2.").arg(arr(m, "attacks").size() - 5), s.font(false, 8.5, false, true), rx, rw, look.dim);
        s.y += 4;
    }
    const OrderedJson& casting = m.contains("casting") ? m["casting"] : OrderedJson();
    if (casting.is_object()) {
        s.heading(QStringLiteral("Spellcasting"), rx, rw,
                  S(casting, "ability").toUpper() + QStringLiteral(" · save DC ") + S(casting, "dc") + QStringLiteral(" · attack ") + S(casting, "attack"));
        QStringList cantrips, spells;
        for (const auto& c : arr(casting, "cantrips"))
            if (c.is_string()) cantrips << QString::fromStdString(c.get<std::string>());
        for (const auto& c : arr(casting, "spells"))
            if (c.is_string()) spells << QString::fromStdString(c.get<std::string>());
        if (!cantrips.isEmpty()) s.paragraph(QStringLiteral("Cantrips: ") + clip(cantrips.join(", "), 220), s.font(false, 9), rx, rw, look.ink);
        if (!spells.isEmpty())
            s.paragraph(QStringLiteral("Spells: ") + clip(spells.join(", "), 320) +
                            (spells.join(", ").size() > 320 ? QStringLiteral(" (all on page 2)") : QString()),
                        s.font(false, 9), rx, rw, look.ink);
        s.y += 4;
    }
    {
        s.heading(QStringLiteral("Features and Traits"), rx, rw);
        int shown = 0;
        bool cut = false;
        const auto& features = arr(m, "features");
        for (const auto& f : features) {
            if (++shown > 5) {
                cut = true;
                break;
            }
            const QString full = S(f, "text").simplified();
            if (full.size() > 100) cut = true;
            s.paragraph(clip(S(f, "name"), 40) + QStringLiteral(". ") + clip(full, 100), s.font(false, 9), rx, rw, look.ink);
        }
        if (features.empty()) s.paragraph(QStringLiteral("—"), s.font(false, 9), rx, rw, look.dim);
        if (cut) s.paragraph(QStringLiteral("In full on page 2."), s.font(false, 8.5, false, true), rx, rw, look.dim);
        s.y += 4;
    }
    {
        s.heading(QStringLiteral("Equipment"), rx, rw);
        QStringList names;
        for (const auto& it : arr(m, "items")) names << S(it, "name") + (intMember(it, "qty", 1) > 1 ? QStringLiteral(" ×") + S(it, "qty") : QString());
        QString line = names.isEmpty() ? QStringLiteral("—") : names.mid(0, 14).join(", ");
        if (names.size() > 14) line += QStringLiteral(", and %1 more on page 2").arg(names.size() - 14);
        const OrderedJson& coins = m.contains("coins") ? m["coins"] : OrderedJson();
        QStringList money;
        for (const char* c : {"pp", "gp", "ep", "sp", "cp"})
            if (intMember(coins, c) > 0) money << S(coins, c) + QLatin1Char(' ') + QString::fromLatin1(c);
        s.paragraph(line + (names.isEmpty() ? QString() : QString(QLatin1Char('.'))) +
                        (money.isEmpty() ? QString() : QLatin1Char(' ') + money.join(", ") + QLatin1Char('.')),
                    s.font(false, 9), rx, rw, look.ink);
    }
}

void drawPage1(Sheet& s, const OrderedJson& m) {
    const Look& look = s.look();
    QPainter& p = s.painter();
    const QString name = S(m, "name");
    s.y = look.topBar ? 40 : 36;

    // header: the name, the line under it and the hit point boxes to write on
    const double nameW = look.centeredHead ? kContent : 330;
    QFont nameFont = s.font(true, 30, true);
    while (nameFont.pointSizeF() > 15 && s.metrics(nameFont).horizontalAdvance(name) > nameW) nameFont.setPointSizeF(nameFont.pointSizeF() - 1);
    s.text(name, nameFont, look.ink, QRectF(kM, s.y, nameW, 38), (look.centeredHead ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter);
    s.text(S(m, "meta"), s.font(false, 11.5, false, true), look.dim, QRectF(kM, s.y + 38, nameW, 16),
           (look.centeredHead ? Qt::AlignHCenter : Qt::AlignLeft) | Qt::AlignVCenter);
    if (!look.centeredHead) {
        const double bw = 56, bh = 50, gap = 6;
        const char* labels[] = {"HP MAX", "NOW", "TEMP"};
        for (int i = 0; i < 3; ++i) {
            const QRectF r(kW - kM - 3 * bw - 2 * gap + i * (bw + gap), s.y + 2, bw, bh);
            s.box(r);
            s.text(i == 0 ? S(m, "hpMax") : QString(), s.font(true, 20, true), i == 0 ? look.accent : look.ink, r.adjusted(0, 4, 0, -14), Qt::AlignCenter);
            s.text(QString::fromLatin1(labels[i]), s.font(false, 6.5), look.dim, QRectF(r.left(), r.bottom() - 13, r.width(), 11), Qt::AlignCenter);
        }
    }
    s.y += 62;
    if (look.centeredHead) {
        s.rule(kM + 20, kW / 2 - 12, s.y - 4, look.ink, 0.8);
        s.rule(kW / 2 + 12, kW - kM - 20, s.y - 4, look.ink, 0.8);
        s.markAt(QPointF(kW / 2, s.y - 4), 3.5, true);
    }

    // the six ability scores, then the numbers fights use
    const double gap = 8, cw = (kContent - 5 * gap) / 6.0;
    int i = 0;
    for (const auto& a : arr(m, "abilities")) {
        const QRectF r(kM + i * (cw + gap), s.y, cw, 76);
        s.box(r);
        const QFont labelFont = s.font(true, look.centeredHead ? 8.5 : 9, true);
        const QString label = look.centeredHead && s.metrics(labelFont).horizontalAdvance(S(a, "label")) <= r.width() - 8
                                  ? S(a, "label")
                                  : S(a, "key");   // the key when the name does not fit
        s.text(label, labelFont, look.dim, QRectF(r.left(), r.top() + 5, r.width(), 12), Qt::AlignCenter);
        s.text(S(a, "mod"), s.font(true, 24, true), look.ink, QRectF(r.left(), r.top() + 18, r.width(), 30), Qt::AlignCenter);
        s.text(QStringLiteral("score ") + S(a, "score"), s.font(false, 8), look.dim, QRectF(r.left(), r.top() + 48, r.width(), 11), Qt::AlignCenter);
        s.markAt(QPointF(r.left() + 13, r.bottom() - 9), 2.8, B(a, "saveProf"));
        s.text(QStringLiteral("save ") + S(a, "save"), s.font(false, 8), look.ink, QRectF(r.left() + 20, r.bottom() - 15, r.width() - 22, 12));
        ++i;
    }
    s.y += 76 + 10;
    struct Fact {
        const char* label;
        QString value;
    };
    const Fact facts[] = {{"ARMOR CLASS", S(m, "ac")},   {"INITIATIVE", S(m, "initiative")}, {"SPEED", S(m, "speed") + QStringLiteral(" ft")},
                          {"PROFICIENCY", S(m, "prof")}, {"HIT DICE", S(m, "hitDice")},      {"PASSIVE PERC.", S(m, "passive")}};
    i = 0;
    for (const auto& f : facts) {
        const QRectF r(kM + i * (cw + gap), s.y, cw, 42);
        s.box(r, true);
        s.text(f.value, s.font(true, 17, true), look.ink, QRectF(r.left(), r.top() + 3, r.width(), 24), Qt::AlignCenter);
        s.text(QString::fromLatin1(f.label), s.font(false, 6.5), look.dim, QRectF(r.left(), r.bottom() - 14, r.width(), 11), Qt::AlignCenter);
        ++i;
    }
    s.y += 42 + 14;
    const double colTop = s.y;

    // left column: skills and death saves
    const double lx = kM, lw = 190;
    s.heading(QStringLiteral("Skills"), lx, lw);
    for (const auto& k : arr(m, "skills")) {
        s.markAt(QPointF(lx + 5, s.y + 7), 2.8, B(k, "prof"), B(k, "expert"));
        s.text(S(k, "name"), s.font(false, 9), look.ink, QRectF(lx + 14, s.y, lw - 74, 14));
        s.text(S(k, "ability"), s.font(false, 7), look.dim, QRectF(lx + lw - 56, s.y, 28, 14), Qt::AlignRight | Qt::AlignVCenter);
        s.text(S(k, "mod"), s.font(true, 9, true), look.ink, QRectF(lx + lw - 26, s.y, 26, 14), Qt::AlignRight | Qt::AlignVCenter);
        s.rule(lx, lx + lw, s.y + 14.5, look.hair, 0.5);
        s.y += 15;
    }
    s.y += 8;
    for (const char* label : {"Death saves, passed", "Death saves, failed"}) {
        s.text(QString::fromLatin1(label), s.font(false, 9), look.ink, QRectF(lx, s.y, lw - 56, 16));
        for (int k = 0; k < 3; ++k) s.markAt(QPointF(lx + lw - 46 + k * 18, s.y + 8), 5, false);
        s.y += 19;
    }

    // right column: attacks, spellcasting, features, equipment
    drawPage1RightColumn(s, m, look, colTop, lw);
    (void)p;
}

void drawPage2(Sheet& s, const OrderedJson& m) {
    const Look& look = s.look();
    s.newPage();
    const OrderedJson& casting = m.contains("casting") ? m["casting"] : OrderedJson();
    const bool casts = casting.is_object();
    s.y = look.topBar ? 40 : 36;
    s.text(S(m, "name") + QStringLiteral(" · ") + S(m, "meta"), s.font(false, 10, false, true), look.dim, QRectF(kM, s.y, kContent, 14),
           look.centeredHead ? Qt::AlignHCenter | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter);
    s.y += 16;
    s.text(casts ? QStringLiteral("Spells and Gear") : QStringLiteral("Gear and Notes"), s.font(true, 24, true), look.ink, QRectF(kM, s.y, kContent, 32),
           look.centeredHead ? Qt::AlignHCenter | Qt::AlignVCenter : Qt::AlignLeft | Qt::AlignVCenter);
    s.y += 40;

    auto grid = [&](const QStringList& entries, int columns) {
        const double cw = kContent / columns;
        for (int i = 0; i < entries.size(); ++i) {
            if (i % columns == 0) s.ensure(15);
            const int col = i % columns;
            s.text(entries[i], s.font(false, 9), look.ink, QRectF(kM + col * cw, s.y, cw - 8, 14));
            if (col == columns - 1 || i == entries.size() - 1) {
                s.rule(kM, kW - kM, s.y + 14.5, look.hair, 0.5);
                s.y += 15;
            }
        }
    };

    if (arr(m, "attacks").size() > 5) {   // page 1 shows five
        s.ensure(60);
        s.heading(QStringLiteral("Attacks"), kM, kContent);
        QStringList rows;
        for (const auto& a : arr(m, "attacks"))
            rows << S(a, "name") + QStringLiteral("   ") + S(a, "hit") + QStringLiteral("   ") + S(a, "damage") + QStringLiteral("   ") + S(a, "kind");
        grid(rows, 2);
        s.y += 10;
    }

    if (casts) {
        s.ensure(60);
        s.heading(QStringLiteral("Spells"), kM, kContent,
                  S(casting, "ability").toUpper() + QStringLiteral(" · save DC ") + S(casting, "dc") + QStringLiteral(" · attack ") + S(casting, "attack"));
        QStringList cantrips, spells;
        for (const auto& c : arr(casting, "cantrips"))
            if (c.is_string()) cantrips << QString::fromStdString(c.get<std::string>());
        for (const auto& c : arr(casting, "spells"))
            if (c.is_string()) spells << QString::fromStdString(c.get<std::string>());
        if (!cantrips.isEmpty()) {
            s.text(QStringLiteral("Cantrips"), s.head(9), look.dim, QRectF(kM, s.y, kContent, 13));
            s.y += 15;
            grid(cantrips, 3);
        }
        if (!spells.isEmpty()) {
            s.ensure(30);
            s.y += 4;
            s.text(QStringLiteral("Spells known or prepared"), s.head(9), look.dim, QRectF(kM, s.y, kContent, 13));
            s.y += 15;
            grid(spells, 3);
        }
        s.y += 10;
    }

    s.ensure(60);
    s.heading(QStringLiteral("Inventory"), kM, kContent);
    QStringList items;
    for (const auto& it : arr(m, "items")) items << S(it, "name") + (intMember(it, "qty", 1) != 1 ? QStringLiteral(" ×") + S(it, "qty") : QString());
    if (items.isEmpty()) items << QStringLiteral("—");
    grid(items, 2);
    s.y += 6;
    s.ensure(50);
    {
        const double gap = 6, cw = (kContent - 4 * gap) / 5.0;
        const OrderedJson& coins = m.contains("coins") ? m["coins"] : OrderedJson();
        int i = 0;
        for (const char* c : {"cp", "sp", "ep", "gp", "pp"}) {
            const QRectF r(kM + i * (cw + gap), s.y, cw, 36);
            s.box(r);
            s.text(coins.is_object() ? S(coins, c) : QStringLiteral("0"), s.font(true, 14, true), look.ink, QRectF(r.left(), r.top() + 2, r.width(), 20),
                   Qt::AlignCenter);
            s.text(QString::fromLatin1(c).toUpper(), s.font(false, 7), look.dim, QRectF(r.left(), r.bottom() - 13, r.width(), 11), Qt::AlignCenter);
            ++i;
        }
        s.y += 36 + 14;
    }

    if (!arr(m, "profs").empty()) {
        s.ensure(50);
        s.heading(QStringLiteral("Proficiencies and Languages"), kM, kContent);
        for (const auto& pr : arr(m, "profs")) s.flowing(S(pr, "label") + QStringLiteral(". ") + S(pr, "text"), s.font(false, 9), kM, kContent, look.ink);
        s.y += 6;
    }

    s.ensure(80);
    s.heading(QStringLiteral("Notes"), kM, kContent);
    const QString notes = S(m, "notes").trimmed();
    if (!notes.isEmpty()) s.flowing(notes, s.font(false, 9), kM, kContent, look.ink);
    for (int i = 0; i < 6 && s.y + 20 < kBottom; ++i) {
        s.rule(kM, kW - kM, s.y + 18, look.hair, 0.6);
        s.y += 20;
    }
    s.y += 8;

    if (!arr(m, "features").empty()) {
        s.ensure(50);
        s.heading(QStringLiteral("Features and Traits, in Full"), kM, kContent);
        for (const auto& f : arr(m, "features")) {
            s.flowing(S(f, "name") + QStringLiteral(". ") + S(f, "text").simplified(), s.font(false, 9), kM, kContent, look.ink);
            s.y += 2;
        }
    }
}

} // namespace

QList<ThemeInfo> themes() {
    return {{"illuminated", "Illuminated", "Serif type and double rules, like a manuscript"},
            {"astrolabe", "Astrolabe", "Rounded cells in indigo ink"},
            {"ledger", "Ledger", "Plain and modern, the least ink"}};
}

QString normalizedTheme(const QString& id) {
    for (const auto& t : themes())
        if (t.id == id) return id;
    return QStringLiteral("illuminated");
}

int writeSheetPdf(const QString& path, const OrderedJson& model, const QString& theme, QString* error) {
    // written beside the target and put in its place only when whole: a failure leaves an existing file as it was
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error) *error = QStringLiteral("Could not write %1").arg(path);
        return 0;
    }
    QPdfWriter writer(&file);
    writer.setPageSize(QPageSize(QPageSize::Letter));
    writer.setPageMargins(QMarginsF(0, 0, 0, 0));
    writer.setResolution(72);
    writer.setTitle(S(model, "name"));
    writer.setCreator(QStringLiteral("Grimoire"));
    QPainter painter;
    if (!painter.begin(&writer)) {
        if (error) *error = QStringLiteral("Could not write %1").arg(path);
        return 0;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setRenderHint(QPainter::TextAntialiasing);
    int pages = 0;
    try {
        Sheet sheet(writer, painter, lookFor(normalizedTheme(theme)));
        drawPage1(sheet, model);
        drawPage2(sheet, model);
        sheet.finish();
        pages = sheet.pages;
    } catch (const std::exception& e) {   // a model that is not the shape it should be
        painter.end();
        if (error) *error = QStringLiteral("Could not make the sheet: %1").arg(QString::fromUtf8(e.what()));
        return 0;
    }
    painter.end();
    if (!file.commit()) {
        if (error) *error = QStringLiteral("Could not write %1").arg(path);
        return 0;
    }
    return pages;
}

} // namespace grimoire::sheetpdf
