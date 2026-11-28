#include <QtTest>

#include "protocol.hpp"

class ProtocolTest : public QObject {
    Q_OBJECT
private slots:
    void roundTrip()
    {
        const QJsonObject in{{"type", "login"}, {"id", 7}, {"login", "мишa"}};
        QByteArray buf = Protocol::encodeFrame(in);
        QJsonObject out;
        QVERIFY(Protocol::tryExtractFrame(buf, out));
        QCOMPARE(out, in);
        QVERIFY(buf.isEmpty());
    }

    void headerIsBigEndianLength()
    {
        const QByteArray f = Protocol::encodeFrame(QJsonObject{{"a", 1}});
        const int len = f.size() - 4;
        QCOMPARE(static_cast<quint8>(f[0]), quint8(0));
        QCOMPARE(static_cast<quint8>(f[3]), static_cast<quint8>(len));
    }

    void partialFrameWaits()
    {
        const QByteArray f = Protocol::encodeFrame(QJsonObject{{"k", "v"}});
        QByteArray buf = f.left(f.size() - 1);
        QJsonObject out;
        QVERIFY(!Protocol::tryExtractFrame(buf, out));
        QCOMPARE(buf.size(), f.size() - 1);                  
        buf.append(f.right(1));
        QVERIFY(Protocol::tryExtractFrame(buf, out));
    }

    void twoFramesInOneBuffer()
    {
        QByteArray buf = Protocol::encodeFrame(QJsonObject{{"n", 1}})
                       + Protocol::encodeFrame(QJsonObject{{"n", 2}});
        QJsonObject out;
        QVERIFY(Protocol::tryExtractFrame(buf, out));
        QCOMPARE(out.value("n").toInt(), 1);
        QVERIFY(Protocol::tryExtractFrame(buf, out));
        QCOMPARE(out.value("n").toInt(), 2);
        QVERIFY(!Protocol::tryExtractFrame(buf, out));
    }

    void oversizeFrameClearsBuffer()
    {
        QByteArray buf;
        buf.append(char(0xFF)).append(char(0xFF)).append(char(0xFF)).append(char(0xFF));
        buf.append("junk");
        QJsonObject out;
        QVERIFY(!Protocol::tryExtractFrame(buf, out));
        QVERIFY(buf.isEmpty());
    }

    void invalidJsonClearsBuffer()
    {
        const QByteArray payload = "not json";
        QByteArray buf(4, '\0');
        buf[3] = static_cast<char>(payload.size());
        buf.append(payload);
        QJsonObject out;
        QVERIFY(!Protocol::tryExtractFrame(buf, out));
        QVERIFY(buf.isEmpty());
    }
};

QTEST_APPLESS_MAIN(ProtocolTest)
#include "protocol_test.moc"
