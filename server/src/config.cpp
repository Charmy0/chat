#include "config.hpp"

#include <QtGlobal>

namespace {
QString env(const char *name, const QString &fallback = QString())
{
    return qEnvironmentVariable(name, fallback);
}
}

namespace Config {
QString bindIp()   { return env("CHAT_BIND_IP", "0.0.0.0"); }

quint16 port()
{
    bool ok = false;
    const uint p = env("CHAT_PORT", "9999").toUInt(&ok);
    return (ok && p > 0 && p <= 65535) ? static_cast<quint16>(p) : 9999;
}

QString dbPath()   { return env("CHAT_DB", "chat.db"); }
QString certPath() { return env("CHAT_CERT"); }
QString keyPath()  { return env("CHAT_KEY"); }

bool tlsConfigured() { return !certPath().isEmpty() && !keyPath().isEmpty(); }
}