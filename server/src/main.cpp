// 进程入口：参数解析、资源加载与监听线程启动。
#include "internal.h"

SOCKET Listen(short port)
{
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return s;
    int on = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (char*)&on, sizeof(on));
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    if (bind(s, (sockaddr*)&a, sizeof(a)) || listen(s, 64)) {
        closesocket(s);
        return INVALID_SOCKET;
    }
    return s;
}

int main(int argc, char** argv)
{
    setvbuf(stdout, nullptr, _IONBF, 0);
    short wsPort = 1004, httpPort = 8080;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--ws-port" && i + 1 < argc) wsPort = (short)atoi(argv[++i]);
        else if (a == "--http-port" && i + 1 < argc) httpPort = (short)atoi(argv[++i]);
    }
    std::string dir = ExeDir();
    size_t k = dir.find_last_of("\\/");
    g_root = k == std::string::npos ? "." : dir.substr(0, k);
    g_web = g_root + "/web";
    g_medalDir = g_web + "/images/Resources/fhd";
    LoadTiles();
    MedalNames();
    printf("[node] NebulaNode/1.0 C++\n");
    printf("[node] root=%s\n", g_root.c_str());
    printf("[node] maps=%zu medals=%zu\n", g_tiles.size(), g_medals.size());
    printf("[node] ws+http on 0.0.0.0:%d", wsPort);
    if (httpPort != wsPort) printf(", http on 0.0.0.0:%d", httpPort);
    printf(" (PIN per collector)\n");
    printf("[http] radar page: http://127.0.0.1:%d/\n", httpPort);

#ifdef _WIN32
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) { printf("[node] WSAStartup failed\n"); return 1; }
#else
    signal(SIGPIPE, SIG_IGN);
#endif
    SOCKET l1 = Listen(wsPort);
    if (l1 == INVALID_SOCKET) { printf("[node] listen %d failed\n", wsPort); return 1; }
    // 网页与 WebSocket 走同一个 ClientThread，按 Upgrade 头分流。
    // 云主机通常只放行一个端口，因此两个端口相同时复用同一个监听，不重复 bind。
    SOCKET l2 = httpPort == wsPort ? INVALID_SOCKET : Listen(httpPort);
    if (httpPort != wsPort && l2 == INVALID_SOCKET) {
        printf("[http] listen %d failed\n", httpPort);
        return 1;
    }
    std::thread([l2]() {
        if (l2 == INVALID_SOCKET) return;
        for (;;) {
            SOCKET s = accept(l2, nullptr, nullptr);
            if (s == INVALID_SOCKET) break;
            std::thread(ClientThread, s).detach();
        }
    }).detach();
    for (;;) {
        SOCKET s = accept(l1, nullptr, nullptr);
        if (s == INVALID_SOCKET) break;
        std::thread(ClientThread, s).detach();
    }
    return 0;
}
