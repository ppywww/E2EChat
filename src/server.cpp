#include "server.h"
#include "database.h"
#include "crypto.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <errno.h>
#define WSAGetLastError() errno
#endif

// 构造函数
Server::Server(int port) : port_(port), running_(false) {
    serverSocket_ = INVALID_SOCKET;
}

// 析构函数
Server::~Server() {
    stop();
}

// 启动服务器
bool Server::start() {
    // 创建套接字
    serverSocket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (serverSocket_ == INVALID_SOCKET) {
        logMessage(LOG_ERROR, "Failed to create socket");
        return false;
    }

    // 设置 SO_REUSEADDR
    int opt = 1;
    setsockopt(serverSocket_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    // 绑定地址
    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_addr.s_addr = INADDR_ANY;
    serverAddr.sin_port = htons(port_);

    if (bind(serverSocket_, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        logMessage(LOG_ERROR, "Failed to bind socket: %d", WSAGetLastError());
        closesocket(serverSocket_);
        return false;
    }

    // 监听连接
    if (listen(serverSocket_, SOMAXCONN) == SOCKET_ERROR) {
        logMessage(LOG_ERROR, "Failed to listen");
        closesocket(serverSocket_);
        return false;
    }

    running_ = true;
    logMessage(LOG_INFO, "Server started on port %d", port_);

    return true;
}

// 停止服务器
void Server::stop() {
    running_ = false;

    if (serverSocket_ != INVALID_SOCKET) {
        closesocket(serverSocket_);
        serverSocket_ = INVALID_SOCKET;
    }

    if (heartbeatThread_.joinable()) {
        heartbeatThread_.join();
    }

    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }

    logMessage(LOG_INFO, "Server stopped");
}

// 运行服务器
void Server::run() {
    // 启动心跳检测线程
    heartbeatThread_ = std::thread(&Server::checkHeartbeat, this);

    // 启动接受连接线程
    acceptThread_ = std::thread(&Server::acceptLoop, this);

    logMessage(LOG_INFO, "Server is running. Press Ctrl+C to stop.");

    // 等待线程结束
    if (acceptThread_.joinable()) {
        acceptThread_.join();
    }
}

// 接受连接循环
void Server::acceptLoop() {
    while (running_) {
        sockaddr_in clientAddr;
        socklen_t addrLen = sizeof(clientAddr);

        SOCKET clientSocket = accept(serverSocket_, (sockaddr*)&clientAddr, &addrLen);
        if (clientSocket == INVALID_SOCKET) {
            if (running_) {
                logMessage(LOG_WARN, "Failed to accept client");
            }
            continue;
        }

        char clientIP[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &clientAddr.sin_addr, clientIP, INET_ADDRSTRLEN);
        logMessage(LOG_INFO, "Client connected from %s:%d", clientIP, ntohs(clientAddr.sin_port));

        // 添加客户端
        addClient(clientSocket);

        // 启动处理线程
        std::thread(&Server::handleClient, this, clientSocket).detach();
    }
}

// 添加客户端
void Server::addClient(SOCKET socket) {
    std::lock_guard<std::mutex> lock(clientsMutex_);
    clients_[socket] = ClientSession();
    clients_[socket].socket = socket;
    clients_[socket].lastHeartbeat = getCurrentTimestamp();
}

// 移除客户端
void Server::removeClient(SOCKET socket) {
    std::lock_guard<std::mutex> lock(clientsMutex_);

    auto it = clients_.find(socket);
    if (it != clients_.end()) {
        if (!it->second.username.empty()) {
            usernameToSocket_.erase(it->second.username);
            logMessage(LOG_INFO, "User %s disconnected", it->second.username.c_str());
        }
        clients_.erase(it);
    }
}

// 查找客户端socket
SOCKET Server::findClientSocket(const std::string& username) {
    std::lock_guard<std::mutex> lock(clientsMutex_);
    auto it = usernameToSocket_.find(username);
    if (it != usernameToSocket_.end()) {
        return it->second;
    }
    return INVALID_SOCKET;
}

// 处理客户端
void Server::handleClient(SOCKET clientSocket) {
    while (running_) {
        MessageType type;
        std::vector<unsigned char> data;

        if (!recvMessage(clientSocket, type, data)) {
            logMessage(LOG_INFO, "Client disconnected");
            break;
        }

        handleMessage(clientSocket, type, data);
    }

    // 清理客户端
    removeClient(clientSocket);
    closesocket(clientSocket);
}

// 处理获取盐值请求
void Server::handleGetSalt(SOCKET clientSocket, const std::vector<unsigned char>& data) {
    size_t pos = 0;
    std::string username;
    
    if (!unpackString(data, pos, username)) {
        sendMessage(clientSocket, MSG_GET_SALT_RESPONSE, packString(""));
        return;
    }
    
    User user;
    if (getUserByUsername(username, user)) {
        sendMessage(clientSocket, MSG_GET_SALT_RESPONSE, packString(user.salt));
    } else {
        sendMessage(clientSocket, MSG_GET_SALT_RESPONSE, packString(""));
    }
}

// 消息路由
void Server::handleMessage(SOCKET clientSocket, MessageType type, const std::vector<unsigned char>& data) {
    switch (type) {
        case MSG_LOGIN_REQUEST:
            handleLogin(clientSocket, data);
            break;
        case MSG_REGISTER_REQUEST:
            handleRegister(clientSocket, data);
            break;
        case MSG_GET_SALT_REQUEST:
            handleGetSalt(clientSocket, data);
            break;
        case MSG_CHAT_MESSAGE:
            handleChat(clientSocket, data);
            break;
        case MSG_USER_LIST_QUERY:
            handleUserList(clientSocket);
            break;
        case MSG_LOGOUT:
            handleLogout(clientSocket);
            break;
        case MSG_HEARTBEAT:
            handleHeartbeat(clientSocket);
            break;
        case MSG_HISTORY_REQUEST:
            handleHistoryRequest(clientSocket, data);
            break;
        case MSG_MARK_READ:
            handleMarkRead(clientSocket, data);
            break;
        default:
            logMessage(LOG_WARN, "Unknown message type: 0x%02X", type);
    }
}

// 处理登录
void Server::handleLogin(SOCKET clientSocket, const std::vector<unsigned char>& data) {
    size_t pos = 0;
    std::string username, passwordHash;

    // 新协议：登录只发送 username 和 passwordHash（由服务器提供盐值计算）
    if (!unpackString(data, pos, username) ||
        !unpackString(data, pos, passwordHash)) {
        sendMessage(clientSocket, MSG_LOGIN_RESPONSE, buildResponse(false, "Invalid request"));
        return;
    }

    // 查询用户，获取盐值
    User user;
    if (getUserByUsername(username, user)) {
        // 验证密码哈希
        if (user.passwordHash == passwordHash) {
            // 登录成功
            std::lock_guard<std::mutex> lock(clientsMutex_);
            clients_[clientSocket].username = username;
            clients_[clientSocket].authenticated = true;
            usernameToSocket_[username] = clientSocket;

            // 返回成功响应，包含盐值供客户端保存
            sendMessage(clientSocket, MSG_LOGIN_RESPONSE,
                        buildRegisterResponse(true, "Login successful", user.salt));
            logMessage(LOG_INFO, "User %s logged in", username.c_str());
            return;
        }
    }

    sendMessage(clientSocket, MSG_LOGIN_RESPONSE, buildResponse(false, "Invalid username or password"));
}

// 处理注册
void Server::handleRegister(SOCKET clientSocket, const std::vector<unsigned char>& data) {
    size_t pos = 0;
    std::string username, passwordHash, salt;

    if (!unpackString(data, pos, username) ||
        !unpackString(data, pos, passwordHash) ||
        !unpackString(data, pos, salt)) {
        sendMessage(clientSocket, MSG_REGISTER_RESPONSE, buildResponse(false, "Invalid request"));
        return;
    }

    // 检查用户名长度
    if (username.length() > Config::MAX_USERNAME_LEN || username.empty()) {
        sendMessage(clientSocket, MSG_REGISTER_RESPONSE, buildResponse(false, "Invalid username"));
        return;
    }

    // 注册用户
    if (::registerUser(username, passwordHash, salt)) {
        // 返回成功响应，包含盐值供客户端保存
        sendMessage(clientSocket, MSG_REGISTER_RESPONSE,
                    buildRegisterResponse(true, "Registration successful", salt));
        logMessage(LOG_INFO, "User %s registered", username.c_str());
    } else {
        sendMessage(clientSocket, MSG_REGISTER_RESPONSE, buildResponse(false, "Username already exists"));
    }
}

// 处理聊天消息
void Server::handleChat(SOCKET clientSocket, const std::vector<unsigned char>& data) {
    ChatMessage msg;
    if (!unpackChatMessage(data, msg)) {
        logMessage(LOG_WARN, "Failed to unpack chat message");
        return;
    }

    logMessage(LOG_INFO, "Received chat message from socket %d: sender=%s, receiver=%s",
              clientSocket, msg.sender.c_str(), msg.receiver.c_str());

    // [修复 M1] 验证发送方身份 - 必须与已认证用户匹配
    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        logMessage(LOG_INFO, "Current online users: %zu", usernameToSocket_.size());
        for (const auto& pair : usernameToSocket_) {
            logMessage(LOG_INFO, "  - %s (socket: %d)", pair.first.c_str(), pair.second);
        }
        
        auto it = clients_.find(clientSocket);
        if (it == clients_.end() || !it->second.authenticated) {
            logMessage(LOG_WARN, "Chat rejected: unauthenticated client");
            std::vector<unsigned char> ack;
            ack.push_back(0);  // failed
            for (int i = 7; i >= 0; i--) {
                ack.push_back(static_cast<unsigned char>((msg.messageId >> (i * 8)) & 0xFF));
            }
            sendMessage(clientSocket, MSG_MESSAGE_ACK, ack);
            return;
        }
        // 防止用户伪装成他人发送消息
        if (msg.sender != it->second.username) {
            logMessage(LOG_WARN, "Chat rejected: sender mismatch (%s != %s)",
                      msg.sender.c_str(), it->second.username.c_str());
            std::vector<unsigned char> ack;
            ack.push_back(0);
            for (int i = 7; i >= 0; i--) {
                ack.push_back(static_cast<unsigned char>((msg.messageId >> (i * 8)) & 0xFF));
            }
            sendMessage(clientSocket, MSG_MESSAGE_ACK, ack);
            return;
        }
    }

    // 保存消息到数据库
    std::string msgIdStr = std::to_string(msg.messageId);
    if (!saveMessage(msg.sender, msg.receiver, msg.encryptedContent, msgIdStr)) {
        logMessage(LOG_WARN, "Failed to save message to database");
        // 继续转发，不阻止消息传递
    }

    // 查找接收方
    SOCKET receiverSocket = findClientSocket(msg.receiver);
    logMessage(LOG_INFO, "Looking for receiver %s, found socket: %d",
              msg.receiver.c_str(), receiverSocket);
    if (receiverSocket == INVALID_SOCKET) {
        // 用户不在线
        logMessage(LOG_WARN, "Receiver %s not online", msg.receiver.c_str());
        std::vector<unsigned char> ack;
        ack.push_back(0);  // failed
        // 添加 messageId
        for (int i = 7; i >= 0; i--) {
            ack.push_back(static_cast<unsigned char>((msg.messageId >> (i * 8)) & 0xFF));
        }
        sendMessage(clientSocket, MSG_MESSAGE_ACK, ack);
        return;
    }

    // 转发消息给接收方
    logMessage(LOG_INFO, "Forwarding message to %s (socket: %d)",
              msg.receiver.c_str(), receiverSocket);
    if (sendMessage(receiverSocket, MSG_CHAT_MESSAGE, packChatMessage(msg))) {
        // 发送确认给发送方
        std::vector<unsigned char> ack;
        ack.push_back(1);  // success
        for (int i = 7; i >= 0; i--) {
            ack.push_back(static_cast<unsigned char>((msg.messageId >> (i * 8)) & 0xFF));
        }
        sendMessage(clientSocket, MSG_MESSAGE_ACK, ack);
        logMessage(LOG_DEBUG, "Message forwarded from %s to %s", msg.sender.c_str(), msg.receiver.c_str());
    } else {
        logMessage(LOG_ERROR, "Failed to send message to receiver socket %d", receiverSocket);
    }
}

// 处理登出
void Server::handleLogout(SOCKET clientSocket) {
    std::lock_guard<std::mutex> lock(clientsMutex_);
    auto it = clients_.find(clientSocket);
    if (it != clients_.end() && !it->second.username.empty()) {
        usernameToSocket_.erase(it->second.username);
        logMessage(LOG_INFO, "User %s logged out", it->second.username.c_str());
        it->second.username.clear();
        it->second.authenticated = false;
    }
}

// 处理心跳
void Server::handleHeartbeat(SOCKET clientSocket) {
    std::lock_guard<std::mutex> lock(clientsMutex_);
    auto it = clients_.find(clientSocket);
    if (it != clients_.end()) {
        it->second.lastHeartbeat = getCurrentTimestamp();
    }
}

// 处理用户列表查询 - [修复 M2] 添加认证检查
void Server::handleUserList(SOCKET clientSocket) {
    logMessage(LOG_INFO, "handleUserList called for socket %d", clientSocket);
    
    // 检查用户是否已认证
    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        auto it = clients_.find(clientSocket);
        if (it == clients_.end() || !it->second.authenticated) {
            logMessage(LOG_WARN, "User list rejected: unauthenticated client");
            return;
        }
    }

    std::vector<unsigned char> response;

    // 添加用户数量 (2字节)
    std::lock_guard<std::mutex> lock(clientsMutex_);
    uint16_t count = static_cast<uint16_t>(usernameToSocket_.size());
    logMessage(LOG_INFO, "Sending user list with %d users", count);
    response.push_back(static_cast<unsigned char>(count >> 8));
    response.push_back(static_cast<unsigned char>(count & 0xFF));

    // 添加每个用户名
    for (const auto& pair : usernameToSocket_) {
        logMessage(LOG_INFO, "Adding user: %s", pair.first.c_str());
        std::vector<unsigned char> nameData = packString(pair.first);
        response.insert(response.end(), nameData.begin(), nameData.end());
    }

    logMessage(LOG_INFO, "Sending user list response, size: %zu bytes", response.size());
    sendMessage(clientSocket, MSG_USER_LIST_RESPONSE, response);
    logMessage(LOG_INFO, "User list response sent");
}

// 心跳检测 - [修复 C5] 改进线程同步
void Server::checkHeartbeat() {
    while (running_) {
        std::this_thread::sleep_for(std::chrono::seconds(10));

        uint64_t now = getCurrentTimestamp();
        std::vector<SOCKET> toRemove;

        {
            std::lock_guard<std::mutex> lock(clientsMutex_);
            for (auto it = clients_.begin(); it != clients_.end(); ) {
                if (now - it->second.lastHeartbeat > Config::HEARTBEAT_TIMEOUT) {
                    logMessage(LOG_INFO, "Client heartbeat timeout");
                    if (!it->second.username.empty()) {
                        usernameToSocket_.erase(it->second.username);
                    }
                    toRemove.push_back(it->first);
                    it = clients_.erase(it);
                } else {
                    ++it;
                }
            }
        }

        // 在锁外关闭socket
        for (SOCKET sock : toRemove) {
            closesocket(sock);
        }
    }
}

// 处理历史消息请求
void Server::handleHistoryRequest(SOCKET clientSocket, const std::vector<unsigned char>& data) {
    // 验证用户身份
    std::string username;
    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        auto it = clients_.find(clientSocket);
        if (it == clients_.end() || !it->second.authenticated) {
            logMessage(LOG_WARN, "History request rejected: unauthenticated client");
            return;
        }
        username = it->second.username;
    }

    // 解析请求: partner username + limit
    size_t pos = 0;
    std::string partner;
    if (!unpackString(data, pos, partner)) {
        sendMessage(clientSocket, MSG_HISTORY_RESPONSE, buildResponse(false, "Invalid request"));
        return;
    }

    int limit = 50;
    if (pos < data.size()) {
        limit = static_cast<int>(data[pos]);
        if (limit <= 0 || limit > 200) limit = 50;
    }

    // 获取历史消息
    std::vector<Message> db_messages;
    if (!getMessages(username, partner, db_messages, limit)) {
        sendMessage(clientSocket, MSG_HISTORY_RESPONSE, buildResponse(false, "Failed to get messages"));
        return;
    }

    // 把数据库的 Message 转成 ChatMessage
    std::vector<ChatMessage> chat_messages;
    for (const auto& msg : db_messages) {
        ChatMessage cm;
        cm.sender = msg.sender;
        cm.receiver = msg.receiver;
        cm.encryptedContent = msg.encryptedContent;
        cm.timestamp = msg.timestamp;
        // 把 string 类型的 messageId 转成 uint64_t（我们用 stoull，或者直接用时间戳）
        // 我们用简单的处理：如果是数字就转，否则用 0
        try {
            cm.messageId = std::stoull(msg.messageId);
        } catch (...) {
            cm.messageId = 0;
        }
        chat_messages.push_back(cm);
    }

    // 打包响应
    std::vector<unsigned char> response = packHistoryResponse(chat_messages);
    sendMessage(clientSocket, MSG_HISTORY_RESPONSE, response);
    logMessage(LOG_DEBUG, "Sent %d history messages to %s", chat_messages.size(), username.c_str());
}

// 处理标记已读
void Server::handleMarkRead(SOCKET clientSocket, const std::vector<unsigned char>& data) {
    // 验证用户身份
    std::string username;
    {
        std::lock_guard<std::mutex> lock(clientsMutex_);
        auto it = clients_.find(clientSocket);
        if (it == clients_.end() || !it->second.authenticated) {
            return;
        }
        username = it->second.username;
    }

    // 解析: messageId
    size_t pos = 0;
    std::string messageId;
    if (!unpackString(data, pos, messageId)) {
        return;
    }

    if (markMessageRead(messageId)) {
        logMessage(LOG_DEBUG, "Message %s marked as read by %s", messageId.c_str(), username.c_str());
    }
}