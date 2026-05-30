#ifndef CRYPTO_H
#define CRYPTO_H

#include <string>
#include <cstdint>
#include <cstring>
#include <cstddef>

// TEA 数据结构 - 使用固定宽度类型确保跨平台兼容
struct TEA_BLOCK {
    uint32_t v[2];
};

struct TEA_KEY {
    uint32_t k[4];
};

// TEA 加密/解密
void teaEncrypt(TEA_BLOCK* block, const TEA_KEY* key);
void teaDecrypt(TEA_BLOCK* block, const TEA_KEY* key);

// 字符串加密/解密
std::string teaEncryptString(const std::string& plaintext, const TEA_KEY* key);
std::string teaDecryptString(const std::string& hexCipher, const TEA_KEY* key);

// 数据填充/去填充
std::string padData(const std::string& data);
std::string unpadData(const std::string& data);

// 盐值生成
std::string generateSalt(size_t length = 16);

// 密码哈希 (简化 SHA-256)
std::string hashPassword(const std::string& password, const std::string& salt);

// 密码验证
bool verifyPassword(const std::string& password,
                    const std::string& salt,
                    const std::string& storedHash);

// 生成会话密钥
void generateSessionKey(TEA_KEY* key);

#endif // CRYPTO_H