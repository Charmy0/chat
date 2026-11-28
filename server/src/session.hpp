#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QSslError>

class QSslSocket;
class ChatService;


class Session : public QObject {
    Q_OBJECT
public:
    Session(QSslSocket *socket, ChatService &service, QObject *parent = nullptr);

    qint64  userId() const;
    QString peerAddress() const;

    void sendJson(const QJsonObject &obj);

signals:
    void closed(Session *self);
    void authenticated(Session *self, qint64 userId);
    void messagePosted(Session *self, qint64 chatId, const QJsonObject &message);

private slots:
    void onReadyRead();
    void onDisconnected();
    void onSslErrors(const QList<QSslError> &errors);
    void onSocketError();

private:
    QSslSocket *m_socket;
    ChatService &m_service;
    QByteArray  m_buffer;
    qint64      m_userId = -1;
    QString     m_peer;
};
