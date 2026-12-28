# 星野雷达 NebulaRadar

无驱动采集端、单进程服务端与网页雷达前端。采集端以用户态 `ReadProcessMemory` 读取游戏内存，
解析 UE 对象树后按帧上传；服务端托管网页并把采集帧转换为地图坐标，经 WebSocket 推给浏览器。

## 目录结构

```
星野/
├─ build/                    构建产物与运行时资源（唯一运行位置）
│  ├─ NebulaAgent.exe        采集端
│  ├─ NebulaNode.exe         Windows 服务端
│  ├─ NebulaNode-amd64       Linux x86_64 服务端
│  ├─ NebulaNode-arm64       Linux AArch64 服务端
│  ├─ map_tiles_index.json   地图瓦片索引（服务端启动加载）
│  ├─ hd_tiles_index.json    高清瓦片索引
│  ├─ nebula.rc              采集端资源脚本
│  ├─ nebula_node.rc         服务端资源脚本
│  └─ nebula.ico             图标
├─ build_all.bat             Windows 全量构建入口
├─ client/                   采集端
│  ├─ build.bat              采集端构建脚本
│  ├─ wr.h                   公共接口：偏移表、Memory/UE4/WSClient 声明
│  ├─ obf_strings.h          字符串表（运行时拼接，避免明文）
│  └─ src/                   按模块拆分的实现
├─ server/                   服务端
│  ├─ src/                   共享源码，Windows 与 Linux 同源
│  ├─ windows/               Windows 构建与启动脚本
│  └─ linux/                 Linux 构建与启动脚本
├─ deploy/                   Linux 云主机部署（systemd）
├─ web/                      网页前端、地图瓦片与图片资源
└─ dist/                     Linux 一键部署包（不入库）
```

服务端二进制必须留在 `build/`：程序按自身所在目录的上一级定位包根，再去包根找 `web/`
和地图索引。把 EXE 挪到别处，网页会 404。

## 构建

### Windows 全量构建

```
build_all.bat
```

依次执行 `client\build.bat` 与 `server\windows\build.bat`，产物写入 `build\`，
结束后清理 `.obj`、`.res` 中间文件。

依赖 Visual Studio 2022 的 MSVC 与 Windows SDK 10.0.26100.0，路径写在各自 `build.bat`
顶部的 `MSVC` / `KITS` 变量里，换机器时改这两行即可。

### 只构建采集端

```
cd client
build.bat
```

### 只构建 Windows 服务端

```
cd server\windows
build.bat
```

源码在 `server\src`，脚本按 `src\*.cpp` 全量编译，新增模块无需改脚本。

### Linux 服务端

在 Linux 主机上：

```
cd server/linux
./build.sh          # 或 make
```

`build.sh` 按 `uname -m` 决定产物名（`NebulaNode-amd64` / `NebulaNode-arm64`），
写入包根 `build\`。依赖只有 `g++`（C++17）与 pthread。

### 交叉编译

`build/` 里的 Linux 二进制是静态链接 ELF，由 Zig 在 Windows 上交叉编译得到，
在没有 Linux 机器的环境里复现：

```
zig c++ -target x86_64-linux-musl  -std=c++17 -O2 -pthread -Wall -I server/src -o build/NebulaNode-amd64 server/src/*.cpp
zig c++ -target aarch64-linux-musl -std=c++17 -O2 -pthread -Wall -I server/src -o build/NebulaNode-arm64 server/src/*.cpp
```

## 客户端结构

采集端是单线程主循环：读内存 → 解密指针 → 扫描对象 → 组帧 → WebSocket 上传。

| 文件 | 职责 |
|---|---|
| `src/memory.cpp` | 打开进程、按地址读取标量/字符串/批量数据，失败清零缓冲 |
| `src/decryptor.cpp` | 解析解密桩，按运算序列还原加密指针 |
| `src/ue4.cpp` | 世界指针、GObjects 数组、名称池，指针解引用与对象命名 |
| `src/ws_client.cpp` | WebSocket 握手、收发、心跳、上传载荷封装 |
| `src/entities_classify.cpp` | 类名归一，载具/空投/密室识别，武器显示名 |
| `src/entities_pose.cpp` | 玩家坐标、朝向、资料字段，关卡内 Pawn 扫描 |
| `src/entities_collect.cpp` | 采集主流程：世界切换、本机识别、全量扫描推进、快照输出 |
| `src/entities_json.cpp` | 快照序列化为上传 JSON |
| `src/log.cpp` | 分级彩色日志、横幅、控制台退出信号 |
| `src/cli.cpp` | 参数解析、进程自动定位、PIN 握手、用法提示 |
| `src/main.cpp` | 入口，主循环驱动采集与上传 |
| `src/state.cpp` | 全局状态定义 |
| `src/common.h` | 平台与标准库引用 |
| `src/types.h` | 内部结构、常量与内联辅助 |
| `src/internal.h` | 全局状态 extern 与函数声明 |

坐标读取分两条链路：本机用 `RootComponent + 0x130` 叠加 `UWorld + 0x298` 世界原点，
远端玩家与非本机实体读 `Actor + 0x98` 的同步绝对坐标。本机用 `0x98`/`0xC0` 会停在旧位置，
不要合并这两条路径。

命令行参数：

```
NebulaAgent.exe --host 127.0.0.1 --port 8080 --pin 4365 --interval 50
```

| 参数 | 说明 |
|---|---|
| `--host` | 服务端地址，默认 127.0.0.1 |
| `--port` | 服务端端口，默认 1004 |
| `--pin` | 指定 PIN，缺省由服务端分配 |
| `--interval` | 上传间隔毫秒，默认 50（20 Hz） |
| `--pid` | 指定目标进程 PID，缺省按进程名自动查找 |
| `--alt` | 备用偏移组，游戏更新后偏移变动时尝试 |
| `--help` | 用法 |

## 服务端说明

单个进程同时提供网页与 WebSocket，两边共用同一个连接处理线程，按 `Upgrade` 头分流。

| 文件 | 职责 |
|---|---|
| `src/main.cpp` | 参数解析、资源加载、监听与线程启动 |
| `src/connection.cpp` | 单连接线程、监听套接字创建 |
| `src/http.cpp` | 接口处理、响应头构造、静态文件与分段响应 |
| `src/protocol.cpp` | 采集端上传解封装、WebSocket 帧读取、请求头取值 |
| `src/session.cpp` | PIN 分配、在线采集端判定、同 PIN 广播 |
| `src/convert.cpp` | 采集帧转网页帧，物品与载具显示名 |
| `src/resources.cpp` | 地图索引、段位图集、MIME 判定 |
| `src/net_io.cpp` | 完整收发、Base64、SHA-1、WebSocket 发送 |
| `src/zlib.cpp` | Adler-32、规范哈夫曼、存储块 zlib 流（帧压缩） |
| `src/json.cpp` | JSON 字符串转义与数字格式化 |
| `src/platform.cpp` | 可执行目录、时间戳、路径与文件读取 |
| `src/state.cpp` | 全局状态：会话表、帧计数、锁 |
| `common.h` / `types.h` / `internal.h` | 平台适配、类型、声明 |

参数：

```
NebulaNode.exe --ws-port 8080 --http-port 8080
```

两个端口相同时只建立一个监听，网页与 WebSocket 复用同一端口，云主机只放行一个即可。
不同时则各建一个监听，行为等价。

网页入口 `http://<地址>:<端口>/`，地图瓦片走 `/api/map-tiles/<地图名>`，
静态资源直接从 `web/` 返回，支持 `Range` 分段请求。

## Windows 服务端

- 产物：`build/NebulaNode.exe`，约 720 KB，依赖 `Ws2_32.dll`、`Advapi32.dll`
- 构建：`server\windows\build.bat`
- 启动：`server\windows\start-windows-server.bat`，内部先切到包根再运行，避免找不到 `web`
- 默认监听 `0.0.0.0:8080`，网页与 WebSocket 同端口
- 首次运行需要放行 Windows 防火墙入站规则，否则局域网其他机器打不开页面

手工启动：

```
cd /d C:\Users\Administrator\Desktop\星野
build\NebulaNode.exe --ws-port 8080 --http-port 8080
```

## Linux 服务端

- 产物：`build/NebulaNode-amd64`（x86_64）、`build/NebulaNode-arm64`（AArch64）
- 静态链接 musl，不依赖 glibc，Debian / Ubuntu / CentOS / Alpine 通用
- 构建：`server/linux/build.sh` 或 `make`
- 试跑：`./server/linux/start-linux-server.sh 8080`
- 部署：`sudo ./deploy/install.sh 8080`

`deploy/install.sh` 会按 `uname -m` 选对应架构的二进制，安装到 `/opt/xingye`，
写入 systemd 单元并开机自启，最后打印访问地址与防火墙放行命令。

常用运维命令：

```
systemctl status nebula-node
systemctl restart nebula-node
journalctl -u nebula-node -n 100
sudo ./deploy/uninstall.sh
```

云主机需要在安全组放行对应 TCP 端口；系统防火墙按提示执行
`firewall-cmd --add-port=8080/tcp --permanent && firewall-cmd --reload` 或 `ufw allow 8080/tcp`。
