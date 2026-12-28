// 序列化：把快照编码为上传 JSON。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

std::string JsonEsc(const std::string& s)
{
    std::string o;
    for (unsigned char c : s) {
        switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (c < 0x20) { char b[8]; snprintf(b, sizeof(b), "\\u%04x", c); o += b; }
            else o += (char)c;
        }
    }
    return o;
}

std::string JsonF(float v)
{
    return std::isfinite(v) ? std::to_string(v) : "0";
}

std::string SnapshotJson(const Snapshot& s)
{
    const Tables& t = T();
    std::string o = "{\"type\":\"data\",\"pin\":\"1004\",\"map\":\"";
    o += JsonEsc(s.map);
    o += "\",\"tick\":" + std::to_string(s.tick);
    o += ",\"fog\":" + std::to_string(s.fogHidden);
    o += ",\"spec\":" + std::to_string(s.spectators);
    o += ",\"self\":[" + JsonF(s.self.x) + "," + JsonF(s.self.y) +
         "," + JsonF(s.self.z) + "]";
    o += ",\"players\":[";
    for (size_t i = 0; i < s.players.size(); i++) {
        const auto& p = s.players[i];
        if (i) o += ",";
        o += "{\"n\":\"" + JsonEsc(p.name) + "\",\"x\":" + JsonF(p.pos.x) +
             ",\"y\":" + JsonF(p.pos.y) + ",\"z\":" + JsonF(p.pos.z) +
             ",\"yaw\":" + JsonF(p.yaw) +
             ",\"dy\":[" + JsonF(p.dbg[0]) + "," + JsonF(p.dbg[1]) +
             "," + JsonF(p.dbg[2]) + "," + JsonF(p.dbg[3]) +
             "," + JsonF(p.dbg[4]) + "," + JsonF(p.dbg[5]) +
             "," + JsonF(p.dbg[6]) + "," + JsonF(p.dbg[7]) + "]" +
             ",\"hp\":" + JsonF(p.health) +
             ",\"team\":" + std::to_string(p.team) + ",\"kills\":" + std::to_string(p.kills) +
             ",\"alive\":" + (p.alive ? "true" : "false") +
             ",\"self\":" + (p.isSelf ? "true" : "false") +
             (p.clan.empty() ? "" : ",\"clan\":\"" + JsonEsc(p.clan) + "\"") +
             (p.account.empty() ? "" : ",\"account\":\"" + JsonEsc(p.account) + "\"") +
             (p.level > 0 ? ",\"level\":" + std::to_string(p.level) : "") +
             (p.ping > 0 ? ",\"ping\":" + std::to_string(p.ping) : "") +
             (p.rep > 0 ? ",\"rep\":" + std::to_string(p.rep) : "") +
             ",\"ws\":[";
        for (size_t j = 0; j < p.weapons.size(); j++) {
            if (j) o += ",";
            o += "\"" + JsonEsc(p.weapons[j]) + "\"";
        }
        o += "]}";
    }
    o += "],\"vehicles\":[";
    bool first = true;
    for (const auto& e : s.entities) if (e.kind == t.kVehicle) {
        if (!first) o += ","; first = false;
        o += "{\"n\":\"" + JsonEsc(e.name) + "\",\"c\":\"" + JsonEsc(e.cls) +
             "\",\"x\":" + JsonF(e.pos.x) + ",\"y\":" + JsonF(e.pos.y) + "}";
    }
    o += "],\"items\":[";
    first = true;
    for (const auto& e : s.entities) if (e.kind != t.kVehicle && e.kind != t.kAirdrop
                                          && e.kind != t.kSecret) {
        if (!first) o += ","; first = false;
        o += "{\"n\":\"" + JsonEsc(e.cls) + "\",\"k\":\"" + e.kind +
             "\",\"x\":" + JsonF(e.pos.x) + ",\"y\":" + JsonF(e.pos.y) + "}";
    }
    o += "],\"airdrop\":[";
    first = true;
    for (const auto& e : s.entities) if (e.kind == t.kAirdrop) {
        if (!first) o += ","; first = false;
        o += "{\"n\":\"" + JsonEsc(e.name) + "\",\"c\":\"" + JsonEsc(e.cls) +
             "\",\"x\":" + JsonF(e.pos.x) + ",\"y\":" + JsonF(e.pos.y) + "}";
    }
    o += "],\"secretRoom\":[";
    first = true;
    for (const auto& e : s.entities) if (e.kind == t.kSecret) {
        if (!first) o += ","; first = false;
        o += "{\"n\":\"" + JsonEsc(e.name) + "\",\"c\":\"" + JsonEsc(e.cls) +
             "\",\"x\":" + JsonF(e.pos.x) + ",\"y\":" + JsonF(e.pos.y) + "}";
    }
    o += "],\"zone\":{\"x\":" + std::to_string(s.zoneX) +
         ",\"y\":" + std::to_string(s.zoneY) + ",\"r\":" + std::to_string(s.zoneRadius) + "}}";
    return o;
}
