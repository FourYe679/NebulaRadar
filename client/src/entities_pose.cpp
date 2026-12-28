// 实体读取：玩家坐标、朝向、资料与关卡扫描。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

const ProfileFields& CachedProfile(UE4& ue, uint64_t ps, uint32_t idx, const std::string& name)
{
    auto it = g_scan.psProfiles.find(ps);
    if (it == g_scan.psProfiles.end() || (g_scan.tick % 20) == (idx % 20)) {
        ProfileFields f = ReadProfile(ue, ps, name);
        it = g_scan.psProfiles.insert_or_assign(ps, f).first;
    }
    return it->second;
}

float QuatYaw(Reader& r, uint64_t comp)
{
    float qx = r.F32(comp + 0x120), qy = r.F32(comp + 0x124);
    float qz = r.F32(comp + 0x128), qw = r.F32(comp + 0x12C);
    float norm2 = qx*qx + qy*qy + qz*qz + qw*qw;
    if (!std::isfinite(norm2) || norm2 <= 0.5f || norm2 >= 2.0f) return 0;
    return std::atan2(2.0f * (qw*qz + qx*qy),
                      1.0f - 2.0f * (qy*qy + qz*qz))
           * 180.0f / 3.14159265358979323846f;
}

PlayerPose ReadPlayerPose(Reader& r, UE4& ue, uint64_t pawn, uint64_t pawnComp, bool isSelf)
{
    PlayerPose pose;
    pose.comp = pawnComp;
    if (!isSelf) {
        // 非本机 Pawn 的 0x98 已由游戏维护为地图绝对坐标。
        pose.pos = Vec3{ r.F32(pawn + off::ActorLocation),
                         r.F32(pawn + off::ActorLocation + 4),
                         r.F32(pawn + off::ActorLocation + 8) };
        return pose;
    }

    // 本机不会及时更新上述同步字段，使用当前 RootComponent 局部坐标加实测世界平移量。
    if (!ue.ValidPtr(pawnComp)) return pose;
    pose.pos = Vec3{ r.F32(pawnComp + 0x130), r.F32(pawnComp + 0x134), r.F32(pawnComp + 0x138) };
    pose.pos.x += (int32_t)r.U32(ue.World() + off::WorldOrigin);
    pose.pos.y += (int32_t)r.U32(ue.World() + off::WorldOrigin + 4);
    pose.pos.z += (int32_t)r.U32(ue.World() + off::WorldOrigin + 8);
    return pose;
}

ProfileFields ReadProfile(UE4& ue, uint64_t ps, const std::string& name)
{
    ProfileFields f;
    Memory& m = ue.Mem();
    // 生存等级上限 500；超出范围的是其它内存字段，留空而不是显示假等级。
    uint32_t lv = m.Read32(ps + off::SurvivalLevel);
    if (lv >= 1 && lv <= 500) f.level = (int)lv;
    uint32_t tier = m.Read32(ps + off::SurvivalTier);
    if (tier >= 1 && tier <= 5) f.rep = (int)tier;
    uint32_t pg = m.Read32(ps + off::ProfilePing);
    if (pg >= 1 && pg <= 250) f.ping = (int)pg;

    // FWuCharacterClanInfo / FWuPubgIdData 都是 PlayerState 内嵌结构，
    // ClanTag 是结构内 +0x20 / +0x70 的 FString，不扫描 Pawn 或邻近内存。
    auto readClanTag = [&](uint32_t field) -> std::string {
        uint64_t ptr = m.Read64(ps + field);
        uint32_t len = m.Read32(ps + field + 8);
        if (!ue.ValidPtr(ptr) || len < 2 || len > 5) return {};
        std::string s = WToUtf8(m.ReadWstr(ptr, len));
        if (s.size() < 2 || s.size() > 4 || s == name) return {};
        auto alnum = [](char c) {
            return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
        };
        if (!alnum(s[0])) return {};
        for (char c : s)
            if (!alnum(c) && c != '-' && c != '_') return {};
        return s;
    };
    f.clan = readClanTag(off::CharacterClanTag);
    if (f.clan.empty()) f.clan = readClanTag(off::PubgIdClanTag);

    // 账号 ID：只接受纯数字的 FString
    auto accAt = [&](uint64_t base, uint32_t o) -> std::string {
        if (!base) return {};
        uint64_t ptr = m.Read64(base + o);
        uint32_t len = m.Read32(base + o + 8);
        if (!ue.ValidPtr(ptr) || len < 6 || len > 32) return {};
        std::string s = WToUtf8(m.ReadWstr(ptr, len));
        if (s.empty()) return {};
        for (char c : s) if (c < '0' || c > '9') return {};
        return s;
    };
    f.account = accAt(ps, off::AccountId);
    if (f.account.empty()) f.account = accAt(ps, off::PubgIdData);
    return f;
}

std::vector<PawnLink> ScanLevelPlayers(
    Reader& r, UE4& ue, const std::unordered_map<uint64_t, size_t>& psIndex)
{
    std::vector<PawnLink> found;
    uint64_t level = r.Ptr(ue.World() + off::CurrentLevel);
    if (!ue.ValidPtr(level)) return found;
    uint64_t actors = r.Ptr(level + off::ActorsArrayLevel);
    uint32_t count = r.U32(level + off::ActorsArrayLevel + 8);
    if (!ue.ValidPtr(actors) || !count || count > 200000) return found;

    std::vector<uint64_t> rawActors(count);
    if (!r.ReadBytes(actors, rawActors.data(), count * 8)) return found;
    for (uint64_t raw : rawActors) {
        uint64_t dec = ue.Dec().Dec(raw);
        uint64_t actor = ue.ValidPtr(dec) ? dec : raw;
        if (!ue.ValidPtr(actor)) continue;
        std::string label;
        if (Classify(r.Name(actor), &label) != T().kPlayer) continue;

        PawnLink link;
        link.pawn = actor;
        if (actor == g_scan.localPawn && g_scan.localPs) {
            link.ps = g_scan.localPs;
            link.local = true;
        } else {
            for (uint32_t o : { 0x440u, 0x68u }) {
                uint64_t ps = r.Ptr(actor + o);
                if (psIndex.find(ps) == psIndex.end()) continue;
                link.ps = ps;
                link.fieldOff = o;
                break;
            }
            if (!link.ps) {
                for (uint32_t o = 0x40; o <= 0x600; o += 8) {
                    uint64_t ps = r.Ptr(actor + o);
                    if (psIndex.find(ps) == psIndex.end()) continue;
                    link.ps = ps;
                    link.fieldOff = o;
                    break;
                }
            }
        }
        if (psIndex.find(link.ps) != psIndex.end()) found.push_back(link);
    }
    return found;
}
