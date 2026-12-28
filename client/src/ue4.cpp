// 引擎对象访问：世界指针、对象数组、名称池与对象命名。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

uint32_t DecNameIndex(uint32_t v)
{
    uint32_t x = v ^ off::XorKey1;
    uint32_t idx = ((x << off::Shift) & off::ShlMask) ^ rotr32(x, off::Rot) ^ off::XorKey2;
    return idx;
}

std::string UE4::FName(uint32_t idx)
{
    if (!chunks_ || idx > 0x400000) return {};
    uint32_t ci = idx / off::ChunkSize;
    uint32_t of = idx % off::ChunkSize;
    uint64_t chunk = Ptr(chunks_ + (uint64_t)ci * 8);
    if (!ValidPtr(chunk)) return {};
    uint64_t entry = Ptr(chunk + (uint64_t)of * 8);
    if (!ValidPtr(entry)) return {};
    std::string s = mem_->ReadCstr(entry + off::NameEntryStr, 96);
    s.erase(std::find(s.begin(), s.end(), '\0'), s.end());
    return s;
}

bool UE4::Init(Memory& mem, Decryptor& dec, const Config& cfg)
{
    mem_ = &mem; dec_ = &dec; cfg_ = &cfg;
    moduleBase_ = mem.Base();
    const uint64_t sStub  = cfg.altSlots ? off_alt::StubDecrypt : off::StubDecrypt;
    const uint64_t sWorld = cfg.altSlots ? off_alt::UWorldSlot : off::UWorldSlot;
    const uint64_t sNames = cfg.altSlots ? off_alt::GNamesSlot : off::GNamesSlot;
    const uint64_t sObjs  = cfg.altSlots ? off_alt::GObjectsSlot : off::GObjectsSlot;

    world_   = Ptr(moduleBase_ + sWorld);
    pool_    = Ptr(moduleBase_ + sNames);
    objects_ = Ptr(moduleBase_ + sObjs);
    chunks_  = Ptr(pool_ + 0x00);
    numEl_   = (uint32_t)(Ptr(pool_ + 0x08) & 0xFFFFFFFF);
    numCh_   = (uint32_t)(Ptr(pool_ + 0x10) & 0xFFFFFFFF);
    uint32_t cnt = mem.Read32(moduleBase_ + off::GObjectsCount);
    objCount_ = (cnt > 0 && cnt < 2000000) ? cnt : 200000;

    NebulaLog("ue4 world=0x%llx pool=0x%llx chunks=0x%llx numEl=%u numCh=%u objects=0x%llx count=%u",
           world_, pool_, chunks_, numEl_, numCh_, objects_, objCount_);
    NebulaLog("ue4 world name = %s", ObjectName(world_).c_str());
    return ValidPtr(world_) && ValidPtr(pool_) && ValidPtr(objects_);
}

std::string UE4::ObjectName(uint64_t obj)
{
    if (!ValidPtr(obj)) return {};
    uint32_t raw = mem_->Read32(obj + off::ObjID);
    uint32_t idx = DecNameIndex(raw);
    return FName(idx);
}

uint64_t UE4::Ptr(uint64_t addr)
{
    uint64_t v = mem_->Read64(addr);
    uint64_t d = dec_->Dec(v);
    if (ValidPtr(d)) return d;
    if (ValidPtr(v)) return v;     
    return d;
}

uint64_t UE4::RefreshWorld()
{
    const uint64_t sWorld = cfg_->altSlots ? off_alt::UWorldSlot : off::UWorldSlot;
    uint64_t w = Ptr(moduleBase_ + sWorld);
    if (ValidPtr(w)) world_ = w;
    return world_;
}

bool UE4::ValidPtr(uint64_t p) const
{
    
    return p >= 0x10000ULL && p < 0x800000000000ULL;
}
