#include <QtTest>

#include "database.hpp"

class DatabaseTest : public QObject {
    Q_OBJECT

    static qint64 mkUser(Database &db, const QString &login)
    {
        qint64 id = -1;
        db.createUser(login, "salt", "hash", id);
        return id;
    }
    static qint64 mkChat(Database &db, const QString &code, const QString &title,
                         bool hidden, int max, qint64 creator)
    {
        qint64 id = -1;
        db.createChat(code, title, hidden, max, "n", "c", creator, id);
        return id;
    }

private slots:
    void users()
    {
        Database db(":memory:");
        QVERIFY(db.open());
        QVERIFY(db.initSchema());

        qint64 id = -1;
        QVERIFY(db.createUser("alice", "s", "h", id));
        QVERIFY(id > 0);
        QVERIFY(!db.createUser("alice", "s", "h", id));      
        QVERIFY(!db.createUser("ALICE", "s", "h", id));      

        UserRecord u;
        QVERIFY(db.findUserByLogin("Alice", u));
        QCOMPARE(u.login, QString("alice"));
        QCOMPARE(u.salt, QByteArray("s"));
        QVERIFY(!db.findUserByLogin("bob", u));
    }

    void chatsAndMembers()
    {
        Database db(":memory:");
        QVERIFY(db.open() && db.initSchema());
        const qint64 a = mkUser(db, "a"), b = mkUser(db, "b");

        qint64 chatId = -1;
        QVERIFY(db.createChat("CODE1", "General", false, 2, "n", "c", a, chatId));
        QVERIFY(!db.createChat("CODE1", "Other", false, 0, "n", "c", a, chatId));  
        QVERIFY(!db.createChat("CODE2", "X", false, 0, "n", "c", 9999, chatId));  

        ChatRecord c;
        QVERIFY(db.findChatByCode("CODE1", c));
        QCOMPARE(c.title, QString("General"));
        QCOMPARE(c.maxMembers, 2);
        QVERIFY(!db.findChatByCode("CODE2", c));              

        QVERIFY(db.isMember(chatId, a));
        QVERIFY(!db.isMember(chatId, b));
        QCOMPARE(db.memberCount(chatId), 1);
        QVERIFY(db.joinChat(chatId, b));
        QVERIFY(db.joinChat(chatId, b));                      
        QCOMPARE(db.memberCount(chatId), 2);
        QCOMPARE(db.chatMemberIds(chatId).size(), 2);

        QVector<ChatSummary> mine;
        QVERIFY(db.listUserChats(b, mine));
        QCOMPARE(mine.size(), 1);
        QCOMPARE(mine[0].memberCount, 2);
    }

    void searchHidesPrivateAndEscapesLike()
    {
        Database db(":memory:");
        QVERIFY(db.open() && db.initSchema());
        const qint64 a = mkUser(db, "a");
        mkChat(db, "P1", "Public chat", false, 0, a);
        mkChat(db, "H1", "Secret chat", true, 0, a);
        mkChat(db, "P2", "100%_real", false, 0, a);
        mkChat(db, "P3", "100 percent", false, 0, a);

        QVector<ChatSummary> r;
        QVERIFY(db.searchChats("chat", r));
        QCOMPARE(r.size(), 1);
        QCOMPARE(r[0].code, QString("P1"));

        QVERIFY(db.searchChats("", r));
        QCOMPARE(r.size(), 3);                                

        QVERIFY(db.searchChats("%", r));                      
        QCOMPARE(r.size(), 1);
        QVERIFY(db.searchChats("_", r));
        QCOMPARE(r.size(), 1);
        QVERIFY(db.searchChats("PUBLIC", r));                 
        QCOMPARE(r.size(), 1);
    }

    void messagesAndHistory()
    {
        Database db(":memory:");
        QVERIFY(db.open() && db.initSchema());
        const qint64 a = mkUser(db, "alice");
        const qint64 chat = mkChat(db, "C", "T", false, 0, a);

        qint64 id = -1;
        for (int i = 1; i <= 5; ++i)
            QVERIFY(db.addMessage(chat, a, "nonce", QByteArray::number(i), id));

        QVector<MessageRecord> h;
        QVERIFY(db.history(chat, 3, h));
        QCOMPARE(h.size(), 3);
        QCOMPARE(h[0].ciphertext, QByteArray("3"));           
        QCOMPARE(h[2].ciphertext, QByteArray("5"));
        QCOMPARE(h[0].senderLogin, QString("alice"));
        QVERIFY(!h[0].createdAt.isEmpty());

        MessageRecord m;
        QVERIFY(db.findMessageById(id, m));
        QCOMPARE(m.chatId, chat);
        QVERIFY(!db.findMessageById(9999, m));

        QVERIFY(!db.addMessage(chat, 9999, "n", "c", id));    
    }

    void plaintextNeverStored()
    {
        Database db(":memory:");
        QVERIFY(db.open() && db.initSchema());
        const qint64 a = mkUser(db, "a");
        const qint64 chat = mkChat(db, "C", "T", false, 0, a);
        qint64 id = -1;
        QVERIFY(db.addMessage(chat, a, "nonce", "ciphertext-bytes", id));
        QVector<MessageRecord> h;
        QVERIFY(db.history(chat, 10, h));
        QCOMPARE(h[0].ciphertext, QByteArray("ciphertext-bytes"));
    }
};

QTEST_GUILESS_MAIN(DatabaseTest)
#include "database_test.moc"
