#pragma once

#include <QDesktopServices>
#include <QList>
#include <QObject>
#include <QUrl>

// In place of the person's web browser for as long as it lives: keeps what the program would have opened there.
class BrowserStandIn : public QObject {
    Q_OBJECT
public:
    BrowserStandIn() { QDesktopServices::setUrlHandler(QStringLiteral("https"), this, "open"); }
    ~BrowserStandIn() override { QDesktopServices::unsetUrlHandler(QStringLiteral("https")); }
    QList<QUrl> opened;
public slots:
    void open(const QUrl& url) { opened << url; }
};
