#ifndef CLIENT_H
#define CLIENT_H

#include <string>
#include <vector>
#include <thread>
#include <mutex>
#include <atomic>
#include <condition_variable>
#include <map>
#include "common.h"
#include "protocol.h"
#include "crypto.h"

class Client {
private:
    std::string serverIP_;
    int port_;
    SOCKET clientSocket_;
    std::string currentUser_;
    std::string currentSalt_;
    TEA_KEY sessionKey_;
    bool authenticated_;
    std::atomic<bool> running_;
    std::thread receiveThread_;
    std::thread heartbeatThread_;
    std::mutex sessionMutex_;
    
    // 同步响应相关
    std::mutex responseMutex_;
    std::condition_variable responseCV_;
    std::map<MessageType, std::vector<unsigned char>> pendingResponses_;
    std::atomic<bool> waitingForResponse_;

public:
    Client(const std::string& serverIP = "127.0.0.1", int port = Config::SERVER_PORT);
    ~Client();

    bool connect();
    void disconnect();

    bool registerUser(const std::string& username, const std::string& password);
    bool login(const std::string& username, const std::string& password);
    void logout();

    bool sendChatMessage(const std::string& receiver, const std::string& message);
    std::vector<std::string> getOnlineUsers();
    bool getChatHistory(const std::string& partner, std::vector<ChatMessage>& history, int limit = 50);
    void markMessageRead(const std::string& messageId);

    bool isConnected() const;
    bool isAuthenticated() const;
    std::string getCurrentUser() const;
    TEA_KEY getCurrentSessionKey() const;

private:
    void receiveLoop();
    void handleServerMessage(MessageType type, const std::vector<unsigned char>& data);
    std::vector<unsigned char> packAuthRequest(const std::string& username,
                                                const std::string& passwordHash,
                                                const std::string& salt);
    bool waitForResponse(MessageType type, std::vector<unsigned char>& response, int timeoutSec = 5);
    void heartbeatLoop();
};

#endif
