<!-- Overview, installation and source build instructions. -->
# Leech Underlight

![Leech Underlight cover showing the pale rose ground light beneath a Cave Leech](docs/cover.png)

A client-side Deep Rock Galactic mod that casts a soft, pale rose light on the ground directly below a living Cave Leech. The light is visible before the leech extends its tentacle and disappears when it dies.

## Install

Import the ZIP from [Releases](https://github.com/LostPatrol/LeechUnderlight/releases) into MINT or MintCat. Each player who installs the Pak sees their own warning lights.

## Build

Use Unreal Engine 4.27.2 with the Windows C++ build tools and PowerShell 7.4.

```powershell
./scripts/Build-Pak.ps1 -Version 1.0.1
```

The editor commandlet generates and cooks two Blueprints. The game supplies its own Cave Leech class and health component. The MIT license covers the mod's source.
