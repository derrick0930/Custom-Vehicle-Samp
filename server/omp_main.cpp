#ifndef HAVE_STDINT_H
#define HAVE_STDINT_H
#endif

#include "cvs_core.hpp"
#include "sdk/plugincommon.h"

#include <sdk.hpp>
#include <Server/Components/Pawn/pawn.hpp>
#include <Server/Components/Vehicles/vehicles.hpp>

#include <set>

static ICore* g_ompCore = nullptr;
static void* const* g_amxFuncs = nullptr;

// Portable AMX thunks routed through open.mp's IPawnComponent::getAmxFunctions().
extern "C" {

int AMXAPI amx_GetAddr(AMX* amx, cell amx_addr, cell** phys_addr) {
    if (!g_amxFuncs) return AMX_ERR_INIT;
    typedef int (*fn_t)(AMX*, cell, cell**);
    return reinterpret_cast<fn_t>(g_amxFuncs[PLUGIN_AMX_EXPORT_GetAddr])(amx, amx_addr, phys_addr);
}

int AMXAPI amx_StrLen(const cell* cstring, int* length) {
    if (!g_amxFuncs) return AMX_ERR_INIT;
    typedef int (*fn_t)(const cell*, int*);
    return reinterpret_cast<fn_t>(g_amxFuncs[PLUGIN_AMX_EXPORT_StrLen])(cstring, length);
}

int AMXAPI amx_GetString(char* dest, const cell* source, int use_wchar, size_t size) {
    if (!g_amxFuncs) return AMX_ERR_INIT;
    typedef int (*fn_t)(char*, const cell*, int, size_t);
    return reinterpret_cast<fn_t>(g_amxFuncs[PLUGIN_AMX_EXPORT_GetString])(dest, source, use_wchar, size);
}

int AMXAPI amx_SetString(cell* dest, const char* source, int pack, int use_wchar, size_t size) {
    if (!g_amxFuncs) return AMX_ERR_INIT;
    typedef int (*fn_t)(cell*, const char*, int, int, size_t);
    return reinterpret_cast<fn_t>(g_amxFuncs[PLUGIN_AMX_EXPORT_SetString])(dest, source, pack, use_wchar, size);
}

} // extern "C"

static void OmpLog(const char* msg) {
    if (g_ompCore) {
        g_ompCore->printLn("%s", msg);
    }
}

static int OmpDefaultPort() {
    if (!g_ompCore) return 0;
    if (int* port = g_ompCore->getConfig().getInt("network.port")) {
        if (*port > 0) return *port;
    }
    if (int* port = g_ompCore->getConfig().getInt("port")) {
        if (*port > 0) return *port;
    }
    return 7777;
}

static std::string OmpBindAddress() {
    if (!g_ompCore) return {};
    StringView bind = g_ompCore->getConfig().getString("network.bind");
    if (bind.empty()) return {};
    return std::string(bind.data(), bind.size());
}

class CVSComponent final
    : public IComponent
    , public PawnEventHandler
    , public CoreEventHandler
    , public PlayerConnectEventHandler
    , public PoolEventHandler<IVehicle> {
public:
    PROVIDE_UID(0x6376736F6D703031);

    StringView componentName() const override {
        return "CustomVehicleSkin";
    }

    SemanticVersion componentVersion() const override {
        return SemanticVersion(1, 0, 0, 0);
    }

    void onLoad(ICore* c) override {
        core_ = c;
        g_ompCore = c;
        cvs::SetLogCallback(OmpLog);
        cvs::SetDefaultPortCallback(OmpDefaultPort);
        cvs::SetBindAddressCallback(OmpBindAddress);

        core_->getEventDispatcher().addEventHandler(this);
        core_->getPlayers().getPlayerConnectDispatcher().addEventHandler(this);
        cvs::Log(" [CVS] Custom Vehicle Skin open.mp component loaded");
    }

    void onInit(IComponentList* components) override {
        pawn_ = components->queryComponent<IPawnComponent>();
        if (pawn_) {
            g_amxFuncs = pawn_->getAmxFunctions().data();
            pawn_->getEventDispatcher().addEventHandler(this);
        } else if (core_) {
            core_->logLn(LogLevel::Warning, "[CVS] Pawn component not found; CVS natives will not be registered.");
        }

        vehicles_ = components->queryComponent<IVehiclesComponent>();
        if (vehicles_) {
            vehicles_->getPoolEventDispatcher().addEventHandler(this);
        }
    }

    void onReady() override {
        if (!pawn_) return;
        if (IPawnScript* main = pawn_->mainScript()) {
            if (main->IsLoaded()) RegisterNativesFor(*main);
        }
        for (IPawnScript* side : pawn_->sideScripts()) {
            if (side && side->IsLoaded()) RegisterNativesFor(*side);
        }
    }

    void onAmxLoad(IPawnScript& script) override {
        RegisterNativesFor(script);
    }

    void onAmxUnload(IPawnScript& script) override {
        registeredScripts_.erase(script.GetAMX());
    }

    void onPlayerConnect(IPlayer& player) override {
        StringView name = player.getName();
        if (!name.empty()) {
            initialNames_[player.getID()] = std::string(name.data(), name.size());
        }
    }

    void onPlayerDisconnect(IPlayer& player, PeerDisconnectReason reason) override {
        (void)reason;
        int pid = player.getID();
        auto it = initialNames_.find(pid);
        if (it != initialNames_.end()) {
            cvs::ClearPlayer(it->second);
            initialNames_.erase(it);
        }
        StringView name = player.getName();
        if (!name.empty()) {
            cvs::ClearPlayer(std::string(name.data(), name.size()));
        }
    }

    void onPoolEntryDestroyed(IVehicle& vehicle) override {
        cvs::ClearVehicle(vehicle.getID());
    }

    void onTick(Microseconds elapsed, TimePoint now) override {
        (void)now;
        if (!vehicles_) return;
        tickAccum_ += elapsed;
        if (tickAccum_ < Milliseconds(250)) return;
        tickAccum_ = Microseconds(0);

        std::vector<int> vids = cvs::GetTrackedVehicleIds();
        for (int vid : vids) {
            IVehicle* veh = vehicles_->get(vid);
            if (veh) {
                Vector3 pos = veh->getPosition();
                cvs::UpdateVehiclePos(vid, pos.x, pos.y, pos.z);
            } else {
                cvs::ClearVehicle(vid);
            }
        }
    }

    void onFree(IComponent* component) override {
        if (component == pawn_) {
            if (pawn_) pawn_->getEventDispatcher().removeEventHandler(this);
            pawn_ = nullptr;
            g_amxFuncs = nullptr;
            registeredScripts_.clear();
        }
        if (component == vehicles_) {
            if (vehicles_) vehicles_->getPoolEventDispatcher().removeEventHandler(this);
            vehicles_ = nullptr;
        }
    }

    void reset() override {
        cvs::ResetGameMode();
    }

    void free() override {
        if (pawn_) {
            pawn_->getEventDispatcher().removeEventHandler(this);
            pawn_ = nullptr;
        }
        if (vehicles_) {
            vehicles_->getPoolEventDispatcher().removeEventHandler(this);
            vehicles_ = nullptr;
        }
        if (core_) {
            core_->getEventDispatcher().removeEventHandler(this);
            core_->getPlayers().getPlayerConnectDispatcher().removeEventHandler(this);
            core_ = nullptr;
        }
        cvs::StopServer();
        cvs::ClearAll();
        g_ompCore = nullptr;
        g_amxFuncs = nullptr;
        delete this;
    }

private:
    void RegisterNativesFor(IPawnScript& script) {
        AMX* amx = script.GetAMX();
        if (!amx || registeredScripts_.count(amx)) return;
        script.Register(cvs::GetNatives(), -1);
        registeredScripts_.insert(amx);
    }

    ICore* core_ = nullptr;
    IPawnComponent* pawn_ = nullptr;
    IVehiclesComponent* vehicles_ = nullptr;
    Microseconds tickAccum_{0};
    std::set<AMX*> registeredScripts_;
    std::map<int, std::string> initialNames_;
};

COMPONENT_ENTRY_POINT() {
    return new CVSComponent();
}
