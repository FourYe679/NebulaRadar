// 平台与文件工具：可执行目录、时间戳、路径与文件读取。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

std::string BaseName(std::string n)
{
    if (n.rfind("Default__", 0) == 0) n = n.substr(9);
    std::replace(n.begin(), n.end(), '\\', '/');
    size_t i = n.find_last_of('/');
    if (i != std::string::npos) n = n.substr(i + 1);
    return n;
}

std::string ExeDir()
{
    char p[MAX_PATH]{};
#ifdef _WIN32
    GetModuleFileNameA(nullptr, p, MAX_PATH);
#else
    ssize_t n = readlink("/proc/self/exe", p, sizeof(p) - 1);
    if (n <= 0) return ".";
    p[n] = 0;
#endif
    std::string s(p);
    size_t i = s.find_last_of("\\/");
    return i == std::string::npos ? std::string(".") : s.substr(0, i);
}

bool IsFile(const std::string& path)
{
#ifdef _WIN32
    DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st{};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
#endif
}

double NowSec()
{
#ifdef _WIN32
    FILETIME ft{};
    GetSystemTimeAsFileTime(&ft);
    ULARGE_INTEGER u{};
    u.HighPart = ft.dwHighDateTime;
    u.LowPart = ft.dwLowDateTime;
    return (double)(u.QuadPart - 116444736000000000ULL) / 1e7;
#else
    timespec ts{};
    clock_gettime(CLOCK_REALTIME, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
#endif
}

std::string ReadFile(const std::string& path)
{
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return {};
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    std::string s(n > 0 ? (size_t)n : 0, '\0');
    if (n > 0) fread(&s[0], 1, (size_t)n, f);
    fclose(f);
    return s;
}

ULONGLONG TickMs()
{
#ifdef _WIN32
    return GetTickCount64();
#else
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (ULONGLONG)ts.tv_sec * 1000 + (ULONGLONG)ts.tv_nsec / 1000000;
#endif
}
