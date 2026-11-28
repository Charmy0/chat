#include "chat_server.hpp"

#include "chat_service.hpp"
#include "config.hpp"
#include "database.hpp"
#include "session.hpp"

#include <QFile>
#include <QHostAddress>
#include <QSslCertificate>
#include <QSslKey>
#include <QSslSocket>

namespace {


bool loadTls(QSslCertificate &outCert, QSslKey &outKey)
{
    QFile certFile(Config::certPath());
    if (!certFile.open(QIODevice::ReadOnly)) {
        qWarning() << "cannot open cert:" << Config::certPath();
        return false;
    }
    outCert = QSslCertificate(&certFile, QSsl::Pem);

    QFile keyFile(Config::keyPath());
    if (!keyFile.open(QIODevice::ReadOnly)) {
        qWarning() << "cannot open key:" << Config::keyPath();
        return false;
    }
    outKey = QSslKey(&keyFile, QSsl::Rsa, QSsl::Pem, QSsl::PrivateKey);

    return !outCert.isNull() && !outKey.isNull();
}

} 

ChatServer::ChatServer(Database &db, QObject *parent)
    : QTcpServer(parent)
    , m_db(db)
    , m_service(new ChatService(db))
{
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    auto *sock = new QSslSocket(this);
    if (!sock->setSocketDescriptor(socketDescriptor)) {
        delete sock;
        return;
    }

    QSslCertificate cert;
    QSslKey         key;
    if (!loadTls(cert, key)) {
        sock->disconnectFromHost();
        sock->deleteLater();
        return;
    }
    sock->setLocalCertificate(cert);
    sock->setPrivateKey(key);
    sock->startServerEncryption();         

    auto *session = new Session(sock, *m_service, this);
    connect(session, &Session::closed,         this, &ChatServer::onSessionClosed);
    connect(session, &Session::authenticated,  this, &ChatServer::onSessionAuthenticated);

    // сессия управляет сокетом напрямую,
    // очередь pendingConnection не нужна.

    qInfo() << "new connection from" << sock->peerAddress().toString();
}

void ChatServer::onSessionClosed(Session *s)
{
    if (!s) return;
    if (s->userId() >= 0)
        m_byUser.remove(s->userId());
    qInfo() << "session closed:" << s->peerAddress();
}

void ChatServer::onSessionAuthenticated(Session *s, qint64 userId)
{
    m_byUser.insert(userId, s);
    qInfo() << "user" << userId << "authenticated";
}

void ChatServer::broadcastNewMessage(qint64 /*chatId*/,
                                     const QJsonObject & /*message*/,
                                     qint64 /*exceptUserId*/)
{
    // TODO:
    //  1) взять Database::chatMemberIds(chatId);
    //  2) для каждого userId, кроме exceptUserId, найти сессию в m_byUser
    //     и вызвать session->sendJson({... "type": "new_message", ...}).
}