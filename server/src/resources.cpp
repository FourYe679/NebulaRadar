// 资源加载：地图索引、段位图集与 MIME 判定。
// 由服务端/采集端源码按模块整理，函数声明见 internal.h。
#include "internal.h"

bool KnownMedal(const std::string& s)
{
    if (!ValidMedal(s)) return false;
    const auto& names = MedalNames();
    return std::binary_search(names.begin(), names.end(), s);
}

std::vector<std::string> ListPng(const std::string& dir)
{
    std::vector<std::string> v;
#ifdef _WIN32
    WIN32_FIND_DATAA fd{};
    HANDLE h = FindFirstFileA((dir + "\\*.png").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do { v.push_back(fd.cFileName); } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR* d = opendir(dir.c_str());
    if (d) {
        while (dirent* e = readdir(d)) {
            std::string n(e->d_name);
            if (n.size() > 4 && n.compare(n.size() - 4, 4, ".png") == 0)
                v.push_back(n);
        }
        closedir(d);
    }
#endif
    return v;
}

void LoadTiles()
{
    const char* files[] = { "build/map_tiles_index.json", "build/hd_tiles_index.json" };
    for (const char* f : files) {
        std::string text = ReadFile(g_root + "/" + f);
        if (text.empty()) continue;
        JParser jp(text);
        JVal root = jp.Val();
        if (root.type != JVal::OBJ) continue;
        for (auto& kv : root.obj) {
            TileSpec sp;
            const JVal& v = kv.second;
            const JVal* list = v.type == JVal::ARR ? &v : v.Get("tiles");
            if (!list || list->type != JVal::ARR) continue;
            for (const JVal& u : list->arr) {
                if (u.type == JVal::STR) sp.tiles.push_back(u.str);
                else if (u.type == JVal::OBJ) {
                    const JVal* url = u.Get("url");
                    if (url) sp.tiles.push_back(url->S());
                }
            }
            int n = (int)sp.tiles.size();
            int c = n == 64 ? 8 : n == 16 ? 4 : n == 9 ? 3 : n == 4 ? 2 : 1;
            const JVal* cols = v.Get("cols");
            const JVal* rows = v.Get("rows");
            sp.cols = cols ? (int)cols->D(c) : c;
            sp.rows = rows ? (int)rows->D(c) : c;
            g_tiles[kv.first] = sp;
        }
    }
}

const std::vector<std::string>& MedalNames()
{
    ULONGLONG now = TickMs();
    if (now - g_medalAt > 5000) {
        g_medalAt = now;
        std::vector<std::string> v;
        for (const auto& f : ListPng(g_medalDir)) {
            std::string n = f.substr(0, f.size() - 4);
            if (ValidMedal(n)) v.push_back(n);
        }
        std::sort(v.begin(), v.end());
        g_medals = std::move(v);
    }
    return g_medals;
}

std::string Mime(const std::string& path)
{
    struct E { const char* e; const char* m; };
    static const E t[] = {
        {"html", "text/html; charset=utf-8"}, {"htm", "text/html; charset=utf-8"},
        {"css", "text/css; charset=utf-8"}, {"js", "application/javascript; charset=utf-8"},
        {"json", "application/json; charset=utf-8"}, {"png", "image/png"},
        {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"gif", "image/gif"},
        {"svg", "image/svg+xml"}, {"ico", "image/x-icon"}, {"webp", "image/webp"},
        {"txt", "text/plain; charset=utf-8"}, {"map", "application/json; charset=utf-8"},
        {"mp4", "video/mp4"}, {"webm", "video/webm"},
    };
    size_t d = path.find_last_of('.');
    std::string e = d == std::string::npos ? "" : path.substr(d + 1);
    std::transform(e.begin(), e.end(), e.begin(), ::tolower);
    for (const E& x : t) if (e == x.e) return x.m;
    return "application/octet-stream";
}

bool ValidMedal(const std::string& s)
{
    if (s.size() < 4 || s.size() > 97) return false;
    if (!((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z'))) return false;
    for (char c : s)
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_')) return false;
    return true;
}
