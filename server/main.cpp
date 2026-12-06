#include "cvs_core.hpp"
#include "sdk/plugincommon.h"

typedef void (*logprintf_t)(const char* format, ...);
static logprintf_t logprintf = nullptr;
extern void* pAMXFunctions;

static void SampLog(const char* msg) {
    if (logprintf) logprintf("%s", msg);
}

PLUGIN_EXPORT unsigned int PLUGIN_CALL Supports() {
    return SUPPORTS_VERSION | SUPPORTS_AMX_NATIVES;
}

PLUGIN_EXPORT bool PLUGIN_CALL Load(void** ppData) {
    pAMXFunctions = ppData[PLUGIN_DATA_AMX_EXPORTS];
    logprintf = (logprintf_t)ppData[PLUGIN_DATA_LOGPRINTF];
    cvs::SetLogCallback(SampLog);
    cvs::Log(" [CVS] Custom Vehicle Skin server plugin loaded");
    return true;
}

PLUGIN_EXPORT void PLUGIN_CALL Unload() {
    cvs::StopServer();
    cvs::ClearAll();
}

PLUGIN_EXPORT int PLUGIN_CALL AmxLoad(AMX* amx) {
    return amx_Register(amx, cvs::GetNatives(), -1);
}

PLUGIN_EXPORT int PLUGIN_CALL AmxUnload(AMX* amx) {
    (void)amx;
    return AMX_ERR_NONE;
}
