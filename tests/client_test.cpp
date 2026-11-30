#include <QtTest>

#include "chat_client.hpp"
#include "chat_server.hpp"
#include "database.hpp"

#include <QHostAddress>
#include <QTcpServer>

#include <functional>
#include <memory>

namespace {

// Запоминает всё, что клиент сообщил сигналами.
struct Probe : QObject {
    int loggedIn = 0;
    int chatsLoadedCount = 0;
    QList<ChatInfo> chats, found, created, joined;
    QList<ChatMessage> received;
    QList<QList<ChatMessage>> histories;
    QStringList errors;

    explicit Probe(ChatClient &c)
    {
        connect(&c, &ChatClient::loggedIn, this, [this] { ++loggedIn; });
        connect(&c, &ChatClient::chatsLoaded, this, [this](const QList<ChatInfo> &l) {
            chats = l;
            ++chatsLoadedCount;
        });
        connect(&c, &ChatClient::searchFinished, this, [this](const QList<ChatInfo> &l) { found = l; });
        connect(&c, &ChatClient::chatCreated, this, [this](const ChatInfo &i) { created.append(i); });
        connect(&c, &ChatClient::chatJoined, this, [this](const ChatInfo &i) { joined.append(i); });
        connect(&c, &ChatClient::messageReceived, this, [this](const ChatMessage &m) { received.append(m); });
        connect(&c, &ChatClient::historyLoaded, this,
                [this](qint64, const QList<ChatMessage> &l) { histories.append(l); });
        connect(&c, &ChatClient::errorOccurred, this, [this](const QString &t) { errors.append(t); });
    }
};

// Пока сокет подключается, send() даёт синхронную ошибку, поэтому пробуем, пока она не исчезнет.
bool whenConnected(ChatClient &c, const std::function<void()> &op)
{
    for (int i = 0; i < 150; ++i) {
        QSignalSpy err(&c, &ChatClient::errorOccurred);
        op();
        if (err.isEmpty())
            return true;
        QTest::qWait(20);
    }
    return false;
}

// Ошибки «нет соединения» от повторных попыток в Probe не нужны.
bool signIn(ChatClient &c, const QString &login, Probe *probe = nullptr, bool registerNew = true)
{
    c.connectToServer();
    const bool ok = whenConnected(c, [&] {
        if (registerNew)
            c.registerUser(login, "secret1");
        else
            c.login(login, "secret1");
    });
    if (probe)
        probe->errors.clear();
    return ok;
}

} // namespace

class ClientTest : public QObject {
    Q_OBJECT

    Database   *m_db = nullptr;
    ChatServer *m_server = nullptr;

    static void clearEnv()
    {
        qunsetenv("CHAT_SERVER_IP");
        qunsetenv("CHAT_PORT");
        qunsetenv("CHAT_TLS");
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

        qputenv("CHAT_SERVER_IP", "127.0.0.1");
        qputenv("CHAT_PORT", QByteArray::number(m_server->serverPort()));
    }

    void cleanup()
    {
        delete m_server;
        delete m_db;
        clearEnv();
    }

    // ---------- без соединения ----------

    void serverAddressComesFromEnvironment()
    {
        qputenv("CHAT_SERVER_IP", "10.1.2.3");
        qputenv("CHAT_PORT", "1234");
        QCOMPARE(ChatClient().serverAddress(), QString("10.1.2.3:1234"));

        clearEnv();
        QCOMPARE(ChatClient().serverAddress(), QString("127.0.0.1:9999"));
    }

    void requestsWithoutConnectionReportError()
    {
        ChatClient c;
        Probe p(c);

        c.login("alice", "secret1");
        c.registerUser("alice", "secret1");
        c.refreshChats();
        c.searchChats("room");
        c.loadHistory(1);
        c.joinChat("CODE", "password1");
        c.createChat("Room", "password1", ChatKind::Public);

        QCOMPARE(p.errors.size(), 7);
        for (const QString &e : p.errors)
            QCOMPARE(e, QString("Нет соединения с сервером"));
        QVERIFY(p.created.isEmpty());
    }

    void shortChatPasswordIsRejectedLocally()
    {
        ChatClient c;
        Probe p(c);
        c.createChat("Room", "short", ChatKind::Private);
        QCOMPARE(p.errors, QStringList{"Пароль чата должен быть не короче 8 символов"});
    }

    void sendWithoutKeyIsRejected()
    {
        ChatClient c;
        Probe p(c);
        QVERIFY(!c.hasKey(5));
        c.sendText(5, "hi");
        QCOMPARE(p.errors, QStringList{"Нет ключа чата: сначала введите пароль чата"});
    }

    void connectionFailureIsReported()
    {
        QTcpServer tmp;
        QVERIFY(tmp.listen(QHostAddress::LocalHost, 0));
        const quint16 closedPort = tmp.serverPort();
        tmp.close();
        qputenv("CHAT_PORT", QByteArray::number(closedPort));

        ChatClient c;
        Probe p(c);
        c.connectToServer();
        QTRY_VERIFY(!p.errors.isEmpty());
        QVERIFY(p.errors.first().startsWith(
            QString("Ошибка соединения с 127.0.0.1:%1: ").arg(closedPort)));
    }

    // ---------- с сервером ----------

    void registerAndLoginLoadChats()
    {
        ChatClient c;
        Probe p(c);
        QVERIFY(signIn(c, "alice", &p));
        QTRY_COMPARE(p.loggedIn, 1);
        QTRY_COMPARE(p.chatsLoadedCount, 1);
        QVERIFY(p.chats.isEmpty());

        ChatClient again;
        Probe p2(again);
        QVERIFY(signIn(again, "alice", &p2, false));
        QTRY_COMPARE(p2.loggedIn, 1);
    }

    void authErrorsAreTranslated()
    {
        ChatClient owner;
        QVERIFY(signIn(owner, "alice"));

        ChatClient c;
        Probe p(c);
        c.connectToServer();
        QVERIFY(whenConnected(c, [&] { c.registerUser("alice", "secret1"); }));
        p.errors.clear();
        QTRY_COMPARE(p.errors.size(), 1);
        QCOMPARE(p.errors.last(), QString("Такой логин уже занят"));

        c.login("alice", "wrong-pass");
        QTRY_COMPARE(p.errors.size(), 2);
        QCOMPARE(p.errors.last(), QString("Неверный логин или пароль"));

        c.registerUser("ab", "secret1");
        QTRY_COMPARE(p.errors.size(), 3);
        QCOMPARE(p.errors.last(), QString("Логин: от 3 до 32 символов"));

        c.refreshChats();
        QTRY_COMPARE(p.errors.size(), 4);
        QCOMPARE(p.errors.last(), QString("Вы не вошли в систему"));
        QCOMPARE(p.loggedIn, 0);
    }

    void twoUsersChatEndToEnd()
    {
        ChatClient alice;
        auto bob = std::make_unique<ChatClient>();
        Probe a(alice), b(*bob);
        QVERIFY(signIn(alice, "alice", &a));
        QVERIFY(signIn(*bob, "bob", &b));
        QTRY_COMPARE(a.loggedIn, 1);
        QTRY_COMPARE(b.loggedIn, 1);

        // создание
        alice.createChat("Room", "password1", ChatKind::Public);
        QTRY_COMPARE(a.created.size(), 1);
        const ChatInfo room = a.created.first();
        QVERIFY(room.id > 0);
        QCOMPARE(room.title, QString("Room"));
        QCOMPARE(room.code.size(), 10);
        QVERIFY(alice.hasKey(room.id));
        QTRY_COMPARE(a.chats.size(), 1);
        QCOMPARE(a.chats.first().members, 1);

        // поиск и вступление с неверным и верным паролем
        bob->searchChats("Roo");
        QTRY_COMPARE(b.found.size(), 1);
        QCOMPARE(b.found.first().code, room.code);

        bob->joinChat(room.code, "wrong-password");
        QTRY_COMPARE(b.errors, QStringList{"Неверный пароль чата"});
        QVERIFY(b.joined.isEmpty());

        bob->joinChat(room.code.toLower(), "password1");
        QTRY_COMPARE(b.joined.size(), 1);
        QCOMPARE(b.joined.first().id, room.id);
        QVERIFY(bob->hasKey(room.id));

        // сообщение: отправитель получает ответ, второй участник — пуш
        alice.sendText(room.id, "привет, bob");
        QTRY_COMPARE(a.received.size(), 1);
        QCOMPARE(a.received.first().sender, QString("alice"));
        QCOMPARE(a.received.first().text, QString("привет, bob"));
        QTRY_COMPARE(b.received.size(), 1);
        QCOMPARE(b.received.first().chatId, room.id);
        QCOMPARE(b.received.first().sender, QString("alice"));
        QCOMPARE(b.received.first().text, QString("привет, bob"));
        QCOMPARE(b.received.first().time.size(), 5);          // HH:mm
        QTest::qWait(50);
        QCOMPARE(a.received.size(), 1);                       // эхо отправителю не приходит

        // история расшифровывается
        bob->loadHistory(room.id);
        QTRY_COMPARE(b.histories.size(), 1);
        QCOMPARE(b.histories.first().size(), 1);
        QCOMPARE(b.histories.first().first().text, QString("привет, bob"));

        // вторая сессия alice без ключей видит сообщения, но не читает их
        ChatClient alice2;
        Probe a2(alice2);
        QVERIFY(signIn(alice2, "alice", &a2, false));
        alice2.loadHistory(room.id);
        QTRY_COMPARE(a2.histories.size(), 1);
        QCOMPARE(a2.histories.first().first().text, QString("[не удалось расшифровать]"));

        bob->sendText(room.id, "ещё");
        QTRY_COMPARE(a.received.size(), 2);
        QCOMPARE(a.received.last().text, QString("ещё"));
        QTRY_COMPARE(a2.received.size(), 1);

        // bob уходит, рассылка не должна ломаться
        bob.reset();
        QTest::qWait(150);
        alice.sendText(room.id, "одна");
        QTRY_COMPARE(a.received.size(), 3);
        QCOMPARE(a.received.last().text, QString("одна"));
    }

    void directChatIsLimitedAndHiddenChatsAreNotSearchable()
    {
        ChatClient alice, bob, carol;
        Probe a(alice), b(bob), c(carol);
        QVERIFY(signIn(alice, "alice", &a));
        QVERIFY(signIn(bob, "bobby", &b));
        QVERIFY(signIn(carol, "carol", &c));

        alice.createChat("Open", "password1", ChatKind::Public);
        alice.createChat("Secret", "password1", ChatKind::Private);
        alice.createChat("Pair", "password1", ChatKind::Direct);
        QTRY_COMPARE(a.created.size(), 3);

        bob.searchChats("");
        QTRY_COMPARE(b.found.size(), 1);
        QCOMPARE(b.found.first().title, QString("Open"));

        const QString pairCode = a.created.last().code;
        bob.joinChat(pairCode, "password1");
        QTRY_COMPARE(b.joined.size(), 1);

        carol.joinChat(pairCode, "password1");
        QTRY_COMPARE(c.errors, QStringList{"В чате нет свободных мест"});

        carol.joinChat("NOSUCHCODE", "password1");
        QTRY_COMPARE(c.errors.size(), 2);
        QCOMPARE(c.errors.last(), QString("Чат с таким кодом не найден"));
    }
};

QTEST_GUILESS_MAIN(ClientTest)
#include "client_test.moc"
