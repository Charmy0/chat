#include "login_window.hpp"

#include "chat_client.hpp"

#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

LoginWindow::LoginWindow(ChatClient &client, QWidget *parent)
    : QWidget(parent), m_client(client)
{
    setWindowTitle("Чат — вход");

    m_login    = new QLineEdit;
    m_password = new QLineEdit;
    m_password->setEchoMode(QLineEdit::Password);

    auto *loginButton    = new QPushButton("Войти");
    auto *registerButton = new QPushButton("Регистрация");

    auto *form = new QFormLayout;
    form->addRow("Логин:", m_login);
    form->addRow("Пароль:", m_password);

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(loginButton);
    buttons->addWidget(registerButton);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addLayout(buttons);
    layout->addWidget(new QLabel("Сервер: " + client.serverAddress()));

    connect(loginButton, &QPushButton::clicked, this,
            [this] { m_client.login(m_login->text(), m_password->text()); });
    connect(m_password, &QLineEdit::returnPressed, loginButton, &QPushButton::click);
    connect(registerButton, &QPushButton::clicked, this,
            [this] { m_client.registerUser(m_login->text(), m_password->text()); });
}
