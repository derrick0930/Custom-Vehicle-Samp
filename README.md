# Custom Vehicle Skin

Server-delivered custom vehicle models for SA-MP and **open.mp** servers.

## Table of contents

- [Preview](#preview)
- [Overview](#overview)
- [How it works](#how-it-works)
- [Repository structure](#repository-structure)
- [Requirements](#requirements)
- [Building](#building)
- [Installation](#installation)
- [Usage](#usage)
  - [Model folders and model.ini](#model-folders-and-modelini)
  - [Custom animations (IFP)](#custom-animations-ifp)
  - [Download progress overlay and login flow](#download-progress-overlay-and-login-flow)
- [API reference](#api-reference)
- [Limits and assumptions](#limits-and-assumptions)
- [Troubleshooting](#troubleshooting)
- [Reporting issues](#reporting-issues)
- [Acknowledgements](#acknowledgements)

## Preview

![Custom vehicles spawned in game](docs/preview-ifp.png)

![A custom vehicle next to a standard Infernus](docs/preview.png)

## Overview

| Component | Output | Purpose |
| --- | --- | --- |
| open.mp component (`server/omp_main.cpp`) | `dist/omp/cvs.dll` / `dist/omp/cvs.so` | Native open.mp server component (`components/`): registers models, serves them over HTTP, reads `network.port` / `network.bind` from `config.json`, auto-tracks vehicle positions/destruction and player disconnects, and handles GMX cleanly |
| SA-MP server plugin (`server/main.cpp`) | `dist/cvs.dll` / `dist/cvs.so` | Legacy SA-MP plugin (`plugins/`): registers and validates models (`.dff`, `.txd`, `.ifp`, `model.ini` folders), serves them over HTTP, coordinates `OnPlayerConnect` gating, and tracks download completion |
| Client plugin (`client/`) | `vehskin.asi` | Waits for `OnPlayerConnect`, renders a modern ImGui-style download table overlay, caches models, applies custom models/wheels/mudguards/lights, and swaps custom `.ifp` animations |
| Gamemode include (`example/`) | `cvs.inc` | Pawn API (compatible with both `<a_samp>` and `<open.mp>`) used to gate `OnPlayerConnect` before login, create/track custom vehicles, and fire `OnPlayerCVSDownloadFinish` |

Key features:

- Custom vehicle appearance with the handling and physics of a standard base vehicle (model IDs 400 to 611).
- Built-in HTTP file server that shares the same port number as the game server, so no extra port is needed.
- Download-once caching on the client, keyed by server address and port, with fast metadata verification (`.meta`) so returning players skip the download screen and go straight to login.
- Modern client-side download table overlay (Direct3D9 + GDI+): clean dark rounded card with `TYPE`, `FILE`, `PROGRESS` (`0%`–`100%`), speed (`KB/s`), and overall progress bar — no intrusive `DIALOG_STYLE_TABLIST_HEADERS` dialog.
- Built-in **Custom Models** panel (`F3` hotkey directly in `vehskin.asi` for all SA-MP versions): unlocks a free mouse cursor, supports mouse wheel / `Up`/`Down` scrolling, top-right `X` close button, and displays every registered custom model ID, file name, base ID, total size, and `READY`/`MISSING` status.
- `OnPlayerConnect` synchronization: the download overlay appears only after `OnPlayerConnect` fires (not during the SA-MP loading screen), and server login/account systems can wait for `OnPlayerCVSDownloadFinish`.
- Per-vehicle application, so custom and standard vehicles can coexist freely.
- Custom animations: an optional `.ifp` file per model (GTA: SA `ANP3` format) replaces the rider animations of custom motorbikes.
- Model folders: each model can live in its own `models/<id>/` folder described by a `model.ini` file, loaded in one call with `CVS_LoadModels`.
- Per-model tuning in `model.ini`: headlight, taillight, and wheel/mudguard position offsets.
- Pure Pawn API with a single include file, plus a ready-to-run example gamemode.

## How it works

1. The gamemode registers each custom model, either with `CVS_AddModel` (custom ID, base vehicle ID and a pair of files in the server `models/` folder) or in bulk with `CVS_LoadModels`, which reads `models/<id>/model.ini` folders. An optional `.ifp` animation file is attached with `CVS_SetModelAnim` or the `IFP` key of `model.ini`.
2. `CVS_Start` starts the HTTP file server on the game server's TCP port. The server exposes `/connect`, `/manifest`, `/vehicles`, `/files/<name>`, and `/progress`.
3. When a player joins, `OnPlayerConnect` calls `CVS_StartPlayerDownload(playerid)` at the very top (before login/account systems). `vehskin.asi` polls `/connect` so nothing appears during the SA-MP loading screen; as soon as `OnPlayerConnect` signals ready, the client fetches `/manifest`, displays the modern download table overlay, downloads any missing or changed files (`.dff`, `.txd`, `.ifp`), and notifies `/progress` when done so `OnPlayerCVSDownloadFinish(playerid)` runs the login flow.
4. Vehicles created with `CVS_CreateVehicle` are spawned using the base vehicle ID. The plugin keeps track of their custom model and position, and the client swaps in the custom model for those vehicles only. If the model has an `.ifp`, the client also swaps in the custom rider animations while the player is on, or next to, that vehicle.

## Repository structure

```
CustomVehicle/
|-- client/
|   |-- main.cpp            Client plugin source (vehskin.asi)
|   `-- build.ps1           Legacy build script
|-- server/
|   |-- cvs_core.hpp        Shared server core (HTTP file server, models, AMX natives)
|   |-- main.cpp            SA-MP server plugin entry point (cvs.dll / cvs.so)
|   |-- omp_main.cpp        Native open.mp component entry point (components/cvs.dll / cvs.so)
|   |-- plugin.def          MSVC export table for SA-MP plugin
|   `-- sdk/                SA-MP plugin SDK headers and sources
|-- example/
|   |-- cvs.inc             Pawn include (supports both <a_samp> and <open.mp>)
|   |-- example.pwn         Example gamemode for SA-MP (zcmd)
|   `-- example_omp.pwn     Example gamemode for open.mp (<open.mp>)
|-- docs/                   Images used by this README
|-- models/                 Place your .dff, .txd and .ifp files here (ignored by Git)
|-- dist/                   Build output (ignored by Git)
|-- CMakeLists.txt          CMake build for open.mp component, SA-MP plugin & client ASI
|-- build-omp-windows.ps1   Builds open.mp component (and optional SA-MP/client) on Windows (MSVC)
|-- build-omp-linux.sh      Builds open.mp component on Linux (CMake, 32-bit)
|-- build-windows.sh        Builds SA-MP cvs.dll and vehskin.asi into dist/ (clang, Windows)
|-- build-linux.sh          Builds SA-MP cvs.so into dist/ (Zig, Linux)
|-- .gitattributes
|-- .gitignore
`-- README.md
```

## Requirements

### Build tools (Windows)

These are needed for `build-windows.sh`, which builds `cvs.dll` and `vehskin.asi`.

| Requirement | Notes |
| --- | --- |
| Windows 10 or later | Required to build the Windows plugins and to run the client |
| Git for Windows | Provides `git` and Git Bash, which runs `build-windows.sh` (an MSYS2 shell also works) |
| Clang (`clang++`) or MinGW-w64 `g++` | Must target 32-bit `i686-w64-windows-gnu` / `i686-w64-mingw32`. Both SA-MP and GTA: San Andreas are 32-bit, so a 64-bit target will not work |
| MinGW-w64 runtime for i686 | Headers, import libraries (`winhttp`, `d3d9`, `gdi32`, `gdiplus`, `ws2_32`) and static `winpthread` |
| SA-MP server package | Supplies `pawno` (the Pawn compiler) for the example gamemode |
| `zcmd.inc` | Only needed to compile `example/example.pwn` |

Confirm that the compiler is available:

```powershell
clang++ --version
```

### Build tools (Linux / cross-compile)

These are needed for `build-linux.sh` (or compiling `cvs.so` from Windows with Zig). The client plugin (`vehskin.asi`) is Windows only.

| Requirement | Notes |
| --- | --- |
| Linux (x86-64 or x86) or Windows | The 32-bit ELF target is cross-compiled by Zig, so no 32-bit system libraries are needed |
| Zig | Version 0.11 or newer, from <https://ziglang.org/download/>. `zig` must be in `PATH`. Zig bundles its own clang, libc headers and libc++, so no separate `gcc`, `clang` or `multilib` packages are required |
| Bash | Runs `build-linux.sh` |

Confirm that Zig is available:

```sh
zig version
```

### Runtime

| Side | Requirement |
| --- | --- |
| Server | **open.mp server** (native component `components/cvs.dll` or `components/cvs.so`, or legacy plugin via `pawn.legacy_plugins`), or **SA-MP server** (all versions) for Windows (`cvs.dll`) / Linux (`cvs.so`) |
| Client | SA-MP / open.mp launcher with GTA: San Andreas 1.0 (US) and an ASI loader, such as Ultimate ASI Loader |
| Network | The game server port must be open for both UDP (game traffic) and TCP (model downloads) |

## Building

| Script | Platform | Compiler | Output |
| --- | --- | --- | --- |
| `build-omp-windows.ps1` | Windows (PowerShell) | CMake + MSVC (Win32) | `dist/omp/cvs.dll` (native open.mp component), plus optional `dist/cvs.dll` & `dist/vehskin.asi` |
| `build-omp-linux.sh` | Linux | CMake + 32-bit GCC/Clang (`-m32`) | `dist/omp/cvs.so` (native open.mp component), plus optional `dist/cvs.so` |
| `build-windows.sh` | Windows (Git Bash or MSYS2) | `clang++` | `dist/cvs.dll`, `dist/vehskin.asi` |
| `build-linux.sh` | Linux (or Windows with Zig) | `zig c++` | `dist/cvs.so` |

### open.mp server component (CMake)

On **Windows** (requires Visual Studio C++ build tools + CMake; MSVC is required so the C++ ABI matches `omp-server.exe`):

```powershell
# Build native open.mp component (dist/omp/cvs.dll)
.\build-omp-windows.ps1 -Target omp

# Or build open.mp component + legacy SA-MP plugin + client ASI together
.\build-omp-windows.ps1 -Target all
```

On **Linux** (requires CMake and a 32-bit C++17 toolchain such as `g++-multilib`):

```sh
./build-omp-linux.sh omp
```

CMake automatically fetches `open.mp-sdk` via `FetchContent` if it is not already present in `server/omp-sdk/` (or you can pass `-OmpSdkDir <path>` / `OMP_SDK_DIR=<path>`).

### Windows

`build-windows.sh` compiles the server plugin and the client plugin in one go.

1. Install the build tools listed under [Build tools (Windows)](#build-tools-windows), including Git for Windows.
2. Open **Git Bash** and download the project:

   ```sh
   git clone https://github.com/derrick0930/Costum-Vehicle-Samp.git
   cd Costum-Vehicle-Samp
   ```

   If you downloaded a ZIP instead, extract it and run `cd` into the extracted folder (for example `cd CustomVehicle`).

3. Check that the compiler is found:

   ```sh
   clang++ --version
   ```

4. Run the build script:

   ```sh
   ./build-windows.sh
   ```

   If the script is not executable on your system, run `bash build-windows.sh` instead. From PowerShell, use `bash .\build-windows.sh`. Note that `vehskin.asi` links `-lwinhttp -ld3d9 -lgdi32 -lgdiplus`.

5. Collect the results from the `dist/` folder:

   | File | Goes to |
   | --- | --- |
   | `dist/cvs.dll` | The `plugins/` folder of your SA-MP server |
   | `dist/vehskin.asi` | The GTA: San Andreas folder on each player's PC |

| Command | Action |
| --- | --- |
| `./build-windows.sh` | Builds the server plugin and the client plugin |
| `./build-windows.sh server` | Builds only `dist/cvs.dll` |
| `./build-windows.sh client` | Builds only `dist/vehskin.asi` |
| `./build-windows.sh clean` | Removes `cvs.dll` and `vehskin.asi` from `dist/` |

The script stops at the first error. To use a different compiler, set `CXX`, for example `CXX=/c/llvm/bin/clang++ ./build-windows.sh`.

### Linux

`build-linux.sh` builds the 32-bit SA-MP server plugin with Zig.

1. Install Zig as described under [Build tools (Linux)](#build-tools-linux--cross-compile) and check it with `zig version`.
2. From the project folder, run:

   ```sh
   ./build-linux.sh
   ```

   If the script is not executable, run `bash build-linux.sh` instead.

3. Copy `dist/cvs.so` to the `plugins/` folder of your SA-MP Linux server.

| Command | Action |
| --- | --- |
| `./build-linux.sh` | Builds `dist/cvs.so` (same as `./build-linux.sh build`) |
| `./build-linux.sh clean` | Removes `dist/cvs.so` |

The script stops at the first error. It reads two optional environment variables:

| Variable | Default | Purpose |
| --- | --- | --- |
| `ZIG` | `zig` | Path to the Zig executable, for example `ZIG=/opt/zig/zig ./build-linux.sh` |
| `TARGET` | `x86-linux-gnu.2.17` | Zig target triple. The `.2.17` suffix sets the minimum glibc version, so the plugin also loads on older distributions. Raise or lower it if your server needs a different glibc |

To verify the result:

```sh
file dist/cvs.so                      # should say: ELF 32-bit LSB shared object, Intel 80386
readelf -d dist/cvs.so | grep NEEDED  # should not list libstdc++.so.6
```

## Installation

### open.mp Server (Recommended — Native Component)

1. Copy `dist/omp/cvs.dll` (Windows) or `dist/omp/cvs.so` (Linux) into your open.mp server's `components/` folder. Components load automatically — no `pawn.legacy_plugins` entry is needed.
2. Copy `example/cvs.inc` to your Pawn include directory (e.g. `qawno/include/`).
3. Include `<open.mp>` and `"cvs"` in your gamemode (see `example/example_omp.pwn`). `CVS_Start()` automatically reads `network.port` and `network.bind` from `config.json`.
4. Create a `models/` folder in the server root (next to `omp-server.exe` / `omp-server`) and place your `.dff`, `.txd` and optional `.ifp` files in it, either directly or in `models/<id>/` sub-folders.
5. Open the game port (`network.port`) for both UDP and TCP in your firewall.

> **Alternative (Legacy Plugin Mode):** You can also load the SA-MP build (`dist/cvs.dll` or `dist/cvs.so`) in open.mp by placing it in `plugins/` and adding `"cvs"` to `pawn.legacy_plugins` in `config.json`. However, the native component in `components/` is recommended because it integrates directly with open.mp's vehicle pool, player lifecycle, `config.json`, and GMX reset.

### SA-MP Server

1. Copy `dist/cvs.dll` to the `plugins/` folder of your SA-MP server.
2. Add the plugin to `server.cfg`:

   ```
   plugins cvs
   ```

3. Copy `example/cvs.inc` to `pawno/include/`.
4. Create a `models/` folder in the server root (next to `samp-server.exe`) and place your `.dff`, `.txd` and optional `.ifp` files in it, either directly or in `models/<id>/` sub-folders (see [Model folders and model.ini](#model-folders-and-modelini)).
5. Open the game port for TCP as well as UDP in your firewall.

### Linux server (beta)

A `.so` build of the server plugin is released for SA-MP Linux servers. It is still in **beta**. If you find an error, please [open an issue](https://github.com/derrick0930/Costum-Vehicle-Samp/issues) (see [Reporting issues](#reporting-issues)).

1. Download `cvs.so` from the [Releases](https://github.com/derrick0930/Costum-Vehicle-Samp/releases) page, or build it yourself with `./build-linux.sh` (see [Building](#building)), and copy it to the `plugins/` folder of your server.
2. Add the plugin to `server.cfg`:

   ```
   plugins cvs.so
   ```

3. Follow steps 3 to 5 of the [Server](#server) section. The `models/` folder goes in the server root (note that Linux file names are case-sensitive), and players still use `vehskin.asi`.

### Client

1. Copy `dist/vehskin.asi` to the GTA: San Andreas installation folder, next to `gta_sa.exe`.
2. Make sure an ASI loader is installed.
3. Connect through the SA-MP launcher. The client reads the server address and port from the launcher arguments, so connecting through unusual methods that skip them is not supported.

Cached files (`.dff`, `.txd` and `.ifp`) are stored in `Documents\GTA San Andreas User Files\SAMP\cvs_cache\`, in one sub-folder per server address and port. A file is downloaded again only when its size or checksum differs from the server's.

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

The file names passed to `CVS_AddModel` are resolved inside the server `models/` folder. The `.dff`, `.txd` and `.ifp` names must be plain file names (no paths) and must differ from each other. Files are looked up by name when a client downloads them, so every file name must be unique across all models: two models cannot both use a file called `model.dff`.

### Model folders and model.ini

Instead of one `CVS_AddModel` call per model, put each model in its own folder named after its custom ID and call `CVS_LoadModels()` once, before `CVS_Start`:

```
models/
|-- 20001/
|   |-- model.ini
|   |-- huracan.dff
|   `-- huracan.txd
`-- 20003/
    |-- model.ini
    |-- chopper.dff
    |-- chopper.txd
    `-- chopper.ifp
```

`model.ini`:

```ini
[Model]
Name=Chopper
VisualBase=463
DFF=chopper.dff
TXD=chopper.txd
IFP=chopper.ifp

[Lighting]
HeadlightOffsetX=0.0
HeadlightOffsetY=0.0
HeadlightOffsetZ=0.0
TaillightOffsetX=0.0
TaillightOffsetY=0.0
TaillightOffsetZ=0.0

[Offsets]
FrontWheelOffsetY=0.0
FrontWheelOffsetZ=0.0
RearWheelOffsetY=0.0
RearWheelOffsetZ=0.0
```

| Key | Meaning |
| --- | --- |
| `Name` | Display name of the model (informational) |
| `VisualBase` (or `Base`) | Base vehicle ID, 400 to 611. The vehicle keeps this vehicle's handling and physics |
| `DFF`, `TXD` | Model and texture file names, in the same folder |
| `IFP` | Optional animation file in the same folder. If it is missing or unreadable, the model loads without it |
| `HeadlightOffset*`, `TaillightOffset*` | Added to the headlight and taillight positions of the base vehicle |
| `FrontWheelOffsetY/Z`, `RearWheelOffsetY/Z` | Added to the front wheel (and `mudguard` on bikes) and rear wheel positions of the base vehicle |

Lines starting with `#` or `;` are comments and every offset defaults to `0.0`. The folder name is the custom ID (20001 to 30000). A folder is skipped, and a message is written to the server log, when `model.ini` is missing, the base or file names are invalid, or the `.dff` or `.txd` is not found. A model that was already registered with `CVS_AddModel` is not replaced. `CVS_LoadModels` returns the number of models loaded.

### Custom animations (IFP)

A model can ship a custom `.ifp` animation file. Attach it in `model.ini` with the `IFP` key, or in Pawn after registering the model:

```pawn
CVS_AddModel(20003, 463, "chopper.dff", "chopper.txd");
CVS_SetModelAnim(20003, "chopper.ifp");
```

Requirements and behaviour:

- The file must be a GTA: San Andreas `ANP3` animation file placed in the server `models/` folder (or the model's folder). Files in another format are ignored and a message is written to the client log.
- Animations are matched by name against the originals, so the `.ifp` should contain animations with the same names as the standard bike animations it replaces.
- The custom animations replace the rider animations of the bike groups (`bike*` and `choppa`) via `CAnimBlendStaticAssociation::Init`, preserving the original sequence arrays when restored. They are active while the player is on a custom vehicle that has an `.ifp`, or standing within about 4 metres of one (for mounting/dismounting), and the default animations are restored afterwards.
- The `.ifp` is downloaded and cached like the `.dff` and `.txd`.

### Download progress overlay and login flow

When a player connects, the client renders a modern ImGui-style download table overlay directly in-game (showing `TYPE`, `FILE`, `PROGRESS` `0%`–`100%`, download speed in `KB/s`, and an overall progress bar). `DIALOG_STYLE_TABLIST_HEADERS` is no longer shown.

To ensure the overlay only appears on `OnPlayerConnect` (not during the SA-MP loading screen) and that model downloads finish before your login/account system runs:

```pawn
public OnPlayerConnect(playerid)
{
    if (IsPlayerNPC(playerid)) return 1;

    // Gate login/server systems until model download or cache check finishes
    CVS_StartPlayerDownload(playerid);
    TogglePlayerSpectating(playerid, true);
    return 1;
}

public OnPlayerDisconnect(playerid, reason)
{
    CVS_ClearPlayerDownload(playerid);
    return 1;
}

forward OnPlayerCVSDownloadFinish(playerid);
public OnPlayerCVSDownloadFinish(playerid)
{
    // Start your account check / login dialog here
    return 1;
}
```

`CVS_StartPlayerDownload(playerid)` records the player's initial connection name (so `CVS_ClearPlayerDownload(playerid)` still cleans it up properly even if your login system renames the player to a roleplay character name). If all models are already cached on the client, the download table is skipped and `OnPlayerCVSDownloadFinish(playerid)` fires immediately.

Players can press **`F3`** at any time in-game (handled directly by `vehskin.asi` across all SA-MP versions, no Pawn script required) to toggle the interactive **Custom Models** panel showing each model's ID, file name, base ID, size, and `READY` status. While open, the cursor is unlocked so you can scroll with the mouse wheel (or `Up`/`Down`) and close via the top-right **`X`** button or by pressing **`F3`** again.

### Example gamemode

`example/example.pwn` registers sample models, loads any `models/<id>/model.ini` folders, integrates `CVS_StartPlayerDownload` / `CVS_ClearPlayerDownload` / `OnPlayerCVSDownloadFinish`, and provides test commands:

| Command / Key | Result |
| --- | --- |
| `/vehmodel 411` | Spawns a standard Infernus with its original model |
| `/vehmodel 20001` | Spawns the custom model 20001, using Infernus (411) as its base |
| `F3` | Opens or closes the interactive Custom Models panel |

Compile it with `pawno` after placing `zcmd.inc` and `cvs.inc` in `pawno/include/`.

## API reference

| Function | Description |
| --- | --- |
| `CVS_AddModel(customid, baseid, const dff[], const txd[])` | Registers a custom model. Returns 1 on success and 0 on failure. Call before `CVS_Start` |
| `CVS_SetModelAnim(customid, const ifp[])` | Attaches an `.ifp` animation file from `models/` to a registered model. Returns 1 on success and 0 on failure |
| `CVS_LoadModels()` | Registers every `models/<id>/model.ini` folder. Returns the number of models loaded. Call before `CVS_Start` |
| `CVS_Start()` | Starts the HTTP file server on the game port and the position/completion sync timer |
| `CVS_StartPlayerDownload(playerid)` | Signals the client to begin checking/downloading models on `OnPlayerConnect` (call at the top of `OnPlayerConnect` before login) |
| `CVS_ClearPlayerDownload(playerid)` | Clears the player's download/connection state on `OnPlayerDisconnect` |
| `CVS_ShowModelsPanel(playerid)` | Toggles the client-side Custom Models overlay panel for a player (also available via `F3` directly in `vehskin.asi`) |
| `CVS_GetDownloadDialog(const playerName[], caption[], capLen, body[], bodyLen)` | Polls a player's download state (`0` = idle, `1` = downloading, `2` = just finished). Called by `cvs.inc` |
| `CVS_ModelCount()` | Returns the number of registered models |
| `CVS_GetBase(customid)` | Returns the base vehicle ID of a custom model, or 0 if it is not registered |
| `CVS_CreateVehicle(customid, x, y, z, angle, color1, color2, respawn_delay)` | Creates a vehicle with the custom model. Returns `INVALID_VEHICLE_ID` on failure |
| `CVS_DestroyVehicle(vehicleid)` | Destroys a vehicle and clears its custom model |
| `CVS_GetVehicleModel(vehicleid)` | Returns the custom model ID of a vehicle, or 0 for a standard vehicle |

| Callback | Description |
| --- | --- |
| `OnPlayerCVSDownloadFinish(playerid)` | Called when a player's model download or cache verification has finished |

Lower-level natives (`CVS_Init`, `CVS_SetVehicle`, `CVS_UpdateVehicle`, `CVS_ClearVehicle`, `CVS_BeginDownload`, `CVS_EndDownload`, `CVS_ToggleModelsPanel`) are used internally by `cvs.inc` and rarely need to be called directly.

## Limits and assumptions

| Item | Value |
| --- | --- |
| Custom model ID range | 20001 to 30000 |
| Base vehicle ID range | 400 to 611 |
| Vehicle ID range handled by the plugin | 1 to 2000 |
| Animation file format | GTA: San Andreas `ANP3` `.ifp` (rider animations of bikes) |
| File names | Plain names without paths, unique across all models |
| Supported platform | Server: Windows and Linux (beta). Client: Windows |
| Supported SA-MP version | All SA-MP versions |

A registration is rejected, and a message is written to the server log, when the ID or base is out of range, when an ID is already registered, or when the `.dff` or `.txd` is missing from `models/`. Custom vehicles keep the handling and physics of their base vehicle: only the appearance changes.

## Troubleshooting

| Symptom | Likely cause and fix |
| --- | --- |
| Custom vehicle appears as the base model | The client plugin is not loaded. Check that `vehskin.asi` is in the GTA folder and that an ASI loader is installed |
| Download overlay appears during the loading screen, or login dialog never appears | Ensure `CVS_StartPlayerDownload(playerid)` is called at the top of `OnPlayerConnect`, `CVS_ClearPlayerDownload(playerid)` is called in `OnPlayerDisconnect`, and your login query starts in `OnPlayerCVSDownloadFinish(playerid)` |
| `Model ... skipped, file not found in models/` in the server log | The `.dff` or `.txd` is missing, or the folder is not next to the server executable |
| Custom animations do not play | The `.ifp` is not in `ANP3` format, or its animation names do not match the standard bike animations. Check `vehskin.log` for `ifp ... invalid or not ANP3` |
| `Anim ... skipped, file not found in models/` in the server log | The `.ifp` passed to `CVS_SetModelAnim` is missing from `models/` |
| `Model ... skipped, file not found in models/<id>` in the server log | The `.dff` or `.txd` named in `model.ini` is not in that model's folder (check exact casing on Linux) |
| `CVS_LoadModels` returns 0 | Folders must be named with the custom ID (20001 to 30000) and contain a valid `model.ini` |
| Wrong file shown for a model | Two models use the same file name. Give every `.dff`, `.txd` and `.ifp` a unique name |
| Models never download | TCP is blocked on the game port. Open the port for TCP in the firewall and any hosting panel |
| Linker error about `winhttp`, `gdiplus`, or `pthread` | Wrong toolchain or missing runtime. Use an i686 target with the MinGW-w64 runtime (`-lwinhttp -ld3d9 -lgdi32 -lgdiplus`), as described under Building |
| `$'\r': command not found` when running `build-windows.sh` or `build-linux.sh` | Git converted the line endings to CRLF. Run `dos2unix build-windows.sh build-linux.sh`, or re-clone after running `git config --global core.autocrlf false`. The included `.gitattributes` prevents this for new clones |
| `error: 'zig' not found in PATH` when running `build-linux.sh` | Zig is not installed or not in `PATH`. Install it from <https://ziglang.org/download/>, or point the script at it with `ZIG=/path/to/zig ./build-linux.sh` |
| `cvs.so` fails to load with a `GLIBC_x.y not found` error | The plugin was linked against a newer glibc than the server has. Lower the minimum with `TARGET=x86-linux-gnu.2.17 ./build-linux.sh` (or an older version) and rebuild |
| `cvs.so` fails to load with `wrong ELF class` or `cannot open shared object file` | The plugin is not 32-bit, or the path in `server.cfg` is wrong. Check it with `file dist/cvs.so` and make sure `plugins cvs.so` matches the file name |
| Plugin fails to load on the server | The server and the DLL must both be 32-bit. Check that `plugins cvs` is present in `server.cfg` and that the plugin was built with `--kill-at` |

The client writes a diagnostic log to `Documents\GTA San Andreas User Files\SAMP\cvs_cache\vehskin.log`. Include it when reporting a problem.

## Reporting issues

If you hit an error, please open an issue at <https://github.com/derrick0930/Costum-Vehicle-Samp/issues> and include:

- What you were doing (building, installing the server, connecting as a client) and what you expected to happen.
- The full error output, copied as text rather than described.
- For build errors: the exact command you ran and the output of `clang++ --version` (Windows) or `zig version` (Linux).
- For runtime errors: the relevant lines of the server log and the client log (`vehskin.log`, see above).
- Your SA-MP version and your operating system.

## Acknowledgements

The `server/sdk/` folder contains the SA-MP plugin SDK, copyright SA-MP Team, and the Pawn abstract machine headers it depends on. These files remain under their original terms.
