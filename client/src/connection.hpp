#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QSslSocket>

// Сокет и кадры: отправляет и принимает JSON-пакеты.
class Connection : public QObject {
    Q_OBJECT
public:
    explicit Connection(QObject *parent = nullptr);

    void connectToServer(const QString &host, quint16 port, bool useTls);
    bool send(const QJsonObject &packet);   // false, если нет соединения

signals:
    void packetReceived(const QJsonObject &packet);
    void errorOccurred(const QString &text);

private slots:
    void onReadyRead();

private:
    QSslSocket m_socket;
    QByteArray m_buffer;
};
