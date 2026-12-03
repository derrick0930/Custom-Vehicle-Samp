#include <a_samp>
#include <zcmd>
#include "cvs"

new gPlayerVeh[MAX_PLAYERS];

main()
{
    print("Custom Vehicle Skin example");
}

public OnGameModeInit()
{
    SetGameModeText("CVS Example");
    AddPlayerClass(0, 1958.3783, 1343.1572, 15.3746, 270.1425, 0, 0, 0, 0, 0, 0);

    CVS_LoadModels();
    CVS_AddModel(20001, 411, "infernus_red.dff", "infernus_red.txd");
    CVS_AddModel(20002, 451, "turismo_gold.dff", "turismo_gold.txd");
    CVS_Start();

    printf("[CVS] %d custom model terdaftar", CVS_ModelCount());
    return 1;
}

public OnPlayerConnect(playerid)
{
    if (IsPlayerNPC(playerid)) return 1;

    CVS_StartPlayerDownload(playerid);
    gPlayerVeh[playerid] = INVALID_VEHICLE_ID;
    SendClientMessage(playerid, 0xFFFFFFFF, "Gunakan /vehmodel [id], atau tekan tombol F3 untuk melihat daftar model.");
    return 1;
}

public OnPlayerDisconnect(playerid, reason)
{
    CVS_ClearPlayerDownload(playerid);
    if (gPlayerVeh[playerid] != INVALID_VEHICLE_ID)
    {
        CVS_DestroyVehicle(gPlayerVeh[playerid]);
        gPlayerVeh[playerid] = INVALID_VEHICLE_ID;
    }
    return 1;
}

forward OnPlayerCVSDownloadFinish(playerid);
public OnPlayerCVSDownloadFinish(playerid)
{
    SendClientMessage(playerid, 0x66DD66FF, "[CVS] Semua model custom siap digunakan.");
    return 1;
}

public OnPlayerRequestClass(playerid, classid)
{
    SetPlayerPos(playerid, 1958.3783, 1343.1572, 15.3746);
    SetPlayerCameraPos(playerid, 1958.3783, 1343.1572, 15.3746);
    SetPlayerCameraLookAt(playerid, 1958.3783, 1343.1572, 15.3746);
    return 1;
}

CMD:vehmodel(playerid, params[])
{
    if (isnull(params))
        return SendClientMessage(playerid, 0xFFFFFFFF, "Gunakan: /vehmodel [id model, contoh 20001]");

    new modelid = strval(params);
    new Float:x, Float:y, Float:z, Float:a;
    GetPlayerPos(playerid, x, y, z);
    GetPlayerFacingAngle(playerid, a);
    x += 4.0 * floatsin(-a, degrees);
    y += 4.0 * floatcos(-a, degrees);

    new vehicleid = INVALID_VEHICLE_ID;
    if (modelid >= 400 && modelid <= 611)
    {
        vehicleid = CreateVehicle(modelid, x, y, z + 1.0, a, -1, -1, -1);
    }
    else if (modelid >= 20001)
    {
        if (CVS_GetBase(modelid) == 0)
            return SendClientMessage(playerid, 0xFF5555FF, "Model custom tidak ditemukan.");
        vehicleid = CVS_CreateVehicle(modelid, x, y, z + 1.0, a, -1, -1, -1);
    }
    else
    {
        return SendClientMessage(playerid, 0xFF5555FF, "ID model tidak valid (400-611 atau 20001+).");
    }

    if (vehicleid == INVALID_VEHICLE_ID)
        return SendClientMessage(playerid, 0xFF5555FF, "Gagal membuat kendaraan.");

    if (gPlayerVeh[playerid] != INVALID_VEHICLE_ID)
        CVS_DestroyVehicle(gPlayerVeh[playerid]);

    gPlayerVeh[playerid] = vehicleid;
    PutPlayerInVehicle(playerid, vehicleid, 0);

    new msg[64];
    format(msg, sizeof msg, "Kendaraan model %d dibuat.", modelid);
    SendClientMessage(playerid, 0xFFFFFFFF, msg);
    return 1;
}
