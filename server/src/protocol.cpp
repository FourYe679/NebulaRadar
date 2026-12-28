// 协议解析：采集端上传解封装、WebSocket 帧读取与请求头取值。
#include "internal.h"

std::string UnwrapUpload(const std::string& b64, const std::string& pin)
{
    std::string raw = B64Decode(b64);
    if (raw.size() < 20) throw "short frame";
    auto u32 = [&](size_t o) {
        return (uint32_t)(unsigned char)raw[o] | ((uint32_t)(unsigned char)raw[o + 1] << 8) |
               ((uint32_t)(unsigned char)raw[o + 2] << 16) | ((uint32_t)(unsigned char)raw[o + 3] << 24);
    };
    uint32_t size = u32(0), chk = u32(8), seq = u32(12);
    if (size != raw.size()) throw "bad length";
    uint32_t p = (uint32_t)strtoul(pin.c_str(), nullptr, 10);
    uint32_t x = 0x9E3779B9u ^ (p * 0x85EBCA6Bu) ^ (seq * 0xC2B2AE35u);
    if (!x) x = 0x6D2B79F5u;
    std::string body = raw.substr(16);
    for (size_t i = 0; i < body.size(); i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        body[i] = (char)((unsigned char)body[i] ^ (unsigned char)(x & 0xFF));
    }
    if (Fnv1a(body) != chk) throw "bad chk";
    return body;
}

bool WsFrame(SOCKET s, std::string& payload, unsigned char& op)
{
    unsigned char h[2];
    if (!RecvAll(s, h, 2)) return false;
    op = h[0] & 0x0F;
    uint64_t len = h[1] & 0x7F;
    bool masked = (h[1] & 0x80) != 0;
    if (len == 126) {
        unsigned char b[2];
        if (!RecvAll(s, b, 2)) return false;
        len = ((uint64_t)b[0] << 8) | b[1];
    } else if (len == 127) {
        unsigned char b[8];
        if (!RecvAll(s, b, 8)) return false;
        len = 0;
        for (int i = 0; i < 8; i++) len = (len << 8) | b[i];
    }
    unsigned char mask[4]{};
    if (masked && !RecvAll(s, mask, 4)) return false;
    if (len > 8 * 1024 * 1024) return false;
    payload.assign((size_t)len, '\0');
    if (len && !RecvAll(s, &payload[0], (int)len)) return false;
    if (masked) for (uint64_t i = 0; i < len; i++) payload[i] ^= mask[i & 3];
    if (op == 8) return false;
    if (op == 9) { SendWs(s, payload, 10); payload.clear(); }
    return true;
}

std::string HeaderValue(const std::string& hdr, const char* key)
{
    std::string low = hdr, k = key;
    std::transform(low.begin(), low.end(), low.begin(), ::tolower);
    std::transform(k.begin(), k.end(), k.begin(), ::tolower);
    size_t i = low.find(k + ":");
    if (i == std::string::npos) return {};
    i += k.size() + 1;
    size_t e = hdr.find('\r', i);
    std::string v = hdr.substr(i, e == std::string::npos ? std::string::npos : e - i);
    while (!v.empty() && v[0] == ' ') v.erase(v.begin());
    return v;
}
