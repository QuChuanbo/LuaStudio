#include <QThread>
#include <QMutexLocker>
#include <QDebug>
#include <QList>
#include <QWaitCondition>
#include <QCoreApplication>
#include <QDir>
#include "LuaDebugClient.h"
#include "lua_motion_lib.h"
#include "lua_global_var_lib.h"

// 调试断点数据结构
struct Breakpoint {
    QString file;
    int line;
    bool enabled;
};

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
