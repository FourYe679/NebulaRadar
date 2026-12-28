// 进程内存读写：打开目标进程，按地址读取标量、字符串与批量数据。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

Memory::~Memory()
{
    if (process_ && process_ != INVALID_HANDLE_VALUE) CloseHandle(process_);
}

bool Memory::Open(DWORD pid)
{
    if (process_ && process_ != INVALID_HANDLE_VALUE) {
        CloseHandle(process_);
        process_ = INVALID_HANDLE_VALUE;
    }
    pid_ = 0;
    base_ = 0;
    if (!pid) return false;

    // 采集只需要查询进程信息和读取内存，不请求写入或调试权限。
    process_ = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!process_) {
        NebulaLog("OpenProcess failed pid=%lu err=%lu", pid, GetLastError());
        return false;
    }
    pid_ = pid;
    base_ = 0x140000000ULL; // 64 位游戏主模块的固定映像基址。
    NebulaLog("user-mode memory pid=%lu base=0x%llx", pid_, base_);
    return true;
}

bool Memory::Read(uint64_t addr, void* buf, uint32_t size)
{
    if (!process_ || process_ == INVALID_HANDLE_VALUE || !addr || !buf || !size) return false;
    SIZE_T done = 0;
    if (!ReadProcessMemory(process_, (LPCVOID)(uintptr_t)addr, buf, size, &done)) {
        if (done && done < size) memset((char*)buf + done, 0, size - (uint32_t)done);
        return false;
    }
    return done == size;
}

uint32_t Memory::Read32(uint64_t addr)
{
    uint32_t v = 0;
    Read(addr, &v, 4);
    return v;
}

uint64_t Memory::Read64(uint64_t addr)
{
    uint64_t v = 0;
    Read(addr, &v, 8);
    return v;
}

bool Memory::ReadBatch(const uint64_t* addrs, const uint32_t* sizes,
                       uint32_t count, uint8_t* out, uint64_t* okMask)
{
    if (!addrs || !sizes || !count || count > 64 || !out || !okMask) return false;
    *okMask = 0;
    size_t offset = 0;
    // 保留原批量读取接口：逐页读取并记录成功位，调用方仍按连续缓冲区取页。
    for (uint32_t i = 0; i < count; i++) {
        if (Read(addrs[i], out + offset, sizes[i])) *okMask |= (1ULL << i);
        else memset(out + offset, 0, sizes[i]);
        offset += sizes[i];
    }
    return true;
}

std::string Memory::ReadCstr(uint64_t addr, uint32_t max)
{
    if (!addr || max > 512) return {};
    char b[512]{};
    if (!Read(addr, b, max)) return {};
    b[max - 1] = 0;
    return std::string(b);
}

float Memory::ReadFloat(uint64_t addr)
{
    float v = 0;
    Read(addr, &v, 4);
    return v;
}

std::wstring Memory::ReadWstr(uint64_t addr, uint32_t maxChars)
{
    if (!addr || maxChars == 0 || maxChars > 256) return {};
    wchar_t b[256]{};
    if (!Read(addr, b, maxChars * 2)) return {};
    b[maxChars - 1] = 0;
    return std::wstring(b);
}
