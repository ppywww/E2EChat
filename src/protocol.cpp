#include "protocol.h"

// TLV 打包: Type(2) + Length(4) + Value(变长)
std::vector<unsigned char> packMessage(MessageType type, const std::vector<unsigned char>& value) {
    std::vector<unsigned char> packet;

    // 添加 Type (2字节, 大端序)
    packet.push_back(static_cast<unsigned char>(type >> 8));
    packet.push_back(static_cast<unsigned char>(type & 0xFF));

    // 添加 Length (4字节, 大端序)
    uint32_t len = static_cast<uint32_t>(value.size());
    packet.push_back(static_cast<unsigned char>((len >> 24) & 0xFF));
    packet.push_back(static_cast<unsigned char>((len >> 16) & 0xFF));
    packet.push_back(static_cast<unsigned char>((len >> 8) & 0xFF));
    packet.push_back(static_cast<unsigned char>(len & 0xFF));

    // 添加 Value
    packet.insert(packet.end(), value.begin(), value.end());

    return packet;
}

// TLV 解包
bool unpackMessage(const std::vector<unsigned char>& data, MessageType& type, std::vector<unsigned char>& value) {
    if (data.size() < 6) return false;

    // 解析 Type
    type = static_cast<MessageType>((data[0] << 8) | data[1]);

    // 解析 Length
    uint32_t len = (data[2] << 24) | (data[3] << 16) | (data[4] << 8) | data[5];

    // 检查数据完整性
    if (data.size() < 6 + len) return false;

    // 提取 Value
    value.assign(data.begin() + 6, data.begin() + 6 + len);

    return true;
}

// 序列化 ChatMessage
std::vector<unsigned char> packChatMessage(const ChatMessage& msg) {
    std::vector<unsigned char> data;

    // sender_len(2) + sender
    uint16_t senderLen = static_cast<uint16_t>(msg.sender.length());
    data.push_back(static_cast<unsigned char>(senderLen >> 8));
    data.push_back(static_cast<unsigned char>(senderLen & 0xFF));
    data.insert(data.end(), msg.sender.begin(), msg.sender.end());

    // receiver_len(2) + receiver
    uint16_t receiverLen = static_cast<uint16_t>(msg.receiver.length());
    data.push_back(static_cast<unsigned char>(receiverLen >> 8));
    data.push_back(static_cast<unsigned char>(receiverLen & 0xFF));
    data.insert(data.end(), msg.receiver.begin(), msg.receiver.end());

    // content_len(4) + encryptedContent
    uint32_t contentLen = static_cast<uint32_t>(msg.encryptedContent.length());
    data.push_back(static_cast<unsigned char>((contentLen >> 24) & 0xFF));
    data.push_back(static_cast<unsigned char>((contentLen >> 16) & 0xFF));
    data.push_back(static_cast<unsigned char>((contentLen >> 8) & 0xFF));
    data.push_back(static_cast<unsigned char>(contentLen & 0xFF));
    data.insert(data.end(), msg.encryptedContent.begin(), msg.encryptedContent.end());

    // timestamp(8)
    uint64_t ts = msg.timestamp;
    for (int i = 7; i >= 0; i--) {
        data.push_back(static_cast<unsigned char>((ts >> (i * 8)) & 0xFF));
    }

    // messageId(8)
    uint64_t id = msg.messageId;
    for (int i = 7; i >= 0; i--) {
        data.push_back(static_cast<unsigned char>((id >> (i * 8)) & 0xFF));
    }

    return data;
}

// 反序列化 ChatMessage
bool unpackChatMessage(const std::vector<unsigned char>& data, ChatMessage& msg) {
    size_t pos = 0;

    // 读取 sender
    if (pos + 2 > data.size()) return false;
    uint16_t senderLen = (data[pos] << 8) | data[pos + 1];
    pos += 2;
    if (pos + senderLen > data.size()) return false;
    msg.sender.assign(data.begin() + pos, data.begin() + pos + senderLen);
    pos += senderLen;

    // 读取 receiver
    if (pos + 2 > data.size()) return false;
    uint16_t receiverLen = (data[pos] << 8) | data[pos + 1];
    pos += 2;
    if (pos + receiverLen > data.size()) return false;
    msg.receiver.assign(data.begin() + pos, data.begin() + pos + receiverLen);
    pos += receiverLen;

    // 读取 encryptedContent
    if (pos + 4 > data.size()) return false;
    uint32_t contentLen = (data[pos] << 24) | (data[pos + 1] << 16) |
                          (data[pos + 2] << 8) | data[pos + 3];
    pos += 4;
    if (pos + contentLen > data.size()) return false;
    msg.encryptedContent.assign(data.begin() + pos, data.begin() + pos + contentLen);
    pos += contentLen;

    // 读取 timestamp
    if (pos + 8 > data.size()) return false;
    msg.timestamp = 0;
    for (int i = 0; i < 8; i++) {
        msg.timestamp = (msg.timestamp << 8) | data[pos + i];
    }
    pos += 8;

    // 读取 messageId
    if (pos + 8 > data.size()) return false;
    msg.messageId = 0;
    for (int i = 0; i < 8; i++) {
        msg.messageId = (msg.messageId << 8) | data[pos + i];
    }

    return true;
}

// 打包字符串 (长度前缀2字节 + 内容)
std::vector<unsigned char> packString(const std::string& str) {
    std::vector<unsigned char> data;
    uint16_t len = static_cast<uint16_t>(str.length());
    data.push_back(static_cast<unsigned char>(len >> 8));
    data.push_back(static_cast<unsigned char>(len & 0xFF));
    data.insert(data.end(), str.begin(), str.end());
    return data;
}

// 解包字符串
bool unpackString(const std::vector<unsigned char>& data, size_t& pos, std::string& str) {
    if (pos + 2 > data.size()) return false;
    uint16_t len = (data[pos] << 8) | data[pos + 1];
    pos += 2;
    if (pos + len > data.size()) return false;
    str.assign(data.begin() + pos, data.begin() + pos + len);
    pos += len;
    return true;
}

// 构建响应消息
std::vector<unsigned char> buildResponse(bool success, const std::string& message) {
    std::vector<unsigned char> data;
    data.push_back(success ? 1 : 0);
    std::vector<unsigned char> msgData = packString(message);
    data.insert(data.end(), msgData.begin(), msgData.end());
    return data;
}

// 构建注册响应消息（包含盐值）
std::vector<unsigned char> buildRegisterResponse(bool success, const std::string& message, const std::string& salt) {
    std::vector<unsigned char> data;
    data.push_back(success ? 1 : 0);
    std::vector<unsigned char> msgData = packString(message);
    data.insert(data.end(), msgData.begin(), msgData.end());
    if (success && !salt.empty()) {
        std::vector<unsigned char> saltData = packString(salt);
        data.insert(data.end(), saltData.begin(), saltData.end());
    }
    return data;
}

// 解析注册响应
bool unpackRegisterResponse(const std::vector<unsigned char>& data, bool& success, std::string& message, std::string& salt) {
    if (data.empty()) return false;

    size_t pos = 0;
    success = data[pos++] == 1;

    if (!unpackString(data, pos, message)) return false;

    if (success && pos < data.size()) {
        if (!unpackString(data, pos, salt)) {
            salt.clear();  // 旧版本服务器可能不返回盐值
        }
    }
    return true;
}

// 带长度头的发送
bool sendMessage(SOCKET sock, MessageType type, const std::vector<unsigned char>& value) {
    std::vector<unsigned char> packet = packMessage(type, value);

    // 发送长度头 (4字节)
    uint32_t totalLen = static_cast<uint32_t>(packet.size());
    unsigned char header[4] = {
        static_cast<unsigned char>((totalLen >> 24) & 0xFF),
        static_cast<unsigned char>((totalLen >> 16) & 0xFF),
        static_cast<unsigned char>((totalLen >> 8) & 0xFF),
        static_cast<unsigned char>(totalLen & 0xFF)
    };

    if (send(sock, reinterpret_cast<const char*>(header), 4, 0) != 4) {
        return false;
    }

    // 发送数据包
    if (send(sock, reinterpret_cast<const char*>(packet.data()), static_cast<int>(packet.size()), 0) !=
        static_cast<int>(packet.size())) {
        return false;
    }

    return true;
}

// 带长度头的接收
bool recvMessage(SOCKET sock, MessageType& type, std::vector<unsigned char>& value) {
    // 不设置超时，避免误判为连接断开！
    // 让 recv 阻塞直到有数据或真正断开连接
#ifdef _WIN32
    // Windows：设置0超时表示无限等待
    DWORD timeout = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof(timeout));
#else
    // Linux：不设置超时选项，或者设置时间为0
    // 不调用 setsockopt，让它保持默认无限等待
#endif

    // 接收长度头 (4字节)
    unsigned char header[4];
    int received = recv(sock, reinterpret_cast<char*>(header), 4, 0);
    if (received != 4) {
        return false;
    }

    uint32_t totalLen = (header[0] << 24) | (header[1] << 16) |
                         (header[2] << 8) | header[3];

    if (totalLen == 0 || totalLen > Config::BUFFER_SIZE * 10) {
        return false;
    }

    // 接收完整数据包
    std::vector<unsigned char> packet(totalLen);
    size_t pos = 0;
    while (pos < totalLen) {
        received = recv(sock, reinterpret_cast<char*>(packet.data() + pos),
                        static_cast<int>(totalLen - pos), 0);
        if (received <= 0) {
            return false;
        }
        pos += received;
    }

    // 解包 TLV
    return unpackMessage(packet, type, value);
}

// 打包历史消息响应
std::vector<unsigned char> packHistoryResponse(const std::vector<ChatMessage>& messages) {
    std::vector<unsigned char> data;
    // 先写消息数量 (2字节)
    uint16_t count = static_cast<uint16_t>(messages.size());
    data.push_back(static_cast<unsigned char>(count >> 8));
    data.push_back(static_cast<unsigned char>(count & 0xFF));
    // 然后依次打包每个 ChatMessage
    for (const auto& msg : messages) {
        std::vector<unsigned char> msgData = packChatMessage(msg);
        data.insert(data.end(), msgData.begin(), msgData.end());
    }
    return data;
}

// 解包历史消息响应
bool unpackHistoryResponse(const std::vector<unsigned char>& data, std::vector<ChatMessage>& messages) {
    messages.clear();
    size_t pos = 0;
    if (pos + 2 > data.size()) return false;
    uint16_t count = (static_cast<uint16_t>(data[pos]) << 8) | data[pos + 1];
    pos += 2;
    for (uint16_t i = 0; i < count; ++i) {
        ChatMessage msg;
        // 直接用剩下的数据解包
        if (!unpackChatMessage(std::vector<unsigned char>(data.begin() + pos, data.end()), msg)) {
            return false;
        }
        messages.push_back(msg);
        // 计算这个 ChatMessage 占用的字节数
        size_t temp_pos = pos;
        // sender
        if (temp_pos + 2 > data.size()) return false;
        uint16_t sender_len = (data[temp_pos] << 8) | data[temp_pos + 1];
        temp_pos += 2 + sender_len;
        // receiver
        if (temp_pos + 2 > data.size()) return false;
        uint16_t receiver_len = (data[temp_pos] << 8) | data[temp_pos + 1];
        temp_pos += 2 + receiver_len;
        // encrypted_content
        if (temp_pos + 4 > data.size()) return false;
        uint32_t content_len = (data[temp_pos] << 24) | (data[temp_pos + 1] << 16) | 
                              (data[temp_pos + 2] << 8) | data[temp_pos + 3];
        temp_pos += 4 + content_len;
        // timestamp and messageId
        temp_pos += 8 + 8;
        pos = temp_pos;
    }
    return true;
}