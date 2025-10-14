// LowerMachine.h
#ifndef LOWERMACHINE_H
#define LOWERMACHINE_H

#include <QCoreApplication>
#include <QTcpServer>
#include <QTcpSocket>
#include <QMap>
#include <QMutex>
#include "../lib/protocol/protocol.h"
#include "../lib/lua_runner/lua_runner.h"

class LowerMachine : public QObject
{
    Q_OBJECT

public:
    explicit LowerMachine(QObject *parent = nullptr);
    ~LowerMachine();
    
    bool start();
    void stop();

private slots:
    void onNewConnection();
    void onSocketDisconnected();
    void onSocketReadyRead();

private:
    void setupScriptDirectory();
    void handleCommand(const MessageHeader &header, const QJsonObject &body, QTcpSocket *socket);
    
    // 指令处理函数
    void handleFileCompareCommand(const QJsonObject &body, quint32 cmdCount, QTcpSocket *socket);
    void handleDebugStartCommand(const QJsonObject &body, quint32 cmdCount, QTcpSocket *socket);
    void handleScriptDownloadCommand(const QJsonObject &body, quint32 cmdCount, QTcpSocket *socket);
    void handleScriptUploadCommand(const QJsonObject &body, quint32 cmdCount, QTcpSocket *socket);
    
    QString getScriptPath(const QString &scriptName);
    
    QTcpServer *m_server1;  // 127.0.0.1
    QTcpServer *m_server2;  // 192.168.137.100
    QTcpSocket *m_clientSocket;
    QByteArray m_receiveBuffer;
    QString m_clientLuaPath;
    QMutex m_mutex;
    
    // Lua执行相关
    QMap<QString, LuaThread*> m_runningThreads;
    QMap<QString, LuaDebugClient*> m_debugClients;
};

#endif // LOWERMACHINE_H
