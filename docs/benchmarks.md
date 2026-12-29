# Benchmarks

Run from the repository root in PowerShell 7. Replace angle-bracketed placeholders with your own values.

## Build and discover

| Action | Command |
|---|---|
| Configure the driver build | `cmake --preset ioj` |
| Build the driver | `cmake --build --preset ioj --target benchmark-tools-host` |
| Set the driver path | `$driver = './out/build/ioj/rust-tools/release/benchmark-tools.exe'` |
| List commands | `& $driver --help` |
| Show options for a command | `& $driver compare --help` |

## Run one workload

| Action | Command |
|---|---|
| Measure fighter tick time | `& $driver fighter-simulation` |
| Run a scripted level | `& $driver ioj-simulation --level LevelScripts/Batch_benchmark/Batch_benchmark.scm --seconds 20` |
| Measure GPU starfield rendering | `& $driver gpu-starfield --output .local/benchmarks/starfield` |
| Measure spark rendering | `& $driver spark` |
| Measure Unreal instances | `& $driver sandbox-ismc --instances 1000` |

For instance runs, enable `SandboxISMCLab` in the [Unreal project](../unreal/Sandbox.uproject) and rebuild the editor in each revision.

## Compare revisions

| Action | Command |
|---|---|
| Prepare the current checkout and `dev` | `& $driver compare --baseline dev --prepare-only` |
| Compare fighters using the printed baseline path | `& $driver compare --baseline dev --skip-build --baseline-worktree '<printed-baseline>'` |
| Compare Unreal instances | `& $driver sandbox-ismc-revision-ab --baseline dev` |
| Regenerate instance reports | `& $driver sandbox-ismc-report --run-dir <run>` |
| Regenerate comparison plots | `& $driver plot --kind comparison --input <run>/comparison.json --output-dir <run>/plots` |

For two commits, add `--candidate <ref>` to both `compare` commands and `--candidate-worktree <printed-candidate>` to the second. Open `comparison.md` in the reported run directory.

Repeat `--level` per fighter script in `fighter-simulation` or `compare`. Fighter comparisons require identical scripts and `swarm.scm` in both revisions. For another level, add `--workload ioj-simulation --level <path>` to both `compare` commands.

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
| Find the measured interval in Tracy | `& $driver tracy-report --trace .local/benchmarks/run.tracy --filter 'Benchmark measured ticks'` |

Game runs use simulated seconds and print JSON. The `environment.tracy_enabled` field reports whether Tracy ran. Profiling is off by default.

In Tracy-enabled builds, add `--profiling` before `benchmark` to record from startup. Append `--wait-for-profiler 60` to wait up to 60 seconds for a connection before timing begins. The wait option requires `--profiling`. Connect Tracy to `127.0.0.1` and save the capture as `.local/benchmarks/run.tracy`.

`tracy-report` requires a matching `tracy-csvexport` on `PATH`. Use `--from-seconds` and `--to-seconds` to narrow a subsystem report.
