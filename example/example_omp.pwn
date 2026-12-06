#include <open.mp>
#include "cvs"

new gPlayerStockVeh[MAX_PLAYERS];
new gPlayerCustomVeh[MAX_PLAYERS];

main()
{
    print("Custom Vehicle Skin example (open.mp)");
}

public OnGameModeInit()
{
    SetGameModeText("CVS open.mp Example");
    AddPlayerClass(0, 1958.3783, 1343.1572, 15.3746, 270.1425, WEAPON_FIST, 0, WEAPON_FIST, 0, WEAPON_FIST, 0);

    CVS_LoadModels();
    CVS_Start();

    printf("[CVS] %d custom model(s) registered", CVS_ModelCount());
    return 1;
}

public OnPlayerConnect(playerid)
{
    if (IsPlayerNPC(playerid)) return 1;

    CVS_StartPlayerDownload(playerid);
    gPlayerStockVeh[playerid] = INVALID_VEHICLE_ID;
    gPlayerCustomVeh[playerid] = INVALID_VEHICLE_ID;
    SendClientMessage(playerid, 0xFFFFFFFF, "Use /veh [400-611] for stock cars, /vehmodel [20001+] for custom cars, or press F3.");
    return 1;
}

public OnPlayerDisconnect(playerid, reason)
{
    CVS_ClearPlayerDownload(playerid);
    if (gPlayerStockVeh[playerid] != INVALID_VEHICLE_ID)
    {
        DestroyVehicle(gPlayerStockVeh[playerid]);
        gPlayerStockVeh[playerid] = INVALID_VEHICLE_ID;
    }
    if (gPlayerCustomVeh[playerid] != INVALID_VEHICLE_ID)
    {
        CVS_DestroyVehicle(gPlayerCustomVeh[playerid]);
        gPlayerCustomVeh[playerid] = INVALID_VEHICLE_ID;
    }
    return 1;
}

forward OnPlayerCVSDownloadFinish(playerid);
public OnPlayerCVSDownloadFinish(playerid)
{
    SendClientMessage(playerid, 0x66DD66FF, "[CVS] All custom models are ready.");
    return 1;
}

public OnPlayerRequestClass(playerid, classid)
{
    SetPlayerPos(playerid, 1958.3783, 1343.1572, 15.3746);
    SetPlayerCameraPos(playerid, 1958.3783, 1343.1572, 15.3746);
    SetPlayerCameraLookAt(playerid, 1958.3783, 1343.1572, 15.3746);
    return 1;
}

public OnPlayerCommandText(playerid, cmdtext[])
{
    // /veh [400-611] - spawn stock GTA:SA vehicle
    if (strcmp(cmdtext, "/veh", true, 4) == 0 && (cmdtext[4] == '\0' || cmdtext[4] == ' '))
    {
        new pos = 4;
        while (cmdtext[pos] == ' ') pos++;
        if (cmdtext[pos] == '\0')
            return SendClientMessage(playerid, 0xFFFFFFFF, "Usage: /veh [model id 400-611, e.g. 475]");

        new modelid = strval(cmdtext[pos]);
        if (modelid < 400 || modelid > 611)
            return SendClientMessage(playerid, 0xFF5555FF, "Invalid stock vehicle model ID (400-611).");

        new Float:x, Float:y, Float:z, Float:a;
        GetPlayerPos(playerid, x, y, z);
        GetPlayerFacingAngle(playerid, a);
        x += 4.0 * floatsin(-a, degrees);
        y += 4.0 * floatcos(-a, degrees);

        new vehicleid = CreateVehicle(modelid, x, y, z + 1.0, a, -1, -1, -1);
        if (vehicleid == INVALID_VEHICLE_ID)
            return SendClientMessage(playerid, 0xFF5555FF, "Failed to create stock vehicle.");

        if (gPlayerStockVeh[playerid] != INVALID_VEHICLE_ID)
            DestroyVehicle(gPlayerStockVeh[playerid]);

        gPlayerStockVeh[playerid] = vehicleid;
        PutPlayerInVehicle(playerid, vehicleid, 0);

        new msg[64];
        format(msg, sizeof msg, "Spawned stock vehicle model %d.", modelid);
        SendClientMessage(playerid, 0xFFFFFFFF, msg);
        return 1;
    }

    // /vehmodel [20001-30000] - spawn custom CVS vehicle
    if (strcmp(cmdtext, "/vehmodel", true, 9) == 0 && (cmdtext[9] == '\0' || cmdtext[9] == ' '))
    {
        new pos = 9;
        while (cmdtext[pos] == ' ') pos++;
        if (cmdtext[pos] == '\0')
            return SendClientMessage(playerid, 0xFFFFFFFF, "Usage: /vehmodel [custom model id 20001+, e.g. 20001]");

        new modelid = strval(cmdtext[pos]);
        if (modelid < 20001 || modelid > 30000)
            return SendClientMessage(playerid, 0xFF5555FF, "Invalid custom model ID (20001-30000). Use /veh for stock vehicles.");

        if (CVS_GetBase(modelid) == 0)
            return SendClientMessage(playerid, 0xFF5555FF, "Custom model not found.");

        new Float:x, Float:y, Float:z, Float:a;
        GetPlayerPos(playerid, x, y, z);
        GetPlayerFacingAngle(playerid, a);
        x += 4.0 * floatsin(-a, degrees);
        y += 4.0 * floatcos(-a, degrees);

        new vehicleid = CVS_CreateVehicle(modelid, x, y, z + 1.0, a, -1, -1, -1);
        if (vehicleid == INVALID_VEHICLE_ID)
            return SendClientMessage(playerid, 0xFF5555FF, "Failed to create custom vehicle.");

        if (gPlayerCustomVeh[playerid] != INVALID_VEHICLE_ID)
            CVS_DestroyVehicle(gPlayerCustomVeh[playerid]);

        gPlayerCustomVeh[playerid] = vehicleid;
        PutPlayerInVehicle(playerid, vehicleid, 0);

        new msg[64];
        format(msg, sizeof msg, "Spawned custom vehicle model %d.", modelid);
        SendClientMessage(playerid, 0xFFFFFFFF, msg);
        return 1;
    }

    return 0;
}
