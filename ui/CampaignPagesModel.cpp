#include "ui/CampaignPagesModel.h"
#include "ui/CampaignPictures.h"
#include "ui/CampaignViewModel.h"
#include "ui/TextFile.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QLocale>
#include <QPoint>
#include <QRect>
#include <QSaveFile>
#include <QSet>
#include <QSize>

#include <algorithm>

using namespace grimoire;

namespace {

QString qs(const std::string& s) { return QString::fromStdString(s); }

QString pictureUrl(const std::string& name) {
    const QString path = campaignpictures::pathOf(qs(name));
    return path.isEmpty() ? QString() : QUrl::fromLocalFile(path).toString();
}

// what the campaign already has pages for, in any capitals
QSet<QString> namesIn(const Campaign& c) {
    QSet<QString> names;
    for (const auto& p : c.pages) names << qs(p.name).toCaseFolded();
    return names;
}

QString labelOf(const std::string& kind) {
    if (kind == "page") return QStringLiteral("Page");
    if (kind == "quest") return QStringLiteral("Quest");
    if (kind == "log") return QStringLiteral("Log");
    if (kind == "fight") return QStringLiteral("Fight");
    return QStringLiteral("Notes");
}

// what a new window of the board starts at
QSize sizeFor(const QString& kind) {
    if (kind == QStringLiteral("picture")) return {480, 360};
    if (kind == QStringLiteral("note")) return {260, 200};
    if (kind == QStringLiteral("page")) return {380, 420};
    return {340, 380};
}

// "" or why not
QString writeFile(const QString& path, const std::string& text) {
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly)) return out.errorString();
    out.write(QByteArray::fromStdString(text));
    return out.commit() ? QString() : out.errorString();
}

}   // namespace

CampaignPagesModel::CampaignPagesModel(CampaignViewModel& owner) : QObject(&owner), owner_(owner) {
    connect(&owner, &CampaignViewModel::changed, this, &CampaignPagesModel::rebuild);
}

const Campaign* CampaignPagesModel::campaign() const { return std::as_const(owner_.book_).find(owner_.selectedId_.toStdString()); }

QVariantMap CampaignPagesModel::describe(const CampaignPage& p) const {
    const Campaign& c = *campaign();
    QStringList also;
    for (const auto& name : p.also) also << qs(name);
    QVariantList mentions;
    for (const auto& hit : mentionsOf(c, p.id)) mentions << QVariantMap{{"kind", qs(hit.kind)}, {"id", qs(hit.id)}, {"title", qs(hit.title)}};
    return {{"id", qs(p.id)},
            {"name", qs(p.name)},
            {"kind", qs(p.kind)},
            {"also", also.join(QStringLiteral(", "))},
            {"folder", qs(p.folder)},
            {"text", qs(p.text)},
            {"forPlayers", qs(p.forPlayers)},
            {"picture", pictureUrl(p.picture)},
            {"drawn", qs(pageMarkdown(p.text, c.pages, p.id))},
            {"drawnForPlayers", qs(pageMarkdown(p.forPlayers, c.pages, p.id))},
            {"mentions", mentions}};
}

void CampaignPagesModel::rebuild() {
    const bool another = campaignId_ != owner_.selectedId_;
    if (another) {
        campaignId_ = owner_.selectedId_;
        pageId_.clear();
        documents_.clear();
    }
    pages_.clear();
    folders_.clear();
    page_.clear();
    QVariantList board;
    if (const Campaign* c = campaign()) {
        std::vector<const CampaignPage*> sorted;
        for (const auto& p : c->pages) sorted.push_back(&p);
        const QLocale here = QLocale().collation();
        QCollator byName(here.language() == QLocale::C ? QLocale(QLocale::English) : here);   // with no language set, Qt would not read the numbers
        byName.setNumericMode(true);   // "PC 2" before "PC 10"
        byName.setCaseSensitivity(Qt::CaseInsensitive);
        std::stable_sort(sorted.begin(), sorted.end(),
                         [&](const CampaignPage* a, const CampaignPage* b) { return byName.compare(qs(a->name), qs(b->name)) < 0; });
        for (const CampaignPage* p : sorted) {
            QStringList also;
            for (const auto& name : p->also) also << qs(name);
            pages_ << QVariantMap{{"id", qs(p->id)},         {"name", qs(p->name)},
                                  {"kind", qs(p->kind)},     {"also", also.join(QStringLiteral(", "))},
                                  {"folder", qs(p->folder)}, {"picture", pictureUrl(p->picture)}};
            if (qs(p->id) == pageId_) page_ = describe(*p);
        }
        for (const auto& name : foldersOf(*c)) folders_ << qs(name);
        std::sort(folders_.begin(), folders_.end(), byName);
        for (const auto& w : c->board) {
            board << QVariantMap{{"id", qs(w.id)}, {"kind", qs(w.kind)}, {"ref", qs(w.ref)}, {"text", qs(w.text)},
                                 {"x", w.x},       {"y", w.y},           {"w", w.w},         {"h", w.h}};
        }
    }
    if (page_.isEmpty()) pageId_.clear();
    ++revision_;
    emit changed();
    emit pageChanged();
    // only a window that came or went: to make them all again takes the focus from the one being typed in
    const auto ids = [](const QVariantList& windows) {
        QSet<QString> out;
        for (const auto& w : windows) out << w.toMap().value(QStringLiteral("id")).toString();
        return out;
    };
    const bool told = another || ids(board) != ids(board_);
    board_ = board;
    if (told) emit boardChanged();
}

void CampaignPagesModel::refresh() { rebuild(); }

void CampaignPagesModel::setPageId(const QString& id) {
    if (id == pageId_) return;
    pageId_ = id;
    rebuild();
}

QVariantMap CampaignPagesModel::pageById(const QString& id) const {
    const CampaignPage* p = owner_.book_.findPage(owner_.selectedId_.toStdString(), id.toStdString());
    return p ? describe(*p) : QVariantMap();
}

QString CampaignPagesModel::add(const QString& kind, const QString& name, const QString& folder) {
    const QString id = qs(owner_.book_.addPage(owner_.selectedId_.toStdString(), kind.toStdString(), name.toStdString(), owner_.now()));
    if (id.isEmpty()) return id;
    pageId_ = id;
    edit(id, [&](CampaignPage& p) { p.folder = folder.toStdString(); });   // saves
    owner_.rebuild();   // the new name is a link from now on, in the quests and the log too
    return id;
}

void CampaignPagesModel::rename(const QString& id, const QString& name) {
    if (!owner_.book_.renamePage(owner_.selectedId_.toStdString(), id.toStdString(), name.toStdString(), owner_.now())) return;
    owner_.save();
    owner_.rebuild();
}

bool CampaignPagesModel::edit(const QString& id, const std::function<void(CampaignPage&)>& change) {
    const std::string camp = owner_.selectedId_.toStdString();
    const CampaignPage* old = owner_.book_.findPage(camp, id.toStdString());
    if (!old) return false;
    CampaignPage page = *old;
    change(page);
    if (!owner_.book_.updatePage(camp, page, owner_.now())) return false;
    owner_.save();
    return true;
}

void CampaignPagesModel::setKind(const QString& id, const QString& kind) {
    if (edit(id, [&](CampaignPage& p) { p.kind = kind.toStdString(); })) owner_.rebuild();
}

void CampaignPagesModel::setAlso(const QString& id, const QString& names) {
    std::vector<std::string> also;
    for (const QString& name : names.split(QLatin1Char(','), Qt::SkipEmptyParts))
        if (!name.trimmed().isEmpty()) also.push_back(name.trimmed().toStdString());
    if (edit(id, [&](CampaignPage& p) { p.also = also; })) owner_.rebuild();
}

void CampaignPagesModel::setFolder(const QString& id, const QString& folder) {
    if (edit(id, [&](CampaignPage& p) { p.folder = folder.toStdString(); })) rebuild();
}

QString CampaignPagesModel::addFolder(const QString& name) {
    const QString made = qs(owner_.book_.addPageFolder(owner_.selectedId_.toStdString(), name.toStdString(), owner_.now()));
    if (made.isEmpty()) return made;
    owner_.save();
    rebuild();
    return made;
}

QString CampaignPagesModel::renameFolder(const QString& from, const QString& to) {
    if (!owner_.book_.renamePageFolder(owner_.selectedId_.toStdString(), from.toStdString(), to.toStdString(), owner_.now()))
        return QStringLiteral("There is a folder of that name already.");
    owner_.save();
    rebuild();
    return {};
}

void CampaignPagesModel::removeFolder(const QString& name) {
    if (!owner_.book_.removePageFolder(owner_.selectedId_.toStdString(), name.toStdString(), owner_.now())) return;
    owner_.save();
    rebuild();
}

// the page being read is told what was typed: a text box that loses the focus takes its text from there again
void CampaignPagesModel::typed(const QString& id, const char* member, std::string CampaignPage::* field, const QString& text) {
    if (!edit(id, [&](CampaignPage& p) { p.*field = text.toStdString(); }) || id != pageId_) return;
    page_[QLatin1String(member)] = text;
    emit pageChanged();
}

void CampaignPagesModel::setText(const QString& id, const QString& text) { typed(id, "text", &CampaignPage::text, text); }
void CampaignPagesModel::setForPlayers(const QString& id, const QString& text) { typed(id, "forPlayers", &CampaignPage::forPlayers, text); }

void CampaignPagesModel::forgetPicture(const std::string& name) {
    if (name.empty()) return;
    for (const auto& c : owner_.book_.campaigns)
        for (const auto& p : c.pages)
            if (p.picture == name) return;
    campaignpictures::forget(qs(name));
}

QString CampaignPagesModel::setPicture(const QString& id, const QUrl& file) {
    QString why;
    const std::string kept = campaignpictures::keep(file.toLocalFile(), why).toStdString();
    if (kept.empty()) return why;
    std::string before;
    if (!edit(id, [&](CampaignPage& p) { before = std::exchange(p.picture, kept); })) return QStringLiteral("That page is gone.");
    forgetPicture(before);
    rebuild();
    return {};
}

void CampaignPagesModel::clearPicture(const QString& id) {
    std::string before;
    if (!edit(id, [&](CampaignPage& p) { before = std::exchange(p.picture, std::string()); })) return;
    forgetPicture(before);
    rebuild();
}

void CampaignPagesModel::remove(const QString& id) {
    const std::string camp = owner_.selectedId_.toStdString();
    const CampaignPage* page = owner_.book_.findPage(camp, id.toStdString());
    if (!page) return;
    const std::string picture = page->picture;
    owner_.book_.removePage(camp, id.toStdString(), owner_.now());
    owner_.save();
    forgetPicture(picture);
    owner_.rebuild();
}

QString CampaignPagesModel::linked(const QString& text) const {
    const Campaign* c = campaign();
    if (!c) return text.toHtmlEscaped();
    QString out;
    for (const auto& part : linkParts(text.toStdString(), c->pages)) {
        const QString shown = qs(part.text).toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
        out += part.pageId.empty() ? shown : QStringLiteral("<a href=\"page:%1\">%2</a>").arg(qs(part.pageId).toHtmlEscaped(), shown);
    }
    return out;
}

QVariantList CampaignPagesModel::pagesIn(const QString& text) const {
    const Campaign* c = campaign();
    QVariantList out;
    QSet<QString> seen;
    if (!c) return out;
    for (const auto& part : linkParts(text.toStdString(), c->pages)) {
        const QString id = qs(part.pageId);
        if (id.isEmpty() || seen.contains(id)) continue;
        seen << id;
        out << QVariantMap{{"id", id}, {"name", qs(owner_.book_.findPage(c->id, part.pageId)->name)}};
    }
    return out;
}

QString CampaignPagesModel::pageOfLink(const QString& link) {
    const QString scheme = QStringLiteral("page:");
    return link.startsWith(scheme) ? link.mid(scheme.size()) : QString();
}

// ── Markdown ────────────────────────────────────────────────────────────────────────────────────────────────────────────

QVariantMap CampaignPagesModel::readDocuments(const QList<QUrl>& files) {
    documents_.clear();
    std::vector<int> headings(6, 0);
    auto refused = [&](const QString& why) {
        documents_.clear();
        return QVariantMap{{"error", why}, {"files", 0}, {"headings", QVariantList()}};
    };
    for (const QUrl& url : files) {
        const TextFile file = readTextFile(url);
        if (!file.problem.isEmpty()) return refused(file.problem);
        documents_.push_back({file.title, file.folder, file.text.toStdString()});
        const std::vector<int> counts = headingCounts(documents_.back().text);
        for (size_t i = 0; i < headings.size(); ++i) headings[i] += counts[i];
    }
    return {{"error", QString()}, {"files", static_cast<int>(documents_.size())}, {"headings", QVariantList{headings[0], headings[1], headings[2]}}};
}

std::vector<ImportedPage> CampaignPagesModel::pagesOf(const Document& document, int level) const {
    return pagesFromMarkdown(document.text, level, document.title.toStdString());
}

QVariantList CampaignPagesModel::importPreview(int level) const {
    QVariantList out;
    const Campaign* c = campaign();
    if (!c) return out;
    QSet<QString> here = namesIn(*c);
    for (const auto& document : documents_) {
        for (const auto& p : pagesOf(document, level)) {
            const QString name = qs(p.name);
            out << QVariantMap{{"name", name},
                               {"kind", qs(p.kind)},
                               {"words", qs(p.text).split(QLatin1Char(' '), Qt::SkipEmptyParts).size()},
                               {"here", here.contains(name.toCaseFolded())}};
            here << name.toCaseFolded();   // a name in two files: the first one is taken
        }
    }
    return out;
}

int CampaignPagesModel::importPages(int level, const QStringList& leftOut, const QString& into) {
    const Campaign* c = campaign();
    if (!c) return 0;
    const std::string camp = c->id;
    QSet<QString> skip = namesIn(*c);
    for (const QString& name : leftOut) skip << name.toCaseFolded();
    int count = 0;
    for (const auto& document : documents_) {
        for (const auto& in : pagesOf(document, level)) {
            const QString folded = qs(in.name).toCaseFolded();
            if (skip.contains(folded)) continue;
            skip << folded;
            const std::string id = owner_.book_.addPage(camp, in.kind, in.name, owner_.now());
            if (id.empty()) continue;
            CampaignPage page = *owner_.book_.findPage(camp, id);
            page.also = in.also;
            page.text = in.text;
            page.forPlayers = in.forPlayers;
            page.folder = in.folder.empty() ? into.toStdString() : in.folder;
            if (!in.picture.empty()) {
                // a page exported from a folder has the pictures beside that folder
                for (const char* where : {"", "/pictures", "/../pictures"}) {
                    const QString folder = document.folder + QLatin1String(where);
                    const QString path = folder + QLatin1Char('/') + qs(in.picture);
                    QString why;
                    if (page.picture.empty() && QFileInfo(path).isFile()) page.picture = campaignpictures::keep(path, why).toStdString();
                }
            }
            owner_.book_.updatePage(camp, page, owner_.now());
            ++count;
        }
    }
    documents_.clear();
    if (count > 0) owner_.save();
    owner_.rebuild();
    return count;
}

QVariantMap CampaignPagesModel::exportMarkdown(const QUrl& into, const QString& name) const {
    auto failed = [](const QString& why) { return QVariantMap{{"ok", false}, {"message", why}, {"folder", QString()}}; };
    const Campaign* c = campaign();
    if (!c) return failed(QStringLiteral("Pick a campaign first."));
    const std::vector<MarkdownFile> files = campaignMarkdownFiles(*c);
    if (files.empty()) return failed(QStringLiteral("There is nothing to export yet."));
    // a folder of its own, never one that is there: what was changed in Obsidian since the last export stays as it is
    const QString base = into.toLocalFile() + QLatin1Char('/') + qs(safeFileName(name.trimmed().isEmpty() ? c->name : name.toStdString()));
    QString folder = base;
    for (int n = 2; QFileInfo::exists(folder); ++n) folder = base + QStringLiteral(" %1").arg(n);
    if (!QDir().mkpath(folder)) return failed(QStringLiteral("The folder %1 could not be made.").arg(folder));
    for (const auto& file : files) {
        const QString path = folder + QLatin1Char('/') + qs(file.name);
        if (!QDir().mkpath(QFileInfo(path).path())) return failed(QStringLiteral("The folder %1 could not be made.").arg(QFileInfo(path).path()));
        if (const QString why = writeFile(path, file.text); !why.isEmpty())
            return failed(QStringLiteral("%1 could not be written: %2").arg(qs(file.name), why));
    }
    int missing = 0;
    for (const auto& p : c->pages) {
        if (p.picture.empty()) continue;
        const QString to = folder + QStringLiteral("/pictures/") + qs(p.picture);
        const QString from = campaignpictures::pathOf(qs(p.picture));
        if (QFileInfo::exists(to)) continue;   // two pages with one picture
        if (from.isEmpty() || !QDir().mkpath(folder + QStringLiteral("/pictures")) || !QFile::copy(from, to)) ++missing;
    }
    QString message = QStringLiteral("%1 files written to %2").arg(files.size()).arg(QDir::toNativeSeparators(folder));
    if (missing > 0) message += QStringLiteral(". %1 pictures could not be copied").arg(missing);
    return {{"ok", true}, {"message", message}, {"folder", folder}};
}

// ── the quick search ────────────────────────────────────────────────────────────────────────────────────────────────────

QVariantList CampaignPagesModel::search(const QString& query) const {
    std::vector<const Campaign*> campaigns;
    for (const auto& c : owner_.book_.campaigns) campaigns.push_back(&c);
    std::stable_partition(campaigns.begin(), campaigns.end(), [&](const Campaign* c) { return qs(c->id) == owner_.selectedId_; });
    QVariantList out;
    for (const Campaign* c : campaigns) {
        for (const auto& hit : searchCampaign(*c, query.toStdString())) {
            out << QVariantMap{{"category", "campaign"},
                               {"id", qs(hit.id)},
                               {"campaignId", qs(c->id)},
                               {"kind", qs(hit.kind)},
                               {"name", qs(hit.title)},
                               {"a", labelOf(hit.kind)},
                               {"b", campaigns.size() > 1 ? qs(c->name) : QString()},
                               {"excerpt", qs(hit.excerpt)}};
        }
    }
    return out;
}

QVariantMap CampaignPagesModel::searchDetail(const QVariantMap& row) const {
    const std::string camp = row.value("campaignId").toString().toStdString();
    const Campaign* c = std::as_const(owner_.book_).find(camp);
    if (!c) return {};
    QVariantList sections;
    if (const QString excerpt = row.value("excerpt").toString(); !excerpt.isEmpty()) sections << QVariantMap{{"heading", QString()}, {"text", excerpt}};
    else if (const CampaignPage* p = owner_.book_.findPage(camp, row.value("id").toString().toStdString()); p && row.value("kind") == QStringLiteral("page"))
        sections << QVariantMap{{"heading", QString()}, {"text", qs(p->text).left(1200)}};
    return {{"title", row.value("name")}, {"chip", row.value("a")},      {"subtitle", qs(c->name)}, {"sections", sections},
            {"facts", QVariantList()},    {"abilities", QVariantList()}, {"tags", QVariantList()},  {"source", QString()}};
}

// ── the table screen ────────────────────────────────────────────────────────────────────────────────────────────────────

void CampaignPagesModel::showPage(const QString& id) {
    const CampaignPage* p = owner_.book_.findPage(owner_.selectedId_.toStdString(), id.toStdString());
    if (!p) return;
    // the DM's own text (p->text) is never read here; without pages to link to, a name is only its words
    onTable_ = {{"title", qs(p->name)}, {"picture", pictureUrl(p->picture)}, {"text", qs(pageMarkdown(p->forPlayers, {}))}};
    emit onTableChanged();
}

void CampaignPagesModel::showPicture(const QString& id) {
    const CampaignPage* p = owner_.book_.findPage(owner_.selectedId_.toStdString(), id.toStdString());
    if (!p || pictureUrl(p->picture).isEmpty()) return;
    onTable_ = {{"title", QString()}, {"picture", pictureUrl(p->picture)}, {"text", QString()}};
    emit onTableChanged();
}

void CampaignPagesModel::clearTable() {
    onTable_.clear();
    emit onTableChanged();
}

// ── the board ───────────────────────────────────────────────────────────────────────────────────────────────────────────

QString CampaignPagesModel::addWindow(const QString& kind, const QString& ref, int x, int y) {
    BoardWindow w;
    w.kind = kind.toStdString();
    w.ref = ref.toStdString();
    w.x = x;
    w.y = y;
    const QSize size = sizeFor(kind);
    w.w = size.width();
    w.h = size.height();
    const QString id = qs(owner_.book_.addBoardWindow(owner_.selectedId_.toStdString(), w, owner_.now()));
    if (!id.isEmpty()) owner_.save();
    rebuild();
    return id;
}

QString CampaignPagesModel::layWindow(const QString& kind, const QString& ref, int x, int y) {
    constexpr int kBeside = 20;   // between two windows, as CampaignBoard.qml
    const QPoint wanted(x, y);
    std::vector<QRect> taken;
    std::vector<QPoint> places = {wanted};
    if (const Campaign* c = campaign())
        for (const BoardWindow& w : c->board) {
            taken.emplace_back(w.x, w.y, w.w, w.h);
            places.emplace_back(w.x + w.w + kBeside, w.y);
            places.emplace_back(w.x, w.y + w.h + kBeside);
        }
    const auto isFree = [&](const QPoint& at) {
        const QRect here(at, sizeFor(kind));
        return std::none_of(taken.begin(), taken.end(), [&](const QRect& r) { return r.intersects(here); });
    };
    std::erase_if(places, [&](const QPoint& at) { return !isFree(at); });
    // never empty with a window there: nothing is right of the one that ends last
    const auto nearest = std::min_element(places.begin(), places.end(),
                                          [&](const QPoint& a, const QPoint& b) { return (a - wanted).manhattanLength() < (b - wanted).manhattanLength(); });
    const QPoint at = nearest == places.end() ? wanted : *nearest;
    return addWindow(kind, ref, at.x(), at.y());
}

bool CampaignPagesModel::editWindow(const QString& id, const std::function<void(BoardWindow&)>& change) {
    const Campaign* c = campaign();
    if (!c) return false;
    const auto it = std::find_if(c->board.begin(), c->board.end(), [&](const BoardWindow& w) { return qs(w.id) == id; });
    if (it == c->board.end()) return false;
    BoardWindow window = *it;
    change(window);
    if (!owner_.book_.updateBoardWindow(c->id, window, owner_.now())) return false;
    owner_.save();
    return true;
}

void CampaignPagesModel::placeWindow(const QString& id, int x, int y, int w, int h) {
    editWindow(id, [&](BoardWindow& window) {
        window.x = x;
        window.y = y;
        window.w = w;
        window.h = h;
    });
}

void CampaignPagesModel::setWindowText(const QString& id, const QString& text) {
    editWindow(id, [&](BoardWindow& window) { window.text = text.toStdString(); });
}

void CampaignPagesModel::raiseWindow(const QString& id) {
    if (owner_.book_.raiseBoardWindow(owner_.selectedId_.toStdString(), id.toStdString(), owner_.now())) owner_.save();
}

void CampaignPagesModel::closeWindow(const QString& id) {
    if (!owner_.book_.removeBoardWindow(owner_.selectedId_.toStdString(), id.toStdString(), owner_.now())) return;
    owner_.save();
    rebuild();
}
