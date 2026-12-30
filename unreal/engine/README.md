# Patched Unreal Engine 5.8.4

Sandbox uses Epic's `5.8.4-release` at `f45729c0b6f097038e72b52d366a62baeca3275b`. The first patch lets `ioj.exe` opt into Slate activation. The second supplies the SandboxISMC instance-input hook. The third lets nvtesslib use its own hash map without including `<hash_map>`, removed in MSVC 14.51. The patched Git tree is `16da779b160c7a2fd5ce96f51525e78858150a2e`.

Run these PowerShell commands from the game repository with a clean Epic source checkout at `$engine`. The checkout must contain the release tag.

```powershell
$engine = 'C:/dev/UE5.8.4'
$series = (Resolve-Path 'unreal/engine/patches/5.8.4').Path
git -C $engine rev-parse '5.8.4-release^{commit}'
git -C $engine switch -c ioj/ue-5.8.4 f45729c0b6f097038e72b52d366a62baeca3275b
git -C $engine am "$series/0001-Allow-UELibrary-hosts-to-opt-into-Slate-window-activ.patch" "$series/0002-Expose-custom-instance-inputs-to-the-local-vertex-fa.patch" "$series/0003-Fix-nvtesslib-includes-for-MSVC-14.51.patch"
git -C $engine rev-parse 'HEAD^{tree}'
```

Compare the release commit and patched tree with the IDs above. Register the checkout under `{996F75A6-4508-8838-9446-19AAC3F0EB8A}` in `HKCU:\Software\Epic Games\Unreal Engine\Builds` and point `UE_ROOT` at it.

Packaging and [manual archive inspection](../../PowerShell/README.md#release-checks) use the engine's Development UnrealPak executable. If it is missing, build it from the game repository before packaging.

```powershell
./out/host-tools/bin/coj.exe unreal-build --build-script "$engine/Engine/Build/BatchFiles/RunUBT.bat" --target UnrealPak --platform Win64 --configuration Development --project unreal/Sandbox.uproject
```

When migrating a worktree that built against an older engine, move the project's and plugins' generated `Intermediate/Build/Win64` directories aside while builds are stopped. Unreal can otherwise reuse precompiled headers that reference the old checkout. Reconfigure each Unreal CMake build directory with `-DUE_ROOT=C:/dev/UE5.8.4`, then regenerate Visual Studio project files from the game repository root.

```powershell
& "$env:UE_ROOT/Engine/Build/BatchFiles/GenerateProjectFiles.bat" "-Project=$PWD/unreal/Sandbox.uproject" -Game -WaitMutex
```

Select `DebugGame Editor` and `Win64` in Visual Studio.

To export the commits again from the maintained engine branch, use the same variables and run

```powershell
git -C $engine format-patch --no-signature -o $series 5.8.4-release..ioj/ue-5.8.4
```
