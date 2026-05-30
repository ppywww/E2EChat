# E2EChat Makefile
# Windows (MinGW-w64) / Linux compatible

CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -finput-charset=UTF-8 -fexec-charset=UTF-8 -Iinclude

# Windows 平台
ifeq ($(OS),Windows_NT)
    LDFLAGS = -lws2_32 -lmysqlclient
# Linux 平台
else
    LDFLAGS = -lpthread -lmysqlclient
endif

# 目录
SRC_DIR = src
BUILD_DIR = build
TEST_DIR = test

# 源文件
COMMON_SRC = $(SRC_DIR)/common.cpp
CRYPTO_SRC = $(SRC_DIR)/crypto.cpp
PROTOCOL_SRC = $(SRC_DIR)/protocol.cpp
DATABASE_SRC = $(SRC_DIR)/database.cpp
SERVER_IMPL_SRC = $(SRC_DIR)/server.cpp
SERVER_SRC = $(SRC_DIR)/main_server.cpp
CLIENT_IMPL_SRC = $(SRC_DIR)/client.cpp
CLIENT_SRC = $(SRC_DIR)/main_client.cpp

# 目标文件
COMMON_OBJ = $(BUILD_DIR)/common.o
CRYPTO_OBJ = $(BUILD_DIR)/crypto.o
PROTOCOL_OBJ = $(BUILD_DIR)/protocol.o
DATABASE_OBJ = $(BUILD_DIR)/database.o
SERVER_IMPL_OBJ = $(BUILD_DIR)/server.o
CLIENT_IMPL_OBJ = $(BUILD_DIR)/client.o

# 可执行文件
SERVER = $(BUILD_DIR)/server.exe
CLIENT = $(BUILD_DIR)/client.exe
TEST_DB = $(BUILD_DIR)/test_database.exe

.PHONY: all clean server client test build_tests test-database

# 默认目标：构建所有
all: $(SERVER) $(CLIENT)

# 确保 build 目录存在
$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# 服务器
$(SERVER): $(COMMON_OBJ) $(CRYPTO_OBJ) $(PROTOCOL_OBJ) $(DATABASE_OBJ) $(SERVER_IMPL_OBJ) $(SERVER_SRC)
	$(CXX) $(CXXFLAGS) -o $@ $(SERVER_SRC) \
		$(COMMON_OBJ) $(CRYPTO_OBJ) $(PROTOCOL_OBJ) $(DATABASE_OBJ) $(SERVER_IMPL_OBJ) $(LDFLAGS)

# 客户端
$(CLIENT): $(COMMON_OBJ) $(CRYPTO_OBJ) $(PROTOCOL_OBJ) $(CLIENT_IMPL_OBJ) $(CLIENT_SRC)
	$(CXX) $(CXXFLAGS) -o $@ $(CLIENT_SRC) \
		$(COMMON_OBJ) $(CRYPTO_OBJ) $(PROTOCOL_OBJ) $(CLIENT_IMPL_OBJ) $(LDFLAGS)

# 对象文件
$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c -o $@ $<

# 编译目标
server: $(SERVER)
client: $(CLIENT)

# 运行
run-server: $(SERVER)
	./$(SERVER)

run-client: $(CLIENT)
	./$(CLIENT)

# 清理
clean:
	rm -rf $(BUILD_DIR)

# 测试
build_tests:
	./build_tests.bat

# 帮助
help:
	@echo "E2EChat Makefile"
	@echo ""
	@echo "Targets:"
	@echo "  all        - Build server and client (default)"
	@echo "  server     - Build server only"
	@echo "  client     - Build client only"
	@echo "  run-server - Build and run server"
	@echo "  run-client - Build and run client"
	@echo "  clean      - Remove build directory"
	@echo "  build_tests- Build and run tests"