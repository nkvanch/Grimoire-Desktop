#pragma once

#include "core/ruleset/dnd5e/live/Campaign.h"
#include "core/ruleset/dnd5e/live/CampaignMarkdown.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <functional>

class CampaignViewModel;

// The pages and the board of the picked campaign (`campaigns.pages`), a part of CampaignViewModel, whose book and file they are kept in. Also what
// the table screen has been told to show. The rules are in core/ruleset/dnd5e/live/CampaignPages and CampaignMarkdown.
class CampaignPagesModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Part of a CampaignViewModel: read its `pages`")
    Q_PROPERTY(QVariantList pages READ pages NOTIFY changed)   // by name: [{id, name, kind, also, folder, picture}]; picture is a url, "" for none
    Q_PROPERTY(QStringList folders READ folders NOTIFY changed)   // the folders of pages, by name
    Q_PROPERTY(QString pageId READ pageId WRITE setPageId NOTIFY changed)   // the page being read
    // {id, name, kind, also, folder, text, forPlayers, picture, drawn, drawnForPlayers, mentions: [{kind, id, title}]}, or {}
    Q_PROPERTY(QVariantMap page READ page NOTIFY pageChanged)
    // Counts up when any page changed, for what shows a page by its id: `(pages.revision, pages.pageById(id))`
    Q_PROPERTY(int revision READ revision NOTIFY changed)
    // [{id, kind, ref, text, x, y, w, h}], the last one on top. Told when a window came or went, not when one was moved: the window moved itself
    Q_PROPERTY(QVariantList board READ board NOTIFY boardChanged)
    // what the players are being shown: {title, picture, text}, or {}. As it was when it was shown: later edits wait until it is shown again
    Q_PROPERTY(QVariantMap onTable READ onTable NOTIFY onTableChanged)

public:
    explicit CampaignPagesModel(CampaignViewModel& owner);

    QVariantList pages() const { return pages_; }
    QStringList folders() const { return folders_; }
    QString pageId() const { return pageId_; }
    void setPageId(const QString& id);
    QVariantMap page() const { return page_; }
    int revision() const { return revision_; }
    QVariantList board() const { return board_; }
    QVariantMap onTable() const { return onTable_; }

    void forgetPicture(const std::string& name);   // its file, unless another page has the same picture

    Q_INVOKABLE QVariantMap pageById(const QString& id) const;   // as `page`
    Q_INVOKABLE QString add(const QString& kind, const QString& name, const QString& folder = {});   // opens the new page; "" when it has no name
    Q_INVOKABLE void rename(const QString& id, const QString& name);
    Q_INVOKABLE void setKind(const QString& id, const QString& kind);
    Q_INVOKABLE void setAlso(const QString& id, const QString& names);   // "Mr. Quill, Halvard"
    Q_INVOKABLE void setFolder(const QString& id, const QString& folder);   // a new one is made; "" for none
    Q_INVOKABLE QString addFolder(const QString& name);   // its name, that of the one already there in other capitals; "" for no name
    Q_INVOKABLE QString renameFolder(const QString& from, const QString& to);   // "" or why not
    Q_INVOKABLE void removeFolder(const QString& name);   // its pages stay
    // typed in place: saved at every key, told only to the page itself, and drawn again (links, mentions) on refresh()
    Q_INVOKABLE void setText(const QString& id, const QString& text);
    Q_INVOKABLE void setForPlayers(const QString& id, const QString& text);
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QString setPicture(const QString& id, const QUrl& file);   // "" or why not
    Q_INVOKABLE void clearPicture(const QString& id);
    Q_INVOKABLE void remove(const QString& id);

    // the text with each page's name as a link, for a Text of StyledText; everything else in it is shown as typed
    Q_INVOKABLE QString linked(const QString& text) const;
    Q_INVOKABLE QVariantList pagesIn(const QString& text) const;   // the pages a text names, once each: [{id, name}]
    Q_INVOKABLE static QString pageOfLink(const QString& link);   // "page:page7" -> "page7"; "" for any other address

    // Markdown in: first the files are read, then the person sees the pages they would make and takes them in
    Q_INVOKABLE QVariantMap readDocuments(const QList<QUrl>& files);   // {error, files, headings: [how many "#", "##", "###"]}
    Q_INVOKABLE QVariantList importPreview(int level) const;   // [{name, kind, words, here}]; here: the campaign has a page of that name, left as it is
    // how many came in; `into` is the folder of pages for those that name none themselves
    Q_INVOKABLE int importPages(int level, const QStringList& leftOut, const QString& into = {});
    // Markdown out: a new folder inside this one, by this name or else the campaign's. {ok, message, folder}
    Q_INVOKABLE QVariantMap exportMarkdown(const QUrl& into, const QString& name = {}) const;

    // every campaign searched, the picked one first: rows for the quick search, [{category, id, campaignId, kind, name, a, b}]
    Q_INVOKABLE QVariantList search(const QString& query) const;
    Q_INVOKABLE QVariantMap searchDetail(const QVariantMap& row) const;   // for RecordDetail

    // the table screen: the page as the players may know it (its name, picture and "What players may know"), or its picture alone
    Q_INVOKABLE void showPage(const QString& id);
    Q_INVOKABLE void showPicture(const QString& id);
    Q_INVOKABLE void clearTable();

    Q_INVOKABLE QString addWindow(const QString& kind, const QString& ref, int x, int y);
    // the same where no other window is: at x, y, or else in the free place beside or under another one that is nearest to it
    Q_INVOKABLE QString layWindow(const QString& kind, const QString& ref, int x, int y);
    Q_INVOKABLE void placeWindow(const QString& id, int x, int y, int w, int h);
    Q_INVOKABLE void raiseWindow(const QString& id);
    Q_INVOKABLE void setWindowText(const QString& id, const QString& text);
    Q_INVOKABLE void closeWindow(const QString& id);

signals:
    void changed();
    void pageChanged();
    void boardChanged();
    void onTableChanged();

private:
    const grimoire::Campaign* campaign() const;
    void typed(const QString& id, const char* member, std::string grimoire::CampaignPage::* field, const QString& text);
    bool edit(const QString& id, const std::function<void(grimoire::CampaignPage&)>& change);   // changed and saved, nothing rebuilt
    bool editWindow(const QString& id, const std::function<void(grimoire::BoardWindow&)>& change);
    void rebuild();
    QVariantMap describe(const grimoire::CampaignPage& page) const;

    struct Document {
        QString title;
        QString folder;
        std::string text;
    };
    std::vector<grimoire::ImportedPage> pagesOf(const Document& document, int level) const;

    CampaignViewModel& owner_;
    std::vector<Document> documents_;
    QString campaignId_;
    QString pageId_;
    QVariantList pages_;
    QStringList folders_;
    QVariantMap page_;
    QVariantList board_;
    QVariantMap onTable_;
    int revision_ = 0;
};
