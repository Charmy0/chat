#pragma once

#include "connection.hpp"

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QObject>
#include <QString>

#include <functional>

struct ChatInfo {
    qint64  id = -1;
    QString code;
    QString title;
    int     members = 0;
};

struct ChatMessage {
    qint64  chatId = -1;
    QString sender;
    QString time;     
    QString text;     
};

enum class ChatKind { Public, Private, Direct };   // общий, приватный, личка

// Логика клиента 
class ChatClient : public QObject {
    Q_OBJECT
public:
    explicit ChatClient(QObject *parent = nullptr);

    void connectToServer();            // CHAT_SERVER_IP, CHAT_PORT, CHAT_TLS
    QString serverAddress() const;
    bool hasKey(qint64 chatId) const;

    void login(const QString &login, const QString &password);
    void registerUser(const QString &login, const QString &password);

    void refreshChats();
    void searchChats(const QString &query);
    void createChat(const QString &title, const QString &chatPassword, ChatKind kind);
    void joinChat(const QString &code, const QString &chatPassword);
    void loadHistory(qint64 chatId);
    void sendText(qint64 chatId, const QString &text);

signals:
    void loggedIn();
    void chatsLoaded(const QList<ChatInfo> &chats);
    void searchFinished(const QList<ChatInfo> &chats);
    void chatCreated(const ChatInfo &chat);
    void chatJoined(const ChatInfo &chat);
    void historyLoaded(qint64 chatId, const QList<ChatMessage> &messages);
    void messageReceived(const ChatMessage &message);
    void errorOccurred(const QString &text);

private:
    using Callback = std::function<void(const QJsonObject &reply)>;

    void request(const QString &type, QJsonObject fields, Callback onOk);
    void onPacket(const QJsonObject &packet);
    void authenticate(const QString &type, const QString &login, const QString &password);
    ChatMessage toMessage(const QJsonObject &json) const;

    Connection m_connection;
    QString    m_host;
    quint16    m_port = 9999;

    int                      m_nextId = 0;
    QMap<int, Callback>      m_pending;   
    QMap<qint64, QByteArray> m_keys;      // chat_id -> ключ чата, только в памяти
};
