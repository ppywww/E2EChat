#include <iostream>
#include "server.h"
#include "database.h"
#include "common.h"

int main() {
    setupConsole();  // 设置控制台 UTF-8 编码

    // 初始化网络
    if (!initNetwork()) {
        std::cerr << "Failed to initialize network" << std::endl;
        return 1;
    }

    // 初始化数据库
    if (!initDatabase()) {
        logMessage(LOG_ERROR, "Failed to initialize database");
        cleanupNetwork();
        return 1;
    }

    // 创建并启动服务器
    Server server(Config::SERVER_PORT);
    if (!server.start()) {
        logMessage(LOG_ERROR, "Failed to start server");
        cleanupNetwork();
        return 1;
    }

    std::cout << "\n========================================" << std::endl;
    std::cout << "   E2EChat 端到端加密聊天系统 - 服务器" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "服务器启动成功，监听端口 " << Config::SERVER_PORT << std::endl;
    std::cout << "数据库已初始化" << std::endl;
    std::cout << "按 Ctrl+C 停止服务器" << std::endl;
    std::cout << "========================================" << std::endl;

    // 运行服务器
    server.run();

    // 清理
    cleanupNetwork();
    return 0;
}