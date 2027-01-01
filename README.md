# War2Combat and Warcraft II Remastered

For a fresh War2Combat installation, extract the Full English ZIP into a writable folder. To upgrade English Combat 4.6, 5.0, or an existing 1.x or 2.x Remaster, close the game and point Combat Setup at the folder containing Warcraft II BNE.exe. Setup preserves existing Remaster preferences and saves the files it replaces for uninstall.

You can also extract the full ZIP over a writable installation. Allow all files to be replaced. The game creates missing settings on first launch. If extraction stops or any files are skipped, run Combat Setup on the same folder before playing. ZIP extraction does not create an uninstall backup. Players on 1.x must use Setup or the full ZIP to move to 2.x. Their existing updater stays on the 1.x channel.

For Warcraft II Remastered build 1.0.2.3117, open Remastered Setup. Keep it to restore your original files later. For manual installation, back up any files with matching names and extract the Remastered Mod ZIP beside Warcraft II.exe.

Both games check for required updates automatically. At the main menu, Combat closes and restarts after updating. Reopen Remastered through Battle.net. If the other game is open, it keeps running and checks again the next time you start it. For 2.x you can also run Update.exe or Update2.exe from your Combat folder to check for updates and repair damaged managed Combat files. The result is saved in %LOCALAPPDATA%\War2Clients\last-update.txt after an automatic update.

## Combat Options

Use **F9**. During a match open the game menu first with **F10**, then press **F9**. Drag the thumb of the scrollbar or click its track. **Apply** keeps changes while you continue editing. **Save & close** keeps the changes and returns to the game. **Cancel** discards changes since the last save.

### Assign game hotkeys

1. Choose **Game hotkeys**. The first dropdown offers **All factions**, **Orc** and **Human**. The second offers **All actions**, **Buildings**, **Orders**, **Training**, **Upgrades** and **Spells**. Use F2 and F3 for the menus. The wheel and Page Up or Page Down change icon pages.
2. Click a command icon and press the new key. The editor shows the action, faction and key sequence. To test **Orc** and **Buildings**, select **Great Hall**, press **1** and apply. With the usual Build key, select a Peon and press **B**, then **1**. Outside that menu, **1** still selects a control group.
3. Right click a command to restore its normal key. **Link races** changes paired actions together. **Undo** and **Redo** let you review your edits. **More keys** opens general game shortcuts. **Plugin hotkeys** handles published plugin shortcuts separately. The assignment letters appear in the editor. Gameplay keeps the ordinary command art.

The editor has 126 distinct commands, with 79 visible for each faction including 32 shared commands. Filters affect what you see. They leave the rest of the assignments in place.

### Keep a backup

**Export** saves a complete game hotkey backup with the .w2keys extension in Documents\War2Combat\Hotkeys. Copy that file somewhere safe before reinstalling Windows. Put it back in that folder and use **Import** to select it. Check the assignments, then **Apply**. Use **Undo** before saving to reverse an import.

**Export .w2k** writes just the 126 commands for War2HotKeys. Import also accepts these files and looks in Game\HotKeySets. Keep plugin settings separately.

### Animation

Adjust **Sway amount** from 0 to 100 and **Sway speed** from 10 to 200. A speed of 50 halves the pace. **Tree variation** at 0 gives all the trees a shared breeze. At 100, individual trees differ most in timing and speed. The original values are 100, 100 and 50 respectively.

**Wildlife** uses the selected landscape. Ground animals can travel among trees and avoid mine and building footprints. When a moving unit comes close they try to run about three squares along a clear path. The animals are decorative and never block units. **Tileset weather** and **Weather intensity** use the landscape's own effects. Original keeps the game's scenery.

Use **Building smoke** on a burning building and compare **Blood amount** on fresh visible ground unit deaths. **Damage alerts** includes a fading minimap circle for lethal first hits. Visibility and observer rules still apply.

### Match display and observers

**eAPM** counts effective orders, skipping repetitions within one second. Choose a position and set low activity alerts in **Match display**. Chat and notices follow the game's own timing. The optional **War2Mod** page appears with war2mod.w2p and war2mod.ini installed. Use **Timer** to show elapsed match time, set the text and background colors and position the clock. Apply and restart. War2Mod reads the settings on a supported server. The timer did not appear in solo or ordinary private server tests.

**Observe after elimination** defaults to On. It asks for /obs me once after elimination in multiplayer. Tankers, transports and Zeppelins do not delay the request. The host must support the command. **Viewers** shows the outside viewer seats. The private Watch relay is optional. It accepts a live map digest and a delayed feed from an explicitly started sender. See Relay/README.md for setup and limitations.

### Lobby

**Hosting check** and **Joining check** give separate results. A highlighted **Network F9** button means Combat has advice. Open it to read the suggested fix. Combat checks for a busy or missing game port and applicable Windows Firewall blocks. A high latency error can come from either end. Try another host before changing your own settings. A successful join clears that warning.

**Player joined** means someone entered your room during this connection. **Room joined** means you reached a host. If both players are on the same network, neither result verifies that players elsewhere can reach your computer. **Not tested** is normal before anyone has tried.

In **F9** open **Lobby**. **Game data port (UDP)** is the port other players use to reach this client. Start with 6112. Use a different number for each player sharing a router. Click the number and enter 1024 through 65535, or click **Auto** to look for a locally available port from 6112 through 6143. Apply and restart. The **Active game port** row shows what the running client is using. The login server still uses TCP 6112.

Combat uses the Windows user preference `HKCU\Software\Battle.net\Configuration\Game Data Port`. Ordinary copies under the same user share that preference. Auto only checks this PC. Players on different PCs sharing one router should coordinate their numbers.

**Auto port opening (UPnP)** starts on. While connected it requests temporary UDP forwarding on a compatible router. Combat requests 120 seconds, checks the router's reply, and renews halfway through the confirmed time. A failed renewal triggers a new check. Combat can request an expired rule again if the port is vacant. Turning the option off or closing Combat asks the router to remove its own rule. Existing manual forwarding stays in place. Combat never requests a permanent rule or changes Windows Firewall.

**Router status** reports what the router confirmed. To verify reachability, have a player on a different internet connection join a private room. For manual forwarding leave UPnP off and send the chosen external UDP port to the same port on this PC. If another device already owns that number, choose a different one.

With UPnP on, Combat also checks whether your router reports a private or shared address. The game retains only a status code. If the local rule works but outside players cannot join, check for another router or ask your provider about a public IPv4 address.

Any player with LobbyVersions.w2p can hover over a blue asterisk beside a reporting player's name to see their version. Players without the reporter can still join. A blank row means no report. Version information comes from the other client and is informational.

The reporter uses small binary packets in the current game lobby. There are no whispers, chat commands or automatic replies in player chat. The game can send a version request to a player without the reporter. A compatible recipient handles it automatically. Connection measurements require both clients to opt in.

**WarLat enabled for All Players** appears once in the status bar when the game reports success. It leaves room for active commands and chat. AutoWarLat still works as usual. A player with a stock display can see the game's original WarLat notices from multiple players.

Earlier packages sometimes shipped identical renderer files. The reporter looks for the original package README.md above Game to distinguish them, then shows a range if necessary. See LobbyVersions.txt for package details. Future renderers should keep exporting War2CombatVersion.

**Connection measurements** is independent and off by default. Each participating player must enable it to exchange timing. A host suggestion needs recent readings in both directions for at least three players. The ordinary game list and Join button continue to use the selected server. Joining shared games from the separate Remastered client remains under development.

### Publishing Combat plugin shortcuts

For `plugin\Example.w2p`, place the declarations in `plugin\Example.ini`. The first row offers **Ctrl+F7** by default. The saved override below changes it to **Ctrl+F6**. The second row lists a fixed **Alt+F1** action.

```ini
[CombatHotkeys]
Show=Ctrl|0x76|Show panel
Help=Fixed|Alt|0x70|Help

[Hotkeys]
Show=0x75
```

Use a unique action name containing letters, numbers or underscores. Use `None` for a plain key. Modifiers stay fixed. The plugin reads the override at startup, uses the declared default if absent, treats `0x00` as unbound and handles its own input. The editor reads declarations without executing code. Legacy plugins that publish no actions retain their own keyboard behavior.

### Publishing Combat plugin settings

For an enabled plugin\Example.w2p, put these declarations in plugin\Example.ini. Open **F9 > Animation** and turn on **Example / Show lanterns** to unlock **Example / Lantern brightness**. Select **Apply** and restart Combat.

~~~ini
[CombatSettings]
Lights=Animation|0|1|0||Restart|Show lanterns|Show decorative lights.
Brightness=Animation|1|50|12|Lights|Restart|Lantern brightness|Adjust the strength of the lights.
~~~

Use Name=Page|Minimum|Maximum|Default|Parent|Restart|Label|Help. Give each setting a unique name using letters, digits or underscores. Bounds are whole numbers from 0 through 65535. A range from 0 to 1 gives a checkbox. Leave Parent empty or name an earlier checkbox in this plugin. Supported page names are Animation, Match display, Damage alerts, Messages, Display, Mouse & scroll and Lobby preview. Legacy Weather declarations now appear in Animation. The Mouse & scroll and Lobby preview names route to Mouse and Lobby.

The plugin reads overrides from [CombatValues] in that same INI at startup and uses the declared defaults for missing values. F9 writes only changed values. Disabling the plugin keeps saved values for later.

### Display recovery

Use Warcraft II Config.exe or restore renderer=opengl in ddraw.ini with Combat closed if the selected backend cannot start.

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

Open the Game Menu in Remastered and press **W** or click the tileset button. Any map can use any of the six landscapes or its Short version. Matching seasons appear first. Each map type remembers its own choice. Select Original to restore the map’s native scenery.

Each building has its own animation timing in every landscape and at both tree heights. Sheep, roof drips, flags and crops keep their rhythm as you scroll, even when one player owns the whole row.

Observer mode keeps your current look until you choose one while observing. After that, entering Observer mode, including through `/obs me`, uses the saved observer choice for that map type. Playing again restores the playing choice.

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
cp renderer/src/*.c renderer/src/*.cpp renderer/src/*.h cnc/src/
make -C cnc CC=i686-w64-mingw32-gcc CXX=i686-w64-mingw32-g++ WINDRES=i686-w64-mingw32-windres CFLAGS='-std=gnu99 -O2 -fcommon -Wno-incompatible-pointer-types -Wno-int-conversion'
```

This builds `cnc/ddraw.dll` with the existing LodePNG reader. To build the private Windows test version with accelerated texture loading, install the Rust target `i686-pc-windows-gnu`. Use a new checkout and apply the patch as above. From the directory above `Source`, run `W="$PWD/Source" COMBAT_FAST_PNG=1 bash build.sh`. The script copies the renderer files and links the pinned `png` crate statically. Leave the flag unset to build with the existing reader alone. The binary with Rust support targets modern Windows. The extra reader handles seven fixed textures. The Win32 build links both versions of the same Rust reader. It checks for SSE4.1 before using the optimized version and keeps the portable version for older CPUs. Use the normal target settings for the main build so it can run the CPU check safely. No extra DLL or player setting is required. Different image dimensions and unsupported formats still use the existing conversion path.

From the directory above `Source`, run `bash PngComparison/validate.sh PATH_TO_CNC GAME_FOLDER` to compare every output byte from the portable and automatic builds with LodePNG. The Windows test uses the local winexec launcher. The separate `PngComparison/run.sh` benchmark also needs a third argument pointing to the Windows Rust tools and Cargo cache. It measures loading and decoding only. See Evidence/Clean for actual match startup data. The archived W2R game's fast_png function could not be tested directly.

For an asset build, the Python tools use Pillow and NumPy and require extracted game art. `pack.py --stock-input ART CLASSIC FOOTMAN OUTPUT` reads the Remastered art tree with `hd/sprites.json`, the extracted Combat art tree and the footman GRP. It builds sprite catalogs, native bindings, terrain, fonts and dialog art. `stage.py OUTPUT WorldHD` converts the pages to DDS. The footman, sidebar and cursor tools are also in `tools`. The complete test folder has these assets. The small update and source archives require a separate copy of those assets. The display shader in `tools/world-bilinear.glsl` installs as `FootmanHD/footman-bilinear.glsl`.

Build the lobby reporter and the two helpers from this same source directory. For the optional router helper set `WINDOWS_UPNP_HEADER` to the full path of the Windows SDK `um/UPnP.h` file. The private build used SDK 10.0.26100.0. Use release builds. Test switches belong only in the test runner.

~~~sh
mkdir -p output
bash tools/build_reporter.sh output
bash tools/build_ports.sh output
i686-w64-mingw32-gcc-posix -std=gnu99 -DCOMBAT_PROFILE -O2 -s tools/combat_profile.c renderer/src/option_store.c -o combat-profile.exe
sha256sum output/LobbyVersions.w2p output/CombatPorts.exe
~~~

Install `output/LobbyVersions.w2p` under `Game/plugin` and `output/CombatPorts.exe` under `Game/Graphics`. Each build script verifies the result against the same digest the renderer checks before loading it. See `renderer/src/plugin_approval.h` and `renderer/src/router_client.h`. Keep the profile helper in Clients. The private update uses its own SHA256SUMS file. The game-files.sha256 manifest describes the original assets used for comparison.

For private two player tests, see [the visible client guide](tests/visible/README.md). The player package omits the test renderer, test login tools and account data.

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
