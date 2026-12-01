#include <windows.h>
#include <winhttp.h>
#include <d3d9.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace Addr {
    const DWORD DevicePtr = 0xC97C28;
    const DWORD VehiclePool = 0xB74494;
    const DWORD FindTxdSlot = 0x731850;
    const DWORD AddTxdSlot = 0x731C80;
    const DWORD LoadTxd = 0x7320B0;
    const DWORD SetCurrentTxd = 0x7319C0;
    const DWORD PushCurrentTxd = 0x7316A0;
    const DWORD PopCurrentTxd = 0x7316B0;
    const DWORD AddRefTxd = 0x731A00;
    const DWORD RwStreamOpen = 0x7ECEF0;
    const DWORD RwStreamClose = 0x7ECE20;
    const DWORD RwStreamFindChunk = 0x7ED2D0;
    const DWORD RpClumpStreamRead = 0x74B420;
    const DWORD ModelInfoPtrs = 0xA9B0C8;
    const DWORD GetFrameNodeName = 0x72FB30;
    const DWORD RwFrameUpdateObjects = 0x7F0910;
    const DWORD LoadAnimFile = 0x4D47F0;
    const DWORD AddAnimBlockRef = 0x4D3FB0;
    const DWORD AnimBlocks = 0xB5D4A0;
    const DWORD AnimAssocGroups = 0xB4EA34;
    const DWORD AnimHierarchies = 0xB4EA40;
    const DWORD AnimStaticAssocInit = 0x4CEC20;
    const DWORD PlayerPedPtr = 0xB6F5F0;
    const int VehicleSize = 0xA18;
    const int OffRwObject = 0x18;
    const int OffModelIndex = 0x22;
    const int OffMatrix = 0x14;
    const int OffPlacement = 0x04;
    const int OffMatrixPos = 0x30;
    const int EndSceneIndex = 42;
    const DWORD ModelInfoArrayRef = 0x40CD67;
    const DWORD RemoveRefTxdKeep = 0x731A70;
    const DWORD VehStructPoolPtr = 0xB4E680;
    const int ModelInfoSize = 0x308;
    const int OffRefCount = 0x08;
    const int OffTxdIndex = 0x0A;
    const int OffMi2dCount = 0x0D;
    const int OffMi2dIndex = 0x0E;
    const int OffMiClump = 0x1C;
    const int OffMiPlate = 0x24;
    const int OffMiVehStruct = 0x5C;
    const int OffMiZeroBegin = 0x60;
    const int OffMiZeroEnd = 0x2B0;
    const int OffMiRemap = 0x2FA;
    const int OffMiAnimBlock = 0x304;
    const int VtSetModelIndex = 5;
    const int VtDeleteRw = 8;
    const int VtSetClump = 16;
    const int VtPreRender = 17;
    const int VtRender = 18;
}

typedef int (__cdecl *FnFindTxdSlot)(const char*);
typedef int (__cdecl *FnAddTxdSlot)(const char*);
typedef bool (__cdecl *FnLoadTxd)(int, const char*);
typedef void (__cdecl *FnIntVoid)(int);
typedef void (__cdecl *FnVoid)();
typedef void* (__cdecl *FnStreamOpen)(int, int, const void*);
typedef int (__cdecl *FnStreamClose)(void*, void*);
typedef int (__cdecl *FnFindChunk)(void*, unsigned, unsigned*, unsigned*);
typedef void* (__cdecl *FnClumpRead)(void*);
typedef void* (__cdecl *FnClumpClone)(void*);
typedef void* (__cdecl *FnClumpAtomic)(void*, void*);
typedef void* (__cdecl *FnFrameAddChild)(void*, void*);
typedef void* (__cdecl *FnFrameUpdate)(void*);
typedef void* (__cdecl *FnAtomicCB)(void*, void*);
typedef void* (__cdecl *FnForAllAtomics)(void*, FnAtomicCB, void*);
typedef void* (__cdecl *FnSetGeometry)(void*, void*, unsigned);
typedef const char* (__cdecl *FnFrameName)(void*);
typedef void* (__cdecl *FnAtomicRender)(void*);
typedef void (__cdecl *FnLoadAnimFile)(void*, bool, const void*);
typedef void (__cdecl *FnAddAnimBlockRef)(int);
typedef HRESULT (__stdcall *FnEndScene)(IDirect3DDevice9*);
typedef const char* (__cdecl *FnFrameName)(void*);
typedef void* (__cdecl *FnFrameUpdate)(void*);

struct ModelInfo {
    int id;
    int base;
    std::string dff, txd, ifp;
    unsigned sz1, sz2, sz3, crc1, crc2, crc3;
    float hlX = 0.0f, hlY = 0.0f, hlZ = 0.0f;
    float tlX = 0.0f, tlY = 0.0f, tlZ = 0.0f;
    float fwY = 0.0f, fwZ = 0.0f, rwY = 0.0f, rwZ = 0.0f;
};

struct VehEnt {
    int vid, custom;
    float x, y, z;
};

struct Item {
    std::string type;
    std::string name;
    unsigned size;
    unsigned done;
    int status;
};

static std::mutex g_mu;
static std::vector<ModelInfo> g_models;
static std::vector<VehEnt> g_veh;
static std::vector<Item> g_items;
static int g_phase = 0;
static DWORD g_phaseTick = 0;
static std::string g_host;
static std::string g_playerName;
static int g_port = 0;
static std::string g_cache;
static std::string g_logPath;
static FnEndScene g_origEndScene = nullptr;

static void LogMsg(const char* fmt, ...) {
    if (g_logPath.empty()) return;
    FILE* f = fopen(g_logPath.c_str(), "a");
    if (!f) return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "[%02d:%02d:%02d] ", st.wHour, st.wMinute, st.wSecond);
    va_list ap;
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fprintf(f, "\n");
    fclose(f);
}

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

static bool ReadAll(const std::string& path, std::string& out) {
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return false;
    char buf[65536];
    size_t n;
    out.clear();
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) out.append(buf, n);
    fclose(f);
    return true;
}

static void MakeDirs(const std::string& path) {
    for (size_t i = 3; i < path.size(); ++i) {
        if (path[i] == '\\') CreateDirectoryA(path.substr(0, i).c_str(), nullptr);
    }
    CreateDirectoryA(path.c_str(), nullptr);
}

static std::vector<std::string> Split(const std::string& s, char d) {
    std::vector<std::string> out;
    size_t p = 0;
    while (true) {
        size_t q = s.find(d, p);
        if (q == std::string::npos) { out.push_back(s.substr(p)); break; }
        out.push_back(s.substr(p, q - p));
        p = q + 1;
    }
    return out;
}

static bool Fetch(const std::string& path, const std::function<bool(const char*, DWORD, DWORD)>& sink) {
    bool ok = false;
    HINTERNET s = WinHttpOpen(L"CVS/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return false;
    WinHttpSetTimeouts(s, 4000, 4000, 8000, 15000);
    std::wstring wh(g_host.begin(), g_host.end());
    std::wstring wp(path.begin(), path.end());
    HINTERNET c = WinHttpConnect(s, wh.c_str(), (INTERNET_PORT)g_port, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", wp.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : nullptr;
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(r, nullptr)) {
        DWORD code = 0, sz = sizeof code;
        WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
        if (code == 200) {
            DWORD total = 0;
            sz = sizeof total;
            WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &total, &sz, WINHTTP_NO_HEADER_INDEX);
            ok = true;
            static char buf[32768];
            DWORD got = 0;
            while (WinHttpReadData(r, buf, sizeof buf, &got) && got > 0) {
                if (!sink(buf, got, total)) { ok = false; break; }
            }
        }
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
    return ok;
}

static bool FetchString(const std::string& path, std::string& out) {
    out.clear();
    return Fetch(path, [&](const char* d, DWORD n, DWORD) { out.append(d, n); return true; });
}

static bool CacheValid(const std::string& name, unsigned size, unsigned crc) {
    std::string data;
    if (!ReadAll(g_cache + name, data)) return false;
    return data.size() == size && Crc32(data) == crc;
}

static void PostProgress(int phase, float kbps) {
    if (g_playerName.empty()) return;
    std::vector<Item> items;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        items = g_items;
    }
    int finished = 0;
    for (const auto& it : items) if (it.status >= 2) finished++;
    char hdr[96];
    snprintf(hdr, sizeof hdr, "%d|%d|%d|%.2f\n", phase, finished, (int)items.size(), kbps);
    std::string body = hdr;
    int shown = 0;
    for (const auto& it : items) {
        if (shown >= 20) break;
        unsigned pct = it.size ? (unsigned)((unsigned long long)std::min(it.done, it.size) * 100 / it.size) : 0u;
        const char* col = (it.status == 2 || it.status == 3) ? "{66DD66}" : (it.status == 4 ? "{FF5555}" : "{FFFFFF}");
        char row[160];
        snprintf(row, sizeof row, "%s\t%s\t%s%u%%\n", it.type.c_str(), it.name.c_str(), col, pct);
        body += row;
        shown++;
    }
    HINTERNET s = WinHttpOpen(L"CVS/1.0", WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!s) return;
    WinHttpSetTimeouts(s, 1500, 1500, 2000, 2000);
    std::wstring wh(g_host.begin(), g_host.end());
    std::string pStr = "/progress?n=" + g_playerName;
    std::wstring wp(pStr.begin(), pStr.end());
    HINTERNET c = WinHttpConnect(s, wh.c_str(), (INTERNET_PORT)g_port, 0);
    HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", wp.c_str(), nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : nullptr;
    if (r && WinHttpSendRequest(r, WINHTTP_NO_ADDITIONAL_HEADERS, 0, (LPVOID)body.data(), (DWORD)body.size(), (DWORD)body.size(), 0)) {
        WinHttpReceiveResponse(r, nullptr);
    }
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    WinHttpCloseHandle(s);
}

static bool DownloadFile(int idx, const std::string& name, unsigned size, unsigned crc, unsigned long long& totalDownloaded) {
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::string tmp = g_cache + name + ".part";
        FILE* f = fopen(tmp.c_str(), "wb");
        if (!f) return false;
        { std::lock_guard<std::mutex> lk(g_mu); g_items[idx].status = 1; g_items[idx].done = 0; }
        bool ok = Fetch("/files/" + name, [&](const char* d, DWORD n, DWORD) {
            if (fwrite(d, 1, n, f) != n) return false;
            {
                std::lock_guard<std::mutex> lk(g_mu);
                g_items[idx].done += n;
            }
            totalDownloaded += n;
            return true;
        });
        fclose(f);
        if (ok && CacheValid(name + ".part", size, crc)) {
            DeleteFileA((g_cache + name).c_str());
            MoveFileA(tmp.c_str(), (g_cache + name).c_str());
            return true;
        }
        DeleteFileA(tmp.c_str());
        Sleep(500);
    }
    return false;
}

static void ParseVehicles(const std::string& text) {
    std::vector<VehEnt> list;
    for (const std::string& line : Split(text, '\n')) {
        std::vector<std::string> p = Split(line, '|');
        if (p.size() == 6 && p[0] == "V") {
            VehEnt v;
            v.vid = atoi(p[1].c_str());
            v.custom = atoi(p[2].c_str());
            v.x = (float)atof(p[3].c_str());
            v.y = (float)atof(p[4].c_str());
            v.z = (float)atof(p[5].c_str());
            list.push_back(v);
        }
    }
    std::lock_guard<std::mutex> lk(g_mu);
    g_veh.swap(list);
}

static void SetPhase(int p) {
    std::lock_guard<std::mutex> lk(g_mu);
    g_phase = p;
    g_phaseTick = GetTickCount();
}

static void EnsureEndSceneHook();

static DWORD WINAPI WorkerThread(LPVOID) {
    std::string manifest;
    bool got = false;
    for (int i = 0; i < 15 && !got; ++i) {
        got = FetchString("/manifest", manifest);
        if (!got) {
            LogMsg("Fetch /manifest failed (attempt %d/15) host=%s port=%d err=%lu", i + 1, g_host.c_str(), g_port, GetLastError());
            Sleep(1500);
        }
    }
    if (!got) {
        LogMsg("Giving up on /manifest");
        return 0;
    }
    LogMsg("Got /manifest (%u bytes)", (unsigned)manifest.size());

    std::vector<ModelInfo> models;
    for (const std::string& line : Split(manifest, '\n')) {
        std::vector<std::string> p = Split(line, '|');
        if ((p.size() == 9 || p.size() == 12 || p.size() == 22) && p[0] == "M") {
            ModelInfo m{};
            m.id = atoi(p[1].c_str());
            m.base = atoi(p[2].c_str());
            m.dff = p[3];
            m.txd = p[4];
            m.sz1 = (unsigned)strtoul(p[5].c_str(), nullptr, 10);
            m.sz2 = (unsigned)strtoul(p[6].c_str(), nullptr, 10);
            m.crc1 = (unsigned)strtoul(p[7].c_str(), nullptr, 10);
            m.crc2 = (unsigned)strtoul(p[8].c_str(), nullptr, 10);
            if (p.size() >= 12 && SafeName(p[9])) {
                m.ifp = p[9];
                m.sz3 = (unsigned)strtoul(p[10].c_str(), nullptr, 10);
                m.crc3 = (unsigned)strtoul(p[11].c_str(), nullptr, 10);
            }
            if (p.size() == 22) {
                m.hlX = (float)atof(p[12].c_str()); m.hlY = (float)atof(p[13].c_str()); m.hlZ = (float)atof(p[14].c_str());
                m.tlX = (float)atof(p[15].c_str()); m.tlY = (float)atof(p[16].c_str()); m.tlZ = (float)atof(p[17].c_str());
                m.fwY = (float)atof(p[18].c_str()); m.fwZ = (float)atof(p[19].c_str());
                m.rwY = (float)atof(p[20].c_str()); m.rwZ = (float)atof(p[21].c_str());
            }
            if (SafeName(m.dff) && SafeName(m.txd)) models.push_back(m);
        }
    }

    MakeDirs(g_cache);
    std::vector<Item> items;
    struct Job { int item; std::string name; unsigned size, crc; };
    std::vector<Job> jobs;
    bool needDownload = false;
    for (const ModelInfo& m : models) {
        const std::string types[3] = { "Model", "Texture", "Anim" };
        const std::string names[3] = { m.dff, m.txd, m.ifp };
        const unsigned sizes[3] = { m.sz1, m.sz2, m.sz3 };
        const unsigned crcs[3] = { m.crc1, m.crc2, m.crc3 };
        for (int k = 0; k < 3; ++k) {
            if (names[k].empty()) continue;
            Item it{ types[k], names[k], sizes[k], 0, 3 };
            if (!CacheValid(names[k], sizes[k], crcs[k])) {
                it.status = 0;
                needDownload = true;
                jobs.push_back({ (int)items.size(), names[k], sizes[k], crcs[k] });
            } else {
                it.done = sizes[k];
            }
            items.push_back(it);
        }
    }
    { std::lock_guard<std::mutex> lk(g_mu); g_items = items; }
    if (needDownload) {
        SetPhase(2);
        PostProgress(2, 0.0f);
    }

    bool anyFail = false;
    DWORD dlStart = GetTickCount();
    unsigned long long dlBytes = 0;
    std::atomic<bool> dlActive{ needDownload };
    std::thread progThread;
    if (needDownload) {
        progThread = std::thread([&]() {
            while (dlActive) {
                Sleep(300);
                if (!dlActive) break;
                float sec = std::max(0.05f, (GetTickCount() - dlStart) / 1000.0f);
                PostProgress(2, (float)(dlBytes / 1024.0) / sec);
            }
        });
    }
    for (const Job& j : jobs) {
        bool ok = DownloadFile(j.item, j.name, j.size, j.crc, dlBytes);
        {
            std::lock_guard<std::mutex> lk(g_mu);
            g_items[j.item].status = ok ? 2 : 4;
            if (ok) g_items[j.item].done = g_items[j.item].size;
        }
        if (!ok) anyFail = true;
    }
    dlActive = false;
    if (progThread.joinable()) progThread.join();

    std::vector<ModelInfo> usable;
    for (const ModelInfo& m : models) {
        if (CacheValid(m.dff, m.sz1, m.crc1) && CacheValid(m.txd, m.sz2, m.crc2)) usable.push_back(m);
    }
    { std::lock_guard<std::mutex> lk(g_mu); g_models = usable; }
    if (needDownload) {
        int fin = anyFail ? 4 : 3;
        SetPhase(fin);
        PostProgress(fin, 0.0f);
    } else {
        SetPhase(5);
    }

    while (true) {
        EnsureEndSceneHook();
        std::string text;
        if (FetchString("/vehicles", text)) ParseVehicles(text);
        Sleep(200);
    }
    return 0;
}

static bool Readable(const void* p, size_t n) {
    return p && !IsBadReadPtr(p, n);
}

typedef void (__thiscall *FnThisVoid)(void*);
typedef void (__thiscall *FnThisUInt)(void*, unsigned);
typedef void (__thiscall *FnThisPtr)(void*, void*);
typedef void (__cdecl *FnTxdRef)(int);

struct Loaded {
    bool tried = false;
    bool ok = false;
    char* mi = nullptr;
    int base = 0;
    int txdSlot = -1;
    int ifpBlockIdx = -1;
    DWORD retryAt = 0;
    float fwY = 0.0f, fwZ = 0.0f, rwY = 0.0f, rwZ = 0.0f;
};

struct Bound {
    int vid;
    int custom;
    void* clump;
    unsigned char flag;
};

static std::map<int, Loaded> g_loaded;
static std::map<char*, Bound> g_bound;
static std::map<char*, int> g_vehIfpBlock;

static void** ModelInfoArray() {
    static void** arr = nullptr;
    if (!arr) {
        void** p = Readable((void*)Addr::ModelInfoArrayRef, 4) ? *(void***)Addr::ModelInfoArrayRef : nullptr;
        if (p && Readable(p, 4 * 612) && p[400]) arr = p;
        else arr = (void**)Addr::ModelInfoPtrs;
    }
    return arr;
}

static int SanitizeRwChunks(unsigned char* data, size_t off, size_t end) {
    int count = 0;
    while (off + 12 <= end) {
        unsigned int type = *(unsigned int*)(data + off);
        unsigned int size = *(unsigned int*)(data + off + 4);
        if (off + 12 + size > end) break;
        if (type == 0x0253F2FAu) {
            *(unsigned int*)(data + off) = 0x0253F2FFu;
            count++;
        } else if (type == 0x10u || type == 0x0Eu || type == 0x1Au || type == 0x0Fu ||
                   type == 0x08u || type == 0x07u || type == 0x06u || type == 0x14u || type == 0x03u) {
            count += SanitizeRwChunks(data, off + 12, off + 12 + size);
        }
        off += 12 + size;
    }
    return count;
}

static void* LoadClump(const std::string& path) {
    std::string raw;
    if (!ReadAll(path, raw) || raw.size() < 12) return nullptr;
    int patched = SanitizeRwChunks((unsigned char*)&raw[0], 0, raw.size());
    struct RwMem { void* start; unsigned int length; } mem{ &raw[0], (unsigned int)raw.size() };
    void* s = ((FnStreamOpen)Addr::RwStreamOpen)(3, 1, &mem);
    if (!s) return nullptr;
    void* clump = nullptr;
    if (((FnFindChunk)Addr::RwStreamFindChunk)(s, 0x10, nullptr, nullptr)) clump = ((FnClumpRead)Addr::RpClumpStreamRead)(s);
    ((FnStreamClose)Addr::RwStreamClose)(s, nullptr);
    LogMsg("LoadClump: patched=%d clump=%p", patched, clump);
    return clump;
}

static std::string LowerName(const char* n) {
    std::string s = n ? n : "";
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

static std::string GetTexChunkName(const unsigned char* chunk, size_t len) {
    if (len < 64) return "";
    char buf[33] = {};
    memcpy(buf, chunk + 32, 32);
    return LowerName(buf);
}

static void ParseTxdChunks(const std::string& data, std::vector<std::pair<std::string, std::string>>& out, unsigned int& rwVer, unsigned short& devId) {
    if (data.size() < 28) return;
    const unsigned char* b = (const unsigned char*)data.data();
    if (*(unsigned int*)b != 0x16u) return;
    rwVer = *(unsigned int*)(b + 8);
    size_t off = 12;
    if (*(unsigned int*)(b + off) == 1u) {
        unsigned int ssz = *(unsigned int*)(b + off + 4);
        if (ssz >= 4 && off + 12 + ssz <= data.size()) {
            devId = *(unsigned short*)(b + off + 14);
        }
        off += 12 + ssz;
    }
    while (off + 12 <= data.size()) {
        unsigned int tp = *(unsigned int*)(b + off);
        unsigned int sz = *(unsigned int*)(b + off + 4);
        if (off + 12 + sz > data.size()) break;
        if (tp == 0x15u) {
            std::string name = GetTexChunkName(b + off, 12 + sz);
            if (!name.empty()) out.push_back({ name, data.substr(off, 12 + sz) });
        }
        off += 12 + sz;
    }
}

static std::string PrepareTxdPath(const std::string& txdPath, const std::string& dffPath) {
    std::string customRaw, dffRaw, vehRaw;
    if (!ReadAll(txdPath, customRaw) || !ReadAll(dffPath, dffRaw)) return txdPath;
    std::string dffLower = dffRaw;
    for (char& c : dffLower) c = (char)tolower((unsigned char)c);

    std::vector<std::pair<std::string, std::string>> customTex, vehTex;
    unsigned int rwVer = 0x1803FFFFu;
    unsigned short devId = 2;
    ParseTxdChunks(customRaw, customTex, rwVer, devId);

    bool needsVehTxd = (dffLower.find("vehicletyres128") != std::string::npos) ||
                       (customTex.size() <= 4 && dffLower.find("vehiclegeneric256") != std::string::npos);
    if (!needsVehTxd) return txdPath;
    for (auto& kv : customTex) if (kv.first == "vehicletyres128" && customTex.size() > 4) return txdPath;

    if (!ReadAll("models\\generic\\vehicle.txd", vehRaw)) return txdPath;
    unsigned int vVer = 0;
    unsigned short vDev = 2;
    ParseTxdChunks(vehRaw, vehTex, vVer, vDev);
    if (customTex.empty() || vehTex.empty()) return txdPath;

    std::vector<std::string> merged;
    std::map<std::string, bool> have;
    for (auto& kv : customTex) {
        if (!have[kv.first]) { have[kv.first] = true; merged.push_back(kv.second); }
    }
    int added = 0;
    for (auto& kv : vehTex) {
        if (kv.first == "vehiclegrunge256" || kv.first.rfind("remap", 0) == 0) continue;
        if (!have[kv.first]) { have[kv.first] = true; merged.push_back(kv.second); added++; }
    }
    if (added == 0) return txdPath;

    unsigned int bodySize = 12 + 4 + 12;
    for (const auto& c : merged) bodySize += (unsigned int)c.size();
    std::string out;
    out.reserve(12 + bodySize);
    auto appendU32 = [&](unsigned int v) { out.append((const char*)&v, 4); };
    auto appendU16 = [&](unsigned short v) { out.append((const char*)&v, 2); };
    appendU32(0x16u); appendU32(bodySize); appendU32(rwVer);
    appendU32(0x01u); appendU32(4u); appendU32(rwVer);
    appendU16((unsigned short)merged.size()); appendU16(devId);
    for (const auto& c : merged) out.append(c);
    appendU32(0x03u); appendU32(0u); appendU32(rwVer);

    std::string outPath = txdPath + ".merged.txd";
    FILE* f = fopen(outPath.c_str(), "wb");
    if (!f) return txdPath;
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
    LogMsg("PrepareTxdPath: merged %d textures from vehicle.txd into %s", added, outPath.c_str());
    return outPath;
}


static bool VehStructPoolHasRoom() {
    char* pool = *(char**)Addr::VehStructPoolPtr;
    if (!Readable(pool, 16)) return false;
    unsigned char* flags = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);
    if (!flags || size <= 0 || size > 4096 || !Readable(flags, size)) return false;
    int freeCount = 0;
    for (int i = 0; i < size; ++i) if (flags[i] & 0x80) ++freeCount;
    return freeCount > 4;
}

static void LoadModelIfp(const ModelInfo& m, Loaded& lm) {
    if (m.ifp.empty()) return;
    std::string ifpRaw;
    if (!ReadAll(g_cache + m.ifp, ifpRaw) || ifpRaw.size() <= 36 || memcmp(ifpRaw.data(), "ANP3", 4) != 0) {
        LogMsg("EnsureLoaded(%d): ifp %s invalid or not ANP3", m.id, m.ifp.c_str());
        return;
    }
    char bname[24] = {};
    snprintf(bname, sizeof bname, "cvs%d", m.id);
    memcpy(&ifpRaw[8], bname, 24);
    struct RwMem { void* start; unsigned int length; } mem{ &ifpRaw[0], (unsigned int)ifpRaw.size() };
    void* s = ((FnStreamOpen)Addr::RwStreamOpen)(3, 1, &mem);
    if (!s) return;
    ((FnLoadAnimFile)Addr::LoadAnimFile)(s, false, nullptr);
    ((FnStreamClose)Addr::RwStreamClose)(s, nullptr);
    char* blocks = (char*)Addr::AnimBlocks;
    int bIdx = -1;
    for (int i = 0; i < 180; ++i) {
        if (_stricmp(blocks + i * 32, bname) == 0) { bIdx = i; break; }
    }
    if (bIdx >= 0) {
        ((FnAddAnimBlockRef)Addr::AddAnimBlockRef)(bIdx);
        lm.ifpBlockIdx = bIdx;
    }
    LogMsg("EnsureLoaded(%d): loaded ifp %s as block %s (idx=%d)", m.id, m.ifp.c_str(), bname, bIdx);
}

static std::string LowerTrim(const char* n) {
    std::string s = n ? n : "";
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t')) s.pop_back();
    for (char& c : s) c = (char)tolower((unsigned char)c);
    return s;
}

static void* FindRwFrame(void* frame, const char* target) {
    if (!Readable(frame, 0xA4)) return nullptr;
    if (LowerTrim(((FnFrameName)Addr::GetFrameNodeName)(frame)) == target) return frame;
    void* ch = *(void**)((char*)frame + 0x98);
    if (ch) { if (void* r = FindRwFrame(ch, target)) return r; }
    void* nx = *(void**)((char*)frame + 0x9C);
    if (nx) { if (void* r = FindRwFrame(nx, target)) return r; }
    return nullptr;
}

static void ApplyIniOffsets(const ModelInfo& m, char* cmi) {
    char* vStruct = *(char**)(cmi + Addr::OffMiVehStruct);
    if (Readable(vStruct, 24)) {
        float* hl = (float*)vStruct;
        float* tl = (float*)(vStruct + 12);
        hl[0] += m.hlX; hl[1] += m.hlY; hl[2] += m.hlZ;
        tl[0] += m.tlX; tl[1] += m.tlY; tl[2] += m.tlZ;
    }
    if (m.fwY == 0.0f && m.fwZ == 0.0f && m.rwY == 0.0f && m.rwZ == 0.0f) return;
    void* clump = *(void**)(cmi + Addr::OffMiClump);
    if (!Readable(clump, 16)) return;
    void* root = *(void**)((char*)clump + 0x04);
    static const char* fw[3] = { "wheel_rf_dummy", "wheel_lf_dummy", "wheel_front" };
    static const char* rw[3] = { "wheel_rb_dummy", "wheel_lb_dummy", "wheel_rear" };
    for (int i = 0; i < 3; ++i) {
        void* f = FindRwFrame(root, fw[i]);
        if (f && Readable(f, 0x50)) {
            float* p = (float*)((char*)f + 0x40);
            p[1] += m.fwY; p[2] += m.fwZ;
            ((FnFrameUpdate)Addr::RwFrameUpdateObjects)(f);
        }
        void* r = FindRwFrame(root, rw[i]);
        if (r && Readable(r, 0x50)) {
            float* p = (float*)((char*)r + 0x40);
            p[1] += m.rwY; p[2] += m.rwZ;
            ((FnFrameUpdate)Addr::RwFrameUpdateObjects)(r);
        }
    }
}

static Loaded* EnsureLoaded(const ModelInfo& m) {
    Loaded& lm = g_loaded[m.id];
    if (lm.tried) return lm.ok ? &lm : nullptr;
    if (lm.retryAt && GetTickCount() < lm.retryAt) return nullptr;
    lm.tried = true;
    lm.base = m.base;

    char* bmi = (char*)ModelInfoArray()[m.base];
    if (!Readable(bmi, Addr::ModelInfoSize)) {
        LogMsg("EnsureLoaded(%d): base model info %d not readable", m.id, m.base);
        lm.tried = false;
        lm.retryAt = GetTickCount() + 5000;
        return nullptr;
    }
    if (!VehStructPoolHasRoom()) {
        LogMsg("EnsureLoaded(%d): vehicle structure pool is full", m.id);
        lm.tried = false;
        lm.retryAt = GetTickCount() + 5000;
        return nullptr;
    }

    char tn[32];
    snprintf(tn, sizeof tn, "cvs%d", m.id);
    int slot = ((FnFindTxdSlot)Addr::FindTxdSlot)(tn);
    if (slot < 0) slot = ((FnAddTxdSlot)Addr::AddTxdSlot)(tn);
    if (slot < 0) { LogMsg("EnsureLoaded(%d): AddTxdSlot failed", m.id); return nullptr; }

    std::string txdFile = PrepareTxdPath(g_cache + m.txd, g_cache + m.dff);
    if (!((FnLoadTxd)Addr::LoadTxd)(slot, txdFile.c_str())) {
        LogMsg("EnsureLoaded(%d): LoadTxd failed (%s)", m.id, txdFile.c_str());
        return nullptr;
    }
    ((FnIntVoid)Addr::AddRefTxd)(slot);

    ((FnVoid)Addr::PushCurrentTxd)();
    ((FnIntVoid)Addr::SetCurrentTxd)(slot);
    void* clump = LoadClump(g_cache + m.dff);
    ((FnVoid)Addr::PopCurrentTxd)();
    if (!clump) {
        LogMsg("EnsureLoaded(%d): LoadClump failed (%s)", m.id, (g_cache + m.dff).c_str());
        return nullptr;
    }

    char* cmi = (char*)calloc(1, Addr::ModelInfoSize);
    if (!cmi) return nullptr;
    memcpy(cmi, bmi, Addr::ModelInfoSize);
    *(void**)(cmi + Addr::OffMiClump) = nullptr;
    *(unsigned short*)(cmi + Addr::OffRefCount) = 0;
    *(short*)(cmi + Addr::OffTxdIndex) = (short)slot;
    *(unsigned char*)(cmi + Addr::OffMi2dCount) = 0;
    *(short*)(cmi + Addr::OffMi2dIndex) = -1;
    *(void**)(cmi + Addr::OffMiPlate) = nullptr;
    *(void**)(cmi + Addr::OffMiVehStruct) = nullptr;
    memset(cmi + Addr::OffMiZeroBegin, 0, Addr::OffMiZeroEnd - Addr::OffMiZeroBegin);
    for (int i = 0; i < 4; ++i) *(short*)(cmi + Addr::OffMiRemap + i * 2) = -1;
    *(void**)(cmi + Addr::OffMiAnimBlock) = nullptr;

    void** vt = *(void***)cmi;
    if (!Readable(vt, 4 * 20)) { free(cmi); return nullptr; }
    ((FnThisPtr)vt[Addr::VtSetClump])(cmi, clump);

    if (!*(void**)(cmi + Addr::OffMiClump) || !*(void**)(cmi + Addr::OffMiVehStruct)) {
        LogMsg("EnsureLoaded(%d): SetClump did not produce a usable model", m.id);
        return nullptr;
    }

    lm.mi = cmi;
    lm.txdSlot = slot;
    lm.fwY = m.fwY; lm.fwZ = m.fwZ;
    lm.rwY = m.rwY; lm.rwZ = m.rwZ;
    lm.ok = true;
    ApplyIniOffsets(m, cmi);
    LoadModelIfp(m, lm);
    LogMsg("EnsureLoaded(%d): custom model info %p ready (base=%d slot=%d)", m.id, cmi, m.base, slot);
    return &lm;
}

struct VtHook {
    void* orig[2];
};
static std::map<void**, VtHook> g_vtHooks;

static void CallWrapped(char* self, int which) {
    void** vt = *(void***)self;
    auto hit = g_vtHooks.find(vt);
    if (hit == g_vtHooks.end()) return;
    FnThisVoid orig = (FnThisVoid)hit->second.orig[which];
    auto bit = g_bound.find(self);
    if (bit == g_bound.end() || *(void**)(self + Addr::OffRwObject) != bit->second.clump) {
        orig(self);
        return;
    }
    auto lit = g_loaded.find(bit->second.custom);
    if (lit == g_loaded.end() || !lit->second.ok) {
        orig(self);
        return;
    }
    void** arr = ModelInfoArray();
    int base = lit->second.base;
    void* saved = arr[base];
    arr[base] = lit->second.mi;
    orig(self);
    arr[base] = saved;
    if (which == 0 && (lit->second.fwY != 0.0f || lit->second.fwZ != 0.0f || lit->second.rwY != 0.0f || lit->second.rwZ != 0.0f)) {
        void* clump = *(void**)(self + Addr::OffRwObject);
        if (Readable(clump, 16)) {
            void* root = *(void**)((char*)clump + 0x04);
            static const char* fw[4] = { "wheel_rf_dummy", "wheel_lf_dummy", "wheel_front", "mudguard" };
            static const char* rw[4] = { "wheel_rb_dummy", "wheel_lb_dummy", "wheel_rear", nullptr };
            for (int i = 0; i < 4; ++i) {
                if (fw[i] && (lit->second.fwY != 0.0f || lit->second.fwZ != 0.0f)) {
                    void* f = FindRwFrame(root, fw[i]);
                    if (f && Readable(f, 0x50)) {
                        float* p = (float*)((char*)f + 0x40);
                        p[1] += lit->second.fwY;
                        p[2] += lit->second.fwZ;
                        ((FnFrameUpdate)Addr::RwFrameUpdateObjects)(f);
                    }
                }
                if (rw[i] && (lit->second.rwY != 0.0f || lit->second.rwZ != 0.0f)) {
                    void* r = FindRwFrame(root, rw[i]);
                    if (r && Readable(r, 0x50)) {
                        float* p = (float*)((char*)r + 0x40);
                        p[1] += lit->second.rwY;
                        p[2] += lit->second.rwZ;
                        ((FnFrameUpdate)Addr::RwFrameUpdateObjects)(r);
                    }
                }
            }
        }
    }
}

static void __fastcall HookPreRender(char* self, void*) { CallWrapped(self, 0); }
static void __fastcall HookRender(char* self, void*) { CallWrapped(self, 1); }

static void EnsureVtHook(void** vt) {
    if (g_vtHooks.count(vt)) return;
    if (!Readable(vt, 4 * 24)) return;
    VtHook h{ { vt[Addr::VtPreRender], vt[Addr::VtRender] } };
    DWORD old;
    if (!VirtualProtect(&vt[Addr::VtPreRender], 8, PAGE_READWRITE, &old)) return;
    vt[Addr::VtPreRender] = (void*)HookPreRender;
    vt[Addr::VtRender] = (void*)HookRender;
    VirtualProtect(&vt[Addr::VtPreRender], 8, old, &old);
    g_vtHooks[vt] = h;
    LogMsg("Hooked vehicle vtable %p (PreRender=%p Render=%p)", vt, h.orig[0], h.orig[1]);
}

static bool RebuildVehicle(char* veh, int base, Loaded* lm) {
    void** vt = *(void***)veh;
    if (!Readable(vt, 4 * 24)) return false;
    if (lm && !*(void**)(veh + Addr::OffRwObject)) return false;
    if (lm) EnsureVtHook(vt);

    void** arr = ModelInfoArray();
    char* orig = (char*)arr[base];
    ((FnThisVoid)vt[Addr::VtDeleteRw])(veh);
    if (lm) arr[base] = lm->mi;
    ((FnThisUInt)vt[Addr::VtSetModelIndex])(veh, (unsigned)base);
    arr[base] = orig;

    bool built = *(void**)(veh + Addr::OffRwObject) != nullptr;
    if (built && lm) {
        unsigned short* cref = (unsigned short*)(lm->mi + Addr::OffRefCount);
        if (*cref) --*cref;
        *(unsigned short*)(orig + Addr::OffRefCount) += 1;
        ((FnTxdRef)Addr::AddRefTxd)(*(short*)(orig + Addr::OffTxdIndex));
        ((FnTxdRef)Addr::RemoveRefTxdKeep)(lm->txdSlot);
    }
    return built;
}

static bool VehPos(char* v, float* out) {
    char* m = *(char**)(v + Addr::OffMatrix);
    if (m && Readable(m + Addr::OffMatrixPos, 12)) { memcpy(out, m + Addr::OffMatrixPos, 12); return true; }
    if (Readable(v + Addr::OffPlacement, 12)) { memcpy(out, v + Addr::OffPlacement, 12); return true; }
    return false;
}

struct Cand {
    float d2;
    char* veh;
    int vid;
};

static void ProcessVehicles() {
    std::vector<ModelInfo> models;
    std::vector<VehEnt> vehs;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        if (g_models.empty()) return;
        models = g_models;
        vehs = g_veh;
    }
    char* pool = *(char**)Addr::VehiclePool;
    if (!Readable(pool, 16)) return;
    char* objs = *(char**)pool;
    unsigned char* flags = *(unsigned char**)(pool + 4);
    int size = *(int*)(pool + 8);
    if (!objs || !flags || size <= 0 || size > 4000) return;

    for (auto it = g_bound.begin(); it != g_bound.end();) {
        char* v = it->first;
        int idx = (int)((v - objs) / Addr::VehicleSize);
        bool keep = idx >= 0 && idx < size && !(flags[idx] & 0x80) && flags[idx] == it->second.flag &&
                    *(void**)(v + Addr::OffRwObject) == it->second.clump;
        if (keep) ++it;
        else {
            g_vehIfpBlock.erase(v);
            it = g_bound.erase(it);
        }
    }
    if (vehs.empty()) return;

    std::map<int, bool> boundVid;
    for (auto& b : g_bound) boundVid[b.second.vid] = true;

    std::vector<Cand> cands;
    for (int i = 0; i < size; ++i) {
        if (flags[i] & 0x80) continue;
        char* v = objs + (size_t)i * Addr::VehicleSize;
        if (g_bound.count(v)) continue;
        int model = *(unsigned short*)(v + Addr::OffModelIndex);
        float p[3];
        if (!VehPos(v, p)) continue;
        for (const VehEnt& e : vehs) {
            if (boundVid.count(e.vid)) continue;
            const ModelInfo* mi = nullptr;
            for (const ModelInfo& m : models) if (m.id == e.custom) { mi = &m; break; }
            if (!mi || mi->base != model) continue;
            if (e.x == 0.0f && e.y == 0.0f && e.z == 0.0f) continue;
            float dx = p[0] - e.x, dy = p[1] - e.y, dz = p[2] - e.z;
            float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 <= 30.0f * 30.0f) cands.push_back({ d2, v, e.vid });
        }
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });

    for (const Cand& c : cands) {
        if (g_bound.count(c.veh) || boundVid.count(c.vid)) continue;
        const VehEnt* ve = nullptr;
        for (const VehEnt& e : vehs) if (e.vid == c.vid) { ve = &e; break; }
        if (!ve) continue;
        const ModelInfo* mi = nullptr;
        for (const ModelInfo& m : models) if (m.id == ve->custom) { mi = &m; break; }
        if (!mi) continue;
        Loaded* lm = EnsureLoaded(*mi);
        if (!lm) continue;
        bool ok = RebuildVehicle(c.veh, mi->base, lm);
        LogMsg("Apply model=%d to veh=%p (vid=%d): ok=%d", mi->id, c.veh, c.vid, ok ? 1 : 0);
        if (!ok) {
            RebuildVehicle(c.veh, mi->base, nullptr);
            g_loaded[mi->id].ok = false;
            continue;
        }
        int idx = (int)((c.veh - objs) / Addr::VehicleSize);
        g_bound[c.veh] = { c.vid, mi->id, *(void**)(c.veh + Addr::OffRwObject), flags[idx] };
        boundVid[c.vid] = true;
        if (lm->ifpBlockIdx >= 0) g_vehIfpBlock[c.veh] = lm->ifpBlockIdx;
    }
}


static const char GL_CH[] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ:%.-_/()[],+=|?!#";
static const unsigned char GL[][5] = {
    {0x00,0x00,0x00,0x00,0x00},
    {0x3E,0x51,0x49,0x45,0x3E},{0x00,0x42,0x7F,0x40,0x00},{0x42,0x61,0x51,0x49,0x46},{0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10},{0x27,0x45,0x45,0x45,0x39},{0x3C,0x4A,0x49,0x49,0x30},{0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36},{0x06,0x49,0x49,0x29,0x1E},
    {0x7E,0x11,0x11,0x11,0x7E},{0x7F,0x49,0x49,0x49,0x36},{0x3E,0x41,0x41,0x41,0x22},{0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41},{0x7F,0x09,0x09,0x09,0x01},{0x3E,0x41,0x49,0x49,0x7A},{0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00},{0x20,0x40,0x41,0x3F,0x01},{0x7F,0x08,0x14,0x22,0x41},{0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F},{0x7F,0x04,0x08,0x10,0x7F},{0x3E,0x41,0x41,0x41,0x3E},{0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E},{0x7F,0x09,0x19,0x29,0x46},{0x46,0x49,0x49,0x49,0x31},{0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F},{0x1F,0x20,0x40,0x20,0x1F},{0x3F,0x40,0x38,0x40,0x3F},{0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07},{0x61,0x51,0x49,0x45,0x43},
    {0x00,0x36,0x36,0x00,0x00},{0x23,0x13,0x08,0x64,0x62},{0x00,0x60,0x60,0x00,0x00},{0x08,0x08,0x08,0x08,0x08},
    {0x40,0x40,0x40,0x40,0x40},{0x20,0x10,0x08,0x04,0x02},{0x00,0x1C,0x22,0x41,0x00},{0x00,0x41,0x22,0x1C,0x00},
    {0x00,0x7F,0x41,0x41,0x00},{0x00,0x41,0x41,0x7F,0x00},{0x00,0x50,0x30,0x00,0x00},{0x08,0x08,0x3E,0x08,0x08},
    {0x14,0x14,0x14,0x14,0x14},{0x00,0x00,0x7F,0x00,0x00},{0x02,0x01,0x51,0x09,0x06},{0x00,0x00,0x5F,0x00,0x00},
    {0x14,0x7F,0x14,0x7F,0x14}
};

struct Vtx { float x, y, z, rhw; DWORD c; };
static std::vector<Vtx> g_vb;

static void Rect(float x, float y, float w, float h, DWORD c) {
    Vtx a{ x, y, 0.0f, 1.0f, c }, b{ x + w, y, 0.0f, 1.0f, c };
    Vtx d{ x, y + h, 0.0f, 1.0f, c }, e{ x + w, y + h, 0.0f, 1.0f, c };
    g_vb.push_back(a); g_vb.push_back(b); g_vb.push_back(d);
    g_vb.push_back(b); g_vb.push_back(e); g_vb.push_back(d);
}

static int GlyphIndex(char ch) {
    ch = (char)toupper((unsigned char)ch);
    const char* p = strchr(GL_CH, ch);
    if (!p || !ch) return (int)(strchr(GL_CH, '?') - GL_CH);
    return (int)(p - GL_CH);
}

static void Text(float x, float y, int u, DWORD c, const std::string& s) {
    for (char ch : s) {
        const unsigned char* g = GL[GlyphIndex(ch)];
        for (int col = 0; col < 5; ++col) {
            int row = 0;
            while (row < 7) {
                if (g[col] & (1 << row)) {
                    int start = row;
                    while (row < 7 && (g[col] & (1 << row))) ++row;
                    Rect(x + col * u, y + start * u, (float)u, (float)((row - start) * u), c);
                } else {
                    ++row;
                }
            }
        }
        x += 6 * u;
    }
}

static float TextW(int u, const std::string& s) { return (float)(s.size() * 6 * u); }

static std::string Fit(const std::string& s, size_t n) {
    return s.size() <= n ? s : s.substr(0, n - 1) + ".";
}

static std::string SizeText(unsigned b) {
    char t[32];
    if (b >= 1048576) snprintf(t, sizeof t, "%.1f MB", b / 1048576.0);
    else snprintf(t, sizeof t, "%.1f KB", b / 1024.0);
    return t;
}

static void BuildOverlay(float sw, float sh) {
    int phase;
    DWORD ptick;
    std::vector<Item> items;
    {
        std::lock_guard<std::mutex> lk(g_mu);
        phase = g_phase;
        ptick = g_phaseTick;
        items = g_items;
    }
    if (phase < 2 || phase == 5) return;
    DWORD age = GetTickCount() - ptick;
    if ((phase == 3 && age > 2500) || (phase == 4 && age > 6000)) return;

    int u = std::max(2, (int)(sh / 450.0f));
    float cw = 6.0f * u;
    float lh = 11.0f * u;
    float pad = 6.0f * u;
    float w = std::min(sw * 0.92f, cw * 70.0f);
    const int maxRows = 10;
    int shown = (int)std::min<size_t>(items.size(), maxRows);
    float h = lh * 1.6f + pad + lh + shown * lh + pad + lh * 2.6f + pad;
    float x = std::floor((sw - w) / 2.0f);
    float y = std::floor((sh - h) / 2.0f);

    unsigned total = 0, done = 0;
    int curIdx = 0, finished = 0;
    for (size_t i = 0; i < items.size(); ++i) {
        total += items[i].size;
        done += std::min(items[i].done, items[i].size);
        if (items[i].status == 1) curIdx = (int)i;
        if (items[i].status >= 2) ++finished;
    }
    int start = std::max(0, std::min(curIdx - maxRows / 2, (int)items.size() - shown));

    Rect(x - 2, y - 2, w + 4, h + 4, 0xFF000000);
    Rect(x, y, w, h, 0xE6141414);
    Rect(x, y, w, lh * 1.6f, 0xFF262626);
    std::string title = "CUSTOM VEHICLE MODELS";
    Text(x + (w - TextW(u, title)) / 2.0f, y + lh * 0.3f, u, 0xFFFFFFFF, title);

    float cx1 = x + pad;
    float cx2 = x + pad + cw * 40.0f;
    float cx3 = x + pad + cw * 54.0f;
    float ry = y + lh * 1.6f + pad;
    Text(cx1, ry, u, 0xFFA9C4E4, "FILE");
    Text(cx2, ry, u, 0xFFA9C4E4, "SIZE");
    Text(cx3, ry, u, 0xFFA9C4E4, "STATUS");
    ry += lh;
    for (int i = 0; i < shown; ++i) {
        const Item& it = items[start + i];
        if (i % 2 == 0) Rect(x + 2, ry - u, w - 4, lh, 0x30FFFFFF);
        Text(cx1, ry, u, 0xFFFFFFFF, Fit(it.name, 38));
        Text(cx2, ry, u, 0xFFDDDDDD, SizeText(it.size));
        std::string st;
        DWORD col = 0xFFAAAAAA;
        char t[24];
        switch (it.status) {
        case 1:
            snprintf(t, sizeof t, "%u%%", it.size ? (unsigned)((unsigned long long)it.done * 100 / it.size) : 0u);
            st = t; col = 0xFFFFD24D; break;
        case 2: st = "DONE"; col = 0xFF66DD66; break;
        case 3: st = "CACHED"; col = 0xFF8FB4FF; break;
        case 4: st = "FAILED"; col = 0xFFFF5555; break;
        default: st = "WAITING"; break;
        }
        Text(cx3, ry, u, col, st);
        ry += lh;
    }

    float by = y + h - pad - lh * 2.6f + lh * 0.2f;
    float bw = w - pad * 2.0f;
    float frac = total ? (float)done / (float)total : 0.0f;
    Rect(cx1, by, bw, 5.0f * u, 0xFF303030);
    Rect(cx1, by, bw * frac, 5.0f * u, phase == 4 ? 0xFFFF5555 : 0xFF4BB3FF);
    char line[96];
    snprintf(line, sizeof line, "%d/%d FILES   %u%%   %s / %s", finished, (int)items.size(),
             (unsigned)(frac * 100.0f), SizeText(done).c_str(), SizeText(total).c_str());
    Text(cx1, by + 7.0f * u, u, 0xFFFFFFFF, line);
    std::string note = phase == 2 ? "PLEASE WAIT, DOWNLOADING MODELS..." : (phase == 3 ? "ALL MODELS READY" : "SOME FILES FAILED TO DOWNLOAD");
    Text(cx1, by + 7.0f * u + lh, u, phase == 4 ? 0xFFFF5555 : 0xFF66DD66, note);
}

static void DrawOverlay(IDirect3DDevice9* dev) {
    D3DVIEWPORT9 vp;
    if (FAILED(dev->GetViewport(&vp)) || vp.Width < 200 || vp.Height < 150) return;
    g_vb.clear();
    BuildOverlay((float)vp.Width, (float)vp.Height);
    if (g_vb.empty()) return;

    IDirect3DStateBlock9* sb = nullptr;
    if (FAILED(dev->CreateStateBlock(D3DSBT_ALL, &sb)) || !sb) return;
    sb->Capture();
    dev->SetPixelShader(nullptr);
    dev->SetVertexShader(nullptr);
    dev->SetTexture(0, nullptr);
    dev->SetFVF(D3DFVF_XYZRHW | D3DFVF_DIFFUSE);
    dev->SetRenderState(D3DRS_ZENABLE, FALSE);
    dev->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    dev->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
    dev->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
    dev->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
    dev->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    dev->SetRenderState(D3DRS_LIGHTING, FALSE);
    dev->SetRenderState(D3DRS_FOGENABLE, FALSE);
    dev->SetRenderState(D3DRS_STENCILENABLE, FALSE);
    dev->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
    dev->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
    dev->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
    dev->SetTextureStageState(0, D3DTSS_ALPHAARG1, D3DTA_DIFFUSE);
    dev->SetTextureStageState(1, D3DTSS_COLOROP, D3DTOP_DISABLE);
    size_t off = 0;
    while (off < g_vb.size()) {
        size_t n = std::min<size_t>(g_vb.size() - off, 30000);
        n -= n % 3;
        if (n == 0) break;
        dev->DrawPrimitiveUP(D3DPT_TRIANGLELIST, (UINT)(n / 3), &g_vb[off], sizeof(Vtx));
        off += n;
    }
    sb->Apply();
    sb->Release();
}

struct SavedStaticAssoc {
    unsigned short numNodes;
    void* seqArray;
    void* hier;
};
static std::map<char*, SavedStaticAssoc> g_savedAssoc;
static std::map<std::pair<char*, int>, SavedStaticAssoc> g_ifpAssocCache;
static int g_activeIfpBlock = -1;

typedef void (__thiscall *FnStaticAssocInit)(void*, void*, void*);

static void UpdateVehicleAnimGroup() {
    int wantBlock = -1;
    char* ped = *(char**)Addr::PlayerPedPtr;
    void* pedClump = (ped && Readable(ped, 0x600)) ? *(void**)(ped + Addr::OffRwObject) : nullptr;
    if (ped && pedClump) {
        char* veh = *(char**)(ped + 0x58C);
        if (veh && g_bound.count(veh)) {
            auto it = g_vehIfpBlock.find(veh);
            if (it != g_vehIfpBlock.end() && it->second >= 0) wantBlock = it->second;
        } else {
            float pp[3];
            if (VehPos(ped, pp)) {
                float bestD2 = 16.0f;
                for (auto& kv : g_vehIfpBlock) {
                    if (kv.second < 0 || !g_bound.count(kv.first)) continue;
                    float vp[3];
                    if (!VehPos(kv.first, vp)) continue;
                    float dx = vp[0] - pp[0], dy = vp[1] - pp[1], dz = vp[2] - pp[2];
                    float d2 = dx * dx + dy * dy + dz * dz;
                    if (d2 < bestD2) { bestD2 = d2; wantBlock = kv.second; }
                }
            }
        }
    }
    if (wantBlock == g_activeIfpBlock) return;

    for (auto& kv : g_savedAssoc) {
        char* a = kv.first;
        *(unsigned short*)(a + 0x04) = kv.second.numNodes;
        *(void**)(a + 0x0C) = kv.second.seqArray;
        *(void**)(a + 0x10) = kv.second.hier;
    }
    g_savedAssoc.clear();
    g_activeIfpBlock = wantBlock;
    if (wantBlock < 0 || !pedClump) {
        LogMsg("UpdateVehicleAnimGroup: restored default anims");
        return;
    }

    char** groupsPtr = (char**)Addr::AnimAssocGroups;
    if (!groupsPtr || !*groupsPtr) return;
    char* cBlk = (char*)Addr::AnimBlocks + wantBlock * 32;
    int start = *(int*)(cBlk + 0x14);
    int cnt = *(int*)(cBlk + 0x18);
    char* anims = (char*)Addr::AnimHierarchies;

    int swapped = 0;
    for (int g = 0; g < 120; ++g) {
        char* grp = *groupsPtr + g * 20;
        if (!Readable(grp, 20)) break;
        char* blk = *(char**)grp;
        if (!blk || !Readable(blk, 16)) continue;
        if (_strnicmp(blk, "bike", 4) != 0 && _stricmp(blk, "choppa") != 0) continue;
        int numAssocs = *(int*)(grp + 0x08);
        char* assocs = *(char**)(grp + 0x04);
        if (!assocs || numAssocs <= 0 || numAssocs > 100) continue;
        for (int k = 0; k < numAssocs; ++k) {
            char* a = assocs + k * 20;
            void* origHier = *(void**)(a + 0x10);
            if (!origHier || !Readable(origHier, 4)) continue;
            unsigned int hash = *(unsigned int*)origHier;
            for (int i = 0; i < cnt; ++i) {
                char* h = anims + (start + i) * 24;
                if (*(unsigned int*)h == hash && *(void**)(h + 0x04) != nullptr && *(unsigned short*)(h + 0x08) > 0) {
                    g_savedAssoc[a] = { *(unsigned short*)(a + 0x04), *(void**)(a + 0x0C), origHier };
                    auto key = std::make_pair(a, wantBlock);
                    auto cit = g_ifpAssocCache.find(key);
                    if (cit != g_ifpAssocCache.end()) {
                        *(unsigned short*)(a + 0x04) = cit->second.numNodes;
                        *(void**)(a + 0x0C) = cit->second.seqArray;
                        *(void**)(a + 0x10) = cit->second.hier;
                    } else {
                        ((FnStaticAssocInit)Addr::AnimStaticAssocInit)(a, pedClump, h);
                        g_ifpAssocCache[key] = { *(unsigned short*)(a + 0x04), *(void**)(a + 0x0C), *(void**)(a + 0x10) };
                    }
                    swapped++;
                    break;
                }
            }
        }
    }
    LogMsg("UpdateVehicleAnimGroup: active block=%d swapped=%d", wantBlock, swapped);
}

static HRESULT __stdcall HookEndScene(IDirect3DDevice9* dev) {
    static bool firstCall = true;
    if (firstCall) {
        firstCall = false;
        LogMsg("HookEndScene first call! dev=%p DevicePtr=%p", dev, *(void**)Addr::DevicePtr);
    }
    static DWORD lastProc = 0;
    if (dev == *(IDirect3DDevice9**)Addr::DevicePtr) {
        DWORD now = GetTickCount();
        if (now - lastProc >= 30) {
            lastProc = now;
            ProcessVehicles();
            UpdateVehicleAnimGroup();
        }
    }
    return g_origEndScene(dev);
}

static void EnsureEndSceneHook() {
    IDirect3DDevice9* dev = *(IDirect3DDevice9**)Addr::DevicePtr;
    if (!dev) return;
    void** vt = *(void***)dev;
    if (!vt || vt[Addr::EndSceneIndex] == (void*)HookEndScene) return;
    DWORD old;
    if (VirtualProtect(&vt[Addr::EndSceneIndex], sizeof(void*), PAGE_READWRITE, &old)) {
        g_origEndScene = (FnEndScene)vt[Addr::EndSceneIndex];
        vt[Addr::EndSceneIndex] = (void*)HookEndScene;
        VirtualProtect(&vt[Addr::EndSceneIndex], sizeof(void*), old, &old);
        LogMsg("EndScene hooked/rehooked (dev=%p orig=%p)", dev, g_origEndScene);
    }
}

static bool ParseCmdLine() {
    std::vector<std::string> tok;
    std::string cur;
    bool quote = false;
    for (const char* p = GetCommandLineA(); *p; ++p) {
        if (*p == '"') quote = !quote;
        else if (*p == ' ' && !quote) { if (!cur.empty()) tok.push_back(cur); cur.clear(); }
        else cur += *p;
    }
    if (!cur.empty()) tok.push_back(cur);
    for (size_t i = 0; i + 1 < tok.size(); ++i) {
        if (tok[i] == "-h") g_host = tok[i + 1];
        else if (tok[i] == "-p") g_port = atoi(tok[i + 1].c_str());
        else if (tok[i] == "-n") g_playerName = tok[i + 1];
    }
    return !g_host.empty() && g_port > 0 && g_port < 65536;
}

static DWORD WINAPI InitThread(LPVOID) {
    const char* up = getenv("USERPROFILE");
    std::string base = up ? std::string(up) + "\\Documents\\GTA San Andreas User Files\\SAMP\\cvs_cache\\" : ".\\cvs_cache\\";
    MakeDirs(base);
    g_logPath = base + "vehskin.log";
    LogMsg("InitThread started, cmd=%s", GetCommandLineA());
    if (!ParseCmdLine()) {
        LogMsg("ParseCmdLine failed (missing -h or -p)");
        return 0;
    }
    LogMsg("Target server: %s:%d", g_host.c_str(), g_port);
    std::string hostSafe = g_host;
    for (char& c : hostSafe) if (!isalnum((unsigned char)c) && c != '.') c = '_';
    g_cache = base + hostSafe + "_" + std::to_string(g_port) + "\\";

    while (!*(void**)Addr::DevicePtr) Sleep(200);
    Sleep(500);
    IDirect3DDevice9* dev = *(IDirect3DDevice9**)Addr::DevicePtr;
    void** vt = *(void***)dev;
    DWORD old;
    VirtualProtect(&vt[Addr::EndSceneIndex], sizeof(void*), PAGE_READWRITE, &old);
    g_origEndScene = (FnEndScene)vt[Addr::EndSceneIndex];
    vt[Addr::EndSceneIndex] = (void*)HookEndScene;
    VirtualProtect(&vt[Addr::EndSceneIndex], sizeof(void*), old, &old);
    LogMsg("EndScene hooked (dev=%p orig=%p)", dev, g_origEndScene);

    CreateThread(nullptr, 0, WorkerThread, nullptr, 0, nullptr);
    return 0;
}

BOOL APIENTRY DllMain(HINSTANCE h, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        DisableThreadLibraryCalls(h);
        CreateThread(nullptr, 0, InitThread, nullptr, 0, nullptr);
    }
    return TRUE;
}
