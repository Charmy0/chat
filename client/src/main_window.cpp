#include "main_window.hpp"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

MainWindow::MainWindow(ChatClient &client, QWidget *parent)
    : QWidget(parent), m_client(client)
{
    setWindowTitle("Чат");
    resize(800, 500);

    m_searchEdit = new QLineEdit;
    m_searchEdit->setPlaceholderText("Поиск общих чатов (Enter)");
    m_chatList = new QListWidget;
    auto *createButton = new QPushButton("Создать чат");
    auto *joinButton   = new QPushButton("Вступить по коду");

    auto *left = new QVBoxLayout;
    left->addWidget(m_searchEdit);
    left->addWidget(m_chatList);
    left->addWidget(createButton);
    left->addWidget(joinButton);

    m_titleLabel = new QLabel("Выберите чат слева");
    m_titleLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_messages = new QPlainTextEdit;
    m_messages->setReadOnly(true);
    m_input = new QLineEdit;
    m_input->setPlaceholderText("Сообщение");
    m_sendButton = new QPushButton("Отправить");
    m_input->setEnabled(false);
    m_sendButton->setEnabled(false);

    auto *inputRow = new QHBoxLayout;
    inputRow->addWidget(m_input);
    inputRow->addWidget(m_sendButton);

    auto *right = new QVBoxLayout;
    right->addWidget(m_titleLabel);
    right->addWidget(m_messages);
    right->addLayout(inputRow);

    auto *layout = new QHBoxLayout(this);
    layout->addLayout(left, 1);
    layout->addLayout(right, 2);

    connect(m_searchEdit, &QLineEdit::returnPressed, this, &MainWindow::onSearch);
    connect(m_chatList, &QListWidget::itemClicked, this,
            [this] { onChatClicked(m_chatList->currentRow()); });
    connect(createButton, &QPushButton::clicked, this, &MainWindow::onCreate);
    connect(joinButton, &QPushButton::clicked, this, &MainWindow::onJoinByCode);
    connect(m_sendButton, &QPushButton::clicked, this, &MainWindow::onSend);
    connect(m_input, &QLineEdit::returnPressed, this, &MainWindow::onSend);

    connect(&m_client, &ChatClient::chatsLoaded, this, [this](const QList<ChatInfo> &chats) {
        if (!m_searching)
            showChats(chats);
    });
    connect(&m_client, &ChatClient::searchFinished, this, &MainWindow::showChats);
    connect(&m_client, &ChatClient::chatJoined, this, &MainWindow::openChat);
    connect(&m_client, &ChatClient::chatCreated, this, [this](const ChatInfo &chat) {
        QMessageBox::information(this, "Чат создан",
            "Код чата: " + chat.code + "\n\nПередайте участникам код и пароль чата.");
        openChat(chat);
    });
    connect(&m_client, &ChatClient::historyLoaded, this,
            [this](qint64 chatId, const QList<ChatMessage> &messages) {
        if (chatId != m_current.id)
            return;
        m_messages->clear();
        for (const ChatMessage &m : messages)
            appendMessage(m);
    });
    connect(&m_client, &ChatClient::messageReceived, this, [this](const ChatMessage &m) {
        if (m.chatId == m_current.id)
            appendMessage(m);
    });
}

void MainWindow::onSearch()
{
    const QString query = m_searchEdit->text().trimmed();
    m_searching = !query.isEmpty();
    if (m_searching)
        m_client.searchChats(query);
    else
        m_client.refreshChats();
}

void MainWindow::showChats(const QList<ChatInfo> &chats)
{
    m_shown = chats;

    m_chatList->clear();
    for (const ChatInfo &c : chats)
        m_chatList->addItem(QString("%1 (%2)").arg(c.title).arg(c.members));
}

void MainWindow::onChatClicked(int row)
{
    if (row < 0 || row >= m_shown.size())
        return;
    const ChatInfo chat = m_shown[row];

    if (m_client.hasKey(chat.id)) {
        openChat(chat);
        return;
    }

    // Нет ключа (чат из поиска или после перезапуска клиента): спрашиваем пароль.
    bool ok = false;
    const QString password = QInputDialog::getText(this, chat.title, "Пароль чата:",
                                                   QLineEdit::Password, QString(), &ok);
    if (ok)
        m_client.joinChat(chat.code, password);
}

void MainWindow::openChat(const ChatInfo &chat)
{
    m_current = chat;
    m_titleLabel->setText(chat.title + "   (код: " + chat.code + ")");
    m_messages->clear();
    m_input->setEnabled(true);
    m_sendButton->setEnabled(true);
    m_input->setFocus();
    m_client.loadHistory(chat.id);
}

void MainWindow::appendMessage(const ChatMessage &m)
{
    m_messages->appendPlainText(QString("[%1] %2: %3").arg(m.time, m.sender, m.text));
}

void MainWindow::onCreate()
{
    bool ok = false;
    const QString title = QInputDialog::getText(this, "Создать чат", "Название:",
                                                QLineEdit::Normal, QString(), &ok);
    if (!ok || title.trimmed().isEmpty())
        return;

    const QString password = QInputDialog::getText(this, "Создать чат",
        "Пароль чата (не короче 8 символов):", QLineEdit::Password, QString(), &ok);
    if (!ok)
        return;

    const QStringList kinds{"Общий (виден в поиске)", "Приватный (только по коду)", "Личка (2 человека)"};
    const QString kind = QInputDialog::getItem(this, "Создать чат", "Тип чата:", kinds, 0, false, &ok);
    if (!ok)
        return;

    m_client.createChat(title, password, static_cast<ChatKind>(kinds.indexOf(kind)));
}

void MainWindow::onJoinByCode()
{
    bool ok = false;
    const QString code = QInputDialog::getText(this, "Вступить по коду", "Код чата:",
                                               QLineEdit::Normal, QString(), &ok);
    if (!ok || code.trimmed().isEmpty())
        return;

    const QString password = QInputDialog::getText(this, "Вступить по коду", "Пароль чата:",
                                                   QLineEdit::Password, QString(), &ok);
    if (ok)
        m_client.joinChat(code, password);
}

void MainWindow::onSend()
{
    const QString text = m_input->text().trimmed();
    if (text.isEmpty() || m_current.id < 0)
        return;
    m_input->clear();
    m_client.sendText(m_current.id, text);
}
