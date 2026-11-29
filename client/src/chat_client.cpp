#include "chat_client.hpp"

#include "crypto.hpp"

#include <QDateTime>
#include <QJsonArray>

namespace {

const QMap<QString, QString> ErrorTexts = {
    {"not_authenticated", "Вы не вошли в систему"},
    {"bad_login",         "Логин: от 3 до 32 символов"},
    {"bad_password",      "Пароль: от 6 символов"},
    {"login_taken",       "Такой логин уже занят"},
    {"bad_credentials",   "Неверный логин или пароль"},
    {"bad_title",         "Название чата: от 1 до 64 символов"},
    {"not_found",         "Чат с таким кодом не найден"},
    {"chat_full",         "В чате нет свободных мест"},
    {"not_member",        "Вы не участник этого чата"},
    {"code_taken",        "Код чата уже занят, попробуйте ещё раз"},
};

QString errorText(const QString &code)
{
    return ErrorTexts.value(code, "Ошибка сервера: " + code);
}

// Код выбирает клиент: от него зависит ключ чата, а ключ нужен до создания чата.
QString generateCode()
{
    static const QByteArray alphabet = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";   // 32 символа
    QString code;
    for (char byte : Crypto::randomBytes(10))
        code += QLatin1Char(alphabet[static_cast<quint8>(byte) & 31]);
    return code;
}

QString asText(const QByteArray &base64) { return QString::fromLatin1(base64); }

ChatInfo toChatInfo(const QJsonObject &json)
{
    ChatInfo c;
    c.id      = static_cast<qint64>(json.value("chat_id").toDouble(-1));
    c.code    = json.value("code").toString();
    c.title   = json.value("title").toString();
    c.members = json.value("members").toInt();
    return c;
}

QList<ChatInfo> toChatList(const QJsonObject &reply)
{
    QList<ChatInfo> list;
    for (const QJsonValue &v : reply.value("chats").toArray())
        list.append(toChatInfo(v.toObject()));
    return list;
}

} // namespace

ChatClient::ChatClient(QObject *parent) : QObject(parent)
{
    m_host = qEnvironmentVariable("CHAT_SERVER_IP", "127.0.0.1");
    m_port = qEnvironmentVariable("CHAT_PORT", "9999").toUShort();

    connect(&m_connection, &Connection::packetReceived, this, &ChatClient::onPacket);
    connect(&m_connection, &Connection::errorOccurred, this, [this](const QString &reason) {
        emit errorOccurred("Ошибка соединения с " + serverAddress() + ": " + reason);
    });
}

void ChatClient::connectToServer()
{
    const bool useTls = !qEnvironmentVariable("CHAT_TLS").isEmpty();
    m_connection.connectToServer(m_host, m_port, useTls);
}

QString ChatClient::serverAddress() const
{
    return m_host + ":" + QString::number(m_port);
}

bool ChatClient::hasKey(qint64 chatId) const
{
    return m_keys.contains(chatId);
}

void ChatClient::request(const QString &type, QJsonObject fields, Callback onOk)
{
    const int id = ++m_nextId;
    fields["type"] = type;
    fields["id"]   = id;

    m_pending[id] = onOk;
    if (!m_connection.send(fields)) {
        m_pending.remove(id);
        emit errorOccurred("Нет соединения с сервером");
    }
}

void ChatClient::onPacket(const QJsonObject &packet)
{
    // Сообщение от другого участника: приходит без id.
    if (packet.value("type").toString() == "new_message") {
        emit messageReceived(toMessage(packet.value("message").toObject()));
        return;
    }

    const Callback onOk = m_pending.take(packet.value("id").toInt());
    if (!onOk)
        return;

    if (packet.contains("error"))
        emit errorOccurred(errorText(packet.value("error").toString()));
    else
        onOk(packet);
}

void ChatClient::login(const QString &login, const QString &password)
{
    authenticate("login", login, password);
}

void ChatClient::registerUser(const QString &login, const QString &password)
{
    authenticate("register", login, password);   // сервер после регистрации сразу считает вошедшим
}

void ChatClient::authenticate(const QString &type, const QString &login, const QString &password)
{
    request(type, {{"login", login}, {"password", password}}, [this](const QJsonObject &) {
        refreshChats();
        emit loggedIn();
    });
}

void ChatClient::refreshChats()
{
    request("my_chats", {}, [this](const QJsonObject &r) { emit chatsLoaded(toChatList(r)); });
}

void ChatClient::searchChats(const QString &query)
{
    request("search_chats", {{"query", query}},
            [this](const QJsonObject &r) { emit searchFinished(toChatList(r)); });
}

void ChatClient::createChat(const QString &title, const QString &chatPassword, ChatKind kind)
{
    if (chatPassword.size() < 8) {
        emit errorOccurred("Пароль чата должен быть не короче 8 символов");
        return;
    }

    // Слово "ok", зашифрованное ключом чата, нужно для проверки пароля при вступлении.
    const QString code = generateCode();
    const QByteArray key = Crypto::deriveChatKey(chatPassword, code);
    QByteArray nonce;
    const QByteArray cipher = Crypto::encrypt(key, "ok", nonce);

    const QJsonObject fields{
        {"code",         code},
        {"title",        title},
        {"is_hidden",    kind != ChatKind::Public},
        {"max_members",  kind == ChatKind::Direct ? 2 : 0},
        {"check_nonce",  asText(nonce)},
        {"check_cipher", asText(cipher)},
    };
    request("create_chat", fields, [this, key, title](const QJsonObject &r) {
        ChatInfo chat;
        chat.id    = static_cast<qint64>(r.value("chat_id").toDouble());
        chat.code  = r.value("code").toString();
        chat.title = title;

        m_keys[chat.id] = key;
        refreshChats();
        emit chatCreated(chat);
    });
}

void ChatClient::joinChat(const QString &code, const QString &chatPassword)
{
    // 1) chat_info  2) проверка пароля на клиенте  3) join_chat 
    request("chat_info", {{"code", code}}, [this, chatPassword](const QJsonObject &info) {
        const QString realCode = info.value("code").toString();

        const QByteArray key = Crypto::deriveChatKey(chatPassword, realCode);
        const QByteArray check = Crypto::decrypt(key,
                                                 info.value("check_cipher").toString().toLatin1(),
                                                 info.value("check_nonce").toString().toLatin1());
        if (check != "ok") {
            emit errorOccurred("Неверный пароль чата");
            return;
        }

        request("join_chat", {{"code", realCode}}, [this, key](const QJsonObject &r) {
            const ChatInfo chat = toChatInfo(r);
            m_keys[chat.id] = key;
            refreshChats();
            emit chatJoined(chat);
        });
    });
}

void ChatClient::loadHistory(qint64 chatId)
{
    request("history", {{"chat_id", static_cast<double>(chatId)}, {"limit", 100}},
            [this, chatId](const QJsonObject &r) {
        QList<ChatMessage> messages;
        for (const QJsonValue &v : r.value("messages").toArray())
            messages.append(toMessage(v.toObject()));
        emit historyLoaded(chatId, messages);
    });
}

void ChatClient::sendText(qint64 chatId, const QString &text)
{
    if (!hasKey(chatId)) {
        emit errorOccurred("Нет ключа чата: сначала введите пароль чата");
        return;
    }

    QByteArray nonce;
    const QByteArray cipher = Crypto::encrypt(m_keys.value(chatId), text.toUtf8(), nonce);

    request("send_message",
            {{"chat_id", static_cast<double>(chatId)}, {"nonce", asText(nonce)}, {"ciphertext", asText(cipher)}},
            [this](const QJsonObject &r) {
        emit messageReceived(toMessage(r.value("message").toObject()));
    });
}

ChatMessage ChatClient::toMessage(const QJsonObject &json) const
{
    ChatMessage m;
    m.chatId = static_cast<qint64>(json.value("chat_id").toDouble(-1));
    m.sender = json.value("sender").toString();
    m.time   = QDateTime::fromString(json.value("time").toString(), Qt::ISODate)
                   .toLocalTime().toString("HH:mm");

    const QByteArray plain = Crypto::decrypt(m_keys.value(m.chatId),
                                             json.value("ciphertext").toString().toLatin1(),
                                             json.value("nonce").toString().toLatin1());
    m.text = plain.isNull() ? QString("[не удалось расшифровать]") : QString::fromUtf8(plain);
    return m;
}
