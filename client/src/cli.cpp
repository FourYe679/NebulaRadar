// 命令行：参数解析、进程自动定位、PIN 握手与用法提示。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

DWORD AutoGamePid()
{
    const std::string want = WrStr(g_sGameImage);
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    DWORD best = 0;
    LONG bestThreads = 0;
    if (Process32FirstW(snap, &pe)) do {
        char name[MAX_PATH]{};
        WideCharToMultiByte(CP_ACP, 0, pe.szExeFile, -1,
                            name, sizeof(name) - 1, nullptr, nullptr);
        if (_stricmp(name, want.c_str()) != 0) continue;
        if (!best || (LONG)pe.cntThreads > bestThreads) {
            bestThreads = (LONG)pe.cntThreads;
            best = pe.th32ProcessID;
        }
    } while (Process32NextW(snap, &pe));
    CloseHandle(snap);
    return best;
}

bool Handshake(WSClient& ws, Config& cfg, const std::string& kPinPrefix,
                      const std::string& kPinOk, const std::string& kClaimPrefix,
                      const std::string& kAssignPrefix, bool reuse)
{
    // 指定 PIN 时直接认领；未指定则申请新 PIN，重连始终沿用当前 PIN。
    ws.SendText((reuse || cfg.pinForced) && !cfg.pin.empty()
                ? kClaimPrefix + cfg.pin : kPinPrefix);
    for (int i = 0; i < 30 && ws.Pending().find(kPinOk) == std::string::npos; i++)
        ws.Pump(100);
    const std::string& p = ws.Pending();
    size_t a = p.find(kAssignPrefix);
    if (a != std::string::npos) {
        cfg.pin = p.substr(a + kAssignPrefix.size(), 4);
        LogPlus("分配新 PIN : %s", cfg.pin.c_str());
        ShowPin(cfg);
    }
    bool ok = !cfg.pin.empty() && p.find(kPinOk) != std::string::npos;
    ws.ClearPending();
    return ok;
}

Config Parse(int argc, char** argv)
{
    // 命令行只保留采集、连接和进程选择参数。
    Config c;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--host") c.host = next();
        else if (a == "--port") c.port = (uint16_t)atoi(next().c_str());
        else if (a == "--pin") { c.pin = next(); c.pinForced = true; }
        else if (a == "--interval") c.intervalMs = atoi(next().c_str());
        else if (a == "--alt") c.altSlots = true;
        else if (a == "--pid") c.forcedPid = (DWORD)atoi(next().c_str());
        else if (a == "--help" || a == "-h") Usage();
    }
    if (c.intervalMs < 50) c.intervalMs = 50;
    return c;
}

void ShowPin(const Config& cfg)
{
    LogPlus("本次会话 PIN : %s", cfg.pin.c_str());
    LogPlus("网页地址     : http://%s:%u/?pin=%s", cfg.host.c_str(), cfg.port, cfg.pin.c_str());
    LogPlus("只有输入这个 PIN 的网页才能看到本客户端的数据");
    SetConsoleTitleA("NeBula");
}

void Usage()
{
    printf("NebulaAgent/1.0\n"
           "  --host <host>    radar server (default 127.0.0.1)\n"
           "  --port <n>       radar server port (default 1004)\n"
           "  --pin <pin>      claim an existing PIN (default: auto-assigned)\n"
           "  --interval <ms>  upload period (default 50 ms = 20 Hz, min 50)\n"
           "  --alt            use 2026-12-09 slot set\n");
    printf("%s", WrStr(g_sUsagePid).c_str());
}
