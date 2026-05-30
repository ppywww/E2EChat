#ifndef DATABASE_H
#define DATABASE_H

#include <string>
#include <vector>
#include <mutex>
#include "common.h"

// 用户结构
struct User {
    std::string username;
    std::string passwordHash;
    std::string salt;
    uint64_t createTime;
};

// 消息结构
struct Message {
    int64_t id;
    std::string sender;
    std::string receiver;
    std::string encryptedContent;
    uint64_t timestamp;
    std::string messageId;
    int delivered;
    int read;
    uint64_t createTime;
};

// 数据库便捷函数
bool initDatabase(const std::string& dbPath = Config::DATABASE_PATH);
bool registerUser(const std::string& username,
                  const std::string& passwordHash,
                  const std::string& salt);
bool getUserByUsername(const std::string& username, User& user);
bool userExists(const std::string& username);

// 消息相关函数
bool saveMessage(const std::string& sender,
                 const std::string& receiver,
                 const std::string& encryptedContent,
                 const std::string& messageId);
bool getMessages(const std::string& user1,
                 const std::string& user2,
                 std::vector<Message>& messages,
                 int limit = 50);
bool getUnreadMessages(const std::string& username,
                       std::vector<Message>& messages);
bool markMessageDelivered(const std::string& messageId);
bool markMessageRead(const std::string& messageId);

#endif // DATABASE_H