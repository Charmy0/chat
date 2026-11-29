#include "chat_client.hpp"
#include "login_window.hpp"
#include "main_window.hpp"

#include <QApplication>
#include <QMessageBox>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    ChatClient client;
    LoginWindow loginWindow(client);
    MainWindow mainWindow(client);

    QObject::connect(&client, &ChatClient::loggedIn, [&] {
        loginWindow.hide();
        mainWindow.show();
    });
    QObject::connect(&client, &ChatClient::errorOccurred, [](const QString &text) {
        QMessageBox::warning(nullptr, "Ошибка", text);
    });

    client.connectToServer();
    loginWindow.show();
    return app.exec();
}
