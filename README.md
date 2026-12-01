# War2Combat HD

This graphics mod adds Classic and Remastered modes to the Game Menu in Warcraft II Combat. The default profile renders an 832 by 480 game surface at 3840 by 2160 through OpenGL. Rendering is uncapped with `maxfps=0` and `vsync=false`.

![Remastered orc settlement on a winter map, with peons between the fortress and pig farms](screenshots/orc-base.webp)

![Human expedition beside a snowbound forest and coastline in Remastered mode](screenshots/human-expedition.webp)

## Install on Windows

1. Download the attached War2Combat HD zip from [Releases](https://github.com/Lancelight/War2Combat-HD/releases/latest) and extract it into a temporary folder. The GitHub source download is for developers. Only the contents of the extracted `Game` folder go in your game installation.
2. Close the game and make a backup of your entire `C:\War2Combat` folder before copying any files. Start with a working Combat installation with its original executable, libraries, widescreen data and game archives. The tested `Warcraft II BNE.exe` has SHA256 `9755a489e2c6b90ab1b88e799d5d332a9949b4e4f34c9639abcfe1529af7981c`. The mod uses native sprite hooks specific to this executable.
3. Check your existing patch in PowerShell with `(Get-FileHash 'C:\War2Combat\War2Patch.mpq').Hash`. The tested stock patch has SHA256 `453e98aa3fb3629458845399f4b7daeca6999630335ae740d8fe4d9418cdc94b`. If your patch differs, use a clean Combat copy for this test. The supplied patch replaces the archive and contains the two Game Menu resources. Developers merging a custom patch can use `tools/build_art_menu.py` on a copy.
4. Copy everything **inside** the extracted `Game` folder into `C:\War2Combat`. Merge folders and allow replacement of the supplied files. Check that `WorldHD`, `FootmanHD` and `Graphics` are beside `Warcraft II BNE.exe`. The game needs write access to `Graphics` to remember your choice.
5. For the supplied cursors, check for `C:\War2Combat\plugin\HardwareCursor.w2p`. If it is disabled, copy your existing `plugin\disabled\HardwareCursor.w2p` into `plugin`. The release supplies the changed cursor images and size setting.
6. Launch `C:\War2Combat\Warcraft II BNE.exe` from its folder. Enter a match and open **Menu**. Choose **Classic** or **Remastered**, then return to the map. On a fresh install the initial choice is Remastered. Select Classic once, verify the units and terrain change, then switch back. Classic creates `Graphics\Classic.selected` and Remastered removes it. If the mode controls are missing, check that the replacement `War2Patch.mpq` is next to the executable you launched.

The runtime payload contains the modified DirectDraw renderer, its display settings, the two menu resources in a patch archive, the sprite and interface assets, shaders and cursors. Combat supplies its existing files including `War2Dat.mpq`, `INSTALL.EXE`, `storm.dll`, `Smackw32.dll`, `w2local.dll`, its plugin loader and `Data` directory. Keep those installed. No separate developer tools are needed to play. To uninstall, restore your backed up installation. Preserve any saves you made after taking the backup.

## Build the renderer

The repository and the release zip include the mod source. The four integration edits are a patch against cnc-ddraw commit `49b5f808e68b950f7ba14384060c099b5396dc78`. The additional C sources and headers are under `renderer/src`. Run the following from this source directory in a Linux shell with Git, GNU Make and the 32 bit MinGW GCC and binutils toolchain installed.

```sh
git clone https://github.com/FunkyFr3sh/cnc-ddraw.git cnc
git -C cnc checkout --detach 49b5f808e68b950f7ba14384060c099b5396dc78
git -C cnc apply "$PWD/renderer/integration.patch"
cp renderer/src/* cnc/src/
make -C cnc CC=i686-w64-mingw32-gcc WINDRES=i686-w64-mingw32-windres CFLAGS='-std=gnu99 -O2 -fcommon -Wno-incompatible-pointer-types -Wno-int-conversion'
```

The result is `cnc/ddraw.dll`. The release ships the DLL from the tested profile. For an asset build, the Python tools use Pillow and NumPy and require extracted game art. `pack.py --stock-input ART CLASSIC FOOTMAN OUTPUT` reads the Remastered art tree with `hd/sprites.json`, the extracted Combat art tree and the footman GRP. It builds sprite catalogs, native bindings, terrain, fonts and dialog art. `stage.py OUTPUT WorldHD` converts the pages to DDS. The footman, sidebar and cursor tools are also in `tools`. The shipped zip contains the prepared assets so players can skip generation. The display shader in `tools/world-bilinear.glsl` installs as `FootmanHD/footman-bilinear.glsl`.

To generate the menu archive using Python 3 and the StormLib `smpq` command, run the following with a separate output file.

```sh
python3 tools/build_art_menu.py /path/to/Combat /path/to/Combat/War2Patch.mpq /path/to/output/War2Patch.mpq
```
