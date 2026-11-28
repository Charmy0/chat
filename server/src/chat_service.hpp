#pragma once

#include <QJsonObject>

class Database;


// Логика запросов. Сокетов нет: на входе JSON-запрос и id пользователя
// (-1, если не вошёл), на выходе JSON-ответ с тем же полем "id".
class ChatService {
public:
    explicit ChatService(Database &db);

    QJsonObject handle(const QJsonObject &request, qint64 userId);

private:
    QJsonObject onRegister(const QJsonObject &req);
    QJsonObject onLogin(const QJsonObject &req);
    QJsonObject onCreateChat(const QJsonObject &req, qint64 userId);
    QJsonObject onSearchChats(const QJsonObject &req, qint64 userId);
    QJsonObject onChatInfo(const QJsonObject &req, qint64 userId);
    QJsonObject onJoinChat(const QJsonObject &req, qint64 userId);
    QJsonObject onMyChats(const QJsonObject &req, qint64 userId);
    QJsonObject onHistory(const QJsonObject &req, qint64 userId);
    QJsonObject onSendMessage(const QJsonObject &req, qint64 userId);

    Database &m_db;
};
