// 套接字读写与编码：完整收发、Base64、SHA-1、WebSocket 发送。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

std::string B64(const unsigned char* d, size_t n)
{
    static const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string o;
    for (size_t i = 0; i < n; i += 3) {
        unsigned v = (d[i] << 16) | (i + 1 < n ? d[i + 1] << 8 : 0) | (i + 2 < n ? d[i + 2] : 0);
        o += t[(v >> 18) & 63];
        o += t[(v >> 12) & 63];
        o += (i + 1 < n) ? t[(v >> 6) & 63] : '=';
        o += (i + 2 < n) ? t[v & 63] : '=';
    }
    return o;
}

std::string B64Decode(const std::string& s)
{
    static int tab[256];
    static bool init = false;
    if (!init) {
        memset(tab, -1, sizeof(tab));
        const char* t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        for (int i = 0; i < 64; i++) tab[(unsigned char)t[i]] = i;
        init = true;
    }
    std::string o;
    unsigned v = 0;
    int bits = 0;
    for (unsigned char c : s) {
        if (c == '=') break;
        int x = tab[c];
        if (x < 0) return {};
        v = (v << 6) | x;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            o += (char)((v >> bits) & 0xFF);
        }
    }
    return o;
}

uint32_t Fnv1a(const std::string& s)
{
    uint32_t h = 0x811C9DC5u;
    for (unsigned char c : s) { h ^= c; h *= 0x01000193u; }
    return h;
}

std::string HeaderValue(const std::string& hdr, const char* key);

bool RecvAll(SOCKET s, void* buf, int len)
{
    char* p = (char*)buf;
    while (len > 0) {
        int n = recv(s, p, len, 0);
        if (n <= 0) return false;
        p += n;
        len -= n;
    }
    return true;
}

bool SendAll(SOCKET s, const void* buf, int len)
{
    const char* p = (const char*)buf;
    while (len > 0) {
        int n = (int)send(s, p, len, WR_SEND_FLAGS);
        if (n <= 0) return false;
        p += n;
        len -= n;
    }
    return true;
}

bool SendWs(SOCKET s, const std::string& data, unsigned char op)
{
    std::string h;
    h += (char)(0x80 | op);
    size_t n = data.size();
    if (n < 126) h += (char)n;
    else if (n <= 0xFFFF) {
        h += (char)126;
        h += (char)((n >> 8) & 0xFF);
        h += (char)(n & 0xFF);
    } else {
        h += (char)127;
        for (int i = 7; i >= 0; i--) h += (char)((n >> (i * 8)) & 0xFF);
    }
    return SendAll(s, h.data(), (int)h.size()) &&
           (n == 0 || SendAll(s, data.data(), (int)n));
}

std::string Sha1(const std::string& s)
{
    uint32_t h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    std::string m = s;
    uint64_t bits = (uint64_t)m.size() * 8;
    m += (char)0x80;
    while (m.size() % 64 != 56) m += (char)0;
    for (int i = 7; i >= 0; i--) m += (char)((bits >> (i * 8)) & 0xFF);
    for (size_t off = 0; off < m.size(); off += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) {
            const unsigned char* q = (const unsigned char*)m.data() + off + i * 4;
            w[i] = ((uint32_t)q[0] << 24) | ((uint32_t)q[1] << 16) |
                   ((uint32_t)q[2] << 8) | q[3];
        }
        for (int i = 16; i < 80; i++)
            w[i] = Rol32(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
            uint32_t t = Rol32(a, 5) + f + e + k + w[i];
            e = d; d = c; c = Rol32(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    std::string o;
    for (int i = 0; i < 5; i++)
        for (int j = 3; j >= 0; j--) o += (char)((h[i] >> (j * 8)) & 0xFF);
    return o;
}
