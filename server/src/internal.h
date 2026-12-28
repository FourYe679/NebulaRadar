// 星野服务端全局状态与函数声明：供各实现文件引用。
#pragma once
#include "types.h"

// ---- 全局状态 ----
extern const char* kGuid;
extern const char* kSession;
extern const char* kPinFp;
extern const char* kLocalPlayer;
extern std::string g_root, g_web, g_medalDir;
extern const uint16_t kLenBase[29];
extern const uint8_t kLenExtra[29];
extern const uint16_t kDistBase[30];
extern const uint8_t kDistExtra[30];
extern const std::map<std::string, int> kMapSize;
extern std::map<std::string, TileSpec> g_tiles;
extern std::vector<std::string> g_medals;
extern ULONGLONG g_medalAt;
extern std::mutex g_mu;
extern std::vector<std::shared_ptr<Client>> g_clients;
extern std::map<std::string, std::shared_ptr<Session>> g_sessions;
extern std::string g_lastRaw;
extern std::string g_lastErr;
extern int g_frames;
extern int g_collectors;
extern double g_lastData;
extern uint32_t g_rng;

// ---- 函数声明 ----
std::string ExeDir();
double NowSec();
ULONGLONG TickMs();
bool SendAll(SOCKET s, const void* buf, int len);
bool RecvAll(SOCKET s, void* buf, int len);
std::string B64(const unsigned char* d, size_t n);
std::string B64Decode(const std::string& s);
uint32_t Rol32(uint32_t v, int n);
std::string Sha1(const std::string& s);
uint32_t Fnv1a(const std::string& s);
uint32_t Adler32(const std::string& s);
uint32_t ReverseCode(uint32_t c, int n);
void Canonical(const uint8_t* lens, int n, HuffCode* out);
int LengthCode(int len, int* extra, int* extraBits);
int DistanceCode(int dist, int* extra, int* extraBits);
std::string ZlibStore(const std::string& in);
std::string Js(const std::string& s);
std::string Nf(double v);
std::string ReadFile(const std::string& path);
void LoadTiles();
bool ValidMedal(const std::string& s);
std::vector<std::string> ListPng(const std::string& dir);
const std::vector<std::string>& MedalNames();
bool KnownMedal(const std::string& s);
Profile ProfileFor(const JVal& p);
bool IsFile(const std::string& path);
std::string BaseName(std::string n);
bool WeaponIcon(const std::string& name);
std::string PickWeapon(const JVal& p);
std::string ItemName(std::string n);
std::string VehicleLabel(std::string n);
std::string BuildFrame(const JVal& d);
std::string IdleFrame();
std::string NewPinLocked();
bool LiveCollectorLocked(const std::string& pin);
bool SendWs(SOCKET s, const std::string& data, unsigned char op);
void Broadcast(const std::string& pin, const std::string& frame, bool hasData, bool force = false);
std::string SessionFrame(const std::string& pin);
std::string Header(const char* status, const char* type, size_t len, const char* cache);
std::string HeaderRanged(const char* type, size_t off, size_t len, size_t total);
std::string HeaderValue(const std::string& hdr, const char* key);
std::string Mime(const std::string& path);
std::string UrlDecode(std::string s);
std::string ApiJson(const std::string& path, const std::string& query);
void HttpReply(SOCKET s, const std::string& path, const std::string& hdr);
std::string UnwrapUpload(const std::string& b64, const std::string& pin);
bool WsFrame(SOCKET s, std::string& payload, unsigned char& op);
void ClientThread(SOCKET s);
SOCKET Listen(short port);
