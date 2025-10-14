// LuaThread 实现
#include "LuaThread.h"

LuaThread::LuaThread(const QString &code, int tabIndex, int debugPort, QObject *parent)
    : QThread(parent),
      luaCode(code),
      tabIndex(tabIndex),
      debugPort(debugPort),
      luaState(nullptr),
      shouldStop(false),
      debugClient(nullptr),
      shouldPause(false),
      shouldStep(false),
      isRunToLine(false),
      runToLineTarget(-1),
      stepMode(STEP_NONE),
      targetStackLevel(0)
{}

LuaThread::~LuaThread()
{
    // 先停止线程
    stop();

    // 等待线程结束
    if (isRunning()) {
        wait(1000); // 等待1秒
    }

    // 清理Lua状态
    if (luaState) {
        lua_close(luaState);
        luaState = nullptr;
    }

    // 清理调试客户端（在正确线程中）
    if (debugClient) {
        debugClient->disconnectFromServer();
        // 使用deleteLater确保在正确线程中删除
        debugClient->deleteLater();
        debugClient = nullptr;
    }
}

// 调试钩子函数实现
void LuaThread::luaDebugHook(lua_State *L, lua_Debug *ar)
{
    // 获取LuaThread实例
    lua_getglobal(L, "__lua_thread_ptr");
    LuaThread* thread = static_cast<LuaThread*>(lua_touserdata(L, -1));
    lua_pop(L, 1);

    if (thread && thread->shouldStop) {
        lua_sethook(L, nullptr, 0, 0); // 停止执行
        return;
    }
}


// 在 LuaThread 类中修改 cppDebugHook 函数
void LuaThread::cppDebugHook(lua_State *L, lua_Debug *ar)
{
    if (ar->event == LUA_HOOKLINE) {
        // 获取LuaThread实例
        lua_getglobal(L, "__lua_thread_ptr");
        LuaThread* thread = static_cast<LuaThread*>(lua_touserdata(L, -1));
        lua_pop(L, 1);

        if (thread && !thread->shouldStop) {
            int currentLine = ar->currentline;

            qDebug() << "=== cppDebugHook called at line" << currentLine << "===";

            // 获取当前调用栈深度
            int currentStackLevel = 0;
            lua_Debug stackAr;
            while (lua_getstack(L, currentStackLevel, &stackAr)) {
                currentStackLevel++;
            }

            qDebug() << "Current stack level:" << currentStackLevel;

            // 检查是否需要暂停
            bool needPause = false;
            bool checkBreakpoint = false;

            {
                QMutexLocker locker(&thread->debugMutex);

                qDebug() << "Hook state check - shouldPause:" << thread->shouldPause
                         << "stepMode:" << thread->stepMode
                         << "isRunToLine:" << thread->isRunToLine
                         << "targetStackLevel:" << thread->targetStackLevel;

                // **优先检查暂停标志** - 这样可以在运行模式下也能暂停
                if (thread->shouldPause) {
                    // 这是初始暂停状态或用户请求暂停
                    needPause = true;
                    qDebug() << "Pause requested at line" << currentLine;
                    // 不要重置shouldPause,让handleDebugHook来处理
                }
                // 检查步进模式
                else if (thread->stepMode == STEP_INTO) {
                    // 步入:每行都暂停
                    needPause = true;
                    thread->stepMode = STEP_NONE;
                    qDebug() << "Step into: pausing at line" << currentLine;
                }
                else if (thread->stepMode == STEP_OVER) {
                    // 步过:只有当调用栈深度小于等于目标深度时才暂停
                    if (currentStackLevel <= thread->targetStackLevel) {
                        needPause = true;
                        thread->stepMode = STEP_NONE;
                        qDebug() << "Step over: pausing at line" << currentLine
                                 << "(stack level" << currentStackLevel << "<=" << thread->targetStackLevel << ")";
                    } else {
                        qDebug() << "Step over: skipping line" << currentLine
                                 << "(stack level" << currentStackLevel << ">" << thread->targetStackLevel << ")";
                    }
                }
                else if (thread->stepMode == STEP_OUT) {
                    // 步出:只有当调用栈深度小于目标深度时才暂停
                    if (currentStackLevel < thread->targetStackLevel) {
                        needPause = true;
                        thread->stepMode = STEP_NONE;
                        qDebug() << "Step out: pausing at line" << currentLine
                                 << "(stack level" << currentStackLevel << "<" << thread->targetStackLevel << ")";
                    } else {
                        qDebug() << "Step out: skipping line" << currentLine
                                 << "(stack level" << currentStackLevel << ">=" << thread->targetStackLevel << ")";
                    }
                }
                // 检查运行到指定行
                else if (thread->isRunToLine && currentLine == thread->runToLineTarget) {
                    needPause = true;
                    thread->isRunToLine = false;
                    thread->runToLineTarget = -1;
                    qDebug() << "Run to line target reached at line" << currentLine;
                }
                else {
                    // 需要检查断点,但要在锁外进行
                    checkBreakpoint = true;
                }
            } // 锁在这里释放

            // 在锁外检查断点,避免死锁
            if (checkBreakpoint) {
                qDebug() << "Checking for breakpoint at line" << currentLine;
                if (thread->hasBreakpoint(currentLine)) {
                    needPause = true;
                    qDebug() << "Breakpoint hit at line" << currentLine;
                } else {
                    qDebug() << "Continue mode: passing through line" << currentLine;
                }
            }

            // 无论是否需要暂停,都发送行号更新用于实时显示
            emit thread->currentLineChanged(thread->tabIndex, currentLine, 0);

            // 只有在需要暂停时才调用 handleDebugHook
            if (needPause) {
                qDebug() << "Calling handleDebugHook for line" << currentLine;
                thread->handleDebugHook(L, ar);
            }

            qDebug() << "=== cppDebugHook finished for line" << currentLine << "===";
        }
    }
}

void LuaThread::handleDebugHook(lua_State *L, lua_Debug *ar)
{
    int currentLine = ar->currentline;

    qDebug() << "=== handleDebugHook at line" << currentLine << "===";

    // **关键修改:无论是否有debugClient,都要通知UI暂停**
    // 先检查是否有debugClient连接
    bool hasDebugClient = (debugClient && debugClient->isConnected());

    if (hasDebugClient) {
        // 调试模式:通过debugClient发送
        debugClient->sendLineEvent(currentLine, "main");
        qDebug() << "Line event sent to debug client";
    } else {
        // 运行模式暂停:直接发送调试事件信号
        qDebug() << "No debug client, sending debug event directly";
        QVariantMap eventData;
        eventData["line"] = currentLine;
        eventData["source"] = "main";
        emit debugEvent(tabIndex, "line", eventData);
    }

    // 设置暂停状态并等待
    {
        QMutexLocker locker(&debugMutex);
        shouldPause = true;

        qDebug() << "Debug state before wait - stepMode:" << stepMode
                 << "isRunToLine:" << isRunToLine
                 << "runToLineTarget:" << runToLineTarget
                 << "shouldPause:" << shouldPause;
    }

    qDebug() << "Debug pause at line" << currentLine << "for tab" << tabIndex;

    // 在等待前确认hook仍然有效
    if (luaState) {
        int hookMask = lua_gethookmask(luaState);
        qDebug() << "Hook mask before wait:" << hookMask << "(should be" << LUA_MASKLINE << ")";
    }

    waitForDebugCommand();

    qDebug() << "Debug resume at line" << currentLine << "for tab" << tabIndex;

    // 恢复执行后,重置暂停状态
    {
        QMutexLocker locker(&debugMutex);
        shouldPause = false;

        qDebug() << "Debug state after wait - stepMode:" << stepMode
                 << "isRunToLine:" << isRunToLine
                 << "shouldPause:" << shouldPause;
    }

    // 验证hook在恢复后是否仍然有效
    if (luaState) {
        int hookMask = lua_gethookmask(luaState);
        qDebug() << "Hook mask after resume:" << hookMask << "(should be" << LUA_MASKLINE << ")";

        // 如果hook丢失,重新设置
        if (hookMask != LUA_MASKLINE) {
            qDebug() << "Hook was lost! Restoring...";
            lua_sethook(luaState, cppDebugHook, LUA_MASKLINE, 0);
            qDebug() << "Hook restored";
        }
    }
}

void LuaThread::initialDebugHook(lua_State *L, lua_Debug *ar)
{
    if (ar->event == LUA_HOOKLINE) {
        // 获取LuaThread实例
        lua_getglobal(L, "__lua_thread_ptr");
        LuaThread* thread = static_cast<LuaThread*>(lua_touserdata(L, -1));
        lua_pop(L, 1);

        if (thread) {
            int line = ar->currentline;
            if (line > 0) {
                // 发送当前行号用于实时显示
                emit thread->currentLineChanged(thread->tabIndex, line, 0);
            }
        }
    }
}

void LuaThread::checkLuaModules() {
    QString appDir = QCoreApplication::applicationDirPath();
    appDir = appDir.replace("\\", "/");
    QString luaModulesDir = appDir + "/lua_lib/LuaSocket";

    qDebug() << "=== Lua Modules Directory Check ===";
    qDebug() << "Directory:" << luaModulesDir;

    QDir dir(luaModulesDir);
    if (!dir.exists()) {
        qDebug() << "✗ Directory does not exist";
        return;
    }

    qDebug() << "✓ Directory exists";

    // 检查关键文件
    QStringList importantFiles = {
        "socket.lua",
        "socket/core.dll",
        "ltn12.lua",
        "mime.lua"
    };

    for (const QString &file : importantFiles) {
        QString filePath = luaModulesDir + "/" + file;
        if (QFile::exists(filePath)) {
            qDebug() << "✓" << file;
        } else {
            qDebug() << "✗" << file << "(missing)";
        }
    }

    // 列出socket目录内容
    QString socketDir = luaModulesDir + "/socket";
    QDir socketDirObj(socketDir);
    if (socketDirObj.exists()) {
        qDebug() << "Socket directory contents:";
        for (const QFileInfo &file : socketDirObj.entryInfoList(QDir::Files)) {
            qDebug() << "  " << file.fileName();
        }
    }

    qDebug() << "=== End of Check ===";
}

void LuaThread::setupLuaPath(lua_State *L) {
    // 获取应用程序目录
    QString appDir = QCoreApplication::applicationDirPath();
    appDir = appDir.replace("\\", "/");
    QString luaModulesDir = appDir + "/lua_lib/LuaSocket";

    // 检查lua_modules目录是否存在
    QDir dir(luaModulesDir);
    if (!dir.exists()) {
        qDebug() << "lua_modules directory does not exist:" << luaModulesDir;
        return;
    }

    // 设置Lua包路径
    QString luaPath = QString(
        "package.path = package.path .. ';%1/?.lua;%1/?/init.lua;%1/socket/?.lua'\n"
        "package.cpath = package.cpath .. ';%1/?.dll;%1/?/init.dll;%1/socket/?.dll;%1/socket/core.dll;%1/mime/?.dll;%1/mime/core.dll'\n"
    ).arg(luaModulesDir);

    // 执行Lua代码设置路径
    if (luaL_dostring(L, luaPath.toUtf8().constData()) != LUA_OK) {
        QString error = lua_tostring(L, -1);
        qDebug() << "Failed to set Lua path:" << error;
        lua_pop(L, 1);
    } else {
        qDebug() << "Lua package paths set successfully";
    }
}

void LuaThread::testSocketModule(lua_State *L) {
    // 获取应用程序目录用于调试
    QString appDir = QCoreApplication::applicationDirPath();
    appDir = appDir.replace("\\", "/");

    // 测试socket模块是否能正常加载
    QString testCode = QString(
        "print('Testing socket module loading...')\n"
        "print('Working directory: %1')\n"
        "print('Package path: ' .. package.path)\n"
        "print('Package C path: ' .. package.cpath)\n"
        "\n"
        "local success, socket_or_error = pcall(require, 'socket')\n"
        "if success then\n"
        "    print('✓ Socket module loaded successfully')\n"
        "    if type(socket_or_error) == 'table' and socket_or_error.connect then\n"
        "        print('✓ Socket module has connect function')\n"
        "        return true\n"
        "    else\n"
        "        print('✗ Socket module loaded but invalid structure')\n"
        "        return false\n"
        "    end\n"
        "else\n"
        "    print('✗ Failed to load socket module: ' .. tostring(socket_or_error))\n"
        "    \n"
        "    -- 尝试直接加载core模块\n"
        "    print('Trying to load socket.core directly...')\n"
        "    local core_success, core = pcall(require, 'socket.core')\n"
        "    if core_success then\n"
        "        print('✓ socket.core loaded successfully')\n"
        "        return true\n"
        "    else\n"
        "        print('✗ socket.core also failed: ' .. tostring(core))\n"
        "        return false\n"
        "    end\n"
        "end"
    ).arg(appDir);

    if (luaL_dostring(L, testCode.toUtf8().constData()) != LUA_OK) {
        qDebug() << "Error testing socket module:" << lua_tostring(L, -1);
        lua_pop(L, 1);
        return;
    }

    // 获取测试结果
    if (lua_isboolean(L, -1)) {
        bool success = lua_toboolean(L, -1);
        qDebug() << "Socket module test:" << (success ? "PASSED" : "FAILED");
    }
    lua_pop(L, 1); // 清理栈
}

QString LuaThread::getErrorType(int errorCode) {
    switch (errorCode) {
        case LUA_ERRRUN: return "运行时错误";
        case LUA_ERRMEM: return "内存错误";
        case LUA_ERRSYNTAX: return "语法错误";
        case LUA_ERRERR: return "错误处理错误";
        default: return "未知错误";
    }
}

void LuaThread::processLuaResults(int tabIndex) {
    QString outputText;
    int n = lua_gettop(luaState);
    qDebug() << "Stack size:" << n;

    for (int i = 1; i <= n; i++) {
        if (lua_isstring(luaState, i)) {
            outputText += lua_tostring(luaState, i);
            outputText += "\t";
        } else if (lua_isnumber(luaState, i)) {
            outputText += QString::number(lua_tonumber(luaState, i));
            outputText += "\t";
        } else if (lua_isboolean(luaState, i)) {
            outputText += lua_toboolean(luaState, i) ? "true" : "false";
            outputText += "\t";
        } else if (lua_isnil(luaState, i)) {
            outputText += "nil";
            outputText += "\t";
        } else {
            outputText += QString("type:%1").arg(lua_typename(luaState, lua_type(luaState, i)));
            outputText += "\t";
        }
    }

    if (outputText.isEmpty()) {
        outputText = "执行成功! (无返回值)";
    } else {
        outputText = "返回值: " + outputText;
    }

    qDebug() << "Result:" << outputText;
    emit finished(tabIndex, outputText);
}

void LuaThread::run()
{
    qDebug() << "=== LuaThread::run() started for tab" << tabIndex << "===";

    // 创建Lua状态机
    luaState = luaL_newstate();
    if (!luaState) {
        emit errorOccurred(tabIndex, "无法创建Lua状态机");
        return;
    }

    luaL_openlibs(luaState);
    setupLuaPath(luaState);

    // 存储线程指针到Lua全局变量
    lua_pushlightuserdata(luaState, this);
    lua_setglobal(luaState, "__lua_thread_ptr");

    // 设置基本调试钩子(用于停止检查)
    lua_sethook(luaState, luaDebugHook, LUA_MASKCOUNT, 10);

    luaopen_motion_lib(luaState);
    lua_setglobal(luaState, "lua_motion");
    luaopen_global_lib(luaState);
    lua_setglobal(luaState, "global");

    // 设置调试环境
    if (debugPort > 0) {
        qDebug() << "Setting up debug environment for port" << debugPort;

        debugClient = new LuaDebugClient(tabIndex, debugPort);
        connect(debugClient, &LuaDebugClient::debugCommandReceived,
                this, &LuaThread::handleDebugCommand, Qt::DirectConnection);

        if (debugClient->connectToDebugServer()) {
            qDebug() << "Debug client connected successfully";

            // 设置行号调试钩子
            lua_sethook(luaState, cppDebugHook, LUA_MASKLINE, 0);
            qDebug() << "Line debug hook set";

            // **关键修改:设置为暂停状态,而不是单步执行**
            {
                QMutexLocker locker(&debugMutex);
                shouldPause = true;  // 改为暂停,而不是单步
                stepMode = STEP_NONE;  // 不设置任何步进模式
            }

            qDebug() << "Debug mode: will pause at first line";

            emit debugClientConnected(tabIndex, true);
        } else {
            qDebug() << "Debug client connection failed, falling back to run mode";
            debugClient->deleteLater();
            debugClient = nullptr;
            lua_sethook(luaState, initialDebugHook, LUA_MASKLINE, 1);
        }
    } else {
        lua_sethook(luaState, initialDebugHook, LUA_MASKLINE, 1);
        qDebug() << "Run mode: initial debug hook set";
    }

    // 加载和执行Lua代码...
    int result = luaL_loadstring(luaState, luaCode.toUtf8().constData());
    if (result != LUA_OK) {
        const char* error = lua_tostring(luaState, -1);
        emit errorOccurred(tabIndex, QString("加载错误: %1").arg(error));
        lua_pop(luaState, 1);
        goto cleanup;
    }

    // 执行主chunk
    result = lua_pcall(luaState, 0, LUA_MULTRET, 0);
    if (result != LUA_OK) {
        const char* error = lua_tostring(luaState, -1);
        emit errorOccurred(tabIndex, QString("执行错误: %1").arg(error));
        lua_pop(luaState, 1);
        goto cleanup;
    }

    // 检查并调用main函数
    lua_getglobal(luaState, "main");
    if (lua_isfunction(luaState, -1)) {
        result = lua_pcall(luaState, 0, LUA_MULTRET, 0);
        if (result != LUA_OK) {
            const char* error = lua_tostring(luaState, -1);
            emit errorOccurred(tabIndex, QString("main函数错误: %1").arg(error));
            lua_pop(luaState, 1);
        } else {
            processLuaResults(tabIndex);
        }
    } else {
        lua_pop(luaState, 1);
        processLuaResults(tabIndex);
    }

cleanup:
    // 通知调试会话结束
    int currentTabIndex = tabIndex;
    QMetaObject::invokeMethod(qApp, [this, currentTabIndex]() {
        emit debugSessionEnded(tabIndex);
    }, Qt::QueuedConnection);

    if (luaState) {
        lua_close(luaState);
        luaState = nullptr;
    }

    if (debugClient) {
        debugClient->deleteLater();
        debugClient = nullptr;
    }

    qDebug() << "=== LuaThread::run() finished for tab" << tabIndex << "===";
}

// 调试控制方法实现
void LuaThread::continueExecution()
{
    QMutexLocker locker(&debugMutex);
    qDebug() << "=== continueExecution called ===";
    qDebug() << "Before - shouldPause:" << shouldPause
             << "stepMode:" << stepMode
             << "isRunToLine:" << isRunToLine;

    // 重置所有暂停条件
    isRunToLine = false;
    runToLineTarget = -1;
    stepMode = STEP_NONE;  // 重置步进模式
    shouldPause = false;

    qDebug() << "After - shouldPause:" << shouldPause
             << "stepMode:" << stepMode
             << "isRunToLine:" << isRunToLine;

    // 唤醒等待的线程
    debugWaitCondition.wakeAll();
    qDebug() << "continueExecution - condition awakened";
}

void LuaThread::stepInto()
{
    QMutexLocker locker(&debugMutex);
    qDebug() << "=== stepInto called ===";
    qDebug() << "Before - shouldPause:" << shouldPause << "stepMode:" << stepMode;

    isRunToLine = false;
    runToLineTarget = -1;
    stepMode = STEP_INTO;
    shouldPause = false;

    qDebug() << "After - shouldPause:" << shouldPause << "stepMode:" << stepMode;

    debugWaitCondition.wakeAll();
    qDebug() << "stepInto - condition awakened";
}

void LuaThread::stepOver()
{
    QMutexLocker locker(&debugMutex);
    qDebug() << "=== stepOver called ===";
    qDebug() << "Before - shouldPause:" << shouldPause << "stepMode:" << stepMode;

    isRunToLine = false;
    runToLineTarget = -1;
    stepMode = STEP_OVER;
    shouldPause = false;

    // 获取当前调用栈深度
    if (luaState) {
        lua_Debug ar;
        int level = 0;
        while (lua_getstack(luaState, level, &ar)) {
            level++;
        }
        targetStackLevel = level;
        qDebug() << "Current stack level:" << targetStackLevel;
    }

    qDebug() << "After - shouldPause:" << shouldPause << "stepMode:" << stepMode;

    debugWaitCondition.wakeAll();
    qDebug() << "stepOver - condition awakened";
}

void LuaThread::stepOut()
{
    QMutexLocker locker(&debugMutex);
    qDebug() << "=== stepOut called ===";
    qDebug() << "Before - shouldPause:" << shouldPause << "stepMode:" << stepMode;

    isRunToLine = false;
    runToLineTarget = -1;
    stepMode = STEP_OUT;
    shouldPause = false;

    // 获取当前调用栈深度,目标是返回到上一层
    if (luaState) {
        lua_Debug ar;
        int level = 0;
        while (lua_getstack(luaState, level, &ar)) {
            level++;
        }
        targetStackLevel = level - 1;  // 目标是比当前少一层
        qDebug() << "Current stack level:" << level << ", target level:" << targetStackLevel;
    }

    qDebug() << "After - shouldPause:" << shouldPause << "stepMode:" << stepMode;

    debugWaitCondition.wakeAll();
    qDebug() << "stepOut - condition awakened";
}

void LuaThread::runToLine(int line)
{
    QMutexLocker locker(&debugMutex);
    qDebug() << "runToLine called for tab" << tabIndex << "line" << line;
    isRunToLine = true;
    runToLineTarget = line;
    shouldPause = false;
    debugWaitCondition.wakeAll();
}

// 断点管理方法
void LuaThread::toggleBreakpoint(int line)
{
    QMutexLocker locker(&debugMutex);
    // 在断点列表中查找该行
    bool found = false;
    for (auto it = breakpoints.begin(); it != breakpoints.end(); ++it) {
        if (it->line == line) {
            // 移除断点
            breakpoints.erase(it);
            found = true;
            break;
        }
    }

    if (!found) {
        // 添加断点
        Breakpoint bp;
        bp.file = "main";
        bp.line = line;
        bp.enabled = true;
        breakpoints.append(bp);
    }
}

void LuaThread::removeBreakpoint(int line)
{
    QMutexLocker locker(&debugMutex);
    // 从断点列表中移除
    for (auto it = breakpoints.begin(); it != breakpoints.end(); ++it) {
        if (it->line == line) {
            breakpoints.erase(it);
            break;
        }
    }
}

void LuaThread::clearBreakpoints()
{
    QMutexLocker locker(&debugMutex);
    breakpoints.clear();
}

bool LuaThread::hasBreakpoint(int line)
{
    QMutexLocker locker(&debugMutex);
    for (const Breakpoint &bp : breakpoints) {
        if (bp.line == line && bp.enabled) {
            return true;
        }
    }
    return false;
}

QList<Breakpoint> LuaThread::getBreakpoints()
{
    QMutexLocker locker(&debugMutex);
    return breakpoints;
}

// 执行控制方法
void LuaThread::pauseExecution()
{
    QMutexLocker locker(&debugMutex);
    qDebug() << "=== pauseExecution called ===";
    qDebug() << "Current state - shouldPause:" << shouldPause
             << "debugPort:" << debugPort;

    // 设置暂停标志
    shouldPause = true;

    // 如果当前没有调试钩子(运行模式),需要设置钩子
    if (luaState) {
        int currentHookMask = lua_gethookmask(luaState);
        qDebug() << "Current hook mask:" << currentHookMask;

        if (currentHookMask != LUA_MASKLINE) {
            qDebug() << "Run mode: setting debug hook for pause";
            // 设置调试钩子以便能够暂停
            lua_sethook(luaState, cppDebugHook, LUA_MASKLINE, 0);
            qDebug() << "Debug hook set for pause";
        }
    }

    qDebug() << "Pause flag set, will pause at next hook point";
}

void LuaThread::resumeExecution()
{
    QMutexLocker locker(&debugMutex);
    shouldPause = false;
    debugWaitCondition.wakeAll();
}

// 调试命令处理槽函数
void LuaThread::handleDebugCommand(int tabIndex, const QString &command, const QVariant &data)
{
    if (tabIndex != this->tabIndex) {
        return;
    }

    qDebug() << "=== handleDebugCommand: " << command << " for tab " << tabIndex << " ===";

    // 确保在正确的线程中处理命令
    if (QThread::currentThread() != this) {
        qDebug() << "Command received in wrong thread, queuing...";
        QMetaObject::invokeMethod(this, [this, tabIndex, command, data]() {
            handleDebugCommand(tabIndex, command, data);
        }, Qt::QueuedConnection);
        return;
    }

    qDebug() << "Processing command in correct thread";

    if (command == "CONTINUE") {
        qDebug() << "Calling continueExecution...";
        continueExecution();
    }
    else if (command == "STEP") {
        qDebug() << "Calling stepInto...";
        stepInto();
    }
    else if (command == "STEP_OVER") {
        qDebug() << "Calling stepOver...";
        stepOver();
    }
    else if (command == "STEP_OUT") {
        qDebug() << "Calling stepOut...";
        stepOut();
    }
    else if (command == "RUN_TO_LINE") {
        int line = data.toInt();
        qDebug() << "Calling runToLine with line:" << line;
        runToLine(line);
    }
    else if (command == "SET_BREAK") {
        int line = data.toInt();
        qDebug() << "Setting breakpoint at line:" << line;
        toggleBreakpoint(line);
    }
    else if (command == "REMOVE_BREAK") {
        int line = data.toInt();
        qDebug() << "Removing breakpoint at line:" << line;
        removeBreakpoint(line);
    }
    else {
        qDebug() << "Unknown debug command:" << command;
    }

    qDebug() << "=== handleDebugCommand finished ===";
}

// 等待调试命令
// 修改 waitForDebugCommand 函数,添加更详细的日志
void LuaThread::waitForDebugCommand()
{
    QMutexLocker locker(&debugMutex);
    qDebug() << "=== Entering waitForDebugCommand ===";
    qDebug() << "Initial state - shouldPause:" << shouldPause
             << "shouldStop:" << shouldStop
             << "shouldStep:" << shouldStep;

    while (shouldPause && !shouldStop) {
        // 使用带超时的等待
        bool waitResult = debugWaitCondition.wait(&debugMutex, 100);

        // 检查是否应该退出等待
        if (!shouldPause) {
            qDebug() << "shouldPause is false, breaking wait loop";
            break;
        }

        if (shouldStop) {
            qDebug() << "shouldStop is true, breaking wait loop";
            break;
        }
    }

    qDebug() << "=== Exiting waitForDebugCommand ===";
    qDebug() << "Final state - shouldPause:" << shouldPause
             << "shouldStop:" << shouldStop
             << "shouldStep:" << shouldStep;
}

void LuaThread::handleDebugPause()
{
    waitForDebugCommand();
}
