# Benchmarks

Run from the repository root in PowerShell 7. Replace angle-bracketed placeholders with your own values.

## Build and discover

| Action | Command |
|---|---|
| Install or refresh the driver | `.\CompileTools.ps1 benchmark-tools` |
| Set the driver path | `$driver = './out/host-tools/bin/benchmark-tools.exe'` |
| List commands | `& $driver --help` |
| Show options for a command | `& $driver compare --help` |

## Run one workload

| Action | Command |
|---|---|
| Select a level | `$level = 'LevelScripts/Batch_benchmark/Batch_benchmark.scm'` |
| Run a scripted level | `& $driver ioj-simulation --level $level --seconds 20 --game-speed 10` |
| Profile a fighter workload | `& $driver ioj-simulation --level LevelScripts/FighterSwarmBenchmark/fighters-2000.scm --seconds 60 --profiling` |
| Measure GPU starfield rendering | `& $driver gpu-starfield --output .local/benchmarks/starfield` |
| Measure spark rendering | `& $driver spark` |
| Measure Unreal instances | `& $driver sandbox-ismc --instances 1000` |

For instance runs, enable `SandboxISMCLab` in the [Unreal project](../unreal/Sandbox.uproject) and run `.\CompileTools.ps1 coj` in each worktree before rebuilding its editor. Pass the prepared baseline directory via `--baseline-worktree`.

## Compare revisions

| Action | Command |
|---|---|
| Prepare the current checkout and `dev` | `& $driver compare --baseline dev --level $level --prepare-only` |
| Run two pairs using the printed baseline path | `& $driver compare --baseline dev --level $level --skip-build --baseline-worktree '<printed-baseline>' --repetitions 2` |
| Compare Unreal instances | `& $driver sandbox-ismc-revision-ab --baseline dev --baseline-worktree '<prepared-baseline>'` |
| Regenerate instance reports | `& $driver sandbox-ismc-report --run-dir <run>` |

Use one revision-relative level with identical contents in both checkouts. A is the baseline and B defaults to the current checkout including local edits. For two commits, add `--candidate <ref>` to both commands and `--candidate-worktree <printed-candidate>` to the second.

Pairs alternate AB then BA. Replace `--repetitions` with a balanced `--order AABB` for an explicit sequence. Each launch defaults to five simulated seconds. Set `--seconds` (0.001–180), `--game-speed` and `--profiling` on `compare` as needed.

The printed directory contains `manifest.json`, source diffs and either `preparation.json` or `sequence.json`. Each launch keeps `stdout.log` and `stderr.log` under `runs/<sequence>-<side>/`, including failed runs. Successful runs can be silent. Use saved Tracy captures for timing analysis.

## Native benchmarks

| Action | Command |
|---|---|
| Configure Release | `cmake --preset ioj-benchmark` |
| Build the core benchmarks | `cmake --build out/build/ioj-benchmark --target ioj-core-benchmarks` |
| Set the executable path | `$bench = './out/build/ioj-benchmark/ioj/core/benchmarks/ioj-core-benchmarks.exe'` |
| List cases | `& $bench --benchmark_list_tests=true` |
| Dry-run a selection | `& $bench --benchmark_filter='^virtual_array/multi_column/' --benchmark_dry_run=true` |
| Create the output directory | `New-Item -ItemType Directory -Force .local/benchmarks` |
| Measure and save JSON | `& $bench --benchmark_filter='^virtual_array/multi_column/' --benchmark_out=.local/benchmarks/core.json` |
| Compare fighter loading | `cmake --build out/build/ioj-benchmark --target benchmark-fighter-swarm-load` |

Fighter loading writes timings and peak memory to `.local/benchmarks/fighter-swarm-load/comparison.csv`.

## Game and profiling

| Action | Command |
|---|---|
| Stage instrumented Shipping with an existing Development cook | `cmake --workflow --preset unreal-shipping-benchmarking` |
| Measure rendering from the staged game directory | `./ioj.exe benchmark --level <path> --seconds 20 --display-mode windowed` |
| Build the standalone runner | `cmake --workflow --preset ioj-headless` |
| Measure a headless level | `./out/build/ioj-benchmark/bin/ioj-headless.exe benchmark --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 20` |
| Profile a headless level | `./out/build/ioj-benchmark/bin/ioj-headless.exe --profiling benchmark --level $level --seconds 60` |
| Summarize simulation ticks | `& $driver tracy-report --trace .local/benchmarks/run.tracy --filter 'LevelSim::advance_tick' --sort p95` |

Supply a positive duration in simulated seconds. Rendered benchmarks use the same elapsed time as gameplay, capped at 100 ms per frame. Headless runs supply one tick period per iteration. In both modes, `--game-speed` scales simulation time (integer 1–100, default 1). The level can end earlier through its own rules.

Profiling is off by default. In Tracy-enabled builds, place `--profiling` before `benchmark`. Execution starts immediately. Connect Tracy to `127.0.0.1` while the level runs and save the capture as `.local/benchmarks/run.tracy`.

`tracy-report` requires a matching `tracy-csvexport` on `PATH`. Use `--from-seconds` and `--to-seconds` to narrow a subsystem report.
