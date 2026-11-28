#pragma once

#include <QByteArray>
#include <QString>


class Crypto {
public:
    static constexpr int KeySize   = 32;  
    static constexpr int NonceSize = 24;   
    static constexpr int MacSize   = 16;  

    // Ключ чата: PBKDF2-HMAC-SHA256(пароль чата, соль = "chat:" + код, 200k итераций, 32 байта).
    static QByteArray deriveChatKey(const QString &chatPassword, const QString &chatCode);

    // Хеш пароля входа (PBKDF2-HMAC-SHA256, 32 байта). Соль генерируется randomBytes(16) и хранится в БД.
    static QByteArray hashPassword(const QString &password, const QByteArray &salt);

    static bool verifyPassword(const QString &password,
                               const QByteArray &salt,
                               const QByteArray &expectedHash);


    static QByteArray encrypt(const QByteArray &key,
                              const QByteArray &plain,
                              QByteArray &outNonce);

    static QByteArray decrypt(const QByteArray &key,
                              const QByteArray &cipherB64,
                              const QByteArray &nonceB64);

    static QByteArray randomBytes(int count);
};
