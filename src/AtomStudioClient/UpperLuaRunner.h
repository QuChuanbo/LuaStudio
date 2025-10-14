#ifndef UPPERLUARUNNER_H
#define UPPERLUARUNNER_H

#include "../lib/lua_runner/lua_runner.h"
#include "UpperNetworkManager.h"
#include "../lib/protocol/protocol.h"
#include <QLineEdit>
#include <QPushButton>
#include <QLabel>
#include <QGroupBox>
#include <QFileDialog>
#include <QSettings>

class UpperLuaRunner : public LuaRunner
{
    Q_OBJECT

public:
    explicit UpperLuaRunner(QWidget *parent = nullptr);
    ~UpperLuaRunner();

    // 公开方法供main.cpp使用
    void connectToIP(const QString &ip);

protected:
    // 重写关闭事件
    void closeEvent(QCloseEvent *event) override;

    // 重写调试按钮行为
    void onTabDebugClicked(int tabIndex, bool debugMode) override;

private:
    void setupNetworkUI();
    void setupScriptDirectory();
    void loadSettings();
    void saveSettings();

    // 脚本管理
    QString getScriptPath(const QString &scriptName);
    QString getCurrentScriptName();
    void saveCurrentScript();
    void loadScriptFromFile(const QString &scriptName);

    // 重写原有的调试按钮行为
    void setupDebugButton();

private slots:
    // === 网络连接槽函数 ===
    void onConnectClicked();
    void onDisconnectClicked();
    void onNetworkConnected();
    void onNetworkDisconnected();
    void onNetworkConnectFailed(const QString &error);
    void onNetworkError(const QString &error);

    // === 重写的调试按钮 ===
    void onDebugButtonClicked();

    // === 协议响应槽函数 ===
    void onFileCompareResponse(const QString &scriptName, int compareResult);
    void onDebugStartResponse(const QString &scriptName, int connectResult);
    void onScriptDownloadResponse(const QString &scriptName, int downloadResult);
    void onScriptUploadResponse(const QString &scriptName,
                               const QString &content,
                               const QString &md5);

    // === 用户选择对话框 ===
    void showSyncDialog(const QString &scriptName, const QString &md5);

    // === 菜单增强 ===
    void setupEnhancedMenus();
    void onNewScript();
    void onOpenScript();
    void onSaveScript();
    void onSaveScriptAs();
    void onConnectionSettings();
    void onAbout();

private:
    // 网络管理器
    UpperNetworkManager *m_networkManager;

    // 网络连接UI控件
    QGroupBox *m_networkGroup;
    QLineEdit *m_ipEdit;
    QPushButton *m_connectBtn;
    QPushButton *m_disconnectBtn;
    QLabel *m_connectionStatus;

    // 脚本管理
    QString m_serverLuaPath;
    QString m_currentScriptName;
    QString m_currentScriptMD5;
    QString m_lastUsedDirectory;

    // 等待响应的脚本信息
    struct PendingScript {
        QString name;
        QString content;
        QString md5;
        int debugPort;
        bool isValid() const { return !name.isEmpty(); }
        void clear() {
            name.clear();
            content.clear();
            md5.clear();
            debugPort = 0;
        }
    };
    PendingScript m_pendingScript;

    // 连接状态
    bool m_isConnectedToLower;

    // 原有调试按钮引用
    QPushButton *m_originalDebugButton;
};

#endif // UPPERLUARUNNER_H
