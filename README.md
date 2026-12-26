# Iron Dunes

Online 3D tank battles, made with Unreal Engine 5.9 (C++). Third-person view with a gun sight.

**[Download the Windows installer](https://github.com/willowbrown/IronDunes/releases/latest/download/IronDunes-Setup.zip)** (64-bit Windows 10 or 11). Unzip, then run `IronDunes-Setup.exe`.

## Open in Visual Studio
1. Open `IronDunes.sln`.
2. Choose **Development Editor** and **Win64**, set **IronDunes** as the startup project, then press F5.
3. When the editor opens, press Play, or start the game without the editor (below).

If the solution is missing (for example after copying only the source), right-click `IronDunes.uproject`
and choose **Generate Visual Studio project files**.

## Play without the editor
    & "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe" "$PWD\IronDunes.uproject" -game -windowed -ResX=1600 -ResY=900

## Controls
| Key | Action |
|---|---|
| W / S | Drive forward, reverse |
| A / D | Turn the hull |
| Mouse | Aim (the turret follows) |
| Left click or Space | Fire |
| Right click (hold) | Gun sight |
| Tab | Scores |
| Esc | Pause menu |

The yellow cross is where you are aiming. The green circle is where the gun points right now.

## Game
- Battlefields: desert, open field, city.
- Deathmatch (first to 10 kills) or Team Battle (red against blue, first to 20). Matches last 10 minutes at most.
- Bots fill the battle. A person who joins takes a bot's place, on the side they chose under **Join side**: with the host (the default) or against.
- The host's side drives M1E3 Abrams tanks and the other side drives Soviet-era tanks (T-72 style). In deathmatch everyone can shoot each other; friends who join with the host drive Abrams and bots drive Soviet tanks. In team battles red is desert with red markings, blue is grey-blue with blue markings.
- Tanks knock trees over, climb rocks lower than a tank, and are stopped by bigger rocks and walls.
- Side and rear hits do more damage. Abrams have double armour: 7 direct hits from the front, 5 from the side or 4 from behind, against 4, 3 or 2 for everyone else. Destroyed tanks return after 5 seconds.

## Sharing with friends
The installer above runs without Unreal Engine. To rebuild it after changing the game, package a Shipping build
into `Package`, copy `HOW TO PLAY.txt`, `Start Server.bat` and both `Install Tailscale` files into
`Package\Windows`, then run `Installer\make-installer.ps1` (needs Inno Setup 6):

```powershell
& "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Build\BatchFiles\RunUAT.bat" BuildCookRun -project="$PWD\IronDunes.uproject" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -package -prereqs -nodebuginfo -archive -archivedirectory="$PWD\Package"
```

## Online
- One player clicks **Host online game**. Others type the host's IP address and click **Join**.
- On a home network use the host's local address. Over the internet, the host forwards UDP port 7777 on
  their router, allows the game through Windows Firewall, and shares their public address.
- Everyone needs the same build.
- **Server with nobody playing:** `Start Server.bat` in the package (`-hostonly -nullrhi`; set battlefield,
  mode and bots at the top of the file).
- Each player's own movement is trusted by the host, so this is for playing with friends, not strangers.

## Xbox controller
Plays with an Xbox controller on Windows: left stick drives, right stick aims, right trigger fires, left trigger is the gun sight. *Controller setup* in the main or pause menu changes these.

## Android
**Phone as a server:** tap *Run a server (nobody playing)* and join with the address it shows (same Wi-Fi).

**[Download the APK](https://github.com/willowbrown/IronDunes/releases/latest/download/IronDunes-android.apk)** (64-bit phones; tried on a Galaxy S8+ with Android 9). Open it on the phone and
allow your browser or file app to install it. The first start takes a minute or so while graphics are prepared,
and trees may appear late. Left stick drives, drag to aim, FIRE shoots, SIGHT looks through the gun.
Online play between phones and PCs has not been tested.

To build it: add **Android** to Unreal Engine 5.9 in the Epic Games Launcher, install NDK r27c, CMake 3.22.1
and the Android 36 platform, use Java 21, and package for Android (ASTC).

## Mac and iPhone
No downloads yet. Unreal needs a Mac to build for Apple.

## Project layout
- `Source/IronDunes` - all game code. Maps, tanks, effects, menus and sounds are built in code.
- `Content` - textures, four materials and an empty map, created by `Tools/setup_assets.py`.
- `SourceArt/Textures` - photo textures from [Poly Haven](https://polyhaven.com) (CC0): sand_01,
  aerial_grass_rock, asphalt_02, red_brick, concrete_floor_worn_001, green_metal_rust, rusty_metal_02.
- `Source/IronDunes/IronScenery.cpp` - rocks, plants and buildings. Tree and bush photos are CC0 (rubberduck, OpenGameArt).
- `Source/IronDunes/IronTankModel.cpp` - the tank model and its tracks.
- `Tools/shot.ps1` - runs a bot match and saves a screenshot (`-CloseUp 48` frames your tank).

To rebuild the textures and materials:

    & "$env:USERPROFILE\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "$PWD\IronDunes.uproject" -run=pythonscript -script="$PWD\Tools\setup_assets.py" -AllowCommandletRendering
