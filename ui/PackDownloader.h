#pragma once

#include <QByteArray>
#include <QNetworkAccessManager>
#include <QObject>
#include <QString>

class QNetworkReply;

// Fetches a pack file or a pack catalog from an address as text (phone features, Task 7; the phone's downloadText). It refuses an address that core/homebrew/
// PackCatalog does not allow, does not follow a redirect to a less secure address, stops a body that grows past the limit, gives up when nothing moves for a
// minute, and checks the size and the catalog's checksum before saying it worked. It sends nothing of the person's and installs nothing: the text goes to the
// same review as a pack picked from the computer.
class PackDownloader : public QObject {
    Q_OBJECT

public:
    explicit PackDownloader(QObject* parent = nullptr);
    bool busy() const { return reply_ != nullptr || working_; }

    // `expectedSha256`: the checksum the catalog listed ("" for a link typed in, which has none)
    void fetch(const QString& url, const QString& expectedSha256 = QString());
    void cancel();

signals:
    // `finalUrl`: where the text came from after any redirects (a catalog's relative addresses and its trust are judged from there)
    void finished(bool ok, const QString& text, const QString& error, const QString& finalUrl = QString());

private:
    void begin(const QString& url);   // the look at where it goes, then send
    void send(const QString& url);
    int generation_ = 0;              // a lookup that finishes after a cancel or a newer one is ignored
    bool working_ = false;
    int redirects_ = 0;
    void done(bool ok, const QString& text, const QString& error, const QString& finalUrl = QString());
    QString startUrl_;
    QNetworkAccessManager network_;
    QNetworkReply* reply_ = nullptr;
    QByteArray body_;
    QString expected_;
    QString tooBig_;   // set when the body passed the limit and the request was stopped for it
};
