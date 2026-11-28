#include "crypto.hpp"

#include <QCryptographicHash>
#include <QPasswordDigestor>

#include <sodium.h>

namespace {

constexpr int ChatKeyIterations  = 200000;
constexpr int LoginHashIterations = 100000;

bool ensureSodium()
{
    static const bool ok = (sodium_init() >= 0);
    return ok;
}

QByteArray fromB64(const QByteArray &in, bool &ok)
{
    const auto r = QByteArray::fromBase64Encoding(in, QByteArray::Base64Encoding
                                                         | QByteArray::AbortOnBase64DecodingErrors);
    ok = (r.decodingStatus == QByteArray::Base64DecodingStatus::Ok);
    return ok ? r.decoded : QByteArray();
}

} // namespace

QByteArray Crypto::deriveChatKey(const QString &chatPassword, const QString &chatCode)
{
    const QByteArray salt = (QStringLiteral("chat:") + chatCode).toUtf8();
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                              chatPassword.toUtf8(), salt,
                                              ChatKeyIterations, KeySize);
}

QByteArray Crypto::hashPassword(const QString &password, const QByteArray &salt)
{
    return QPasswordDigestor::deriveKeyPbkdf2(QCryptographicHash::Sha256,
                                              password.toUtf8(), salt,
                                              LoginHashIterations, 32);
}

bool Crypto::verifyPassword(const QString &password,
                            const QByteArray &salt,
                            const QByteArray &expectedHash)
{
    if (!ensureSodium() || expectedHash.isEmpty())
        return false;
    const QByteArray actual = hashPassword(password, salt);
    if (actual.size() != expectedHash.size())
        return false;
    return sodium_memcmp(actual.constData(), expectedHash.constData(),
                         static_cast<size_t>(actual.size())) == 0;
}

QByteArray Crypto::encrypt(const QByteArray &key,
                           const QByteArray &plain,
                           QByteArray &outNonce)
{
    outNonce.clear();
    if (!ensureSodium() || key.size() != KeySize)
        return QByteArray();

    const QByteArray nonce = randomBytes(NonceSize);
    QByteArray cipher(plain.size() + MacSize, '\0');
    crypto_secretbox_easy(reinterpret_cast<unsigned char *>(cipher.data()),
                          reinterpret_cast<const unsigned char *>(plain.constData()),
                          static_cast<unsigned long long>(plain.size()),
                          reinterpret_cast<const unsigned char *>(nonce.constData()),
                          reinterpret_cast<const unsigned char *>(key.constData()));

    outNonce = nonce.toBase64();
    return cipher.toBase64();
}

QByteArray Crypto::decrypt(const QByteArray &key,
                           const QByteArray &cipherB64,
                           const QByteArray &nonceB64)
{
    if (!ensureSodium() || key.size() != KeySize)
        return QByteArray();

    bool ok1 = false, ok2 = false;
    const QByteArray cipher = fromB64(cipherB64, ok1);
    const QByteArray nonce  = fromB64(nonceB64, ok2);
    if (!ok1 || !ok2 || nonce.size() != NonceSize || cipher.size() < MacSize)
        return QByteArray();

    QByteArray plain(cipher.size() - MacSize, '\0');
    const int rc = crypto_secretbox_open_easy(
        reinterpret_cast<unsigned char *>(plain.data()),
        reinterpret_cast<const unsigned char *>(cipher.constData()),
        static_cast<unsigned long long>(cipher.size()),
        reinterpret_cast<const unsigned char *>(nonce.constData()),
        reinterpret_cast<const unsigned char *>(key.constData()));
    if (rc != 0)
        return QByteArray();
    return plain;   // для пустого текста: не-null пустой массив (QByteArray(n,'\0') с n=0)
}

QByteArray Crypto::randomBytes(int count)
{
    if (count <= 0)
        return QByteArray();
    QByteArray out(count, '\0');
    if (ensureSodium())
        randombytes_buf(out.data(), static_cast<size_t>(count));
    return out;
}
