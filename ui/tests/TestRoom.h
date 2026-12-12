// A room on a loopback socket for tests: a SessionHost behind the same small buffering loop ui/SessionService has, on a port of its own (that service always binds the
// production port). Shared by the tests that join a room over a real socket.
#pragma once

#include "core/ruleset/dnd5e/live/SessionHost.h"

#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QSettings>
#include <QTcpServer>
#include <QTcpSocket>

using grimoire::OrderedJson;
using grimoire::Outbound;
using grimoire::SessionHost;

// the exact small buffering loop ui/SessionService.cpp's own accept()/dispatch() already has, duplicated here
// test-only so this test can pick its own ephemeral port instead of the app's one fixed port.
class TestRoom : public QObject {
public:
    explicit TestRoom(SessionHost::Options options) : host_(std::move(options)) {
        server_.listen(QHostAddress::LocalHost, 0);
        // A new room on this port. The system hands a port out again within one run, and the joining app remembers a room's key by address and port: a key
        // kept from an earlier case's room would make it refuse this one as "a room whose key has changed" (seen once in about ten full runs).
        QSettings().remove(QStringLiteral("session/roomKey/127.0.0.1:%1").arg(server_.serverPort()));
        connect(&server_, &QTcpServer::newConnection, this, &TestRoom::accept);
    }
    // The room's sockets are the server's children, destroyed with it after the maps below; a connected one says `disconnected` as it goes, and that
    // reached a room half gone (a crash that took the rest of the suite with it when a test stopped early, 2026-11-16). They are unhooked first.
    ~TestRoom() override {
        for (QTcpSocket* socket : server_.findChildren<QTcpSocket*>()) socket->disconnect(this);
    }
    int port() const { return server_.serverPort(); }
    // the room back on the port it had, as a phone's is when its app comes back: the same room, listening again
    bool listenAgain(int port) { return server_.listen(QHostAddress::LocalHost, static_cast<quint16>(port)); }
    SessionHost& host() { return host_; }
    int connectionsMade() const { return nextConn_ - 1; }   // every socket the room accepted, closed ones too
    // runs a local DM op AND sends whatever it produces to every connected socket -- host().localOp(...) alone
    // only computes the result, it never touches a socket
    void runDmOp(const OrderedJson& body) { dispatch(host_.localOp("dm", body)); }
    // the room goes away, as a phone's does when it ends the session: nothing listens, every connection is closed
    void close() {
        server_.close();
        for (QTcpSocket* socket : sockets_.values()) {   // a copy: a socket that closes at once leaves sockets_ as it goes
            socket->flush();
            socket->disconnectFromHost();
        }
    }

private:
    void accept() {
        while (server_.hasPendingConnections()) {
            QTcpSocket* socket = server_.nextPendingConnection();
            const QString id = QStringLiteral("c%1").arg(nextConn_++);
            sockets_.insert(id, socket);
            ids_.insert(socket, id);
            buffers_.insert(socket, QByteArray());
            connect(socket, &QTcpSocket::readyRead, this, [this, socket] {
                if (!ids_.contains(socket)) return;
                buffers_[socket] += socket->readAll();
                while (true) {
                    const auto pending = buffers_.find(socket);   // closing a socket can end it at once and forget its buffer: look it up each time
                    if (pending == buffers_.end()) return;
                    const int newline = pending->indexOf('\n');
                    if (newline < 0) break;
                    const QByteArray line = pending->left(newline).trimmed();
                    pending->remove(0, newline + 1);
                    if (line.isEmpty()) continue;
                    if (!ids_.contains(socket)) return;
                    dispatch(host_.receive(ids_.value(socket).toStdString(), line.toStdString()));
                }
            });
            connect(socket, &QTcpSocket::disconnected, this, [this, socket] {
                const QString id = ids_.value(socket);
                ids_.remove(socket);
                buffers_.remove(socket);
                sockets_.remove(id);
                socket->deleteLater();
                if (!id.isEmpty()) dispatch(host_.closed(id.toStdString()));
            });
        }
    }
    void dispatch(const std::vector<Outbound>& out) {
        for (const auto& o : out) {
            QTcpSocket* socket = sockets_.value(QString::fromStdString(o.conn), nullptr);
            if (!socket) continue;
            if (o.close) {
                socket->flush();
                socket->disconnectFromHost();
                continue;
            }
            socket->write(QByteArray::fromStdString(o.frame) + '\n');
        }
    }

    SessionHost host_;
    QTcpServer server_;
    QHash<QString, QTcpSocket*> sockets_;
    QHash<QTcpSocket*, QString> ids_;
    QHash<QTcpSocket*, QByteArray> buffers_;
    int nextConn_ = 1;
};
