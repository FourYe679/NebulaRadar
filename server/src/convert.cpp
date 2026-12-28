// 数据转换：采集帧转网页帧、物品与载具显示名。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

std::string BuildFrame(const JVal& d)
{
    std::string mp;
    const JVal* vmp = d.Get("map");
    if (vmp) mp = vmp->S();
    auto ms = kMapSize.find(mp);
    int size = ms == kMapSize.end() ? 0 : ms->second;
    // 采集端已输出地图绝对坐标，服务端只做边界检查。
    auto sh = [&](double v) { return v; };
    auto realxy = [&](const JVal& v) {
        double x = v.Get("x") ? v.Get("x")->D() : 0;
        double y = v.Get("y") ? v.Get("y")->D() : 0;
        if (fabs(x) < 100 || fabs(y) < 100) return false;
        if (size) {
            double sx = sh(x), sy = sh(y);
            return sx >= 0 && sx <= size && sy >= 0 && sy <= size;
        }
        return true;
    };
    const JVal* raw = d.Get("players");
    std::vector<const JVal*> players;
    if (raw && raw->type == JVal::ARR) for (const JVal& q : raw->arr) players.push_back(&q);

    int selfTeam = 0;
    bool hasSelf = false;
    for (const JVal* q : players) {
        const JVal* s = q->Get("self");
        const JVal* n = q->Get("n");
        if ((s && s->B()) || (n && n->S() == kLocalPlayer)) {
            const JVal* t = q->Get("team");
            selfTeam = t ? (int)t->D() : 0;
            hasSelf = true;
            break;
        }
    }
    std::string out = "[[";
    const JVal* zone = d.Get("zone");
    auto zget = [&](const char* k) { return zone && zone->Get(k) ? zone->Get(k)->D() : 0; };
    double zx = sh(zget("x")), zy = sh(zget("y")), zr = zget("r");
    const JVal* sp = d.Get("self");
    double spx = 0, spy = 0;
    if (sp && sp->type == JVal::ARR && sp->arr.size() >= 2) {
        spx = sh(sp->arr[0].D());
        spy = sh(sp->arr[1].D());
    }
    const JVal* fog = d.Get("fog");
    const JVal* spec = d.Get("spec");
    int spectated = spec ? (int)spec->D(0) : 0;
    if (spectated < 0 || spectated > 16) spectated = 0;
    out += "2," + Js(mp) + "," + Nf(zx) + "," + Nf(zy) + "," + Nf(zr) + ","
         + Nf(zx) + "," + Nf(zy) + ",0," + Nf(fog ? fog->D() : 0) + ","
         + std::to_string(players.size()) + "," + Nf(spx) + "," + Nf(spy) + "],[";

    int followNo = 1;
    for (size_t pi = 0; pi < players.size(); pi++) {
        const JVal& p = *players[pi];
        auto gs = [&](const char* k) -> std::string { const JVal* v = p.Get(k); return v ? v->S() : std::string(); };
        auto gd = [&](const char* k, double dv = 0) { const JVal* v = p.Get(k); return v ? v->D(dv) : dv; };
        double x = gd("x"), y = gd("y");
        bool hidden = (x == 0 && y == 0);
        int team = (int)gd("team");
        const JVal* sv = p.Get("self");
        bool isSelf = (sv && sv->B()) || gs("n") == kLocalPlayer;
        bool isMate = hasSelf && selfTeam > 0 && team == selfTeam && !hidden;
        int follow;
        if (isSelf) follow = 0;
        else if (isMate && followNo <= 3) follow = followNo++;
        else follow = -1;
        double ang = gd("yaw") * 3.141592653589793 / 180.0;
        Profile pr = ProfileFor(p);
        if (pi) out += ",";
        out += "[" + Js(gs("clan")) + "," + Js(gs("n")) + "," + Nf(sh(x)) + "," + Nf(sh(y))
             + "," + Nf(gd("z")) + "," + Nf(ang) + ",0," + std::to_string(hidden ? -1 : team)
             + "," + Nf(gd("hp", 100)) + ",100," + (isMate ? "true" : "false") + ","
             + std::to_string((int)gd("kills")) + "," + std::to_string(isSelf ? spectated : 0)
             + "," + std::to_string(follow) + ","
             + (isSelf ? "true" : "false") + ",\"\",0,0.0," + std::to_string(pr.level) + ","
             + std::to_string(pr.ping) + "," + std::to_string(pr.rep) + ",0,\"\",8,"
             + Js(pr.m1) + "," + Js(pr.m2) + ",0," + std::to_string(team) + ",0,0,0,"
             + Js(gs("account").empty() ? "0" : gs("account")) + "," + Js(PickWeapon(p)) + "]";
    }
    out += "],[";
    const JVal* veh = d.Get("vehicles");
    bool first = true;
    std::set<std::string> seenVeh;
    if (veh && veh->type == JVal::ARR) for (const JVal& v : veh->arr) {
        if (!realxy(v)) continue;
        std::string n = v.Get("n") ? v.Get("n")->S() : std::string();
        std::string cls = v.Get("c") ? v.Get("c")->S() : std::string();
        std::string sx = Nf(sh(v.Get("x")->D())), sy = Nf(sh(v.Get("y")->D()));
        if (!seenVeh.insert(cls + "|" + VehicleLabel(n) + "|" + sx + "|" + sy).second) continue;
        if (!first) out += ",";
        first = false;
        out += "[" + Js(VehicleLabel(n)) + "," + sx + "," + sy + "," + Js(cls) + "]";
    }
    out += "],[";
    const JVal* items = d.Get("items");
    first = true;
    if (items && items->type == JVal::ARR) for (const JVal& v : items->arr) {
        if (!realxy(v)) continue;
        std::string n = ItemName(v.Get("n") ? v.Get("n")->S() : std::string());
        if (n.empty()) continue;
        if (!first) out += ",";
        first = false;
        out += "[" + Js(n) + "," + Nf(sh(v.Get("x")->D())) + ","
             + Nf(sh(v.Get("y")->D())) + "]";
    }
    out += "],[";
    const JVal* air = d.Get("airdrop");
    first = true;
    if (air && air->type == JVal::ARR)
        for (const JVal& v : air->arr) {
            if (!realxy(v)) continue;
            if (!first) out += ",";
            first = false;
            std::string cls = v.Get("c") ? v.Get("c")->S() : std::string();
            out += "[" + Nf(sh(v.Get("x")->D())) + "," + Nf(sh(v.Get("y")->D())) +
                   ",[]," + Js(cls) + "]";
        }
    out += "],\"CACHE\",[";
    const JVal* sr = d.Get("secretRoom");
    first = true;
    if (sr && sr->type == JVal::ARR)
        for (const JVal& v : sr->arr) {
            if (!realxy(v)) continue;
            if (!first) out += ",";
            first = false;
            std::string cls = v.Get("c") ? v.Get("c")->S() : std::string();
            out += "[" + Nf(sh(v.Get("x")->D())) + "," + Nf(sh(v.Get("y")->D())) +
                   "," + Js(cls) + "]";
        }
    out += "],\"CACHE\"]";
    return out;
}

std::string IdleFrame()
{
    // 场景帧：网页收到后清空地图与实体，回到「等待连接」。
    return "[[1]]";
}

std::string ItemName(std::string n)
{
    if (n.empty()) return {};
    n = BaseName(n);
    if (n.rfind("Weap", 0) == 0 && n.size() > 6 && n.compare(n.size() - 2, 2, "_C") == 0) {
        n = "Item_Weapon_" + n.substr(4);
    } else if (n.rfind("Weap", 0) == 0) {
        size_t k = n.rfind("_C_");
        if (k != std::string::npos) {
            bool digits = true;
            for (size_t i = k + 3; i < n.size(); i++) if (!isdigit((unsigned char)n[i])) digits = false;
            if (digits && k + 3 < n.size()) n = "Item_Weapon_" + n.substr(4, k + 2 - 4);
        }
    }
    if (n.rfind("Item_", 0) != 0) return {};
    if (!IsFile(g_web + "/images/Item/All/" + n + ".png")) return {};
    return n;
}

std::string PickWeapon(const JVal& p)
{
    std::vector<std::string> cands;
    const JVal* ws = p.Get("ws");
    if (ws && ws->type == JVal::ARR) {
        for (const JVal& w : ws->arr) if (w.type == JVal::STR) cands.push_back(w.str);
    }
    if (cands.empty()) {
        const JVal* w = p.Get("w");
        if (w && w->type == JVal::STR && !w->str.empty()) cands.push_back(w->str);
    }
    for (const std::string& w : cands) {
        if (!WeaponIcon(w)) continue;
        std::string low = w;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        const char* bad[] = { "mortar", "c4", "pan", "cowbar", "sickle", "machete", "flare" };
        bool skip = false;
        for (const char* b : bad) if (low.find(b) != std::string::npos) { skip = true; break; }
        if (!skip) return w;
    }
    return "0";
}

Profile ProfileFor(const JVal& p)
{
    Profile pr{ 0, 0, 0, "", "" };
    auto gi = [&](const char* k) -> int {
        const JVal* v = p.Get(k);
        return v ? (int)v->D(0) : 0;
    };
    int lv = gi("level"), pg = gi("ping"), rp = gi("rep");
    // PUBG 生存等级上限 500，超出的是其它内存字段，按缺失处理。
    if (lv > 0 && lv <= 500) pr.level = lv;
    if (pg > 0) pr.ping = pg;
    if (rp > 0) pr.rep = rp;
    const JVal* m1 = p.Get("m1");
    const JVal* m2 = p.Get("m2");
    if (m1 && KnownMedal(m1->S())) pr.m1 = m1->S();
    if (m2 && KnownMedal(m2->S()) && m2->S() != pr.m1) pr.m2 = m2->S();
    return pr;
}

std::string VehicleLabel(std::string n)
{
    while (!n.empty() && (n[0] == ' ' || n[0] == '\t')) n.erase(n.begin());
    while (!n.empty() && (n.back() == ' ' || n.back() == '\t')) n.pop_back();
    if (n == "dirtbike") return "越野摩托";
    if (n == "滑板车") return "踏板车";
    if (n == "三轮") return "三轮摩托";
    if (n == "水上摩托") return "摩托艇";
    return n;
}

bool WeaponIcon(const std::string& name)
{
    if (name.empty() || name == "0") return false;
    std::string n = BaseName(name);
    if (n.rfind("Item_Weapon_", 0) != 0 && n.rfind("Item_", 0) != 0) {
        std::string low = n;
        std::transform(low.begin(), low.end(), low.begin(), ::tolower);
        size_t k = low.find("weap");
        if (k != std::string::npos) {
            std::string tail = n.substr(k + 4);
            if (!tail.empty() && (tail[0] == '_' || tail[0] == 'o')) tail = tail.substr(1);
            if (!tail.empty()) n = "Item_Weapon_" + tail;
        }
    }
    if (n == "Punch") return IsFile(g_web + "/images/Item/Weapon/Punch.png");
    return IsFile(g_web + "/images/Item/Weapon/" + n + ".png") ||
           IsFile(g_web + "/images/Item/All/" + n + ".png");
}
