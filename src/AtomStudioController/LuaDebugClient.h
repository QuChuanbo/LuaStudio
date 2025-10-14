#include <QTcpSocket>
#include <QTcpServer>
#include <QThread>

class LuaDebugClient : public QObject
{
    Q_OBJECT

public:
    explicit LuaDebugClient(int tabIndex, int debugPort, QObject *parent = nullptr);
    ~LuaDebugClient();

    bool connectToDebugServer();
    void disconnectFromServer();
    bool isConnected() const { return debugSocket && debugSocket->state() == QAbstractSocket::ConnectedState; }

    // 处理调试事件（发送给服务端）
    void sendLineEvent(int line, const QString &source);
    void sendBreakpointEvent(int line, bool added);
    void sendErrorEvent(const QString &error);

signals:
    void debugCommandReceived(int tabIndex, const QString &command, const QVariant &data);
    void connectionStatusChanged(int tabIndex, bool connected);

private slots:
    void onSocketReadyRead();
    void onSocketConnected();
    void onSocketDisconnected();
    void onSocketError(QAbstractSocket::SocketError error);

private:
    void processDebugCommand(const QString &command, const QVariant &data);
    QTcpSocket *debugSocket;
    int tabIndex;
    int debugPort;
    bool isDebugging;
};
