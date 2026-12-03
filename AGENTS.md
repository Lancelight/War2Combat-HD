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
