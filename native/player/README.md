# Isle of Jebbers player for Windows

Set `UE_ROOT` to the [patched UE 5.8.4 source build](../../unreal/engine/README.md). Build the Development player and stage its content with `cmake --workflow --preset development-staged-game`. Run it with `cmake --build --preset development-editor --target run-staged`, or use **Play Mission** in the editor to launch the current level.

**Refresh & Play** cooks and stages edited content with the existing Development player. After changing C++, close the editor and rerun `cmake --workflow --preset development-staged-game` to rebuild the editor and player.

Run `ioj.exe` to open the main menu, or `ioj.exe play LevelScripts/big_battle/big_battle.scm` to start a level from its authored viewpoint. Common options can appear before or after a subcommand. Use `--exit-when-ready` for a headless readiness check or `--display-mode windowed --window-size 1280x720` for a window.

Run `ioj.exe reset preferences` to delete personal preferences, or `ioj.exe reset profiles` to delete all saved profiles, backups, and selection data. Use `ioj.exe reset preferences profiles` to delete both. The command exits after deletion. The next player launch recreates defaults.

Windowed launches use the saved resolution and restore the previous desktop position. Use `--window-position -1600 80` to launch a window at explicit coordinates. Closing the game saves its position beside its personal preferences.

Use `ioj.exe observe <level> --position X Y Z --orientation PITCH YAW ROLL` to watch from a world position in Unreal units and a rotation in degrees. Each omitted triple defaults to zero. The battle viewer controls the camera and leaves any player ship in the simulation. Mission scoring works as usual.

Set `:observer` in `LevelScripts/Settings/application.scm` to tune movement. Each wheel notch changes speed by `:speed-step`, which is also the minimum speed. Shift multiplies speed by four up to `:max-speed`. The initial speed is 50,000 Unreal units per second, clamped to that range.

Windowed launches restore the last game window position from `%LOCALAPPDATA%\IsleOfJebbers\Config\main-window.txt`. With `--user-dir`, the file lives under that directory's `Config` folder. Use `--window-position=-1600,80` to choose desktop coordinates for this launch. Add `--no-remember-window-position` to skip reading and writing the saved position.

Use **View Mission** in the editor to watch from the editor camera, or pass `--view-from X Y Z PITCH YAW ROLL` with `--level`. Coordinates are world centimetres and rotations are degrees. For example, `--view-from -20000 0 5000 -14 0 0` looks toward the origin. This launches the free camera, omits the player ship, and leaves your score history untouched.

In the Development player, left-click a ship, building or deposit in observer mode to inspect its live state in the **Statistics** window. A hauler shows its cargo, capacity, pickup or delivery target and current waypoint. Select a deposit to see its resource type and collection radius. Clicking empty space clears the selection.

For a rendered Development startup profile, launch `ioj.exe --startup-trace C:\path\to\startup.utrace` with a new filename in an existing directory. After the first tick the player prints native phase durations to standard error. Close the game to finish the Unreal Insights recording.

Run `ioj.exe benchmark --level <path> --seconds <N>` to measure a level. The native-only build accepts the same command as `ioj-headless.exe benchmark`. [Benchmarking](../../docs/benchmarks.md)

## Shipping installer

Build a current cook with `cmake --workflow --preset development-cook`. With NSIS 3 installed on the build machine, run `cmake --workflow --preset shipping-installer`. This rebuilds the Shipping player, replaces the Shipping stage and archive, verifies the archive, and copies `IOJ-<version>-Win64-Setup.exe` to `dist/` at the repository root.

For a release, set the version in the root CMake `project()`, create the matching annotated `v<version>` tag on the approved commit, and build the installer from that clean checkout.

For a local copy of the verified runtime, run `cmake --install out/build/shipping --component Game --prefix "C:/path/to/empty/directory"` after building the Shipping package.

Setup defaults to `%ProgramFiles%\NukeTheBees\IOJ` and adds **Isle of Jebbers** to the Start menu. Each Windows account keeps its profiles, score history and active selection in `%LOCALAPPDATA%\Sandbox\Saved\SaveGames`. Personal preferences are in `%LOCALAPPDATA%\IsleOfJebbers\Config\preferences.scm`. These files survive upgrades and uninstall.
