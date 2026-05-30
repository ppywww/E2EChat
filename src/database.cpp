#include "database.h"
#include "common.h"
#include <fstream>
#include <sstream>
#include <map>

#ifdef _WIN32
    #include <mysql.h>
#else
    #include <mysql/mysql.h>
#endif

// 数据库类
class Database {
private:
    MYSQL* conn_;
    std::mutex mutex_;
    bool connected_;

    bool executeSQL(const std::string& sql);
    MYSQL_RES* querySQL(const std::string& sql);
    
    std::string escapeString(const std::string& str) {
        if (conn_ == nullptr) return str;
        char* buffer = new char[str.length() * 2 + 1];
        unsigned long len = mysql_real_escape_string(conn_, buffer, str.c_str(), str.length());
        std::string result(buffer, len);
        delete[] buffer;
        return result;
    }

public:
    Database();
    ~Database();

    bool initDatabase();
    bool registerUser(const std::string& username,
                      const std::string& passwordHash,
                      const std::string& salt);
    bool getUserByUsername(const std::string& username, User& user);
    bool userExists(const std::string& username);

    // 消息相关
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
};

// 全局数据库实例
static Database* g_database = nullptr;

// 构造函数
Database::Database() : conn_(nullptr), connected_(false) {}

// 析构函数
Database::~Database() {
    if (conn_ != nullptr) {
        mysql_close(conn_);
        conn_ = nullptr;
    }
}

// 执行SQL（无结果集）
bool Database::executeSQL(const std::string& sql) {
    if (!connected_) {
        logMessage(LOG_ERROR, "Database not connected");
        return false;
    }

    if (mysql_query(conn_, sql.c_str()) != 0) {
        logMessage(LOG_ERROR, "SQL error: %s", mysql_error(conn_));
        return false;
    }
    return true;
}

// 查询SQL（有结果集）
MYSQL_RES* Database::querySQL(const std::string& sql) {
    if (!connected_) {
        logMessage(LOG_ERROR, "Database not connected");
        return nullptr;
    }

    if (mysql_query(conn_, sql.c_str()) != 0) {
        logMessage(LOG_ERROR, "SQL query error: %s", mysql_error(conn_));
        return nullptr;
    }
    return mysql_store_result(conn_);
}

// 初始化数据库
bool Database::initDatabase() {
    std::lock_guard<std::mutex> lock(mutex_);

    // 初始化MySQL
    conn_ = mysql_init(nullptr);
    if (conn_ == nullptr) {
        logMessage(LOG_ERROR, "mysql_init failed");
        return false;
    }

    // 设置连接选项
    unsigned int timeout = 5;
    mysql_options(conn_, MYSQL_OPT_CONNECT_TIMEOUT, &timeout);

    // 连接数据库
    if (mysql_real_connect(conn_,
        Config::DB_HOST.c_str(),
        Config::DB_USER.c_str(),
        Config::DB_PASS.c_str(),
        nullptr,
        Config::DB_PORT,
        nullptr, 0) == nullptr) {
        logMessage(LOG_ERROR, "Failed to connect to database: %s", mysql_error(conn_));
        return false;
    }

    connected_ = true;

    // 设置字符集为UTF8
    executeSQL("SET NAMES utf8mb4");

    // 创建数据库（如果不存在）
    std::string createDbSql = "CREATE DATABASE IF NOT EXISTS " + Config::DB_NAME + " CHARACTER SET utf8mb4 COLLATE utf8mb4_unicode_ci";
    if (!executeSQL(createDbSql)) {
        logMessage(LOG_ERROR, "Failed to create database");
        return false;
    }

    // 选择数据库
    if (!executeSQL("USE " + Config::DB_NAME)) {
        logMessage(LOG_ERROR, "Failed to select database");
        return false;
    }

    // 创建用户表
    std::string createUsersTable = R"(
        CREATE TABLE IF NOT EXISTS users (
            id INT PRIMARY KEY AUTO_INCREMENT,
            username VARCHAR(50) UNIQUE NOT NULL,
            password_hash VARCHAR(64) NOT NULL,
            salt VARCHAR(32) NOT NULL,
            create_time BIGINT NOT NULL,
            INDEX idx_username (username)
        ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci
    )";

    if (!executeSQL(createUsersTable)) {
        logMessage(LOG_ERROR, "Failed to create users table");
        return false;
    }

    // 创建消息表
    std::string createMessagesTable = R"(
        CREATE TABLE IF NOT EXISTS messages (
            id INT PRIMARY KEY AUTO_INCREMENT,
            sender VARCHAR(50) NOT NULL,
            receiver VARCHAR(50) NOT NULL,
            encrypted_content TEXT NOT NULL,
            timestamp BIGINT NOT NULL,
            message_id VARCHAR(64) UNIQUE NOT NULL,
            delivered TINYINT DEFAULT 0,
            `read` TINYINT DEFAULT 0,
            create_time BIGINT NOT NULL,
            INDEX idx_sender (sender),
            INDEX idx_receiver (receiver),
            INDEX idx_timestamp (timestamp),
            INDEX idx_message_id (message_id)
        ) ENGINE=InnoDB DEFAULT CHARSET=utf8mb4 COLLATE=utf8mb4_unicode_ci
    )";

    if (!executeSQL(createMessagesTable)) {
        logMessage(LOG_ERROR, "Failed to create messages table");
        return false;
    }

    logMessage(LOG_INFO, "MariaDB database initialized successfully");
    return true;
}

// 用户注册
bool Database::registerUser(const std::string& username,
                      const std::string& passwordHash,
                      const std::string& salt) {
    std::lock_guard<std::mutex> lock(mutex_);

    // 检查是否已存在（不调用 userExists 避免死锁）
    std::ostringstream check_oss;
    check_oss << "SELECT COUNT(*) FROM users WHERE username = '"
              << escapeString(username) << "'";
    MYSQL_RES* check_res = querySQL(check_oss.str());
    bool exists = false;
    if (check_res != nullptr) {
        MYSQL_ROW row = mysql_fetch_row(check_res);
        exists = (row != nullptr && std::stoi(row[0]) > 0);
        mysql_free_result(check_res);
    }
    
    if (exists) {
        return false;
    }

    std::ostringstream oss;
    oss << "INSERT INTO users (username, password_hash, salt, create_time) VALUES ('"
        << escapeString(username) << "', '"
        << escapeString(passwordHash) << "', '"
        << escapeString(salt) << "', "
        << getCurrentTimestamp() << ")";

    if (!executeSQL(oss.str())) {
        logMessage(LOG_ERROR, "Failed to register user: %s", username.c_str());
        return false;
    }

    logMessage(LOG_INFO, "User registered: %s", username.c_str());
    return true;
}

// 查询用户
bool Database::getUserByUsername(const std::string& username, User& user) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "SELECT username, password_hash, salt, create_time FROM users WHERE username = '"
        << escapeString(username) << "'";

    MYSQL_RES* res = querySQL(oss.str());
    if (res == nullptr) {
        return false;
    }

    MYSQL_ROW row = mysql_fetch_row(res);
    if (row == nullptr) {
        mysql_free_result(res);
        return false;
    }

    user.username = row[0] ? row[0] : "";
    user.passwordHash = row[1] ? row[1] : "";
    user.salt = row[2] ? row[2] : "";
    user.createTime = row[3] ? static_cast<uint64_t>(std::stoll(row[3])) : 0;

    mysql_free_result(res);
    return true;
}

// 检查用户是否存在
bool Database::userExists(const std::string& username) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "SELECT COUNT(*) FROM users WHERE username = '"
        << escapeString(username) << "'";

    MYSQL_RES* res = querySQL(oss.str());
    if (res == nullptr) {
        return false;
    }

    MYSQL_ROW row = mysql_fetch_row(res);
    bool exists = (row != nullptr && std::stoi(row[0]) > 0);

    mysql_free_result(res);
    return exists;
}

// 便捷函数实现
bool initDatabase(const std::string& dbPath) {
    if (g_database != nullptr) {
        delete g_database;
    }
    g_database = new Database();
    return g_database->initDatabase();
}

bool registerUser(const std::string& username,
                  const std::string& passwordHash,
                  const std::string& salt) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->registerUser(username, passwordHash, salt);
}

bool getUserByUsername(const std::string& username, User& user) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->getUserByUsername(username, user);
}

bool userExists(const std::string& username) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->userExists(username);
}

// 保存消息
bool saveMessage(const std::string& sender,
                 const std::string& receiver,
                 const std::string& encryptedContent,
                 const std::string& messageId) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->saveMessage(sender, receiver, encryptedContent, messageId);
}

// 获取两个用户之间的消息
bool getMessages(const std::string& user1,
                 const std::string& user2,
                 std::vector<Message>& messages,
                 int limit) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->getMessages(user1, user2, messages, limit);
}

// 获取未读消息
bool getUnreadMessages(const std::string& username,
                       std::vector<Message>& messages) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->getUnreadMessages(username, messages);
}

// 标记消息已送达
bool markMessageDelivered(const std::string& messageId) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->markMessageDelivered(messageId);
}

// 标记消息已读
bool markMessageRead(const std::string& messageId) {
    if (g_database == nullptr) {
        return false;
    }
    return g_database->markMessageRead(messageId);
}

// 消息相关函数实现
bool Database::saveMessage(const std::string& sender,
                          const std::string& receiver,
                          const std::string& encryptedContent,
                          const std::string& messageId) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "INSERT INTO messages (sender, receiver, encrypted_content, timestamp, message_id, delivered, `read`, create_time) VALUES ('"
        << escapeString(sender) << "', '"
        << escapeString(receiver) << "', '"
        << escapeString(encryptedContent) << "', "
        << getCurrentTimestamp() << ", '"
        << escapeString(messageId) << "', 0, 0, "
        << getCurrentTimestamp() << ")";

    if (!executeSQL(oss.str())) {
        logMessage(LOG_ERROR, "Failed to save message: %s", messageId.c_str());
        return false;
    }

    logMessage(LOG_DEBUG, "Message saved: %s from %s to %s", messageId.c_str(), sender.c_str(), receiver.c_str());
    return true;
}

bool Database::getMessages(const std::string& user1,
                           const std::string& user2,
                           std::vector<Message>& messages,
                           int limit) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "SELECT id, sender, receiver, encrypted_content, timestamp, message_id, delivered, `read`, create_time "
        << "FROM messages WHERE (sender = '"
        << escapeString(user1) << "' AND receiver = '"
        << escapeString(user2) << "') OR (sender = '"
        << escapeString(user2) << "' AND receiver = '"
        << escapeString(user1) << "') ORDER BY timestamp ASC LIMIT " << limit;

    MYSQL_RES* res = querySQL(oss.str());
    if (res == nullptr) {
        return false;
    }

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        Message msg;
        msg.id = row[0] ? static_cast<int64_t>(std::stoll(row[0])) : 0;
        msg.sender = row[1] ? row[1] : "";
        msg.receiver = row[2] ? row[2] : "";
        msg.encryptedContent = row[3] ? row[3] : "";
        msg.timestamp = row[4] ? static_cast<uint64_t>(std::stoll(row[4])) : 0;
        msg.messageId = row[5] ? row[5] : "";
        msg.delivered = row[6] ? std::stoi(row[6]) : 0;
        msg.read = row[7] ? std::stoi(row[7]) : 0;
        msg.createTime = row[8] ? static_cast<uint64_t>(std::stoll(row[8])) : 0;
        messages.push_back(msg);
    }

    mysql_free_result(res);
    return true;
}

bool Database::getUnreadMessages(const std::string& username,
                               std::vector<Message>& messages) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "SELECT id, sender, receiver, encrypted_content, timestamp, message_id, delivered, `read`, create_time "
        << "FROM messages WHERE receiver = '"
        << escapeString(username) << "' AND `read` = 0 ORDER BY timestamp ASC";

    MYSQL_RES* res = querySQL(oss.str());
    if (res == nullptr) {
        return false;
    }

    MYSQL_ROW row;
    while ((row = mysql_fetch_row(res)) != nullptr) {
        Message msg;
        msg.id = row[0] ? static_cast<int64_t>(std::stoll(row[0])) : 0;
        msg.sender = row[1] ? row[1] : "";
        msg.receiver = row[2] ? row[2] : "";
        msg.encryptedContent = row[3] ? row[3] : "";
        msg.timestamp = row[4] ? static_cast<uint64_t>(std::stoll(row[4])) : 0;
        msg.messageId = row[5] ? row[5] : "";
        msg.delivered = row[6] ? std::stoi(row[6]) : 0;
        msg.read = row[7] ? std::stoi(row[7]) : 0;
        msg.createTime = row[8] ? static_cast<uint64_t>(std::stoll(row[8])) : 0;
        messages.push_back(msg);
    }

    mysql_free_result(res);
    return true;
}

bool Database::markMessageDelivered(const std::string& messageId) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "UPDATE messages SET delivered = 1 WHERE message_id = '"
        << escapeString(messageId) << "'";

    return executeSQL(oss.str());
}

bool Database::markMessageRead(const std::string& messageId) {
    std::lock_guard<std::mutex> lock(mutex_);

    std::ostringstream oss;
    oss << "UPDATE messages SET `read` = 1 WHERE message_id = '"
        << escapeString(messageId) << "'";

    return executeSQL(oss.str());
}

