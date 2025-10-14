// UpperNetworkManager.h
#ifndef UPPERNETWORKMANAGER_H
#define UPPERNETWORKMANAGER_H

#include <QObject>
#include <QTcpSocket>
#include <QTimer>
#include <QMutex>
#include "../lib/protocol/protocol.h"

class UpperNetworkManager : public QObject
{
    Q_OBJECT

public:
    explicit UpperNetworkManager(QObject *parent = nullptr);
    ~UpperNetworkManager();
    
    // 连接到下位机
    void connectToLower(const QString &ip, quint16 port = 8170);
    
    // 断开连接
    void disconnect();
    
    // 检查连接状态
    bool isConnected() const;
    
    // 发送指令
    void sendFileCompareCommand(const QString &scriptName, const QString &md5);
    void sendDebugStartCommand(const QString &scriptName, int debugPort);
    void sendScriptDownloadCommand(const QString &scriptName, 
                                   const QString &content, 
                                   const QString &md5);
    void sendScriptUploadCommand(const QString &scriptName);

signals:
    // 连接状态信号
    void connected();
    void disconnected();
    void connectFailed(const QString &error);
    
    // 响应信号
    void fileCompareResponse(const QString &scriptName, int compareResult);
    void debugStartResponse(const QString &scriptName, int connectResult);
    void scriptDownloadResponse(const QString &scriptName, int downloadResult);
    void scriptUploadResponse(const QString &scriptName, 
                             const QString &content, 
                             const QString &md5);
    
    // 错误信号
    void errorOccurred(const QString &error);

private slots:
    void onConnected();
    void onDisconnected();
    void onError(QAbstractSocket::SocketError error);
    void onReadyRead();
    void onConnectTimeout();

private:
    void processReceivedData();
    void handleResponse(const MessageHeader &header, const QJsonObject &body);
    
    QTcpSocket *m_socket;
    QTimer *m_connectTimer;
    QByteArray m_receiveBuffer;
    quint32 m_cmdCounter;
    int m_connectRetryCount;
    QString m_targetIp;
    quint16 m_targetPort;
    QMutex m_mutex;
};

#endif // UPPERNETWORKMANAGER_H
