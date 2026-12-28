// 星野服务端全局状态定义：进程内共享的路径、会话与统计变量。
#include "internal.h"

const char* kGuid = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";

const char* kSession = "31b7525ec5948f931e7f4b3d5b9d6dc6";

const char* kPinFp = "75992a5ac67ff644";

const char* kLocalPlayer = "xiaobaici66666a";

std::string g_root, g_web, g_medalDir;

const uint16_t kLenBase[29] = {
    3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };

const uint8_t kLenExtra[29] = {
    0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };

const uint16_t kDistBase[30] = {
    1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,
    1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };

const uint8_t kDistExtra[30] = {
    0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };

const std::map<std::string, int> kMapSize = {
    {"Erangel_Main", 0xC7380}, {"Baltic_Main", 0xC7380}, {"Desert_Main", 0xC7380},
    {"DihorOtok_Main", 0xC7380}, {"Tiger_Main", 0xC7380}, {"Kiki_Main", 0xC7380},
    {"Neon_Main", 0xC7380}, {"Savage_Main", 0x639C0}, {"Chimera_Main", 0x4AB50},
    {"Summerland_Main", 0x31CE0}, {"Range_Main", 0x31CE0},
    {"Heaven_Main", 0x18E70}, {"Italy_Main", 0x18E70},
};

std::map<std::string, TileSpec> g_tiles;

std::vector<std::string> g_medals;

ULONGLONG g_medalAt = 0;

std::mutex g_mu;

std::vector<std::shared_ptr<Client>> g_clients;

std::map<std::string, std::shared_ptr<Session>> g_sessions;

std::string g_lastRaw;

std::string g_lastErr;

int g_frames = 0;

int g_collectors = 0;

double g_lastData = 0.0;

uint32_t g_rng = 0x1A2B3C4Du;
