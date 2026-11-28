#include "config.hpp"

#include <QProcessEnvironment>

namespace {
QString env(const char *name, const QString &fallback = QString())
{
    return qEnvironmentVariable(name, fallback);
}
}

namespace Config {
QString bindIp()   { return env("CHAT_BIND_IP", "0.0.0.0"); }
quint16 port()     { return static_cast<quint16>(env("CHAT_PORT", "9999").toUShort()); }
QString dbPath()   { return env("CHAT_DB", "chat.db"); }
QString certPath() { return env("CHAT_CERT"); }
QString keyPath()  { return env("CHAT_KEY"); }
}