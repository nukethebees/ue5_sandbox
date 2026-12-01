# Isle of Jebbers player for Windows

Set `UE_ROOT` to the [patched UE 5.8.4 source build](../../unreal/engine/README.md). Build the Development player and stage its content with `cmake --workflow --preset development-staged-game`. Run it with `coj run-staged`, or use **Play Mission** in the editor to launch the current level.

From the staged Win64 binaries directory, run `ioj.exe --level LevelScripts/FleetOverview/FleetOverview.scm`. Add `--exit-when-ready` for a headless launch or `--display-mode windowed --window-size 1280x720` for a window.

For a rendered Development startup profile, launch `ioj.exe --startup-trace C:\path\to\startup.utrace` with a new filename in an existing directory. After the first tick the player prints native phase durations to standard error. Close the game to finish the Unreal Insights recording.

## Shipping installer

Build a current cook with `cmake --workflow --preset development-cook`. With NSIS 3 installed on the build machine, run `cmake --workflow --preset shipping-installer`. This rebuilds the Shipping player, replaces the Shipping stage and archive, verifies the archive, and writes `IOJ-<version>-Win64-Setup.exe` under `out/game-package/Win64/Shipping/installer` (or the configured `IOJ_GAME_ARTIFACT_ROOT`). Set the release version with `cmake --preset shipping -DIOJ_RELEASE_VERSION=1.2.3` before running the workflow.

For a local copy of the verified runtime, run `cmake --install out/build/shipping --component Game --prefix "C:/path/to/empty/directory"` after building the Shipping package.

Setup defaults to `%ProgramFiles%\NukeTheBees\IOJ` and adds **Isle of Jebbers** to the Start menu. Each Windows account keeps its profiles, score history and active selection in `%LOCALAPPDATA%\Sandbox\Saved\SaveGames`. Personal preferences are in `%LOCALAPPDATA%\IsleOfJebbers\Config\preferences.scm`. These files survive upgrades and uninstall.
