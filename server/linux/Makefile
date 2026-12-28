# 星野服务端 Linux 构建入口（make 版本）；没有 make 时直接用 build.sh。
# 编译 ../src 下全部翻译单元，产物按本机架构写入包根 build 目录。
CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -pthread -Wall
SRC := ../src
SRCS := $(wildcard $(SRC)/*.cpp)

UNAME_M := $(shell uname -m)
ifeq ($(UNAME_M),x86_64)
BIN := NebulaNode-amd64
else ifeq ($(UNAME_M),aarch64)
BIN := NebulaNode-arm64
else
BIN := NebulaNode
endif

OUT := ../../build/$(BIN)

all: $(OUT)

$(OUT): $(SRCS) $(wildcard $(SRC)/*.h)
	@mkdir -p ../../build
	$(CXX) $(CXXFLAGS) -I $(SRC) -o $@ $(SRCS)
	@chmod +x $@

clean:
	rm -f $(OUT)

.PHONY: all clean
