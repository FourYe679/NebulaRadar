// 网络层：WebSocket 握手、收发、心跳与上传封装。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

std::string B64(const uint8_t* d, size_t n)
{
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (d[i] << 16) | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        o += t[(v >> 18) & 63]; o += t[(v >> 12) & 63];
        o += (i + 1 < n) ? t[(v >> 6) & 63] : '=';
        o += (i + 2 < n) ? t[v & 63] : '=';
    }
    return o;
}

uint32_t Fnv1a(const uint8_t* d, size_t n)
{
    uint32_t h = 0x811C9DC5u;
    for (size_t i = 0; i < n; i++) { h ^= d[i]; h *= 0x01000193u; }
    return h;
}

std::string WToUtf8(const std::wstring& w)
{
    if (w.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s(n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}

std::string WrapUpload(const std::string& payload, const std::string& pin, uint32_t seq)
{
    size_t n = payload.size();
    std::string raw(16 + n, '\0');
    uint32_t p = (uint32_t)strtoul(pin.c_str(), nullptr, 10);
    uint32_t x = 0x9E3779B9u ^ (p * 0x85EBCA6Bu) ^ (seq * 0xC2B2AE35u);
    if (!x) x = 0x6D2B79F5u;

    auto put32 = [&](size_t o, uint32_t v) {
        for (int i = 0; i < 4; i++) raw[o + i] = (char)((v >> (8 * i)) & 0xFF);
    };
    put32(0, (uint32_t)raw.size());
    put32(4, GetTickCount());
    put32(8, Fnv1a((const uint8_t*)payload.data(), n));
    put32(12, seq);

    for (size_t i = 0; i < n; i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        raw[16 + i] = (char)((uint8_t)payload[i] ^ (uint8_t)(x & 0xFF));
    }
    return WrStr(g_sDataPrefix) + B64((const uint8_t*)raw.data(), raw.size());
}

void WSClient::Close()
{
    if (sock_ != INVALID_SOCKET) { closesocket(sock_); sock_ = INVALID_SOCKET; }
    handshakeDone_ = false;
    WSACleanup();
}

bool WSClient::Connect(const std::string& host, uint16_t port, const std::string& path)
{
    WSADATA wsa{};
    if (WSAStartup(MAKEWORD(2, 2), &wsa)) return false;
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_INET; hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &res)) return false;
    sock_ = socket(res->ai_family, res->ai_socktype, res->ai_protocol);
    if (sock_ == INVALID_SOCKET) { freeaddrinfo(res); return false; }
    int rc = connect(sock_, res->ai_addr, (int)res->ai_addrlen);
    freeaddrinfo(res);
    if (rc) { NebulaLog("ws connect failed %d", WSAGetLastError()); return false; }

    uint8_t key[16];
    std::random_device rd;
    for (auto& b : key) b = (uint8_t)rd();
    std::string req = "GET " + path + " HTTP/1.1\r\nHost: " + host + ":" +
                      std::to_string(port) + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n" +
                      "Sec-WebSocket-Key: " + B64(key, 16) + "\r\nSec-WebSocket-Version: 13\r\n\r\n";
    if (send(sock_, req.data(), (int)req.size(), 0) != (int)req.size()) return false;

    char hdr[4096]{};
    int n = 0;
    while (n < (int)sizeof(hdr) - 1) {
        int k = recv(sock_, hdr + n, 1, 0);
        if (k <= 0) return false;
        n += k;
        if (n >= 4 && strstr(hdr, "\r\n\r\n")) break;
    }
    if (strstr(hdr, "101") == nullptr) { NebulaLog("ws upgrade rejected"); return false; }
    handshakeDone_ = true;
    NebulaLog("ws connected %s:%u", host.c_str(), port);
    return true;
}

bool WSClient::Pump(int timeoutMs)
{
    if (!handshakeDone_) return false;
    fd_set rd; FD_ZERO(&rd); FD_SET(sock_, &rd);
    timeval tv{ 0, timeoutMs * 1000 };
    int r = select(0, &rd, nullptr, nullptr, &tv);
    if (r <= 0) return true;
    uint8_t h[2];
    if (!RecvExact(h, 2)) return false;
    uint8_t op = h[0] & 0x0F;
    uint64_t len = h[1] & 0x7F;
    bool masked = (h[1] & 0x80) != 0;
    if (len == 126) { uint8_t b[2]; if (!RecvExact(b, 2)) return false; len = (b[0] << 8) | b[1]; }
    else if (len == 127) {
        uint8_t b[8]; if (!RecvExact(b, 8)) return false;
        len = 0; for (auto x : b) len = (len << 8) | x;
    }
    uint8_t mask[4]{};
    if (masked && !RecvExact(mask, 4)) return false;
    if (len > 8 * 1024 * 1024) return false;
    std::string payload(len, '\0');
    if (len && !RecvExact(&payload[0], (int)len)) return false;
    if (masked) for (uint64_t i = 0; i < len; i++) payload[i] ^= mask[i & 3];
    if (op == 0x8) return false;
    if (op == 0x9) { SendFrame(payload.data(), payload.size(), 0xA); return true; }
    if (op == 0xA) { pongCount_++; lastPongAt_ = GetTickCount(); return true; }
    if (op == 0x1) pending_ += payload;
    return true;
}

bool WSClient::RecvExact(void* buf, int len)
{
    char* p = (char*)buf;
    while (len > 0) {
        int n = recv(sock_, p, len, 0);
        if (n <= 0) return false;
        p += n; len -= n;
    }
    return true;
}

bool WSClient::SendFrame(const void* data, size_t len, uint8_t opcode)
{
    if (!handshakeDone_) return false;
    std::string h;
    h += (char)(0x80 | opcode);
    if (len < 126) h += (char)(0x80 | len);
    else if (len <= 0xFFFF) {
        h += (char)(0x80 | 126);
        h += (char)((len >> 8) & 0xFF); h += (char)(len & 0xFF);
    } else {
        h += (char)(0x80 | 127);
        for (int i = 7; i >= 0; i--) h += (char)((len >> (i * 8)) & 0xFF);
    }
    uint8_t mask[4];
    std::random_device rd;
    for (auto& b : mask) b = (uint8_t)rd();
    h.append((char*)mask, 4);
    if (send(sock_, h.data(), (int)h.size(), 0) != (int)h.size()) return false;

    const uint8_t* p = (const uint8_t*)data;
    std::string body;
    body.resize(len);
    for (size_t i = 0; i < len; i++) body[i] = (char)(p[i] ^ mask[i & 3]);
    return send(sock_, body.data(), (int)body.size(), 0) == (int)body.size();
}

bool WSClient::SendPing()
{
    pingCount_++;
    return SendFrame(nullptr, 0, 0x9);
}

bool WSClient::SendText(const std::string& text)
{
    return SendFrame(text.data(), text.size(), 0x1);
}
