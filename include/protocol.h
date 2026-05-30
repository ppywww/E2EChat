#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <string>
#include <vector>
#include <cstdint>
#include "common.h"

// 消息类型
enum MessageType {
    MSG_LOGIN_REQUEST = 0x01,
    MSG_LOGIN_RESPONSE = 0x02,
    MSG_REGISTER_REQUEST = 0x03,
    MSG_REGISTER_RESPONSE = 0x04,
    MSG_CHAT_MESSAGE = 0x05,
    MSG_MESSAGE_ACK = 0x06,
    MSG_USER_LIST_QUERY = 0x07,
    MSG_USER_LIST_RESPONSE = 0x08,
    MSG_LOGOUT = 0x09,
    MSG_HEARTBEAT = 0xFF,
    MSG_HISTORY_REQUEST = 0x10,
    MSG_HISTORY_RESPONSE = 0x11,
    MSG_MARK_READ = 0x12,
    MSG_GET_SALT_REQUEST = 0x13,
    MSG_GET_SALT_RESPONSE = 0x14
};

// ChatMessage 结构
struct ChatMessage {
    std::string sender;
    std::string receiver;
    std::string encryptedContent;
    uint64_t timestamp;
    uint64_t messageId;
};

// TLV 打包/解包
std::vector<unsigned char> packMessage(MessageType type, const std::vector<unsigned char>& value);
bool unpackMessage(const std::vector<unsigned char>& data, MessageType& type, std::vector<unsigned char>& value);

// Socket 发送/接收
bool sendMessage(SOCKET sock, MessageType type, const std::vector<unsigned char>& value);
bool recvMessage(SOCKET sock, MessageType& type, std::vector<unsigned char>& value);

// ChatMessage 序列化
std::vector<unsigned char> packChatMessage(const ChatMessage& msg);
bool unpackChatMessage(const std::vector<unsigned char>& data, ChatMessage& msg);

// 字符串打包/解包
std::vector<unsigned char> packString(const std::string& str);
bool unpackString(const std::vector<unsigned char>& data, size_t& pos, std::string& str);

// 响应消息构建
std::vector<unsigned char> buildResponse(bool success, const std::string& message);

// 注册响应消息构建（包含盐值）
std::vector<unsigned char> buildRegisterResponse(bool success, const std::string& message, const std::string& salt = "");

// 解析注册响应
bool unpackRegisterResponse(const std::vector<unsigned char>& data, bool& success, std::string& message, std::string& salt);

// 历史消息打包/解包
std::vector<unsigned char> packHistoryResponse(const std::vector<ChatMessage>& messages);
bool unpackHistoryResponse(const std::vector<unsigned char>& data, std::vector<ChatMessage>& messages);

#endif // PROTOCOL_H