#include "session.hpp"

#include "chat_service.hpp"
#include "protocol.hpp"

#include <QDebug>
#include <QHostAddress>
#include <QSslError>
#include <QSslSocket>

Session::Session(QSslSocket *socket, ChatService &service, QObject *parent)
    : QObject(parent)
    , m_socket(socket)
    , m_service(service)
    , m_peer(socket->peerAddress().toString())
{
    m_socket->setParent(this);
    connect(m_socket, &QSslSocket::readyRead,    this, &Session::onReadyRead);
    connect(m_socket, &QSslSocket::disconnected, this, &Session::onDisconnected);
    connect(m_socket, qOverload<const QList<QSslError>&>(&QSslSocket::sslErrors),
            this, &Session::onSslErrors);
    connect(m_socket, &QAbstractSocket::errorOccurred, this, &Session::onSocketError);
}

qint64 Session::userId() const { return m_userId; }

QString Session::peerAddress() const { return m_peer; }

void Session::sendJson(const QJsonObject &obj)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(Protocol::encodeFrame(obj));
}

void Session::onReadyRead()
{
    if (!m_socket)
        return;

    m_buffer.append(m_socket->readAll());

    for (;;) {
        const bool hadData = !m_buffer.isEmpty();
        QJsonObject request;
        if (!Protocol::tryExtractFrame(m_buffer, request)) {
            if (hadData && m_buffer.isEmpty()) {
                qWarning() << "protocol violation from" << m_peer << "- disconnecting";
                m_socket->disconnectFromHost();
            }
            break;
        }

        const QString type = request.value("type").toString();
        const QJsonObject response = m_service.handle(request, m_userId);
        const bool ok = response.value("ok").toBool(false);

        if (ok && (type == "login" || type == "register")) {
            const qint64 uid = static_cast<qint64>(response.value("user_id").toDouble(-1));
            if (uid >= 0) {
                m_userId = uid;
                qInfo() << "user" << uid << (type == "login" ? "logged in" : "registered")
                        << "from" << m_peer;
                emit authenticated(this, m_userId);
            }
        } else if (!ok && type == "login") {
            qInfo() << "failed login from" << m_peer;      
        }

        sendJson(response);                          

        if (ok && type == "send_message") {              
            const QJsonObject msg = response.value("message").toObject();
            emit messagePosted(this, static_cast<qint64>(msg.value("chat_id").toDouble(-1)), msg);
        }

        if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
            break;
    }
}

void Session::onDisconnected()
{
    emit closed(this);
    deleteLater();
}

void Session::onSslErrors(const QList<QSslError> &errors)
{
    for (const auto &e : errors)
        qWarning() << "TLS error from" << m_peer << ":" << e.errorString();
}

void Session::onSocketError()
{
    if (m_socket)
        qInfo() << "socket error from" << m_peer << ":" << m_socket->errorString();
}
