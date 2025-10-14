#include "LuaDebugClient.h"

LuaDebugClient::LuaDebugClient(int tabIndex, int debugPort, QObject *parent)
    : QObject(parent), debugSocket(nullptr), tabIndex(tabIndex), debugPort(debugPort), isDebugging(false)
{
    debugSocket = new QTcpSocket(this);

    connect(debugSocket, &QTcpSocket::connected, this, &LuaDebugClient::onSocketConnected);
    connect(debugSocket, &QTcpSocket::disconnected, this, &LuaDebugClient::onSocketDisconnected);
    connect(debugSocket, &QTcpSocket::readyRead, this, &LuaDebugClient::onSocketReadyRead);
    connect(debugSocket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
            this, &LuaDebugClient::onSocketError);
}

LuaDebugClient::~LuaDebugClient()
{
    disconnectFromServer();
}

bool LuaDebugClient::connectToDebugServer() {
    if (isConnected()) {
        qDebug() << "Already connected to debug server";
        return true;
    }

    qDebug() << "=== LuaDebugClient::connectToDebugServer ===";
    qDebug() << "Tab:" << tabIndex << "Port:" << debugPort;

    int retries = 3;
    for (int i = 0; i < retries; i++) {
        qDebug() << "Connection attempt" << (i + 1);
        debugSocket->connectToHost(QHostAddress::LocalHost, debugPort);

        if (debugSocket->waitForConnected(2000)) {
            qDebug() << "Connected successfully to debug server";
            return true;
        } else {
            qDebug() << "Connection attempt failed:" << debugSocket->errorString();
            if (i < retries - 1) {
                QThread::msleep(500);
            }
        }
    }

    qDebug() << "All connection attempts failed";
    return false;
}

void LuaDebugClient::disconnectFromServer()
{
    if (debugSocket) {
        debugSocket->disconnectFromHost();
        if (debugSocket->state() != QAbstractSocket::UnconnectedState) {
            debugSocket->waitForDisconnected(1000);
        }
    }
}

void LuaDebugClient::onSocketConnected()
{
    qDebug() << "Debug client connected for tab" << tabIndex << "on port" << debugPort;

    // 发送连接消息
    QString connectMsg = QString("CONNECT|%1\n").arg(tabIndex);
    debugSocket->write(connectMsg.toUtf8());

    isDebugging = true;
    emit connectionStatusChanged(tabIndex, true);
}

void LuaDebugClient::onSocketDisconnected()
{
    qDebug() << "Debug client disconnected for tab" << tabIndex;
    isDebugging = false;
    emit connectionStatusChanged(tabIndex, false);
}

void LuaDebugClient::onSocketError(QAbstractSocket::SocketError error)
{
    qDebug() << "Debug socket error for tab" << tabIndex << ":" << debugSocket->errorString();
    emit connectionStatusChanged(tabIndex, false);
}

void LuaDebugClient::onSocketReadyRead()
{
    qDebug() << "=== LuaDebugClient::onSocketReadyRead ===";
    qDebug() << "Bytes available:" << debugSocket->bytesAvailable();

    while (debugSocket->canReadLine()) {
        QByteArray line = debugSocket->readLine().trimmed();
        QString message = QString::fromUtf8(line);

        qDebug() << "Debug client received raw message:" << message;

        // 解析调试命令
        QStringList parts = message.split('|');
        if (parts.isEmpty()) {
            qDebug() << "Empty message received";
            continue;
        }

        QString command = parts[0];
        QVariant data;

        qDebug() << "Processing command:" << command;

        // 解析命令数据
        if (command == "CONTINUE" || command == "STEP" || command == "STEP_OVER" || command == "STEP_OUT") {
            // 这些命令不需要额外数据
            qDebug() << "Processing simple command:" << command;
        }
        else if (command == "RUN_TO_LINE" && parts.size() >= 2) {
            bool ok;
            int line = parts[1].toInt(&ok);
            if (ok) {
                data = line;
                qDebug() << "Processing RUN_TO_LINE with line:" << line;
            }
        }
        else if ((command == "SET_BREAK" || command == "REMOVE_BREAK") && parts.size() >= 2) {
            bool ok;
            int line = parts[1].toInt(&ok);
            if (ok) {
                data = line;
                qDebug() << "Processing" << command << "with line:" << line;
            }
        }
        else {
            qDebug() << "Unknown debug command:" << command;
            continue;
        }

        qDebug() << "Calling processDebugCommand with command:" << command << "data:" << data;
        processDebugCommand(command, data);
    }

    qDebug() << "=== LuaDebugClient::onSocketReadyRead finished ===";
}

void LuaDebugClient::processDebugCommand(const QString &command, const QVariant &data)
{
    // 将调试命令转发给LuaThread处理
    emit debugCommandReceived(tabIndex, command, data);
}

// 发送调试事件到服务端
void LuaDebugClient::sendLineEvent(int line, const QString &source)
{
    if (!isConnected()) {
        return;
    }

    // 构建行信息消息
    QString message = QString("LINE|%1|%2|%3\n").arg(tabIndex).arg(line).arg(source);
    qDebug() << "Sending line event:" << message.trimmed();
    debugSocket->write(message.toUtf8());
    debugSocket->flush();
}

void LuaDebugClient::sendBreakpointEvent(int line, bool added)
{
    if (!isConnected()) {
        return;
    }

    QString message = QString("BREAKPOINT|%1|%2|%3\n")
                     .arg(tabIndex)
                     .arg(line)
                     .arg(added ? "ADDED" : "REMOVED");

    debugSocket->write(message.toUtf8());
}

void LuaDebugClient::sendErrorEvent(const QString &error)
{
    if (!isConnected()) {
        return;
    }

    QString message = QString("ERROR|%1|%2\n")
                     .arg(tabIndex)
                     .arg(error);

    debugSocket->write(message.toUtf8());
}
