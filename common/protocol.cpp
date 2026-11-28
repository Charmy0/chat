#include "protocol.hpp"

#include <QJsonDocument>
#include <QJsonParseError>

QByteArray Protocol::encodeFrame(const QJsonObject &obj)
{
    const QByteArray payload = QJsonDocument(obj).toJson(QJsonDocument::Compact);

    QByteArray frame;
    frame.resize(4);
    const quint32 len = static_cast<quint32>(payload.size());
    frame[0] = static_cast<char>((len >> 24) & 0xFF);
    frame[1] = static_cast<char>((len >> 16) & 0xFF);
    frame[2] = static_cast<char>((len >>  8) & 0xFF);
    frame[3] = static_cast<char>( len        & 0xFF);
    frame.append(payload);
    return frame;
}

bool Protocol::tryExtractFrame(QByteArray &buffer, QJsonObject &out)
{
    if (buffer.size() < 4)
        return false;

    const quint32 len = (static_cast<quint32>(static_cast<quint8>(buffer[0])) << 24)
                      | (static_cast<quint32>(static_cast<quint8>(buffer[1])) << 16)
                      | (static_cast<quint32>(static_cast<quint8>(buffer[2])) <<  8)
                      |  static_cast<quint32>(static_cast<quint8>(buffer[3]));

    if (len == 0 || len > MaxFrameSize) {
        buffer.clear();           
        return false;
    }
    if (buffer.size() < 4 + static_cast<int>(len))
        return false;

    const QByteArray payload = buffer.mid(4, static_cast<int>(len));
    buffer.remove(0, 4 + static_cast<int>(len));

    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(payload, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        buffer.clear();          
        return false;
    }

    out = doc.object();
    return true;
}

