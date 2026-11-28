#include <QCoreApplication>
#include <QDebug>
#include <QHostAddress>

#include "chat_server.hpp"
#include "config.hpp"
#include "database.hpp"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    Database db(Config::dbPath());
    if (!db.open() || !db.initSchema()) {
        qCritical() << "database init failed for" << Config::dbPath();
        return 1;
    }

    ChatServer server(db);
    if (!server.initTls())
        return 1;
    if (!server.tlsEnabled())
        qWarning() << "CHAT_CERT/CHAT_KEY not set: running WITHOUT TLS (debug only)";

    if (!server.listen(QHostAddress(Config::bindIp()), Config::port())) {
        qCritical() << "listen failed:" << server.errorString();
        return 1;
    }
    qInfo() << "listening on" << Config::bindIp() << ":" << Config::port()
            << (server.tlsEnabled() ? "(TLS)" : "(plain)");

    return app.exec();
}
