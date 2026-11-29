#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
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
    std::string dff;
    std::string txd;
    std::string dffData;
    std::string txdData;
    unsigned dffCrc;
    unsigned txdCrc;
};

struct Veh {
    int custom;
    float x, y, z;
};

static std::mutex g_mu;
static std::map<int, Model> g_models;
static std::map<int, Veh> g_vehicles;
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
        int r = send(s, d, n, 0);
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
    char line[512];
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_models) {
        const Model& m = kv.second;
        snprintf(line, sizeof line, "M|%d|%d|%s|%s|%u|%u|%u|%u\n", m.id, m.base,
                 m.dff.c_str(), m.txd.c_str(), (unsigned)m.dffData.size(),
                 (unsigned)m.txdData.size(), m.dffCrc, m.txdCrc);
        out += line;
    }
    return out;
}

static std::string BuildVehicles() {
    std::string out;
    char line[160];
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_vehicles) {
        snprintf(line, sizeof line, "V|%d|%d|%.2f|%.2f|%.2f\n", kv.first, kv.second.custom,
                 kv.second.x, kv.second.y, kv.second.z);
        out += line;
    }
    return out;
}

static bool FindFile(const std::string& name, std::string& data) {
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& kv : g_models) {
        if (kv.second.dff == name) { data = kv.second.dffData; return true; }
        if (kv.second.txd == name) { data = kv.second.txdData; return true; }
    }
    return false;
}

static void Handle(SOCKET c) {
    DWORD to = 8000;
    setsockopt(c, SOL_SOCKET, SO_RCVTIMEO, (const char*)&to, sizeof to);
    setsockopt(c, SOL_SOCKET, SO_SNDTIMEO, (const char*)&to, sizeof to);
    char buf[2048];
    int n = recv(c, buf, sizeof buf - 1, 0);
    if (n > 0) {
        buf[n] = 0;
        std::string path;
        if (strncmp(buf, "GET ", 4) == 0) {
            const char* p = buf + 4;
            const char* e = strchr(p, ' ');
            if (e) path.assign(p, e - p);
        }
        if (path == "/manifest") {
            Respond(c, 200, "text/plain", BuildManifest());
        } else if (path == "/vehicles") {
            Respond(c, 200, "text/plain", BuildVehicles());
        } else if (path.compare(0, 7, "/files/") == 0) {
            std::string name = path.substr(7);
            std::string data;
            if (SafeName(name) && FindFile(name, data)) Respond(c, 200, "application/octet-stream", data);
            else Respond(c, 404, "text/plain", "");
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
        int r = select(0, &fds, nullptr, nullptr, &tv);
        if (r <= 0) continue;
        SOCKET c = accept(g_listen, nullptr, nullptr);
        if (c == INVALID_SOCKET) continue;
        std::thread(Handle, c).detach();
    }
}

static bool StartServer(int port) {
    if (g_run) return true;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return false;
    g_wsa = true;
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
    if (g_wsa) WSACleanup();
    g_wsa = false;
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

static const AMX_NATIVE_INFO natives[] = {
    { "CVS_Init",          n_CVS_Init },
    { "CVS_AddModel",      n_CVS_AddModel },
    { "CVS_GetBase",       n_CVS_GetBase },
    { "CVS_ModelCount",    n_CVS_ModelCount },
    { "CVS_SetVehicle",    n_CVS_SetVehicle },
    { "CVS_UpdateVehicle", n_CVS_UpdateVehicle },
    { "CVS_ClearVehicle",  n_CVS_ClearVehicle },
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
