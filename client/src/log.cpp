// 日志与控制台：分级输出、颜色、横幅与退出信号。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

void Banner(const Config&)
{
    LogMinus("");
    ConColor(kCyan);
    for (const char* line : kBannerArt) {
        printf("[-]                       ");
        printf("%s\n", line);
    }
    ConReset();
    LogMinus("");
    LogPlus("欢迎使用 星野 Nebula 雷达");
    SetConsoleTitleA("NeBula");
}

void ConColor(WORD c)
{
    if (g_con && g_con != INVALID_HANDLE_VALUE) SetConsoleTextAttribute(g_con, c);
}

void ConInit()
{
    SetConsoleOutputCP(CP_UTF8);
    g_con = GetStdHandle(STD_OUTPUT_HANDLE);
    CONSOLE_SCREEN_BUFFER_INFO ci{};
    if (g_con != INVALID_HANDLE_VALUE && GetConsoleScreenBufferInfo(g_con, &ci))
        g_conDef = ci.wAttributes;
}

void ConReset() { ConColor(g_conDef); }

BOOL WINAPI ConsoleHandler(DWORD type)
{
    if (type == CTRL_C_EVENT || type == CTRL_BREAK_EVENT || type == CTRL_CLOSE_EVENT) {
        g_stop = true;
        if (type == CTRL_CLOSE_EVENT)
            for (int i = 0; i < 40 && !g_done; i++) Sleep(25);
    }
    return TRUE;
}

void LogInfo(const char*, ...) {}

void LogMinus(const char* fmt, ...)
{
    char b[1024]{};
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    LogTag("[-]  ", kGrey, b);
}

void LogPlus(const char* fmt, ...)
{
    char b[1024]{};
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    LogTag("[+]  ", kGreen, b);
}

void LogTag(const char* tag, WORD color, const char* text)
{
    ConColor(color);
    printf("%s", tag);
    ConReset();
    printf("%s\n", text);
}

void NebulaLog(const char*, ...) {}
