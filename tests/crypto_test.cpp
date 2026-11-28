#include <QtTest>

#include "crypto.hpp"

class CryptoTest : public QObject {
    Q_OBJECT
private slots:
    void deriveKeyIsDeterministic()
    {
        const QByteArray a = Crypto::deriveChatKey("pass", "ABC");
        QCOMPARE(a.size(), 32);
        QCOMPARE(a, Crypto::deriveChatKey("pass", "ABC"));
        QVERIFY(a != Crypto::deriveChatKey("pass", "ABD"));
        QVERIFY(a != Crypto::deriveChatKey("pasS", "ABC"));  
    }

    void passwordHashVerify()
    {
        const QByteArray salt = Crypto::randomBytes(16);
        const QByteArray h = Crypto::hashPassword("secret", salt);
        QVERIFY(Crypto::verifyPassword("secret", salt, h));
        QVERIFY(!Crypto::verifyPassword("Secret", salt, h));
        QVERIFY(!Crypto::verifyPassword("secret", Crypto::randomBytes(16), h));
        QVERIFY(!Crypto::verifyPassword("secret", salt, QByteArray()));
    }

    void encryptDecryptRoundTrip()
    {
        const QByteArray key = Crypto::deriveChatKey("pass", "CODE");
        QByteArray nonce;
        const QByteArray c = Crypto::encrypt(key, "привет, мир", nonce);
        QVERIFY(!c.isEmpty());
        QCOMPARE(QByteArray::fromBase64(nonce).size(), Crypto::NonceSize);
        QCOMPARE(Crypto::decrypt(key, c, nonce), QByteArray("привет, мир"));
    }

    void nonceIsFreshEveryTime()
    {
        const QByteArray key = Crypto::randomBytes(32);
        QByteArray n1, n2;
        Crypto::encrypt(key, "x", n1);
        Crypto::encrypt(key, "x", n2);
        QVERIFY(n1 != n2);
    }

    void wrongKeyOrTamperingFails()
    {
        const QByteArray key = Crypto::randomBytes(32);
        QByteArray nonce;
        QByteArray c = Crypto::encrypt(key, "hello", nonce);
        QVERIFY(Crypto::decrypt(Crypto::randomBytes(32), c, nonce).isNull());

        QByteArray raw = QByteArray::fromBase64(c);
        raw[0] = static_cast<char>(raw[0] ^ 0x01);
        QVERIFY(Crypto::decrypt(key, raw.toBase64(), nonce).isNull());
        QVERIFY(Crypto::decrypt(key, "!!not base64!!", nonce).isNull());
        QVERIFY(Crypto::decrypt(key, c, "AAAA").isNull());    
    }

    void emptyPlaintextIsNotFailure()
    {
        const QByteArray key = Crypto::randomBytes(32);
        QByteArray nonce;
        const QByteArray c = Crypto::encrypt(key, QByteArray(), nonce);
        const QByteArray p = Crypto::decrypt(key, c, nonce);
        QVERIFY(!p.isNull());
        QVERIFY(p.isEmpty());
    }

    void badKeySize()
    {
        QByteArray nonce;
        QVERIFY(Crypto::encrypt("short", "x", nonce).isNull());
    }

    void randomBytesLength()
    {
        QCOMPARE(Crypto::randomBytes(24).size(), 24);
        QVERIFY(Crypto::randomBytes(0).isEmpty());
    }
};

QTEST_APPLESS_MAIN(CryptoTest)
#include "crypto_test.moc"
