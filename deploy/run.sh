#!/usr/bin/env bash
# 星野服务端前台试跑脚本，不做 systemd 安装，按 Ctrl+C 结束。
# 用法: ./deploy/run.sh [端口]
set -euo pipefail

PORT="${1:-8080}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"

case "$(uname -m)" in
    x86_64|amd64)  BIN="build/NebulaNode-amd64" ;;
    aarch64|arm64) BIN="build/NebulaNode-arm64" ;;
    *) echo "不支持的 CPU 架构: $(uname -m)"; exit 1 ;;
esac

chmod +x "$ROOT/$BIN"
echo "[run] $ROOT/$BIN  端口 $PORT"
exec "$ROOT/$BIN" --ws-port "$PORT" --http-port "$PORT"
