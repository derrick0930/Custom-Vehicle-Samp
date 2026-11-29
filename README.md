# Custom Vehicle Skin

Server-delivered custom vehicle models for SA-MP 0.3.7.

Custom Vehicle Skin lets a SA-MP server replace the appearance of a vehicle with a custom `.dff` / `.txd` model, while the vehicle keeps the handling and physics of a standard GTA: San Andreas base vehicle. Models are served by the server itself, downloaded once by each player and cached locally.

## Table of contents

- [Overview](#overview)
- [How it works](#how-it-works)
- [Repository structure](#repository-structure)
- [Requirements](#requirements)
- [Building](#building)
- [Installation](#installation)
- [Usage](#usage)
- [API reference](#api-reference)
- [Limits and assumptions](#limits-and-assumptions)
- [Troubleshooting](#troubleshooting)
- [Acknowledgements](#acknowledgements)

## Overview

| Component | Output | Purpose |
| --- | --- | --- |
| Server plugin (`server/`) | `cvs.dll` | Registers models, validates them and serves them to clients over HTTP |
| Client plugin (`client/`) | `vehskin.asi` | Downloads and caches models, then applies them to vehicles in game |
| Gamemode include (`gamemode/`) | `cvs.inc` | Pawn API used to create and track custom vehicles |

Key features:

- Custom vehicle appearance with the handling and physics of a standard base vehicle (model IDs 400 to 611).
- Built-in HTTP file server that shares the same port number as the game server, so no extra port is needed.
- Download-once caching on the client, keyed by server address and port.
- Per-vehicle application, so custom and standard vehicles can coexist freely.
- Pure Pawn API with a single include file, plus a ready-to-run example gamemode.

## How it works

1. The gamemode registers each custom model with `CVS_AddModel`, mapping a custom ID to a base vehicle ID and a pair of files in the server `models/` folder.
2. `CVS_Start` starts the HTTP file server on the game server's port. The server exposes a manifest at `/manifest` and the model files.
3. When a player connects, `vehskin.asi` reads the server address and port from the SA-MP launch arguments (`-h` and `-p`), fetches the manifest and downloads only the files missing from its cache.
4. Vehicles created with `CVS_CreateVehicle` are spawned using the base vehicle ID. The plugin keeps track of their custom model and position, and the client swaps in the custom model for those vehicles only.

## Repository structure

```
CustomVehicle/
|-- client/
|   |-- main.cpp          Client plugin source (vehskin.asi)
|   `-- build.ps1         Legacy build script (see the note under Building)
|-- server/
|   |-- main.cpp          Server plugin source (cvs.dll)
|   |-- plugin.def        Export definitions for the SA-MP plugin interface
|   `-- sdk/              SA-MP plugin SDK headers and sources
|-- gamemode/
|   |-- cvs.inc           Pawn include (copy to pawno/include)
|   `-- example.pwn       Example gamemode with the /vehmodel command
|-- models/               Place your .dff and .txd files here (ignored by Git)
|-- dist/                 Build output (ignored by Git)
|-- .gitignore
`-- README.md
```

## Requirements

### Build tools

| Requirement | Notes |
| --- | --- |
| Windows 10 or later | Required to run the resulting plugins |
| [MSYS2](https://www.msys2.org/) | Provides the MinGW-w64 toolchain |
| MinGW-w64 i686 toolchain | 32-bit target with POSIX threads, GCC supporting C++17. Both SA-MP and GTA: San Andreas are 32-bit, so a 64-bit compiler will not work |
| SA-MP server package | Supplies `pawno` (the Pawn compiler) for the example gamemode |
| `zcmd.inc` | Only needed to compile `gamemode/example.pwn` |

Install the toolchain from the **MSYS2 MINGW32** shell:

```sh
pacman -Syu
pacman -S --needed mingw-w64-i686-toolchain
```

Confirm that the compiler is available:

```sh
g++ --version
```

### Runtime

| Side | Requirement |
| --- | --- |
| Server | SA-MP server 0.3.7 for Windows |
| Client | SA-MP 0.3.7 with GTA: San Andreas 1.0 (US) and an ASI loader, such as Ultimate ASI Loader |
| Network | The game server port must be open for both UDP (game traffic) and TCP (model downloads) |

## Building

All commands are run from the **MSYS2 MINGW32** shell, starting in the repository root. The `dist/` folder receives the output.

```sh
mkdir -p dist
```

### Client plugin (`vehskin.asi`)

```sh
cd client
g++ -shared -std=c++17 -O2 -static -static-libgcc -static-libstdc++ \
    -fno-exceptions -fno-rtti -fno-threadsafe-statics \
    main.cpp \
    -lwinhttp -luser32 -lgdi32 -lcomctl32 \
    -o ../dist/vehskin.asi
cd ..
```

### Server plugin (`cvs.dll`)

```sh
cd server
g++ -shared -std=c++17 -O2 -static -static-libgcc -static-libstdc++ \
    main.cpp sdk/amxplugin.cpp sdk/amxplugin2.cpp plugin.def \
    -I . \
    -lws2_32 \
    -o ../dist/cvs.dll
cd ..
```

The linker may print `resolving _Load by linking to _Load@4` style warnings. They are expected and harmless: `plugin.def` is what exports the plugin functions under their undecorated names.

### Cross-compiling on Linux

Install `g++-mingw-w64-i686-posix`, then use `i686-w64-mingw32-g++-posix` in place of `g++` in the commands above. The POSIX thread variant is required because the plugins use `std::thread` and `std::mutex`.

### Note on `client/build.ps1`

The PowerShell script in `client/` is kept unchanged from the original project. It targets a different toolchain and a different library set, so use the commands above for a verified build.

## Installation

### Server

1. Copy `dist/cvs.dll` to the `plugins/` folder of your SA-MP server.
2. Add the plugin to `server.cfg`:

   ```
   plugins cvs
   ```

3. Copy `gamemode/cvs.inc` to `pawno/include/`.
4. Create a `models/` folder in the server root (next to `samp-server.exe`) and place your `.dff` and `.txd` files in it.
5. Open the game port for TCP as well as UDP in your firewall.

### Client

1. Copy `dist/vehskin.asi` to the GTA: San Andreas installation folder, next to `gta_sa.exe`.
2. Make sure an ASI loader is installed.
3. Connect through the SA-MP launcher. The client reads the server address and port from the launcher arguments, so connecting through unusual methods that skip them is not supported.

Cached models are stored in `Documents\GTA San Andreas User Files\SAMP\cvs_cache\`, in one sub-folder per server address and port.

## Usage

Register models and start the file server in `OnGameModeInit`, then create vehicles with `CVS_CreateVehicle`:

```pawn
#include <a_samp>
#include "cvs"

public OnGameModeInit()
{
    CVS_AddModel(20001, 411, "infernus_red.dff", "infernus_red.txd");
    CVS_AddModel(20002, 451, "turismo_gold.dff", "turismo_gold.txd");
    CVS_Start();
    return 1;
}
```

Create and remove vehicles:

```pawn
new vehicleid = CVS_CreateVehicle(20001, x, y, z, angle);
CVS_DestroyVehicle(vehicleid);
```

The file names passed to `CVS_AddModel` are resolved inside the server `models/` folder. The `.dff` and `.txd` names must be plain file names (no paths) and must differ from each other.

### Example gamemode

`gamemode/example.pwn` registers two sample models and provides a test command:

| Command | Result |
| --- | --- |
| `/vehmodel 411` | Spawns a standard Infernus with its original model |
| `/vehmodel 20001` | Spawns the custom model 20001, using Infernus (411) as its base |

Compile it with `pawno` after placing `zcmd.inc` and `cvs.inc` in `pawno/include/`.

## API reference

| Function | Description |
| --- | --- |
| `CVS_AddModel(customid, baseid, const dff[], const txd[])` | Registers a custom model. Returns 1 on success and 0 on failure. Call before `CVS_Start` |
| `CVS_Start()` | Starts the HTTP file server on the game port and the position sync timer |
| `CVS_ModelCount()` | Returns the number of registered models |
| `CVS_GetBase(customid)` | Returns the base vehicle ID of a custom model, or 0 if it is not registered |
| `CVS_CreateVehicle(customid, x, y, z, angle, color1, color2, respawn_delay)` | Creates a vehicle with the custom model. Returns `INVALID_VEHICLE_ID` on failure |
| `CVS_DestroyVehicle(vehicleid)` | Destroys a vehicle and clears its custom model |
| `CVS_GetVehicleModel(vehicleid)` | Returns the custom model ID of a vehicle, or 0 for a standard vehicle |

Lower-level natives (`CVS_Init`, `CVS_SetVehicle`, `CVS_UpdateVehicle`, `CVS_ClearVehicle`) are used internally by the include and rarely need to be called directly.

## Limits and assumptions

| Item | Value |
| --- | --- |
| Custom model ID range | 20001 to 30000 |
| Base vehicle ID range | 400 to 611 |
| Vehicle ID range handled by the plugin | 1 to 2000 |
| Supported platform | Windows only (server and client) |
| Supported SA-MP version | 0.3.7 (not open.mp) |

A registration is rejected, and a message is written to the server log, when the ID or base is out of range, when an ID is already registered, or when either file is missing from `models/`. Custom vehicles keep the handling and physics of their base vehicle: only the appearance changes.

## Troubleshooting

| Symptom | Likely cause and fix |
| --- | --- |
| Custom vehicle appears as the base model | The client plugin is not loaded. Check that `vehskin.asi` is in the GTA folder and that an ASI loader is installed |
| `Model ... skipped, file not found in models/` in the server log | The `.dff` or `.txd` is missing, or the folder is not next to the server executable |
| Models never download | TCP is blocked on the game port. Open the port for TCP in the firewall and any hosting panel |
| Linker error about `winhttp` or `pthread` | Wrong toolchain. Use the i686 MinGW-w64 build with POSIX threads, as described under Building |
| Plugin fails to load on the server | The server and the DLL must both be 32-bit. Check that `plugins cvs` is present in `server.cfg` |

The client writes a diagnostic log to `Documents\GTA San Andreas User Files\SAMP\cvs_cache\vehskin.log`. Include it when reporting a problem.

## Acknowledgements

The `server/sdk/` folder contains the SA-MP plugin SDK, copyright SA-MP Team, and the Pawn abstract machine headers it depends on. These files remain under their original terms.
#   C o s t u m - V e h i c l e - S a m p  
 