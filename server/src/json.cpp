// JSON 基础输出：字符串转义与数字格式化。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

std::string Js(const std::string& s)
{
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') { o += '\\'; o += (char)c; }
        else if (c == '\n') o += "\\n";
        else if (c == '\r') o += "\\r";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
        else o += (char)c;
    }
    return o + "\"";
}

std::string Nf(double v)
{
    if (!std::isfinite(v)) v = 0;
    char b[64];
    snprintf(b, sizeof(b), "%.12g", v);
    return std::string(b);
}
