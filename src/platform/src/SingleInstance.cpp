#include "openpdf/platform/SingleInstance.hpp"
#include <QDataStream>
#include <QLocalServer>
#include <QLocalSocket>
#include <QTimer>

namespace openpdf::platform {

namespace {
constexpr quint32 kProtocolMagic = 0x4F504446; // "OPDF"
constexpr quint32 kProtocolVersion = 1;
}

SingleInstance::SingleInstance(QString key, QObject* parent)
    : QObject(parent)
    , key_(std::move(key))
    , serverName_("OpenPDFSuite-" + key_) {}

SingleInstance::~SingleInstance() {
    if (server_) {
        server_->close();
    }
}

bool SingleInstance::tryBecomePrimary() {
    // If a live instance answers, this process is a secondary instance.
    QLocalSocket probe;
    probe.connectToServer(serverName_);
    if (probe.waitForConnected(250)) {
        probe.disconnectFromServer();
        primary_ = false;
        return false;
    }

    if (!server_) {
        server_ = new QLocalServer(this);
        server_->setSocketOptions(QLocalServer::UserAccessOption);
        connect(server_, &QLocalServer::newConnection, this, &SingleInstance::onNewConnection);
    }

    // A stale endpoint from a crashed process is removed only after a failed
    // live probe, which avoids killing a healthy primary instance.
    if (!server_->listen(serverName_)) {
        QLocalServer::removeServer(serverName_);
        if (!server_->listen(serverName_)) {
            primary_ = false;
            return false;
        }
    }
    primary_ = true;
    return true;
}

bool SingleInstance::sendOpenRequest(const QStringList& filePaths) {
    QLocalSocket socket;
    socket.connectToServer(serverName_);
    if (!socket.waitForConnected(1500)) {
        return false;
    }

    QByteArray payload;
    {
        QDataStream out(&payload, QIODevice::WriteOnly);
        out.setVersion(QDataStream::Qt_6_0);
        out << kProtocolMagic << kProtocolVersion << filePaths;
    }
    socket.write(payload);
    socket.flush();
    if (socket.bytesToWrite() > 0 && !socket.waitForBytesWritten(1500)) {
        return false;
    }
    socket.disconnectFromServer();
    return true;
}

void SingleInstance::onNewConnection() {
    while (server_ && server_->hasPendingConnections()) {
        QLocalSocket* socket = server_->nextPendingConnection();
        if (!socket) continue;
        connect(socket, &QLocalSocket::disconnected, socket, &QLocalSocket::deleteLater);
        connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
            QDataStream in(socket);
            in.setVersion(QDataStream::Qt_6_0);
            in.startTransaction();
            quint32 magic = 0;
            quint32 version = 0;
            QStringList paths;
            in >> magic >> version >> paths;
            if (!in.commitTransaction()) {
                return; // Wait for the complete payload.
            }
            if (magic != kProtocolMagic || version != kProtocolVersion) {
                socket->abort();
                return;
            }
            emit openRequested(paths);
        });
    }
}

} // namespace openpdf::platform
