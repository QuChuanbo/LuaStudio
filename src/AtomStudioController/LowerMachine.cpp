// LowerMachine.cpp
#include "LowerMachine.h"
#include <QDebug>
#include <QFile>
#include <QDir>
#include <QTextStream>
#include <iostream>

LowerMachine::LowerMachine(QObject *parent)
    : QObject(parent)
    , m_server1(new QTcpServer(this))
    , m_server2(new QTcpServer(this))
    , m_clientSocket(nullptr)
{
    setupScriptDirectory();
}

LowerMachine::~LowerMachine()
{
    stop();
}

void LowerMachine::setupScriptDirectory()
{
    QString appDir = QCoreApplication::applicationDirPath();
    m_clientLuaPath = appDir + "/client_lua";
    
    QDir dir(m_clientLuaPath);
    if (!dir.exists()) {
        if (dir.mkpath(m_clientLuaPath)) {
            std::cout << "Created client_lua directory: " 
                     << m_clientLuaPath.toStdString() << std::endl;
        } else {
            std::cerr << "Failed to create client_lua directory" << std::endl;
        }
    }
}

QString LowerMachine::getScriptPath(const QString &scriptName)
{
    return m_clientLuaPath + "/" + scriptName;
}

bool LowerMachine::start()
{
    std::cout << "=== Lower Machine Starting ===" << std::endl;
    std::cout << "Script directory: " << m_clientLuaPath.toStdString() << std::endl;
    
    // 监听两个IP地址
    bool server1OK = m_server1->listen(QHostAddress("127.0.0.1"), 8170);
    bool server2OK = m_server2->listen(QHostAddress("192.168.137.100"), 8170);
    
    if (!server1OK && !server2OK) {
        std::cerr << "Failed to start both servers" << std::endl;
        std::cerr << "Server1 error: " << m_server1->errorString().toStdString() << std::endl;
        std::cerr << "Server2 error: " << m_server2->errorString().toStdString() << std::endl;
        return false;
    }
    
    if (server1OK) {
        std::cout << "Server listening on 127.0.0.1:8170" << std::endl;
        connect(m_server1, &QTcpServer::newConnection, this, &LowerMachine::onNewConnection);
    }
    
    if (server2OK) {
        std::cout << "Server listening on 192.168.137.100:8170" << std::endl;
        connect(m_server2, &QTcpServer::newConnection, this, &LowerMachine::onNewConnection);
    }
    
    std::cout << "Lower machine ready, waiting for connections..." << std::endl;
    return true;
}

void LowerMachine::stop()
{
    std::cout << "Stopping lower machine..." << std::endl;
    
    if (m_clientSocket) {
        m_clientSocket->disconnectFromHost();
        m_clientSocket = nullptr;
    }
    
    m_server1->close();
    m_server2->close();
    
    // 停止所有运行的Lua线程
    for (LuaThread *thread : m_runningThreads) {
        thread->stop();
        thread->wait();
        delete thread;
    }
    m_runningThreads.clear();
    
    // 清理调试客户端
    for (LuaDebugClient *client : m_debugClients) {
        delete client;
    }
    m_debugClients.clear();
}

void LowerMachine::onNewConnection()
{
    QTcpServer *server = qobject_cast<QTcpServer*>(sender());
    if (!server) return;
    
    QTcpSocket *newSocket = server->nextPendingConnection();
    if (!newSocket) return;
    
    QMutexLocker locker(&m_mutex);
    
    if (m_clientSocket) {
        // 已有连接,拒绝新连接
        std::cout << "Already have a connection, rejecting new connection from " 
                 << newSocket->peerAddress().toString().toStdString() << std::endl;
        newSocket->disconnectFromHost();
        newSocket->deleteLater();
        return;
    }
    
    m_clientSocket = newSocket;
    std::cout << "New connection accepted from " 
             << m_clientSocket->peerAddress().toString().toStdString() << std::endl;
    
    connect(m_clientSocket, &QTcpSocket::readyRead, this, &LowerMachine::onSocketReadyRead);
    connect(m_clientSocket, &QTcpSocket::disconnected, this, &LowerMachine::onSocketDisconnected);
    
    // 关闭另一个服务器
    if (server == m_server1 && m_server2->isListening()) {
        std::cout << "Closing server on 192.168.137.100" << std::endl;
        m_server2->close();
    } else if (server == m_server2 && m_server1->isListening()) {
        std::cout << "Closing server on 127.0.0.1" << std::endl;
        m_server1->close();
    }
}

void LowerMachine::onSocketDisconnected()
{
    std::cout << "Client disconnected" << std::endl;
    
    QMutexLocker locker(&m_mutex);
    if (m_clientSocket) {
        m_clientSocket->deleteLater();
        m_clientSocket = nullptr;
    }
    
    // 重新启动两个服务器
    if (!m_server1->isListening()) {
        m_server1->listen(QHostAddress("127.0.0.1"), 8170);
        std::cout << "Restarted server on 127.0.0.1:8170" << std::endl;
    }
    if (!m_server2->isListening()) {
        m_server2->listen(QHostAddress("192.168.137.100"), 8170);
        std::cout << "Restarted server on 192.168.137.100:8170" << std::endl;
    }
}

void LowerMachine::onSocketReadyRead()
{
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;
    
    m_receiveBuffer.append(socket->readAll());
    
    // 处理接收到的数据
    while (m_receiveBuffer.size() >= static_cast<int>(sizeof(MessageHeader))) {
        MessageHeader header;
        memcpy(&header, m_receiveBuffer.constData(), sizeof(MessageHeader));
        
        if (header.magic != PROTOCOL_MAGIC) {
            std::cerr << "Invalid magic number, clearing buffer" << std::endl;
            m_receiveBuffer.clear();
            break;
        }
        
        if (m_receiveBuffer.size() < static_cast<int>(header.totalLength)) {
            break; // 等待更多数据
        }
        
        QByteArray message = m_receiveBuffer.left(header.totalLength);
        m_receiveBuffer.remove(0, header.totalLength);
        
        QJsonObject body;
        if (ProtocolHelper::unpackMessage(message, header, body)) {
            handleCommand(header, body, socket);
        }
    }
}

void LowerMachine::handleCommand(const MessageHeader &header, 
                                const QJsonObject &body, 
                                QTcpSocket *socket)
{
    std::cout << "Received command - ID: " << header.cmdId 
             << " Count: " << header.cmdCount << std::endl;
    
    switch (header.cmdId) {
    case CMD_FILE_COMPARE:
        handleFileCompareCommand(body, header.cmdCount, socket);
        break;
    case CMD_DEBUG_START:
        handleDebugStartCommand(body, header.cmdCount, socket);
        break;
    case CMD_SCRIPT_DOWNLOAD:
        handleScriptDownloadCommand(body, header.cmdCount, socket);
        break;
    case CMD_SCRIPT_UPLOAD:
        handleScriptUploadCommand(body, header.cmdCount, socket);
        break;
    default:
        std::cerr << "Unknown command ID: " << header.cmdId << std::endl;
        break;
    }
}

void LowerMachine::handleFileCompareCommand(const QJsonObject &body, 
                                           quint32 cmdCount, 
                                           QTcpSocket *socket)
{
    QString scriptName = body["scriptName"].toString();
    QString upperMD5 = body["md5"].toString();
    
    std::cout << "File compare: " << scriptName.toStdString() 
             << " MD5: " << upperMD5.toStdString() << std::endl;
    
    QString filePath = getScriptPath(scriptName);
    int compareResult;
    
    if (!QFile::exists(filePath)) {
        compareResult = COMPARE_NOT_EXIST;
        std::cout << "Script does not exist" << std::endl;
    } else {
        QString localMD5 = ProtocolHelper::calculateFileMD5(filePath);
        if (localMD5 == upperMD5) {
            compareResult = COMPARE_MATCH;
            std::cout << "Script matches" << std::endl;
        } else {
            compareResult = COMPARE_MISMATCH;
            std::cout << "Script mismatch. Local MD5: " << localMD5.toStdString() << std::endl;
        }
    }
    
    QByteArray response = ProtocolHelper::createFileCompareResponse(cmdCount, 
                                                                    scriptName, 
                                                                    compareResult);
    socket->write(response);
    socket->flush();
    
    std::cout << "Sent file compare response: " << compareResult << std::endl;
}

void LowerMachine::handleDebugStartCommand(const QJsonObject &body, 
                                          quint32 cmdCount, 
                                          QTcpSocket *socket)
{
    QString scriptName = body["scriptName"].toString();
    int debugPort = body["debugPort"].toInt();
    
    std::cout << "Debug start: " << scriptName.toStdString() 
             << " Port: " << debugPort << std::endl;
    
    // 创建调试客户端
    LuaDebugClient *debugClient = new LuaDebugClient(0, debugPort, this);
    
    // 尝试连接到上位机的调试服务端
    int retryCount = 0;
    bool connected = false;
    
    while (retryCount < 5 && !connected) {
        if (debugClient->connectToDebugServer()) {
            connected = true;
            std::cout << "Debug client connected to server on port " << debugPort << std::endl;
        } else {
            retryCount++;
            std::cout << "Debug connection attempt " << retryCount << " failed" << std::endl;
            QThread::sleep(1);
        }
    }
    
    int connectResult = connected ? RESULT_SUCCESS : RESULT_FAILURE;
    
    QByteArray response = ProtocolHelper::createDebugStartResponse(cmdCount, 
                                                                   scriptName, 
                                                                   connectResult);
    socket->write(response);
    socket->flush();
    
    std::cout << "Sent debug start response: " << connectResult << std::endl;
    
    if (connected) {
        // 启动Lua脚本执行
        QString scriptPath = getScriptPath(scriptName);
        QFile file(scriptPath);
        if (file.open(QIODevice::ReadOnly)) {
            QTextStream in(&file);
            #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                in.setEncoding(QStringConverter::Utf8);
            #else
                in.setCodec("UTF-8");
            #endif
            QString luaCode = in.readAll();
            file.close();
            
            LuaThread *thread = new LuaThread(luaCode, 0, debugPort, this);
            m_runningThreads[scriptName] = thread;
            m_debugClients[scriptName] = debugClient;
            
            connect(thread, &LuaThread::finished, this, [this, scriptName](int, const QString &result) {
                std::cout << "Lua script finished: " << scriptName.toStdString() << std::endl;
                std::cout << "Result: " << result.toStdString() << std::endl;
                
                if (m_runningThreads.contains(scriptName)) {
                    m_runningThreads[scriptName]->deleteLater();
                    m_runningThreads.remove(scriptName);
                }
                if (m_debugClients.contains(scriptName)) {
                    m_debugClients[scriptName]->deleteLater();
                    m_debugClients.remove(scriptName);
                }
            });
            
            thread->start();
            std::cout << "Lua script started" << std::endl;
        } else {
            std::cerr << "Failed to open script file: " << scriptPath.toStdString() << std::endl;
        }
    } else {
        delete debugClient;
    }
}

void LowerMachine::handleScriptDownloadCommand(const QJsonObject &body, 
                                               quint32 cmdCount, 
                                               QTcpSocket *socket)
{
    QString scriptName = body["scriptName"].toString();
    QString scriptContent = body["scriptContent"].toString();
    QString md5 = body["md5"].toString();
    
    std::cout << "Script download: " << scriptName.toStdString() << std::endl;
    
    QString filePath = getScriptPath(scriptName);
    int downloadResult = RESULT_FAILURE;
    
    // 如果文件已存在,先删除
    if (QFile::exists(filePath)) {
        QFile::remove(filePath);
        std::cout << "Removed existing script" << std::endl;
    }
    
    // 保存脚本
    QFile file(filePath);
    if (file.open(QIODevice::WriteOnly)) {
        QTextStream out(&file);
        #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            out.setEncoding(QStringConverter::Utf8);
        #else
            out.setCodec("UTF-8");
        #endif
        out << scriptContent;
        file.close();
        
        // 验证MD5
        QString savedMD5 = ProtocolHelper::calculateFileMD5(filePath);
        if (savedMD5 == md5) {
            downloadResult = RESULT_SUCCESS;
            std::cout << "Script saved and verified successfully" << std::endl;
        } else {
            std::cerr << "MD5 verification failed" << std::endl;
            std::cerr << "Expected: " << md5.toStdString() << std::endl;
            std::cerr << "Got: " << savedMD5.toStdString() << std::endl;
            QFile::remove(filePath);
        }
    } else {
        std::cerr << "Failed to save script" << std::endl;
    }
    
    QByteArray response = ProtocolHelper::createScriptDownloadResponse(cmdCount, 
                                                                       scriptName, 
                                                                       downloadResult);
    socket->write(response);
    socket->flush();
    
    std::cout << "Sent script download response: " << downloadResult << std::endl;
}

void LowerMachine::handleScriptUploadCommand(const QJsonObject &body, 
                                             quint32 cmdCount, 
                                             QTcpSocket *socket)
{
    QString scriptName = body["scriptName"].toString();
    
    std::cout << "Script upload: " << scriptName.toStdString() << std::endl;
    
    QString filePath = getScriptPath(scriptName);
    QFile file(filePath);
    
    if (file.open(QIODevice::ReadOnly)) {
        QTextStream in(&file);
        #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            in.setEncoding(QStringConverter::Utf8);
        #else
            in.setCodec("UTF-8");
        #endif
        QString content = in.readAll();
        file.close();
        
        QString md5 = ProtocolHelper::calculateMD5(content);
        
        QByteArray response = ProtocolHelper::createScriptUploadResponse(cmdCount, 
                                                                         scriptName, 
                                                                         content, 
                                                                         md5);
        socket->write(response);
        socket->flush();
        
        std::cout << "Sent script upload response, MD5: " << md5.toStdString() << std::endl;
    } else {
        std::cerr << "Failed to read script file" << std::endl;
        
        // 发送空内容表示失败
        QByteArray response = ProtocolHelper::createScriptUploadResponse(cmdCount, 
                                                                         scriptName, 
                                                                         "", 
                                                                         "");
        socket->write(response);
        socket->flush();
    }
}
