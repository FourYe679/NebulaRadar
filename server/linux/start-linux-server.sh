#!/usr/bin/env bash
# 星野服务端 Linux 前台启动：从包根运行，网页与 WebSocket 共用同一个端口。
# 用法: ./start-linux-server.sh [端口]
set -e
cd "$(dirname "$0")/../.."
PORT="${1:-8080}"

case "$(uname -m)" in
    x86_64|amd64)  BIN=build/NebulaNode-amd64 ;;
    aarch64|arm64) BIN=build/NebulaNode-arm64 ;;
    *) echo "不支持的 CPU 架构: $(uname -m)"; exit 1 ;;
esac

chmod +x "$BIN"
echo "[run] http://127.0.0.1:$PORT/"
exec "$BIN" --ws-port "$PORT" --http-port "$PORT"
