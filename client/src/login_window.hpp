#pragma once

#include <QWidget>

class ChatClient;
class QLineEdit;

class LoginWindow : public QWidget {
    Q_OBJECT
public:
    explicit LoginWindow(ChatClient &client, QWidget *parent = nullptr);

private:
    ChatClient &m_client;
    QLineEdit  *m_login;
    QLineEdit  *m_password;
};
