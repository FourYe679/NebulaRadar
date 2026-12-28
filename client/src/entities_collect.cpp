// 采集主流程：汇总玩家与实体生成一帧快照。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

bool Collect(UE4& ue, Snapshot& out)
{
    Reader r(ue);
    out.players.clear();
    out.entities.clear();
    out.fogHidden = 0;
    out.spectators = 0;
    out.tick++;

    ue.RefreshWorld();
    std::string worldName;
    if (ue.World() == g_scan.worldPtr && !g_scan.world.empty())
        worldName = g_scan.world;
    else
        worldName = r.Name(ue.World());

    // 可玩关卡第一次出现就立即上传；大厅/过渡关卡仍保持 idle。
    if (IsPlayableMap(worldName)) {
        g_scan.mapCandidate = worldName;
        g_scan.mapHits = 3;
        g_scan.stableMap = worldName;
    } else {
        // 回到大厅/过渡关卡：清掉稳定地图，让网页回到「等待连接」而不是画旧地图。
        g_scan.mapCandidate.clear();
        g_scan.mapHits = 0;
        g_scan.stableMap.clear();
    }
    worldName = g_scan.stableMap;
    out.map = worldName;

    const uint32_t kFullEvery = 60;   
    const uint32_t kEntEvery  = 8;    

    {
        std::vector<uint64_t> pages;
        auto addObjPages = [&pages](uint64_t base, uint32_t span) {
            if (!base) return;
            uint64_t p0 = base & ~0xFFFULL;
            pages.push_back(p0);
            if ((base - p0) + span > 0x1000) pages.push_back(p0 + 0x1000);
        };
        addObjPages(g_scan.worldPtr, 0x4C8);          
        addObjPages(g_scan.gs, 0x430);                
        addObjPages(g_scan.arr, 0x1000);              
        addObjPages(g_scan.localCtl, 0xC00);          
        addObjPages(g_scan.localPawn, 0x610);         
        for (const auto& l : g_scan.pawns) {
            addObjPages(l.pawn, 0x610);               
            if (l.comp) addObjPages(l.comp, 0x140);   
        }
        size_t ei = 0;
        for (const auto& e : g_scan.ents)
            if (((ei++ % kEntEvery) == (g_scan.tick % kEntEvery) ||
                 e.kind == T().kVehicle) && e.comp)
                addObjPages(e.comp, 0x140);
        for (const auto& wo : g_scan.weaponObjs)
            addObjPages(wo.first, 0x80);   
        r.PrefetchPages(pages);
    }

    uint64_t gs = r.Ptr(ue.World() + off::GameState);
    uint64_t arr = r.Ptr(gs + off::PlayerArray);
    uint32_t num = r.U32(gs + off::PlayerArray + 8);
    uint32_t max = r.U32(gs + off::PlayerArray + 12);
    if (num > 200) num = 0;
    if (!num && max && max <= 200) num = max;
    g_scan.gs = gs;
    g_scan.arr = arr;
    
    std::vector<uint64_t> psPtrs(num, 0);
    if (num && ue.ValidPtr(arr))
        r.ReadBytes(arr, psPtrs.data(), num * 8);
    std::unordered_map<uint64_t, size_t> psIndex;
    for (uint32_t i = 0; i < num; i++) {
        uint64_t raw = psPtrs[i];
        uint64_t dec = ue.Dec().Dec(raw);
        uint64_t ps = ue.ValidPtr(dec) ? dec : raw;
        if (!ue.ValidPtr(ps)) continue;
        PlayerEnt p;
        p.ps = ps;
        auto nm = g_scan.psNames.find(ps);
        if (nm != g_scan.psNames.end()) {
            p.name = nm->second;
        } else {
            
            std::wstring ws;
            uint64_t namePtr = ue.Mem().Read64(ps + off::PlayerName);
            if (ue.ValidPtr(namePtr)) ws = ue.Mem().ReadWstr(namePtr, 64);
            if (ws.empty()) ws = ue.Mem().ReadWstr(ps + off::PlayerName, 64);
            p.name = ws.empty() ? "" : WToUtf8(ws);
            g_scan.psNames[ps] = p.name;
        }
        auto tm = g_scan.psTeams.find(ps);
        if (tm != g_scan.psTeams.end()) {
            p.team = tm->second;
        } else {
            p.team = (int)ue.Mem().Read32(ps + off::LastTeamNum);
            g_scan.psTeams[ps] = p.team;
        }
        const ProfileFields& pf = CachedProfile(ue, ps, i, p.name);
        p.clan = pf.clan;
        p.account = pf.account;
        p.level = pf.level;
        p.ping = pf.ping;
        p.rep = pf.rep;
        p.alive = false;   
        psIndex[ps] = out.players.size();
        out.players.push_back(p);
    }

    // 本机识别只用 GameInstance→LocalPlayer→PlayerController 这条权威链，
    // 再按 PS_Controller 反查本机 PlayerState。Controller_Pawn 是加密值不可靠，
    // 「第一个有效控制器」会错配到人机，二者都不用。Pawn 由后台扫描按 PS 回指定位。
    if (!ue.ValidPtr(g_scan.localCtl) ||
        psIndex.find(g_scan.localPs) == psIndex.end()) {
        uint64_t ctl = 0, ps = 0;
        uint64_t gi = r.Ptr(ue.World() + off::GameInstance);
        if (ue.ValidPtr(gi)) {
            uint64_t lp = r.U64(gi + off::LocalPlayers);
            if (ue.ValidPtr(lp) && ue.ValidPtr(r.U64(lp))) lp = r.U64(lp);
            uint64_t player = r.Ptr(lp);
            if (ue.ValidPtr(player))
                ctl = r.Ptr(player + off::LP_PlayerController);
        }
        if (ue.ValidPtr(ctl)) {
            for (const auto& kv : psIndex) {
                if (r.Ptr(kv.first + off::PS_Controller) != ctl) continue;
                ps = kv.first;
                break;
            }
            // 大地图中本地 PlayerState 的 PS_Controller 可能未复制；
            // 直接从本机控制器对象内查找 PlayerState 引用，仍是同一条权威链。
            if (!ps) {
                for (uint32_t o = 0x40; o <= 0xC00; o += 8) {
                    uint64_t candidate = r.Ptr(ctl + o);
                    if (psIndex.find(candidate) == psIndex.end()) continue;
                    ps = candidate;
                    break;
                }
            }
        }
        if (ue.ValidPtr(ctl) && psIndex.find(ps) != psIndex.end()) {
            g_scan.localPs = ps;
            g_scan.localCtl = ctl;
            g_scan.localPawn = 0;
        } else {
            g_scan.localPs = g_scan.localCtl = g_scan.localPawn = 0;
        }
    }

    uint32_t objCount = ue.ObjectCount();
    
    uint32_t sinceFull = g_scan.tick - g_scan.lastFull;
    bool needFull = false;
    if (!g_scan.scanning) {
        if (worldName != g_scan.world) needFull = true;
        else if (sinceFull >= kFullEvery) needFull = true;
        else if (g_scan.emptyStreak >= 4 && sinceFull >= 12) needFull = true;
        else if (g_scan.forceFull && sinceFull >= 12) needFull = true;
    }
    if (needFull) {
        g_scan.forceFull = false;
        g_scan.lastFull = g_scan.tick;
        g_scan.emptyStreak = 0;
        if (g_scan.world != worldName) {
            g_scan.pawns.clear();
            g_scan.ents.clear();
            g_scan.weaponObjs.clear();
            g_scan.psProfiles.clear();
        }
        g_scan.world = worldName;
        g_scan.worldPtr = ue.World();
        g_scan.objCount = objCount;
        g_scan.psNames.clear();
        g_scan.psTeams.clear();
        g_scan.scanning = true;
        g_scan.levelScanTick = UINT32_MAX;
        g_scan.levelPawnsActive = false;
        g_scan.scanBase = 0;
        g_scan.scanTotal = objCount;
        g_scan.pendingEnts.clear();
        g_scan.pendingPawns.clear();
        g_scan.pendingWeapons.clear();
        g_scan.pendingPs = psIndex;
    }

    // 玩家通道独立运行，每 2 个 tick 刷新，不依赖后台完整扫描是否启动。
    if (g_scan.levelScanTick == UINT32_MAX || g_scan.tick - g_scan.levelScanTick >= 2) {
        g_scan.levelScanTick = g_scan.tick;
        std::vector<PawnLink> fast = ScanLevelPlayers(r, ue, psIndex);
        if (!fast.empty()) {
            g_scan.pawns = std::move(fast);
            g_scan.levelPawnsActive = true;
        }
    }

    // 飞机/跳伞阶段 PlayerArray 已建立，但 GObjects 全量扫描可能尚未完成。
    // 通过 PlayerState → Controller → Pawn 读取真实玩家 Pawn，不用飞机坐标替代。
    for (const auto& kv : psIndex) {
        uint64_t ps = kv.first;
        bool known = false;
        for (const auto& link : g_scan.pawns)
            if (link.ps == ps) { known = true; break; }
        if (known) continue;
        uint64_t ctl = r.Ptr(ps + off::PS_Controller);
        if (!ue.ValidPtr(ctl)) continue;
        uint64_t pawn = r.Ptr(ctl + off::Controller_Pawn);
        if (!ue.ValidPtr(pawn)) continue;
        PawnLink link;
        link.pawn = pawn;
        link.ps = ps;
        link.fieldOff = 0;  // 每帧复核上述控制器链。
        g_scan.pawns.push_back(link);
    }

    // 全量扫描按批分摊到每个 tick，避免一次阻塞数秒导致上传掉帧
    if (g_scan.scanning) {
        const uint32_t stride = off::ItemStride;
        const uint32_t perBatch = 0x10000 / stride;
        const int kMaxBatches = 1;   // 每 tick 一批，约 35ms，留出 20Hz 周期
        for (int batch = 0; batch < kMaxBatches && g_scan.scanBase < g_scan.scanTotal; batch++) {
            uint32_t base = g_scan.scanBase;
            uint32_t n = std::min<uint32_t>(perBatch, g_scan.scanTotal - base);
            g_scan.scanBase += perBatch;
            std::vector<uint8_t> buf((size_t)n * stride);
            if (!ue.Mem().Read(ue.Objects() + (uint64_t)base * stride,
                               buf.data(), (uint32_t)buf.size())) continue;
            for (uint32_t i = 0; i < n; i++) {
                uint64_t obj;
                memcpy(&obj, buf.data() + (size_t)i * stride, 8);
                if (!ue.ValidPtr(obj)) continue;
                std::string name = r.Name(obj);
                if (name.empty()) continue;
                if (name.rfind("Default__", 0) == 0) continue;

                if (name.rfind("Weap", 0) == 0 &&
                    name.rfind("Weapon", 0) != 0 &&
                    name.find("_C") != std::string::npos)
                    g_scan.pendingWeapons[obj] = name;

                if (name.find('/') != std::string::npos) continue;
                if (IsAssetName(name)) continue;
                std::string label;
                std::string kind = Classify(name, &label);

                if (kind == T().kPlayer) {
                    if (obj == g_scan.localPawn && g_scan.localPs) {
                        PawnLink link;
                        link.pawn = obj; link.ps = g_scan.localPs;
                        link.local = true;
                        g_scan.pendingPawns.push_back(link);
                        continue;
                    }
                    for (uint32_t o = 0x40; o <= 0x600; o += 8) {
                        uint64_t back = r.Ptr(obj + o);
                        if (g_scan.pendingPs.find(back) == g_scan.pendingPs.end()) continue;
                        PawnLink link;
                        link.pawn = obj; link.ps = back; link.fieldOff = o;
                        g_scan.pendingPawns.push_back(link);
                        break;
                    }
                    continue;
                }
                if (kind == T().kOther) continue;
                EntLink e;
                e.obj = obj; e.name = label; e.cls = name; e.kind = kind;

                uint64_t comp = r.Ptr(obj + off::RootComponent);
                if (!ue.ValidPtr(comp)) comp = r.Ptr(obj + off::Mesh);
                if (ue.ValidPtr(comp)) e.comp = comp;
                e.pos = Vec3{ r.F32(obj + off::ActorLocation),
                              r.F32(obj + off::ActorLocation + 4),
                              r.F32(obj + off::ActorLocation + 8) };
                g_scan.pendingEnts.push_back(e);
            }
        }

        // 完整扫描仍在后台运行时，已发现的玩家立即进入输出集合。
        for (const auto& pending : g_scan.pendingPawns) {
            bool exists = false;
            for (const auto& active : g_scan.pawns)
                if (active.pawn == pending.pawn && active.ps == pending.ps) { exists = true; break; }
            if (!exists) g_scan.pawns.push_back(pending);
        }

        if (g_scan.scanBase >= g_scan.scanTotal) {
            for (auto& e : g_scan.pendingEnts) {
                if (e.cls.find("Dropped") == std::string::npos) continue;
                uint64_t item = r.Ptr(e.obj + 0x480);
                if (!ue.ValidPtr(item)) continue;
                for (uint32_t o = 0x40; o <= 0x400; o += 8) {
                    uint64_t cls = r.Ptr(item + o);
                    if (!ue.ValidPtr(cls)) continue;
                    std::string cn = r.Name(cls);
                    if (cn.rfind("Weap", 0) != 0 ||
                        cn.find("_C") == std::string::npos) continue;
                    e.cls = cn;
                    e.name = cn;
                    break;
                }
            }
            if (g_scan.levelPawnsActive) {
                for (const auto& link : g_scan.pawns) {
                    bool exists = false;
                    for (const auto& pending : g_scan.pendingPawns)
                        if (pending.pawn == link.pawn && pending.ps == link.ps) { exists = true; break; }
                    if (!exists) g_scan.pendingPawns.push_back(link);
                }
            }
            g_scan.ents.swap(g_scan.pendingEnts);
            g_scan.pawns.swap(g_scan.pendingPawns);
            g_scan.weaponObjs.swap(g_scan.pendingWeapons);
            g_scan.pendingEnts.clear();
            g_scan.pendingPawns.clear();
            g_scan.pendingWeapons.clear();
            g_scan.pendingPs.clear();
            g_scan.scanning = false;
            g_scan.lastFull = g_scan.tick;
        }
    }

    uint32_t validated = 0;
    for (auto& link : g_scan.pawns) {
        auto pi = psIndex.find(link.ps);
        if (pi == psIndex.end()) continue;      
        if (link.local && link.pawn != g_scan.localPawn) {
            if (!ue.ValidPtr(g_scan.localPawn)) { link.comp = 0; continue; }
            link.pawn = g_scan.localPawn;
            link.comp = 0;
        }
        
        if (!link.local) {
            if (link.fieldOff == 0) {
                uint64_t ctl = r.Ptr(link.ps + off::PS_Controller);
                if (!ue.ValidPtr(ctl) || r.Ptr(ctl + off::Controller_Pawn) != link.pawn) {
                    link.comp = 0;
                    continue;
                }
            } else if (r.Ptr(link.pawn + link.fieldOff) != link.ps) {
                uint32_t newOff = 0;
                for (uint32_t o = 0x40; o <= 0x600; o += 8) {
                    if (r.Ptr(link.pawn + o) == link.ps) { newOff = o; break; }
                }
                if (!newOff) { link.comp = 0; continue; }
                link.fieldOff = newOff;
                link.comp = 0;
            }
        }
        
        uint64_t comp = r.Ptr(link.pawn + off::RootComponent);
        if (!ue.ValidPtr(comp)) comp = r.Ptr(link.pawn + off::Mesh);
        link.comp = ue.ValidPtr(comp) ? comp : 0;
        PlayerPose pose = ReadPlayerPose(r, ue, link.pawn, link.comp, link.ps == g_scan.localPs);
        if (!Reader::Sane(pose.pos)) continue;
        validated++;
        auto& pl = out.players[pi->second];
        pl.pos = pose.pos;
        pl.alive = true;
        if (link.local || link.ps == g_scan.localPs) {
            g_scan.localPawn = link.pawn;
            pl.isSelf = true;
            out.self = pose.pos;
        }
        
        float qx = r.F32(pose.comp + 0x120), qy = r.F32(pose.comp + 0x124);
        float qz = r.F32(pose.comp + 0x128), qw = r.F32(pose.comp + 0x12C);
        float norm2 = qx*qx + qy*qy + qz*qz + qw*qw;
        float yawDeg = 0;
        if (std::isfinite(norm2) && norm2 > 0.5f && norm2 < 2.0f) {
            yawDeg = std::atan2(2.0f * (qw*qz + qx*qy),
                                1.0f - 2.0f * (qy*qy + qz*qz))
                     * 180.0f / 3.14159265358979323846f;
        }
        pl.yaw = yawDeg;
        
        pl.dbg[0] = qx; pl.dbg[1] = qy; pl.dbg[2] = qz; pl.dbg[3] = qw;
        pl.dbg[4] = r.F32(link.comp + 0x140);
        pl.dbg[5] = r.F32(link.comp + off::RotYaw);
        pl.dbg[6] = ue.ValidPtr(g_scan.localCtl)
                  ? r.F32(g_scan.localCtl + 0x45C) : 0.0f;
        pl.dbg[7] = ue.ValidPtr(g_scan.localCtl)
                  ? r.F32(g_scan.localCtl + 0x458) : 0.0f;
    }
    
    if (!g_scan.pawns.empty() && validated == 0)
        g_scan.emptyStreak++;
    else
        g_scan.emptyStreak = 0;

    std::unordered_map<uint64_t, size_t> pawnIdx;
    for (const auto& l : g_scan.pawns) {
        auto pi = psIndex.find(l.ps);
        if (pi != psIndex.end()) pawnIdx[l.pawn] = pi->second;
    }
    auto localIt = psIndex.find(g_scan.localPs);
    if (ue.ValidPtr(g_scan.localPawn) && localIt != psIndex.end()) {
        pawnIdx[g_scan.localPawn] = localIt->second;
        uint64_t comp = r.Ptr(g_scan.localPawn + off::RootComponent);
        if (!ue.ValidPtr(comp)) comp = r.Ptr(g_scan.localPawn + off::Mesh);
        PlayerPose pose = ReadPlayerPose(r, ue, g_scan.localPawn, comp, true);
        if (Reader::Sane(pose.pos)) {
            auto& pl = out.players[localIt->second];
            pl.pos = pose.pos;
            pl.alive = true;
            pl.isSelf = true;
            pl.yaw = QuatYaw(r, pose.comp);
            out.self = pose.pos;
        }
    }

    // 非本机玩家与实体直接输出 Actor+0x98；本机由 ReadPlayerPose 处理实时坐标。

    for (const auto& wo : g_scan.weaponObjs) {
        auto it = pawnIdx.find(r.Ptr(wo.first + 0x70));
        if (it == pawnIdx.end()) continue;
        out.players[it->second].weapons.push_back(WeaponName(wo.second));
    }

    size_t entIdx = 0;
    for (auto& e : g_scan.ents) {
        bool roundRobin = (entIdx++ % kEntEvery) == (g_scan.tick % kEntEvery);
        bool isVehicle = (e.kind == T().kVehicle);
        if (needFull || isVehicle || roundRobin) {
            uint64_t comp = e.comp;
            // 载具每帧复核对象与根组件，对象销毁/复用后立即失效，避免旧坐标残留
            if (isVehicle) {
                comp = r.Ptr(e.obj + off::RootComponent);
                if (!ue.ValidPtr(comp)) comp = r.Ptr(e.obj + off::Mesh);
                if (comp != e.comp || r.Name(e.obj) != e.cls) {
                    e.comp = comp;
                    e.pos = Vec3();
                    if (sinceFull >= 12) g_scan.forceFull = true;
                    continue;
                }
            }
            Vec3 pos{ r.F32(e.obj + off::ActorLocation),
                      r.F32(e.obj + off::ActorLocation + 4),
                      r.F32(e.obj + off::ActorLocation + 8) };
            e.pos = Reader::Sane(pos) ? pos : Vec3();
        }
        if (!Reader::Sane(e.pos)) continue;
        SimpleEnt se;
        se.name = e.name; se.cls = e.cls; se.kind = e.kind; se.pos = e.pos;
        out.entities.push_back(se);
    }
    g_scan.tick++;

    for (const auto& p : out.players)
        if (!p.name.empty() && p.pos.x == 0 && !g_scan.stableMap.empty())
            out.fogHidden++;

    // 本地 PlayerController 上真实复制的观战人数；读不到或数值不合理时保持 0。
    if (ue.ValidPtr(g_scan.localCtl)) {
        uint32_t sc = ue.Mem().Read32(g_scan.localCtl + off::SpectatedCount);
        if (sc <= 16) out.spectators = sc;
    }
    return true;
}
