#include "database.hpp"

#include <QAtomicInteger>
#include <QDebug>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace {

QAtomicInteger<int> g_connCounter(0);

void logError(const char *where, const QSqlQuery &q)
{
    qWarning() << "SQL error in" << where << ":" << q.lastError().text();
}

QString escapeLike(const QString &s)
{
    QString out;
    out.reserve(s.size());
    for (const QChar c : s) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('%') || c == QLatin1Char('_'))
            out += QLatin1Char('\\');
        out += c;
    }
    return out;
}

void fillSummary(QSqlQuery &q, ChatSummary &c)
{
    c.id          = q.value(0).toLongLong();
    c.code        = q.value(1).toString();
    c.title       = q.value(2).toString();
    c.isHidden    = q.value(3).toInt() != 0;
    c.memberCount = q.value(4).toInt();
}

void fillMessage(QSqlQuery &q, MessageRecord &m)
{
    m.id          = q.value(0).toLongLong();
    m.chatId      = q.value(1).toLongLong();
    m.senderId    = q.value(2).toLongLong();
    m.senderLogin = q.value(3).toString();
    m.nonce       = q.value(4).toByteArray();
    m.ciphertext  = q.value(5).toByteArray();
    m.createdAt   = q.value(6).toString();
}

constexpr const char *kSummarySelect =
    "SELECT c.id, c.code, c.title, c.is_hidden, "
    "       (SELECT COUNT(*) FROM chat_members m WHERE m.chat_id = c.id) AS cnt "
    "FROM chats c ";

constexpr const char *kMessageSelect =
    "SELECT m.id, m.chat_id, m.sender_id, u.login, m.nonce, m.ciphertext, m.created_at "
    "FROM messages m JOIN users u ON u.id = m.sender_id ";

} // namespace

Database::Database(const QString &path)
    : m_path(path)
    , m_connName(QStringLiteral("chatdb_%1").arg(g_connCounter.fetchAndAddRelaxed(1)))
{
    m_db = QSqlDatabase::addDatabase("QSQLITE", m_connName);
    m_db.setDatabaseName(m_path);
}

Database::~Database()
{
    if (m_db.isOpen())
        m_db.close();
    m_db = QSqlDatabase();                       // отпустить handle до removeDatabase
    QSqlDatabase::removeDatabase(m_connName);
}

bool Database::open()
{
    if (!m_db.open()) {
        qWarning() << "cannot open database:" << m_db.lastError().text();
        return false;
    }
    QSqlQuery q(m_db);
    return q.exec("PRAGMA foreign_keys = ON");
}

bool Database::initSchema()
{
    static const char *schema[] = {
        R"(CREATE TABLE IF NOT EXISTS users (
               id    INTEGER PRIMARY KEY AUTOINCREMENT,
               login TEXT NOT NULL UNIQUE COLLATE NOCASE,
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
        if (!q.exec(QString::fromUtf8(sql))) {
            logError("initSchema", q);
            return false;
        }
    }
    return true;
}

bool Database::createUser(const QString &login, const QByteArray &salt,
                          const QByteArray &hash, qint64 &userIdOut)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO users(login, salt, hash) VALUES (?, ?, ?)");
    q.addBindValue(login);
    q.addBindValue(salt);
    q.addBindValue(hash);
    if (!q.exec())
        return false;           
    userIdOut = q.lastInsertId().toLongLong();
    return true;
}

bool Database::findUserByLogin(const QString &login, UserRecord &out)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT id, login, salt, hash FROM users WHERE login = ?");
    q.addBindValue(login);
    if (!q.exec()) {
        logError("findUserByLogin", q);
        return false;
    }
    if (!q.next())
        return false;
    out.id    = q.value(0).toLongLong();
    out.login = q.value(1).toString();
    out.salt  = q.value(2).toByteArray();
    out.hash  = q.value(3).toByteArray();
    return true;
}

bool Database::createChat(const QString &code, const QString &title, bool isHidden,
                          int maxMembers, const QByteArray &checkNonce,
                          const QByteArray &checkCipher, qint64 creatorId,
                          qint64 &chatIdOut)
{
    if (!m_db.transaction())
        return false;

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO chats(code, title, is_hidden, max_members, check_nonce, check_cipher) "
              "VALUES (?, ?, ?, ?, ?, ?)");
    q.addBindValue(code);
    q.addBindValue(title);
    q.addBindValue(isHidden ? 1 : 0);
    q.addBindValue(maxMembers);
    q.addBindValue(checkNonce);
    q.addBindValue(checkCipher);
    if (!q.exec()) {
        m_db.rollback();
        return false;         
    }
    const qint64 chatId = q.lastInsertId().toLongLong();

    QSqlQuery m(m_db);
    m.prepare("INSERT INTO chat_members(chat_id, user_id) VALUES (?, ?)");
    m.addBindValue(chatId);
    m.addBindValue(creatorId);
    if (!m.exec()) {
        logError("createChat/member", m);
        m_db.rollback();
        return false;
    }
    if (!m_db.commit()) {
        m_db.rollback();
        return false;
    }
    chatIdOut = chatId;
    return true;
}

bool Database::findChatByCode(const QString &code, ChatRecord &out)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT id, code, title, is_hidden, max_members, check_nonce, check_cipher "
              "FROM chats WHERE code = ?");
    q.addBindValue(code);
    if (!q.exec()) {
        logError("findChatByCode", q);
        return false;
    }
    if (!q.next())
        return false;
    out.id          = q.value(0).toLongLong();
    out.code        = q.value(1).toString();
    out.title       = q.value(2).toString();
    out.isHidden    = q.value(3).toInt() != 0;
    out.maxMembers  = q.value(4).toInt();
    out.checkNonce  = q.value(5).toByteArray();
    out.checkCipher = q.value(6).toByteArray();
    return true;
}

bool Database::searchChats(const QString &query, QVector<ChatSummary> &out)
{
    out.clear();
    QSqlQuery q(m_db);
    q.prepare(QString::fromLatin1(kSummarySelect) +
              "WHERE c.is_hidden = 0 AND c.title LIKE ? ESCAPE '\\' "
              "ORDER BY c.title COLLATE NOCASE, c.id LIMIT 50");
    q.addBindValue(QStringLiteral("%") + escapeLike(query) + QStringLiteral("%"));
    if (!q.exec()) {
        logError("searchChats", q);
        return false;
    }
    while (q.next()) {
        ChatSummary c;
        fillSummary(q, c);
        out.push_back(c);
    }
    return true;
}

bool Database::listUserChats(qint64 userId, QVector<ChatSummary> &out)
{
    out.clear();
    QSqlQuery q(m_db);
    q.prepare(QString::fromLatin1(kSummarySelect) +
              "JOIN chat_members me ON me.chat_id = c.id "
              "WHERE me.user_id = ? ORDER BY c.id");
    q.addBindValue(userId);
    if (!q.exec()) {
        logError("listUserChats", q);
        return false;
    }
    while (q.next()) {
        ChatSummary c;
        fillSummary(q, c);
        out.push_back(c);
    }
    return true;
}


bool Database::isMember(qint64 chatId, qint64 userId)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT 1 FROM chat_members WHERE chat_id = ? AND user_id = ?");
    q.addBindValue(chatId);
    q.addBindValue(userId);
    if (!q.exec()) {
        logError("isMember", q);
        return false;
    }
    return q.next();
}

int Database::memberCount(qint64 chatId)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT COUNT(*) FROM chat_members WHERE chat_id = ?");
    q.addBindValue(chatId);
    if (!q.exec() || !q.next())
        return 0;
    return q.value(0).toInt();
}

bool Database::joinChat(qint64 chatId, qint64 userId)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT OR IGNORE INTO chat_members(chat_id, user_id) VALUES (?, ?)");
    q.addBindValue(chatId);
    q.addBindValue(userId);
    if (!q.exec()) {
        logError("joinChat", q);
        return false;
    }
    return true;
}

QVector<qint64> Database::chatMemberIds(qint64 chatId)
{
    QVector<qint64> ids;
    QSqlQuery q(m_db);
    q.prepare("SELECT user_id FROM chat_members WHERE chat_id = ?");
    q.addBindValue(chatId);
    if (!q.exec()) {
        logError("chatMemberIds", q);
        return ids;
    }
    while (q.next())
        ids.push_back(q.value(0).toLongLong());
    return ids;
}

bool Database::addMessage(qint64 chatId, qint64 senderId, const QByteArray &nonce,
                          const QByteArray &ciphertext, qint64 &msgIdOut)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO messages(chat_id, sender_id, nonce, ciphertext) VALUES (?, ?, ?, ?)");
    q.addBindValue(chatId);
    q.addBindValue(senderId);
    q.addBindValue(nonce);
    q.addBindValue(ciphertext);
    if (!q.exec()) {
        logError("addMessage", q);
        return false;
    }
    msgIdOut = q.lastInsertId().toLongLong();
    return true;
}

bool Database::findMessageById(qint64 messageId, MessageRecord &out)
{
    QSqlQuery q(m_db);
    q.prepare(QString::fromLatin1(kMessageSelect) + "WHERE m.id = ?");
    q.addBindValue(messageId);
    if (!q.exec()) {
        logError("findMessageById", q);
        return false;
    }
    if (!q.next())
        return false;
    fillMessage(q, out);
    return true;
}

bool Database::history(qint64 chatId, int limit, QVector<MessageRecord> &out)
{
    out.clear();
    QSqlQuery q(m_db);
    q.prepare("SELECT * FROM ("
              + QString::fromLatin1(kMessageSelect) +
              "WHERE m.chat_id = ? ORDER BY m.id DESC LIMIT ?) ORDER BY id ASC");
    q.addBindValue(chatId);
    q.addBindValue(limit);
    if (!q.exec()) {
        logError("history", q);
        return false;
    }
    while (q.next()) {
        MessageRecord m;
        fillMessage(q, m);
        out.push_back(m);
    }
    return true;
}
