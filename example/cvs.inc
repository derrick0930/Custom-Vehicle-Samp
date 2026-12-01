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

#define CVS_SYNC_INTERVAL 300
#if !defined CVS_DIALOG_ID
    #define CVS_DIALOG_ID 32700
#endif

static gCVS_VehModel[MAX_VEHICLES + 1];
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

    static name[MAX_PLAYER_NAME], cap[128], body[2048];
    for (new p = 0, mp = GetPlayerPoolSize(); p <= mp; p++)
    {
        if (!IsPlayerConnected(p) || IsPlayerNPC(p)) continue;
        GetPlayerName(p, name, sizeof(name));
        new st = CVS_GetDownloadDialog(name, cap, sizeof(cap), body, sizeof(body));
        if (st == 1)
        {
            ShowPlayerDialog(p, CVS_DIALOG_ID, DIALOG_STYLE_TABLIST_HEADERS, cap, body, "", "");
        }
        else if (st == 2)
        {
            ShowPlayerDialog(p, -1, DIALOG_STYLE_MSGBOX, "", "", "", "");
            CallLocalFunction("OnPlayerCVSDownloadFinish", "i", p);
        }
    }
    return 1;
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
