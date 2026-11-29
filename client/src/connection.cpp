#include "connection.hpp"

#include "protocol.hpp"

Connection::Connection(QObject *parent) : QObject(parent)
{
    connect(&m_socket, &QSslSocket::readyRead, this, &Connection::onReadyRead);
    connect(&m_socket, &QAbstractSocket::errorOccurred, this,
            [this] { emit errorOccurred(m_socket.errorString()); });

    // Сертификат самоподписанный
    connect(&m_socket, qOverload<const QList<QSslError> &>(&QSslSocket::sslErrors), this,
            [this](const QList<QSslError> &) { m_socket.ignoreSslErrors(); });
}

void Connection::connectToServer(const QString &host, quint16 port, bool useTls)
{
    if (useTls)
        m_socket.connectToHostEncrypted(host, port);
    else
        m_socket.connectToHost(host, port);
}

bool Connection::send(const QJsonObject &packet)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return false;
    m_socket.write(Protocol::encodeFrame(packet));
    return true;
}

void Connection::onReadyRead()
{
    m_buffer.append(m_socket.readAll());

    QJsonObject packet;
    while (Protocol::tryExtractFrame(m_buffer, packet))
        emit packetReceived(packet);
}
