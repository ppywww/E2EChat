#ifndef COMMON_H
#define COMMON_H

#include <string>
#include <vector>
#include <cstdint>
#include <cstdarg>
#include <ctime>
#include <cstdio>
#include <iostream>
#include <sstream>
#include <iomanip>

#ifdef _WIN32
    #include <winsock2.h>
    #include <ws2tcpip.h>
    #include <windows.h>
    #pragma comment(lib, "ws2_32.lib")
    typedef int socklen_t;
#else
    #include <sys/socket.h>
    #include <netinet/in.h>
    #include <arpa/inet.h>
    #include <unistd.h>
    typedef int SOCKET;
    #define INVALID_SOCKET (-1)
    #define SOCKET_ERROR (-1)
    #define closesocket close
#endif

// 日志级别
enum LogLevel {
    LOG_DEBUG = 0,
    LOG_INFO = 1,
    LOG_WARN = 2,
    LOG_ERROR = 3
};

// 配置常量
namespace Config {
    constexpr int SERVER_PORT = 8888;
    constexpr int BUFFER_SIZE = 4096;
    constexpr int HEARTBEAT_INTERVAL = 30;
    constexpr int HEARTBEAT_TIMEOUT = 60;
    constexpr size_t MAX_USERNAME_LEN = 50;
    constexpr size_t MIN_PASSWORD_LEN = 6;
    const std::string DATABASE_PATH = "database/e2echat.db";
    
    // MariaDB 数据库配置
    const std::string DB_HOST = "localhost";
    constexpr int DB_PORT = 3306;
    const std::string DB_USER = "root";
    const std::string DB_PASS = "123456";
    const std::string DB_NAME = "e2echat";
}

// 设置控制台 UTF-8 编码
void setupConsole();

// 日志输出
void logMessage(LogLevel level, const char* format, ...);

// 初始化/清理网络
bool initNetwork();
void cleanupNetwork();

// 字节序转换
uint32_t htonl_safe(uint32_t hostlong);
uint32_t ntohl_safe(uint32_t netlong);
uint16_t htons_safe(uint16_t hostshort);
uint16_t ntohs_safe(uint16_t netshort);

// 十六进制转换
std::string bytesToHex(const unsigned char* data, size_t len);
std::vector<unsigned char> hexToBytes(const std::string& hex);
unsigned char hexCharToInt(char c);

// 时间工具
uint64_t getCurrentTimestamp();
std::string formatTime(uint64_t timestamp);

// 字符串工具
std::string trim(const std::string& str);

#endif // COMMON_H