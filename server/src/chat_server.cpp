#include "chat_server.hpp"

#include "chat_service.hpp"
#include "config.hpp"
#include "database.hpp"
#include "session.hpp"

#include <QDebug>
#include <QFile>
#include <QHostAddress>
#include <QSslSocket>

ChatServer::ChatServer(Database &db, QObject *parent)
    : QTcpServer(parent)
    , m_db(db)
    , m_service(new ChatService(db))
{
}

ChatServer::~ChatServer()
{
    delete m_service;   
}

bool ChatServer::initTls()
{
    m_tlsEnabled = false;
    if (!Config::tlsConfigured())
        return true;

    QFile certFile(Config::certPath());
    if (!certFile.open(QIODevice::ReadOnly)) {
        qCritical() << "cannot open certificate:" << Config::certPath();
        return false;
    }
    m_cert = QSslCertificate(&certFile, QSsl::Pem);

    QFile keyFile(Config::keyPath());
    if (!keyFile.open(QIODevice::ReadOnly)) {
        qCritical() << "cannot open private key:" << Config::keyPath();
        return false;
    }
    m_key = QSslKey(&keyFile, QSsl::Rsa, QSsl::Pem, QSsl::PrivateKey);

    if (m_cert.isNull() || m_key.isNull()) {
        qCritical() << "invalid certificate or key (expected PEM, RSA)";
        return false;
    }
    m_tlsEnabled = true;
    return true;
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    auto *sock = new QSslSocket(this);
    if (!sock->setSocketDescriptor(socketDescriptor)) {
        delete sock;
        return;
    }

    if (m_tlsEnabled) {
        sock->setLocalCertificate(m_cert);
        sock->setPrivateKey(m_key);
        sock->startServerEncryption();
    }

    auto *session = new Session(sock, *m_service, this);
    connect(session, &Session::closed,        this, &ChatServer::onSessionClosed);
    connect(session, &Session::authenticated, this, &ChatServer::onSessionAuthenticated);
    connect(session, &Session::messagePosted, this, &ChatServer::onMessagePosted);

    qInfo() << "new connection from" << session->peerAddress();
}

void ChatServer::onSessionClosed(Session *s)
{
    if (!s) return;
    if (s->userId() >= 0)
        m_byUser.remove(s->userId(), s);
    qInfo() << "session closed:" << s->peerAddress();
}

void ChatServer::onSessionAuthenticated(Session *s, qint64 userId)
{
    for (auto it = m_byUser.begin(); it != m_byUser.end();) {
        if (it.value() == s)
            it = m_byUser.erase(it);
        else
            ++it;
    }
    m_byUser.insert(userId, s);
}

void ChatServer::onMessagePosted(Session *s, qint64 chatId, const QJsonObject &message)
{
    broadcastNewMessage(chatId, message, s ? s->userId() : -1);
}

void ChatServer::broadcastNewMessage(qint64 chatId,
                                     const QJsonObject &message,
                                     qint64 exceptUserId)
{
    const QJsonObject push{
        {"type",    "new_message"},
        {"chat_id", static_cast<double>(chatId)},
        {"message", message},
    };

    const QVector<qint64> members = m_db.chatMemberIds(chatId);
    for (qint64 uid : members) {
        if (uid == exceptUserId)
            continue;
        const QList<Session *> sessions = m_byUser.values(uid);
        for (Session *s : sessions)
            s->sendJson(push);
    }
}
