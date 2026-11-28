#include "crypto.hpp"

// TODO: реализовать через QPasswordDigestor и libsodium.

QByteArray Crypto::deriveChatKey(const QString &, const QString &)
{
    return {};
}

QByteArray Crypto::hashPassword(const QString &, const QByteArray &)
{
    return {};
}

bool Crypto::verifyPassword(const QString &, const QByteArray &, const QByteArray &)
{
    return false;
}

QByteArray Crypto::encrypt(const QByteArray &, const QByteArray &, QByteArray &)
{
    return {};
}

QByteArray Crypto::decrypt(const QByteArray &, const QByteArray &, const QByteArray &)
{
    return {};
}

QByteArray Crypto::randomBytes(int count)
{
    return QByteArray(count, '\0');
}