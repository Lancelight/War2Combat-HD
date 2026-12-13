# Build War2Combat HD from source

Use a Linux or WSL shell with Git, GNU Make, `file`, and the 32 bit MinGW Windows GCC and binutils toolchain. On Debian or Ubuntu the relevant compiler packages are `gcc-mingw-w64-i686`, `g++-mingw-w64-i686` and `binutils-mingw-w64-i686`. Compiling the DLL requires only the source and toolchain. The release supplies the prepared game assets for testing.

Start in the directory containing `renderer/`. In a Git checkout this is the repository root. In the playable release zip it is `Source/`. Run the following block in one shell. It builds in a fresh temporary directory and prints the DLL path.

```sh
set -eu
mod_root=$(pwd -P)
test -f "$mod_root/renderer/integration.patch"
build_dir=$(mktemp -d)
git clone --quiet https://github.com/FunkyFr3sh/cnc-ddraw.git "$build_dir/cnc"
git -C "$build_dir/cnc" checkout --quiet --detach 49b5f808e68b950f7ba14384060c099b5396dc78
git -C "$build_dir/cnc" apply --check "$mod_root/renderer/integration.patch"
git -C "$build_dir/cnc" apply "$mod_root/renderer/integration.patch"
cp "$mod_root"/renderer/src/*.c "$mod_root"/renderer/src/*.cpp "$mod_root"/renderer/src/*.h "$build_dir/cnc/src/"

cc=i686-w64-mingw32-gcc
cxx=i686-w64-mingw32-g++
cpp=i686-w64-mingw32-cpp
if command -v i686-w64-mingw32-gcc-posix >/dev/null 2>&1; then
    cc=i686-w64-mingw32-gcc-posix
    cxx=i686-w64-mingw32-g++-posix
    cpp=i686-w64-mingw32-cpp-posix
fi
make -C "$build_dir/cnc" CC="$cc" CXX="$cxx" \
    WINDRES="i686-w64-mingw32-windres --preprocessor=$cpp" \
    CFLAGS='-std=gnu99 -O2 -fcommon -Wno-incompatible-pointer-types -Wno-int-conversion'

file "$build_dir/cnc/ddraw.dll"
```

The output should identify a PE32 DLL for Intel 80386. The game loads this 32 bit DLL even on 64 bit Windows. Keep source edits in `renderer/src/` and changes to upstream integration in `renderer/integration.patch`. The temporary checkout is disposable once you have copied the resulting DLL.

## Verify in the game

Use a separate writable Combat test installation with the release assets installed according to the README. Close the game, copy the built `ddraw.dll` beside `Warcraft II BNE.exe`, and launch that executable from its folder. Enter a match, open the Game Menu, choose Classic, then return to Remastered. Verify that terrain, units and the sidebar switch correctly and that `Graphics/Classic.selected` appears in Classic and disappears in Remastered.

## Package a release

Set REMASTER_VERSION in renderer/src/update_notice.h to the release version. Put the same numeric version on the first line of update.txt and the player facing changes on subsequent lines. Attach update.txt to the matching 2.x prerelease. Publish the tag and assets before advancing beta/2.0, which supplies the beta feed.

Build the English 5.0 configurator on Windows with the following command. Include its output in the Game payload, its hash in the manifest, and the same executable in the full English game.

```powershell
python tools/build_combat_config.py "C:\War2Combat.orig\Warcraft II Config.exe" "Game\Warcraft II Config.exe"
```

Build tools/merge_combat_menus.cpp with the StormLib v9.40 headers and Win32 import library. Package the helper and the matching Win32 StormLib.dll together in the installer’s Setup folder.

```sh
i686-w64-mingw32-g++ -I"$STORM_HEADERS" -DUNICODE -D_UNICODE -municode -Os -s -static-libgcc -static-libstdc++ tools/merge_combat_menus.cpp "$STORM_WIN32/StormLib.lib" -lcrypt32 -o Setup/merge_combat_menus.exe
```

## Build the small update download

Include tools/update_remaster.ps1 at Game/Graphics/update_remaster.ps1 in the full mod payload and at Graphics/update_remaster.ps1 in the full game. Include its hash in game-files.sha256. Stage the patch from the previous release manifest and the fully prepared new mod payload. Compile the resulting directory with the same NSIS installer. Upload the patch beside the regular installer on the normal version tag. The filename contains the version the player is upgrading from. GitHub supplies the asset digest used by the in-game updater.

```sh
python3 tools/build_update_patch.py previous/game-files.sha256 full-mod patch
makensis -DPAYLOAD="$PWD/patch" -DOUTPUT="$PWD/War2Combat-Remaster-Update-from-$previous_version.exe" tools/install_remaster.nsi
```

Build the standalone beta updater with `makensis -DOUTPUT="$PWD/Update2.exe" tools/update_remaster.nsi`. Attach Update2.exe to the 2.x prerelease alongside setup and include it in SHA256SUMS.txt. Give each incremental EXE the GitHub asset label `base-sha256:<previous ddraw.dll SHA256>`. Keep the beta release marked as a prerelease. Update the beta release, full game and Update2.exe links in the main README to the published tag. The stable 1.x channel keeps its existing Update.exe and releases/latest links.
