#include "chat_service.hpp"

#include "crypto.hpp"
#include "database.hpp"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonValue>
#include <QRandomGenerator>

#include <cmath>

namespace {

constexpr int MinLoginLen    = 3;
constexpr int MaxLoginLen    = 32;
constexpr int MinPasswordLen = 6;
constexpr int MaxPasswordLen = 256;
constexpr int MaxTitleLen    = 64;
constexpr int MaxQueryLen    = 64;
constexpr int MaxMembersCap  = 10000;
constexpr int DefaultHistory = 100;
constexpr int MaxHistory     = 500;
constexpr int MaxCipherBytes = 512 * 1024;
constexpr int CodeLength     = 10;

QJsonObject errorResponse(const QJsonValue &id, const QString &code)
{
    return QJsonObject{{"id", id}, {"error", code}};
}

QJsonObject okResponse(const QJsonValue &id)
{
    return QJsonObject{{"id", id}, {"ok", true}};
}

// Целое число из JSON (JSON хранит числа как double).
bool getInt(const QJsonObject &o, const char *key, qint64 &out)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (!v.isDouble())
        return false;
    const double d = v.toDouble();
    if (!std::isfinite(d) || d != std::floor(d) || std::fabs(d) > 9007199254740992.0)
        return false;
    out = static_cast<qint64>(d);
    return true;
}

bool getBlob(const QJsonObject &o, const char *key, QByteArray &out)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (!v.isString())
        return false;
    const auto r = QByteArray::fromBase64Encoding(v.toString().toLatin1(),
                       QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
    if (r.decodingStatus != QByteArray::Base64DecodingStatus::Ok || r.decoded.isEmpty())
        return false;
    out = r.decoded;
    return true;
}

QString b64(const QByteArray &b) { return QString::fromLatin1(b.toBase64()); }

QString isoTime(const QString &sqliteTime)
{
    QDateTime dt = QDateTime::fromString(sqliteTime, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    dt.setTimeSpec(Qt::UTC);
    return dt.isValid() ? dt.toString(Qt::ISODate) : sqliteTime;
}

QJsonObject messageToJson(const MessageRecord &m)
{
    return QJsonObject{
        {"id",         static_cast<double>(m.id)},
        {"chat_id",    static_cast<double>(m.chatId)},
        {"sender_id",  static_cast<double>(m.senderId)},
        {"sender",     m.senderLogin},
        {"nonce",      b64(m.nonce)},
        {"ciphertext", b64(m.ciphertext)},
        {"time",       isoTime(m.createdAt)},
    };
}

QJsonObject summaryToJson(const ChatSummary &c)
{
    return QJsonObject{
        {"chat_id",   static_cast<double>(c.id)},
        {"code",      c.code},
        {"title",     c.title},
        {"members",   c.memberCount},
        {"is_hidden", c.isHidden},
    };
}

QString generateCode()
{
    static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   
    QString code;
    code.reserve(CodeLength);
    for (int i = 0; i < CodeLength; ++i)
        code += QLatin1Char(alphabet[QRandomGenerator::system()->bounded(32)]);
    return code;
}

QString normalizeCode(const QString &s) { return s.trimmed().toUpper(); }

// Код, выбранный клиентом: ровно CodeLength символов из того же алфавита, что у generateCode().
bool isValidCode(const QString &code)
{
    static const QString alphabet = QStringLiteral("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
    if (code.size() != CodeLength)
        return false;
    for (const QChar &ch : code)
        if (!alphabet.contains(ch))
            return false;
    return true;
}

} // namespace

ChatService::ChatService(Database &db) : m_db(db) {}

QJsonObject ChatService::handle(const QJsonObject &request, qint64 userId)
{
    const QString type = request.value("type").toString();
    const QJsonValue id = request.value("id");

    if (type == "register")   return onRegister(request);
    if (type == "login")      return onLogin(request);

    if (userId < 0)
        return errorResponse(id, "not_authenticated");

    if (type == "create_chat")  return onCreateChat(request, userId);
    if (type == "search_chats") return onSearchChats(request, userId);
    if (type == "chat_info")    return onChatInfo(request, userId);
    if (type == "join_chat")    return onJoinChat(request, userId);
    if (type == "my_chats")     return onMyChats(request, userId);
    if (type == "history")      return onHistory(request, userId);
    if (type == "send_message") return onSendMessage(request, userId);

    return errorResponse(id, "unknown_type");
}

QJsonObject ChatService::onRegister(const QJsonObject &req)
{
    const QJsonValue id = req.value("id");
    if (!req.value("login").isString() || !req.value("password").isString())
        return errorResponse(id, "bad_request");

    const QString login    = req.value("login").toString().trimmed();
    const QString password = req.value("password").toString();
    if (login.size() < MinLoginLen || login.size() > MaxLoginLen)
        return errorResponse(id, "bad_login");
    if (password.size() < MinPasswordLen || password.size() > MaxPasswordLen)
        return errorResponse(id, "bad_password");

    UserRecord existing;
    if (m_db.findUserByLogin(login, existing))
        return errorResponse(id, "login_taken");

    const QByteArray salt = Crypto::randomBytes(16);
    const QByteArray hash = Crypto::hashPassword(password, salt);
    qint64 userId = -1;
    if (!m_db.createUser(login, salt, hash, userId))
        return errorResponse(id, "login_taken");   

    QJsonObject r = okResponse(id);
    r["user_id"] = static_cast<double>(userId);
    r["login"]   = login;
    return r;
}

QJsonObject ChatService::onLogin(const QJsonObject &req)
{
    const QJsonValue id = req.value("id");
    if (!req.value("login").isString() || !req.value("password").isString())
        return errorResponse(id, "bad_request");

    const QString login    = req.value("login").toString().trimmed();
    const QString password = req.value("password").toString();
    if (password.size() > MaxPasswordLen)
        return errorResponse(id, "bad_credentials");

    UserRecord u;
    if (!m_db.findUserByLogin(login, u)) {
        // Тратим то же время, чтобы по задержке нельзя было отличить «нет такого логина».
        Crypto::hashPassword(password, Crypto::randomBytes(16));
        return errorResponse(id, "bad_credentials");
    }
    if (!Crypto::verifyPassword(password, u.salt, u.hash))
        return errorResponse(id, "bad_credentials");

    QJsonObject r = okResponse(id);
    r["user_id"] = static_cast<double>(u.id);
    r["login"]   = u.login;
    return r;
}

QJsonObject ChatService::onCreateChat(const QJsonObject &req, qint64 userId)
{
    const QJsonValue id = req.value("id");

    const QString title = req.value("title").toString().trimmed();
    if (title.isEmpty() || title.size() > MaxTitleLen)
        return errorResponse(id, "bad_title");

    const QJsonValue hiddenV = req.value("is_hidden");
    if (!hiddenV.isBool() && !hiddenV.isUndefined())
        return errorResponse(id, "bad_request");
    const bool isHidden = hiddenV.toBool(false);

    qint64 maxMembers = 0;
    if (req.contains("max_members")) {
        if (!getInt(req, "max_members", maxMembers) || maxMembers < 0 || maxMembers > MaxMembersCap)
            return errorResponse(id, "bad_max_members");
    }

    QByteArray checkNonce, checkCipher;
    if (!getBlob(req, "check_nonce", checkNonce) || checkNonce.size() != Crypto::NonceSize
        || !getBlob(req, "check_cipher", checkCipher) || checkCipher.size() < Crypto::MacSize
        || checkCipher.size() > 1024)
        return errorResponse(id, "bad_check");

    // Ключ чата считается от кода, поэтому клиент может прислать свой код (поле "code"):
    // иначе он не успел бы зашифровать проверочное слово до создания чата.
    if (req.contains("code")) {
        const QString code = normalizeCode(req.value("code").toString());
        if (!isValidCode(code))
            return errorResponse(id, "bad_code");
        qint64 chatId = -1;
        if (!m_db.createChat(code, title, isHidden, static_cast<int>(maxMembers),
                             checkNonce, checkCipher, userId, chatId))
            return errorResponse(id, "code_taken");
        QJsonObject r = okResponse(id);
        r["code"]    = code;
        r["chat_id"] = static_cast<double>(chatId);
        return r;
    }

    for (int attempt = 0; attempt < 5; ++attempt) {
        const QString code = generateCode();
        qint64 chatId = -1;
        if (m_db.createChat(code, title, isHidden, static_cast<int>(maxMembers),
                            checkNonce, checkCipher, userId, chatId)) {
            QJsonObject r = okResponse(id);
            r["code"]    = code;
            r["chat_id"] = static_cast<double>(chatId);
            return r;
        }
    }
    return errorResponse(id, "internal");
}

QJsonObject ChatService::onSearchChats(const QJsonObject &req, qint64)
{
    const QJsonValue id = req.value("id");
    const QString query = req.value("query").toString().trimmed();
    if (query.size() > MaxQueryLen)
        return errorResponse(id, "bad_request");

    QVector<ChatSummary> found;
    if (!m_db.searchChats(query, found))
        return errorResponse(id, "internal");

    QJsonArray arr;
    for (const ChatSummary &c : found)
        arr.append(summaryToJson(c));

    QJsonObject r = okResponse(id);
    r["chats"] = arr;
    return r;
}

QJsonObject ChatService::onChatInfo(const QJsonObject &req, qint64)
{
    const QJsonValue id = req.value("id");
    ChatRecord c;
    if (!req.value("code").isString()
        || !m_db.findChatByCode(normalizeCode(req.value("code").toString()), c))
        return errorResponse(id, "not_found");

    QJsonObject r = okResponse(id);
    r["code"]         = c.code;      // каноничный код: от него клиент считает соль ключа
    r["title"]        = c.title;
    r["check_nonce"]  = b64(c.checkNonce);
    r["check_cipher"] = b64(c.checkCipher);
    return r;
}

QJsonObject ChatService::onJoinChat(const QJsonObject &req, qint64 userId)
{
    const QJsonValue id = req.value("id");
    ChatRecord c;
    if (!req.value("code").isString()
        || !m_db.findChatByCode(normalizeCode(req.value("code").toString()), c))
        return errorResponse(id, "not_found");

    if (!m_db.isMember(c.id, userId)) {
        if (c.maxMembers > 0 && m_db.memberCount(c.id) >= c.maxMembers)
            return errorResponse(id, "chat_full");
        if (!m_db.joinChat(c.id, userId))
            return errorResponse(id, "internal");
    }

    QJsonObject r = okResponse(id);
    r["chat_id"] = static_cast<double>(c.id);
    r["code"]    = c.code;
    r["title"]   = c.title;
    return r;
}

QJsonObject ChatService::onMyChats(const QJsonObject &req, qint64 userId)
{
    const QJsonValue id = req.value("id");
    QVector<ChatSummary> chats;
    if (!m_db.listUserChats(userId, chats))
        return errorResponse(id, "internal");

    QJsonArray arr;
    for (const ChatSummary &c : chats)
        arr.append(summaryToJson(c));

    QJsonObject r = okResponse(id);
    r["chats"] = arr;
    return r;
}

QJsonObject ChatService::onHistory(const QJsonObject &req, qint64 userId)
{
    const QJsonValue id = req.value("id");
    qint64 chatId = 0;
    if (!getInt(req, "chat_id", chatId))
        return errorResponse(id, "bad_request");

    qint64 limit = DefaultHistory;
    if (req.contains("limit") && !getInt(req, "limit", limit))
        return errorResponse(id, "bad_request");
    limit = qBound<qint64>(1, limit, MaxHistory);

    if (!m_db.isMember(chatId, userId))
        return errorResponse(id, "not_member");

    QVector<MessageRecord> msgs;
    if (!m_db.history(chatId, static_cast<int>(limit), msgs))
        return errorResponse(id, "internal");

    QJsonArray arr;
    for (const MessageRecord &m : msgs)
        arr.append(messageToJson(m));

    QJsonObject r = okResponse(id);
    r["chat_id"]  = static_cast<double>(chatId);
    r["messages"] = arr;
    return r;
}

QJsonObject ChatService::onSendMessage(const QJsonObject &req, qint64 userId)
{
    const QJsonValue id = req.value("id");
    qint64 chatId = 0;
    QByteArray nonce, cipher;
    if (!getInt(req, "chat_id", chatId)
        || !getBlob(req, "nonce", nonce) || nonce.size() != Crypto::NonceSize
        || !getBlob(req, "ciphertext", cipher)
        || cipher.size() < Crypto::MacSize || cipher.size() > MaxCipherBytes)
        return errorResponse(id, "bad_request");

    if (!m_db.isMember(chatId, userId))
        return errorResponse(id, "not_member");

    qint64 msgId = -1;
    MessageRecord rec;
    if (!m_db.addMessage(chatId, userId, nonce, cipher, msgId)
        || !m_db.findMessageById(msgId, rec))
        return errorResponse(id, "internal");

    QJsonObject r = okResponse(id);
    r["message"] = messageToJson(rec);    // Session по нему разошлёт new_message
    return r;
}
