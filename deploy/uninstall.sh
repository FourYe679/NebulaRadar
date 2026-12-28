#!/usr/bin/env bash
# 星野服务端 Linux 卸载脚本：停止并移除 systemd 服务，删除安装目录。
# 用法: sudo ./deploy/uninstall.sh [安装目录]
set -euo pipefail

DEST="${1:-/opt/xingye}"
[ "$(id -u)" -eq 0 ] || { echo "需要 root 权限：sudo ./deploy/uninstall.sh"; exit 1; }

systemctl disable --now nebula-node 2>/dev/null || true
rm -f /etc/systemd/system/nebula-node.service
systemctl daemon-reload
rm -rf "$DEST"
echo "[uninstall] 已移除服务与 $DEST"
