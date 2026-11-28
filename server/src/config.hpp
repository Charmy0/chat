#pragma once

#include <QString>

// Переменные среды и значения по умолчанию.
namespace Config {
    QString bindIp();     // CHAT_BIND_IP, по умолчанию "0.0.0.0"
    quint16 port();       // CHAT_PORT,    по умолчанию 9999
    QString dbPath();     // CHAT_DB,      по умолчанию "chat.db"
    QString certPath();   // CHAT_CERT
    QString keyPath();    // CHAT_KEY
    bool    tlsConfigured(); // заданы и CHAT_CERT, и CHAT_KEY
}