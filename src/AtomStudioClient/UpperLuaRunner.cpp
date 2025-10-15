// UpperLuaRunner.cpp
// 上位机主窗口实现 - 完整版本
// 版本: 1.0.0
// 日期: 2025-01-14

#include "UpperLuaRunner.h"
#include <QMessageBox>
#include <QInputDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QDir>
#include <QFile>
#include <QTextStream>
#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>

// ============================================================================
// 构造函数和析构函数
// ============================================================================

UpperLuaRunner::UpperLuaRunner(QWidget *parent)
    : LuaRunner(parent)
    , m_networkManager(new UpperNetworkManager(this))
    , m_isConnectedToLower(false)
    , m_originalDebugButton(nullptr)
{
    setWindowTitle("Lua调试器 - 上位机");

    // 初始化
    setupScriptDirectory();
    setupNetworkUI();
    setupDebugButton();
    setupEnhancedMenus();
    loadSettings();

    // 连接网络管理器信号
    connect(m_networkManager, &UpperNetworkManager::connected,
            this, &UpperLuaRunner::onNetworkConnected);
    connect(m_networkManager, &UpperNetworkManager::disconnected,
            this, &UpperLuaRunner::onNetworkDisconnected);
    connect(m_networkManager, &UpperNetworkManager::connectFailed,
            this, &UpperLuaRunner::onNetworkConnectFailed);
    connect(m_networkManager, &UpperNetworkManager::errorOccurred,
            this, &UpperLuaRunner::onNetworkError);

    // 连接协议响应信号
    connect(m_networkManager, &UpperNetworkManager::fileCompareResponse,
            this, &UpperLuaRunner::onFileCompareResponse);
    connect(m_networkManager, &UpperNetworkManager::debugStartResponse,
            this, &UpperLuaRunner::onDebugStartResponse);
    connect(m_networkManager, &UpperNetworkManager::scriptDownloadResponse,
            this, &UpperLuaRunner::onScriptDownloadResponse);
    connect(m_networkManager, &UpperNetworkManager::scriptUploadResponse,
            this, &UpperLuaRunner::onScriptUploadResponse);

    qDebug() << "UpperLuaRunner initialized successfully";
}

UpperLuaRunner::~UpperLuaRunner()
{
    saveSettings();
    if (m_networkManager) {
        m_networkManager->disconnect();
    }
    qDebug() << "UpperLuaRunner destroyed";
}

// ============================================================================
// 初始化和设置函数
// ============================================================================

void UpperLuaRunner::setupNetworkUI()
{
    // 创建网络连接组
    m_networkGroup = new QGroupBox("下位机连接设置", this);
    QHBoxLayout *networkLayout = new QHBoxLayout(m_networkGroup);

    // IP地址输入
    QLabel *ipLabel = new QLabel("下位机IP:", m_networkGroup);
    m_ipEdit = new QLineEdit("127.0.0.1", m_networkGroup);
    m_ipEdit->setPlaceholderText("例如: 192.168.137.100");
    m_ipEdit->setMaximumWidth(200);

    // 连接/断开按钮
    m_connectBtn = new QPushButton("连接", m_networkGroup);
    m_connectBtn->setMaximumWidth(80);
    m_disconnectBtn = new QPushButton("断开", m_networkGroup);
    m_disconnectBtn->setMaximumWidth(80);
    m_disconnectBtn->setEnabled(false);

    // 连接状态显示
    m_connectionStatus = new QLabel("未连接", m_networkGroup);
    m_connectionStatus->setStyleSheet("QLabel { color: red; font-weight: bold; padding: 5px; }");

    // 布局
    networkLayout->addWidget(ipLabel);
    networkLayout->addWidget(m_ipEdit);
    networkLayout->addWidget(m_connectBtn);
    networkLayout->addWidget(m_disconnectBtn);
    networkLayout->addWidget(m_connectionStatus);
    networkLayout->addStretch();

    // 将网络连接组添加到主窗口顶部
    QWidget *centralWidget = this->centralWidget();
    QVBoxLayout *mainLayout = qobject_cast<QVBoxLayout*>(centralWidget->layout());
    if (mainLayout) {
        mainLayout->insertWidget(0, m_networkGroup);
    }

    // 连接按钮信号
    connect(m_connectBtn, &QPushButton::clicked, this, &UpperLuaRunner::onConnectClicked);
    connect(m_disconnectBtn, &QPushButton::clicked, this, &UpperLuaRunner::onDisconnectClicked);

    qDebug() << "Network UI setup completed";
}

void UpperLuaRunner::setupScriptDirectory()
{
    QString appDir = QCoreApplication::applicationDirPath();
    m_serverLuaPath = appDir + "/server_lua";

    QDir dir(m_serverLuaPath);
    if (!dir.exists()) {
        if (dir.mkpath(m_serverLuaPath)) {
            qDebug() << "Created server_lua directory:" << m_serverLuaPath;
        } else {
            qWarning() << "Failed to create server_lua directory";
        }
    } else {
        qDebug() << "server_lua directory exists:" << m_serverLuaPath;
    }
}

void UpperLuaRunner::setupDebugButton()
{
    // 这个函数现在主要是为了日志记录
    // 实际的调试按钮重写通过 onTabDebugClicked 虚函数实现
    qDebug() << "Debug button setup completed (using virtual function)";
}

void UpperLuaRunner::setupEnhancedMenus()
{
    // 获取现有的文件菜单
    QMenuBar *menubar = this->menuBar();
    QList<QMenu*> menus = menubar->findChildren<QMenu*>();

    QMenu *fileMenu = nullptr;
    for (QMenu *menu : menus) {
        if (menu->title().contains("文件") || menu->title().contains("File")) {
            fileMenu = menu;
            break;
        }
    }

    if (fileMenu) {
        // 在打开和保存之间添加新的选项
        QList<QAction*> actions = fileMenu->actions();

        // 添加"另存为"
        QAction *saveAsAction = new QAction("另存为...", this);
        saveAsAction->setShortcut(QKeySequence::SaveAs);
        connect(saveAsAction, &QAction::triggered, this, &UpperLuaRunner::onSaveScriptAs);

        // 找到保存动作后插入
        for (int i = 0; i < actions.size(); i++) {
            if (actions[i]->text().contains("保存")) {
                if (i + 1 < actions.size()) {
                    fileMenu->insertAction(actions[i+1], saveAsAction);
                } else {
                    fileMenu->addAction(saveAsAction);
                }
                break;
            }
        }
    }

    // 添加设置菜单
    QMenu *settingsMenu = menubar->addMenu("设置");
    QAction *connSettingsAction = new QAction("连接设置...", this);
    connect(connSettingsAction, &QAction::triggered, this, &UpperLuaRunner::onConnectionSettings);
    settingsMenu->addAction(connSettingsAction);

    // 添加帮助菜单
    QMenu *helpMenu = menubar->addMenu("帮助");
    QAction *aboutAction = new QAction("关于...", this);
    connect(aboutAction, &QAction::triggered, this, &UpperLuaRunner::onAbout);
    helpMenu->addAction(aboutAction);

    qDebug() << "Enhanced menus setup completed";
}

void UpperLuaRunner::loadSettings()
{
    QSettings settings;

    // 加载IP地址
    QString lastIP = settings.value("network/lastIP", "127.0.0.1").toString();
    m_ipEdit->setText(lastIP);

    // 加载最后使用的目录
    m_lastUsedDirectory = settings.value("script/lastDirectory", m_serverLuaPath).toString();

    qDebug() << "Settings loaded - Last IP:" << lastIP;
}

void UpperLuaRunner::saveSettings()
{
    QSettings settings;

    // 保存IP地址
    settings.setValue("network/lastIP", m_ipEdit->text());

    // 保存最后使用的目录
    settings.setValue("script/lastDirectory", m_lastUsedDirectory);

    qDebug() << "Settings saved";
}

// ============================================================================
// 脚本管理函数
// ============================================================================

QString UpperLuaRunner::getScriptPath(const QString &scriptName)
{
    return m_serverLuaPath + "/" + scriptName;
}

QString UpperLuaRunner::getCurrentScriptName()
{
    int tabIndex = getCurrentTabIndex();
    if (tabIndex < 0) {
        return QString();
    }

    // 如果已经命名，使用现有名称
    if (!m_currentScriptName.isEmpty()) {
        return m_currentScriptName;
    }

    // 获取当前标签页的标题
    QString tabText = tabWidget->tabText(tabIndex);
    if (!tabText.isEmpty() && !tabText.startsWith("脚本")) {
        m_currentScriptName = tabText;
        return m_currentScriptName;
    }

    // 否则提示用户命名
    bool ok;
    QString name = QInputDialog::getText(this, "脚本命名",
                                        "请为当前脚本命名（包含.lua后缀）:",
                                        QLineEdit::Normal,
                                        "script.lua", &ok);
    if (ok && !name.isEmpty()) {
        if (!name.endsWith(".lua")) {
            name += ".lua";
        }
        m_currentScriptName = name;

        // 更新标签页标题
        tabWidget->setTabText(tabIndex, name);

        return name;
    }

    return QString();
}

void UpperLuaRunner::saveCurrentScript()
{
    QString scriptName = getCurrentScriptName();
    if (scriptName.isEmpty()) {
        qWarning() << "Script name is empty, cannot save";
        return;
    }

    int tabIndex = getCurrentTabIndex();
    TabData *tabData = getTabData(tabIndex);
    if (!tabData || !tabData->editor) {
        qWarning() << "Cannot get tab data or editor";
        return;
    }

    QString content = tabData->editor->toPlainText();
    QString filePath = getScriptPath(scriptName);

    QFile file(filePath);
    if (file.open(QIODevice::WriteOnly)) {
        QTextStream out(&file);
        #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            out.setEncoding(QStringConverter::Utf8);
        #else
            out.setCodec("UTF-8");
        #endif
        out << content;
        file.close();

        // 计算MD5
        m_currentScriptMD5 = ProtocolHelper::calculateMD5(content);

        statusBar()->showMessage("脚本已保存: " + scriptName);
        qDebug() << "Script saved:" << filePath << "MD5:" << m_currentScriptMD5;
    } else {
        QMessageBox::warning(this, "保存失败", "无法保存脚本文件: " + filePath);
        qWarning() << "Failed to save script:" << filePath;
    }
}

void UpperLuaRunner::loadScriptFromFile(const QString &scriptName)
{
    QString filePath = getScriptPath(scriptName);
    QFile file(filePath);

    if (file.open(QIODevice::ReadOnly)) {
        QByteArray utf8Data = file.readAll();
        file.close();

        // ⭐ 关键：从UTF-8字节转换为QString
        QString content = QString::fromUtf8(utf8Data);

        // 调试输出：检查QString是否正确
        qDebug() << "Loading script:" << scriptName;
        qDebug() << "File size:" << utf8Data.size() << "bytes";
        qDebug() << "Content length:" << content.length() << "characters";
        qDebug() << "First 100 chars:" << content.left(100);

        int tabIndex = getCurrentTabIndex();
        TabData *tabData = getTabData(tabIndex);
        if (tabData && tabData->editor) {
            tabData->editor->setPlainText(content);
            m_currentScriptName = scriptName;
            m_currentScriptMD5 = ProtocolHelper::calculateMD5(content);
            tabWidget->setTabText(tabIndex, scriptName);

            statusBar()->showMessage("脚本已加载: " + scriptName);
            qDebug() << "Script loaded:" << scriptName;
        }
    } else {
        QMessageBox::warning(this, "加载失败", "无法读取脚本文件: " + filePath);
        qWarning() << "Failed to load script:" << filePath;
    }
}

void UpperLuaRunner::connectToIP(const QString &ip)
{
    m_ipEdit->setText(ip);
    onConnectClicked();
}

// ============================================================================
// 网络连接槽函数
// ============================================================================

void UpperLuaRunner::onConnectClicked()
{
    QString ip = m_ipEdit->text().trimmed();
    if (ip.isEmpty()) {
        QMessageBox::warning(this, "错误", "请输入下位机IP地址");
        return;
    }

    m_connectBtn->setEnabled(false);
    m_connectionStatus->setText("连接中...");
    m_connectionStatus->setStyleSheet("QLabel { color: orange; font-weight: bold; padding: 5px; }");

    statusBar()->showMessage("正在连接到下位机 " + ip + "...");
    qDebug() << "Attempting to connect to" << ip;

    m_networkManager->connectToLower(ip);
}

void UpperLuaRunner::onDisconnectClicked()
{
    qDebug() << "User requested disconnect";
    m_networkManager->disconnect();
}

void UpperLuaRunner::onNetworkConnected()
{
    m_isConnectedToLower = true;

    m_connectBtn->setEnabled(false);
    m_disconnectBtn->setEnabled(true);
    m_ipEdit->setEnabled(false);
    m_connectionStatus->setText("已连接");
    m_connectionStatus->setStyleSheet("QLabel { color: green; font-weight: bold; padding: 5px; }");

    QString msg = "已成功连接到下位机 " + m_ipEdit->text();
    statusBar()->showMessage(msg);
    QMessageBox::information(this, "连接成功", msg);

    qDebug() << "Connected to lower machine successfully";
}

void UpperLuaRunner::onNetworkDisconnected()
{
    m_isConnectedToLower = false;

    m_connectBtn->setEnabled(true);
    m_disconnectBtn->setEnabled(false);
    m_ipEdit->setEnabled(true);
    m_connectionStatus->setText("未连接");
    m_connectionStatus->setStyleSheet("QLabel { color: red; font-weight: bold; padding: 5px; }");

    statusBar()->showMessage("与下位机断开连接");
    qDebug() << "Disconnected from lower machine";
}

void UpperLuaRunner::onNetworkConnectFailed(const QString &error)
{
    m_isConnectedToLower = false;

    m_connectBtn->setEnabled(true);
    m_connectionStatus->setText("连接失败");
    m_connectionStatus->setStyleSheet("QLabel { color: red; font-weight: bold; padding: 5px; }");

    QString msg = "无法连接到下位机:\n" + error +
                  "\n\n请检查:\n"
                  "1. 下位机是否已启动\n"
                  "2. IP地址是否正确\n"
                  "3. 网络连接是否正常\n"
                  "4. 端口8170是否被占用";

    QMessageBox::critical(this, "连接失败", msg);
    statusBar()->showMessage("连接失败");

    qWarning() << "Connection failed:" << error;
}

void UpperLuaRunner::onNetworkError(const QString &error)
{
    statusBar()->showMessage("网络错误: " + error);
    qWarning() << "Network error:" << error;
}

// ============================================================================
// 调试按钮处理（重写父类虚函数）
// ============================================================================

void UpperLuaRunner::onTabDebugClicked(int tabIndex, bool debugMode)
{
    Q_UNUSED(debugMode);  // 我们总是使用网络调试模式

    // 确保切换到正确的标签页
    if (getCurrentTabIndex() != tabIndex) {
        tabWidget->setCurrentIndex(tabIndex);
    }

    // 调用网络调试流程
    onDebugButtonClicked();
}

void UpperLuaRunner::onDebugButtonClicked()
{
    if (!m_isConnectedToLower) {
        QMessageBox::warning(this, "错误", "请先连接到下位机");
        return;
    }

    // 保存当前脚本
    saveCurrentScript();

    QString scriptName = getCurrentScriptName();
    if (scriptName.isEmpty()) {
        return;
    }

    int tabIndex = getCurrentTabIndex();
    TabData *tabData = getTabData(tabIndex);
    if (!tabData) {
        qWarning() << "Cannot get tab data";
        return;
    }

    QString content = tabData->editor->toPlainText();
    QString md5 = ProtocolHelper::calculateMD5(content);

    // 保存待处理脚本信息
    m_pendingScript.name = scriptName;
    m_pendingScript.content = content;
    m_pendingScript.md5 = md5;
    m_pendingScript.debugPort = tabData->debugPort;

    // 发送文件对比指令
    statusBar()->showMessage("正在对比脚本文件: " + scriptName);
    qDebug() << "Sending file compare command for" << scriptName << "MD5:" << md5;

    m_networkManager->sendFileCompareCommand(scriptName, md5);
}

// ============================================================================
// 协议响应处理
// ============================================================================

void UpperLuaRunner::onFileCompareResponse(const QString &scriptName, int compareResult)
{
    qDebug() << "File compare response:" << scriptName << "Result:" << compareResult;

    if (scriptName != m_pendingScript.name) {
        qWarning() << "Script name mismatch, ignoring response";
        return;
    }

    switch (compareResult) {
    case COMPARE_MATCH:
        // 一致，发起调试
        statusBar()->showMessage("脚本一致，正在发起调试...");
        qDebug() << "Scripts match, starting debug";
        m_networkManager->sendDebugStartCommand(m_pendingScript.name,
                                               m_pendingScript.debugPort);
        break;

    case COMPARE_NOT_EXIST:
        // 不存在，下载脚本
        statusBar()->showMessage("下位机脚本不存在，正在下载...");
        qDebug() << "Script not exist on lower machine, downloading";
        m_networkManager->sendScriptDownloadCommand(m_pendingScript.name,
                                                   m_pendingScript.content,
                                                   m_pendingScript.md5);
        break;

    case COMPARE_MISMATCH:
        // 不一致，询问用户
        qDebug() << "Scripts mismatch, asking user";
        showSyncDialog(m_pendingScript.name, m_pendingScript.md5);
        break;

    default:
        QMessageBox::warning(this, "错误", "未知的对比结果: " + QString::number(compareResult));
        statusBar()->showMessage("脚本对比失败");
        m_pendingScript.clear();
        break;
    }
}

void UpperLuaRunner::showSyncDialog(const QString &scriptName, const QString &md5)
{
    QMessageBox msgBox(this);
    msgBox.setWindowTitle("脚本不一致");
    msgBox.setText(QString("上下位机的脚本 '%1' 内容不一致").arg(scriptName));
    msgBox.setInformativeText("请选择同步方式:");
    msgBox.setIcon(QMessageBox::Question);

    QPushButton *downloadBtn = msgBox.addButton("下载到下位机", QMessageBox::ActionRole);
    QPushButton *uploadBtn = msgBox.addButton("从下位机上载", QMessageBox::ActionRole);
    QPushButton *cancelBtn = msgBox.addButton("取消", QMessageBox::RejectRole);

    msgBox.setDefaultButton(downloadBtn);

    msgBox.exec();

    if (msgBox.clickedButton() == downloadBtn) {
        // 下载到下位机
        statusBar()->showMessage("正在下载脚本到下位机...");
        qDebug() << "User chose to download to lower machine";
        m_networkManager->sendScriptDownloadCommand(m_pendingScript.name,
                                                   m_pendingScript.content,
                                                   m_pendingScript.md5);
    } else if (msgBox.clickedButton() == uploadBtn) {
        // 从下位机上载
        statusBar()->showMessage("正在从下位机上载脚本...");
        qDebug() << "User chose to upload from lower machine";
        m_networkManager->sendScriptUploadCommand(m_pendingScript.name);
    } else {
        // 取消
        statusBar()->showMessage("调试已取消");
        qDebug() << "User cancelled sync";
        m_pendingScript.clear();
    }
}

void UpperLuaRunner::onDebugStartResponse(const QString &scriptName, int connectResult)
{
    qDebug() << "Debug start response:" << scriptName << "Result:" << connectResult;

    if (connectResult == RESULT_SUCCESS) {
        QString msg = "下位机调试连接成功！";
        statusBar()->showMessage(msg);
        QMessageBox::information(this, "调试启动",
            "下位机已成功启动调试\n\n"
            "调试服务端正在等待下位机连接...\n"
            "连接建立后即可开始调试");

        qDebug() << "Debug started successfully on lower machine";

        // 清除待处理脚本信息
        m_pendingScript.clear();
    } else {
        QString msg = "下位机无法连接到调试服务端";
        statusBar()->showMessage(msg);
        QMessageBox::critical(this, "调试失败",
            msg + "\n\n可能的原因：\n"
            "1. 调试端口被占用\n"
            "2. 网络不通\n"
            "3. 防火墙阻止");

        qWarning() << "Debug start failed on lower machine";
        m_pendingScript.clear();
    }
}

void UpperLuaRunner::onScriptDownloadResponse(const QString &scriptName, int downloadResult)
{
    qDebug() << "Script download response:" << scriptName << "Result:" << downloadResult;

    if (downloadResult == RESULT_SUCCESS) {
        statusBar()->showMessage("脚本下载成功，正在发起调试...");
        qDebug() << "Script downloaded successfully, starting debug";

        // 下载成功后发起调试
        m_networkManager->sendDebugStartCommand(m_pendingScript.name,
                                               m_pendingScript.debugPort);
    } else {
        statusBar()->showMessage("脚本下载失败");
        QMessageBox::critical(this, "下载失败",
            "脚本下载到下位机失败\n\n可能的原因：\n"
            "1. 下位机磁盘空间不足\n"
            "2. 没有写入权限\n"
            "3. MD5校验失败");

        qWarning() << "Script download failed";
        m_pendingScript.clear();
    }
}

void UpperLuaRunner::onScriptUploadResponse(const QString &scriptName,
                                            const QString &content,
                                            const QString &md5)
{
    qDebug() << "Script upload response:" << scriptName << "MD5:" << md5;

    // 验证MD5
    QString calculatedMD5 = ProtocolHelper::calculateMD5(content);
    if (calculatedMD5 != md5) {
        QMessageBox::critical(this, "上载失败",
            "脚本MD5校验失败\n\n"
            "接收到的脚本可能已损坏\n\n"
            "期望MD5: " + md5 + "\n"
            "实际MD5: " + calculatedMD5);
        statusBar()->showMessage("脚本上载失败：MD5校验失败");
        m_pendingScript.clear();
        return;
    }

    // 询问是否覆盖本地脚本
    QString filePath = getScriptPath(scriptName);
    bool shouldSave = true;

    if (QFile::exists(filePath)) {
        QMessageBox::StandardButton reply = QMessageBox::question(this,
            "确认覆盖",
            QString("本地已存在脚本 '%1'\n是否覆盖本地版本？").arg(scriptName),
            QMessageBox::Yes | QMessageBox::No);

        shouldSave = (reply == QMessageBox::Yes);
    }

    if (shouldSave) {
        // 删除旧文件
        QFile::remove(filePath);

        // 保存新脚本
        QFile file(filePath);
        if (file.open(QIODevice::WriteOnly)) {
            QTextStream out(&file);
            #if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
                out.setEncoding(QStringConverter::Utf8);
            #else
                out.setCodec("UTF-8");
            #endif
            out << content;
            file.close();

            // 更新编辑器内容
            int tabIndex = getCurrentTabIndex();
            TabData *tabData = getTabData(tabIndex);
            if (tabData && tabData->editor) {
                tabData->editor->setPlainText(content);
            }

            m_pendingScript.content = content;
            m_pendingScript.md5 = md5;

            statusBar()->showMessage("脚本上载成功，正在发起调试...");
            qDebug() << "Script uploaded successfully, starting debug";

            // 上载成功后发起调试
            m_networkManager->sendDebugStartCommand(m_pendingScript.name,
                                                   m_pendingScript.debugPort);
        } else {
            QMessageBox::critical(this, "保存失败", "无法保存上载的脚本到本地");
            statusBar()->showMessage("脚本保存失败");
            m_pendingScript.clear();
        }
    } else {
        statusBar()->showMessage("用户取消覆盖");
        qDebug() << "User cancelled overwrite";
        m_pendingScript.clear();
    }
}

// ============================================================================
// 菜单槽函数
// ============================================================================

void UpperLuaRunner::onNewScript()
{
    addNewTab();
    m_currentScriptName.clear();
    m_currentScriptMD5.clear();
    statusBar()->showMessage("新建脚本");
}

void UpperLuaRunner::onOpenScript()
{
    QString fileName = QFileDialog::getOpenFileName(this,
        "打开Lua脚本",
        m_lastUsedDirectory.isEmpty() ? m_serverLuaPath : m_lastUsedDirectory,
        "Lua文件 (*.lua);;所有文件 (*)");

    if (!fileName.isEmpty()) {
        m_lastUsedDirectory = QFileInfo(fileName).absolutePath();
        loadScriptFromFile(QFileInfo(fileName).fileName());
    }
}

void UpperLuaRunner::onSaveScript()
{
    saveCurrentScript();
}

void UpperLuaRunner::onSaveScriptAs()
{
    QString fileName = QFileDialog::getSaveFileName(this,
        "另存为Lua脚本",
        m_serverLuaPath,
        "Lua文件 (*.lua);;所有文件 (*)");

    if (!fileName.isEmpty()) {
        if (!fileName.endsWith(".lua")) {
            fileName += ".lua";
        }

        m_currentScriptName = QFileInfo(fileName).fileName();
        saveCurrentScript();
    }
}

void UpperLuaRunner::onConnectionSettings()
{
    // 简单的设置对话框
    QDialog dialog(this);
    dialog.setWindowTitle("连接设置");
    dialog.resize(400, 150);

    QVBoxLayout *layout = new QVBoxLayout(&dialog);

    QLabel *label = new QLabel("下位机IP地址:", &dialog);
    layout->addWidget(label);

    QLineEdit *ipEdit = new QLineEdit(m_ipEdit->text(), &dialog);
    layout->addWidget(ipEdit);

    QLabel *tipLabel = new QLabel(
        "提示：\n"
        "• 127.0.0.1 - 连接本地下位机\n"
        "• 192.168.137.100 - 连接远程设备", &dialog);
    tipLabel->setStyleSheet("QLabel { color: gray; }");
    layout->addWidget(tipLabel);

    QHBoxLayout *buttonLayout = new QHBoxLayout();
    QPushButton *okBtn = new QPushButton("确定", &dialog);
    QPushButton *cancelBtn = new QPushButton("取消", &dialog);

    buttonLayout->addStretch();
    buttonLayout->addWidget(okBtn);
    buttonLayout->addWidget(cancelBtn);
    layout->addLayout(buttonLayout);

    connect(okBtn, &QPushButton::clicked, &dialog, &QDialog::accept);
    connect(cancelBtn, &QPushButton::clicked, &dialog, &QDialog::reject);

    if (dialog.exec() == QDialog::Accepted) {
        m_ipEdit->setText(ipEdit->text());
        statusBar()->showMessage("IP地址已更新: " + ipEdit->text());
    }
}

void UpperLuaRunner::onAbout()
{
    QMessageBox::about(this, "关于Lua调试器上位机",
        "<h2>Lua调试器上位机 v1.0</h2>"
        "<p>用于远程调试Lua脚本的图形化工具</p>"
        "<hr>"
        "<h3>功能特性：</h3>"
        "<ul>"
        "<li>✓ 网络连接到下位机</li>"
        "<li>✓ 脚本编辑与管理</li>"
        "<li>✓ 断点调试</li>"
        "<li>✓ 单步执行（步进/步过/步出）</li>"
        "<li>✓ 脚本自动同步（MD5校验）</li>"
        "<li>✓ 实时行号跟踪</li>"
        "</ul>"
        "<hr>"
        "<h3>使用方法：</h3>"
        "<ol>"
        "<li>输入下位机IP地址（127.0.0.1或192.168.137.100）</li>"
        "<li>点击\"连接\"按钮</li>"
        "<li>编写或打开Lua脚本</li>"
        "<li>设置断点（点击行号区域）</li>"
        "<li>点击\"调试\"开始调试</li>"
        "</ol>"
        "<hr>"
        "<p style='color: gray;'>© 2025 YourCompany. All rights reserved.</p>"
        "<p style='color: gray;'>基于Qt " QT_VERSION_STR " 开发</p>");
}

// ============================================================================
// 事件处理
// ============================================================================

void UpperLuaRunner::closeEvent(QCloseEvent *event)
{
    qDebug() << "Close event triggered";

    // 检查是否有未保存的修改
    int tabIndex = getCurrentTabIndex();
    if (tabIndex >= 0) {
        TabData *tabData = getTabData(tabIndex);
        if (tabData && tabData->editor) {
            QString currentContent = tabData->editor->toPlainText();
            QString currentMD5 = ProtocolHelper::calculateMD5(currentContent);

            if (currentMD5 != m_currentScriptMD5 && !currentContent.isEmpty()) {
                QMessageBox::StandardButton reply = QMessageBox::question(this,
                    "退出确认",
                    "当前脚本有未保存的修改，是否保存？",
                    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);

                if (reply == QMessageBox::Save) {
                    saveCurrentScript();
                } else if (reply == QMessageBox::Cancel) {
                    event->ignore();
                    qDebug() << "Close cancelled by user";
                    return;
                }
            }
        }
    }

    // 断开网络连接
    if (m_isConnectedToLower) {
        qDebug() << "Disconnecting from lower machine";
        m_networkManager->disconnect();
    }

    // 保存设置
    saveSettings();

    qDebug() << "Closing application";

    // 调用父类的closeEvent
    LuaRunner::closeEvent(event);
}
