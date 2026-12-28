// 星野采集端内部声明：全局状态、内联辅助与自由函数。
#pragma once
#include "types.h"

// ---- 全局状态 ----
extern ScanCache g_scan;
extern std::atomic<bool> g_stop, g_done;
extern HANDLE g_con;
extern WORD g_conDef;

// ---- 内联辅助 ----
static inline uint64_t rol64(uint64_t x, uint64_t n)
{
    n &= 63;
    return n ? ((x << n) | (x >> (64 - n))) : x;
}
static inline uint64_t rol8(uint64_t x, uint64_t n)
{
    n &= 7;
    if (!n) return x;
    uint64_t lo = x & 0xFF;
    lo = ((lo << n) | (lo >> (8 - n))) & 0xFF;
    return (x & ~0xFFULL) | lo;
}
static inline uint32_t rotr32(uint32_t x, uint32_t n)
{
    n &= 31;
    return n ? ((x >> n) | (x << (32 - n))) : x;
}

// ---- 自由函数 ----
uint32_t DecNameIndex(uint32_t v);
std::string B64(const uint8_t* d, size_t n);
uint32_t Fnv1a(const uint8_t* d, size_t n);
std::string WrapUpload(const std::string& payload, const std::string& pin, uint32_t seq);
std::string WToUtf8(const std::wstring& w);
const Tables& T();
bool Contains(const std::string& s, const std::string& k);
bool IsAssetName(const std::string& n);
bool IsVehicleClass(const std::string& n);
bool IsAirdropClass(const std::string& n);
std::string Classify(const std::string& n, std::string* label);
std::string JsonEsc(const std::string& s);
std::string JsonF(float v);
float QuatYaw(Reader& r, uint64_t comp);
PlayerPose ReadPlayerPose(Reader& r, UE4& ue, uint64_t pawn, uint64_t pawnComp, bool isSelf);
std::string WeaponName(const std::string& n);
std::vector<PawnLink> ScanLevelPlayers( Reader& r, UE4& ue, const std::unordered_map<uint64_t, size_t>& psIndex);
bool IsPlayableMap(const std::string& n);
ProfileFields ReadProfile(UE4& ue, uint64_t ps, const std::string& name);
const ProfileFields& CachedProfile(UE4& ue, uint64_t ps, uint32_t idx, const std::string& name);
bool Collect(UE4& ue, Snapshot& out);
std::string SnapshotJson(const Snapshot& s);
void ConInit();
void ConColor(WORD c);
void ConReset();
void LogTag(const char* tag, WORD color, const char* text);
void LogPlus(const char* fmt, ...);
void LogMinus(const char* fmt, ...);
void LogInfo(const char*, ...);
void NebulaLog(const char*, ...);
BOOL WINAPI ConsoleHandler(DWORD type);
void Banner(const Config&);
void ShowPin(const Config& cfg);
bool Handshake(WSClient& ws, Config& cfg, const std::string& kPinPrefix, const std::string& kPinOk, const std::string& kClaimPrefix, const std::string& kAssignPrefix, bool reuse);
void Usage();
DWORD AutoGamePid();
Config Parse(int argc, char** argv);
int main(int argc, char** argv);
