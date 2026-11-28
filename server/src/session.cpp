#include "session.hpp"

#include "chat_service.hpp"
#include "protocol.hpp"

#include <QDebug>
#include <QSslError>
#include <QSslSocket>
#include <QHostAddress>   

Session::Session(QSslSocket *socket, ChatService &service, QObject *parent)
    : QObject(parent)
    , m_socket(socket)
    , m_service(service)
{
    m_socket->setParent(this);
    connect(m_socket, &QSslSocket::readyRead,     this, &Session::onReadyRead);
    connect(m_socket, &QSslSocket::disconnected,  this, &Session::onDisconnected);
    connect(m_socket, qOverload<const QList<QSslError>&>(&QSslSocket::sslErrors), this, &Session::onSslErrors);
}

qint64 Session::userId() const { return m_userId; }

QString Session::peerAddress() const
{
    return m_socket ? m_socket->peerAddress().toString() : QString();
}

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

    QJsonObject request;
    while (Protocol::tryExtractFrame(m_buffer, request)) {
        QJsonObject response = m_service.handle(request, m_userId);

        // TODO: если type == login/register и response.ok == true,
        //       обновить m_userId из поля "user_id" и emit authenticated(this, m_userId).

        sendJson(response);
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
        qWarning() << "TLS error:" << e.errorString();
    // TODO: в dev-режиме при самоподписанном сертификате — ignoreSslErrors().
}