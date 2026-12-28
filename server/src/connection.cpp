// 连接处理：单连接线程按 Upgrade 头分流，监听套接字创建。
#include "internal.h"

void ClientThread(SOCKET s)
{
#ifdef _WIN32
    DWORD tv = 200;
#else
    timeval tv{}; tv.tv_sec = 0; tv.tv_usec = 200000;
#endif
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char*)&tv, sizeof(tv));
    std::string hdr;
    char c;
    while (hdr.size() < 16384) {
        int n = recv(s, &c, 1, 0);
        if (n <= 0) { closesocket(s); return; }
        hdr += c;
        if (hdr.size() >= 4 && hdr.compare(hdr.size() - 4, 4, "\r\n\r\n") == 0) break;
    }
    std::string path;
    size_t sp = hdr.find(' ');
    if (sp != std::string::npos) {
        size_t ep = hdr.find(' ', sp + 1);
        if (ep != std::string::npos) path = hdr.substr(sp + 1, ep - sp - 1);
    }
    std::string up = HeaderValue(hdr, "Upgrade");
    std::transform(up.begin(), up.end(), up.begin(), ::tolower);
    if (up != "websocket") {
        HttpReply(s, path, hdr);
        closesocket(s);
        return;
    }
    std::string key = HeaderValue(hdr, "Sec-WebSocket-Key");
    std::string accept = B64((const unsigned char*)Sha1(key + kGuid).data(), 20);
    std::string resp = "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\n"
                       "Connection: Upgrade\r\nSec-WebSocket-Accept: " + accept + "\r\n\r\n";
    if (!SendAll(s, resp.data(), (int)resp.size())) { closesocket(s); return; }

    auto cli = std::make_shared<Client>();
    cli->s = s;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_clients.push_back(cli);
    }
    printf("[ws] connected, awaiting PIN\n");
    const std::string pinOk = std::string("PIN:OK:") + kSession + ":" + kPinFp;
    auto pinTrim = [](std::string v) {
        while (!v.empty() && (v.back() == ' ' || v.back() == '\r' || v.back() == '\n')) v.pop_back();
        return v;
    };
    auto authOk = [&](const std::string& pin, const std::string& assign) {
        if (!assign.empty()) {
            SendWs(s, "PIN:ASSIGN:" + assign, 1);
            printf("[ws] assigned PIN %s\n", assign.c_str());
        }
        SendWs(s, pinOk, 1);
        if (!cli->collector) {
            std::string last = SessionFrame(pin);
            if (!last.empty()) SendWs(s, ZlibStore(last), 2);
        }
        printf("[ws] PIN:%s accepted role=%s\n", pin.c_str(), cli->collector ? "collector" : "web");
    };
    for (;;) {
        std::string msg;
        unsigned char op = 0;
        if (!WsFrame(s, msg, op)) break;
        if (op != 1 || msg.empty()) continue;
        if (msg.compare(0, 4, "PIN:") == 0) {
            std::string pin = pinTrim(msg.substr(4));
            std::string assign;
            bool ok = false;
            {
                std::lock_guard<std::mutex> lk(g_mu);
                if (cli->pin.empty()) {
                    if (pin.empty()) {
                        assign = NewPinLocked();
                        if (!assign.empty()) {
                            cli->pin = assign; cli->collector = true;
                            g_collectors++; ok = true;
                        }
                    } else if (g_sessions.find(pin) != g_sessions.end() && LiveCollectorLocked(pin)) {
                        cli->pin = pin; ok = true;
                    }
                }
            }
            if (ok) authOk(cli->pin, assign);
            else if (!cli->pin.empty()) SendWs(s, pinOk, 1);
            else SendWs(s, "PIN:ERROR", 1);
        } else if (msg.compare(0, 6, "CLAIM:") == 0) {
            std::string pin = pinTrim(msg.substr(6));
            std::string assign;
            bool ok = false;
            {
                std::lock_guard<std::mutex> lk(g_mu);
                if (cli->pin.empty()) {
                    if (!pin.empty() && !LiveCollectorLocked(pin)) {
                        if (g_sessions.find(pin) == g_sessions.end())
                            g_sessions[pin] = std::make_shared<Session>();
                        cli->pin = pin; cli->collector = true;
                        g_collectors++; ok = true;
                    } else {
                        assign = NewPinLocked();
                        if (!assign.empty()) {
                            cli->pin = assign; cli->collector = true;
                            g_collectors++; ok = true;
                        }
                    }
                }
            }
            if (ok) authOk(cli->pin, assign);
            else SendWs(s, "PIN:ERROR", 1);
        } else if (msg.compare(0, 5, "DATA:") == 0) {
            if (!cli->collector) { SendWs(s, "PIN:ERROR", 1); continue; }
            try {
                std::string body = UnwrapUpload(msg.substr(5), cli->pin);
                JParser jp(body);
                JVal d = jp.Val();
                g_lastData = NowSec();
                g_lastRaw = body;
                std::string mp;
                {
                    std::lock_guard<std::mutex> lk(g_mu);
                    auto it = g_sessions.find(cli->pin);
                    if (it != g_sessions.end()) {
                        it->second->raw = body;
                        it->second->lastData = g_lastData;
                        auto mv = d.obj.find("map");
                        mp = (mv != d.obj.end()) ? mv->second.S() : std::string();
                        if (kMapSize.count(mp)) it->second->lastMap = mp;
                    }
                }
                // 大厅/过渡关卡没有有效地图名：发送场景帧让网页显示「等待连接」，
                // 不沿用上一次对局的地图，也不再画旧地图上的实体。
                if (!kMapSize.count(mp)) Broadcast(cli->pin, IdleFrame(), true);
                else Broadcast(cli->pin, BuildFrame(d), true);
            } catch (const char* e) {
                g_lastErr = e;
                printf("[ws] bad upload frame: %s\n", e);
            }
        } else if (msg.compare(0, 5, "HOST:") == 0) {
            SendWs(s, "HOST:OK", 1);
        } else if (msg.compare(0, 4, "CFG:") == 0 || msg.compare(0, 7, "CONFIG:") == 0) {
            std::string o = "{\"mapSizes\":{";
            bool f = true;
            for (auto& kv : kMapSize) {
                if (!f) o += ",";
                f = false;
                o += Js(kv.first) + ":" + std::to_string(kv.second);
            }
            o += "},\"pin\":\"" + (cli->pin.empty() ? std::string("1004") : cli->pin) + "\"}";
            SendWs(s, o, 1);
        } else if (msg.compare(0, 8, "VERSION:") == 0) {
            SendWs(s, "Nebula/1.0", 1);
        } else if (msg.compare(0, 5, "DIAG:") == 0) {
            char b[256];
            std::lock_guard<std::mutex> lk(g_mu);
            snprintf(b, sizeof(b),
                     "{\"clients\":%zu,\"sessions\":%zu,\"collectors\":%d,"
                     "\"frames\":%d,\"last_data\":%.6f}",
                     g_clients.size(), g_sessions.size(), g_collectors, g_frames, g_lastData);
            SendWs(s, b, 1);
        }
    }
    {
        std::lock_guard<std::mutex> lk(g_mu);
        g_clients.erase(std::remove(g_clients.begin(), g_clients.end(), cli), g_clients.end());
        if (cli->collector) g_collectors--;
    }
    if (cli->collector && !cli->pin.empty()) {
        Broadcast(cli->pin, IdleFrame(), false, true);
        printf("[ws] collector gone PIN=%s, radar cleared\n", cli->pin.c_str());
    }
    closesocket(s);
    printf("[ws] disconnect role=%s pin=%s\n",
           cli->collector ? "collector" : "web", cli->pin.c_str());
}
