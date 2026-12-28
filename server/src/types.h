// 星野服务端类型定义：压缩、JSON、资源与连接状态结构。
#pragma once
#include "common.h"

struct BitWriter {
    std::string out;
    uint64_t bits = 0;
    int nbits = 0;
    void Put(uint32_t v, int n)
    {
        bits |= (uint64_t)(v & ((1u << n) - 1)) << nbits;
        nbits += n;
        while (nbits >= 8) { out += (char)(bits & 0xFF); bits >>= 8; nbits -= 8; }
    }
    void Flush()
    {
        if (nbits > 0) { out += (char)(bits & 0xFF); bits = 0; nbits = 0; }
    }
};

struct HuffCode { uint32_t code; uint8_t len; };

struct JVal {
    enum Type { NIL, BOOL, NUM, STR, ARR, OBJ } type = NIL;
    bool b = false;
    double num = 0;
    std::string str;
    std::vector<JVal> arr;
    std::map<std::string, JVal> obj;

    const JVal* Get(const char* k) const
    {
        if (type != OBJ) return nullptr;
        auto it = obj.find(k);
        return it == obj.end() ? nullptr : &it->second;
    }
    double D(double dv = 0) const { return type == NUM ? num : (type == BOOL ? (b ? 1 : 0) : dv); }
    std::string S() const { return type == STR ? str : std::string(); }
    bool B() const { return type == BOOL ? b : (type == NUM ? num != 0 : false); }
};

struct JParser {
    const std::string& s;
    size_t p = 0;
    explicit JParser(const std::string& text) : s(text) {}

    void Ws() { while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) p++; }
    static void Utf8(std::string& o, unsigned cp)
    {
        if (cp < 0x80) o += (char)cp;
        else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 63)); }
        else if (cp < 0x10000) {
            o += (char)(0xE0 | (cp >> 12));
            o += (char)(0x80 | ((cp >> 6) & 63));
            o += (char)(0x80 | (cp & 63));
        } else {
            o += (char)(0xF0 | (cp >> 18));
            o += (char)(0x80 | ((cp >> 12) & 63));
            o += (char)(0x80 | ((cp >> 6) & 63));
            o += (char)(0x80 | (cp & 63));
        }
    }
    std::string Str()
    {
        std::string o;
        if (p >= s.size() || s[p] != '"') return o;
        p++;
        while (p < s.size()) {
            char c = s[p++];
            if (c == '"') break;
            if (c != '\\') { o += c; continue; }
            if (p >= s.size()) break;
            char e = s[p++];
            if (e == 'n') o += '\n';
            else if (e == 'r') o += '\r';
            else if (e == 't') o += '\t';
            else if (e == 'b') o += '\b';
            else if (e == 'f') o += '\f';
            else if (e == 'u') {
                unsigned cp = 0;
                for (int i = 0; i < 4 && p < s.size(); i++) {
                    char h = s[p++];
                    cp = cp * 16 + (h >= '0' && h <= '9' ? h - '0' :
                                    (h | 32) >= 'a' && (h | 32) <= 'f' ? (h | 32) - 'a' + 10 : 0);
                }
                Utf8(o, cp);
            } else o += e;
        }
        return o;
    }
    JVal Val()
    {
        Ws();
        JVal v;
        if (p >= s.size()) return v;
        char c = s[p];
        if (c == '"') { v.type = JVal::STR; v.str = Str(); return v; }
        if (c == '{') {
            v.type = JVal::OBJ;
            p++;
            Ws();
            while (p < s.size() && s[p] != '}') {
                Ws();
                if (s[p] != '"') break;
                std::string k = Str();
                Ws();
                if (p < s.size() && s[p] == ':') p++;
                v.obj[k] = Val();
                Ws();
                if (p < s.size() && s[p] == ',') p++;
                else break;
            }
            if (p < s.size()) p++;
            return v;
        }
        if (c == '[') {
            v.type = JVal::ARR;
            p++;
            Ws();
            while (p < s.size() && s[p] != ']') {
                v.arr.push_back(Val());
                Ws();
                if (p < s.size() && s[p] == ',') p++;
                else break;
            }
            if (p < s.size()) p++;
            return v;
        }
        size_t st = p;
        while (p < s.size() && strchr("-+0123456789.eEtruefalsnul", s[p])) p++;
        std::string t = s.substr(st, p - st);
        if (t == "true") { v.type = JVal::BOOL; v.b = true; }
        else if (t == "false") { v.type = JVal::BOOL; v.b = false; }
        else if (t == "null" || t.empty()) { v.type = JVal::NIL; }
        else { v.type = JVal::NUM; v.num = strtod(t.c_str(), nullptr); }
        return v;
    }
};

struct TileSpec { int cols = 8, rows = 8; std::vector<std::string> tiles; };

struct Profile { int level, ping, rep; std::string m1, m2; };

struct Client {
    SOCKET s = INVALID_SOCKET;
    std::string pin;
    bool collector = false;
};

struct Session {
    std::string frame, raw, lastMap;
    double lastData = 0.0;
    bool hasFrame = false;
    ULONGLONG lastBroadcast = 0;
};
