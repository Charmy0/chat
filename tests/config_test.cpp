#include <QtTest>

#include "config.hpp"

class ConfigTest : public QObject {
    Q_OBJECT

    static void clearEnv()
    {
        for (const char *name : {"CHAT_BIND_IP", "CHAT_PORT", "CHAT_DB", "CHAT_CERT", "CHAT_KEY"})
            qunsetenv(name);
    }

private slots:
    void init() { clearEnv(); }
    void cleanup() { clearEnv(); }

    void defaults()
    {
        QCOMPARE(Config::bindIp(), QString("0.0.0.0"));
        QCOMPARE(Config::port(), quint16(9999));
        QCOMPARE(Config::dbPath(), QString("chat.db"));
        QVERIFY(Config::certPath().isEmpty());
        QVERIFY(Config::keyPath().isEmpty());
        QVERIFY(!Config::tlsConfigured());
    }

    void readsEnvironment()
    {
        qputenv("CHAT_BIND_IP", "127.0.0.1");
        qputenv("CHAT_PORT", "4321");
        qputenv("CHAT_DB", "/tmp/test.db");
        qputenv("CHAT_CERT", "/tmp/c.pem");
        qputenv("CHAT_KEY", "/tmp/k.pem");

        QCOMPARE(Config::bindIp(), QString("127.0.0.1"));
        QCOMPARE(Config::port(), quint16(4321));
        QCOMPARE(Config::dbPath(), QString("/tmp/test.db"));
        QCOMPARE(Config::certPath(), QString("/tmp/c.pem"));
        QCOMPARE(Config::keyPath(), QString("/tmp/k.pem"));
        QVERIFY(Config::tlsConfigured());
    }

    void invalidPortFallsBackToDefault()
    {
        for (const char *bad : {"abc", "0", "70000", "-5", ""}) {
            qputenv("CHAT_PORT", bad);
            QCOMPARE(Config::port(), quint16(9999));
        }
        qputenv("CHAT_PORT", "65535");
        QCOMPARE(Config::port(), quint16(65535));
    }

    void tlsNeedsBothCertAndKey()
    {
        qputenv("CHAT_CERT", "/tmp/c.pem");
        QVERIFY(!Config::tlsConfigured());
        clearEnv();
        qputenv("CHAT_KEY", "/tmp/k.pem");
        QVERIFY(!Config::tlsConfigured());
    }
};

QTEST_APPLESS_MAIN(ConfigTest)
#include "config_test.moc"
