#include "lua_runner.h"
#include <QTextBlock>
#include <QPainter>
#include <QScrollBar>

// Lua版本兼容性处理
#if !defined(LUA_OK)
#define LUA_OK 0
#endif

#if !defined(LUA_ERRERR)
#define LUA_ERRERR 4
#endif

#if !defined(LUA_ERRSYNTAX)
#define LUA_ERRSYNTAX 3
#endif

#if !defined(LUA_ERRMEM)
#define LUA_ERRMEM 2
#endif

#if !defined(LUA_ERRRUN)
#define LUA_ERRRUN 1
#endif

// LuaDebugClient 实现 - 主要接收调试命令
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

// LuaEditor 实现
LuaEditor::LuaEditor(QWidget *parent) : QPlainTextEdit(parent) {
    QFont font = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    setFont(font);
    setTabStopDistance(40);

    // 创建行号区域
    lineNumberArea = new LineNumberArea(this);

    // 连接信号和槽
    connect(this, &LuaEditor::blockCountChanged, this, &LuaEditor::updateLineNumberAreaWidth);
    connect(this, &LuaEditor::updateRequest, this, &LuaEditor::updateLineNumberArea);
    connect(this, &LuaEditor::cursorPositionChanged, this, &LuaEditor::highlightCurrentLine);

    // 初始设置
    updateLineNumberAreaWidth(0);
    highlightCurrentLine();
}

int LuaEditor::lineNumberAreaWidth() {
    int digits = 1;
    int max = qMax(1, blockCount());
    while (max >= 10) {
        max /= 10;
        ++digits;
    }

    int space = 3 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    return space;
}

void LuaEditor::updateLineNumberAreaWidth(int /* newBlockCount */) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void LuaEditor::updateLineNumberArea(const QRect &rect, int dy) {
    if (dy)
        lineNumberArea->scroll(0, dy);
    else
        lineNumberArea->update(0, rect.y(), lineNumberArea->width(), rect.height());

    if (rect.contains(viewport()->rect()))
        updateLineNumberAreaWidth(0);
}

void LuaEditor::resizeEvent(QResizeEvent *event) {
    QPlainTextEdit::resizeEvent(event);

    QRect cr = contentsRect();
    lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void LuaEditor::highlightCurrentLine() {
    QList<QTextEdit::ExtraSelection> extraSelections;

    if (!isReadOnly()) {
        QTextEdit::ExtraSelection selection;

        QColor lineColor = QColor(Qt::yellow).lighter(160);
        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        extraSelections.append(selection);
    }

    setExtraSelections(extraSelections);
}

void LuaEditor::lineNumberAreaPaintEvent(QPaintEvent *event) {
    QPainter painter(lineNumberArea);
    painter.fillRect(event->rect(), QColor(240, 240, 240));  // 浅灰色背景

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = (int)blockBoundingGeometry(block).translated(contentOffset()).top();
    int bottom = top + (int)blockBoundingRect(block).height();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QString number = QString::number(blockNumber + 1);

            // 检查是否有断点
            if (breakpoints.contains(blockNumber + 1)) {
                // 绘制断点背景
                painter.fillRect(0, top, lineNumberArea->width(), fontMetrics().height(), QColor(255, 200, 200));
                painter.setPen(Qt::red);

                // 绘制断点圆点
                painter.setBrush(Qt::red);
                painter.drawEllipse(2, top + (fontMetrics().height() - 8) / 2, 8, 8);
            } else {
                painter.setPen(Qt::darkGray);
            }

            painter.drawText(0, top, lineNumberArea->width() - 5, fontMetrics().height(),
                            Qt::AlignRight, number);
        }

        block = block.next();
        top = bottom;
        bottom = top + (int)blockBoundingRect(block).height();
        ++blockNumber;
    }
}

void LuaEditor::setBreakpoint(int line) {
    breakpoints.insert(line);
    viewport()->update();
    lineNumberArea->update();  // 更新行号区域
}

void LuaEditor::removeBreakpoint(int line) {
    breakpoints.remove(line);
    viewport()->update();
    lineNumberArea->update();  // 更新行号区域
}

void LuaEditor::clearBreakpoints() {
    breakpoints.clear();
    viewport()->update();
    lineNumberArea->update();  // 更新行号区域
}

bool LuaEditor::hasBreakpoint(int line) const {
    return breakpoints.contains(line);
}

void LuaEditor::paintEvent(QPaintEvent *e) {
    QPlainTextEdit::paintEvent(e);

    QPainter painter(viewport());
    QFontMetrics fm(font());
    int lineHeight = fm.height();

    // 获取视口区域
    QRect viewportRect = viewport()->rect();

    // 遍历所有文本块
    QTextBlock block = document()->firstBlock();
    while (block.isValid()) {
        int blockNumber = block.blockNumber();

        // 如果这个块有断点
        if (breakpoints.contains(blockNumber + 1)) {
            // 获取块的光标位置
            QTextCursor cursor(block);
            QRect cursorRect = this->cursorRect(cursor);

            // 检查是否在视口内
            if (cursorRect.intersects(viewportRect)) {
                // 绘制红色断点圆
                painter.setBrush(Qt::red);
                painter.setPen(Qt::red);
                painter.drawEllipse(5, cursorRect.y() + (lineHeight - 10) / 2, 10, 10);
            }
        }

        block = block.next();
    }
}

// TabData 实现
TabData::TabData(QObject *parent)
    : QObject(parent), editor(nullptr), output(nullptr), luaThread(nullptr),
      debugServer(nullptr), isRunning(false), isDebugging(false),
      statusLabel(nullptr), tabIndex(-1), debugPort(0) {}

TabData::~TabData() {
    if (luaThread && luaThread->isRunning()) {
        luaThread->stop();
        luaThread->wait();
        delete luaThread;
    }

    if (debugServer) {
        debugServer->stopServer();
        delete debugServer;
    }
}

// LuaThread 实现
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

// DebugServer 实现
DebugServer::DebugServer(QObject *parent) : QTcpServer(parent) {}

bool DebugServer::startServer(quint16 port) {
    if (!listen(QHostAddress::LocalHost, port)) {
        qDebug() << "Debug server failed to start:" << errorString();
        return false;
    }

    qDebug() << "Debug server started on port" << serverPort();
    return true;
}

void DebugServer::stopServer() {
    close();
    for (QTcpSocket *socket : clientTabMap.keys()) {
        socket->disconnectFromHost();
    }
    clientTabMap.clear();
    tabClientMap.clear();
}

void DebugServer::incomingConnection(qintptr socketDescriptor) {
    QTcpSocket *socket = new QTcpSocket(this);
    socket->setSocketDescriptor(socketDescriptor);

    connect(socket, &QTcpSocket::readyRead, this, &DebugServer::onReadyRead);
    connect(socket, &QTcpSocket::disconnected, this, &DebugServer::onDisconnected);

    // 初始时不关联标签页，等待客户端发送关联信息
    clientTabMap[socket] = -1;
}

void DebugServer::onReadyRead() {
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    qDebug() << "=== onReadyRead from socket ===";
    qDebug() << "Socket state:" << socket->state();
    qDebug() << "Client tab mapping:" << clientTabMap[socket];

    while (socket->canReadLine()) {
        QByteArray line = socket->readLine().trimmed();

//        qDebug() << "Raw message received:" << line;

        // 处理简单的文本协议
        QString message = QString::fromUtf8(line);
        QStringList parts = message.split('|');

        if (parts.isEmpty()) {
            qDebug() << "Empty message received";
            continue;
        }

        QString messageType = parts[0];

        if (messageType == "CONNECT") {
            // 处理连接消息
            if (parts.size() >= 2) {
                bool ok;
                int tabIndex = parts[1].toInt(&ok);
                if (ok && tabIndex >= 0) {
                    clientTabMap[socket] = tabIndex;
                    tabClientMap[tabIndex] = socket;
                    emit clientConnected(tabIndex);

                    qDebug() << "Client CONNECTED for tab" << tabIndex;
                    qDebug() << "Updated clientTabMap:" << clientTabMap;
                    qDebug() << "Updated tabClientMap:" << tabClientMap;

                    // 发送确认消息
                    QString response = QString("CONNECTED|%1\n").arg(tabIndex);
                    socket->write(response.toUtf8());
                    socket->flush();
                }
            }
        }
        else if (messageType == "LINE") {
            // 处理调试行消息
            if (parts.size() >= 4) {
                bool ok1, ok2;
                int tabIndex = parts[1].toInt(&ok1);
                int lineNumber = parts[2].toInt(&ok2);
                QString source = parts[3];

                if (ok1 && ok2 && tabIndex >= 0) {
                    // 创建调试事件
                    QVariantMap eventData;
                    eventData["line"] = lineNumber;
                    eventData["source"] = source;

                    emit debugEventReceived(tabIndex, "line", eventData);

                    qDebug() << "Debug event - Tab:" << tabIndex << "Line:" << lineNumber;
                }
            }
        }
        else {
            qDebug() << "Unknown message type:" << messageType;
        }
    }
}

void DebugServer::onDisconnected() {
    QTcpSocket *socket = qobject_cast<QTcpSocket*>(sender());
    if (!socket) return;

    int tabIndex = clientTabMap.value(socket, -1);
    if (tabIndex >= 0) {
        tabClientMap.remove(tabIndex);
        emit clientDisconnected(tabIndex);
    }

    clientTabMap.remove(socket);
    socket->deleteLater();
}

// 在DebugServer类中添加发送调试命令的方法
void DebugServer::sendDebugCommand(int tabIndex, const QString &command, const QVariant &data)
{
    qDebug() << "=== DebugServer::sendDebugCommand ===";
    qDebug() << "Looking for client for tab:" << tabIndex;
    qDebug() << "All tab mappings:" << tabClientMap;

    if (tabClientMap.contains(tabIndex)) {
        QTcpSocket *socket = tabClientMap[tabIndex];
        qDebug() << "Found socket for tab" << tabIndex << "socket:" << socket;

        if (socket && socket->state() == QAbstractSocket::ConnectedState) {
            QString message;

            if (data.isValid()) {
                message = QString("%1|%2\n").arg(command).arg(data.toString());
            } else {
                message = QString("%1\n").arg(command);
            }

            qDebug() << "Sending to socket:" << message.trimmed();
            qint64 bytesWritten = socket->write(message.toUtf8());
            bool flushed = socket->flush();

            qDebug() << "Write result - bytes:" << bytesWritten << "flushed:" << flushed;

        } else {
            qDebug() << "Socket not connected for tab" << tabIndex;
            if (socket) {
                qDebug() << "Socket state:" << socket->state();
            }
        }
    } else {
        qDebug() << "No client found for tab" << tabIndex;
        qDebug() << "Available clients:" << tabClientMap.keys();
    }

    qDebug() << "=== DebugServer::sendDebugCommand finished ===";
}

// LuaRunner 实现
void LuaRunner::setupUI(){
    setWindowTitle("Lua解释器 - 调试版");
    setGeometry(100, 100, 1000, 700);

    QWidget *centralWidget = new QWidget();
    setCentralWidget(centralWidget);

    QVBoxLayout *mainLayout = new QVBoxLayout(centralWidget);

    tabWidget = new QTabWidget();
    tabWidget->setTabsClosable(true);
    mainLayout->addWidget(tabWidget);

    QWidget *plusTab = new QWidget();
    tabWidget->addTab(plusTab, "+");

    // 设置调试UI
    setupDebugUI();

    createMenus();
    statusBar()->showMessage("就绪");
}

void LuaRunner::setupDebugUI() {
    // 创建调试工具栏
    debugToolbar = new QToolBar("调试", this);
    addToolBar(Qt::TopToolBarArea, debugToolbar);

    debugContinueAction = new QAction("继续", this);
    debugStepIntoAction = new QAction("步入", this);
    debugStepOverAction = new QAction("步过", this);
    debugStepOutAction = new QAction("步出", this);
    pauseAction = new QAction("暂停", this);
    QAction *toggleBreakpointAction = new QAction("切换断点", this);

    debugToolbar->addAction(debugContinueAction);
    debugToolbar->addAction(debugStepIntoAction);
    debugToolbar->addAction(debugStepOverAction);
    debugToolbar->addAction(debugStepOutAction);
    debugToolbar->addAction(pauseAction);
    debugToolbar->addAction(toggleBreakpointAction);

    runToLineEdit = new QLineEdit(this);
    runToLineEdit->setPlaceholderText("运行到行号");
    runToLineEdit->setMaximumWidth(100);
    debugToolbar->addWidget(runToLineEdit);

    QAction *runToLineAction = new QAction("运行到行", this);
    debugToolbar->addAction(runToLineAction);

    // 连接调试动作
    connect(debugContinueAction, &QAction::triggered, this, &LuaRunner::onDebugContinue);
    connect(debugStepIntoAction, &QAction::triggered, this, &LuaRunner::onDebugStepInto);
    connect(debugStepOverAction, &QAction::triggered, this, &LuaRunner::onDebugStepOver);
    connect(debugStepOutAction, &QAction::triggered, this, &LuaRunner::onDebugStepOut);
    connect(toggleBreakpointAction, &QAction::triggered, this, &LuaRunner::onToggleBreakpoint);
    connect(runToLineAction, &QAction::triggered, this, &LuaRunner::onDebugRunToLine);

    // 初始时禁用调试控件
    debugToolbar->setEnabled(false);
}

LuaRunner::LuaRunner(QWidget *parent)
    : QMainWindow(parent)
{
    setupUI();
    setupConnections();
    addNewTab();
}

LuaRunner::~LuaRunner()
{
    for (TabData *data : tabDataList) {
        delete data;
    }
    tabDataList.clear();
}

TabData* LuaRunner::getTabData(int index) {
    if (index >= 0 && index < tabDataList.size()) {
        return tabDataList[index];
    }
    return nullptr;
}

int LuaRunner::getCurrentTabIndex() const {
    int index = tabWidget->currentIndex();
    if (index == tabWidget->count() - 1) {
        // 当前是"+"标签
        return -1;
    }
    return index;
}

int LuaRunner::findFreeDebugPort() const {
    // 简单的端口查找实现，实际应用中可能需要更复杂的逻辑
    static int nextPort = 8180;
    return nextPort++;
}

void LuaRunner::addNewTab() {
    // 计算新标签页的端口号（从8172开始递增）
    int newPort = 8172 + tabDataList.size();

    // 确保端口未被占用，如果被占用则寻找下一个可用端口
    while (true) {
        bool portInUse = false;
        for (TabData* existingTab : tabDataList) {
            if (existingTab->debugPort == newPort) {
                portInUse = true;
                break;
            }
        }

        if (!portInUse) {
            // 检查端口是否真的可用
            QTcpServer testServer;
            if (!testServer.listen(QHostAddress::LocalHost, newPort)) {
                if (testServer.errorString().contains("already in use", Qt::CaseInsensitive)) {
                    newPort++; // 端口被系统占用，尝试下一个
                    continue;
                }
            }
            testServer.close();
            break;
        } else {
            newPort++; // 端口被其他标签页占用，尝试下一个
        }
    }

    QWidget *tab = new QWidget();
    QVBoxLayout *layout = new QVBoxLayout(tab);

    LuaEditor *editor = new LuaEditor();
    layout->addWidget(editor);

    QTextEdit *output = new QTextEdit();
    output->setReadOnly(true);
    output->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(output);

    QHBoxLayout *buttonLayout = new QHBoxLayout();
    QPushButton *runButton = new QPushButton("运行");
    QPushButton *debugButton = new QPushButton("调试");
    QPushButton *stopButton = new QPushButton("停止");
    QPushButton *pauseButton = new QPushButton("暂停");
    buttonLayout->addWidget(runButton);
    buttonLayout->addWidget(debugButton);
    buttonLayout->addWidget(stopButton);
    buttonLayout->addWidget(pauseButton);
    buttonLayout->addStretch();
    layout->addLayout(buttonLayout);

    QLabel *statusLabel = new QLabel("就绪");
    statusLabel->setAlignment(Qt::AlignRight);
    layout->addWidget(statusLabel);

    TabData *tabData = new TabData(this);
    tabData->editor = editor;
    tabData->output = output;
    tabData->statusLabel = statusLabel;
    tabData->isRunning = false;
    tabData->isDebugging = false;
    tabData->tabIndex = tabDataList.size();
    tabData->debugPort = newPort;

    // 为每个标签页创建独立的调试服务器
    tabData->debugServer = new DebugServer(tabData);
    if (!tabData->debugServer->startServer(newPort)) {
        qDebug() << "Failed to start debug server for tab" << tabData->tabIndex
                 << "on port" << newPort << ":" << tabData->debugServer->errorString();
        // 可以尝试其他端口或者继续使用非调试模式
        QMessageBox::warning(this, "警告",
            QString("无法为标签页 %1 启动调试服务器（端口%2）\n错误: %3\n将以非调试模式运行")
            .arg(tabData->tabIndex + 1)
            .arg(newPort)
            .arg(tabData->debugServer->errorString()));
    } else {
        qDebug() << "Debug server started for tab" << tabData->tabIndex
                 << "on port" << newPort;

        // 连接调试服务器信号
        connect(tabData->debugServer, &DebugServer::debugCommandReceived,
                this, [this, tabData](int tabIndex, const QString &command, const QVariant &data) {
                    handleDebugCommand(tabData->tabIndex, command, data);
                });
        connect(tabData->debugServer, &DebugServer::clientConnected,
                this, [this, tabData](int tabIndex) {
                    TabData *data = getTabData(tabData->tabIndex);
                    if (data) {
                        data->isDebugging = true;
                        statusBar()->showMessage(QString("标签页 %1 已连接调试器").arg(data->tabIndex + 1));
                        // 启用调试工具栏
                        if (getCurrentTabIndex() == data->tabIndex) {
                            debugToolbar->setEnabled(true);
                        }
                    }
                });
        connect(tabData->debugServer, &DebugServer::clientDisconnected,
                this, [this, tabData](int tabIndex) {
                    TabData *data = getTabData(tabData->tabIndex);
                    if (data) {
                        data->isDebugging = false;
                        statusBar()->showMessage(QString("标签页 %1 调试器已断开").arg(data->tabIndex + 1));
                        // 禁用调试工具栏
                        if (getCurrentTabIndex() == data->tabIndex) {
                            debugToolbar->setEnabled(false);
                        }
                    }
                });
        // 在创建调试服务器后添加
        connect(tabData->debugServer, &DebugServer::debugEventReceived,
                this, &LuaRunner::handleDebugEvent);
    }

    tabDataList.append(tabData);

    int index = tabWidget->insertTab(tabWidget->count() - 1, tab,
                                   QString("脚本 %1 (端口:%2)").arg(tabDataList.size()).arg(newPort));
    tabWidget->setCurrentIndex(index);

    // 连接按钮信号
    connect(runButton, &QPushButton::clicked, this, [this, tabData]() {
        runLuaCode(tabData->tabIndex, false);
    });

    connect(debugButton, &QPushButton::clicked, this, [this, tabData]() {
        onTabDebugClicked(tabData->tabIndex, true);
    });

    connect(stopButton, &QPushButton::clicked, this, [this, tabData]() {
        stopLuaCode(tabData->tabIndex);
    });

    connect(pauseButton, &QPushButton::clicked, this, [this, tabData]() {
        pauseLuaCode(tabData->tabIndex);
    });

    // 连接断点信号
    connect(editor, &LuaEditor::breakpointToggled, this, [this, tabData](int line) {
        onBreakpointToggled(line);
    });

    // 连接编辑器选择变化信号，更新调试工具栏状态
    connect(tabWidget, &QTabWidget::currentChanged, this, [this](int index) {
        if (index >= 0 && index < tabDataList.size()) {
            TabData *tabData = getTabData(index);
            if (tabData) {
                debugToolbar->setEnabled(tabData->isDebugging && tabData->isRunning);
            }
        } else {
            debugToolbar->setEnabled(false);
        }
    });

    qDebug() << "Added new tab" << tabData->tabIndex << "with debug port" << newPort;
}

void LuaRunner::updateCurrentLineHighlight(int tabIndex, int lineNumber, qint64 executionTime) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData || !tabData->editor) return;

    qDebug() << "=== updateCurrentLineHighlight ===";
    qDebug() << "Tab:" << tabIndex << "Line:" << lineNumber << "Running:" << (tabData ? tabData->isRunning : false);

    // 记录当前行号
    currentLineNumbers[tabIndex] = lineNumber;

    // 使用invokeMethod确保在UI线程执行
    QMetaObject::invokeMethod(this, [this, tabIndex, lineNumber]() {
        TabData *tabData = getTabData(tabIndex);
        if (!tabData || !tabData->editor) return;

        qDebug() << "Actually highlighting line" << lineNumber << "for tab" << tabIndex;

        // 计算编辑器中的行号(Lua行号从1开始,QTextBlock从0开始)
        int editorLine = lineNumber - 1;
        if (editorLine < 0) editorLine = 0;

        // 确保行号在有效范围内
        QTextDocument *doc = tabData->editor->document();
        if (editorLine >= doc->blockCount()) {
            editorLine = doc->blockCount() - 1;
        }

        // 定位到该行
        QTextCursor cursor(doc->findBlockByNumber(editorLine));
        tabData->editor->setTextCursor(cursor);
        tabData->editor->ensureCursorVisible();

        // 创建高亮
        QList<QTextEdit::ExtraSelection> extraSelections;
        QTextEdit::ExtraSelection selection;

        // 根据调试/运行模式选择不同颜色
        QColor lineColor = tabData->isDebugging ? QColor(255, 255, 200) : QColor(200, 255, 200);
        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = cursor;
        selection.cursor.clearSelection();
        extraSelections.append(selection);

        tabData->editor->setExtraSelections(extraSelections);

        // 强制重绘
        tabData->editor->repaint();

        qDebug() << "Line highlight applied for line" << lineNumber;

    }, Qt::QueuedConnection);

    // 更新状态栏
    QString mode = tabData->isDebugging ? "调试" : "运行";
    QString timeInfo = (executionTime > 0) ? QString(" (%1ms)").arg(executionTime) : "";
    statusBar()->showMessage(QString("标签页 %1 %2 - 第 %3 行%4")
                            .arg(tabIndex + 1)
                            .arg(mode)
                            .arg(lineNumber)
                            .arg(timeInfo));

    // **关键修改:不要在这里启用调试工具栏!**
    // 注释掉或删除以下代码:
    /*
    if (tabData->isDebugging && getCurrentTabIndex() == tabIndex) {
        debugToolbar->setEnabled(true);
    }
    */

    // **只有在程序真正暂停时才启用工具栏,这应该在 handleDebugEvent 中处理**
}

// 添加简单的高亮方法
void LuaRunner::highlightLine(int tabIndex, int lineNumber) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData || !tabData->editor) return;

    // 记录当前行号
    currentLineNumbers[tabIndex] = lineNumber;

    QMetaObject::invokeMethod(this, [this, tabIndex, lineNumber]() {
        TabData *tabData = getTabData(tabIndex);
        if (!tabData || !tabData->editor) return;

        // 准确计算行号
        int editorLine = lineNumber - 1;
        if (editorLine < 0) editorLine = 0;
        if (editorLine >= tabData->editor->document()->blockCount()) {
            editorLine = tabData->editor->document()->blockCount() - 1;
        }

        // 定位光标
        QTextCursor cursor(tabData->editor->document()->findBlockByNumber(editorLine));
        tabData->editor->setTextCursor(cursor);
        tabData->editor->ensureCursorVisible();

        // 添加高亮
        QList<QTextEdit::ExtraSelection> extraSelections;
        QTextEdit::ExtraSelection selection;

        QColor lineColor = tabData->isDebugging ? QColor(255, 255, 200) : QColor(200, 255, 200);
        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = cursor;
        selection.cursor.clearSelection();
        extraSelections.append(selection);

        tabData->editor->setExtraSelections(extraSelections);

    }, Qt::QueuedConnection);
}

void LuaRunner::runLuaCode(int tabIndex, bool debugMode) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData) return;

    // **关键修改:如果程序已在运行且暂停中,则继续执行而不是重新启动**
    if (tabData->isRunning && tabData->luaThread && tabData->luaThread->isRunning()) {
        qDebug() << "=== Program is paused, resuming execution ===";

        // 清除编辑器的高亮显示
        if (tabData->editor) {
            QList<QTextEdit::ExtraSelection> emptySelections;
            tabData->editor->setExtraSelections(emptySelections);
        }

        // 继续执行
        tabData->luaThread->continueExecution();

        // 禁用调试工具栏
        if (getCurrentTabIndex() == tabIndex) {
            debugToolbar->setEnabled(false);
        }

        statusBar()->showMessage(QString("标签页 %1 继续执行").arg(tabIndex + 1));
        return;  // 直接返回,不重新启动
    }

    // 如果程序已经在运行(未暂停),不允许重复启动
    if (tabData->isRunning) {
        qDebug() << "Program already running, ignoring request";
        return;
    }

    QString code = tabData->editor->toPlainText();
    if (code.isEmpty()) {
        tabData->output->setPlainText("错误: 代码为空!");
        return;
    }

    tabData->output->clear();
    tabData->statusLabel->setText(debugMode ? "调试中..." : "运行中...");
    tabData->isRunning = true;
    tabData->isDebugging = debugMode;

    int debugPort = debugMode ? tabData->debugPort : 0;
    tabData->luaThread = new LuaThread(code, tabIndex, debugPort);

    // 连接所有信号 - 使用Qt::QueuedConnection确保线程安全
    connect(tabData->luaThread, &LuaThread::debugClientConnected,
            this, [this, tabIndex](bool connected) {
        TabData *tabData = getTabData(tabIndex);
        if (tabData && connected) {
            tabData->isDebugging = true;
            if (getCurrentTabIndex() == tabIndex) {
                debugToolbar->setEnabled(true);
            }
            statusBar()->showMessage(QString("标签页 %1 调试客户端已连接").arg(tabIndex + 1));
        }
    }, Qt::QueuedConnection);

    connect(tabData->luaThread, &LuaThread::finished,
            this, &LuaRunner::handleThreadFinished, Qt::QueuedConnection);
    connect(tabData->luaThread, &LuaThread::errorOccurred,
            this, &LuaRunner::handleThreadError, Qt::QueuedConnection);
    connect(tabData->luaThread, &LuaThread::debugEvent,
            this, &LuaRunner::handleDebugEvent, Qt::QueuedConnection);
    connect(tabData->luaThread, &LuaThread::currentLineChanged,
            this, &LuaRunner::updateCurrentLineHighlight, Qt::QueuedConnection);

    // 连接调试会话结束信号
    connect(tabData->luaThread, &LuaThread::debugSessionEnded,
            this, &LuaRunner::onDebugSessionEnded, Qt::QueuedConnection);

    connect(tabData->luaThread, &LuaThread::finished,
            tabData->luaThread, &QObject::deleteLater);
    connect(tabData->luaThread, &LuaThread::errorOccurred,
            tabData->luaThread, &QObject::deleteLater);

    tabData->luaThread->start();

    QString mode = debugMode ? "调试" : "运行";
    statusBar()->showMessage(QString("标签页 %1 的脚本正在%2...")
                            .arg(tabIndex + 1).arg(mode));

    debugToolbar->setEnabled(debugMode);
}

// 新的槽函数处理线程完成
void LuaRunner::handleThreadFinished(int tabIndex, const QString &result) {
    qDebug() << "Thread finished for tab" << tabIndex << "with result:" << result;
    onLuaFinished(tabIndex, result, true);
}

void LuaRunner::handleThreadError(int tabIndex, const QString &error) {
    qDebug() << "Thread error for tab" << tabIndex << "with error:" << error;
    onLuaFinished(tabIndex, error, false);
}

void LuaRunner::onLuaFinished(int tabIndex, const QString &result, bool success) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData) return;

    // 清除当前行号记录
    currentLineNumbers.remove(tabIndex);

    tabData->isRunning = false;
    tabData->isDebugging = false;

    // 清除高亮显示
    if (tabData->editor) {
        QList<QTextEdit::ExtraSelection> emptySelections;
        tabData->editor->setExtraSelections(emptySelections);
    }

    if (result == "执行已停止") {
        tabData->statusLabel->setText("已停止");
        tabData->output->setPlainText("执行已被用户停止");
        statusBar()->showMessage(QString("标签页 %1 已停止").arg(tabIndex + 1));
    } else if (success) {
        tabData->statusLabel->setText("执行成功");
        tabData->output->setPlainText(result);
        statusBar()->showMessage(QString("标签页 %1 执行完成").arg(tabIndex + 1));
    } else {
        tabData->statusLabel->setText("执行失败");
        tabData->output->setPlainText("错误: " + result);
        statusBar()->showMessage(QString("标签页 %1 执行失败").arg(tabIndex + 1));
    }

    // 禁用调试工具栏
    if (getCurrentTabIndex() == tabIndex) {
        debugToolbar->setEnabled(false);
    }
}

void LuaRunner::clearDisplayQueue(int tabIndex, bool showLastLine) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData || !tabData->editor) return;

    // 简化：只需要清除高亮
    if (tabData->editor) {
        QList<QTextEdit::ExtraSelection> emptySelections;
        tabData->editor->setExtraSelections(emptySelections);
    }

    // 如果需要显示最后一条行号，且当前有记录的行号
    if (showLastLine && currentLineNumbers.contains(tabIndex)) {
        int lastLine = currentLineNumbers[tabIndex];
        statusBar()->showMessage(QString("标签页 %1 已停止在第 %2 行").arg(tabIndex + 1).arg(lastLine));
        qDebug() << "Stopped at line:" << lastLine;
    }
}

void LuaRunner::stopLuaCode(int tabIndex) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData || !tabData->isRunning) return;

    if (tabData->luaThread) {
        qDebug() << "请求停止标签页" << tabIndex << "的Lua执行";

        // 如果处于调试暂停状态,先恢复执行
        if (tabData->isDebugging && tabData->luaThread->isPaused()) {
            tabData->luaThread->resumeExecution();
        }

        tabData->luaThread->stop();
        tabData->statusLabel->setText("停止中...");
        statusBar()->showMessage("正在停止脚本...");

        // 等待线程结束(设置超时时间)
        if (!tabData->luaThread->wait(1000)) {
            // 如果线程没有在1秒内结束,强制终止
            tabData->luaThread->terminate();
            tabData->luaThread->wait();
        }

        // **关键:清理状态,准备下次重新运行**
        tabData->isRunning = false;
        tabData->isDebugging = false;
        tabData->statusLabel->setText("已停止");
        tabData->output->append("执行已被用户停止");

        // 清除高亮显示
        if (tabData->editor) {
            QList<QTextEdit::ExtraSelection> emptySelections;
            tabData->editor->setExtraSelections(emptySelections);
        }

        // 禁用调试工具栏
        if (getCurrentTabIndex() == tabIndex) {
            debugToolbar->setEnabled(false);
        }

        statusBar()->showMessage(QString("标签页 %1 已停止").arg(tabIndex + 1));

        qDebug() << "Lua thread stopped and cleaned up";
    }
}

void LuaRunner::pauseLuaCode(int tabIndex) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData || !tabData->isRunning) {
        qDebug() << "Cannot pause: tab not running";
        return;
    }

    if (!tabData->luaThread) {
        qDebug() << "Cannot pause: no lua thread";
        return;
    }

    qDebug() << "=== Pausing Lua execution for tab" << tabIndex << "===";
    qDebug() << "IsDebugging:" << tabData->isDebugging;

    if (tabData->isDebugging) {
        // 调试模式:设置暂停标志,在下一个hook点暂停
        qDebug() << "Debug mode: setting pause flag";
        tabData->luaThread->pauseExecution();

        statusBar()->showMessage(QString("标签页 %1 请求暂停(调试模式)").arg(tabIndex + 1));
    } else {
        // 运行模式:需要启用调试钩子才能暂停
        qDebug() << "Run mode: enabling debug hook for pause";

        if (tabData->luaThread->isRunning()) {
            // **关键:先将模式切换到调试模式,然后设置暂停**
            tabData->isDebugging = true;

            // 设置暂停标志
            tabData->luaThread->pauseExecution();

            statusBar()->showMessage(QString("标签页 %1 请求暂停(运行模式)").arg(tabIndex + 1));
        }
    }
}

void LuaRunner::closeTab(int index) {
    if (index != tabWidget->count() - 1 && index < tabDataList.size()) {
        TabData *tabData = tabDataList[index];
        if (tabData) {
            // 清除当前行号记录
            int tabIndex = tabData->tabIndex;
            currentLineNumbers.remove(tabIndex);

            // 停止 Lua 线程
            if (tabData->luaThread && tabData->luaThread->isRunning()) {
                tabData->luaThread->stop();
                tabData->luaThread->wait();
            }

            // 关闭调试服务器
            if (tabData->debugServer) {
                tabData->debugServer->stopServer();
            }

            delete tabDataList.takeAt(index);

            QWidget *widget = tabWidget->widget(index);
            tabWidget->removeTab(index);
            delete widget;

            // 更新剩余标签页的索引和端口显示
            for (int i = 0; i < tabDataList.size(); i++) {
                if (tabDataList[i]) {
                    tabDataList[i]->tabIndex = i;
                    // 更新标签页文本显示端口
                    tabWidget->setTabText(i, QString("脚本 %1 (端口:%2)")
                                          .arg(i + 1).arg(8172 + i));
                }
            }
        }
    }
}

void LuaRunner::onTabChanged(int index) {
    if (index == tabWidget->count() - 1) {
        addNewTab();
    } else {
        // 更新调试工具栏状态
        TabData *tabData = getTabData(index);
        if (tabData) {
            bool shouldEnable = tabData->isDebugging && tabData->isRunning;
            debugToolbar->setEnabled(shouldEnable);

            if (shouldEnable) {
                statusBar()->showMessage(QString("标签页 %1 调试中 - 第 %2 行暂停")
                                        .arg(index + 1)
                                        .arg(tabData->editor->textCursor().blockNumber() + 1));
            }
        } else {
            debugToolbar->setEnabled(false);
        }
    }
}

void LuaRunner::createMenus() {
    QMenu *fileMenu = menuBar()->addMenu("文件");

    QAction *newAction = new QAction("新建", this);
    newAction->setShortcut(QKeySequence::New);
    connect(newAction, &QAction::triggered, this, &LuaRunner::addNewTab);
    fileMenu->addAction(newAction);

    QAction *openAction = new QAction("打开", this);
    openAction->setShortcut(QKeySequence::Open);
    connect(openAction, &QAction::triggered, this, &LuaRunner::openFile);
    fileMenu->addAction(openAction);

    QAction *saveAction = new QAction("保存", this);
    saveAction->setShortcut(QKeySequence::Save);
    connect(saveAction, &QAction::triggered, this, &LuaRunner::saveFile);
    fileMenu->addAction(saveAction);

    fileMenu->addSeparator();

    QAction *exitAction = new QAction("退出", this);
    exitAction->setShortcut(QKeySequence::Quit);
    connect(exitAction, &QAction::triggered, this, &QMainWindow::close);
    fileMenu->addAction(exitAction);

    QMenu *runMenu = menuBar()->addMenu("运行");

    QAction *runAction = new QAction("运行当前脚本", this);
    runAction->setShortcut(Qt::Key_F5);
    connect(runAction, &QAction::triggered, this, &LuaRunner::runCurrentScript);
    runMenu->addAction(runAction);

    QAction *debugAction = new QAction("调试当前脚本", this);
    debugAction->setShortcut(Qt::Key_F6);
    connect(debugAction, &QAction::triggered, this, [this]() {
        int currentIndex = getCurrentTabIndex();
        if (currentIndex >= 0) {
            runLuaCode(currentIndex, true);
        }
    });
    runMenu->addAction(debugAction);
}

void LuaRunner::setupConnections() {
    connect(tabWidget, &QTabWidget::tabCloseRequested, this, &LuaRunner::closeTab);
    connect(tabWidget, &QTabWidget::currentChanged, this, &LuaRunner::onTabChanged);
}

void LuaRunner::openFile() {
    QString fileName = QFileDialog::getOpenFileName(this, "打开Lua脚本", "", "Lua文件 (*.lua);;所有文件 (*)");
    if (!fileName.isEmpty()) {
        QFile file(fileName);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&file);
            QString content = in.readAll();
            file.close();

            addNewTab();
            int currentIndex = tabWidget->currentIndex();
            TabData *tabData = getTabData(currentIndex);
            if (tabData && tabData->editor) {
                tabData->editor->setPlainText(content);
                tabWidget->setTabText(currentIndex, QFileInfo(fileName).fileName());
            }
        }
    }
}

void LuaRunner::saveFile() {
    int currentIndex = tabWidget->currentIndex();
    if (currentIndex < 0 || currentIndex >= tabDataList.size()) return;

    TabData *tabData = getTabData(currentIndex);
    if (!tabData || !tabData->editor) return;

    QString fileName = QFileDialog::getSaveFileName(this, "保存Lua脚本", "", "Lua文件 (*.lua);;所有文件 (*)");
    if (!fileName.isEmpty()) {
        QFile file(fileName);
        if (file.open(QIODevice::WriteOnly | QIODevice::Text)) {
            QTextStream out(&file);
            out << tabData->editor->toPlainText();
            file.close();

            tabWidget->setTabText(currentIndex, QFileInfo(fileName).fileName());
            statusBar()->showMessage("文件已保存: " + fileName);
        }
    }
}

void LuaRunner::runCurrentScript() {
    int currentIndex = getCurrentTabIndex();
    if (currentIndex >= 0) {
        runLuaCode(currentIndex,false);
    }
}

// 调试事件处理
void LuaRunner::handleDebugEvent(int tabIndex, const QString &eventType, const QVariantMap &data) {
    TabData *tabData = getTabData(tabIndex);
    if (!tabData) return;

    if (eventType == "line") {
        int line = data["line"].toInt();
        QString source = data["source"].toString();

        qDebug() << "Debug event - Tab:" << tabIndex << "Line:" << line;

        // 运行模式或调试模式下都处理
        if (tabData->isRunning) {
            // 直接高亮显示当前行
            highlightLine(tabIndex, line);

            statusBar()->showMessage(QString("标签页 %1 暂停在第 %2 行").arg(tabIndex + 1).arg(line));

            // **关键:暂停时启用调试工具栏**
            if (getCurrentTabIndex() == tabIndex) {
                // 如果原来不是调试模式,现在需要启用调试功能
                if (!tabData->isDebugging) {
                    tabData->isDebugging = true;
                }
                debugToolbar->setEnabled(true);
                qDebug() << "Debug toolbar enabled at pause";
            }
        }
    } else if (eventType == "breakpoint") {
        // 处理断点事件
        int line = data["line"].toInt();
        bool enabled = data["enabled"].toBool();

        if (tabData->editor) {
            if (enabled) {
                tabData->editor->setBreakpoint(line);
            } else {
                tabData->editor->removeBreakpoint(line);
            }
        }

        statusBar()->showMessage(QString("标签页 %1 %2第 %3 行断点")
                                .arg(tabIndex + 1)
                                .arg(enabled ? "设置" : "删除")
                                .arg(line));
    } else if (eventType == "error") {
        // 处理错误事件
        QString error = data["error"].toString();
        tabData->output->setPlainText("调试错误: " + error);
        statusBar()->showMessage(QString("标签页 %1 调试错误").arg(tabIndex + 1));

        // 停止调试
        if (tabData->luaThread) {
            tabData->luaThread->resumeExecution();
        }
    }
}

// 调试命令处理
void LuaRunner::handleDebugCommand(int tabIndex, const QString &command, const QVariant &data) {
    // 这里处理从调试服务器接收到的命令
    // 实际应用中可能需要根据命令更新UI状态
    qDebug() << "Debug command received for tab" << tabIndex << ":" << command << data;
}

void LuaRunner::checkDebugStatus() {
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    TabData *tabData = getTabData(tabIndex);
    if (tabData) {
        qDebug() << "=== Debug Status Check ===";
        qDebug() << "Tab:" << tabIndex;
        qDebug() << "isRunning:" << tabData->isRunning;
        qDebug() << "isDebugging:" << tabData->isDebugging;
        qDebug() << "luaThread:" << tabData->luaThread;
        qDebug() << "luaThread running:" << (tabData->luaThread ? tabData->luaThread->isRunning() : false);
        qDebug() << "Current line:" << currentLineNumbers.value(tabIndex, -1);
        qDebug() << "=== End Debug Status Check ===";
    }
}

// 调试控制槽函数
void LuaRunner::onDebugContinue()
{
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    TabData *tabData = getTabData(tabIndex);
    if (tabData && tabData->isDebugging && tabData->isRunning) {
        qDebug() << "=== onDebugContinue for tab" << tabIndex << "===";

        // **关键:立即禁用调试工具栏**
        debugToolbar->setEnabled(false);
        qDebug() << "Debug toolbar disabled";

        if (tabData->luaThread && tabData->luaThread->isRunning()) {
            qDebug() << "Calling continueExecution directly on LuaThread";

            // 清除编辑器的高亮显示
            if (tabData->editor) {
                QList<QTextEdit::ExtraSelection> emptySelections;
                tabData->editor->setExtraSelections(emptySelections);
            }

            tabData->luaThread->continueExecution();

            statusBar()->showMessage(QString("标签页 %1 继续执行").arg(tabIndex + 1));
        }
    }
}

// 添加一个专门的方法来处理调试会话结束
void LuaRunner::onDebugSessionEnded(int tabIndex)
{
    TabData *tabData = getTabData(tabIndex);
    if (tabData) {
        qDebug() << "Debug session ended for tab" << tabIndex;

        // 清除高亮显示
        if (tabData->editor) {
            QList<QTextEdit::ExtraSelection> emptySelections;
            tabData->editor->setExtraSelections(emptySelections);
        }

        // 禁用调试工具栏
        if (getCurrentTabIndex() == tabIndex) {
            debugToolbar->setEnabled(false);
        }

        statusBar()->showMessage(QString("标签页 %1 调试结束").arg(tabIndex + 1));
    }
}

void LuaRunner::onDebugStepInto()
{
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    TabData *tabData = getTabData(tabIndex);
    if (tabData && tabData->isDebugging) {
        qDebug() << "=== onDebugStepInto for tab" << tabIndex << "===";

        // **立即禁用调试工具栏**
        debugToolbar->setEnabled(false);
        qDebug() << "Debug toolbar disabled";

        if (tabData->luaThread) {
            qDebug() << "Calling stepInto directly on LuaThread";
            tabData->luaThread->stepInto();
        }

        // 清除当前高亮显示
        if (tabData->editor) {
            QList<QTextEdit::ExtraSelection> emptySelections;
            tabData->editor->setExtraSelections(emptySelections);
        }

        statusBar()->showMessage(QString("标签页 %1 步入").arg(tabIndex + 1));
    }
}

void LuaRunner::onDebugStepOver() {
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    TabData *tabData = getTabData(tabIndex);
    if (tabData && tabData->isDebugging && tabData->isRunning) {
        qDebug() << "=== onDebugStepOver for tab" << tabIndex << "===";

        // 立即禁用调试工具栏
        debugToolbar->setEnabled(false);
        qDebug() << "Debug toolbar disabled";

        if (tabData->luaThread && tabData->luaThread->isRunning()) {
            qDebug() << "Calling stepOver directly on LuaThread";

            // 清除编辑器的高亮显示
            if (tabData->editor) {
                QList<QTextEdit::ExtraSelection> emptySelections;
                tabData->editor->setExtraSelections(emptySelections);
            }

            tabData->luaThread->stepOver();

            statusBar()->showMessage(QString("标签页 %1 步过").arg(tabIndex + 1));
        }
    }
}

void LuaRunner::onDebugStepOut() {
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    TabData *tabData = getTabData(tabIndex);
    if (tabData && tabData->isDebugging && tabData->isRunning) {
        qDebug() << "=== onDebugStepOut for tab" << tabIndex << "===";

        // 立即禁用调试工具栏
        debugToolbar->setEnabled(false);
        qDebug() << "Debug toolbar disabled";

        if (tabData->luaThread && tabData->luaThread->isRunning()) {
            qDebug() << "Calling stepOut directly on LuaThread";

            // 清除编辑器的高亮显示
            if (tabData->editor) {
                QList<QTextEdit::ExtraSelection> emptySelections;
                tabData->editor->setExtraSelections(emptySelections);
            }

            tabData->luaThread->stepOut();

            statusBar()->showMessage(QString("标签页 %1 步出").arg(tabIndex + 1));
        }
    }
}

void LuaRunner::onDebugRunToLine() {
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    bool ok;
    int line = runToLineEdit->text().toInt(&ok);
    if (!ok || line <= 0) {
        QMessageBox::warning(this, "警告", "请输入有效的行号");
        return;
    }

    TabData *tabData = getTabData(tabIndex);
    if (tabData && tabData->isDebugging && tabData->isRunning) {
        qDebug() << "=== onDebugRunToLine for tab" << tabIndex << "to line" << line << "===";

        // **关键:立即禁用调试工具栏**
        debugToolbar->setEnabled(false);
        qDebug() << "Debug toolbar disabled";

        if (tabData->luaThread && tabData->luaThread->isRunning()) {
            qDebug() << "Calling runToLine directly on LuaThread";

            // 清除编辑器的高亮显示
            if (tabData->editor) {
                QList<QTextEdit::ExtraSelection> emptySelections;
                tabData->editor->setExtraSelections(emptySelections);
            }

            tabData->luaThread->runToLine(line);

            statusBar()->showMessage(QString("标签页 %1 运行到第 %2 行").arg(tabIndex + 1).arg(line));
        }
    }
}

void LuaRunner::onToggleBreakpoint() {
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    TabData *tabData = getTabData(tabIndex);
    if (!tabData || !tabData->editor) return;

    // 获取当前行号
    QTextCursor cursor = tabData->editor->textCursor();
    int line = cursor.blockNumber() + 1;

    // 切换断点
    if (tabData->editor->hasBreakpoint(line)) {
        tabData->editor->removeBreakpoint(line);
        // 确保 LuaThread 中的断点也被移除
        if (tabData->luaThread) {
            tabData->luaThread->removeBreakpoint(line);
        }
        statusBar()->showMessage(QString("标签页 %1 删除第 %2 行断点").arg(tabIndex + 1).arg(line));

        // 发送断点移除事件到调试客户端
        if (tabData->isDebugging && tabData->luaThread && tabData->luaThread->getDebugClient()) {
            tabData->luaThread->getDebugClient()->sendBreakpointEvent(line, false);
        }
    } else {
        tabData->editor->setBreakpoint(line);
        // 确保 LuaThread 中的断点也被设置
        if (tabData->luaThread) {
            tabData->luaThread->toggleBreakpoint(line);
        }
        statusBar()->showMessage(QString("标签页 %1 设置第 %2 行断点").arg(tabIndex + 1).arg(line));

        // 发送断点设置事件到调试客户端
        if (tabData->isDebugging && tabData->luaThread && tabData->luaThread->getDebugClient()) {
            tabData->luaThread->getDebugClient()->sendBreakpointEvent(line, true);
        }
    }
}

void LuaRunner::onBreakpointToggled(int line) {
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) return;

    TabData *tabData = getTabData(tabIndex);
    if (tabData && tabData->luaThread && tabData->isDebugging) {
        if (tabData->editor->hasBreakpoint(line)) {
            tabData->luaThread->toggleBreakpoint(line);
        } else {
            tabData->luaThread->removeBreakpoint(line);
        }
    }
}

void LuaRunner::onTabDebugClicked(int tabIndex, bool debugMode) {
    runLuaCode(tabIndex, debugMode);
}
