#include "ui/OneCopy.h"

#include <QCryptographicHash>
#include <QFileInfo>
#include <QLocalSocket>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

namespace {
constexpr int kAnswerMs = 2000;   // the first copy is on this computer: longer than this and it is not there
}

OneCopy::OneCopy(const QString& lockFile) {
    if (lockFile.isEmpty()) return;
    name_ = QStringLiteral("grimoire-") +
            QString::fromLatin1(QCryptographicHash::hash(QFileInfo(lockFile).absoluteFilePath().toUtf8(), QCryptographicHash::Sha256).toHex().left(24));
    lock_ = std::make_unique<QLockFile>(lockFile);
    lock_->setStaleLockTime(0);   // held as long as the program runs; one left by a crash is still seen, by its process being gone
    // a folder that takes no lock file is not another copy running: the program starts, and says so itself when it cannot save there
    first_ = lock_->tryLock() || lock_->error() != QLockFile::LockFailedError;
    if (!first_) return;
    QLocalServer::removeServer(name_);   // what a crash left behind (Linux and Mac)
    server_.setSocketOptions(QLocalServer::UserAccessOption);
    connect(&server_, &QLocalServer::newConnection, this, &OneCopy::answer);
    server_.listen(name_);
}

bool OneCopy::askFirst(const QString& characterFile) const {
#ifdef Q_OS_WIN
    AllowSetForegroundWindow(ASFW_ANY);   // Windows lets only the program the person just started come to the front, or pass that on
#endif
    QLocalSocket socket;
    socket.connectToServer(name_);
    if (!socket.waitForConnected(kAnswerMs)) return false;
    socket.write(characterFile.toUtf8() + '\n');
    const bool sent = socket.waitForBytesWritten(kAnswerMs);
    socket.disconnectFromServer();
    return sent;
}

void OneCopy::answer() {
    while (QLocalSocket* socket = server_.nextPendingConnection()) {
        const auto read = [this, socket] {
            if (socket->canReadLine()) emit asked(QString::fromUtf8(socket->readLine()).trimmed());
        };
        connect(socket, &QLocalSocket::readyRead, this, read);
        connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
        read();   // it may have come with the connection
    }
}
