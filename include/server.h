#ifndef SERVER_H
#define SERVER_H

#include <string>
#include <vector>
#include <map>
#include <mutex>
#include <thread>
#include <atomic>
#include "common.h"
#include "protocol.h"

// 客户端会话
struct ClientSession {
    SOCKET socket;
    std::string username;
    bool authenticated;
    uint64_t lastHeartbeat;

    ClientSession() : socket(INVALID_SOCKET), authenticated(false), lastHeartbeat(0) {}
};

class Server {
private:
    int port_;
    SOCKET serverSocket_;
    std::map<SOCKET, ClientSession> clients_;
    std::map<std::string, SOCKET> usernameToSocket_;
    std::mutex clientsMutex_;
    std::thread heartbeatThread_;
    std::thread acceptThread_;
    std::atomic<bool> running_;

public:
    Server(int port = Config::SERVER_PORT);
    ~Server();

    bool start();
    void stop();
    void run();

private:
    void acceptLoop();
    void handleClient(SOCKET clientSocket);
    void handleMessage(SOCKET clientSocket, MessageType type, const std::vector<unsigned char>& data);

    // 消息处理
    void handleLogin(SOCKET clientSocket, const std::vector<unsigned char>& data);
    void handleRegister(SOCKET clientSocket, const std::vector<unsigned char>& data);
    void handleGetSalt(SOCKET clientSocket, const std::vector<unsigned char>& data);
    void handleChat(SOCKET clientSocket, const std::vector<unsigned char>& data);
    void handleLogout(SOCKET clientSocket);
    void handleHeartbeat(SOCKET clientSocket);
    void handleUserList(SOCKET clientSocket);
    void handleHistoryRequest(SOCKET clientSocket, const std::vector<unsigned char>& data);
    void handleMarkRead(SOCKET clientSocket, const std::vector<unsigned char>& data);

    // 用户管理
    void addClient(SOCKET socket);
    void removeClient(SOCKET socket);
    SOCKET findClientSocket(const std::string& username);
    void checkHeartbeat();
};

#endif // SERVER_H