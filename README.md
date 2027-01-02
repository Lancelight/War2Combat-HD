# War2Combat Remaster

This graphics mod adds Classic and Remastered modes to the Game Menu in Warcraft II Combat. By default the game uses the current Windows desktop resolution. The release caps rendering at 200 FPS with `maxfps=200` and `vsync=false`.

## Choose your download

| Version | Release and downloads | Update an existing installation |
| --- | --- | --- |
| Stable 1.x | [Latest stable release](https://github.com/Lancelight/War2Combat-HD/releases/latest) | [Update.exe](https://github.com/Lancelight/War2Combat-HD/releases/latest/download/Update.exe) |
| Beta 2.x | [Latest beta (2.1.1)](https://github.com/Lancelight/War2Combat-HD/releases/tag/v2.1.1) | [Update2.exe](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.1.1/Update2.exe) |

### Try the 2.1.1 beta

War2Combat and Warcraft II Remastered players can host and join crossplay matches from their usual game lists. Both players need the client for their edition. In Combat, press **F9** in menus or the HD lobby to choose scenery, adjust weather and match alerts, or search local maps.

| Summer | Winter |
| :---: | :---: |
| [![Summer with a leafy grove beside an Orc base](screenshots/beta-summer.webp)](screenshots/beta-summer.webp) | [![Winter with snow covered firs beside the same Orc base](screenshots/beta-winter.webp)](screenshots/beta-winter.webp) |

Select either screenshot to see the full view.

**First War2Combat install**

Use [Full Setup](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.1.1/War2Combat-2.1.1-Full-Setup.exe) or extract the [full English beta ZIP](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.1.1/War2Combat-2.1.1-Full-English.zip) into a new folder. Keep your stable installation separate.

**Existing War2Combat install**

Close the game and run **Update2.exe** from your 2.x folder. To convert an existing 1.x installation to the beta, run [Combat Setup](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.1.1/War2Combat-2.1.1-Setup.exe) and select that folder.

**Warcraft II Remastered**

Close the game and use [Remastered Setup](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.1.1/Warcraft2-Remastered-2.1.1-Setup.exe) for your Battle.net installation. Launch through Battle.net as usual.

## Stable 1.x

To update a stable installation, close the game, run **Update.exe**, choose your stable game folder, and click **Install**. Your custom hotkeys are preserved.

### Download and play the full game

1. Download the [full English game with the remaster mod](https://github.com/Lancelight/War2Combat-HD/releases/latest/download/War2Combat-Remaster-Full-English.zip).
2. Right click the ZIP, choose **Extract All**, and select a new writable folder on any drive, such as `D:\Games\War2 Remaster`.
3. Open the extracted folder and double click **Warcraft II BNE.exe**. The game and the remaster mod are ready to play.

### Add the remaster mod to an existing game

The same installer detects English **Combat 4.6** (the plugins or GOG executable) and **Combat 5.0** (the widescreen executable). It keeps your game executable. The optional original CD executable from the 4.6 installer requires the original media and is unsupported.

1. Close Warcraft II and download [War2Combat-Remaster-Setup.exe](https://github.com/Lancelight/War2Combat-HD/releases/latest/download/War2Combat-Remaster-Setup.exe).
2. Run the installer, select the existing Combat folder containing **Warcraft II BNE.exe**, and click **Install**.
3. When setup finishes, launch the game from that same folder. Your custom hotkeys in War2Patch.mpq stay active.

The [mod installer ZIP](https://github.com/Lancelight/War2Combat-HD/releases/latest/download/War2Combat-Remaster-Mod.zip) is also available. Extract it into a separate folder and run **install_remaster.bat**. To uninstall a setup made with either installer, run **uninstall_remaster.bat** from the extracted mod installer ZIP.

Fresh installations start in Remastered mode. During a match, open **Menu** to switch between **Classic** and **Remastered**. When a newer release is available, the game shows its version and changes once per Windows user. The check runs in the background and waits until you are outside a match to show the notice. You can play offline.

![Remastered orc settlement on a winter map, with peons between the fortress and pig farms](screenshots/orc-base.webp)

![Human expedition beside a snowbound forest and coastline in Remastered mode](screenshots/human-expedition.webp)

## Change the display resolution

The default follows the primary Windows display each time the game starts. This applies to menus, Battle.net and matches. The renderer preserves the game’s aspect ratio.

To fix a copy that opens at 4K, close the game and open `ddraw.ini` beside `Warcraft II BNE.exe` in Notepad. In the `[ddraw]` section, change the following four settings, save, and reopen the game.

```ini
width=0
height=0
fullscreen=true
windowed=true
```

To pick a specific size, set `fullscreen=false`, keep `windowed=true`, and enter your preferred `width` and `height` in pixels, such as `1600` and `900`. Your choice takes effect the next time the game starts.

## Adjust the cursor size and position

The hardware cursor scales with the game window by default. At 1080p the hand is 72 pixels wide, at 1440p it is 96 pixels, and at 4K it is 144 pixels. The plugin setting for automatic sizing is `Size=0` in `plugin/HardwareCursor.ini`.

If the pointer appears beside the spot where your click lands, you can move the pointer image in screen pixels. The same setting applies to the hardware cursor during play and the hand in the Battle.net lobby.

1. Close Combat. Open the game folder containing `Warcraft II BNE.exe`, open its `plugin` folder, and edit `HardwareCursor.ini` in Notepad.
2. Under `[Cursor]`, find `Offset=0,0,0,0`. The four numbers mean **up, down, left, right**, in that order. Each accepts a whole number from 0 to 1024.
3. Move the image toward the spot where the click lands. For example, if the click lands two pixels above and three pixels to the right of the pointer tip, use `Offset=2,0,0,3`.
4. Save the file and restart Combat. To restore the original position, set `Offset=0,0,0,0` and restart.

## Uninstall on Windows

For the full download, your saved games are in the `Save` folder. Copy any saves you want to keep, close Combat, and delete the extracted game folder.

If you previously added the mod to an existing Combat installation using `install_remaster.bat`, use `uninstall_remaster.bat` from that installer package to restore the backed up files.

## Build the renderer

The repository includes the mod source. The integration edits are a patch against cnc-ddraw commit `49b5f808e68b950f7ba14384060c099b5396dc78`. The additional C sources and headers are under `renderer/src`. Run the following from this source directory in a Linux shell with Git, GNU Make and the 32 bit MinGW GCC and binutils toolchain installed.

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
