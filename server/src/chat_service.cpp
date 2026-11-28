#include "chat_service.hpp"

#include <QJsonValue>

namespace {
QJsonObject errorResponse(const QJsonValue &id, const QString &code)
{
    return QJsonObject{
        {"id", id},
        {"error", code}
    };
}
QJsonObject okResponse(const QJsonValue &id)
{
    return QJsonObject{{"id", id}, {"ok", true}};
}
}

ChatService::ChatService(Database &db) : m_db(db) {}

QJsonObject ChatService::handle(const QJsonObject &request, qint64 userId)
{
    const QString type = request.value("type").toString();
    const QJsonValue id = request.value("id");

    if (type == "register")   return onRegister(request);
    if (type == "login")      return onLogin(request);

    if (userId < 0)
        return errorResponse(id, "not_authenticated");

    if (type == "create_chat")  return onCreateChat(request, userId);
    if (type == "search_chats") return onSearchChats(request, userId);
    if (type == "chat_info")    return onChatInfo(request, userId);
    if (type == "join_chat")    return onJoinChat(request, userId);
    if (type == "my_chats")     return onMyChats(request, userId);
    if (type == "history")      return onHistory(request, userId);
    if (type == "send_message") return onSendMessage(request, userId);

    return errorResponse(id, "unknown_type");
}

QJsonObject ChatService::onRegister(const QJsonObject &req)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onLogin(const QJsonObject &req)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onCreateChat(const QJsonObject &req, qint64)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onSearchChats(const QJsonObject &req, qint64)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onChatInfo(const QJsonObject &req, qint64)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onJoinChat(const QJsonObject &req, qint64)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onMyChats(const QJsonObject &req, qint64)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onHistory(const QJsonObject &req, qint64)
{ return errorResponse(req.value("id"), "not_implemented"); }

QJsonObject ChatService::onSendMessage(const QJsonObject &req, qint64)
{ return errorResponse(req.value("id"), "not_implemented"); }
