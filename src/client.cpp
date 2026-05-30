#include "client.h"
#include <iostream>
#include <random>

Client::Client(const std::string& serverIP, int port)
    : serverIP_(serverIP), port_(port), authenticated_(false), running_(false),
      waitingForResponse_(false) {
    setupConsole();
    clientSocket_ = INVALID_SOCKET;

    sessionKey_.k[0] = 0x01234567;
    sessionKey_.k[1] = 0x89ABCDEF;
    sessionKey_.k[2] = 0xFEDCBA98;
    sessionKey_.k[3] = 0x76543210;
}

Client::~Client() {
    disconnect();
}

bool Client::connect() {
    clientSocket_ = socket(AF_INET, SOCK_STREAM, 0);
    if (clientSocket_ == INVALID_SOCKET) {
        return false;
    }

    sockaddr_in serverAddr;
    serverAddr.sin_family = AF_INET;
    serverAddr.sin_port = htons(port_);
    if (inet_pton(AF_INET, serverIP_.c_str(), &serverAddr.sin_addr) != 1) {
        closesocket(clientSocket_);
        clientSocket_ = INVALID_SOCKET;
        return false;
    }

    if (::connect(clientSocket_, (sockaddr*)&serverAddr, sizeof(serverAddr)) == SOCKET_ERROR) {
        closesocket(clientSocket_);
        clientSocket_ = INVALID_SOCKET;
        return false;
    }

    running_ = true;
    // 连接成功后立即启动接收线程！
    receiveThread_ = std::thread(&Client::receiveLoop, this);
    heartbeatThread_ = std::thread(&Client::heartbeatLoop, this);
    
    return true;
}

void Client::disconnect() {
    running_ = false;
    responseCV_.notify_all();

    if (receiveThread_.joinable()) {
        receiveThread_.join();
    }
    if (heartbeatThread_.joinable()) {
        heartbeatThread_.join();
    }
    if (clientSocket_ != INVALID_SOCKET) {
        closesocket(clientSocket_);
        clientSocket_ = INVALID_SOCKET;
    }
    authenticated_ = false;
    currentUser_.clear();
}

bool Client::registerUser(const std::string& username, const std::string& password) {
    std::lock_guard<std::mutex> lock(sessionMutex_);

    if (!isConnected()) {
        return false;
    }

    std::string salt = generateSalt();
    std::string hash = hashPassword(password, salt);
    std::vector<unsigned char> data = packAuthRequest(username, hash, salt);

    if (!sendMessage(clientSocket_, MSG_REGISTER_REQUEST, data)) {
        return false;
    }

    std::vector<unsigned char> response;
    if (!waitForResponse(MSG_REGISTER_RESPONSE, response)) {
        return false;
    }

    std::string msg;
    bool success = false;
    std::string returnedSalt;
    unpackRegisterResponse(response, success, msg, returnedSalt);

    if (success) {
        currentUser_ = username;
        authenticated_ = true;
        currentSalt_ = returnedSalt.empty() ? salt : returnedSalt;
        logMessage(LOG_INFO, "User %s registered successfully", username.c_str());
    }
    return success;
}

bool Client::login(const std::string& username, const std::string& password) {
    std::lock_guard<std::mutex> lock(sessionMutex_);

    if (!isConnected()) {
        logMessage(LOG_ERROR, "Login failed: not connected");
        return false;
    }

    // Step 1: Get salt
    std::vector<unsigned char> queryData = packString(username);
    if (!sendMessage(clientSocket_, MSG_GET_SALT_REQUEST, queryData)) {
        return false;
    }

    std::vector<unsigned char> saltResponse;
    if (!waitForResponse(MSG_GET_SALT_RESPONSE, saltResponse)) {
        return false;
    }

    size_t pos = 0;
    currentSalt_.clear();
    if (!unpackString(saltResponse, pos, currentSalt_) || currentSalt_.empty()) {
        logMessage(LOG_ERROR, "User %s doesn't exist", username.c_str());
        return false;
    }

    // Step 2: Login
    std::string hash = hashPassword(password, currentSalt_);
    std::vector<unsigned char> nameData = packString(username);
    std::vector<unsigned char> hashData = packString(hash);
    std::vector<unsigned char> loginData;
    loginData.insert(loginData.end(), nameData.begin(), nameData.end());
    loginData.insert(loginData.end(), hashData.begin(), hashData.end());

    if (!sendMessage(clientSocket_, MSG_LOGIN_REQUEST, loginData)) {
        return false;
    }

    std::vector<unsigned char> loginResponse;
    if (!waitForResponse(MSG_LOGIN_RESPONSE, loginResponse)) {
        return false;
    }

    std::string msg;
    bool success = false;
    std::string returnedSalt;
    unpackRegisterResponse(loginResponse, success, msg, returnedSalt);

    if (success) {
        currentUser_ = username;
        authenticated_ = true;
        if (!returnedSalt.empty()) {
            currentSalt_ = returnedSalt;
        }
        logMessage(LOG_INFO, "User %s logged in", username.c_str());
    }
    return success;
}

void Client::logout() {
    std::lock_guard<std::mutex> lock(sessionMutex_);
    if (isConnected() && authenticated_) {
        sendMessage(clientSocket_, MSG_LOGOUT, {});
    }
    authenticated_ = false;
    currentUser_.clear();
}

bool Client::sendChatMessage(const std::string& receiver, const std::string& message) {
    std::lock_guard<std::mutex> lock(sessionMutex_);

    if (!authenticated_) {
        return false;
    }

    std::string encrypted = teaEncryptString(message, &sessionKey_);
    ChatMessage msg;
    msg.sender = currentUser_;
    msg.receiver = receiver;
    msg.encryptedContent = encrypted;
    msg.timestamp = getCurrentTimestamp();
    
    static std::random_device rd;
    static std::mt19937_64 gen(rd());
    static std::uniform_int_distribution<uint64_t> dis(1, 1000000000);
    msg.messageId = (msg.timestamp << 32) | (dis(gen) & 0xFFFFFFFF);

    return sendMessage(clientSocket_, MSG_CHAT_MESSAGE, packChatMessage(msg));
}

std::vector<std::string> Client::getOnlineUsers() {
    std::vector<std::string> users;
    std::lock_guard<std::mutex> lock(sessionMutex_);

    if (!isConnected() || !authenticated_) {
        return users;
    }

    if (!sendMessage(clientSocket_, MSG_USER_LIST_QUERY, {})) {
        return users;
    }

    std::vector<unsigned char> response;
    if (!waitForResponse(MSG_USER_LIST_RESPONSE, response)) {
        return users;
    }

    size_t pos = 0;
    if (pos + 2 > response.size()) {
        return users;
    }

    uint16_t count = (static_cast<uint16_t>(response[pos]) << 8) | response[pos + 1];
    pos += 2;

    for (uint16_t i = 0; i < count; i++) {
        std::string username;
        if (unpackString(response, pos, username)) {
            if (username != currentUser_) {
                users.push_back(username);
            }
        }
    }
    return users;
}

bool Client::getChatHistory(const std::string& partner, std::vector<ChatMessage>& history, int limit) {
    history.clear();
    std::lock_guard<std::mutex> lock(sessionMutex_);
    if (!isConnected() || !authenticated_) {
        return false;
    }

    // 构建请求: partner + limit
    std::vector<unsigned char> data;
    std::vector<unsigned char> partnerData = packString(partner);
    data.insert(data.end(), partnerData.begin(), partnerData.end());
    data.push_back(static_cast<unsigned char>(limit));

    if (!sendMessage(clientSocket_, MSG_HISTORY_REQUEST, data)) {
        return false;
    }

    std::vector<unsigned char> response;
    if (!waitForResponse(MSG_HISTORY_RESPONSE, response)) {
        return false;
    }

    if (!unpackHistoryResponse(response, history)) {
        return false;
    }

    return true;
}

void Client::markMessageRead(const std::string& messageId) {}

bool Client::isConnected() const {
    return clientSocket_ != INVALID_SOCKET;
}

bool Client::isAuthenticated() const {
    return authenticated_;
}

std::string Client::getCurrentUser() const {
    return currentUser_;
}

TEA_KEY Client::getCurrentSessionKey() const {
    return sessionKey_;
}

bool Client::waitForResponse(MessageType type, std::vector<unsigned char>& response, int timeoutSec) {
    std::unique_lock<std::mutex> lock(responseMutex_);
    waitingForResponse_ = true;

    // 先检查是否已经有这个响应
    auto it = pendingResponses_.find(type);
    if (it != pendingResponses_.end()) {
        response = it->second;
        pendingResponses_.erase(it);
        waitingForResponse_ = false;
        return true;
    }

    // 等待响应
    bool got = responseCV_.wait_for(lock, std::chrono::seconds(timeoutSec), [this, &type, &response]() {
        auto it = pendingResponses_.find(type);
        if (it != pendingResponses_.end()) {
            response = it->second;
            pendingResponses_.erase(it);
            return true;
        }
        return !running_;
    });

    waitingForResponse_ = false;
    return got;
}

void Client::receiveLoop() {
    while (running_) {
        MessageType type;
        std::vector<unsigned char> data;
        
        if (!recvMessage(clientSocket_, type, data)) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }

        bool is_sync_response = false;
        {
            std::lock_guard<std::mutex> lock(responseMutex_);
            if (waitingForResponse_.load()) {
                pendingResponses_[type] = data;
                responseCV_.notify_all();
                is_sync_response = true;
            }
        }
        if (!is_sync_response) {
            handleServerMessage(type, data);
        }
    }
}

void Client::heartbeatLoop() {
    while (running_) {
        std::this_thread::sleep_for(std::chrono::seconds(Config::HEARTBEAT_INTERVAL));
        if (!running_) break;
        std::lock_guard<std::mutex> lock(sessionMutex_);
        if (authenticated_ && clientSocket_ != INVALID_SOCKET) {
            sendMessage(clientSocket_, MSG_HEARTBEAT, {});
        }
    }
}

void Client::handleServerMessage(MessageType type, const std::vector<unsigned char>& data) {
    switch (type) {
        case MSG_CHAT_MESSAGE: {
            ChatMessage msg;
            if (unpackChatMessage(data, msg)) {
                std::string decrypted = teaDecryptString(msg.encryptedContent, &sessionKey_);
                printf("\n[消息] %s: %s\n", msg.sender.c_str(), decrypted.c_str());
                fflush(stdout);
            }
            break;
        }
        case MSG_HEARTBEAT:
            sendMessage(clientSocket_, MSG_HEARTBEAT, {});
            break;
        default:
            // 不输出未处理类型的日志，避免干扰用户
            break;
    }
}

std::vector<unsigned char> Client::packAuthRequest(const std::string& username,
                                                    const std::string& passwordHash,
                                                    const std::string& salt) {
    std::vector<unsigned char> data;
    std::vector<unsigned char> nameData = packString(username);
    std::vector<unsigned char> hashData = packString(passwordHash);
    std::vector<unsigned char> saltData = packString(salt);
    data.insert(data.end(), nameData.begin(), nameData.end());
    data.insert(data.end(), hashData.begin(), hashData.end());
    data.insert(data.end(), saltData.begin(), saltData.end());
    return data;
}
