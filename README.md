# War2Combat HD

This graphics mod adds Classic and Remastered modes to the Game Menu in Warcraft II Combat. The default profile renders an 832 by 480 game surface at 3840 by 2160 through OpenGL. The release caps rendering at 200 FPS with `maxfps=200` and `vsync=false`.

![Remastered orc settlement on a winter map, with peons between the fortress and pig farms](screenshots/orc-base.webp)

![Human expedition beside a snowbound forest and coastline in Remastered mode](screenshots/human-expedition.webp)

## Install on Windows

The remaster mod requires War2Combat 5.0. If you already have the supported 5.0 installation, close Combat and skip to step 2.

1. **Get the base game.** Download [War2Combat 5.0 English](https://github.com/Lancelight/War2Combat-HD/releases/download/v1.0.12/War2Combat-5.0-English.zip). Right click the zip, choose **Extract All**, and select a new folder such as `C:\War2Combat5`. It contains the widescreen executable and the English game files. If you have Combat 4.6, keep it in its own folder. You can skip War2Loader.
2. **Get the remaster mod.** On the [latest release](https://github.com/Lancelight/War2Combat-HD/releases/latest), download the zip whose name starts with `War2Combat-HD-v`. Extract it to a separate folder and double click **install_remaster.bat** there.
3. **Choose the game folder.** At the installer prompt, enter the folder containing `Warcraft II BNE.exe`, such as `C:\War2Combat5`. Press Enter to use the default only if your game is in `C:\War2Combat`.
4. When the installer says **Ready**, launch **Warcraft II BNE.exe** from the game folder. During a match, open **Menu** to switch between **Classic** and **Remastered**.

The installer checks the game executable and the extracted files, backs up files it replaces, and enables Combat’s existing cursor plugin if available. It also recognizes an existing installation of this mod. If it detects a custom menu patch, it asks you to use a clean Combat installation.

The 4K profile uses a 3840 by 2160 game window for menus, Battle.net and gameplay. Alt+Enter switches between borderless fullscreen and a framed window. This fixes Battle.net lobby display and cursor problems on 4K screens. The original login and lobby controls stretch to fill the game window while Windows keeps its desktop resolution. The lobby uses the original War2 hand as a native Windows cursor, so the pointer moves independently of the lobby redraw.

## Uninstall on Windows

Close Combat, open the extracted release folder and double click **uninstall_remaster.bat**. Choose the same Combat folder you used to install. The uninstaller restores backed up originals and removes files the installer added. It keeps your saves, later edits and backups.

Version 1.0.3 recorded only the files it replaced. For those installations, the uninstaller restores the recorded originals and leaves untracked files in place. For a manual installation, restore the backup you made before copying the mod.

## Build the renderer

The repository and the release zip include the mod source. The integration edits are a patch against cnc-ddraw commit `49b5f808e68b950f7ba14384060c099b5396dc78`. The additional C sources and headers are under `renderer/src`. Run the following from this source directory in a Linux shell with Git, GNU Make and the 32 bit MinGW GCC and binutils toolchain installed.

```sh
git clone https://github.com/FunkyFr3sh/cnc-ddraw.git cnc
git -C cnc checkout --detach 49b5f808e68b950f7ba14384060c099b5396dc78
git -C cnc apply "$PWD/renderer/integration.patch"
cp renderer/src/* cnc/src/
make -C cnc CC=i686-w64-mingw32-gcc CXX=i686-w64-mingw32-g++ WINDRES=i686-w64-mingw32-windres CFLAGS='-std=gnu99 -O2 -fcommon -Wno-incompatible-pointer-types -Wno-int-conversion'
```

The result is `cnc/ddraw.dll`. The release ships the DLL from the tested profile. For an asset build, the Python tools use Pillow and NumPy and require extracted game art. `pack.py --stock-input ART CLASSIC FOOTMAN OUTPUT` reads the Remastered art tree with `hd/sprites.json`, the extracted Combat art tree and the footman GRP. It builds sprite catalogs, native bindings, terrain, fonts and dialog art. `stage.py OUTPUT WorldHD` converts the pages to DDS. The footman, sidebar and cursor tools are also in `tools`. The shipped zip contains the prepared assets so players can skip generation. The display shader in `tools/world-bilinear.glsl` installs as `FootmanHD/footman-bilinear.glsl`.

To generate the menu archive using Python 3 and the StormLib `smpq` command, run the following with a separate output file.

```sh
python3 tools/build_art_menu.py /path/to/Combat /path/to/Combat/War2Patch.mpq /path/to/output/War2Patch.mpq
```

## Alternate native sprite test

Build the DLL using AGENTS.md and test in a separate Combat installation. Copy the DLL beside the executable and install `tools/world-bilinear.glsl` as `FootmanHD/footman-bilinear.glsl`. For native corpse frames, install the matching `WorldHD/native-bodies.bin` and `WorldHD/sprite-modes.grpbin` from the same asset build. Copy `tools/Play Native Battlefield.cmd` beside the executable and double click it to play with timing recorded in `WorldHD/frame-timing.csv`. For a session without timing, start the game from that installation in PowerShell.

```powershell
$env:WAR2_NATIVE_SPRITE_TEST = '1'
try {
    Start-Process '.\Warcraft II BNE.exe' -Wait
} finally {
    Remove-Item Env:WAR2_NATIVE_SPRITE_TEST
}
```

In Remastered mode the renderer reads the camera’s terrain IDs and visibility masks and draws mapped buildings, units, resources and corpses from Combat’s sprite commands. It reuses the prior frame when the visible source, commands, terrain, visibility and animation pose agree. The indexed game surface still supplies the HUD, selection marks, effects and evidence for remembered buildings. Classic remains available from the Game Menu.
