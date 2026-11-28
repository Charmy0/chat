#include <QtTest>

#include <QJsonArray>

#include "chat_service.hpp"
#include "crypto.hpp"
#include "database.hpp"

class ChatServiceTest : public QObject {
    Q_OBJECT

    struct Env {
        Database db{":memory:"};
        ChatService svc{db};
        Env() { db.open(); db.initSchema(); }

        QJsonObject call(const QString &type, QJsonObject fields, qint64 uid = -1)
        {
            fields["type"] = type;
            fields["id"] = 1;
            return svc.handle(fields, uid);
        }
        qint64 signUp(const QString &login)
        {
            const auto r = call("register", {{"login", login}, {"password", "password1"}});
            return static_cast<qint64>(r.value("user_id").toDouble(-1));
        }
        QJsonObject createChat(qint64 uid, const QString &title, bool hidden = false, int max = 0)
        {
            QByteArray nonce;
            const QByteArray key = Crypto::deriveChatKey("chatpass", "X");
            const QByteArray cipher = Crypto::encrypt(key, "ok", nonce);
            return call("create_chat", {{"title", title}, {"is_hidden", hidden}, {"max_members", max},
                                        {"check_nonce", QString::fromLatin1(nonce)},
                                        {"check_cipher", QString::fromLatin1(cipher)}}, uid);
        }
        QJsonObject send(qint64 uid, qint64 chat, const QByteArray &text = "hi")
        {
            QByteArray nonce;
            const QByteArray c = Crypto::encrypt(Crypto::randomBytes(32), text, nonce);
            return call("send_message", {{"chat_id", double(chat)},
                                         {"nonce", QString::fromLatin1(nonce)},
                                         {"ciphertext", QString::fromLatin1(c)}}, uid);
        }
    };

private slots:
    void requiresAuth()
    {
        Env e;
        QCOMPARE(e.call("my_chats", {}).value("error").toString(), QString("not_authenticated"));
        const auto r = e.call("nope", {}, 1);
        QCOMPARE(r.value("error").toString(), QString("unknown_type"));
        QCOMPARE(r.value("id").toInt(), 1);                 
    }

    void registerAndLogin()
    {
        Env e;
        QVERIFY(e.signUp("alice") > 0);
        QCOMPARE(e.call("register", {{"login", "alice"}, {"password", "password1"}})
                     .value("error").toString(), QString("login_taken"));
        QCOMPARE(e.call("register", {{"login", "ab"}, {"password", "password1"}})
                     .value("error").toString(), QString("bad_login"));
        QCOMPARE(e.call("register", {{"login", "bobby"}, {"password", "123"}})
                     .value("error").toString(), QString("bad_password"));
        QCOMPARE(e.call("register", {{"login", 5}, {"password", "x"}})
                     .value("error").toString(), QString("bad_request"));

        const auto ok = e.call("login", {{"login", "alice"}, {"password", "password1"}});
        QVERIFY(ok.value("ok").toBool());
        QVERIFY(ok.value("user_id").toDouble() > 0);
        QCOMPARE(e.call("login", {{"login", "alice"}, {"password", "wrong"}})
                     .value("error").toString(), QString("bad_credentials"));
        QCOMPARE(e.call("login", {{"login", "ghost"}, {"password", "password1"}})
                     .value("error").toString(), QString("bad_credentials"));
    }

    void createSearchJoinFlow()
    {
        Env e;
        const qint64 a = e.signUp("alice"), b = e.signUp("bobby");

        const auto created = e.createChat(a, "Open room");
        QVERIFY(created.value("ok").toBool());
        const QString code = created.value("code").toString();
        QCOMPARE(code.size(), 10);
        e.createChat(a, "Hidden room", true);

        const auto found = e.call("search_chats", {{"query", "room"}}, b).value("chats").toArray();
        QCOMPARE(found.size(), 1);
        QCOMPARE(found[0].toObject().value("code").toString(), code);
        QCOMPARE(found[0].toObject().value("members").toInt(), 1);

       
        const auto info = e.call("chat_info", {{"code", "  " + code.toLower() + " "}}, b);
        QVERIFY(info.value("ok").toBool());
        QCOMPARE(info.value("code").toString(), code);
        QVERIFY(!info.value("check_nonce").toString().isEmpty());
        QCOMPARE(e.call("chat_info", {{"code", "NOPE"}}, b).value("error").toString(),
                 QString("not_found"));

        QVERIFY(e.call("join_chat", {{"code", code}}, b).value("ok").toBool());
        QVERIFY(e.call("join_chat", {{"code", code}}, b).value("ok").toBool());  
        QCOMPARE(e.call("my_chats", {}, b).value("chats").toArray().size(), 1);
        QCOMPARE(e.call("my_chats", {}, a).value("chats").toArray().size(), 2);
    }

    void memberLimit()
    {
        Env e;
        const qint64 a = e.signUp("alice"), b = e.signUp("bobby"), c = e.signUp("carol");
        const QString code = e.createChat(a, "DM", true, 2).value("code").toString();
        QVERIFY(e.call("join_chat", {{"code", code}}, b).value("ok").toBool());
        QCOMPARE(e.call("join_chat", {{"code", code}}, c).value("error").toString(),
                 QString("chat_full"));
        QCOMPARE(e.createChat(a, "bad", false, -1).value("error").toString(),
                 QString("bad_max_members"));
    }

    void createChatValidation()
    {
        Env e;
        const qint64 a = e.signUp("alice");
        QCOMPARE(e.createChat(a, "   ").value("error").toString(), QString("bad_title"));
        QCOMPARE(e.call("create_chat", {{"title", "T"}, {"check_nonce", "AAAA"}, {"check_cipher", "AAAA"}}, a)
                     .value("error").toString(), QString("bad_check"));
    }

    void messagesRequireMembership()
    {
        Env e;
        const qint64 a = e.signUp("alice"), b = e.signUp("bobby");
        const auto created = e.createChat(a, "Room");
        const qint64 chat = static_cast<qint64>(created.value("chat_id").toDouble());

        const auto sent = e.send(a, chat);
        QVERIFY(sent.value("ok").toBool());
        const auto msg = sent.value("message").toObject();
        QCOMPARE(msg.value("sender").toString(), QString("alice"));
        QCOMPARE(static_cast<qint64>(msg.value("chat_id").toDouble()), chat);
        QVERIFY(msg.value("time").toString().endsWith('Z'));

        QCOMPARE(e.send(b, chat).value("error").toString(), QString("not_member"));
        QCOMPARE(e.call("history", {{"chat_id", double(chat)}}, b).value("error").toString(),
                 QString("not_member"));

        QCOMPARE(e.call("send_message", {{"chat_id", double(chat)}, {"nonce", "AAAA"},
                                         {"ciphertext", "AAAA"}}, a)
                     .value("error").toString(), QString("bad_request"));
    }

    void historyLimit()
    {
        Env e;
        const qint64 a = e.signUp("alice");
        const qint64 chat = static_cast<qint64>(e.createChat(a, "Room").value("chat_id").toDouble());
        for (int i = 0; i < 5; ++i)
            e.send(a, chat, QByteArray::number(i));

        auto all = e.call("history", {{"chat_id", double(chat)}}, a);
        QCOMPARE(all.value("messages").toArray().size(), 5);
        auto two = e.call("history", {{"chat_id", double(chat)}, {"limit", 2}}, a);
        QCOMPARE(two.value("messages").toArray().size(), 2);
        QCOMPARE(e.call("history", {{"chat_id", "x"}}, a).value("error").toString(),
                 QString("bad_request"));
    }
};

QTEST_GUILESS_MAIN(ChatServiceTest)
#include "chat_service_test.moc"
