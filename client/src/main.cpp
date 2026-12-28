// 采集端入口：初始化内存读取与网络，驱动主循环采集并上传。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

int main(int argc, char** argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    ConInit();
    Config cfg = Parse(argc, argv);
    const std::string kPinPrefix = WrStr(g_sPinPrefix);
    const std::string kPinOk = WrStr(g_sPinOk);
    const std::string kClaimPrefix = WrStr(g_sClaimPrefix);
    const std::string kAssignPrefix = WrStr(g_sAssignPrefix);
    SetConsoleCtrlHandler(ConsoleHandler, TRUE);
    Banner(cfg);
    if (!cfg.forcedPid) cfg.forcedPid = AutoGamePid();
    LogPlus("正在并发探测所有节点的延迟与占用状态...");

    WSClient ws;
    DWORD t0 = GetTickCount();
    if (!ws.Connect(cfg.host, cfg.port, cfg.path)) return 1;
    DWORD latency = GetTickCount() - t0;
    LogPlus("已选最优空闲节点 #1  %s:%u  延迟 %lu ms",
            cfg.host.c_str(), cfg.port, (unsigned long)latency);
    LogPlus("单雷达模式(关闭此窗口即退出客户端)");
    if (!Handshake(ws, cfg, kPinPrefix, kPinOk, kClaimPrefix, kAssignPrefix, false)) return 1;
    if (cfg.pinForced) ShowPin(cfg);

    auto reconnect = [&]() {
        while (!g_stop) {
            ws.Close();
            Sleep(2000);
            if (g_stop) return;
            if (!ws.Connect(cfg.host, cfg.port, cfg.path)) continue;
            if (Handshake(ws, cfg, kPinPrefix, kPinOk, kClaimPrefix, kAssignPrefix, true)) return;
        }
    };

    Memory mem;
    Decryptor dec;
    UE4 ue;
    bool live = false;
    Snapshot snap;
    uint64_t idle = 0;
    uint32_t seq = 0;
    DWORD lastHeartbeat = GetTickCount();
    DWORD nextTick = GetTickCount();

    while (!g_stop) {
        if (!live) {
            // 无驱动初始化：打开进程，解析解密指令，再定位 UE 全局对象。
            if (mem.Open(cfg.forcedPid) &&
                dec.Init(mem, cfg.altSlots ? off_alt::StubDecrypt : off::StubDecrypt) &&
                ue.Init(mem, dec, cfg)) {
                live = true;
                LogInfo("采集已就绪 pid=%lu", mem.Pid());
            } else if (idle++ % 20 == 0) {
                LogInfo("等待游戏进程 ...");
            }
        }

        DWORD now = GetTickCount();
        if (now - lastHeartbeat >= 10000) {
            lastHeartbeat = now;
            ws.SendPing();
        }

        if (live) {
            if (!Collect(ue, snap)) {
                live = false;
            } else {
                std::string json = SnapshotJson(snap);
                if (!ws.SendText(WrapUpload(json, cfg.pin, seq++))) {
                    reconnect();
                    continue;
                }
            }
        }

        if (!ws.Pump(0)) {
            reconnect();
            continue;
        }
        if (!ws.Pending().empty()) {
            if (ws.Pending().find(kPinOk) == std::string::npos)
                LogInfo("net %s", ws.Pending().substr(0, 160).c_str());
            ws.ClearPending();
        }

        // 固定周期调度：扣除采集耗时，不补发因完整扫描而积压的帧。
        DWORD n2 = GetTickCount();
        DWORD due = nextTick + (DWORD)cfg.intervalMs;
        if (due > n2) Sleep(due - n2);
        nextTick = (n2 > due + (DWORD)cfg.intervalMs) ? n2 : due;
    }
    ws.Close();
    g_done = true;
    return 0;
}
