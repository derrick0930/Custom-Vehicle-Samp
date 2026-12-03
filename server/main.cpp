#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#else
#include <arpa/inet.h>
#include <cctype>
#include <dirent.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <unistd.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define closesocket close
#define SD_BOTH SHUT_RDWR
#endif
#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif
#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include "sdk/amx/amx.h"
#include "sdk/plugincommon.h"

typedef void (*logprintf_t)(const char* format, ...);
static logprintf_t logprintf;
extern void* pAMXFunctions;

struct Model {
    int id;
    int base;
    std::string name;
    std::string dff;
    std::string txd;
    std::string ifp;
    std::string dffData;
    std::string txdData;
    std::string ifpData;
    unsigned dffCrc;
    unsigned txdCrc;
    unsigned ifpCrc = 0;
    float hlX = 0.0f, hlY = 0.0f, hlZ = 0.0f;
    float tlX = 0.0f, tlY = 0.0f, tlZ = 0.0f;
    float fwY = 0.0f, fwZ = 0.0f, rwY = 0.0f, rwZ = 0.0f;
};

struct PlayerProgress {
    int phase = 0;
    int done = 0;
    int total = 0;
    float kbps = 0.0f;
    std::string rows;
    bool notifiedDone = false;
};

struct Veh {
    int custom;
    float x, y, z;
};

static std::mutex g_mu;
static std::map<int, Model> g_models;
static std::map<int, Veh> g_vehicles;
static std::map<std::string, PlayerProgress> g_progress;
static std::map<std::string, bool> g_connectedPlayers;
static std::map<std::string, int> g_panelSeq;
static std::atomic<bool> g_run{false};
static SOCKET g_listen = INVALID_SOCKET;
static std::thread g_thread;
static bool g_wsa = false;

static unsigned Crc32(const std::string& s) {
    static unsigned table[256];
    static bool init = false;
    if (!init) {
        for (unsigned i = 0; i < 256; ++i) {
            unsigned c = i;
            for (int k = 0; k < 8; ++k) c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            table[i] = c;
        }
        init = true;
    }
    unsigned c = 0xFFFFFFFFu;
    for (unsigned char ch : s) c = table[(c ^ ch) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

static bool SafeName(const std::string& s) {
    if (s.empty() || s.size() > 64 || s.find("..") != std::string::npos) return false;
    for (char c : s) {
        if (!(isalnum((unsigned char)c) || c == '_' || c == '-' || c == '.')) return false;
    }
    return true;
}

static bool ReadFileAll(const std::string& path, std::string& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return !out.empty();
}

static std::string GetStr(AMX* amx, cell param) {
    cell* addr = nullptr;
    int len = 0;
    amx_GetAddr(amx, param, &addr);
    amx_StrLen(addr, &len);
    std::string out;
    if (len > 0 && len < 256) {
        out.resize(len + 1);
        amx_GetString(&out[0], addr, 0, len + 1);
        out.resize(len);
    }
    return out;
}

static bool SendAll(SOCKET s, const char* d, int n) {
    while (n > 0) {
        int r = send(s, d, n, MSG_NOSIGNAL);
        if (r <= 0) return false;
        d += r;
        n -= r;
    }
    return true;
}

static void Respond(SOCKET s, int code, const char* type, const std::string& body) {
    char head[256];
    int n = snprintf(head, sizeof head,
        "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %u\r\nConnection: close\r\n\r\n",
        code, code == 200 ? "OK" : "Not Found", type, (unsigned)body.size());
    if (SendAll(s, head, n)) SendAll(s, body.data(), (int)body.size());
}

static std::string BuildManifest() {
    std::string out;
    char line[768];
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_models) {
        const Model& m = kv.second;
        snprintf(line, sizeof line,
                 "M|%d|%d|%s|%s|%u|%u|%u|%u|%s|%u|%u|%.3f|%.3f|%.3f|%.3f|%.3f|%.3f|%.3f|%.3f|%.3f|%.3f\n",
                 m.id, m.base, m.dff.c_str(), m.txd.c_str(),
                 (unsigned)m.dffData.size(), (unsigned)m.txdData.size(), m.dffCrc, m.txdCrc,
                 m.ifp.c_str(), (unsigned)m.ifpData.size(), m.ifpCrc,
                 m.hlX, m.hlY, m.hlZ, m.tlX, m.tlY, m.tlZ, m.fwY, m.fwZ, m.rwY, m.rwZ);
        out += line;
    }
    return out;
}

static std::string BuildVehicles(const std::string& pname) {
    std::string out;
    char line[160];
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_vehicles) {
        snprintf(line, sizeof line, "V|%d|%d|%.2f|%.2f|%.2f\n", kv.first, kv.second.custom,
                 kv.second.x, kv.second.y, kv.second.z);
        out += line;
    }
    if (!pname.empty()) {
        auto it = g_panelSeq.find(pname);
        if (it != g_panelSeq.end()) {
            snprintf(line, sizeof line, "T|%d\n", it->second);
            out += line;
        }
    }
    return out;
}

static bool FindFile(const std::string& name, std::string& data) {
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_models) {
        if (kv.second.dff == name) { data = kv.second.dffData; return true; }
        if (kv.second.txd == name) { data = kv.second.txdData; return true; }
        if (kv.second.ifp == name) { data = kv.second.ifpData; return true; }
    }
    return false;
}

static void HandleProgress(const std::string& req, const std::string& body) {
    std::string pname;
    size_t q = req.find("?n=");
    if (q != std::string::npos) {
        size_t amp = req.find('&', q + 3);
        pname = (amp == std::string::npos) ? req.substr(q + 3) : req.substr(q + 3, amp - (q + 3));
    }
    if (pname.empty() || pname.size() > 32) return;

    PlayerProgress pr;
    size_t nl = body.find('\n');
    std::string header = (nl == std::string::npos) ? body : body.substr(0, nl);
    sscanf(header.c_str(), "%d|%d|%d|%f", &pr.phase, &pr.done, &pr.total, &pr.kbps);
    if (pr.phase == 0) {
        size_t qp = req.find("&phase=");
        if (qp != std::string::npos) pr.phase = atoi(req.c_str() + qp + 7);
    }
    if (nl != std::string::npos) pr.rows = body.substr(nl + 1);

    std::lock_guard<std::mutex> lk(g_mu);
    pr.notifiedDone = false;
    g_progress[pname] = std::move(pr);
}

static void Handle(SOCKET c) {
#ifdef _WIN32
    DWORD to = 8000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, (const char*)&to, sizeof to);
#else
    timeval to{8, 0};
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, &to, sizeof to);
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, &to, sizeof to);
#endif
    char buf[8192];
    int n = recv(c, buf, sizeof buf - 1, 0);
    if (n > 0) {
        buf[n] = 0;
        std::string req(buf, n);
        std::string method, path;
        size_t sp1 = req.find(' ');
        if (sp1 != std::string::npos) {
            method = req.substr(0, sp1);
            size_t sp2 = req.find(' ', sp1 + 1);
            if (sp2 != std::string::npos) path = req.substr(sp1 + 1, sp2 - sp1 - 1);
        }
        if (method == "GET" && path == "/manifest") {
            Respond(c, 200, "text/plain", BuildManifest());
        } else if (method == "GET" && path.compare(0, 8, "/connect") == 0) {
            std::string pname;
            size_t q = path.find("?n=");
            if (q != std::string::npos) pname = path.substr(q + 3);
            std::lock_guard<std::mutex> lk(g_mu);
            bool ready = !pname.empty() && g_connectedPlayers.count(pname) > 0;
            Respond(c, 200, "text/plain", ready ? "1" : "0");
        } else if (method == "GET" && path.compare(0, 9, "/vehicles") == 0) {
            std::string pname;
            size_t q = path.find("?n=");
            if (q != std::string::npos) pname = path.substr(q + 3);
            Respond(c, 200, "text/plain", BuildVehicles(pname));
        } else if (method == "GET" && path.compare(0, 7, "/files/") == 0) {
            std::string name = path.substr(7);
            std::string data;
            if (SafeName(name) && FindFile(name, data)) Respond(c, 200, "application/octet-stream", data);
            else Respond(c, 404, "text/plain", "");
        } else if (method == "POST" && path.compare(0, 9, "/progress") == 0) {
            size_t hdrEnd = req.find("\r\n\r\n");
            if (hdrEnd != std::string::npos) {
                size_t cl = 0;
                size_t clPos = req.find("Content-Length:");
                if (clPos == std::string::npos) clPos = req.find("content-length:");
                if (clPos != std::string::npos && clPos < hdrEnd) {
                    cl = (size_t)atoi(req.c_str() + clPos + 15);
                    if (cl > 65536) cl = 65536;
                }
                while (req.size() < hdrEnd + 4 + cl) {
                    int m = recv(c, buf, sizeof buf - 1, 0);
                    if (m <= 0) break;
                    req.append(buf, m);
                }
            }
            std::string body = (hdrEnd != std::string::npos) ? req.substr(hdrEnd + 4) : "";
            HandleProgress(path, body);
            Respond(c, 200, "text/plain", "OK");
        } else {
            Respond(c, 404, "text/plain", "");
        }
    }
    shutdown(c, SD_BOTH);
    closesocket(c);
}

static void AcceptLoop() {
    while (g_run) {
        fd_set fds;
        FD_ZERO(&fds);
        FD_SET(g_listen, &fds);
        timeval tv{0, 300000};
        int r = select((int)g_listen + 1, &fds, nullptr, nullptr, &tv);
        if (r <= 0) continue;
        SOCKET c = accept(g_listen, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        std::thread(Handle, c).detach();
    }
}

static bool StartServer(int port) {
    if (g_run) return true;
#ifdef _WIN32
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    g_wsa = true;
#endif
    g_listen = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (g_listen == INVALID_SOCKET) return false;
    int yes = 1;
    setsockopt(g_listen, SOL_SOCKET, SO_REUSEADDR, (const char*)&yes, sizeof yes);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons((unsigned short)port);
    if (bind(g_listen, (sockaddr*)&a, sizeof a) != 0 || listen(g_listen, 64) != 0) {
        closesocket(g_listen);
        g_listen = INVALID_SOCKET;
        return false;
    }
    g_run = true;
    g_thread = std::thread(AcceptLoop);
    return true;
}

static void StopServer() {
    if (!g_run) return;
    g_run = false;
    if (g_thread.joinable()) g_thread.join();
    if (g_listen != INVALID_SOCKET) closesocket(g_listen);
    g_listen = INVALID_SOCKET;
#ifdef _WIN32
    if (g_wsa) WSACleanup();
    g_wsa = false;
#endif
}

static cell AMX_NATIVE_CALL n_CVS_Init(AMX* amx, cell* p) {
    int port = (int)p[1];
    if (port < 1 || port > 65535) return 0;
    bool ok = StartServer(port);
    if (ok) logprintf(" [CVS] File server listening on TCP port %d (%u models)", port, (unsigned)g_models.size());
    else logprintf(" [CVS] Failed to start file server on TCP port %d", port);
    return ok ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_CVS_AddModel(AMX* amx, cell* p) {
    int id = (int)p[1];
    int base = (int)p[2];
    std::string dff = GetStr(amx, p[3]);
    std::string txd = GetStr(amx, p[4]);
    if (id < 20001 || id > 30000 || base < 400 || base > 611) return 0;
    if (!SafeName(dff) || !SafeName(txd) || dff == txd) return 0;
    Model m;
    m.id = id;
    m.base = base;
    m.dff = dff;
    m.txd = txd;
    if (!ReadFileAll("models/" + dff, m.dffData) || !ReadFileAll("models/" + txd, m.txdData)) {
        logprintf(" [CVS] Model %d skipped, file not found in models/: %s / %s", id, dff.c_str(), txd.c_str());
        return 0;
    }
    m.dffCrc = Crc32(m.dffData);
    m.txdCrc = Crc32(m.txdData);
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_models.count(id)) return 0;
    g_models[id] = std::move(m);
    return 1;
}

static cell AMX_NATIVE_CALL n_CVS_GetBase(AMX* amx, cell* p) {
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_models.find((int)p[1]);
    return it == g_models.end() ? 0 : it->second.base;
}

static cell AMX_NATIVE_CALL n_CVS_ModelCount(AMX* amx, cell* p) {
    std::lock_guard<std::mutex> lk(g_mu);
    return (cell)g_models.size();
}

static cell AMX_NATIVE_CALL n_CVS_SetVehicle(AMX* amx, cell* p) {
    int vid = (int)p[1];
    int custom = (int)p[2];
    if (vid < 1 || vid > 2000) return 0;
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_models.count(custom)) return 0;
    Veh v{custom, 0.0f, 0.0f, 0.0f};
    auto it = g_vehicles.find(vid);
    if (it != g_vehicles.end()) { v.x = it->second.x; v.y = it->second.y; v.z = it->second.z; }
    g_vehicles[vid] = v;
    return 1;
}

static cell AMX_NATIVE_CALL n_CVS_UpdateVehicle(AMX* amx, cell* p) {
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_vehicles.find((int)p[1]);
    if (it == g_vehicles.end()) return 0;
    it->second.x = amx_ctof(p[2]);
    it->second.y = amx_ctof(p[3]);
    it->second.z = amx_ctof(p[4]);
    return 1;
}

static cell AMX_NATIVE_CALL n_CVS_ClearVehicle(AMX* amx, cell* p) {
    std::lock_guard<std::mutex> lk(g_mu);
    return g_vehicles.erase((int)p[1]) ? 1 : 0;
}

static cell AMX_NATIVE_CALL n_CVS_SetModelAnim(AMX* amx, cell* p) {
    int id = (int)p[1];
    std::string ifp = GetStr(amx, p[2]);
    if (!SafeName(ifp)) return 0;
    std::string data;
    if (!ReadFileAll("models/" + ifp, data)) {
        logprintf(" [CVS] Anim %d skipped, file not found in models/: %s", id, ifp.c_str());
        return 0;
    }
    unsigned crc = Crc32(data);
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_models.find(id);
    if (it == g_models.end()) return 0;
    it->second.ifp = ifp;
    it->second.ifpData = std::move(data);
    it->second.ifpCrc = crc;
    return 1;
}

static std::string TrimStr(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static bool LoadModelFromIni(int id, const std::string& dir, Model& m) {
    std::string ini;
    if (!ReadFileAll(dir + "/model.ini", ini)) return false;
    m = Model{};
    m.id = id;
    std::string sec;
    size_t pos = 0;
    while (pos < ini.size()) {
        size_t nl = ini.find('\n', pos);
        std::string line = TrimStr(nl == std::string::npos ? ini.substr(pos) : ini.substr(pos, nl - pos));
        pos = (nl == std::string::npos) ? ini.size() : nl + 1;
        if (line.empty() || line[0] == '#' || line[0] == ';') continue;
        if (line.front() == '[' && line.back() == ']') {
            sec = TrimStr(line.substr(1, line.size() - 2));
            for (char& c : sec) c = (char)tolower((unsigned char)c);
            continue;
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        std::string k = TrimStr(line.substr(0, eq));
        std::string v = TrimStr(line.substr(eq + 1));
        for (char& c : k) c = (char)tolower((unsigned char)c);
        if (sec == "model") {
            if (k == "name") m.name = v;
            else if (k == "visualbase" || k == "base") m.base = atoi(v.c_str());
            else if (k == "dff") m.dff = v;
            else if (k == "txd") m.txd = v;
            else if (k == "ifp") m.ifp = v;
        } else if (sec == "lighting") {
            if (k == "headlightoffsetx") m.hlX = (float)atof(v.c_str());
            else if (k == "headlightoffsety") m.hlY = (float)atof(v.c_str());
            else if (k == "headlightoffsetz") m.hlZ = (float)atof(v.c_str());
            else if (k == "taillightoffsetx") m.tlX = (float)atof(v.c_str());
            else if (k == "taillightoffsety") m.tlY = (float)atof(v.c_str());
            else if (k == "taillightoffsetz") m.tlZ = (float)atof(v.c_str());
        } else if (sec == "offsets") {
            if (k == "frontwheeloffsety") m.fwY = (float)atof(v.c_str());
            else if (k == "frontwheeloffsetz") m.fwZ = (float)atof(v.c_str());
            else if (k == "rearwheeloffsety") m.rwY = (float)atof(v.c_str());
            else if (k == "rearwheeloffsetz") m.rwZ = (float)atof(v.c_str());
        }
    }
    if (m.id < 20001 || m.id > 30000 || m.base < 400 || m.base > 611) return false;
    if (!SafeName(m.dff) || !SafeName(m.txd) || m.dff == m.txd) return false;
    if (!ReadFileAll(dir + "/" + m.dff, m.dffData) || !ReadFileAll(dir + "/" + m.txd, m.txdData)) {
        logprintf(" [CVS] Model %d skipped, file not found in %s: %s / %s", id, dir.c_str(), m.dff.c_str(), m.txd.c_str());
        return false;
    }
    m.dffCrc = Crc32(m.dffData);
    m.txdCrc = Crc32(m.txdData);
    if (!m.ifp.empty() && SafeName(m.ifp)) {
        if (ReadFileAll(dir + "/" + m.ifp, m.ifpData)) m.ifpCrc = Crc32(m.ifpData);
        else m.ifp.clear();
    }
    return true;
}

static cell AMX_NATIVE_CALL n_CVS_LoadModels(AMX* amx, cell* p) {
    int loaded = 0;
#ifdef _WIN32
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA("models\\*", &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (fd.cFileName[0] == '.') continue;
        int id = atoi(fd.cFileName);
        if (id < 20001 || id > 30000) continue;
        Model m;
        if (!LoadModelFromIni(id, std::string("models/") + fd.cFileName, m)) continue;
        std::lock_guard<std::mutex> lk(g_mu);
        if (!g_models.count(id)) {
            g_models[id] = std::move(m);
            loaded++;
        }
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR* d = opendir("models");
    if (!d) return 0;
    struct dirent* ent;
    while ((ent = readdir(d)) != nullptr) {
        if (ent->d_name[0] == '.') continue;
        std::string dir = std::string("models/") + ent->d_name;
        struct stat st{};
        if (stat(dir.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        int id = atoi(ent->d_name);
        if (id < 20001 || id > 30000) continue;
        Model m;
        if (!LoadModelFromIni(id, dir, m)) continue;
        std::lock_guard<std::mutex> lk(g_mu);
        if (!g_models.count(id)) {
            g_models[id] = std::move(m);
            loaded++;
        }
    }
    closedir(d);
#endif
    return loaded;
}

static cell AMX_NATIVE_CALL n_CVS_BeginDownload(AMX* amx, cell* p) {
    std::string pname = GetStr(amx, p[1]);
    if (pname.empty()) return 0;
    std::lock_guard<std::mutex> lk(g_mu);
    g_connectedPlayers[pname] = true;
    g_progress.erase(pname);
    return 1;
}

static cell AMX_NATIVE_CALL n_CVS_EndDownload(AMX* amx, cell* p) {
    std::string pname = GetStr(amx, p[1]);
    if (pname.empty()) return 0;
    std::lock_guard<std::mutex> lk(g_mu);
    g_connectedPlayers.erase(pname);
    g_progress.erase(pname);
    g_panelSeq.erase(pname);
    return 1;
}

static cell AMX_NATIVE_CALL n_CVS_ToggleModelsPanel(AMX* amx, cell* p) {
    std::string pname = GetStr(amx, p[1]);
    if (pname.empty()) return 0;
    std::lock_guard<std::mutex> lk(g_mu);
    g_panelSeq[pname] += 1;
    return 1;
}

// CVS_GetDownloadDialog(const playerName[], caption[], capLen, body[], bodyLen)
// returns: 0 = idle/cached, 1 = downloading, 2 = just finished
static cell AMX_NATIVE_CALL n_CVS_GetDownloadDialog(AMX* amx, cell* p) {
    std::string pname = GetStr(amx, p[1]);
    std::lock_guard<std::mutex> lk(g_mu);
    auto it = g_progress.find(pname);
    if (it == g_progress.end()) return 0;
    PlayerProgress& pr = it->second;
    if (pr.phase == 2) {
        char cap[128];
        snprintf(cap, sizeof cap, "CVS - Updating models.. [%d/%d] (%.2f KB/s)", pr.done, pr.total, pr.kbps);
        std::string body = "Type\tID\tProgress\n";
        body += pr.rows;
        cell* capAddr = nullptr;
        cell* bodyAddr = nullptr;
        amx_GetAddr(amx, p[2], &capAddr);
        amx_GetAddr(amx, p[4], &bodyAddr);
        if (capAddr) amx_SetString(capAddr, cap, 0, 0, (size_t)p[3]);
        if (bodyAddr) amx_SetString(bodyAddr, body.c_str(), 0, 0, (size_t)p[5]);
        return 1;
    }
    if ((pr.phase == 3 || pr.phase == 4) && !pr.notifiedDone) {
        pr.notifiedDone = true;
        return 2;
    }
    return 0;
}

static const AMX_NATIVE_INFO natives[] = {
    { "CVS_Init",              n_CVS_Init },
    { "CVS_AddModel",          n_CVS_AddModel },
    { "CVS_GetBase",           n_CVS_GetBase },
    { "CVS_ModelCount",        n_CVS_ModelCount },
    { "CVS_SetVehicle",        n_CVS_SetVehicle },
    { "CVS_UpdateVehicle",     n_CVS_UpdateVehicle },
    { "CVS_ClearVehicle",      n_CVS_ClearVehicle },
    { "CVS_SetModelAnim",      n_CVS_SetModelAnim },
    { "CVS_LoadModels",        n_CVS_LoadModels },
    { "CVS_GetDownloadDialog", n_CVS_GetDownloadDialog },
    { "CVS_BeginDownload",     n_CVS_BeginDownload },
    { "CVS_EndDownload",       n_CVS_EndDownload },
    { "CVS_ToggleModelsPanel", n_CVS_ToggleModelsPanel },
    { nullptr, nullptr }
};

PLUGIN_EXPORT unsigned int PLUGIN_CALL Supports() {
    return SUPPORTS_VERSION | SUPPORTS_AMX_NATIVES;
}

PLUGIN_EXPORT bool PLUGIN_CALL Load(void** ppData) {
    pAMXFunctions = ppData[PLUGIN_DATA_AMX_EXPORTS];
    logprintf = (logprintf_t)ppData[PLUGIN_DATA_LOGPRINTF];
    logprintf(" [CVS] Custom Vehicle Skin server plugin loaded");
    return true;
}

PLUGIN_EXPORT void PLUGIN_CALL Unload() {
    StopServer();
    std::lock_guard<std::mutex> lk(g_mu);
    g_models.clear();
    g_vehicles.clear();
}

PLUGIN_EXPORT int PLUGIN_CALL AmxLoad(AMX* amx) {
    return amx_Register(amx, natives, -1);
}

PLUGIN_EXPORT int PLUGIN_CALL AmxUnload(AMX* amx) {
    return AMX_ERR_NONE;
}
