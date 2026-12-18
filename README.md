# Popka Launcher

A lightweight Minecraft Java Edition version browser and profile manager.

## Features

- Reads the official Mojang version manifest.
- Browse releases, snapshots, old beta and old alpha versions.
- Search versions by ID.
- Save local version profiles.
- Opens the installed official Minecraft Launcher for authenticated game launching.
- Stores settings in `%APPDATA%/PopkaLauncher` on Windows.

## Run

Requires Python 3.11 or newer. Tkinter is included with most standard Python installations.

```bash
python launcher.py
```

No third-party Python packages are required.

## Launching Minecraft

This project manages version selection and local profiles. Actual game authentication and installation are handled by the official Minecraft Launcher. Select a version in Popka, save its profile, open the official launcher, and select that version there.

## Security and downloads

The app retrieves version metadata only from Mojang's public manifest endpoint. It does not collect Microsoft passwords, copy session tokens, install background services, or run hidden processes.

## Roadmap

- Java runtime detection.
- Loader profile metadata for Fabric and Forge.
- Per-profile game directory settings.
- Download progress and integrity checks for official game assets.
