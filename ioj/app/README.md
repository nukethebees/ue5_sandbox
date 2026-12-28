# Isle of Jebbers for Windows

[Build the game](../../README.md#commands) and run it from the repository root.
Keep `render.dxil` and the runtime DLLs beside `ioj.exe`.

| Command | Behaviour |
| --- | --- |
| `ioj.exe` | Open the main menu in a fixed 960 × 540 window. Page contents are unfinished. |
| `ioj.exe play LevelScripts/big_battle/big_battle.scm` | Use the level's authored camera when present or follow the player. |
| `ioj.exe observe <level> --position X Y Z --orientation PITCH YAW ROLL` | Override the viewpoint in centimetres and degrees. Each omitted triple defaults to zero. |
| `ioj.exe play <level> --exit-when-ready` | Exit after submitting a level frame to the GPU. Also works with `observe`. |
| `ioj.exe observe <level> --unpaced` | Advance one fixed tick per running frame. Also works with `play`. Cannot be combined with `--exit-when-ready`. |

The menu, `play` and `observe` default to `--display-mode windowed`. Use `--display-mode windowed-on-top` to open above other windows at the bottom left of the primary desktop without taking focus. Click the window to focus it.

Relative level paths start at the working directory. The game loads shared scripts from the checkout used to build it.
Keyboard and gamepad navigation remain active in the pause window. Completing a direct launch exits the game.

The observer leaves any player ship in the simulation. Tune speed in [application.scm](../../LevelScripts/Settings/application.scm).
Each wheel notch changes speed by `:speed-step`. Shift multiplies speed by four up to `:max-speed`.

For the optional button beep, place the original WAV at `%IOJ_ROOT%\audio\sci-fi_ds_2220mb\SCICmpt_Computer Beep High 01_B00M_SFDS.wav`. Each mouse press on a main-menu button restarts the first half-second at the saved master volume multiplied by the UI volume. If the file or audio device is unavailable, the game warns once at startup and continues silently.

## Player data

The game stores `UserData/Profiles` and `UserData/preferences.scm` beside the executable.
`ioj.exe reset preferences` deletes personal preferences. `ioj.exe reset profiles` deletes profiles, backups and selection.
Use `ioj.exe reset preferences profiles` to delete both. The next launch recreates defaults.

## Failure handling

Direct launch and rendering failures return a nonzero exit code. Cleanup preserves the first failure and reports additional failures in order.
