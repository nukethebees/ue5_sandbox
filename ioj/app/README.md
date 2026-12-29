# Isle of Jebbers game for Windows

Set `UE_ROOT` to the [patched UE 5.8.4 source build](../../unreal/engine/README.md). From the repository root, build the Development editor, cook incrementally, then build and stage the game. Rerun the workflow after code, content or script changes.

```powershell
cmake --workflow --preset unreal-development-staged-game
& (Get-Content ./unreal/Saved/IojGame.path)
```

Pass launch arguments after the closing parenthesis. The game reads settings from the staged project's `LevelScripts` directory. Relative `play` and `observe` paths start at the project root. Use `--user-dir <path>` to keep personal preferences in `Config/preferences.scm` and profiles in `Saved/SaveGames` under that directory.

Run `ioj.exe` without arguments to open the main menu. Select **Quit** to exit.

For the optional button beep, place the original WAV at `%IOJ_ROOT%\audio\sci-fi_ds_2220mb\SCICmpt_Computer Beep High 01_B00M_SFDS.wav`. Each mouse press on a main-menu button restarts the first half-second at the saved master volume multiplied by the UI volume. If the file or audio device is unavailable, the game warns once at startup and continues silently.

Run `ioj.exe play LevelScripts/big_battle/big_battle.scm` to start a level from its authored viewpoint. Common options such as `--display-mode windowed --window-size 1280x720` can appear before or after a subcommand.

Run `ioj.exe reset preferences` to delete personal preferences, or `ioj.exe reset profiles` to delete all saved profiles, backups, and selection data. Use `ioj.exe reset preferences profiles` to delete both. The command exits after deletion. The next game launch recreates defaults.

Completing a directly launched level exits the game. The pause menu supports keyboard and gamepad navigation. The native application handles audio. Unreal runs with sound disabled.

Windowed launches use the saved resolution and restore the previous desktop position. Use `--window-position -1600 80` to launch a window at explicit coordinates. Closing the game saves its position beside its personal preferences.

Use `ioj.exe observe <level> --position X Y Z --orientation PITCH YAW ROLL` to watch from a world position in Unreal units and a rotation in degrees. Each omitted triple defaults to zero. The battle viewer controls the camera and leaves any player ship in the simulation. Mission scoring works as usual.

Set `:observer` in `LevelScripts/Settings/application.scm` to tune movement. Each wheel notch changes speed by `:speed-step`, which is also the minimum speed. Shift multiplies speed by four up to `:max-speed`. The initial speed is 50,000 Unreal units per second, clamped to that range.

To profile Development startup, launch `ioj.exe --profiling play LevelScripts/big_battle/big_battle.scm` and connect Tracy to `127.0.0.1` while the game is running. Recording starts after command-line parsing. Look for the messages `Unreal started` and `First presentation tick complete` alongside the native startup zones.

Battle Viewer and rendered benchmarks share observer controls. Press **P** to pause or resume simulation and **L** to lock or unlock the camera. An unlocked camera can move while paused. Configured pause-menu bindings take priority. Battle Viewer starts unlocked and accepts a blank duration for an open-ended session.

Run `ioj.exe benchmark --level LevelScripts/startup_smoke_test/startup_smoke_test.scm --seconds 1 --display-mode windowed` to check rendered startup. Rendered benchmarks start with the camera locked. Use `ioj-headless.exe benchmark --level <path> --seconds <N>` for standalone runs.

[Benchmarks](../../docs/benchmarks.md) start running regardless of the pause preference. Supply positive simulated seconds and optionally `--game-speed` (integer 1–100, default 1). The process exits at the scheduled finish, an earlier level result or a manual exit. Benchmarks never save scores.

## Failure handling

Application owns failure details and cleanup.

| Failure | Result |
| --- | --- |
| Direct-launch construction or benchmark failure | Return failure to caller. |
| Cleanup after failure | Preserve the first failure; report additional failures in order. |

## Shipping installer

Create a clean cook with `cmake --workflow --preset unreal-development-cook`. With NSIS 3 installed, run `cmake --workflow --preset unreal-shipping-installer`. This builds, stages and archives the Shipping game, checks the archived executable's version and copies `IOJ-<version>-Win64-Setup.exe` to `dist/`. Follow the [release checks](../../PowerShell/README.md#release-checks) before distribution.

For a release, set the version in the root CMake `project()`, create the matching annotated `v<version>` tag on the approved commit, and build the installer from that clean checkout.

For a local copy of the runtime, run `cmake --install out/build/unreal-shipping --component Game --prefix "C:/path/to/empty/directory"` after building the Shipping package.

Setup defaults to `%ProgramFiles%\NukeTheBees\IOJ` and adds **Isle of Jebbers** to the Start menu. Each Windows account keeps its profiles, score history and active selection in `%LOCALAPPDATA%\Sandbox\Saved\SaveGames`. Personal preferences are in `%LOCALAPPDATA%\IsleOfJebbers\Config\preferences.scm`. These files survive upgrades and uninstall.
