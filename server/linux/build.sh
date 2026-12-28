#!/usr/bin/env bash
# 星野服务端 Linux 构建脚本：编译 ../src 下全部翻译单元，按本机架构命名产物。
# 依赖：g++ 支持 C++17、pthread。Debian/Ubuntu: apt install -y g++
set -e
cd "$(dirname "$0")"
OUT=../../build
SRC=../src
mkdir -p "$OUT"

case "$(uname -m)" in
    x86_64|amd64)  NAME=NebulaNode-amd64 ;;
    aarch64|arm64) NAME=NebulaNode-arm64 ;;
    *) NAME=NebulaNode ;;
esac

g++ -std=c++17 -O2 -pthread -Wall -I "$SRC" -o "$OUT/$NAME" "$SRC"/*.cpp
chmod +x "$OUT/$NAME"
echo "BUILT: $OUT/$NAME"
