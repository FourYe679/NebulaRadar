// 压缩编码：Adler-32、规范哈夫曼与存储块 zlib 流。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

uint32_t Adler32(const std::string& s)
{
    uint32_t a = 1, b = 0;
    for (unsigned char c : s) {
        a = (a + c) % 65521;
        b = (b + a) % 65521;
    }
    return (b << 16) | a;
}

void Canonical(const uint8_t* lens, int n, HuffCode* out)
{
    int count[16] = {}, next[16] = {}, code = 0;
    for (int i = 0; i < n; i++) count[lens[i]]++;
    for (int b = 1; b <= 15; b++) { code = (code + count[b - 1]) << 1; next[b] = code; }
    for (int i = 0; i < n; i++)
        if (lens[i]) { out[i].code = ReverseCode(next[lens[i]]++, lens[i]); out[i].len = lens[i]; }
}

int DistanceCode(int dist, int* extra, int* extraBits)
{
    for (int i = 29; i >= 0; i--)
        if (dist >= kDistBase[i]) {
            *extra = dist - kDistBase[i]; *extraBits = kDistExtra[i]; return i;
        }
    return 0;
}

int LengthCode(int len, int* extra, int* extraBits)
{
    for (int i = 28; i >= 0; i--)
        if (len >= kLenBase[i]) {
            *extra = len - kLenBase[i]; *extraBits = kLenExtra[i]; return 257 + i;
        }
    return 257;
}

uint32_t ReverseCode(uint32_t c, int n)
{
    uint32_t r = 0;
    for (int i = 0; i < n; i++) { r = (r << 1) | (c & 1); c >>= 1; }
    return r;
}

uint32_t Rol32(uint32_t v, int n) { return (v << n) | (v >> (32 - n)); }

std::string ZlibStore(const std::string& in)
{
    uint8_t ll[288], dl[30];
    for (int i = 0; i < 288; i++)
        ll[i] = (i < 144) ? 8 : (i < 256) ? 9 : (i < 280) ? 7 : 8;
    for (int i = 0; i < 30; i++) dl[i] = 5;
    HuffCode lc[288], dc[30];
    Canonical(ll, 288, lc);
    Canonical(dl, 30, dc);

    BitWriter bw;
    bw.Put(3, 3);   // BFINAL=1, BTYPE=01
    const size_t n = in.size();
    std::vector<int> head(32768, -1), prev(n, -1);
    auto hash = [&](size_t p) -> uint32_t {
        uint32_t a = (unsigned char)in[p], b = (unsigned char)in[p + 1],
                 c = (unsigned char)in[p + 2];
        return ((a << 10) ^ (b << 5) ^ c) & 32767;
    };
    auto insert = [&](size_t p) {
        if (p + 2 >= n) return;
        uint32_t h = hash(p);
        prev[p] = head[h];
        head[h] = (int)p;
    };
    size_t p = 0;
    while (p < n) {
        int bestLen = 0, bestDist = 0;
        if (p + 2 < n) {
            int cand = head[hash(p)], tries = 0;
            while (cand >= 0 && p - (size_t)cand <= 32768 && tries++ < 48) {
                if (in[(size_t)cand + bestLen] == in[p + bestLen]) {
                    size_t l = 0, max = std::min<size_t>(258, n - p);
                    while (l < max && in[(size_t)cand + l] == in[p + l]) l++;
                    if ((int)l > bestLen) {
                        bestLen = (int)l; bestDist = (int)(p - (size_t)cand);
                        if (bestLen >= 258) break;
                    }
                }
                cand = prev[(size_t)cand];
            }
        }
        if (bestLen >= 3 && bestDist >= 1) {
            int extra = 0, eb = 0, sym = LengthCode(bestLen, &extra, &eb);
            bw.Put(lc[sym].code, lc[sym].len);
            if (eb) bw.Put((uint32_t)extra, eb);
            int dextra = 0, deb = 0, ds = DistanceCode(bestDist, &dextra, &deb);
            bw.Put(dc[ds].code, dc[ds].len);
            if (deb) bw.Put((uint32_t)dextra, deb);
            for (int k = 0; k < bestLen; k++) insert(p + k);
            p += bestLen;
        } else {
            unsigned char c = (unsigned char)in[p];
            bw.Put(lc[c].code, lc[c].len);
            insert(p);
            p++;
        }
    }
    bw.Put(lc[256].code, lc[256].len);   // EOB
    bw.Flush();

    std::string o;
    o += (char)0x78;
    o += (char)0x01;
    o += bw.out;
    uint32_t ad = Adler32(in);
    for (int i = 3; i >= 0; i--) o += (char)((ad >> (i * 8)) & 0xFF);
    return o;
}
