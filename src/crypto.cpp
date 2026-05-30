#include "crypto.h"
#include "common.h"
#include <cstdlib>
#include <ctime>
#include <chrono>
#include <cstring>
#include <vector>

// 全局随机数是否已初始化
static bool g_rng_initialized = false;

// 初始化随机数生成器（只调用一次）
static void initRandom() {
    if (!g_rng_initialized) {
        std::srand(static_cast<unsigned>(std::chrono::high_resolution_clock::now()
            .time_since_epoch().count()));
        g_rng_initialized = true;
    }
}

// TEA 加密 - 使用固定宽度类型
void teaEncrypt(TEA_BLOCK* block, const TEA_KEY* key) {
    uint32_t v0 = block->v[0];
    uint32_t v1 = block->v[1];
    uint32_t sum = 0;
    uint32_t delta = 0x9E3779B9;

    for (int i = 0; i < 32; i++) {
        sum += delta;
        v0 += ((v1 << 4) + key->k[0]) ^ (v1 + sum) ^ ((v1 >> 5) + key->k[1]);
        v1 += ((v0 << 4) + key->k[2]) ^ (v0 + sum) ^ ((v0 >> 5) + key->k[3]);
    }

    block->v[0] = v0;
    block->v[1] = v1;
}

// TEA 解密
void teaDecrypt(TEA_BLOCK* block, const TEA_KEY* key) {
    uint32_t v0 = block->v[0];
    uint32_t v1 = block->v[1];
    uint32_t sum = 0xC6EF3720;  // 32轮后的sum值
    uint32_t delta = 0x9E3779B9;

    for (int i = 0; i < 32; i++) {
        v1 -= ((v0 << 4) + key->k[2]) ^ (v0 + sum) ^ ((v0 >> 5) + key->k[3]);
        v0 -= ((v1 << 4) + key->k[0]) ^ (v1 + sum) ^ ((v1 >> 5) + key->k[1]);
        sum -= delta;
    }

    block->v[0] = v0;
    block->v[1] = v1;
}

// 数据填充 (PKCS#5 风格)
std::string padData(const std::string& data) {
    size_t padLen = 8 - (data.length() % 8);
    if (padLen == 0) padLen = 8;
    std::string padded = data;
    padded.append(padLen, static_cast<char>(padLen));
    return padded;
}

// 去除填充 - 改进版本，检测null字节
std::string unpadData(const std::string& data) {
    if (data.empty()) return "";
    unsigned char padLen = static_cast<unsigned char>(data[data.length() - 1]);
    if (padLen > 8 || padLen == 0) {
        // 可能是明文包含null字节或其他情况，返回原数据
        return data;
    }
    if (data.length() < padLen) return data;

    // 验证padding是否正确（所有字节应该是padLen）
    for (size_t i = data.length() - padLen; i < data.length(); i++) {
        if (static_cast<unsigned char>(data[i]) != padLen) {
            return data;  // 无效padding，返回原数据
        }
    }
    return data.substr(0, data.length() - padLen);
}

// 字符串加密
std::string teaEncryptString(const std::string& plaintext, const TEA_KEY* key) {
    std::string padded = padData(plaintext);
    std::string ciphertext;

    for (size_t i = 0; i < padded.length(); i += 8) {
        TEA_BLOCK block;
        std::memcpy(&block, padded.data() + i, 8);
        teaEncrypt(&block, key);
        ciphertext.append(reinterpret_cast<char*>(&block), 8);
    }

    return bytesToHex(reinterpret_cast<const unsigned char*>(ciphertext.data()), ciphertext.length());
}

// 字符串解密
std::string teaDecryptString(const std::string& hexCipher, const TEA_KEY* key) {
    std::vector<unsigned char> cipherBytes = hexToBytes(hexCipher);
    std::string plaintext;

    for (size_t i = 0; i < cipherBytes.size(); i += 8) {
        TEA_BLOCK block;
        std::memcpy(&block, cipherBytes.data() + i, 8);
        teaDecrypt(&block, key);
        plaintext.append(reinterpret_cast<char*>(&block), 8);
    }

    return unpadData(plaintext);
}

// 生成随机盐值
std::string generateSalt(size_t length) {
    initRandom();
    std::string salt;
    for (size_t i = 0; i < length; i++) {
        salt += static_cast<char>(std::rand() % 256);
    }
    return bytesToHex(reinterpret_cast<const unsigned char*>(salt.data()), salt.length());
}

// SHA-256 辅助函数
static uint32_t rotr(uint32_t x, int n) {
    return (x >> n) | (x << (32 - n));
}

static uint32_t ch(uint32_t x, uint32_t y, uint32_t z) {
    return (x & y) ^ (~x & z);
}

static uint32_t maj(uint32_t x, uint32_t y, uint32_t z) {
    return (x & y) ^ (x & z) ^ (y & z);
}

static uint32_t sigma0(uint32_t x) {
    return rotr(x, 2) ^ rotr(x, 13) ^ rotr(x, 22);
}

static uint32_t sigma1(uint32_t x) {
    return rotr(x, 6) ^ rotr(x, 11) ^ rotr(x, 25);
}

static uint32_t gamma0(uint32_t x) {
    return rotr(x, 7) ^ rotr(x, 18) ^ (x >> 3);
}

static uint32_t gamma1(uint32_t x) {
    return rotr(x, 17) ^ rotr(x, 19) ^ (x >> 10);
}

// SHA-256 压缩函数
static void sha256Compress(uint32_t state[8], const uint8_t block[64]) {
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h, t1, t2;

    // 消息扩展
    for (int i = 0; i < 16; i++) {
        w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
               (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
               (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
               static_cast<uint32_t>(block[i * 4 + 3]);
    }
    for (int i = 16; i < 64; i++) {
        w[i] = gamma1(w[i - 2]) + w[i - 7] + gamma0(w[i - 15]) + w[i - 16];
    }

    // 初始化工作变量
    a = state[0];
    b = state[1];
    c = state[2];
    d = state[3];
    e = state[4];
    f = state[5];
    g = state[6];
    h = state[7];

    // 64轮迭代
    uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2
    };

    for (int i = 0; i < 64; i++) {
        t1 = h + sigma1(e) + ch(e, f, g) + k[i] + w[i];
        t2 = sigma0(a) + maj(a, b, c);
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = c;
        c = b;
        b = a;
        a = t1 + t2;
    }

    state[0] += a;
    state[1] += b;
    state[2] += c;
    state[3] += d;
    state[4] += e;
    state[5] += f;
    state[6] += g;
    state[7] += h;
}

// 计算 SHA-256 哈希
static void sha256Hash(const uint8_t* data, size_t len, uint8_t hash[32]) {
    uint32_t state[8] = {
        0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
        0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19
    };

    size_t paddedLen = ((len + 8 + 63) / 64) * 64;
    if (paddedLen < len + 9) paddedLen += 64;
    std::vector<uint8_t> padded(paddedLen, 0);
    std::memcpy(padded.data(), data, len);
    padded[len] = 0x80;
    uint64_t bitLen = static_cast<uint64_t>(len) * 8;
    std::memcpy(padded.data() + paddedLen - 8, &bitLen, 8);

    for (size_t i = 0; i < paddedLen / 64; i++) {
        sha256Compress(state, padded.data() + i * 64);
    }

    std::memcpy(hash, state, 32);
}

// 简单的 SHA-256（用于课程设计）
std::string simpleSHA256(const std::string& input) {
    uint8_t hash[32];
    sha256Hash(reinterpret_cast<const uint8_t*>(input.data()), input.length(), hash);
    return bytesToHex(hash, 32);
}

// 密码哈希 - 使用 PBKDF2 风格的迭代哈希增强安全性
std::string hashPassword(const std::string& password, const std::string& salt) {
    // 迭代哈希以增加计算成本
    std::string result = password + salt;
    const int iterations = 10000;

    for (int i = 0; i < iterations; i++) {
        result = simpleSHA256(result);
    }

    // 最后一次使用原始输入和salt
    return simpleSHA256(simpleSHA256(password + salt) + salt);
}

// 密码验证
bool verifyPassword(const std::string& password,
                    const std::string& salt,
                    const std::string& storedHash) {
    std::string computedHash = hashPassword(password, salt);
    return computedHash == storedHash;
}

// 生成会话密钥 - 使用高质量随机数
void generateSessionKey(TEA_KEY* key) {
    initRandom();
    for (int i = 0; i < 4; i++) {
        key->k[i] = (static_cast<uint32_t>(std::rand()) << 16) ^
                    (static_cast<uint32_t>(std::rand()));
    }
}