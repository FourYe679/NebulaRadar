#!/usr/bin/env bash
# 星野服务端 Linux 云主机安装脚本（systemd）
# 用法: sudo ./deploy/install.sh [端口] [安装目录]
#   端口默认 8080，网页与 WebSocket 共用同一个端口，安全组只需放行这一个 TCP 端口。
#   安装目录默认 /opt/xingye。
set -euo pipefail

PORT="${1:-8080}"
DEST="${2:-/opt/xingye}"
SRC="$(cd "$(dirname "$0")/.." && pwd)"

[ "$(id -u)" -eq 0 ] || { echo "需要 root 权限：sudo ./deploy/install.sh"; exit 1; }
command -v systemctl >/dev/null || { echo "当前系统没有 systemd"; exit 1; }

case "$(uname -m)" in
    x86_64|amd64)  BIN="build/NebulaNode-amd64" ;;
    aarch64|arm64) BIN="build/NebulaNode-arm64" ;;
    *) echo "不支持的 CPU 架构: $(uname -m)"; exit 1 ;;
esac

echo "[install] 源目录   $SRC"
echo "[install] 安装目录 $DEST"
echo "[install] 监听端口 $PORT  架构 $(uname -m)"

install -d "$DEST/build"
install -m 0755 "$SRC/$BIN" "$DEST/build/NebulaNode"
install -m 0644 "$SRC/build/map_tiles_index.json" "$SRC/build/hd_tiles_index.json" "$DEST/build/"

# web 目录体积较大，用 -a 保留目录结构后整体替换，避免旧文件残留。
rm -rf "$DEST/web"
cp -a "$SRC/web" "$DEST/web"

sed -e "s|@DEST@|$DEST|g" -e "s|@PORT@|$PORT|g" \
    "$SRC/deploy/nebula-node.service" > /etc/systemd/system/nebula-node.service
chmod 0644 /etc/systemd/system/nebula-node.service

systemctl daemon-reload
systemctl enable --now nebula-node
sleep 1
systemctl --no-pager --lines=8 status nebula-node || true

IP="$(hostname -I 2>/dev/null | awk '{print $1}')" || IP=""
echo
echo "[install] 完成: http://${IP:-127.0.0.1}:$PORT/"
echo "[install] 云安全组放行 TCP $PORT 后，用浏览器打开上面的地址"
echo "[install] 采集端连接: 主机 ${IP:-127.0.0.1}  端口 $PORT  PIN 见网页"
if command -v firewall-cmd >/dev/null; then
    echo "[install] 系统防火墙放行: firewall-cmd --add-port=$PORT/tcp --permanent && firewall-cmd --reload"
elif command -v ufw >/dev/null; then
    echo "[install] 系统防火墙放行: ufw allow $PORT/tcp"
fi
