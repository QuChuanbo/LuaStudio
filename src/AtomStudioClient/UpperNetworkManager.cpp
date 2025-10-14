// UpperNetworkManager.cpp
#include "UpperNetworkManager.h"
#include <QDebug>

UpperNetworkManager::UpperNetworkManager(QObject *parent)
    : QObject(parent)
    , m_socket(new QTcpSocket(this))
    , m_connectTimer(new QTimer(this))
    , m_cmdCounter(0)
    , m_connectRetryCount(0)
    , m_targetPort(8170)
{
    connect(m_socket, &QTcpSocket::connected, this, &UpperNetworkManager::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &UpperNetworkManager::onDisconnected);
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::error),
            this, &UpperNetworkManager::onError);
    connect(m_socket, &QTcpSocket::readyRead, this, &UpperNetworkManager::onReadyRead);
    
    m_connectTimer->setInterval(1000);
    connect(m_connectTimer, &QTimer::timeout, this, &UpperNetworkManager::onConnectTimeout);
}

UpperNetworkManager::~UpperNetworkManager()
{
    disconnect();
}

void UpperNetworkManager::connectToLower(const QString &ip, quint16 port)
{
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        qDebug() << "Already connected";
        return;
    }
    
    m_targetIp = ip;
    m_targetPort = port;
    m_connectRetryCount = 0;
    
    qDebug() << "Attempting to connect to" << ip << ":" << port;
    m_socket->connectToHost(ip, port);
    m_connectTimer->start();
}

void UpperNetworkManager::disconnect()
{
    m_connectTimer->stop();
    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState) {
            m_socket->waitForDisconnected(1000);
        }
    }
}

bool UpperNetworkManager::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void UpperNetworkManager::sendFileCompareCommand(const QString &scriptName, const QString &md5)
{
    if (!isConnected()) {
        emit errorOccurred("Not connected to lower machine");
        return;
    }
    
    QMutexLocker locker(&m_mutex);
    m_cmdCounter++;
    QByteArray data = ProtocolHelper::createFileCompareCommand(m_cmdCounter, scriptName, md5);
    m_socket->write(data);
    m_socket->flush();
    
    qDebug() << "Sent file compare command:" << scriptName << "MD5:" << md5;
}

void UpperNetworkManager::sendDebugStartCommand(const QString &scriptName, int debugPort)
{
    if (!isConnected()) {
        emit errorOccurred("Not connected to lower machine");
        return;
    }
    
    QMutexLocker locker(&m_mutex);
    m_cmdCounter++;
    QByteArray data = ProtocolHelper::createDebugStartCommand(m_cmdCounter, scriptName, debugPort);
    m_socket->write(data);
    m_socket->flush();
    
    qDebug() << "Sent debug start command:" << scriptName << "Port:" << debugPort;
}

void UpperNetworkManager::sendScriptDownloadCommand(const QString &scriptName, 
                                                    const QString &content, 
                                                    const QString &md5)
{
    if (!isConnected()) {
        emit errorOccurred("Not connected to lower machine");
        return;
    }
    
    QMutexLocker locker(&m_mutex);
    m_cmdCounter++;
    QByteArray data = ProtocolHelper::createScriptDownloadCommand(m_cmdCounter, 
                                                                   scriptName, 
                                                                   content, 
                                                                   md5);
    m_socket->write(data);
    m_socket->flush();
    
    qDebug() << "Sent script download command:" << scriptName;
}

void UpperNetworkManager::sendScriptUploadCommand(const QString &scriptName)
{
    if (!isConnected()) {
        emit errorOccurred("Not connected to lower machine");
        return;
    }
    
    QMutexLocker locker(&m_mutex);
    m_cmdCounter++;
    QByteArray data = ProtocolHelper::createScriptUploadCommand(m_cmdCounter, scriptName);
    m_socket->write(data);
    m_socket->flush();
    
    qDebug() << "Sent script upload command:" << scriptName;
}

void UpperNetworkManager::onConnected()
{
    m_connectTimer->stop();
    m_connectRetryCount = 0;
    qDebug() << "Connected to lower machine successfully";
    emit connected();
}

void UpperNetworkManager::onDisconnected()
{
    qDebug() << "Disconnected from lower machine";
    emit disconnected();
}

void UpperNetworkManager::onError(QAbstractSocket::SocketError error)
{
    QString errorMsg = m_socket->errorString();
    qDebug() << "Socket error:" << errorMsg;
}

void UpperNetworkManager::onReadyRead()
{
    m_receiveBuffer.append(m_socket->readAll());
    processReceivedData();
}

void UpperNetworkManager::onConnectTimeout()
{
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        m_connectTimer->stop();
        return;
    }
    
    m_connectRetryCount++;
    qDebug() << "Connect attempt" << m_connectRetryCount << "of 5";
    
    if (m_connectRetryCount >= 5) {
        m_connectTimer->stop();
        m_socket->abort();
        emit connectFailed("Failed to connect after 5 attempts");
        qDebug() << "Connection failed after 5 attempts";
        return;
    }
    
    // 重试连接
    if (m_socket->state() != QAbstractSocket::ConnectedState) {
        m_socket->abort();
        m_socket->connectToHost(m_targetIp, m_targetPort);
    }
}

void UpperNetworkManager::processReceivedData()
{
    while (m_receiveBuffer.size() >= static_cast<int>(sizeof(MessageHeader))) {
        // 先读取消息头
        MessageHeader header;
        memcpy(&header, m_receiveBuffer.constData(), sizeof(MessageHeader));
        
        // 验证魔术字
        if (header.magic != PROTOCOL_MAGIC) {
            qDebug() << "Invalid magic number, clearing buffer";
            m_receiveBuffer.clear();
            break;
        }
        
        // 检查是否接收完整消息
        if (m_receiveBuffer.size() < static_cast<int>(header.totalLength)) {
            break; // 等待更多数据
        }
        
        // 提取完整消息
        QByteArray message = m_receiveBuffer.left(header.totalLength);
        m_receiveBuffer.remove(0, header.totalLength);
        
        // 解析消息
        QJsonObject body;
        if (ProtocolHelper::unpackMessage(message, header, body)) {
            handleResponse(header, body);
        } else {
            qDebug() << "Failed to unpack message";
        }
    }
}

void UpperNetworkManager::handleResponse(const MessageHeader &header, const QJsonObject &body)
{
    qDebug() << "Received response - CmdID:" << header.cmdId 
             << "CmdCount:" << header.cmdCount;
    
    switch (header.cmdId) {
    case CMD_FILE_COMPARE: {
        QString scriptName = body["scriptName"].toString();
        int compareResult = body["compareResult"].toInt();
        emit fileCompareResponse(scriptName, compareResult);
        break;
    }
    case CMD_DEBUG_START: {
        QString scriptName = body["scriptName"].toString();
        int connectResult = body["connectResult"].toInt();
        emit debugStartResponse(scriptName, connectResult);
        break;
    }
    case CMD_SCRIPT_DOWNLOAD: {
        QString scriptName = body["scriptName"].toString();
        int downloadResult = body["downloadResult"].toInt();
        emit scriptDownloadResponse(scriptName, downloadResult);
        break;
    }
    case CMD_SCRIPT_UPLOAD: {
        QString scriptName = body["scriptName"].toString();
        QString content = body["scriptContent"].toString();
        QString md5 = body["md5"].toString();
        emit scriptUploadResponse(scriptName, content, md5);
        break;
    }
    default:
        qDebug() << "Unknown command ID:" << header.cmdId;
        break;
    }
}