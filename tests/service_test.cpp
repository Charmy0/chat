#include <QtTest>

#include "chat_service.hpp"
#include "crypto.hpp"
#include "database.hpp"

#include <QJsonArray>

class ChatServiceTest : public QObject {
    Q_OBJECT

    static QByteArray makeCipher(QByteArray &nonce)
    {
        return Crypto::encrypt(Crypto::randomBytes(Crypto::KeySize), "check", nonce);
    }

    static qint64 addUser(Database &db, const QString &login,
                          const QString &password = QStringLiteral("secret1"))
    {
        const QByteArray salt = Crypto::randomBytes(16);
        const QByteArray hash = Crypto::hashPassword(password, salt);
        qint64 userId = -1;
        if (!db.createUser(login, salt, hash, userId))
            return -1;
        return userId;
    }

    static qint64 addChat(Database &db, const QString &code, const QString &title,
                          bool hidden, int maxMembers, qint64 ownerId)
    {
        QByteArray nonce;
        const QByteArray cipher = makeCipher(nonce);
        qint64 chatId = -1;
        if (!db.createChat(code, title, hidden, maxMembers, nonce, cipher, ownerId, chatId))
            return -1;
        return chatId;
    }

    static QJsonObject validCreateRequest(const QString &code = QStringLiteral("ABCDEF2345"))
    {
        QByteArray nonce;
        const QByteArray cipher = makeCipher(nonce);
        return QJsonObject{
            {"type", "create_chat"},
            {"id", 1},
            {"title", "  Team room  "},
            {"is_hidden", false},
            {"max_members", 3},
            {"check_nonce", QString::fromLatin1(nonce)},
            {"check_cipher", QString::fromLatin1(cipher)},
            {"code", code},
        };
    }

    static bool isValidGeneratedCode(const QString &code)
    {
        const QString alphabet = QStringLiteral("ABCDEFGHJKLMNPQRSTUVWXYZ23456789");
        if (code.size() != 10)
            return false;
        for (const QChar ch : code) {
            if (!alphabet.contains(ch))
                return false;
        }
        return true;
    }

private slots:
    void unauthenticatedAndUnknownRequests()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        ChatService service(db);

        const QJsonObject unauthenticated =
            service.handle(QJsonObject{{"type", "my_chats"}, {"id", 17}}, -1);
        QCOMPARE(unauthenticated.value("id").toInt(), 17);
        QCOMPARE(unauthenticated.value("error").toString(), QString("not_authenticated"));

        const QJsonObject unknown =
            service.handle(QJsonObject{{"type", "unknown_operation"}, {"id", 18}}, 42);
        QCOMPARE(unknown.value("id").toInt(), 18);
        QCOMPARE(unknown.value("error").toString(), QString("unknown_type"));
    }

    void registerValidatesInputAndPersistsUser()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        ChatService service(db);

        QJsonObject response = service.handle(
            QJsonObject{{"type", "register"}, {"id", 1}, {"login", 123}, {"password", "secret1"}}, -1);
        QCOMPARE(response.value("error").toString(), QString("bad_request"));

        response = service.handle(
            QJsonObject{{"type", "register"}, {"id", 2}, {"login", "ab"}, {"password", "secret1"}}, -1);
        QCOMPARE(response.value("error").toString(), QString("bad_login"));

        response = service.handle(
            QJsonObject{{"type", "register"}, {"id", 3}, {"login", "alice"}, {"password", "short"}}, -1);
        QCOMPARE(response.value("error").toString(), QString("bad_password"));

        response = service.handle(
            QJsonObject{{"type", "register"}, {"id", 4}, {"login", "  Alice  "}, {"password", "secret1"}}, -1);
        QVERIFY(response.value("ok").toBool());
        QCOMPARE(response.value("id").toInt(), 4);
        QCOMPARE(response.value("login").toString(), QString("Alice"));
        QVERIFY(response.value("user_id").toDouble() > 0);

        UserRecord saved;
        QVERIFY(db.findUserByLogin("Alice", saved));
        QCOMPARE(saved.login, QString("Alice"));
        QCOMPARE(saved.salt.size(), 16);
        QVERIFY(!saved.hash.isEmpty());

        response = service.handle(
            QJsonObject{{"type", "register"}, {"id", 5}, {"login", "alice"}, {"password", "secret1"}}, -1);
        QCOMPARE(response.value("error").toString(), QString("login_taken"));
    }

    void loginChecksCredentials()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 expectedUserId = addUser(db, "alice");
        QVERIFY(expectedUserId > 0);
        ChatService service(db);

        QJsonObject response = service.handle(
            QJsonObject{{"type", "login"}, {"id", 1}, {"login", "  alice "}, {"password", "secret1"}}, -1);
        QVERIFY(response.value("ok").toBool());
        QCOMPARE(response.value("user_id").toDouble(), static_cast<double>(expectedUserId));
        QCOMPARE(response.value("login").toString(), QString("alice"));

        response = service.handle(
            QJsonObject{{"type", "login"}, {"id", 2}, {"login", "alice"}, {"password", "wrong-pass"}}, -1);
        QCOMPARE(response.value("error").toString(), QString("bad_credentials"));

        response = service.handle(
            QJsonObject{{"type", "login"}, {"id", 3}, {"login", "missing"}, {"password", "secret1"}}, -1);
        QCOMPARE(response.value("error").toString(), QString("bad_credentials"));

        response = service.handle(
            QJsonObject{{"type", "login"}, {"id", 4}, {"login", "alice"},
                        {"password", QString(257, QLatin1Char('x'))}}, -1);
        QCOMPARE(response.value("error").toString(), QString("bad_credentials"));
    }

    void createChatValidatesAndStoresClientCode()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 ownerId = addUser(db, "owner");
        QVERIFY(ownerId > 0);
        ChatService service(db);

        QJsonObject request = validCreateRequest();
        request["title"] = "   ";
        QJsonObject response = service.handle(request, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_title"));

        request = validCreateRequest();
        request["is_hidden"] = "false";
        response = service.handle(request, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_request"));

        request = validCreateRequest();
        request["max_members"] = 1.5;
        response = service.handle(request, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_max_members"));

        request = validCreateRequest();
        request["max_members"] = 10001;
        response = service.handle(request, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_max_members"));

        request = validCreateRequest();
        request["check_nonce"] = "not-base64";
        response = service.handle(request, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_check"));

        request = validCreateRequest("bad");
        response = service.handle(request, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_code"));

        request = validCreateRequest("abcdef2345");
        response = service.handle(request, ownerId);
        QVERIFY(response.value("ok").toBool());
        QCOMPARE(response.value("code").toString(), QString("ABCDEF2345"));

        ChatRecord saved;
        QVERIFY(db.findChatByCode("ABCDEF2345", saved));
        QCOMPARE(saved.title, QString("Team room"));
        QCOMPARE(saved.maxMembers, 3);
        QVERIFY(!saved.isHidden);
        QCOMPARE(saved.checkNonce.size(), Crypto::NonceSize);

        response = service.handle(request, ownerId);
        QCOMPARE(response.value("error").toString(), QString("code_taken"));
    }

    void createChatGeneratesValidCodeWhenOmitted()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 ownerId = addUser(db, "owner");
        ChatService service(db);

        QJsonObject request = validCreateRequest();
        request.remove("code");
        const QJsonObject response = service.handle(request, ownerId);

        QVERIFY(response.value("ok").toBool());
        const QString code = response.value("code").toString();
        QVERIFY(isValidGeneratedCode(code));

        ChatRecord saved;
        QVERIFY(db.findChatByCode(code, saved));
        QCOMPARE(saved.title, QString("Team room"));
    }

    void searchChatsFiltersPrivateChatsAndValidatesQuery()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 ownerId = addUser(db, "owner");
        QVERIFY(addChat(db, "PUBLIC0001", "Public Alpha", false, 0, ownerId) > 0);
        QVERIFY(addChat(db, "PRIVATE001", "Private Alpha", true, 0, ownerId) > 0);
        ChatService service(db);

        QJsonObject response = service.handle(
            QJsonObject{{"type", "search_chats"}, {"id", 1}, {"query", "Alpha"}}, ownerId);
        QVERIFY(response.value("ok").toBool());
        const QJsonArray chats = response.value("chats").toArray();
        QCOMPARE(chats.size(), 1);
        QCOMPARE(chats.first().toObject().value("title").toString(), QString("Public Alpha"));
        QCOMPARE(chats.first().toObject().value("members").toInt(), 1);

        response = service.handle(
            QJsonObject{{"type", "search_chats"}, {"id", 2}, {"query", QString(65, QLatin1Char('a'))}},
            ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_request"));
    }

    void chatInfoReturnsCanonicalCodeAndPasswordCheck()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 ownerId = addUser(db, "owner");
        const qint64 chatId = addChat(db, "ABCDEF2345", "Room", true, 0, ownerId);
        QVERIFY(chatId > 0);
        ChatRecord saved;
        QVERIFY(db.findChatByCode("ABCDEF2345", saved));
        ChatService service(db);

        QJsonObject response = service.handle(
            QJsonObject{{"type", "chat_info"}, {"id", 1}, {"code", "  abcdef2345  "}}, ownerId);
        QVERIFY(response.value("ok").toBool());
        QCOMPARE(response.value("code").toString(), QString("ABCDEF2345"));
        QCOMPARE(QByteArray::fromBase64(response.value("check_nonce").toString().toLatin1()),
                 saved.checkNonce);
        QCOMPARE(QByteArray::fromBase64(response.value("check_cipher").toString().toLatin1()),
                 saved.checkCipher);

        response = service.handle(
            QJsonObject{{"type", "chat_info"}, {"id", 2}, {"code", 42}}, ownerId);
        QCOMPARE(response.value("error").toString(), QString("not_found"));

        response = service.handle(
            QJsonObject{{"type", "chat_info"}, {"id", 3}, {"code", "missing"}}, ownerId);
        QCOMPARE(response.value("error").toString(), QString("not_found"));
    }

    void joinChatEnforcesCapacityAndIsIdempotent()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 ownerId = addUser(db, "owner");
        const qint64 secondId = addUser(db, "second");
        const qint64 thirdId = addUser(db, "third");
        const qint64 chatId = addChat(db, "ROOM000001", "Room", false, 2, ownerId);
        QVERIFY(chatId > 0);
        ChatService service(db);

        QJsonObject response = service.handle(
            QJsonObject{{"type", "join_chat"}, {"id", 1}, {"code", " room000001 "}}, secondId);
        QVERIFY(response.value("ok").toBool());
        QCOMPARE(response.value("chat_id").toDouble(), static_cast<double>(chatId));
        QVERIFY(db.isMember(chatId, secondId));
        QCOMPARE(db.memberCount(chatId), 2);

        response = service.handle(
            QJsonObject{{"type", "join_chat"}, {"id", 2}, {"code", "ROOM000001"}}, secondId);
        QVERIFY(response.value("ok").toBool());
        QCOMPARE(db.memberCount(chatId), 2);

        response = service.handle(
            QJsonObject{{"type", "join_chat"}, {"id", 3}, {"code", "ROOM000001"}}, thirdId);
        QCOMPARE(response.value("error").toString(), QString("chat_full"));

        response = service.handle(
            QJsonObject{{"type", "join_chat"}, {"id", 4}, {"code", "NO_SUCH_CHAT"}}, thirdId);
        QCOMPARE(response.value("error").toString(), QString("not_found"));
    }

    void myChatsReturnsOnlyMemberships()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 aliceId = addUser(db, "alice");
        const qint64 bobId = addUser(db, "bob");
        const qint64 ownChat = addChat(db, "ALICE00001", "Alice room", false, 0, aliceId);
        const qint64 sharedChat = addChat(db, "BOB0000001", "Shared room", true, 0, bobId);
        QVERIFY(ownChat > 0);
        QVERIFY(sharedChat > 0);
        QVERIFY(db.joinChat(sharedChat, aliceId));
        ChatService service(db);

        const QJsonObject response = service.handle(
            QJsonObject{{"type", "my_chats"}, {"id", 1}}, aliceId);
        QVERIFY(response.value("ok").toBool());
        const QJsonArray chats = response.value("chats").toArray();
        QCOMPARE(chats.size(), 2);
        QCOMPARE(chats.at(0).toObject().value("chat_id").toDouble(), static_cast<double>(ownChat));
        QCOMPARE(chats.at(1).toObject().value("chat_id").toDouble(), static_cast<double>(sharedChat));
        QCOMPARE(chats.at(1).toObject().value("members").toInt(), 2);
        QVERIFY(chats.at(1).toObject().value("is_hidden").toBool());
    }

    void historyValidatesMembershipAndSerializesMessages()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 ownerId = addUser(db, "owner");
        const qint64 outsiderId = addUser(db, "outsider");
        const qint64 chatId = addChat(db, "HISTORY001", "History", false, 0, ownerId);
        QVERIFY(chatId > 0);

        qint64 firstId = -1;
        qint64 secondId = -1;
        QVERIFY(db.addMessage(chatId, ownerId, "nonce-1", "cipher-1", firstId));
        QVERIFY(db.addMessage(chatId, ownerId, "nonce-2", "cipher-2", secondId));
        ChatService service(db);

        QJsonObject response = service.handle(
            QJsonObject{{"type", "history"}, {"id", 1}, {"chat_id", QString::number(chatId)}}, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_request"));

        response = service.handle(
            QJsonObject{{"type", "history"}, {"id", 2}, {"chat_id", static_cast<double>(chatId)},
                        {"limit", 1.5}}, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_request"));

        response = service.handle(
            QJsonObject{{"type", "history"}, {"id", 3}, {"chat_id", static_cast<double>(chatId)}},
            outsiderId);
        QCOMPARE(response.value("error").toString(), QString("not_member"));

        response = service.handle(
            QJsonObject{{"type", "history"}, {"id", 4}, {"chat_id", static_cast<double>(chatId)},
                        {"limit", 1}}, ownerId);
        QVERIFY(response.value("ok").toBool());
        QCOMPARE(response.value("chat_id").toDouble(), static_cast<double>(chatId));
        const QJsonArray messages = response.value("messages").toArray();
        QCOMPARE(messages.size(), 1);
        const QJsonObject latest = messages.first().toObject();
        QCOMPARE(latest.value("id").toDouble(), static_cast<double>(secondId));
        QCOMPARE(latest.value("sender").toString(), QString("owner"));
        QCOMPARE(QByteArray::fromBase64(latest.value("ciphertext").toString().toLatin1()),
                 QByteArray("cipher-2"));
        QVERIFY(latest.value("time").toString().contains('T'));
    }

    void sendMessageValidatesAndStoresCiphertext()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());
        const qint64 ownerId = addUser(db, "owner");
        const qint64 outsiderId = addUser(db, "outsider");
        const qint64 chatId = addChat(db, "SEND000001", "Send", false, 0, ownerId);
        QVERIFY(chatId > 0);
        ChatService service(db);

        QJsonObject request{
            {"type", "send_message"},
            {"id", 1},
            {"chat_id", static_cast<double>(chatId)},
            {"nonce", QString::fromLatin1(QByteArray(Crypto::NonceSize, 'n').toBase64())},
            {"ciphertext", QString::fromLatin1(QByteArray(Crypto::MacSize, 'c').toBase64())},
        };

        QJsonObject malformed = request;
        malformed["chat_id"] = "not-an-integer";
        QJsonObject response = service.handle(malformed, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_request"));

        malformed = request;
        malformed["nonce"] = "%%%";
        response = service.handle(malformed, ownerId);
        QCOMPARE(response.value("error").toString(), QString("bad_request"));

        response = service.handle(request, outsiderId);
        QCOMPARE(response.value("error").toString(), QString("not_member"));

        response = service.handle(request, ownerId);
        QVERIFY(response.value("ok").toBool());
        const QJsonObject message = response.value("message").toObject();
        QVERIFY(message.value("id").toDouble() > 0);
        QCOMPARE(message.value("chat_id").toDouble(), static_cast<double>(chatId));
        QCOMPARE(message.value("sender").toString(), QString("owner"));
        QCOMPARE(QByteArray::fromBase64(message.value("nonce").toString().toLatin1()).size(),
                 Crypto::NonceSize);
        QCOMPARE(QByteArray::fromBase64(message.value("ciphertext").toString().toLatin1()).size(),
                 Crypto::MacSize);

        MessageRecord saved;
        QVERIFY(db.findMessageById(static_cast<qint64>(message.value("id").toDouble()), saved));
        QCOMPARE(saved.ciphertext.size(), Crypto::MacSize);
    }
};

QTEST_GUILESS_MAIN(ChatServiceTest)
#include "service_test.moc"
