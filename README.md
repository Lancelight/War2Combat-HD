# War2Combat Remaster 2.0.4 Beta

[Download 2.0.4](https://github.com/Lancelight/War2Combat-HD/releases/tag/v2.0.4)

## Smoother forest edges and riverbanks

In Summer Short and Winter Short, smaller groups of trees follow the bends in the forest. Riverbanks connect more smoothly across tiles, and foliage between trees already in view stays in place when the fog lifts. The changes are visual. You can still build, walk and gather wood on the same squares.

## Tree sway under fog

Trees keep swaying in explored areas even after your units move away. When you return, the branches continue from the same point in the wind cycle. Chopping effects still require vision, and unexplored areas stay hidden.

## Tree shadows

Summer and Summer Short cast softer green shadows on grass. Summer Short and Winter Short use smaller shadows that match the shorter trees. Winter keeps its cool shadows on snow.

## Summer and Summer Short

Summer brings deeper green grass, swaying trees, animated farms and flags, and birds, rabbits, foxes and frogs. Try the taller canopy while watching a match. For tighter building placement, **Summer Short** and **Winter Short** keep trees within the original height. Staggered trunks and occasional pairs break up the rows.

On taller custom looks, a yellow line marks the visible treeline while you place a building. The Short options and Original leave the placement display unchanged.

### Choose your scenery

Open the Game Menu in Remastered and press **W** or click the tileset button. Any map can use Spring, Summer, Autumn, Winter, Summer Short or Winter Short. Matching seasons appear first. Each map type remembers its own choice. Select Original to restore the map’s native scenery.

Observer mode keeps your current look until you choose one while observing. After that, entering Observer mode, including through `/obs me`, uses the saved observer choice for that map type. Playing again restores the playing choice.

### Get 2.0.4

**Existing 2.0 beta users** can download [Update2.exe](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.0.4/Update2.exe). Close Warcraft II and run the updater beside `Warcraft II BNE.exe` to use that beta folder automatically. If you run it from Downloads, select your beta folder. Beta 1 needs this first manual update. The updater selects a smaller patch when the installed renderer matches. If you have 2.0.1, 2.0.2 or 2.0.3, you can also accept the update prompt outside a match.

**New players** can choose one download.

* [Full English game](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.0.4/War2Combat-2.0.4-Full-English.zip) includes the game. Extract to a new writable folder and run `Warcraft II BNE.exe` inside it.
* [Setup](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.0.4/War2Combat-2.0.4-Setup.exe) installs the beta on a separate copy of English Combat 4.6 or 5.0.
* [Manual mod package](https://github.com/Lancelight/War2Combat-HD/releases/download/v2.0.4/War2Combat-2.0.4-Mod.zip) contains the same files, source and installation scripts. Extract it and run `install_remaster.bat`.

Keep the beta in its own folder. The [stable 1.x release](https://github.com/Lancelight/War2Combat-HD/releases/latest) has its own updater.

### Beta feedback

Please [report issues](https://github.com/Lancelight/War2Combat-HD/issues) with the map, selected look, resolution and a screenshot or replay if available. Feedback on tight building placement, live observer switches and performance is especially useful.

## Change the display resolution

In the English Combat 5.0 configurator, **Game view (visible map area)** controls how much battlefield you see. The default is 832 × 480. **Display mode (game and lobby)** controls how both appear on your desktop. For example, you can use the same 832 × 480 game view on a 2560 × 1440 or 3840 × 2160 desktop. Choose **Windowed (game and lobby)** to play in a window.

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
