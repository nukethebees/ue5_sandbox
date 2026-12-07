# Isle of Jebbers player for Windows

Set `UE_ROOT` to the [patched UE 5.8.4 source build](../../unreal/engine/README.md). Build the Development player and stage its content with `cmake --workflow --preset development-staged-game`. Run it with `coj run-staged`, or use **Play Mission** in the editor to launch the current level.

From the staged Win64 binaries directory, run `ioj.exe --level LevelScripts/FleetOverview/FleetOverview.scm`. Add `--exit-when-ready` for a headless launch or `--display-mode windowed --window-size 1280x720` for a window.

Windowed launches restore the last game window position from `%LOCALAPPDATA%\IsleOfJebbers\Config\main-window.txt`. With `--user-dir`, the file lives under that directory's `Config` folder. Use `--window-position=-1600,80` to choose desktop coordinates for this launch. Add `--no-remember-window-position` to skip reading and writing the saved position.

Use **View Mission** in the editor to watch from the editor camera, or pass `--view-from X Y Z PITCH YAW ROLL` with `--level`. Coordinates are world centimetres and rotations are degrees. For example, `--view-from -20000 0 5000 -14 0 0` looks toward the origin. This launches the free camera, omits the player ship, and leaves your score history untouched.

In the Development player, left-click a ship, building or deposit in observer mode to inspect its live state in the **Statistics** window. A hauler shows its cargo, capacity, pickup or delivery target and current waypoint. Select a deposit to see its resource type and collection radius. Clicking empty space clears the selection.

For a rendered Development startup profile, launch `ioj.exe --startup-trace C:\path\to\startup.utrace` with a new filename in an existing directory. After the first tick the player prints native phase durations to standard error. Close the game to finish the Unreal Insights recording.

## Shipping installer

Build a current cook with `cmake --workflow --preset development-cook`. With NSIS 3 installed on the build machine, run `cmake --workflow --preset shipping-installer`. This rebuilds the Shipping player, replaces the Shipping stage and archive, verifies the archive, and copies `IOJ-<version>-Win64-Setup.exe` to `dist/` at the repository root.

For a release, set the version in the root CMake `project()`, create the matching annotated `v<version>` tag on the approved commit, and build the installer from that clean checkout.

For a local copy of the verified runtime, run `cmake --install out/build/shipping --component Game --prefix "C:/path/to/empty/directory"` after building the Shipping package.

Setup defaults to `%ProgramFiles%\NukeTheBees\IOJ` and adds **Isle of Jebbers** to the Start menu. Each Windows account keeps its profiles, score history and active selection in `%LOCALAPPDATA%\Sandbox\Saved\SaveGames`. Personal preferences are in `%LOCALAPPDATA%\IsleOfJebbers\Config\preferences.scm`. These files survive upgrades and uninstall.
