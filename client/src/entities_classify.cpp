// 实体分类：类名归一、载具与空投识别、武器显示名。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

std::string Classify(const std::string& n, std::string* label)
{
    // FName 重复度极高，缓存分类结果，避免全量扫描时对 40 万对象反复跑规则表
    struct Cached { std::string label, kind; };
    static std::unordered_map<std::string, Cached> cache;
    auto hit = cache.find(n);
    if (hit != cache.end()) { *label = hit->second.label; return hit->second.kind; }

    const Tables& t = T();
    std::string kind, lbl;
    if (IsVehicleClass(n))
        for (const auto& v : t.vehicles)
            if (Contains(n, v.key)) { lbl = v.label; kind = v.kind; break; }
    if (kind.empty() && IsAirdropClass(n)) {
        lbl = t.lblAirdrop;
        kind = t.kAirdrop;
    }
    if (kind.empty())
        for (const auto& k : t.secretKeys)
            if (Contains(n, k)) { lbl = n; kind = t.kSecret; break; }
    bool dropped = false;
    if (kind.empty())
        for (const auto& k : t.droppedKeys)
            if (Contains(n, k)) { dropped = true; break; }
    if (kind.empty() && dropped) {
        lbl = n;
        kind = t.kDropped;
        for (const auto& r : t.itemRules)
            if (Contains(n, r.key)) { kind = r.kind; break; }
    }
    if (kind.empty()) {
        bool player = false;
        for (const auto& k : t.playerKeys)
            if (Contains(n, k)) { player = true; break; }
        lbl = n;
        kind = player ? t.kPlayer : t.kOther;
    }
    *label = lbl;
    cache.emplace(n, Cached{ lbl, kind });
    return kind;
}

bool Contains(const std::string& s, const std::string& k)
{
    return s.find(k) != std::string::npos;
}

bool IsAirdropClass(const std::string& n)
{
    // 只接收空投箱实体；空投区域、运输机和配置对象都不是可拾取空投。
    return n.rfind("Carapackage", 0) == 0 &&
           n.size() > 2 && n.compare(n.size() - 2, 2, "_C") == 0;
}

bool IsAssetName(const std::string& n)
{
    if (n.rfind("ST_", 0) == 0 || n.rfind("NS_", 0) == 0 ||
        n.rfind("ABP_", 0) == 0 || n.rfind("SK_", 0) == 0 ||
        n.rfind("Character_Anim", 0) == 0)
        return true;
    return n.find("Anim") != std::string::npos ||
           n.find("ItemNames") != std::string::npos ||
           n.find("Descriptions") != std::string::npos;
}

bool IsPlayableMap(const std::string& n)
{
    if (n.empty() || n.size() > 64) return false;
    static const char* kBad[] = { "Lobby", "Persistent", "Frontend", "Login",
                                 "Transition", "Loading", "Menu", "Entry" };
    for (const char* b : kBad) if (n.find(b) != std::string::npos) return false;
    return true;
}

bool IsVehicleClass(const std::string& n)
{
    if (n.rfind("BP_", 0) != 0) return false;
    if (n.find("_C") == std::string::npos) return false;
    static const char* kBad[] = {
        "Driver", "Aim", "Steering", "Hang", "Seat", "Stand", "Exhaust",
        "Muffler", "Vanishing", "Meter", "Button", "Legs", "Liftoff",
        "Muzzle", "Sound", "Effect", "Particle", "EmPickup", "ItemPickup",
        "Combat", "Rifle", "Wheel", "Light"
    };
    for (const char* b : kBad)
        if (n.find(b) != std::string::npos) return false;
    return true;
}

const Tables& T() { static const Tables t; return t; }

std::string WeaponName(const std::string& n)
{
    size_t p = n.rfind('_');
    if (p != std::string::npos && p + 1 < n.size()) {
        bool digits = true;
        for (size_t i = p + 1; i < n.size(); i++)
            if (n[i] < '0' || n[i] > '9') { digits = false; break; }
        if (digits) return n.substr(0, p);
    }
    return n;
}
