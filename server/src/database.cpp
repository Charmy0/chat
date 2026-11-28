#include "database.hpp"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>



Database::Database(const QString &path)
    : m_path(path)
{
    m_db = QSqlDatabase::addDatabase("QSQLITE");
    m_db.setDatabaseName(m_path);
}

Database::~Database()
{
    if (m_db.isOpen())
        m_db.close();
}

bool Database::open()
{
    if (!m_db.open())
        return false;
    QSqlQuery q(m_db);
    return q.exec("PRAGMA foreign_keys = ON");
}

bool Database::initSchema()
{
    static const char *schema[] = {
        R"(CREATE TABLE IF NOT EXISTS users (
               id    INTEGER PRIMARY KEY AUTOINCREMENT,
               login TEXT NOT NULL UNIQUE,
               salt  BLOB NOT NULL,
               hash  BLOB NOT NULL))",

        R"(CREATE TABLE IF NOT EXISTS chats (
               id           INTEGER PRIMARY KEY AUTOINCREMENT,
               code         TEXT NOT NULL UNIQUE,
               title        TEXT NOT NULL,
               is_hidden    INTEGER NOT NULL DEFAULT 0,
               max_members  INTEGER NOT NULL DEFAULT 0,
               check_nonce  BLOB NOT NULL,
               check_cipher BLOB NOT NULL,
               created_at   TEXT NOT NULL DEFAULT (datetime('now'))))",

        R"(CREATE TABLE IF NOT EXISTS chat_members (
               chat_id INTEGER NOT NULL REFERENCES chats(id) ON DELETE CASCADE,
               user_id INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
               PRIMARY KEY (chat_id, user_id)))",

        R"(CREATE TABLE IF NOT EXISTS messages (
               id         INTEGER PRIMARY KEY AUTOINCREMENT,
               chat_id    INTEGER NOT NULL REFERENCES chats(id) ON DELETE CASCADE,
               sender_id  INTEGER NOT NULL REFERENCES users(id) ON DELETE CASCADE,
               nonce      BLOB NOT NULL,
               ciphertext BLOB NOT NULL,
               created_at TEXT NOT NULL DEFAULT (datetime('now'))))",

        "CREATE INDEX IF NOT EXISTS idx_messages_chat ON messages(chat_id, id)",
        "CREATE INDEX IF NOT EXISTS idx_chats_title   ON chats(title)",
    };

    QSqlQuery q(m_db);
    for (const char *sql : schema) {
        if (!q.exec(QString::fromUtf8(sql)))
            return false;
    }
    return true;
}



bool Database::createUser(const QString &, const QByteArray &,
                          const QByteArray &, qint64 &)
{
    // TODO: INSERT INTO users(login, salt, hash) VALUES (?, ?, ?)
    return false;
}

bool Database::findUserByLogin(const QString &, UserRecord &)
{
    // TODO: SELECT id, login, salt, hash FROM users WHERE login = ?
    return false;
}



bool Database::createChat(const QString &, const QString &, bool, int,
                          const QByteArray &, const QByteArray &, qint64,
                          qint64 &)
{
    // TODO
    return false;
}

bool Database::findChatByCode(const QString &, ChatRecord &)
{
    // TODO
    return false;
}

bool Database::searchChats(const QString &, QVector<ChatSummary> &)
{
    // TODO: SELECT ... WHERE is_hidden = 0 AND title LIKE '%'||?||'%'
    //       (с экранированием % и _)
    return false;
}

bool Database::listUserChats(qint64, QVector<ChatSummary> &)
{
    // TODO: JOIN chat_members + messages для получения количества участников
    return false;
}



bool Database::isMember(qint64, qint64)        { /* TODO */ return false; }
int  Database::memberCount(qint64)             { /* TODO */ return 0;     }
bool Database::joinChat(qint64, qint64)        { /* TODO */ return false; }
QVector<qint64> Database::chatMemberIds(qint64){ /* TODO */ return {};    }



bool Database::addMessage(qint64, qint64, const QByteArray &,
                          const QByteArray &, qint64 &)
{
    // TODO
    return false;
}

bool Database::history(qint64, int, QVector<MessageRecord> &)
{
    // TODO
    return false;
}