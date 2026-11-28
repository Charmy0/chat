#pragma once

#include <QHash>
#include <QJsonObject>
#include <QMultiHash>
#include <QObject>
#include <QSslCertificate>
#include <QSslKey>
#include <QTcpServer>

class Database;
class ChatService;
class Session;


class ChatServer : public QTcpServer {
    Q_OBJECT
public:
    explicit ChatServer(Database &db, QObject *parent = nullptr);
    ~ChatServer() override;

    // Загружает сертификат и ключ из CHAT_CERT / CHAT_KEY. Если переменные не заданы,
    // сервер работает без TLS (только для отладки) и возвращает true.
    // Если заданы, но файлы не читаются — false.
    bool initTls();
    bool tlsEnabled() const { return m_tlsEnabled; }

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private slots:
    void onSessionClosed(Session *s);
    void onSessionAuthenticated(Session *s, qint64 userId);
    void onMessagePosted(Session *s, qint64 chatId, const QJsonObject &message);

    void broadcastNewMessage(qint64 chatId,
                             const QJsonObject &message,
                             qint64 exceptUserId = -1);

private:
    Database             &m_db;
    ChatService          *m_service;
    QMultiHash<qint64, Session *> m_byUser;   // у пользователя может быть несколько подключений

    bool            m_tlsEnabled = false;
    QSslCertificate m_cert;
    QSslKey         m_key;
};
