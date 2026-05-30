#include <iostream>
#include <string>
#include <limits>
#include "client.h"
#include "crypto.h"
#include "common.h"

// 清空输入缓冲区
void clearInputBuffer() {
    std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
}

// 显示未登录菜单
void showLoginMenu() {
    std::cout << "\n========================================" << std::endl;
    std::cout << "  E2EChat 端到端加密聊天系统 - 客户端" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "\n===== 登录菜单 =====" << std::endl;
    std::cout << "1. 登录" << std::endl;
    std::cout << "2. 注册" << std::endl;
    std::cout << "3. 帮助" << std::endl;
    std::cout << "4. 退出" << std::endl;
    std::cout << "====================" << std::endl;
    std::cout << "请输入选项: ";
}

// 显示已登录菜单
void showChatMenu(const std::string& username) {
    std::cout << "\n========================================" << std::endl;
    std::cout << "  E2EChat 端到端加密聊天系统 - 客户端" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "\n===== 聊天菜单 =====" << std::endl;
    std::cout << "当前用户: " << username << " [已登录]" << std::endl;
    std::cout << "1. 发送消息" << std::endl;
    std::cout << "2. 查看在线用户" << std::endl;
    std::cout << "3. 查看聊天记录" << std::endl;
    std::cout << "4. 帮助" << std::endl;
    std::cout << "5. 退出登录" << std::endl;
    std::cout << "====================" << std::endl;
    std::cout << "请输入选项: ";
}

// 显示帮助
void showHelp(bool loggedIn) {
    std::cout << "\n========== 帮助信息 ==========" << std::endl;
    if (loggedIn) {
        std::cout << "1. 发送消息: 输入接收方用户名和消息内容" << std::endl;
        std::cout << "2. 查看在线用户: 查看当前在线的所有用户" << std::endl;
        std::cout << "3. 退出登录: 安全退出当前账户" << std::endl;
    } else {
        std::cout << "1. 登录: 使用已注册的账户登录" << std::endl;
        std::cout << "2. 注册: 创建新账户" << std::endl;
        std::cout << "3. 退出: 关闭客户端" << std::endl;
    }
    std::cout << "================================" << std::endl;
}

int main() {
    setupConsole();  // 设置控制台 UTF-8 编码

    // 初始化网络
    if (!initNetwork()) {
        std::cerr << "Failed to initialize network" << std::endl;
        return 1;
    }

    Client client("127.0.0.1", Config::SERVER_PORT);
    bool connected = false;
    bool running = true;

    std::cout << "\n========================================" << std::endl;
    std::cout << "  E2EChat 端到端加密聊天系统 - 客户端" << std::endl;
    std::cout << "========================================" << std::endl;
    std::cout << "正在连接到服务器..." << std::endl;

    // 连接服务器
    connected = client.connect();
    if (!connected) {
        std::cout << "[错误] 无法连接到服务器，请确保服务器已启动" << std::endl;
        cleanupNetwork();
        return 1;
    }
    std::cout << "[成功] 已连接到服务器" << std::endl;

    while (running) {
        if (client.isAuthenticated()) {
            // 已登录状态
            showChatMenu(client.getCurrentUser());
            int choice;
            std::cin >> choice;
            clearInputBuffer();

            switch (choice) {
                case 1: {
                    // 发送消息
                    std::cout << "\n请输入接收方用户名: ";
                    std::string receiver;
                    std::getline(std::cin, receiver);
                    receiver = trim(receiver);

                    std::cout << "请输入消息内容: ";
                    std::string message;
                    std::getline(std::cin, message);

                    if (receiver.empty() || message.empty()) {
                        std::cout << "[错误] 用户名和消息不能为空" << std::endl;
                        break;
                    }

                    if (client.sendChatMessage(receiver, message)) {
                        std::cout << "[提示] 消息已发送" << std::endl;
                    } else {
                        std::cout << "[错误] 消息发送失败" << std::endl;
                    }
                    break;
                }
                case 2: {
                    // 查看在线用户
                    auto users = client.getOnlineUsers();
                    std::cout << "\n===== 当前在线用户 =====" << std::endl;
                    if (users.empty()) {
                        std::cout << "暂无其他在线用户" << std::endl;
                    } else {
                        for (const auto& user : users) {
                            std::cout << "- " << user << std::endl;
                        }
                    }
                    std::cout << "========================" << std::endl;
                    break;
                }
                case 3: {
                    // 查看聊天记录
                    std::cout << "\n请输入要查看的用户名: ";
                    std::string partner;
                    std::getline(std::cin, partner);
                    partner = trim(partner);

                    if (partner.empty()) {
                        std::cout << "[错误] 用户名不能为空" << std::endl;
                        break;
                    }

                    std::vector<ChatMessage> history;
                    client.getChatHistory(partner, history);

                    std::cout << "\n===== 与 " << partner << " 的聊天记录 =====" << std::endl;
                    if (history.empty()) {
                        std::cout << "暂无聊天记录" << std::endl;
                    } else {
                        TEA_KEY sessionKey = client.getCurrentSessionKey();
                        for (const auto& msg : history) {
                            std::string decrypted = teaDecryptString(msg.encryptedContent, &sessionKey);
                            std::cout << "[" << formatTime(msg.timestamp) << "] ";
                            std::cout << msg.sender << ": " << decrypted << std::endl;
                        }
                    }
                    std::cout << "=================================" << std::endl;
                    break;
                }
                case 4:
                    // 帮助
                    showHelp(true);
                    break;
                case 5:
                    // 退出登录
                    client.logout();
                    std::cout << "[提示] 已退出登录" << std::endl;
                    break;
                default:
                    std::cout << "[错误] 无效选项" << std::endl;
            }
        } else {
            // 未登录状态
            showLoginMenu();
            int choice;
            std::cin >> choice;
            clearInputBuffer();

            switch (choice) {
                case 1: {
                    // 登录
                    std::cout << "\n请输入用户名: ";
                    std::string username;
                    std::getline(std::cin, username);

                    std::cout << "请输入密码: ";
                    std::string password;
                    std::getline(std::cin, password);

                    if (username.empty() || password.empty()) {
                        std::cout << "[错误] 用户名和密码不能为空" << std::endl;
                        break;
                    }

                    if (client.login(username, password)) {
                        std::cout << "[成功] 登录成功" << std::endl;
                    } else {
                        std::cout << "[错误] 登录失败，用户名或密码错误" << std::endl;
                    }
                    break;
                }
                case 2: {
                    // 注册
                    std::cout << "\n请输入用户名: ";
                    std::string username;
                    std::getline(std::cin, username);

                    std::cout << "请输入密码: ";
                    std::string password;
                    std::getline(std::cin, password);

                    if (username.empty() || password.empty()) {
                        std::cout << "[错误] 用户名和密码不能为空" << std::endl;
                        break;
                    }

                    if (username.length() > Config::MAX_USERNAME_LEN) {
                        std::cout << "[错误] 用户名过长（最大" << Config::MAX_USERNAME_LEN << "字符）" << std::endl;
                        break;
                    }

                    if (password.length() < Config::MIN_PASSWORD_LEN) {
                        std::cout << "[错误] 密码太短（至少" << Config::MIN_PASSWORD_LEN << "字符）" << std::endl;
                        break;
                    }

                    if (client.registerUser(username, password)) {
                        std::cout << "[成功] 注册成功" << std::endl;
                    } else {
                        std::cout << "[错误] 注册失败，用户名可能已存在" << std::endl;
                    }
                    break;
                }
                case 3:
                    // 帮助
                    showHelp(false);
                    break;
                case 4:
                    // 退出
                    running = false;
                    break;
                default:
                    std::cout << "[错误] 无效选项" << std::endl;
            }
        }
    }

    // 清理
    client.disconnect();
    cleanupNetwork();

    std::cout << "\n感谢使用 E2EChat，再见！" << std::endl;
    return 0;
}