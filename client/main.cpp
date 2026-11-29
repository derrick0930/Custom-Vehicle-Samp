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
#include <mutex>
#include <string>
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
    const DWORD RpClumpForAllAtomics = 0x749B70;
    const DWORD RpClumpClone = 0x749F70;
    const DWORD RpClumpAddAtomic = 0x74A490;
    const DWORD RpClumpRemoveAtomic = 0x74A4C0;
    const DWORD RwFrameAddChild = 0x7F0B00;
    const DWORD RwFrameUpdateObjects = 0x7F0910;
    const DWORD RpAtomicSetGeometry = 0x749D40;
    const DWORD GetFrameNodeName = 0x72FB30;
    const DWORD TxdPoolPtr = 0xC8800C;
    const DWORD ModelInfoPtrs = 0xA9B0C8;
    const int VehicleSize = 0xA18;
    const int OffRwObject = 0x18;
    const int OffModelIndex = 0x22;
    const int OffMatrix = 0x14;
    const int OffPlacement = 0x04;
    const int OffMatrixPos = 0x30;
    const int OffAtomicFrame = 0x04;
    const int OffAtomicGeometry = 0x18;
    const int EndSceneIndex = 42;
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
typedef HRESULT (__stdcall *FnEndScene)(IDirect3DDevice9*);

struct ModelInfo {
    int id;
    int base;
    std::string dff, txd;
    unsigned sz1, sz2, crc1, crc2;
};

struct VehEnt {
    int vid, custom;
    float x, y, z;
};

struct Item {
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

static bool DownloadFile(int idx, const std::string& name, unsigned size, unsigned crc) {
    for (int attempt = 0; attempt < 3; ++attempt) {
        std::string tmp = g_cache + name + ".part";
        FILE* f = fopen(tmp.c_str(), "wb");
        if (!f) return false;
        { std::lock_guard<std::mutex> lk(g_mu); g_items[idx].status = 1; g_items[idx].done = 0; }
        bool ok = Fetch("/files/" + name, [&](const char* d, DWORD n, DWORD) {
            if (fwrite(d, 1, n, f) != n) return false;
            std::lock_guard<std::mutex> lk(g_mu);
            g_items[idx].done += n;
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
        if (p.size() == 9 && p[0] == "M") {
            ModelInfo m;
            m.id = atoi(p[1].c_str());
            m.base = atoi(p[2].c_str());
            m.dff = p[3];
            m.txd = p[4];
            m.sz1 = (unsigned)strtoul(p[5].c_str(), nullptr, 10);
            m.sz2 = (unsigned)strtoul(p[6].c_str(), nullptr, 10);
            m.crc1 = (unsigned)strtoul(p[7].c_str(), nullptr, 10);
            m.crc2 = (unsigned)strtoul(p[8].c_str(), nullptr, 10);
            if (SafeName(m.dff) && SafeName(m.txd)) models.push_back(m);
        }
    }

    MakeDirs(g_cache);
    std::vector<Item> items;
    struct Job { int item; std::string name; unsigned size, crc; };
    std::vector<Job> jobs;
    bool needDownload = false;
    for (const ModelInfo& m : models) {
        const std::string names[2] = { m.dff, m.txd };
        const unsigned sizes[2] = { m.sz1, m.sz2 };
        const unsigned crcs[2] = { m.crc1, m.crc2 };
        for (int k = 0; k < 2; ++k) {
            Item it{ names[k], sizes[k], 0, 3 };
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
    if (needDownload) SetPhase(2);

    bool anyFail = false;
    for (const Job& j : jobs) {
        bool ok = DownloadFile(j.item, j.name, j.size, j.crc);
        std::lock_guard<std::mutex> lk(g_mu);
        g_items[j.item].status = ok ? 2 : 4;
        if (ok) g_items[j.item].done = g_items[j.item].size;
        if (!ok) anyFail = true;
    }

    std::vector<ModelInfo> usable;
    for (const ModelInfo& m : models) {
        if (CacheValid(m.dff, m.sz1, m.crc1) && CacheValid(m.txd, m.sz2, m.crc2)) usable.push_back(m);
    }
    { std::lock_guard<std::mutex> lk(g_mu); g_models = usable; }
    if (needDownload) SetPhase(anyFail ? 4 : 3);
    else SetPhase(5);

    while (true) {
        EnsureEndSceneHook();
        std::string text;
        if (FetchString("/vehicles", text)) ParseVehicles(text);
        Sleep(15);
    }
    return 0;
}

struct Loaded {
    bool tried = false;
    bool ok = false;
    void* clump = nullptr;
    void* wheelGeom = nullptr;
    void* wheelFrontGeom = nullptr;
    void* wheelRearGeom = nullptr;
    std::vector<std::pair<std::string, void*>> parts;
};
static std::map<int, Loaded> g_loaded;
static std::map<char*, int> g_bound;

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

static void* AtomicFrame(void* atomic) { return *(void**)((char*)atomic + Addr::OffAtomicFrame); }
static void* AtomicGeometry(void* atomic) { return *(void**)((char*)atomic + Addr::OffAtomicGeometry); }

static void* CollectCB(void* atomic, void* data) {
    Loaded* lm = (Loaded*)data;
    void* frame = AtomicFrame(atomic);
    if (frame) {
        std::string n = LowerName(((FnFrameName)Addr::GetFrameNodeName)(frame));
        if (!n.empty()) {
            lm->parts.push_back({ n, AtomicGeometry(atomic) });
            if (n == "wheel" && !lm->wheelGeom) lm->wheelGeom = AtomicGeometry(atomic);
            if (n == "wheel_front" && !lm->wheelFrontGeom) lm->wheelFrontGeom = AtomicGeometry(atomic);
            if (n == "wheel_rear" && !lm->wheelRearGeom) lm->wheelRearGeom = AtomicGeometry(atomic);
        }
    }
    return atomic;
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

    unsigned int bodySize = 12 + 4 + 12; // struct(16) + trailing ext(12)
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

static Loaded* EnsureLoaded(const ModelInfo& m) {
    Loaded& lm = g_loaded[m.id];
    if (lm.tried) return lm.ok ? &lm : nullptr;
    lm.tried = true;
    char tn[32];
    snprintf(tn, sizeof tn, "cvs%d", m.id);
    int slot = ((FnFindTxdSlot)Addr::FindTxdSlot)(tn);
    if (slot < 0) slot = ((FnAddTxdSlot)Addr::AddTxdSlot)(tn);
    if (slot < 0) { LogMsg("EnsureLoaded(%d): AddTxdSlot failed", m.id); return nullptr; }
    std::string txdFile = PrepareTxdPath(g_cache + m.txd, g_cache + m.dff);
    LogMsg("EnsureLoaded(%d): loading txd %s (slot=%d)", m.id, txdFile.c_str(), slot);
    if (!((FnLoadTxd)Addr::LoadTxd)(slot, txdFile.c_str())) {
        LogMsg("EnsureLoaded(%d): LoadTxd failed (%s)", m.id, txdFile.c_str());
        return nullptr;
    }
    ((FnIntVoid)Addr::AddRefTxd)(slot);
    ((FnVoid)Addr::PushCurrentTxd)();
    ((FnIntVoid)Addr::SetCurrentTxd)(slot);
    LogMsg("EnsureLoaded(%d): loading dff %s", m.id, m.dff.c_str());
    void* clump = LoadClump(g_cache + m.dff);
    ((FnVoid)Addr::PopCurrentTxd)();
    if (!clump) {
        LogMsg("EnsureLoaded(%d): LoadClump failed (%s)", m.id, (g_cache + m.dff).c_str());
        return nullptr;
    }
    lm.clump = clump;
    ((FnForAllAtomics)Addr::RpClumpForAllAtomics)(clump, CollectCB, &lm);
    lm.ok = !lm.parts.empty();
    LogMsg("EnsureLoaded(%d): parts=%u ok=%d", m.id, (unsigned)lm.parts.size(), lm.ok ? 1 : 0);
    return lm.ok ? &lm : nullptr;
}

struct ApplyCtx {
    Loaded* lm;
    std::vector<void*> atomics;
    bool applied;
};

static bool IsWheelName(const std::string& n) {
    return n == "wheel" || n.rfind("wheel_", 0) == 0;
}

static void* HideBaseCB(void* atomic, void* data) {
    ApplyCtx* c = (ApplyCtx*)data;
    void* frame = AtomicFrame(atomic);
    if (!frame) return atomic;
    std::string n = LowerName(((FnFrameName)Addr::GetFrameNodeName)(frame));
    if (IsWheelName(n)) {
        if (c->lm->wheelGeom && AtomicGeometry(atomic) != c->lm->wheelGeom) {
            ((FnSetGeometry)Addr::RpAtomicSetGeometry)(atomic, c->lm->wheelGeom, 0);
        }
    } else {
        *(unsigned char*)((char*)atomic + 0x04) &= ~0x04;
    }
    return atomic;
}

static void* CollectAtomicCB(void* atomic, void* data) {
    ApplyCtx* c = (ApplyCtx*)data;
    c->atomics.push_back(atomic);
    return atomic;
}

static void* CheckCB(void* atomic, void* data) {
    ApplyCtx* c = (ApplyCtx*)data;
    if (*(unsigned char*)((char*)atomic + 0x03) & 0x80) {
        c->applied = true;
        return nullptr;
    }
    return atomic;
}

static bool Readable(const void* p, size_t n) {
    return p && !IsBadReadPtr(p, n);
}

static bool IsApplied(char* veh, Loaded* lm) {
    (void)lm;
    void* clump = *(void**)(veh + Addr::OffRwObject);
    if (!Readable(clump, 16)) return false;
    ApplyCtx c{ lm, {}, false };
    ((FnForAllAtomics)Addr::RpClumpForAllAtomics)(clump, CheckCB, &c);
    return c.applied;
}

static void* FindFrameByName(void* frame, const std::string& target) {
    if (!Readable(frame, 0xA4)) return nullptr;
    std::string n = LowerName(((FnFrameName)Addr::GetFrameNodeName)(frame));
    if (n == target) return frame;
    void* child = *(void**)((char*)frame + 0x98);
    if (child) {
        if (void* r = FindFrameByName(child, target)) return r;
    }
    void* next = *(void**)((char*)frame + 0x9C);
    if (next) {
        if (void* r = FindFrameByName(next, target)) return r;
    }
    return nullptr;
}

static void GetPosRelativeToRoot(void* frame, void* root, float out[3]) {
    out[0] = out[1] = out[2] = 0.0f;
    void* cur = frame;
    for (int hop = 0; hop < 8 && cur && cur != root && Readable(cur, 0x50); ++hop) {
        float* p = (float*)((char*)cur + 0x40);
        out[0] += p[0];
        out[1] += p[1];
        out[2] += p[2];
        cur = *(void**)((char*)cur + 0x04);
    }
}

static void SyncVehicleDummies(char* veh, void* vehFrame, void* srcFrame) {
    static const char* wheels[6] = {
        "wheel_rf_dummy", "wheel_lf_dummy", "wheel_rb_dummy", "wheel_lb_dummy",
        "wheel_front", "wheel_rear"
    };
    for (int i = 0; i < 6; ++i) {
        void* dst = FindFrameByName(vehFrame, wheels[i]);
        void* src = FindFrameByName(srcFrame, wheels[i]);
        if (dst && src && Readable(dst, 0x50) && Readable(src, 0x50)) {
            float srcPos[3], dstParentPos[3];
            GetPosRelativeToRoot(src, srcFrame, srcPos);
            void* dstParent = *(void**)((char*)dst + 0x04);
            GetPosRelativeToRoot(dstParent, vehFrame, dstParentPos);
            float* d = (float*)((char*)dst + 0x40);
            d[0] = srcPos[0] - dstParentPos[0];
            d[1] = srcPos[1] - dstParentPos[1];
            d[2] = srcPos[2] - dstParentPos[2];
            ((FnFrameUpdate)Addr::RwFrameUpdateObjects)(dst);
        }
    }

    static const char* animDummies[6] = {
        "door_lf_dummy", "door_rf_dummy", "door_lr_dummy", "door_rr_dummy", "bonnet_dummy", "boot_dummy"
    };
    for (int i = 0; i < 6; ++i) {
        void* dst = FindFrameByName(vehFrame, animDummies[i]);
        void* src = FindFrameByName(srcFrame, animDummies[i]);
        if (dst && src && Readable(dst, 0xA4) && Readable(src, 0xA4)) {
            memcpy((char*)dst + 0x40, (char*)src + 0x40, 12);
            ((FnFrameUpdate)Addr::RwFrameUpdateObjects)(dst);
            void* ch = *(void**)((char*)src + 0x98);
            while (ch && Readable(ch, 0xA4)) {
                void* next = *(void**)((char*)ch + 0x9C);
                ((FnFrameAddChild)Addr::RwFrameAddChild)(dst, ch);
                ch = next;
            }
        }
    }

    int modelId = *(unsigned short*)(veh + Addr::OffModelIndex);
    void** miPtrs = (void**)Addr::ModelInfoPtrs;
    if (modelId >= 400 && modelId <= 611 && Readable(miPtrs[modelId], 0x60)) {
        char* vStruct = *(char**)((char*)miPtrs[modelId] + 0x5C);
        if (Readable(vStruct, 180)) {
            struct { const char* name; int idx; } dmap[3] = {
                { "headlights", 0 },
                { "taillights", 1 },
                { "exhaust", 6 }
            };
            for (int i = 0; i < 3; ++i) {
                void* f = FindFrameByName(srcFrame, dmap[i].name);
                if (f && Readable(f, 0x50)) {
                    memcpy(vStruct + dmap[i].idx * 12, (char*)f + 0x40, 12);
                }
            }
        }
    }
}

static bool IsDamName(const std::string& n) {
    return n.size() > 4 && n.compare(n.size() - 4, 4, "_dam") == 0;
}

static FnAtomicRender g_origAtomicRender = nullptr;

static void* __cdecl DoubleSidedAtomicRenderCB(void* atomic) {
    IDirect3DDevice9* dev = *(IDirect3DDevice9**)Addr::DevicePtr;
    DWORD prevCull = D3DCULL_CCW;
    if (dev) {
        dev->GetRenderState(D3DRS_CULLMODE, &prevCull);
        dev->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    }
    void* res = g_origAtomicRender ? g_origAtomicRender(atomic) : atomic;
    if (dev) dev->SetRenderState(D3DRS_CULLMODE, prevCull);
    return res;
}

static bool ApplyTo(char* veh, Loaded* lm) {
    void* vehClump = *(void**)(veh + Addr::OffRwObject);
    if (!Readable(vehClump, 16) || !lm->clump) return false;
    void* vehFrame = *(void**)((char*)vehClump + 0x04);
    if (!Readable(vehFrame, 16)) return false;

    void* cloned = ((FnClumpClone)Addr::RpClumpClone)(lm->clump);
    if (!cloned) return false;
    void* clonedFrame = *(void**)((char*)cloned + 0x04);
    if (!clonedFrame) return false;

    SyncVehicleDummies(veh, vehFrame, clonedFrame);

    ApplyCtx baseCtx{ lm, {}, false };
    ((FnForAllAtomics)Addr::RpClumpForAllAtomics)(vehClump, CollectAtomicCB, &baseCtx);
    for (void* a : baseCtx.atomics) {
        void* f = AtomicFrame(a);
        std::string n = f ? LowerName(((FnFrameName)Addr::GetFrameNodeName)(f)) : "";
        if (IsWheelName(n)) {
            void* wg = lm->wheelGeom;
            if (n == "wheel_front" && lm->wheelFrontGeom) wg = lm->wheelFrontGeom;
            else if (n == "wheel_rear" && lm->wheelRearGeom) wg = lm->wheelRearGeom;
            if (wg && AtomicGeometry(a) != wg) {
                ((FnSetGeometry)Addr::RpAtomicSetGeometry)(a, wg, 0);
            }
        } else {
            *(unsigned char*)((char*)a + 0x04) &= ~0x04;
            ((FnClumpAtomic)Addr::RpClumpRemoveAtomic)(vehClump, a);
        }
    }

    ApplyCtx cloneCtx{ lm, {}, false };
    ((FnForAllAtomics)Addr::RpClumpForAllAtomics)(cloned, CollectAtomicCB, &cloneCtx);

    auto isGlass = [](const std::string& n) {
        return n.find("windscreen") != std::string::npos || n.find("glass") != std::string::npos ||
               n.rfind("door_", 0) == 0 || n.rfind("boot", 0) == 0;
    };
    auto isInterior = [](const std::string& n) {
        return n.find("interior") != std::string::npos || n.find("banco") != std::string::npos ||
               n.find("seat") != std::string::npos || n.find("dash") != std::string::npos ||
               n.find("engine") != std::string::npos;
    };

    int added = 0;
    std::vector<void*> bodyAtomics, interiorAtomics;
    for (void* a : cloneCtx.atomics) {
        void* f = AtomicFrame(a);
        std::string n = f ? LowerName(((FnFrameName)Addr::GetFrameNodeName)(f)) : "";
        ((FnClumpAtomic)Addr::RpClumpRemoveAtomic)(cloned, a);
        if (IsWheelName(n) || IsDamName(n) || n == "chassis_vlo") {
            *(unsigned char*)((char*)a + 0x04) &= ~0x04;
            continue;
        }
        *(unsigned char*)((char*)a + 0x03) |= 0x80;
        FnAtomicRender curCB = *(FnAtomicRender*)((char*)a + 0x48);
        if (curCB && curCB != DoubleSidedAtomicRenderCB) {
            if (!g_origAtomicRender) g_origAtomicRender = curCB;
            *(FnAtomicRender*)((char*)a + 0x48) = DoubleSidedAtomicRenderCB;
        }
        if (isGlass(n)) {
            ((FnClumpAtomic)Addr::RpClumpAddAtomic)(vehClump, a);
            added++;
        } else if (isInterior(n)) {
            interiorAtomics.push_back(a);
        } else {
            bodyAtomics.push_back(a);
        }
    }
    for (void* a : bodyAtomics) {
        ((FnClumpAtomic)Addr::RpClumpAddAtomic)(vehClump, a);
        added++;
    }
    for (void* a : interiorAtomics) {
        ((FnClumpAtomic)Addr::RpClumpAddAtomic)(vehClump, a);
        added++;
    }
    ((FnFrameAddChild)Addr::RwFrameAddChild)(vehFrame, clonedFrame);
    return added > 0;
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
        if (g_models.empty() || g_veh.empty()) return;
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
        bool keep = idx >= 0 && idx < size && !(flags[idx] & 0x80);
        if (keep) {
            const VehEnt* ve = nullptr;
            for (const VehEnt& e : vehs) if (e.vid == it->second) { ve = &e; break; }
            const ModelInfo* mi = nullptr;
            if (ve) for (const ModelInfo& m : models) if (m.id == ve->custom) { mi = &m; break; }
            auto lit = g_loaded.find(mi ? mi->id : 0);
            keep = mi && lit != g_loaded.end() && lit->second.ok && IsApplied(v, &lit->second);
        }
        if (keep) ++it; else it = g_bound.erase(it);
    }

    std::vector<Cand> cands;
    for (int i = 0; i < size; ++i) {
        if (flags[i] & 0x80) continue;
        char* v = objs + (size_t)i * Addr::VehicleSize;
        if (g_bound.count(v)) continue;
        int model = *(unsigned short*)(v + Addr::OffModelIndex);
        float p[3];
        if (!VehPos(v, p)) continue;
        for (const VehEnt& e : vehs) {
            const ModelInfo* mi = nullptr;
            for (const ModelInfo& m : models) if (m.id == e.custom) { mi = &m; break; }
            if (!mi || mi->base != model) continue;
            if (e.x == 0.0f && e.y == 0.0f && e.z == 0.0f) continue;
            bool taken = false;
            for (auto& b : g_bound) if (b.second == e.vid) { taken = true; break; }
            if (taken) continue;
            float dx = p[0] - e.x, dy = p[1] - e.y, dz = p[2] - e.z;
            float d2 = dx * dx + dy * dy + dz * dz;
            if (d2 <= 30.0f * 30.0f) cands.push_back({ d2, v, e.vid });
        }
    }
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.d2 < b.d2; });
    for (const Cand& c : cands) {
        if (g_bound.count(c.veh)) continue;
        bool taken = false;
        for (auto& b : g_bound) if (b.second == c.vid) { taken = true; break; }
        if (taken) continue;
        const VehEnt* ve = nullptr;
        for (const VehEnt& e : vehs) if (e.vid == c.vid) { ve = &e; break; }
        if (!ve) continue;
        const ModelInfo* mi = nullptr;
        for (const ModelInfo& m : models) if (m.id == ve->custom) { mi = &m; break; }
        if (!mi) continue;
        Loaded* lm = EnsureLoaded(*mi);
        if (!lm) continue;
        bool already = IsApplied(c.veh, lm);
        bool ok = already || ApplyTo(c.veh, lm);
        if (ok) g_bound[c.veh] = c.vid;
        if (!already) LogMsg("Apply model=%d to veh=%p (vid=%d): ok=%d", mi->id, c.veh, c.vid, ok ? 1 : 0);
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

static HRESULT __stdcall HookEndScene(IDirect3DDevice9* dev) {
    static bool firstCall = true;
    if (firstCall) {
        firstCall = false;
        LogMsg("HookEndScene first call! dev=%p DevicePtr=%p", dev, *(void**)Addr::DevicePtr);
    }
    static DWORD lastProc = 0;
    if (dev == *(IDirect3DDevice9**)Addr::DevicePtr) {
        std::vector<ModelInfo> preload;
        {
            std::lock_guard<std::mutex> lk(g_mu);
            if (g_phase >= 3) preload = g_models;
        }
        for (const ModelInfo& m : preload) {
            if (!g_loaded[m.id].tried) { EnsureLoaded(m); break; }
        }
        DWORD now = GetTickCount();
        if (now - lastProc >= 30) {
            lastProc = now;
            ProcessVehicles();
        }
        DrawOverlay(dev);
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
