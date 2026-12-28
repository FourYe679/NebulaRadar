// HTTP 服务：接口处理、响应头构造、URL 解码与静态文件响应。
#include "internal.h"

std::string ApiJson(const std::string& path, const std::string& query)
{
    if (path == "/api/host-online") {
        std::string pin;
        size_t i = query.find("pin=");
        if (i != std::string::npos) {
            size_t e = query.find('&', i);
            pin = UrlDecode(query.substr(i + 4, e == std::string::npos ? std::string::npos : e - i - 4));
        }
        bool online = false;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            if (!pin.empty() && LiveCollectorLocked(pin)) {
                auto it = g_sessions.find(pin);
                if (it != g_sessions.end()) online = NowSec() - it->second->lastData < 10;
            }
        }
        return std::string("{\"hostOnline\":") + (online ? "true" : "false") + "}";
    }
    if (path == "/api/auth-meta")
        return std::string("{\"sessionId\":\"") + kSession + "\",\"pinFp\":\"" + kPinFp +
               "\",\"pinRequired\":true}";
    if (path == "/api/user-config")
        return "{\"version\":2,\"profile\":\"webradar\",\"settings\":{},\"legacy\":false}";
    if (path.compare(0, 15, "/api/map-tiles/") == 0) {
        std::string mp = path.substr(15);
        auto it = g_tiles.find(mp);
        std::string o = "{\"mapName\":" + Js(mp) + ",\"mediaKey\":" + Js(mp);
        if (it == g_tiles.end()) return o + ",\"cols\":0,\"rows\":0,\"tiles\":[]}";
        o += ",\"cols\":" + std::to_string(it->second.cols) +
             ",\"rows\":" + std::to_string(it->second.rows) + ",\"tiles\":[";
        for (size_t i = 0; i < it->second.tiles.size(); i++) {
            if (i) o += ",";
            o += "{\"index\":" + std::to_string(i + 1) + ",\"url\":" + Js(it->second.tiles[i]) + "}";
        }
        return o + "]}";
    }
    if (path == "/api/stats") {
        int w = 0, s = 0;
        bool hf = false;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            for (auto& c : g_clients) if (!c->collector && !c->pin.empty()) w++;
            s = (int)g_sessions.size();
            for (auto& kv : g_sessions) if (kv.second->hasFrame) hf = true;
        }
        char b[256];
        snprintf(b, sizeof(b),
                 "{\"watchers\":%d,\"collectors\":%d,\"sessions\":%d,\"frames\":%d,"
                 "\"last_data\":%.6f,\"hasFrame\":%s,\"lastErr\":",
                 w, g_collectors, s, g_frames, g_lastData, hf ? "true" : "false");
        return std::string(b) + Js(g_lastErr) + "}";
    }
    if (path == "/api/raw") return g_lastRaw.empty() ? "null" : g_lastRaw;
    return {};
}

std::string Header(const char* status, const char* type, size_t len, const char* cache)
{
    char b[512];
    snprintf(b, sizeof(b),
             "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
             "Cache-Control: %s\r\nConnection: close\r\n\r\n",
             status, type, len, cache);
    return std::string(b);
}

std::string HeaderRanged(const char* type, size_t off, size_t len, size_t total)
{
    char b[700];
    snprintf(b, sizeof(b),
             "HTTP/1.1 206 Partial Content\r\nContent-Type: %s\r\nContent-Length: %zu\r\n"
             "Content-Range: bytes %zu-%zu/%zu\r\nAccept-Ranges: bytes\r\n"
             "Cache-Control: no-cache\r\nConnection: close\r\n\r\n",
             type, len, off, off + len - 1, total);
    return std::string(b);
}

std::string UrlDecode(std::string s)
{
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto hx = [](char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
            o += (char)((hx(s[i + 1]) << 4) | hx(s[i + 2]));
            i += 2;
        } else o += s[i];
    }
    return o;
}

void HttpReply(SOCKET s, const std::string& path, const std::string& hdr)
{
    std::string p = path, q;
    size_t qi = p.find('?');
    if (qi != std::string::npos) { q = p.substr(qi + 1); p = p.substr(0, qi); }
    std::string api = ApiJson(p, q);
    if (!api.empty()) {
        std::string h = Header("200 OK", "application/json; charset=utf-8", api.size(), "no-store");
        SendAll(s, h.data(), (int)h.size());
        SendAll(s, api.data(), (int)api.size());
        return;
    }
    std::string rel = UrlDecode(p);
    while (!rel.empty() && rel[0] == '/') rel.erase(rel.begin());
    if (rel.empty()) rel = "index.html";
    if (rel.back() == '/') rel += "index.html";
    std::string real;
#ifdef _WIN32
    std::replace(rel.begin(), rel.end(), '/', '\\');
    char wabs[MAX_PATH]{}, wroot[MAX_PATH]{};
    GetFullPathNameA((g_web + "\\" + rel).c_str(), MAX_PATH, wabs, nullptr);
    GetFullPathNameA((g_web + "\\").c_str(), MAX_PATH, wroot, nullptr);
    real = wabs;
    if (strncmp(wabs, wroot, strlen(wroot)) != 0 || !IsFile(real)) {
#else
    char labs[PATH_MAX]{}, lroot[PATH_MAX]{};
    if (realpath((g_web + "/" + rel).c_str(), labs) && realpath(g_web.c_str(), lroot)) {
        std::string root = std::string(lroot) + "/";
        if (strncmp(labs, root.c_str(), root.size()) == 0) real = labs;
    }
    if (real.empty() || !IsFile(real)) {
#endif
        std::string body = "not found";
        std::string h = Header("404 Not Found", "text/plain; charset=utf-8", body.size(), "no-store");
        SendAll(s, h.data(), (int)h.size());
        SendAll(s, body.data(), (int)body.size());
        return;
    }
    std::string body = ReadFile(real);
    size_t off = 0, end = body.empty() ? 0 : body.size() - 1;
    std::string range = HeaderValue(hdr, "Range");
    if (!body.empty() && range.compare(0, 6, "bytes=") == 0) {
        std::string r = range.substr(6);
        size_t dash = r.find('-');
        std::string a = dash == std::string::npos ? r : r.substr(0, dash);
        std::string b = dash == std::string::npos ? "" : r.substr(dash + 1);
        if (!a.empty()) off = (size_t)strtoull(a.c_str(), nullptr, 10);
        if (!b.empty() && off < body.size()) {
            size_t e2 = (size_t)strtoull(b.c_str(), nullptr, 10);
            end = e2 < body.size() ? e2 : body.size() - 1;
        }
        if (off >= body.size() || off > end) { off = 0; end = body.size() - 1; }
    }
    std::string mime = Mime(real);
    bool partial = !body.empty() && (off > 0 || end + 1 < body.size());
    std::string h = partial
        ? HeaderRanged(mime.c_str(), off, end - off + 1, body.size())
        : Header("200 OK", mime.c_str(), body.size(), "no-cache");
    SendAll(s, h.data(), (int)h.size());
    if (!body.empty()) SendAll(s, body.data() + off, (int)(end - off + 1));
}
