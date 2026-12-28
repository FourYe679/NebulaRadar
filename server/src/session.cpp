// 会话管理：PIN 分配、在线判定与网页广播。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

void Broadcast(const std::string& pin, const std::string& frame,
                      bool hasData, bool force)
{
    std::shared_ptr<Session> sess;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        auto it = g_sessions.find(pin);
        if (it == g_sessions.end()) return;
        sess = it->second;
        sess->frame = frame;
        sess->hasFrame = hasData;
        ULONGLONG now = TickMs();
        if (!force && now - sess->lastBroadcast < 25) return;  // 上限 40fps，容纳 20Hz 上传抖动
        sess->lastBroadcast = now;
    }
    g_frames++;
    std::string blob = ZlibStore(frame);
    std::vector<std::shared_ptr<Client>> targets;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        for (auto& c : g_clients)
            if (!c->collector && c->pin == pin) targets.push_back(c);
    }
    for (auto& c : targets) {
        if (!SendWs(c->s, blob, 2)) {
            std::lock_guard<std::mutex> lk(g_mu);
            g_clients.erase(std::remove(g_clients.begin(), g_clients.end(), c), g_clients.end());
        }
    }
}

bool LiveCollectorLocked(const std::string& pin)
{
    for (auto& c : g_clients) if (c->collector && c->pin == pin) return true;
    return false;
}

std::string NewPinLocked()
{
    double now = NowSec();
    for (auto it = g_sessions.begin(); it != g_sessions.end(); ) {
        bool live = false;
        for (auto& c : g_clients) if (c->pin == it->first) { live = true; break; }
        if (!live && now - it->second->lastData > 300) it = g_sessions.erase(it);
        else ++it;
    }
    for (int a = 0; a < 200; a++) {
        uint32_t x = (uint32_t)TickMs() ^ (g_rng += 0x9E3779B9u);
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        char b[8];
        snprintf(b, sizeof(b), "%04u", 1000u + x % 9000u);
        if (g_sessions.find(b) != g_sessions.end()) continue;
        g_sessions[b] = std::make_shared<Session>();
        return b;
    }
    return {};
}

std::string SessionFrame(const std::string& pin)
{
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_sessions.find(pin);
    return it == g_sessions.end() || !it->second->hasFrame ? std::string() : it->second->frame;
}
