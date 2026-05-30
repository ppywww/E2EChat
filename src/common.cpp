#include "common.h"

// 设置控制台 UTF-8 编码
void setupConsole() {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);
#endif
}

// 日志输出实现
void logMessage(LogLevel level, const char* format, ...) {
    const char* levelStr[] = {"[DEBUG]", "[INFO]", "[WARN]", "[ERROR]"};

    // 获取当前时间
    time_t now = time(nullptr);
    char timeStr[32];
    strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", localtime(&now));

    char buffer[1024];
    va_list args;
    va_start(args, format);
    vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    printf("%s %s %s\n", timeStr, levelStr[level], buffer);
}

// 初始化网络
bool initNetwork() {
#ifdef _WIN32
    WSADATA wsaData;
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return false;
    }
#endif
    return true;
}

// 清理网络
void cleanupNetwork() {
#ifdef _WIN32
    WSACleanup();
#endif
}

// 字节序转换实现
uint32_t htonl_safe(uint32_t hostlong) {
    return htonl(hostlong);
}

uint32_t ntohl_safe(uint32_t netlong) {
    return ntohl(netlong);
}

uint16_t htons_safe(uint16_t hostshort) {
    return htons(hostshort);
}

uint16_t ntohs_safe(uint16_t netshort) {
    return ntohs(netshort);
}

// 十六进制字符转整数
unsigned char hexCharToInt(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 0;
}

// 字节数组转十六进制字符串
std::string bytesToHex(const unsigned char* data, size_t len) {
    std::string hex;
    const char hexChars[] = "0123456789abcdef";
    for (size_t i = 0; i < len; i++) {
        hex += hexChars[data[i] >> 4];
        hex += hexChars[data[i] & 0x0F];
    }
    return hex;
}

// 十六进制字符串转字节数组
std::vector<unsigned char> hexToBytes(const std::string& hex) {
    std::vector<unsigned char> bytes;
    for (size_t i = 0; i + 1 < hex.length(); i += 2) {
        unsigned char byte = (hexCharToInt(hex[i]) << 4) | hexCharToInt(hex[i + 1]);
        bytes.push_back(byte);
    }
    return bytes;
}

// 获取当前时间戳
uint64_t getCurrentTimestamp() {
    return static_cast<uint64_t>(time(nullptr));
}

// 格式化时间
std::string formatTime(uint64_t timestamp) {
    time_t t = static_cast<time_t>(timestamp);
    char buffer[32];
    strftime(buffer, sizeof(buffer), "%Y-%m-%d %H:%M:%S", localtime(&t));
    return std::string(buffer);
}

// 去除字符串首尾的空白字符
std::string trim(const std::string& str) {
    if (str.empty()) return str;
    size_t start = str.find_first_not_of(" \t\n\r");
    size_t end = str.find_last_not_of(" \t\n\r");
    if (start == std::string::npos) return "";
    return str.substr(start, end - start + 1);
}