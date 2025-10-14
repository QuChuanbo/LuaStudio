// upper_main.cpp
#include <QApplication>
#include "UpperLuaRunner.h"
#include <QStyleFactory>
#include <QMessageBox>
#include <iostream>
#include <QDir>

int main(int argc, char *argv[])
{
    // 1. 创建Qt应用程序对象（支持GUI）
    QApplication app(argc, argv);

    // 2. 设置应用程序信息
    app.setApplicationName("Lua Debugger - Upper Machine");
    app.setApplicationVersion("1.0.0");
    app.setOrganizationName("YourCompany");

    // 3. 设置应用程序样式（可选）
    app.setStyle(QStyleFactory::create("Fusion"));

    // 4. 检查依赖文件
    QString appDir = QCoreApplication::applicationDirPath();
    QDir luaLibDir(appDir + "/lua_lib");
    if (!luaLibDir.exists()) {
        QMessageBox::critical(nullptr, "启动失败",
            "找不到lua_lib目录！\n"
            "请确保以下目录存在：\n" +
            luaLibDir.absolutePath());
        return 1;
    }

    // 5. 创建并显示主窗口
    UpperLuaRunner mainWindow;
    mainWindow.show();

    // 6. 启动提示（可选）
    QMessageBox::information(&mainWindow, "欢迎",
        "Lua调试器上位机 v1.0\n\n"
        "请先连接到下位机，然后开始调试。\n\n"
        "提示：首次使用请查阅快速开始指南。");

    // 7. 进入事件循环
    return app.exec();
}
