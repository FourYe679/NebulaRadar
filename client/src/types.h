// 星野采集端内部类型与常量：仅采集与解析流程使用。
#pragma once
#include "common.h"
#include "wr.h"

struct Rule { std::string key, label, kind; };

struct Tables {
    std::vector<Rule> vehicles, itemRules;
    std::vector<std::string> playerKeys, airdropKeys, droppedKeys, secretKeys;
    std::string lblAirdrop, kAirdrop, kDropped, kPlayer, kOther, kVehicle, kSecret;

    Tables() {
        for (const auto& t : g_tVehicles)
            vehicles.push_back({WrStr(t.k), WrStr(t.l), WrStr(t.v)});
        for (const auto& t : g_tItemRules)
            itemRules.push_back({WrStr(t.k), {}, WrStr(t.v)});
        for (const auto& t : g_tPlayerKeys)   playerKeys.push_back(WrStr(t.k));
        for (const auto& t : g_tAirdropKeys)  airdropKeys.push_back(WrStr(t.k));
        for (const auto& t : g_tSecretKeys)   secretKeys.push_back(WrStr(t.k));
        for (const auto& t : g_tDroppedKeys)  droppedKeys.push_back(WrStr(t.k));
        lblAirdrop = WrStr(g_sLabelAirdrop);
        kAirdrop   = WrStr(g_sKindAirdrop);
        kDropped   = WrStr(g_sKindDropped);
        kPlayer    = WrStr(g_sKindPlayer);
        kOther     = WrStr(g_sKindOther);
        kVehicle   = WrStr(g_tVehicles[0].v);
        kSecret    = WrStr(g_sKindSecret);
    }
};

class Reader {
public:
    Reader(UE4& ue) : ue_(ue) {}

    bool ReadBytes(uint64_t a, void* out, size_t n)
    {
        uint8_t* dst = (uint8_t*)out;
        while (n) {
            uint64_t page = a & ~0xFFFULL;
            auto it = pages_.find(page);
            if (it == pages_.end()) {
                std::vector<uint8_t> b(0x1000);
                if (!ue_.Mem().Read(page, b.data(), 0x1000)) return false;
                it = pages_.emplace(page, std::move(b)).first;
            }
            uint64_t of = a - page;
            size_t chunk = (size_t)(0x1000 - of);
            if (chunk > n) chunk = n;
            memcpy(dst, it->second.data() + of, chunk);
            dst += chunk; a += chunk; n -= chunk;
        }
        return true;
    }

    uint32_t U32(uint64_t a)
    {
        uint32_t v = 0;
        ReadBytes(a, &v, 4);
        return v;
    }

    uint64_t U64(uint64_t a)
    {
        uint64_t v = 0;
        ReadBytes(a, &v, 8);
        return v;
    }

    float F32(uint64_t a)
    {
        uint32_t u = U32(a);
        float f;
        memcpy(&f, &u, 4);
        return f;
    }

    static bool Heap(uint64_t p)
    {
        return p >= 0x1000000ULL && p < 0x30000000000ULL && (p & 7) == 0;
    }

    uint64_t Ptr(uint64_t addr)
    {
        uint64_t v = U64(addr);
        uint64_t d = ue_.Dec().Dec(v);
        if (Heap(d)) return d;
        if (Heap(v)) return v;
        if (ue_.ValidPtr(d)) return d;
        if (ue_.ValidPtr(v)) return v;
        return d;
    }

    void PrefetchPages(std::vector<uint64_t> pages)
    {
        std::vector<uint64_t> todo;
        for (uint64_t p : pages) {
            if (!p || pages_.find(p) != pages_.end()) continue;
            todo.push_back(p);
        }
        if (todo.empty()) return;
        std::sort(todo.begin(), todo.end());
        todo.erase(std::unique(todo.begin(), todo.end()), todo.end());
        const size_t kChunk = 48;   
        for (size_t base = 0; base < todo.size(); base += kChunk) {
            size_t n = (std::min)(kChunk, todo.size() - base);
            uint64_t addrs[48]; uint32_t sizes[48];
            for (size_t i = 0; i < n; i++) { addrs[i] = todo[base + i]; sizes[i] = 0x1000; }
            std::vector<uint8_t> buf(n * 0x1000);
            uint64_t okMask = 0;
            bool batchOk = ue_.Mem().ReadBatch(addrs, sizes, (uint32_t)n,
                                               buf.data(), &okMask);
            if (batchOk) {
                for (size_t i = 0; i < n; i++)
                    pages_[todo[base + i]] = std::vector<uint8_t>(
                        buf.begin() + i * 0x1000, buf.begin() + (i + 1) * 0x1000);
            } else {
                
                for (size_t i = 0; i < n; i++) {
                    std::vector<uint8_t> b(0x1000);
                    ue_.Mem().Read(todo[base + i], b.data(), 0x1000);
                    pages_[todo[base + i]] = std::move(b);
                }
            }
        }
    }

    std::string Name(uint64_t obj)
    {
        uint32_t raw = U32(obj + off::ObjID);
        if (!raw) return {};
        uint32_t x = raw ^ off::XorKey1;
        uint32_t idx = ((x << off::Shift) & off::ShlMask) ^
                       rotr32_(x, off::Rot) ^ off::XorKey2;
        auto it = names_.find(idx);
        if (it != names_.end()) return it->second;
        std::string s = ue_.FName(idx);
        names_[idx] = s;
        return s;
    }

    Vec3 Pos(uint64_t actor)
    {
        Vec3 v;
        uint64_t comp = ue_.Ptr(actor + off::RootComponent);
        if (!ue_.ValidPtr(comp)) comp = ue_.Ptr(actor + off::Mesh);
        if (!ue_.ValidPtr(comp)) return v;
        for (uint32_t d : { 0x130u, off::ComponentLocation }) {
            Vec3 t{ F32(comp + d), F32(comp + d + 4), F32(comp + d + 8) };
            if (Sane(t)) { v = t; break; }
        }
        return v;
    }

    static bool Sane(const Vec3& v)
    {
        
        return std::isfinite(v.x) && std::isfinite(v.y) &&
               fabsf(v.x) > 0.001f && fabsf(v.y) > 0.001f &&
               fabsf(v.x) < 2000000 && fabsf(v.y) < 2000000 &&
               v.z > -100000 && v.z < 100000;
    }

private:
    static uint32_t rotr32_(uint32_t x, uint32_t n)
    {
        n &= 31;
        return n ? ((x >> n) | (x << (32 - n))) : x;
    }
    UE4& ue_;
    std::unordered_map<uint64_t, std::vector<uint8_t>> pages_;
    std::unordered_map<uint32_t, std::string> names_;
};

struct PlayerPose {
    uint64_t comp = 0;
    Vec3 pos;
    bool riding = false;
};

struct PawnLink {
    uint64_t pawn = 0, ps = 0, comp = 0;
    uint32_t fieldOff = 0;
    
    bool local = false;
};

struct EntLink {
    uint64_t obj = 0, comp = 0;
    std::string name, cls, kind;
    Vec3 pos;
};

struct ProfileFields {
    std::string clan, account;
    int level = 0, ping = 0, rep = 0;
};

struct ScanCache {
    std::string world;
    std::string stableMap, mapCandidate;
    int mapHits = 0;
    uint64_t worldPtr = 0;
    uint32_t objCount = 0;
    uint32_t tick = 0;
    std::vector<PawnLink> pawns;
    std::vector<EntLink> ents;
    
    std::unordered_map<uint64_t, std::string> psNames;
    
    std::unordered_map<uint64_t, int> psTeams;
    std::unordered_map<uint64_t, ProfileFields> psProfiles;
    
    uint32_t emptyStreak = 0;
    uint32_t lastFull = 0;
    bool forceFull = false;
    bool scanning = false;
    uint32_t levelScanTick = UINT32_MAX;
    bool levelPawnsActive = false;
    uint32_t scanBase = 0, scanTotal = 0;
    std::vector<EntLink> pendingEnts;
    std::vector<PawnLink> pendingPawns;
    std::unordered_map<uint64_t, std::string> pendingWeapons;
    std::unordered_map<uint64_t, size_t> pendingPs;
    
    uint64_t gs = 0, arr = 0;
    
    uint64_t localPs = 0, localCtl = 0, localPawn = 0;
    
    std::unordered_map<uint64_t, std::string> weaponObjs;
};

inline const WORD kGreen = FOREGROUND_GREEN | FOREGROUND_INTENSITY;

inline const WORD kCyan = FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY;

inline const WORD kGrey = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;

inline const char* const kBannerArt[] = {
    "███╗   ██╗███████╗██████╗ ██╗   ██╗██╗      █████╗ ",
    "████╗  ██║██╔════╝██╔══██╗██║   ██║██║     ██╔══██╗",
    "██╔██╗ ██║█████╗  ██████╔╝██║   ██║██║     ███████║",
    "██║╚██╗██║██╔══╝  ██╔══██╗██║   ██║██║     ██╔══██║",
    "██║ ╚████║███████╗██████╔╝╚██████╔╝███████╗██║  ██║",
    "╚═╝  ╚═══╝╚══════╝╚═════╝  ╚═════╝ ╚══════╝╚═╝  ╚═╝"
};
