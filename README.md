# E2EChat - 端到端加密聊天系统

一个基于 C++ 和 MariaDB 的简单端到端加密聊天应用。

## 功能特性

- 用户注册与登录
- 在线用户查看
- 点对点聊天消息
- 聊天历史记录
- 消息加密存储
- 心跳保活

## 环境要求

- C++17 编译器（g++/clang++）
- MariaDB/MySQL 服务器
- libmysqlclient 开发库
- pthread

## 安装依赖

Ubuntu/Debian:

```bash
sudo apt install g++ libmysqlclient-dev mariadb-server
```

## 数据库配置

确保 MariaDB 已启动并创建数据库：

```bash
sudo mysql -u root -p
```

```sql
CREATE DATABASE e2echat;
CREATE USER IF NOT EXISTS 'e2echat'@'localhost' IDENTIFIED BY 'e2echat';
GRANT ALL PRIVILEGES ON e2echat.* TO 'e2echat'@'localhost';
FLUSH PRIVILEGES;
```

（默认配置在 include/common.h 中，可根据需要修改）

## 编译

```bash
make clean && make all
```

编译后的程序位于 build/ 目录下：

- build/server.exe - 服务器端
- build/client.exe - 客户端

## 使用

### 1. 启动服务器

```bash
./build/server.exe
```

### 2. 启动客户端（多个终端）

```bash
./build/client.exe
```

### 3. 使用客户端

- 选择注册或登录
- 登录后可以：
  1. 发送消息
  2. 查看在线用户
  3. 查看聊天历史
  4. 退出登录

## 项目结构

```
E2EChat/
├── include/          # 头文件
├── src/              # 源文件
├── build/            # 编译输出
└── Makefile          # 构建配置
```

## 加密算法介绍

本项目采用轻量级的加密算法组合，兼顾安全性与性能，设计思想参考了 AquaRegulator 项目中“分层处理、安全高效”的架构理念。

### 1. TEA (Tiny Encryption Algorithm)

TEA 是一种轻量级分组密码，具有以下特点：

- 密钥长度：128 位（4×32 位）
- 分组长度：64 位
- 迭代轮数：32 轮
- 使用增量常数：0x9E3779B9（黄金比例相关）

**核心实现（crypto.cpp 22-36）**：

```cpp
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
```

TEA 的设计符合“简单高效”原则，类似 AquaRegulator 中双速缓存的思想：用最小的计算开销实现足够的安全性，适合聊天这种实时性要求高的场景。

### 2. SHA-256

密码存储采用简化的 SHA-256 哈希算法，具有以下特点：

- 输出长度：256 位
- 迭代轮数：64 轮压缩
- 消息扩展：16→64 字
- 非线性变换：Σ0、Σ1、σ0、σ1、Ch、Maj

SHA-256 的迭代设计与生产者-消费者模式类似：前一轮的输出作为后一轮的输入，形成数据流处理链，确保单向不可逆。

### 3. 密码存储机制

采用“盐值 + 迭代哈希”的方案，类似双速缓存的安全增强思路：

1. 生成 16 字节随机盐值
2. 密码 + 盐值 进行 SHA-256 哈希
3. 重复迭代 10000 次，增加计算成本
4. 最后再组合一次盐值，强化混淆

**实现（crypto.cpp 242-254）**：

```cpp
std::string hashPassword(const std::string& password, const std::string& salt) {
    std::string result = password + salt;
    const int iterations = 10000;

    for (int i = 0; i < iterations; i++) {
        result = simpleSHA256(result);
    }

    return simpleSHA256(simpleSHA256(password + salt) + salt);
}
```

### 4. 消息加密流程

1. **数据填充**：采用 PKCS#5 风格填充，确保数据长度为 8 字节整数倍
2. **分组加密**：逐 8 字节分组使用 TEA 加密
3. **编码输出**：加密后的二进制数据转为 16 进制字符串存储/传输

这种分层处理思想与 AquaRegulator 中的模块化设计一致：将复杂任务拆分为填充、加密、编码等独立步骤，每个步骤职责明确、可测试。

##
