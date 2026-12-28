
// 星野采集端公共声明：版本偏移、用户态内存读取、UE 对象解析及网络上传接口。
#pragma once
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <winsock2.h>
#include <cstdint>
#include <string>
#include <vector>
#include "obf_strings.h"

namespace off {
    constexpr uint64_t StubDecrypt   = 0x14385E28;  
    constexpr uint64_t UWorldSlot    = 0x15E70B58;
    constexpr uint64_t GNamesSlot    = 0x16112650;
    constexpr uint64_t GObjectsSlot  = 0x15E32908;
    constexpr uint64_t GObjectsCount = 0x15E32918;  
    constexpr uint32_t ChunkSize     = 0x3FB8;      
    constexpr uint32_t ItemStride    = 0x18;        
    constexpr uint32_t ObjID         = 0x08;        
    constexpr uint32_t NameEntryStr  = 0x10;        

    constexpr uint32_t XorKey1 = 0x661B9583;
    constexpr uint32_t XorKey2 = 0x76DB613C;
    constexpr uint32_t Rot     = 5;
    constexpr uint32_t Shift   = 11;
    constexpr uint32_t ShlMask = 0xFFFF0000;

    constexpr uint32_t GameState          = 0x4C0;
    constexpr uint32_t CurrentLevel       = 0x2B0;
    constexpr uint32_t ActorsArrayLevel   = 0xD8;
    constexpr uint32_t PlayerArray        = 0x420;
    constexpr uint32_t PlayerName         = 0x470;
    constexpr uint32_t LastTeamNum        = 0x4F8;
    constexpr uint32_t PS_Controller      = 0x4C8;
    constexpr uint32_t Controller_Pawn    = 0x4B0;   
    constexpr uint32_t Pawn_PlayerState   = 0x440;
    
    constexpr uint32_t GameInstance       = 0x290;
    constexpr uint32_t LocalPlayers       = 0x90;
    constexpr uint32_t LP_PlayerController= 0x30;
    constexpr uint32_t Mesh               = 0x4C0;
    constexpr uint32_t RootComponent      = 0xF8;
    constexpr uint32_t ComponentLocation  = 0x98;
    // 非本机 Actor 的同步绝对坐标；本机该字段可能停留在旧位置。
    constexpr uint32_t ActorLocation      = 0x98;
    constexpr uint32_t WorldOrigin        = 0x298;
    constexpr uint32_t RotPitch           = 0xA4;
    constexpr uint32_t RotYaw             = 0xA8;
    constexpr uint32_t CharacterName      = 0x1868;
    constexpr uint32_t VehicleRiderComponent = 0x1EF0; // 相对角色 Pawn
    constexpr uint32_t InVehicle            = 0x824;  // bIsInVehicle_CP 的 bit0，远端也复制
    constexpr uint32_t LastVehiclePawn    = 0x180;     // 相对 VehicleRiderComponent
    constexpr uint32_t SeatIndex          = 0x148;     // 相对 VehicleRiderComponent，未乘坐为 -1
    constexpr uint32_t PlayerCameraMgr    = 0x4D8;
    constexpr uint32_t CameraCacheLoc     = 0xBF0;

    // 玩家资料字段（2612.1.2.7 偏移表，均相对 PlayerState）。
    // FWuCharacterClanInfo::ClanTag 与 FWuPubgIdData::ClanTag 均为内嵌 FString。
    constexpr uint32_t ProfilePing       = 0x464;
    constexpr uint32_t AccountId         = 0x9B8;
    constexpr uint32_t CharacterClanInfo = 0x8C8;
    constexpr uint32_t CharacterClanTag  = CharacterClanInfo + 0x20;
    constexpr uint32_t PubgIdData        = 0xC70;
    constexpr uint32_t PubgIdClanTag     = PubgIdData + 0x70;
    constexpr uint32_t SurvivalTier      = 0xC78;
    constexpr uint32_t SurvivalLevel     = 0xC7C;
    // 相对本地 PlayerController：正在观看本玩家的观众数（真实复制字段）。
    constexpr uint32_t SpectatedCount    = 0x1100;
}

namespace off_alt {
    constexpr uint64_t StubDecrypt  = 0x14395A28;
    constexpr uint64_t UWorldSlot   = 0x15E83C58;
    constexpr uint64_t GNamesSlot   = 0x161255B0;
    constexpr uint64_t GObjectsSlot = 0x15E45A08;
}

struct Config {
    std::string  host = "127.0.0.1";
    uint16_t     port = 1004;
    std::string  pin  = WrStr(g_sDefaultPin);
    bool         pinForced = false;
    std::string  path = "/";
    int          intervalMs = 50;      // 20 Hz 上传
    bool         altSlots = false;
    DWORD        forcedPid = 0;
};

class Memory {
public:
    bool Open(DWORD pid);
    ~Memory();
    DWORD Pid() const { return pid_; }
    uint64_t Base() const { return base_; }
    bool Read(uint64_t addr, void* buf, uint32_t size);
    
    bool ReadBatch(const uint64_t* addrs, const uint32_t* sizes,
                   uint32_t count, uint8_t* out, uint64_t* okMask);
    uint64_t Read64(uint64_t addr);
    uint32_t Read32(uint64_t addr);
    float    ReadFloat(uint64_t addr);
    std::string ReadCstr(uint64_t addr, uint32_t max);
    std::wstring ReadWstr(uint64_t addr, uint32_t maxChars);
private:
    HANDLE process_ = INVALID_HANDLE_VALUE;
    DWORD pid_ = 0;
    uint64_t base_ = 0;
};

struct Op { uint8_t type; uint64_t imm; };
enum : uint8_t { OP_XOR, OP_ADD, OP_SUB, OP_ROL, OP_ROR, OP_ROL8, OP_ROR8 };
class Decryptor {
public:
    bool Init(Memory& mem, uint64_t stubRva);
    uint64_t Dec(uint64_t v) const;
    const std::vector<Op>& Ops() const { return ops_; }
private:
    std::vector<Op> ops_;
};

class UE4 {
public:
    bool Init(Memory& mem, Decryptor& dec, const Config& cfg);
    uint64_t RefreshWorld();        
    uint64_t World() const { return world_; }
    uint64_t Pool() const { return pool_; }
    uint64_t Objects() const { return objects_; }
    uint32_t ObjectCount() const { return objCount_; }
    std::string FName(uint32_t idx);
    std::string ObjectName(uint64_t obj);
    uint64_t Ptr(uint64_t addr);           
    bool ValidPtr(uint64_t p) const;
    const Config& Cfg() const { return *cfg_; }
    Memory& Mem() { return *mem_; }
    Decryptor& Dec() { return *dec_; }
private:
    Memory* mem_ = nullptr;
    Decryptor* dec_ = nullptr;
    const Config* cfg_ = nullptr;
    uint64_t world_ = 0, pool_ = 0, chunks_ = 0, objects_ = 0, moduleBase_ = 0;
    uint32_t numEl_ = 0, numCh_ = 0, objCount_ = 0;
};

struct Vec3 { float x = 0, y = 0, z = 0; };
struct PlayerEnt {
    std::string name, account, clan;
    std::vector<std::string> weapons;   
    Vec3 pos;
    float yaw = 0, health = 100;
    float dbg[8] = {};
    int team = 0, kills = 0;
    int level = 0, ping = 0, rep = 0;
    bool alive = true, isSelf = false;
    uint64_t ps = 0;          
};
struct SimpleEnt {
    std::string name;     
    std::string cls;      
    std::string kind;     
    Vec3 pos;
    int level = 0;
};
struct Snapshot {
    std::string map;
    std::vector<PlayerEnt> players;
    std::vector<SimpleEnt> entities;
    Vec3 self;
    float zoneRadius = 0, zoneX = 0, zoneY = 0;
    uint64_t tick = 0;
    uint32_t fogHidden = 0;   
    uint32_t spectators = 0;  // 采集端读取的「观看本玩家人数」
};
bool Collect(UE4& ue, Snapshot& out);
std::string SnapshotJson(const Snapshot& s);

class WSClient {
public:
    bool Connect(const std::string& host, uint16_t port, const std::string& path);
    bool SendText(const std::string& text);
    bool SendPing();
    bool Pump(int timeoutMs);            
    void Close();
    const std::string& Pending() const { return pending_; }
    void ClearPending() { pending_.clear(); }
    uint32_t PingCount() const { return pingCount_; }
    uint32_t PongCount() const { return pongCount_; }
    DWORD LastPongAt() const { return lastPongAt_; }
private:
    SOCKET sock_ = INVALID_SOCKET;
    std::string pending_;
    bool handshakeDone_ = false;
    uint32_t pingCount_ = 0, pongCount_ = 0;
    DWORD lastPongAt_ = 0;
    bool SendFrame(const void* data, size_t len, uint8_t opcode);
    bool RecvExact(void* buf, int len);
};

std::string WToUtf8(const std::wstring& w);
std::string WrapUpload(const std::string& payload, const std::string& pin, uint32_t seq);

// 统一的 CMD 时间戳日志（实现在 main.cpp），供各模块输出诊断信息。
void NebulaLog(const char* fmt, ...);
