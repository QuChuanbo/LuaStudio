// main.cpp for Lower Machine
#include <QCoreApplication>
#include <iostream>
#include "LowerMachine.h"
#include <csignal>

LowerMachine *g_machine = nullptr;

void signalHandler(int signal)
{
    std::cout << "\nReceived signal " << signal << ", stopping..." << std::endl;
    if (g_machine) {
        g_machine->stop();
    }
    QCoreApplication::quit();
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    
    // 注册信号处理
    signal(SIGINT, signalHandler);
    signal(SIGTERM, signalHandler);
    
    std::cout << "======================================" << std::endl;
    std::cout << "   Lua Debugger - Lower Machine" << std::endl;
    std::cout << "======================================" << std::endl;
    std::cout << std::endl;
    
    LowerMachine machine;
    g_machine = &machine;
    
    if (!machine.start()) {
        std::cerr << "Failed to start lower machine" << std::endl;
        return 1;
    }
    
    std::cout << "\nPress Ctrl+C to stop..." << std::endl;
    
    int result = app.exec();
    
    std::cout << "Lower machine stopped" << std::endl;
    return result;
}
