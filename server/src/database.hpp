#pragma once

#include <QByteArray>
#include <QSqlDatabase>
#include <QString>
#include <QVector>

struct UserRecord {
    qint64  id   = -1;
    QString login;
    QByteArray salt;
    QByteArray hash;
};

struct ChatRecord {
    qint64  id        = -1;
    QString code;
    QString title;
    bool    isHidden  = false;
    int     maxMembers = 0;
    QByteArray checkNonce;
    QByteArray checkCipher;
};

struct ChatSummary {
    qint64  id           = -1;
    QString code;
    QString title;
    int     memberCount  = 0;
    bool    isHidden     = false;
};

struct MessageRecord {
    qint64  id = -1;
    qint64  chatId = -1;
    qint64  senderId = -1;
    QString senderLogin;
    QByteArray nonce;
    QByteArray ciphertext;
    QString createdAt;
};


class Database {
public:
    explicit Database(const QString &path);
    ~Database();

    bool open();          // PRAGMA foreign_keys = ON
    bool initSchema();    // CREATE TABLE IF NOT EXISTS ...


    bool createUser(const QString &login,
                    const QByteArray &salt,
                    const QByteArray &hash,
                    qint64 &userIdOut);
    bool findUserByLogin(const QString &login, UserRecord &out);


    bool createChat(const QString &code,
                    const QString &title,
                    bool isHidden,
                    int maxMembers,
                    const QByteArray &checkNonce,
                    const QByteArray &checkCipher,
                    qint64 creatorId,
                    qint64 &chatIdOut);
    bool findChatByCode(const QString &code, ChatRecord &out);
    bool searchChats(const QString &query, QVector<ChatSummary> &out);
    bool listUserChats(qint64 userId, QVector<ChatSummary> &out);


    bool isMember(qint64 chatId, qint64 userId);
    int  memberCount(qint64 chatId);
    bool joinChat(qint64 chatId, qint64 userId);
    QVector<qint64> chatMemberIds(qint64 chatId);


    bool addMessage(qint64 chatId,
                    qint64 senderId,
                    const QByteArray &nonce,
                    const QByteArray &ciphertext,
                    qint64 &msgIdOut);
    bool findMessageById(qint64 messageId, MessageRecord &out);
    bool history(qint64 chatId, int limit, QVector<MessageRecord> &out);

private:
    QString        m_path;
    QString        m_connName;  
    QSqlDatabase   m_db;
};