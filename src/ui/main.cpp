#include "mainwindow.h"

#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLocalServer>
#include <QLocalSocket>
#include <QLockFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMessageBox>
#include <QThread>

namespace {

QByteArray encodeArguments(const QStringList &arguments)
{
    QJsonArray array;
    for (const QString &argument : arguments)
        array.append(argument);
    return QJsonDocument(array).toJson(QJsonDocument::Compact)
           + '\n';
}

QStringList decodeArguments(const QByteArray &data, bool *ok)
{
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(data, &error);
    QStringList arguments;
    *ok = error.error == QJsonParseError::NoError && document.isArray();
    if (!*ok)
        return arguments;
    for (const QJsonValue &value : document.array()) {
        if (!value.isString()) {
            *ok = false;
            return {};
        }
        arguments.append(value.toString());
    }
    return arguments;
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication application(argc, argv);
    QCoreApplication::setOrganizationName(
        QStringLiteral("Tankala Labs Studio"));
    QCoreApplication::setApplicationName(QStringLiteral("NSCalculator"));
    QCoreApplication::setApplicationVersion(QStringLiteral(NSCALCULATOR_VERSION));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0"));

    const QString serverName = QStringLiteral("TankalaLabs-NSCalculator");
    QLockFile instanceLock(QDir::temp().filePath(
        QStringLiteral("TankalaLabs-NSCalculator.lock")));
    instanceLock.setStaleLockTime(30000);
    if (!instanceLock.tryLock(0)) {
        QLocalSocket socket;
        bool forwarded = false;
        const QByteArray payload =
            encodeArguments(QCoreApplication::arguments().mid(1));
        for (int attempt = 0; attempt < 20 && !forwarded; ++attempt) {
            socket.abort();
            socket.connectToServer(serverName, QIODevice::WriteOnly);
            if (socket.waitForConnected(100)) {
                forwarded = socket.write(payload) == payload.size()
                    && socket.waitForBytesWritten(500);
                socket.disconnectFromServer();
                if (!forwarded)
                    socket.waitForDisconnected(100);
            } else if (attempt < 19) {
                QThread::msleep(50);
            }
        }
        if (!forwarded) {
            QMessageBox::warning(
                nullptr, QStringLiteral("NS Calculator"),
                QStringLiteral("Could not forward arguments to the running "
                               "calculator instance."));
            return 1;
        }
        return 0;
    }

    QLocalServer::removeServer(serverName);
    QLocalServer server;
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(serverName)) {
        QMessageBox::critical(
            nullptr, QStringLiteral("NS Calculator"),
            QStringLiteral("Could not start the local command server: %1")
                .arg(server.errorString()));
        return 1;
    }

    MainWindow window;
    window.setWindowIcon(QIcon(QStringLiteral(":/icons/app.ico")));
    QObject::connect(&server, &QLocalServer::newConnection, &window,
                     [&server, &window] {
        while (QLocalSocket *socket = server.nextPendingConnection()) {
            socket->setParent(&server);
            socket->setProperty("forwardBuffer", QByteArray());
            QObject::connect(socket, &QLocalSocket::disconnected, socket,
                             &QObject::deleteLater);
            QObject::connect(socket, &QLocalSocket::readyRead, &window,
                             [socket, &window] {
                QByteArray buffer =
                    socket->property("forwardBuffer").toByteArray();
                buffer.append(socket->readAll());
                const qsizetype newline = buffer.indexOf('\n');
                if (newline < 0) {
                    socket->setProperty("forwardBuffer", buffer);
                    return;
                }
                bool ok = false;
                const QStringList arguments =
                    decodeArguments(buffer.left(newline), &ok);
                if (ok)
                    window.applyCommandLineArguments(arguments);
                socket->disconnectFromServer();
            });
        }
    });

    window.applyCommandLineArguments(QCoreApplication::arguments().mid(1));
    window.show();
    return application.exec();
}
