#include <QtTest>

#include "chat_server.hpp"
#include "crypto.hpp"
#include "database.hpp"
#include "protocol.hpp"

#include <QHostAddress>
#include <QTcpSocket>
#include <QTemporaryDir>

namespace {

// Простой клиент на сыром сокете: шлёт и читает кадры, не блокируя event loop сервера.
struct RawPeer {
    QTcpSocket sock;
    QByteArray buf;

    bool open(quint16 port)
    {
        sock.connectToHost(QHostAddress::LocalHost, port);
        return sock.waitForConnected(3000);
    }

    void send(const QJsonObject &obj) { sock.write(Protocol::encodeFrame(obj)); }

    QJsonObject recv(int timeoutMs = 3000)
    {
        QJsonObject obj;
        while (!Protocol::tryExtractFrame(buf, obj)) {
            // Данные могли прийти, пока event loop крутился в другом recv().
            if (sock.bytesAvailable() > 0) {
                buf.append(sock.readAll());
                continue;
            }
            QSignalSpy spy(&sock, &QTcpSocket::readyRead);
            if (!spy.wait(timeoutMs))
                return {};
            buf.append(sock.readAll());
        }
        return obj;
    }

    QJsonObject call(const QJsonObject &obj)
    {
        send(obj);
        return recv();
    }
};

QJsonObject authRequest(const QString &type, const QString &login, const QString &password = "secret1")
{
    return {{"type", type}, {"id", 1}, {"login", login}, {"password", password}};
}

QJsonObject createChatRequest(const QString &code)
{
    QByteArray nonce;
    const QByteArray cipher = Crypto::encrypt(Crypto::randomBytes(Crypto::KeySize), "ok", nonce);
    return {{"type", "create_chat"}, {"id", 2}, {"title", "Room"}, {"is_hidden", false},
            {"max_members", 0}, {"check_nonce", QString::fromLatin1(nonce)},
            {"check_cipher", QString::fromLatin1(cipher)}, {"code", code}};
}

QJsonObject sendMessageRequest(double chatId)
{
    return {{"type", "send_message"}, {"id", 3}, {"chat_id", chatId},
            {"nonce", QString::fromLatin1(QByteArray(Crypto::NonceSize, 'n').toBase64())},
            {"ciphertext", QString::fromLatin1(QByteArray(Crypto::MacSize, 'c').toBase64())}};
}

} // namespace

class ServerTest : public QObject {
    Q_OBJECT

    Database   *m_db = nullptr;
    ChatServer *m_server = nullptr;

    static void clearEnv()
    {
        qunsetenv("CHAT_CERT");
        qunsetenv("CHAT_KEY");
    }

    // alice создаёт чат ABCDEF2345, bob в него вступает; возвращает chat_id.
    double prepareRoom(RawPeer &alice, RawPeer &bob)
    {
        const QJsonObject created = [&] {
            alice.call(authRequest("register", "alice"));
            return alice.call(createChatRequest("ABCDEF2345"));
        }();
        bob.call(authRequest("register", "bob"));
        bob.call({{"type", "join_chat"}, {"id", 4}, {"code", "ABCDEF2345"}});
        return created.value("chat_id").toDouble(-1);
    }

private slots:
    void init()
    {
        clearEnv();
        m_db = new Database(":memory:");
        QVERIFY(m_db->open());
        QVERIFY(m_db->initSchema());
        m_server = new ChatServer(*m_db);
        QVERIFY(m_server->listen(QHostAddress::LocalHost, 0));
    }

    void cleanup()
    {
        delete m_server;
        delete m_db;
        clearEnv();
    }

    void tlsDisabledWithoutConfig()
    {
        QVERIFY(m_server->initTls());
        QVERIFY(!m_server->tlsEnabled());
    }

    void tlsFailsOnMissingFiles()
    {
        qputenv("CHAT_CERT", "/nonexistent/cert.pem");
        qputenv("CHAT_KEY", "/nonexistent/key.pem");
        QVERIFY(!m_server->initTls());
        QVERIFY(!m_server->tlsEnabled());
    }

    void tlsFailsOnInvalidOrIncompleteFiles()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString cert = dir.filePath("cert.pem");
        const QString key = dir.filePath("key.pem");
        for (const QString &path : {cert, key}) {
            QFile f(path);
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write("not a pem file");
        }

        qputenv("CHAT_CERT", cert.toUtf8());
        qputenv("CHAT_KEY", key.toUtf8());
        QVERIFY(!m_server->initTls());          // файлы есть, но это не PEM

        qputenv("CHAT_KEY", dir.filePath("missing.pem").toUtf8());
        QVERIFY(!m_server->initTls());          // ключ не открывается
    }

    void requestsRequireLogin()
    {
        RawPeer peer;
        QVERIFY(peer.open(m_server->serverPort()));

        QJsonObject r = peer.call({{"type", "my_chats"}, {"id", 1}});
        QCOMPARE(r.value("error").toString(), QString("not_authenticated"));

        r = peer.call(authRequest("login", "nobody", "whatever1"));
        QCOMPARE(r.value("error").toString(), QString("bad_credentials"));

        r = peer.call({{"type", "my_chats"}, {"id", 2}});     // после неудачного входа всё ещё гость
        QCOMPARE(r.value("error").toString(), QString("not_authenticated"));
    }

    void messageIsPushedToOtherMembersOnly()
    {
        RawPeer alice, bob;
        QVERIFY(alice.open(m_server->serverPort()));
        QVERIFY(bob.open(m_server->serverPort()));
        const double chatId = prepareRoom(alice, bob);
        QVERIFY(chatId > 0);

        alice.send(sendMessageRequest(chatId));
        const QJsonObject reply = alice.recv();
        QVERIFY(reply.value("ok").toBool());

        const QJsonObject push = bob.recv();
        QCOMPARE(push.value("type").toString(), QString("new_message"));
        QCOMPARE(push.value("chat_id").toDouble(), chatId);
        QCOMPARE(push.value("message").toObject().value("sender").toString(), QString("alice"));

        QVERIFY(alice.recv(200).isEmpty());      // отправителю пуш не приходит
    }

    void everySessionOfUserReceivesPush()
    {
        RawPeer alice1, alice2, bob;
        QVERIFY(alice1.open(m_server->serverPort()));
        QVERIFY(alice2.open(m_server->serverPort()));
        QVERIFY(bob.open(m_server->serverPort()));
        const double chatId = prepareRoom(alice1, bob);

        QVERIFY(alice2.call(authRequest("login", "alice")).value("ok").toBool());

        bob.send(sendMessageRequest(chatId));
        QVERIFY(bob.recv().value("ok").toBool());
        QCOMPARE(alice1.recv().value("type").toString(), QString("new_message"));
        QCOMPARE(alice2.recv().value("type").toString(), QString("new_message"));
    }

    void closedSessionIsForgotten()
    {
        RawPeer alice, bob;
        QVERIFY(alice.open(m_server->serverPort()));
        QVERIFY(bob.open(m_server->serverPort()));
        const double chatId = prepareRoom(alice, bob);

        bob.sock.disconnectFromHost();
        QTest::qWait(150);                       // сервер успевает обработать закрытие

        alice.send(sendMessageRequest(chatId));  // рассылка не должна падать на закрытой сессии
        QVERIFY(alice.recv().value("ok").toBool());
        QVERIFY(alice.call({{"type", "my_chats"}, {"id", 9}}).value("ok").toBool());
    }

    void loginAsAnotherUserRebindsSession()
    {
        RawPeer alice, bob, other;
        QVERIFY(alice.open(m_server->serverPort()));
        QVERIFY(bob.open(m_server->serverPort()));
        QVERIFY(other.open(m_server->serverPort()));
        const double chatId = prepareRoom(alice, bob);

        other.call(authRequest("register", "carol"));
        QVERIFY(other.call({{"type", "join_chat"}, {"id", 5}, {"code", "ABCDEF2345"}}).value("ok").toBool());
        QVERIFY(other.call(authRequest("login", "alice")).value("ok").toBool());   // та же сессия, другой пользователь

        bob.send(sendMessageRequest(chatId));
        QVERIFY(bob.recv().value("ok").toBool());
        QCOMPARE(alice.recv().value("type").toString(), QString("new_message"));
        QCOMPARE(other.recv().value("type").toString(), QString("new_message"));   // теперь это alice
    }

    void protocolViolationDisconnects()
    {
        RawPeer peer;
        QVERIFY(peer.open(m_server->serverPort()));
        QSignalSpy closed(&peer.sock, &QTcpSocket::disconnected);

        QByteArray junk(4, char(0xFF));
        junk.append("junk");
        peer.sock.write(junk);

        QVERIFY(closed.wait(3000) || peer.sock.state() == QAbstractSocket::UnconnectedState);
    }
};

QTEST_GUILESS_MAIN(ServerTest)
#include "server_test.moc"
