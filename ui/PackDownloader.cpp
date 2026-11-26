#include "ui/PackDownloader.h"

#include "core/homebrew/PackCatalog.h"

#include <QHostAddress>
#include <QHostInfo>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

using grimoire::kMaxPackDownloadBytes;

namespace {

constexpr int kMaxRedirects = 5;

// an address that is this computer or a private or special-purpose network: never where an address from the internet may send the app
bool unsafeAddress(const QHostAddress& address) {
    QHostAddress a = address;
    bool mapped = false;
    const quint32 v4 = a.toIPv4Address(&mapped);   // an IPv4-mapped IPv6 address is read as the IPv4 one
    if (mapped || a.protocol() == QAbstractSocket::IPv4Protocol) a = QHostAddress(v4);
    if (a.isNull() || a.isLoopback() || a.isLinkLocal() || a.isMulticast() || a.isUniqueLocalUnicast() || a.isPrivateUse()) return true;
    if (a.protocol() == QAbstractSocket::IPv4Protocol) {
        const quint32 ip = a.toIPv4Address();
        const quint32 first = ip >> 24, second = (ip >> 16) & 0xff;
        if (first == 0 || first == 10 || first == 127 || first >= 224) return true;
        if (first == 100 && second >= 64 && second <= 127) return true;   // carrier-grade NAT
        if (first == 172 && second >= 16 && second <= 31) return true;
        if (first == 192 && second == 168) return true;
        if (first == 169 && second == 254) return true;
    }
    return false;
}

} // namespace

PackDownloader::PackDownloader(QObject* parent) : QObject(parent) {}

void PackDownloader::done(bool ok, const QString& text, const QString& error, const QString& finalUrl) { emit finished(ok, text, error, finalUrl); }

void PackDownloader::cancel() {
    ++generation_;   // a lookup still running is forgotten
    if (reply_) reply_->abort();
    else if (working_) {
        working_ = false;
        done(false, QString(), QStringLiteral("The download was stopped."));
    }
}

void PackDownloader::fetch(const QString& url, const QString& expectedSha256) {
    if (reply_ || working_) {
        done(false, QString(), QStringLiteral("A download is already running."));
        return;
    }
    if (const auto why = grimoire::checkPackUrl(url.toStdString())) {
        done(false, QString(), QString::fromStdString(*why));
        return;
    }
    expected_ = expectedSha256;
    startUrl_ = url.trimmed();
    body_.clear();
    tooBig_.clear();
    redirects_ = 0;
    working_ = true;
    begin(startUrl_);
}

// An address that came from the internet is looked up first, and the download goes ahead only if nothing it names is this computer or a private network.
// (The connection makes its own lookup afterwards, so a name that changes in between is not caught: a first line of defence, not the whole of one.)
void PackDownloader::begin(const QString& url) {
    const QUrl parsed(url);
    if (grimoire::namesLocalNetwork(startUrl_.toStdString())) {   // typed in or a catalog from this network: the person's own choice
        send(url);
        return;
    }
    const int generation = ++generation_;
    QHostInfo::lookupHost(parsed.host(), this, [this, url, generation](const QHostInfo& info) {
        if (generation != generation_ || !working_) return;
        if (info.error() != QHostInfo::NoError) {
            working_ = false;
            done(false, QString(), QStringLiteral("Could not find %1. Check the link and your connection.").arg(QUrl(url).host()));
            return;
        }
        for (const QHostAddress& address : info.addresses()) {
            if (unsafeAddress(address)) {
                working_ = false;
                done(false, QString(),
                     QStringLiteral("%1 points at this computer or a private network, which a download from the internet may not use.").arg(QUrl(url).host()));
                return;
            }
        }
        send(url);
    });
}

void PackDownloader::send(const QString& url) {
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);   // each redirect is looked at here before it is followed
    request.setTransferTimeout(60000);
    request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("Grimoire"));
    request.setRawHeader("Accept-Language", "");   // nothing of the person's locale
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);   // and no cookies either way
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    body_.clear();
    reply_ = network_.get(request);
    connect(reply_, &QNetworkReply::readyRead, this, [this] {
        body_.append(reply_->readAll());
        if (static_cast<size_t>(body_.size()) > kMaxPackDownloadBytes && tooBig_.isEmpty()) {
            const auto why = grimoire::checkDownload(std::string(1, 'x'), static_cast<long long>(body_.size()), std::string());
            tooBig_ = QString::fromStdString(why ? *why : std::string("That file is larger than a pack can be."));
            reply_->abort();
        }
    });
    // a server that says in its headers that it will send too much is stopped before it does
    connect(reply_, &QNetworkReply::metaDataChanged, this, [this] {
        const long long total = reply_->header(QNetworkRequest::ContentLengthHeader).toLongLong();
        if (total > 0 && tooBig_.isEmpty()) {
            if (const auto why = grimoire::checkDownload(std::string(), total, std::string())) {
                tooBig_ = QString::fromStdString(*why);
                reply_->abort();
            }
        }
    });
    connect(reply_, &QNetworkReply::finished, this, [this] {
        QNetworkReply* reply = reply_;
        reply_ = nullptr;
        reply->deleteLater();
        body_.append(reply->readAll());
        auto fail = [this](const QString& why) {
            working_ = false;
            done(false, QString(), why);
        };
        if (!tooBig_.isEmpty()) {
            fail(tooBig_);
            return;
        }
        if (reply->error() == QNetworkReply::OperationCanceledError) {
            fail(QStringLiteral("The download was stopped."));
            return;
        }
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status >= 300 && status < 400) {
            // a redirect is followed only to an address that passes the same rules as the one typed in, never to a less secure one, never more than a few times
            QUrl next = reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
            if (next.isEmpty()) next = reply->header(QNetworkRequest::LocationHeader).toUrl();
            const QUrl target = reply->url().resolved(next);
            const QString where = target.toString();
            if (++redirects_ > kMaxRedirects) {
                fail(QStringLiteral("The link redirects too many times."));
                return;
            }
            if (!target.isValid() || next.isEmpty()) {
                fail(QStringLiteral("The server redirected the download without saying where."));
                return;
            }
            if (const auto why = grimoire::checkPackUrl(where.toStdString())) {
                fail(QStringLiteral("The server sent the download somewhere that is not allowed. %1").arg(QString::fromStdString(*why)));
                return;
            }
            if (reply->url().scheme() == QLatin1String("https") && target.scheme() != QLatin1String("https")) {
                fail(QStringLiteral("The server tried to move the download from https to a less secure address."));
                return;
            }
            if (!grimoire::namesLocalNetwork(startUrl_.toStdString()) && grimoire::namesLocalNetwork(where.toStdString())) {
                fail(QStringLiteral("The server sent the download to an address on a local network, which is not allowed."));
                return;
            }
            begin(where);
            return;
        }
        if (reply->error() != QNetworkReply::NoError && status == 0) {
            fail(QStringLiteral("Could not reach %1 (%2). Check the link and your connection.").arg(reply->request().url().host(), reply->errorString()));
            return;
        }
        if (status < 200 || status >= 300) {
            fail(QStringLiteral("The server answered %1, not a file. Check the link.").arg(status));
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {   // a good status and then the connection broke: what came is not the whole file
            fail(QStringLiteral("The download was interrupted (%1). Try again.").arg(reply->errorString()));
            return;
        }
        const QByteArray length = reply->rawHeader("Content-Length");
        const long long declared = length.isEmpty() ? 0 : length.toLongLong();
        const std::string text = body_.toStdString();
        if (const auto why = grimoire::checkDownload(text, declared, expected_.toStdString())) {
            fail(QString::fromStdString(*why));
            return;
        }
        working_ = false;
        done(true, QString::fromStdString(text), QString(), reply->url().toString());
    });
}
