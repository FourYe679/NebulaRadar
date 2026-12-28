// 指针解密：解析解密桩并还原加密指针。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

uint64_t Decryptor::Dec(uint64_t v) const
{
    uint64_t x = v;
    for (const Op& o : ops_) {
        switch (o.type) {
        case OP_XOR:  x ^= o.imm; break;
        case OP_ADD:  x += o.imm; break;
        case OP_SUB:  x -= o.imm; break;
        case OP_ROL:  x = rol64(x, o.imm); break;
        case OP_ROR:  x = rol64(x, 64 - (o.imm & 63)); break;
        case OP_ROL8: x = rol8(x, o.imm); break;
        case OP_ROR8: x = rol8(x, 8 - (o.imm & 7)); break;
        }
    }
    return x;
}

bool Decryptor::Init(Memory& mem, uint64_t stubRva)
{
    ops_.clear();
    uint64_t stub = mem.Read64(mem.Base() + stubRva);
    if (!stub) { NebulaLog("stub no stub pointer at +0x%llx", stubRva); return false; }
    uint8_t code[64]{};
    if (!mem.Read(stub, code, sizeof(code))) {
        NebulaLog("stub cannot read stub at 0x%llx", stub);
        return false;
    }
    uint64_t leaConst = 0;
    bool started = false;
    for (size_t i = 0; i + 8 < sizeof(code); ) {
        const uint8_t* p = code + i;
        if (p[0] == 0xC3) break;
        if (p[0] == 0x48 && p[1] == 0x8D && p[2] == 0x05) {   
            int32_t d;
            memcpy(&d, p + 3, 4);
            leaConst = stub + i + 7 + (int64_t)d;
            i += 7; continue;
        }
        if (p[0] == 0x48 && p[1] == 0x8B && p[2] == 0xCA) {   
            started = true; i += 3; continue;
        }
        if (p[0] == 0x48 && p[1] == 0x8B && p[2] == 0xC1) break; 
        if (p[0] == 0x48 && p[1] == 0x89 && p[2] == 0xC8) break; 
        if (!started) { i++; continue; }

        if (p[0] == 0x48 && p[1] == 0x81 && (p[2] == 0xF1 || p[2] == 0xC1 || p[2] == 0xE9)) {
            int32_t imm;
            memcpy(&imm, p + 3, 4);
            uint8_t t = p[2] == 0xF1 ? OP_XOR : (p[2] == 0xC1 ? OP_ADD : OP_SUB);
            ops_.push_back({ t, (uint64_t)(int64_t)imm });
            i += 7; continue;
        }
        if (p[0] == 0x48 && p[1] == 0xC1 && (p[2] == 0xC1 || p[2] == 0xC9)) {
            ops_.push_back({ p[2] == 0xC1 ? OP_ROL : OP_ROR, p[3] });
            i += 4; continue;
        }
        if (p[0] == 0xC0 && (p[1] == 0xC1 || p[1] == 0xC9)) {
            ops_.push_back({ p[1] == 0xC1 ? OP_ROL8 : OP_ROR8, p[2] });
            i += 3; continue;
        }
        if (p[0] == 0x48 && (p[1] == 0x03 || p[1] == 0x2B || p[1] == 0x29) &&
            (p[2] == 0xC8 || p[2] == 0xC1)) {
            ops_.push_back({ p[1] == 0x03 ? OP_ADD : OP_SUB, leaConst });
            i += 3; continue;
        }
        i++;
    }
    NebulaLog("stub 0x%llx: %zu ops", stub, ops_.size());
    return !ops_.empty();
}
