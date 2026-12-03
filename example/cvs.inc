#if defined _cvs_included
    #endinput
#endif
#define _cvs_included

native CVS_Init(port);
native CVS_AddModel(customid, baseid, const dff[], const txd[]);
native CVS_GetBase(customid);
native CVS_ModelCount();
native CVS_SetVehicle(vehicleid, customid);
native CVS_UpdateVehicle(vehicleid, Float:x, Float:y, Float:z);
native CVS_ClearVehicle(vehicleid);
native CVS_SetModelAnim(customid, const ifp[]);
native CVS_LoadModels();
native CVS_GetDownloadDialog(const playerName[], caption[], capLen, body[], bodyLen);
native CVS_BeginDownload(const playerName[]);
native CVS_EndDownload(const playerName[]);
native CVS_ToggleModelsPanel(const playerName[]);

#define CVS_SYNC_INTERVAL 300
#if !defined CVS_DIALOG_ID
    #define CVS_DIALOG_ID 32700
#endif

static gCVS_VehModel[MAX_VEHICLES + 1];
static gCVS_PlayerName[MAX_PLAYERS][MAX_PLAYER_NAME];
static gCVS_Timer = -1;

forward CVS_SyncTimer();
public CVS_SyncTimer()
{
    new Float:x, Float:y, Float:z;
    for (new v = 1, m = GetVehiclePoolSize(); v <= m; v++)
    {
        if (gCVS_VehModel[v] == 0) continue;
        GetVehiclePos(v, x, y, z);
        CVS_UpdateVehicle(v, x, y, z);
    }

    static cap[128], body[2048];
    for (new p = 0, mp = GetPlayerPoolSize(); p <= mp; p++)
    {
        if (!IsPlayerConnected(p) || IsPlayerNPC(p)) continue;
        if (gCVS_PlayerName[p][0] != '\0')
        {
            new st = CVS_GetDownloadDialog(gCVS_PlayerName[p], cap, sizeof(cap), body, sizeof(body));
            if (st == 2)
            {
                CallLocalFunction("OnPlayerCVSDownloadFinish", "i", p);
            }
        }
    }
    return 1;
}

stock CVS_StartPlayerDownload(playerid)
{
    GetPlayerName(playerid, gCVS_PlayerName[playerid], MAX_PLAYER_NAME);
    CVS_BeginDownload(gCVS_PlayerName[playerid]);
    if (CVS_ModelCount() <= 0)
    {
        CallLocalFunction("OnPlayerCVSDownloadFinish", "i", playerid);
    }
    return 1;
}

stock CVS_ClearPlayerDownload(playerid)
{
    if (gCVS_PlayerName[playerid][0] == '\0') return 0;
    new r = CVS_EndDownload(gCVS_PlayerName[playerid]);
    gCVS_PlayerName[playerid][0] = '\0';
    return r;
}

stock CVS_ShowModelsPanel(playerid)
{
    if (gCVS_PlayerName[playerid][0] != '\0')
    {
        return CVS_ToggleModelsPanel(gCVS_PlayerName[playerid]);
    }
    new name[MAX_PLAYER_NAME];
    GetPlayerName(playerid, name, sizeof(name));
    return CVS_ToggleModelsPanel(name);
}

stock CVS_Start()
{
    if (gCVS_Timer != -1) KillTimer(gCVS_Timer);
    gCVS_Timer = SetTimer("CVS_SyncTimer", CVS_SYNC_INTERVAL, true);
    return CVS_Init(GetServerVarAsInt("port"));
}

stock CVS_CreateVehicle(customid, Float:x, Float:y, Float:z, Float:angle, color1 = -1, color2 = -1, respawn_delay = -1)
{
    new base = CVS_GetBase(customid);
    if (base == 0) return INVALID_VEHICLE_ID;
    new vehicleid = CreateVehicle(base, x, y, z, angle, color1, color2, respawn_delay);
    if (vehicleid == INVALID_VEHICLE_ID) return INVALID_VEHICLE_ID;
    gCVS_VehModel[vehicleid] = customid;
    CVS_SetVehicle(vehicleid, customid);
    CVS_UpdateVehicle(vehicleid, x, y, z);
    return vehicleid;
}

stock CVS_DestroyVehicle(vehicleid)
{
    if (vehicleid < 1 || vehicleid > MAX_VEHICLES) return 0;
    gCVS_VehModel[vehicleid] = 0;
    CVS_ClearVehicle(vehicleid);
    return DestroyVehicle(vehicleid);
}

stock CVS_GetVehicleModel(vehicleid)
{
    if (vehicleid < 1 || vehicleid > MAX_VEHICLES) return 0;
    return gCVS_VehModel[vehicleid];
}
