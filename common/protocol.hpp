#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QtGlobal>


class Protocol {
public:
    static constexpr quint32 MaxFrameSize = 1024 * 1024; // 1 MiB

    static QByteArray encodeFrame(const QJsonObject &obj);

    
    static bool tryExtractFrame(QByteArray &buffer, QJsonObject &out);
};