#pragma once

#include <QHash>
#include <QObject>
#include <QTcpServer>

class Database;
class ChatService;
class Session;


class ChatServer : public QTcpServer {
    Q_OBJECT
public:
    explicit ChatServer(Database &db, QObject *parent = nullptr);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private slots:
    void onSessionClosed(Session *s);
    void onSessionAuthenticated(Session *s, qint64 userId);

    
    void broadcastNewMessage(qint64 chatId,
                             const QJsonObject &message,
                             qint64 exceptUserId = -1);

private:
    Database             &m_db;
    ChatService          *m_service;      
    QHash<qint64, Session *> m_byUser;    
};