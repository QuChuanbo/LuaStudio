#ifndef LUARUNNER_H
#define LUARUNNER_H

#include <QMainWindow>
#include <QTabWidget>
#include <QTextEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <QProcess>
#include <QMessageBox>
#include <QFileDialog>
#include <QMenuBar>
#include <QStatusBar>
#include <QToolBar>
#include <QAction>
#include <QIcon>
#include <QTextCursor>
#include <QTextBlock>
#include <QFontDatabase>
#include <QFile>
#include <QTextStream>
#include <QFileInfo>
#include <QMenu>
#include <QDebug>
#include <QThread>
#include <QLabel>
#include <QDockWidget>
#include <QTreeWidget>
#include <QToolBar>
#include <QLineEdit>
#include <QTcpServer>
#include <QTcpSocket>
#include <QJsonObject>
#include <QJsonDocument>
#include <QJsonArray>
#include <QCoreApplication>
#include <QDir>
#include <QMutex>
#include <QWaitCondition>
#include <QPlainTextEdit>
#include <QElapsedTimer>
#include <QDateTime>
#include <QQueue>
#include <QTimer>
#include "lua_motion_lib.h"
#include "lua_global_var_lib.h"

// LuaDebugClient 类 - 主要接收和执行调试命令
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

// 调试断点数据结构
struct Breakpoint {
    QString file;
    int line;
    bool enabled;
};

// Lua执行线程类
class LuaThread : public QThread
{
    Q_OBJECT

public:
    LuaThread(const QString &code, int tabIndex, int debugPort = 0, QObject *parent = nullptr);
    ~LuaThread();

    // 线程控制
    void run() override;
    void stop() { shouldStop = true; }

    // 基本信息获取
    int getTabIndex() const { return tabIndex; }
    int getDebugPort() const { return debugPort; }
    bool isPaused() const { return shouldPause; }
    LuaDebugClient *getDebugClient() const { return debugClient; }

    // 调试控制方法 - 这些方法由调试客户端调用，响应服务端的命令
    void continueExecution();
    void stepInto();
    void stepOver();
    void stepOut();
    void runToLine(int line);

    // 断点管理
    void toggleBreakpoint(int line);
    void removeBreakpoint(int line);
    void clearBreakpoints();
    bool hasBreakpoint(int line);
    QList<Breakpoint> getBreakpoints();

    // 执行控制
    void pauseExecution();
    void resumeExecution();

    // Lua结果处理
    void processLuaResults(int tabIndex);

    void checkDebugState() {
        QMutexLocker locker(&debugMutex);
        qDebug() << "Debug state - shouldPause:" << shouldPause
                 << "shouldStep:" << shouldStep
                 << "shouldStop:" << shouldStop
                 << "isRunToLine:" << isRunToLine
                 << "runToLineTarget:" << runToLineTarget;
    }

    void resetDebugState() {
        QMutexLocker locker(&debugMutex);
        qDebug() << "=== resetDebugState called ===";
        shouldStep = false;
        isRunToLine = false;
        runToLineTarget = -1;
        shouldPause = false;
        debugWaitCondition.wakeAll();
        qDebug() << "Debug state reset completed";
    }

signals:
    // 线程状态信号
    void finished(int tabIndex, const QString &result);
    void errorOccurred(int tabIndex, const QString &error);

    // 调试相关信号
    void debugEvent(int tabIndex, const QString &eventType, const QVariantMap &data);
    void currentLineChanged(int tabIndex, int lineNumber, qint64 executionTime);

    void debugClientConnected(int tabIndex, bool connected);
    void debugSessionEnded(int tabIndex);

private slots:
    // 调试命令处理
    void handleDebugCommand(int tabIndex, const QString &command, const QVariant &data);

private:
    // Lua状态管理
    QString getErrorType(int errorCode);
    void setupLuaPath(lua_State *L);
    void testSocketModule(lua_State *L);
    void checkLuaModules();

    // 调试功能
    void handleDebugPause();

    // 调试钩子函数
    static void luaDebugHook(lua_State *L, lua_Debug *ar);
    static void cppDebugHook(lua_State *L, lua_Debug *ar);
    static void initialDebugHook(lua_State *L, lua_Debug *ar);
    void handleDebugHook(lua_State *L, lua_Debug *ar);

    // 等待机制
    void waitForDebugCommand();

private:
    // Lua执行相关
    QString luaCode;
    int tabIndex;
    int debugPort;
    lua_State *luaState;
    volatile bool shouldStop;

    // 调试相关
    LuaDebugClient *debugClient;
    QList<Breakpoint> breakpoints;

    // 线程同步
    QWaitCondition debugWaitCondition;
    QMutex debugMutex;

    // 调试状态控制
    volatile bool shouldPause;
    volatile bool shouldStep;
    volatile bool isRunToLine;
    volatile int runToLineTarget;

    // 添加步进模式和调用栈深度
    enum StepMode {
        STEP_NONE,      // 不暂停
        STEP_INTO,      // 步入
        STEP_OVER,      // 步过
        STEP_OUT        // 步出
    };

    volatile StepMode stepMode;
    volatile int targetStackLevel;  // 目标调用栈深度
};

// Lua编辑组件（带行号显示）
class LuaEditor : public QPlainTextEdit {
    Q_OBJECT
public:
    LuaEditor(QWidget *parent = nullptr);
    void setBreakpoint(int line);
    void removeBreakpoint(int line);
    void clearBreakpoints();
    bool hasBreakpoint(int line) const;

    // 行号区域相关方法
    void lineNumberAreaPaintEvent(QPaintEvent *event);
    int lineNumberAreaWidth();

signals:
    void breakpointToggled(int line);

protected:
    void paintEvent(QPaintEvent *e) override;
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void highlightCurrentLine();
    void updateLineNumberArea(const QRect &rect, int dy);

private:
    QSet<int> breakpoints;
    QWidget *lineNumberArea;  // 行号区域部件
};

// 行号区域类
class LineNumberArea : public QWidget
{
public:
    LineNumberArea(LuaEditor *editor) : QWidget(editor), codeEditor(editor) {}

    QSize sizeHint() const override {
        return QSize(codeEditor->lineNumberAreaWidth(), 0);
    }

protected:
    void paintEvent(QPaintEvent *event) override {
        codeEditor->lineNumberAreaPaintEvent(event);
    }

private:
    LuaEditor *codeEditor;
};

// 调试服务器类
class DebugServer : public QTcpServer
{
    Q_OBJECT

public:
    DebugServer(QObject *parent = nullptr);
    bool startServer(quint16 port = 8172);
    void stopServer();

    // 添加方法检查服务器状态
    bool isListening() const { return QTcpServer::isListening(); }
    quint16 serverPort() const { return QTcpServer::serverPort(); }
    void sendDebugCommand(int tabIndex, const QString &command, const QVariant &data = QVariant());

signals:
    void debugCommandReceived(int tabIndex, const QString &command, const QVariant &data);
    void clientConnected(int tabIndex);
    void clientDisconnected(int tabIndex);
    void debugEventReceived(int tabIndex, const QString &eventType, const QVariantMap &data);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private slots:
    void onReadyRead();
    void onDisconnected();

private:
    QHash<QTcpSocket*, int> clientTabMap;
    QHash<int, QTcpSocket*> tabClientMap;
};

// TabData类声明
class TabData : public QObject
{
    Q_OBJECT

public:
    explicit TabData(QObject *parent = nullptr);
    ~TabData();

    LuaEditor *editor;
    QTextEdit *output;
    LuaThread *luaThread;
    DebugServer *debugServer;  // 每个标签页有自己的调试服务器
    bool isRunning;
    bool isDebugging;
    QLabel *statusLabel;
    int tabIndex;
    int debugPort;             // 每个标签页的调试端口
};

class LuaRunner : public QMainWindow
{
    Q_OBJECT

public:
    LuaRunner(QWidget *parent = nullptr);
    ~LuaRunner();

    int getCurrentTabIndex() const;
    QTabWidget *tabWidget;
    TabData* getTabData(int index);

private:
    void setupUI();
    void createMenus();
    void setupConnections();
    void setupDebugUI();


    int findFreeDebugPort() const;
    void clearDisplayQueue(int tabIndex, bool showLastLine = false);
    // 添加高亮方法
    void highlightLine(int tabIndex, int lineNumber);
    void checkDebugStatus();


    QVector<TabData*> tabDataList;
    QToolBar *debugToolbar;
    QAction *debugContinueAction;
    QAction *debugStepIntoAction;
    QAction *debugStepOverAction;
    QAction *debugStepOutAction;
    QLineEdit *runToLineEdit;
    QAction *pauseAction;  // 主工具栏的暂停动作

    struct LineDisplayItem {
        int lineNumber;
        qint64 displayTime; // 该行需要显示的时间（ms）
    };

    // 当前行号跟踪
    QMap<int, int> currentLineNumbers;  // 每个标签页的当前行号

private slots:
    void openFile();
    void saveFile();

    void closeTab(int index);
    void onTabChanged(int index);
    void runCurrentScript();
    void runLuaCode(int tabIndex, bool debugMode);
    void stopLuaCode(int tabIndex);
    void pauseLuaCode(int tabIndex);
    void onLuaFinished(int tabIndex, const QString &result, bool success);
    void handleThreadFinished(int tabIndex, const QString &result);
    void handleThreadError(int tabIndex, const QString &error);
    void handleDebugEvent(int tabIndex, const QString &eventType, const QVariantMap &data);
    void handleDebugCommand(int tabIndex, const QString &command, const QVariant &data);
    void updateCurrentLineHighlight(int tabIndex, int lineNumber, qint64 executionTime);
    void onDebugSessionEnded(int tabIndex);

    // 调试控制槽函数
    void onDebugContinue();
    void onDebugStepInto();
    void onDebugStepOver();
    void onDebugStepOut();
    void onDebugRunToLine();
    void onToggleBreakpoint();

    // 编辑器断点信号
    void onBreakpointToggled(int line);

protected:
    virtual void onTabDebugClicked(int tabIndex, bool debugMode);

public slots:
    void addNewTab();
};

#endif // LUARUNNER_H
