#pragma once

#include "chat_client.hpp"

#include <QList>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

class MainWindow : public QWidget {
    Q_OBJECT
public:
    explicit MainWindow(ChatClient &client, QWidget *parent = nullptr);

private:
    void onSearch();
    void onChatClicked(int row);
    void onCreate();
    void onJoinByCode();
    void onSend();

    void showChats(const QList<ChatInfo> &chats);
    void openChat(const ChatInfo &chat);
    void appendMessage(const ChatMessage &message);

    ChatClient &m_client;

    QLineEdit      *m_searchEdit;
    QListWidget    *m_chatList;
    QLabel         *m_titleLabel;
    QPlainTextEdit *m_messages;
    QLineEdit      *m_input;
    QPushButton    *m_sendButton;

    QList<ChatInfo> m_shown;        // чаты в списке, по строкам
    ChatInfo        m_current;      // открытый чат, id = -1 если нет
    bool            m_searching = false;
};
