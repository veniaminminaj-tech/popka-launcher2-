# Popka Launcher

Native C++20 Minecraft Java Edition version browser and profile manager for Windows 10/11.

## Features

- Fetches Mojang's official version manifest over HTTPS using WinHTTP.
- Browse releases, snapshots, old beta and old alpha versions.
- Search versions by ID.
- Save local Vanilla version profiles.
- Open the official Minecraft Launcher for authenticated game launching.
- Native Win32 GUI. No Python or third-party runtime required.

## Build with Visual Studio 2022

Install the **Desktop development with C++** workload and CMake.

```powershell
cmake -S . -B build
cmake --build build --config Release
```

Executable: `build/Release/PopkaLauncher.exe`.

## Build with MSVC Developer Command Prompt

```bat
cl /std:c++20 /EHsc /W4 /DUNICODE /D_UNICODE /DWIN32_LEAN_AND_MEAN /DNOMINMAX src\main.cpp /link winhttp.lib comctl32.lib shell32.lib /SUBSYSTEM:WINDOWS
```

## Launching Minecraft

Select a version, save its profile, and open the official launcher. Select the matching version there to install and play it. This initial C++ release browses and stores profiles; direct game installation, Fabric/Forge setup and launching the Java process are not implemented yet.

## Network behavior

The application requests version metadata from Mojang's public manifest endpoint. Microsoft authentication and game execution remain with the official launcher.
